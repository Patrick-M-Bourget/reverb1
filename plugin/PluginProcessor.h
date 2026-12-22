#pragma once

#include "Parameters.h"
#include "reverb1/Engine.h"
#include "plugkit/OutputLevelTap.h"
#include "plugkit/ui/ClipLights.h"
#include "plugkit/ui/LatencyReporter.h"
#include "plugkit/ui/OutputLevelSource.h"
#include "plugkit/ui/Session.h"
#include "plugkit/ui/staple/Tokens.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>

namespace reverb1
{

// The Plugin Shell: the JUCE processor around the Engine. It turns the host parameters into Settings, and the host's
// play head into a Transport, once a block, keys Duck and Gate from the optional Sidechain input, and saves, restores
// and edits them through its Session: Presets, A/B Compare and undo and redo. It tells the
// host the Engine's tail and latency for the settings it plays, and tells it again when a setting changes the latency.
// It plays a stereo track, or a mono one into stereo, the mono input feeding both sides of the reverb. Not final: a
// test's processor derives from it only to keep its per-user settings and User Presets in a folder of its own.
//
// The editor reads its level feed through it: the Output Meter the Output Level and Clip Lights, and the visualizer the
// input's, the tail's and the key's peaks (readLevels). It also holds the editor's own view (Tail, Room or Field), saved with the session but in no Preset or A/B side, and no undo step.
class PluginProcessor : public juce::AudioProcessor, public plugkit::ui::OutputLevelSource
{
public:
    // As it ships: the per-user settings in UserSettings::defaultFile ("reverb1"), and User Presets in
    // Documents/reverb1/Presets.
    PluginProcessor();
    // With the per-user settings file and the User Preset folder given, so a test keeps both in a folder of its own.
    PluginProcessor (juce::File userSettingsFile, juce::File presetFolder);

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override { duckReductionDb.store (0.0f, std::memory_order_relaxed); }
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using AudioProcessor::processBlock;
    // The host's own bypass: played as processBlock() plays, with Global Bypass forced on, so it glides in and out
    // click-free. The Global Bypass host parameter isn't written.
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // The Engine's tail for the settings the host parameters hold: infinite under Freeze or at Infinite, so the host
    // keeps calling. Hosts read it when they choose, often as playback starts. A synced Pre-delay is read at the
    // host's tempo last played, 120 BPM until a block has played.
    double getTailLengthSeconds() const override { return Engine::tailSecondsFor (heldSettings(), lastTempo.load()); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // The version of the saved state's format, and of a Preset's. Restoring a session or loading a Preset brings an
    // older one up to it one version at a time. Bump it, and add a step to the migration, whenever the format changes.
    // Version 1 is the parameters' state with its version; version 2 adds A/B Compare; version 3
    // adds Gate Auto, off where the Gate was on.
    static constexpr int stateVersion = 3;
    // The window's logical size (as at 100% UI Scale), and its limits: at the minimum the header's groups fit.
    static constexpr plugkit::ui::Session::Window window { { staple::tokens::layout::editorLargeWidth, staple::tokens::layout::editorLargeHeight },
                                                       { 960, 600 }, { 2560, 1600 } };

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // The session state the editor edits through: the undo history, A/B Compare and the Preset Library.
    plugkit::ui::Session& session() { return sessionState; }
    // The host parameters, which the editor's controls attach to.
    juce::AudioProcessorValueTreeState& parameterState() { return parameters; }
    // The Settings the host parameters hold, as the Plugin Shell hands them to the Engine. Any thread.
    Settings heldSettings() const
    {
        auto settings = reader.read();
        settings.keyListen = keyListen();
        return settings;
    }

    void setKeyListen (bool held) { heldKeyListen.store (held, std::memory_order_relaxed); }
    bool keyListen() const { return heldKeyListen.load (std::memory_order_relaxed); }
    // Freeze, held by no host parameter, so never saved: the Freeze button sets it, and loading a Preset or restoring
    // a session turns it off. Any thread.
    void setFreeze (bool on) { reader.setFreeze (on); }
    bool freezeOn() const { return reader.freezeOn(); }
    // Brings the latency the host has up to the Engine's for the settings last played. Message thread: a timer does it
    // every plugkit::ui::LatencyReporter::intervalMs, and a test calls it as the timer would.
    void reportLatency() { latency.report(); }
    // The host's tempo in the last block played, 120 BPM until one has played. Any thread.
    double tempo() const { return lastTempo.load(); }
    // The level feed's peaks since the last readLevels(), each over every channel, in dBFS down to plugkit's
    // levelFloorDb: the input, after trim and balance; the tail, the wet signal before Width, Duck, the Gate and Mix
    // (Engine::readTailPeak); and the key Duck and the Gate listen to: the input, or the Sidechain on Key Source
    // Sidechain (silent while none is connected).
    struct Levels
    {
        double inputDb = plugkit::levelFloorDb, tailDb = plugkit::levelFloorDb, keyDb = plugkit::levelFloorDb;
        double duckReductionDb = 0.0; // Most recent block, separate from Gate attenuation.
    };
    // Takes the peaks, which this read resets. One reader thread (the editor's).
    Levels readLevels();

    // The Engine's Analyzer taps (the input and the wet signal), for the Frequency view: from one reader thread, the
    // message thread.
    int readAnalysis (AnalysisTap tap, float* destination, int maxSamples) { return engine.readAnalysis (tap, destination, maxSamples); }
    void skipAnalysis (AnalysisTap tap) { engine.skipAnalysis (tap); }
    int analysisCapacity() const { return engine.analysisCapacity(); }
    // Auto Gain's correction now, in dB (Engine::autoGainDb). Any thread.
    double autoGainDb() const { return engine.autoGainDb(); }
    // Whether a Sidechain is connected: the host gives the Sidechain bus channels, and something other than silence
    // has arrived on it since playback was prepared. Any thread.
    bool sidechainConnected() const;

    // The Output Meter's source (plugkit::ui::OutputLevelSource), on the message thread: the main bus's channels.
    int outputLevelChannels() const override { return std::clamp (getMainBusNumOutputChannels(), 1, plugkit::ui::ClipLights::numChannels); }
    plugkit::OutputLevel readOutputLevel (int channel) override;
    bool isClipLit (int channel) const override { return clipLights.isLit (channel); }
    void clearClipLights() override { clipLights.clear(); }

    // The visualizer's view, Tail by default.
    enum class View
    {
        tail,
        room,
        field,
        frequency
    };
    // The view the editor shows. Held here so it stays while the editor closes and opens again, and saved with the
    // session: in no Preset or A/B side, and no undo step. A restored session sets it, from any thread; the editor follows
    // it on its tick.
    View view() const { return heldView.load(); }
    void setView (View v) { heldView.store (v); }
    // Whether the Gate card above Width is open: held here so it stays while the editor closes and opens again,
    // and nothing more (no parameter, no Preset, not saved with the session).
    bool duckGateOpen() const { return duckGatePanel.load(); }
    void setDuckGateOpen (bool open) { duckGatePanel.store (open); }

private:
    void play (juce::AudioBuffer<float>& buffer, bool hostBypassed);

    juce::AudioProcessorValueTreeState parameters;
    parameters::SettingsReader reader { parameters };
    std::atomic<bool> heldKeyListen { false };
    plugkit::ui::Session sessionState;
    Engine engine;
    // The Settings last handed to the Engine, on the audio thread only.
    Settings publishedSettings;
    bool publishedSincePrepare = false;
    // The host's tempo in the last block played, for the tail.
    std::atomic<double> lastTempo { plugkit::fallbackBpm };
    std::atomic<bool> sidechainHeard { false };
    // The level feed: peaks raised on the audio thread and taken by the editor, lock-free.
    static void raise (std::atomic<float>& peak, float value);
    std::atomic<float> duckReductionDb { 0.0f };
    std::atomic<float> inputPeak { 0.0f }, keyPeak { 0.0f };
    std::array<plugkit::OutputLevelTap, plugkit::ui::ClipLights::numChannels> outputLevels;
    plugkit::ui::ClipLights clipLights;
    std::atomic<View> heldView { View::tail };
    std::atomic<bool> duckGatePanel { false };
    // A copy of the Sidechain's samples, for a mono track, whose second output channel the host's buffer shares with
    // the Sidechain's first input channel.
    juce::AudioBuffer<float> sidechainCopy;
    // The Engine's latency, posted from the audio thread and given to the host on the message thread.
    plugkit::ui::LatencyReporter latency { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};

} // namespace reverb1
