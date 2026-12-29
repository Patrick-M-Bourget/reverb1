#pragma once

// reverb1's DSP Engine: plain C++, with no JUCE (tests/engine/NoJuce.cmake checks it). The Plugin Shell (plugin/) owns
// one, and feeds it its Settings, the host's Transport and its audio on the audio thread, and tells the host its tail
// and its latency.
//
// A stereo algorithmic reverb built from plugkit's pieces (the spec's Signal flow). The dry input is kept aside by
// plugkit's DryWet; the rest happens on the wet path:
// - Input: plugkit's InputStage, Input Gain and Input Pan, on the whole input before anything else (the dry
//   signal and Auto Gain's measurement too); under Global Bypass it glides to where it changes nothing.
// - Input fade: plugkit's Freeze fades the input into the reverb out under Freeze or Global Bypass (plugkit's
//   docs/adr/0005), so the tail rings on and nothing new enters.
// - Low Cut: a one-pole high-pass (plugkit's OnePole) on what enters, its corner gliding in octaves.
// - Pre-delay: a DelayLine read Pre-delay's whole samples late (its ms, or its Note Value at the host's tempo),
//   crossfading to a new time (plugkit's DelayTime, Crossfade mode), so a change neither clicks nor bends.
// - Early reflections: plugkit's EarlyReflections, the Space's pattern at Size, from the pre-delayed input, through a
//   one-pole high cut that darkens them as Distance moves away (distanceVoicing).
// - Input diffusion: plugkit's Diffuser, eight allpass stages at the Space's scale times Size, its density from
//   Character (characterVoicing) plus a little more as Distance moves away. Short Decay limits stage feedback.
//   It reads the pre-delay line up to 20 ms
//   later than the early reflections do, as far away the tail builds up later (distanceVoicing).
// - Tank: plugkit's ReverbTank, its lines from the Space and Size, Decay as its RT60 with Low Decay and High Decay as
//   multipliers (High Decay times Tone's brightnessDecayFactor), Tone as its high cut, Character as its reads' wobble. Freeze and Infinite Decay make it lossless.
// - Shimmer: plugkit's PitchShifter at Shimmer Pitch, run as the tank's feedback stage, its share Shimmer. At 0 the
//   tank plays bit for bit as with no stage.
// - Early and late: Distance balances them, the early reflections at (1 - Distance) / 2 and the tail at
//   (1 + Distance) / 2. At Distance 0 the onset, the high cut and the added Diffusion are nothing.
// - Post EQ: up to four of eq1's Bands (plugkit's BandEq), the Frequency view's Bands 2 to 5, on the wet signal. Out
//   of use, as by default, they pass it bit for bit.
// - Width: mid/side on the wet signal (plugkit's Placement), Side scaled by Width.
// - Duck and the Gate: plugkit's Ducker and wet Gate (with Auto Gate, plugkit's, by default) on the wet signal, after the tank so the tail can't hold them
//   open, keyed by Key Source: the dry input, or the Sidechain (with none connected Duck doesn't duck and the Gate
//   stays open). At Duck 0 and Gate Off the wet passes bit for bit.
// - Out: Mix (plugkit's DryWet, dry 1 - Mix and wet Mix), then the Output section (plugkit's OutputStage): Output
//   Gain plus Auto Gain, Output Pan in its Pan Mode and Phase Invert. Auto Gain is plugkit's MeasuredAutoGain, the
//   input's loudness against what Mix gives, measured while Global Bypass is off.
//
// The wet level. The tank's tail grows with Decay (its energy, an impulse's, is about Decay over 13.8 times the mean
// line's length, 1 / (1 - g^2) for its gain g a pass) and shrinks with Size, so the tail is scaled by
// lateLevelScale sqrt (1 - g^2) (Decay / 2.4 s)^(1/4): Size doesn't move the level, and the level rises with Decay at
// a quarter of what the tank alone gives, in dB (5 dB from 2.4 s to 20 s, where the tank alone gives 9 dB). The
// scale puts Hall at its defaults (2.4 s, Size 100%, Distance 40%) 3 dB under the input's level on steady noise, at
// Mix 100%. Infinite plays at Decay 20 s's level. While Decay is Infinite (and Freeze is off) the tank loses nothing
// and the input still goes in, so the tail would grow without end: the input into the tank is turned down whenever
// the tail's level passes infiniteCeilingDb, so it holds there.
//
// The tail tap: readTailPeak() takes the wet signal's peak since the last read, before Width, Duck, the Gate and Mix,
// for the editor's visualizer.
//
// The analysis taps, for the Frequency view's Analyzer: the input and the wet signal (both channels' mean, at the same
// point as the tail tap), pushed into plugkit TapRings on the audio thread and read by one reader thread.
//
// Every stage reads before it writes or runs inside the tail, so the Engine adds no latency.

#include "reverb1/Settings.h"

#include "plugkit/AudioBlock.h"
#include "plugkit/BandEq.h"
#include "plugkit/DelayLine.h"
#include "plugkit/DelayTime.h"
#include "plugkit/Diffuser.h"
#include "plugkit/DryWet.h"
#include "plugkit/Ducker.h"
#include "plugkit/EarlyReflections.h"
#include "plugkit/Freeze.h"
#include "plugkit/KeyListen.h"
#include "plugkit/KeySource.h"
#include "plugkit/MeasuredAutoGain.h"
#include "plugkit/OnePole.h"
#include "plugkit/InputStage.h"
#include "plugkit/OutputStage.h"
#include "plugkit/PitchShifter.h"
#include "plugkit/ReverbTank.h"
#include "plugkit/RunGrid.h"
#include "plugkit/Smoother.h"
#include "plugkit/TapRing.h"
#include "plugkit/Transport.h"
#include "plugkit/WetGate.h"

#include <array>
#include <utility>
#include <atomic>

namespace reverb1
{

using plugkit::AudioBlock;
using plugkit::ConstAudioBlock;

// The Analyzer's taps (Engine::readAnalysis): the input before the reverb, and the wet signal it gives back.
enum class AnalysisTap
{
    input,
    wet
};

class Engine
{
public:
    static constexpr int maxChannels = 2;

    // How far Duck lowers the wet signal at Duck 100%, in dB.
    static constexpr double fullDuckDb = 24.0;
    // How many of plugkit's Diffuser stages run.
    static constexpr int diffuserStages = 8;
    // The tail's level scale (see the wet level, above), and the Decay it is reckoned from.
    static constexpr double lateLevelScale = 2.8;
    static constexpr double referenceDecaySeconds = 2.4;
    // The early reflections' level at Distance 0, on the pattern's own gains.
    static constexpr double earlyLevelScale = 0.5;
    // The most the tail reaches while Decay is Infinite, in dBFS RMS, as heard at Mix 100%.
    static constexpr double infiniteCeilingDb = -6.0;

    // Before the first block, and whenever the sample rate, the most samples a block holds, or the main channels (1 or
    // 2) change. Allocates the lines and whatever process() needs, and clears them. Everything jumps to the current
    // settings.
    void prepare (double sampleRate, int maximumBlockSize, int numChannels);

    // The settings for the next block onward. Audio thread; allocates nothing.
    void setSettings (const Settings& settings);
    void clearAuditionFade() noexcept { keyListen.reset(); }
    const Settings& settings() const { return current; }

    // The host's tempo for the next block: a synced Pre-delay follows it, crossfading. Audio thread; allocates nothing.
    void setTransport (const plugkit::Transport& transport);

    // How long the output rings on after the input stops, in seconds, with these settings at bpm (the host's tempo, for
    // a synced Pre-delay): Pre-delay plus Distance onset plus the longer of the diffuser allowance and 1.2
    // times the longest band's RT60. Infinite under Freeze or with Decay at Infinite: the host keeps calling.
    // Any thread.
    static double tailSecondsFor (const Settings& settings, double bpm = plugkit::fallbackBpm);

    // How many samples the output lags the input by: none, with any settings. Any thread.
    static int latencySamplesFor (const Settings& settings, double sampleRate);

    // Plays main in place, a NaN or infinite input sample as silence, listening to the Sidechain's block (or none),
    // which holds as many samples. Audio thread; allocates nothing.
    void process (AudioBlock main, const ConstAudioBlock* sidechain = nullptr);
    // As above, for a plain array of channels.
    void process (float* const* audio, int numChannels, int numSamples) { process ({ audio, numChannels, numSamples }); }

    // Pre-delay now, in samples: where its read is, or moves to while it crossfades.
    double preDelaySamples() const { return preDelay.delay() - 1.0; }

    // The wet signal's peak since the last read, over both channels, before Width, Duck, the Gate and Mix, so it shows
    // the tail at any Mix; this read resets it. The audio thread raises it once a piece; one reader thread (the
    // editor's) takes it. Lock-free, allocating nothing.
    float readTailPeak() { return tailPeak.exchange (0.0f, std::memory_order_relaxed); }

    // The Analyzer's taps: copies up to maxSamples of the newest samples the tap holds (each the mean of its channels),
    // oldest first, and returns how many. skipAnalysis drops what a tap holds, so the next read is current audio.
    // analysisCapacity is the most one read returns. From one reader thread; lock-free, allocating nothing.
    int readAnalysis (AnalysisTap tap, float* destination, int maxSamples) { return analysisTap (tap).pop (destination, maxSamples); }
    void skipAnalysis (AnalysisTap tap) { analysisTap (tap).skip(); }
    int analysisCapacity() const { return inputAnalysis.capacity(); }

    // Auto Gain's correction now, in dB: what the Output stage adds to Output Gain while Auto Gain is on (and Global
    // Bypass off). Any thread.
    double autoGainDb() const { return autoGainNow.load (std::memory_order_relaxed); }

    // Audio thread only. Read after processing and publish alongside the meter feed.
    double lastDuckReductionDb() const { return ducker.lastGainReductionDb(); }

    // The tail's level for these settings (see the wet level, above), before Distance, as a gain. Any thread.
    static double lateLevelFor (const Settings& settings);

    // Audio thread only, after process(). Includes input gain and balance.
    float lastInputPeak() const { return blockInputPeak; }

private:
    // Hands the current settings and transport to every stage, at once with snap.
    void apply (bool snap);
    // Hands the Output stage its settings and Auto Gain's correction: where it changes nothing under Global Bypass.
    void applyOutput (bool snap);
    // A piece of at most a run, from the run grid's runPosition.
    void processPiece (AudioBlock main, const ConstAudioBlock* sidechain);
    // Once a run: the glides that move a run at a time, and the Infinite ceiling.
    void startRun();
    // Pre-delay for the settings and transport, in samples counted as the line reads after a write: 1 is no delay.
    double preDelayTarget() const;
    // The tail's read: preDelayTarget plus Distance's onset in whole samples.
    double tailDelayTarget() const;
    // Duck and the Gate's settings, Gate Hold at the host's tempo when synced.
    void applyDuckGate (bool snap);

    Settings current;
    plugkit::Transport transport;
    double sampleRate = 48000.0;
    int channels = 2;
    int runPosition = 0;

    plugkit::Freeze freeze;
    std::array<plugkit::OnePoleState, maxChannels> lowCut {};
    plugkit::OnePoleCoefficients lowCutCoefficients {};
    plugkit::Smoother lowCutOctaves; // Low Cut's corner, in octaves above 1 Hz, while on
    bool lowCutOn = false;
    plugkit::DelayLine preDelayLine;
    plugkit::DelayTime preDelay;
    // The tail's read of the pre-delay line: Pre-delay plus Distance's onset (distanceVoicing), so far away the tail
    // starts after the early reflections.
    plugkit::DelayTime tailDelay;
    plugkit::EarlyReflections early;
    // Distance's high cut on the early reflections, a one-pole low-pass while Distance is above 0.
    std::array<plugkit::OnePoleState, maxChannels> earlyHighCut {};
    plugkit::OnePoleCoefficients earlyHighCutCoefficients {};
    plugkit::Smoother earlyHighCutMix, earlyHighCutGain;
    plugkit::Diffuser diffuser;
    plugkit::ReverbTank tank;
    plugkit::PitchShifter shifter;
    plugkit::Smoother lateLevel;     // the tail's level, Distance's share included
    plugkit::Smoother tankInput;     // the share of the input let into the tank: below 1 only at Infinite's ceiling
    double tankEnergy = 0.0;         // the tank's output, mean square over both channels, averaged a run at a time
    double tankEnergyCoefficient = 0.0;
    plugkit::BandEq<4> postEq;
    plugkit::Smoother width;
    plugkit::DryWet dryWet;
    plugkit::KeyListen keyListen;
    plugkit::InputStage inputStage;
    float blockInputPeak = 0.0f;
    plugkit::OutputStage output;
    plugkit::MeasuredAutoGain autoGain;
    std::atomic<double> autoGainNow { 0.0 };
    plugkit::dynamics::Ducker ducker;
    plugkit::dynamics::GateStage wetGate;
    // The Space and Size last handed to the tank, which works its lines' lengths out again only when either changes.
    Space shapedSpace = Space::hall;
    double shapedMorph = 0.0;
    double shapedSize = 0.0;
    double shapedTone = -1.0;
    std::pair<double, double> shapedCrossovers {}; // the tank's, as last set

    // A piece's buffers: the dry input kept as the Input key, the wet signal, the early reflections and the tank's
    // output, both channels each, and the early and late sum through the post EQ.
    std::array<std::array<float, plugkit::runSamples>, maxChannels> keyCopy {}, wet {}, reflections {}, tail {}, post {};
    std::atomic<float> tailPeak { 0.0f };
    // The Analyzer's taps, each its point's channels' mean: the input, and the wet signal after the post EQ.
    plugkit::MeanTap inputAnalysis, wetAnalysis;
    plugkit::MeanTap& analysisTap (AnalysisTap tap) { return tap == AnalysisTap::input ? inputAnalysis : wetAnalysis; }
    static_assert (std::atomic<float>::is_always_lock_free);
};

} // namespace reverb1
