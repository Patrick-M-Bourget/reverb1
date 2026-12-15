#pragma once

// reverb1's host parameters: their IDs, which are permanent once released (hosts save sessions and automation by
// them), their layout, and the Engine's Settings read from them on the audio thread.

#include "reverb1/Settings.h"

#include "plugkit/ui/OutputParameters.h"

#include "plugkit/ui/ValueText.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

namespace reverb1::parameters
{

inline constexpr const char* spaceId = "space";
inline constexpr const char* decayId = "decay";
inline constexpr const char* preDelayId = "pre_delay";
inline constexpr const char* preDelaySyncId = "pre_delay_sync";
inline constexpr const char* preDelayNoteId = "pre_delay_note";
inline constexpr const char* mixId = "mix";
inline constexpr const char* toneId = "tone";
inline constexpr const char* distanceId = "distance";
inline constexpr const char* shimmerId = "shimmer";
inline constexpr const char* duckId = "duck";
inline constexpr const char* gateId = "gate";
inline constexpr const char* gateThresholdId = "gate_threshold";
inline constexpr const char* sizeId = "size";
inline constexpr const char* lowCutId = "low_cut";
inline constexpr const char* lowDecayId = "low_decay";
inline constexpr const char* highDecayId = "high_decay";
// Where Low Decay and High Decay take over: the Decay EQ's shelves' Frequencies on the Frequency view.
inline constexpr const char* lowDecayFrequencyId = "low_decay_frequency";
inline constexpr const char* highDecayFrequencyId = "high_decay_frequency";
inline constexpr const char* characterId = "character";
inline constexpr const char* widthId = "width";
inline constexpr const char* shimmerPitchId = "shimmer_pitch";
inline constexpr const char* gateHoldId = "gate_hold";
inline constexpr const char* gateReleaseId = "gate_release";
inline constexpr const char* keySourceId = "key_source";
inline constexpr const char* duckGateBypassId = "duck_gate_bypass";
inline constexpr const char* gateAutoId = "gate_auto";
inline constexpr const char* gateHoldSyncId = "gate_hold_sync";
inline constexpr const char* gateHoldNoteId = "gate_hold_note";
// The post EQ's Bands 2 to 5 (Band 1 is Low Cut, Band 6 Tone, as Brightness): eq1's IDs, "band3_gain", each Band's
// fields named as plugkit's BandParameters names them (in_use, bypass, shape, frequency, gain, q, slope).
inline constexpr int firstPostBand = 2, lastPostBand = 5;
juce::String postBandId (int slot, const char* field);
// Input, plugkit's InputStage, shown in the Output popover (OutputPopoverOptions::input).
inline constexpr const char* inputGainId = "input_gain";
inline constexpr const char* inputPanId = "input_pan";
// The Output section's, plugkit's and eq1's (plugkit/ui/OutputParameters.h): Auto Gain, Output Gain, Output Pan, Pan
// Mode and Phase Invert.
inline constexpr const char* autoGainId = "auto_gain";
inline constexpr const char* outputGainId = "output_gain";
inline constexpr const char* outputPanId = "output_pan";
inline constexpr const char* panModeId = "pan_mode";
inline constexpr const char* phaseInvertId = "phase_invert";
// plugkit's: in no Preset or A/B side, and toggled by Cmd-B (plugkit/ui/PresetSettings.h).
inline constexpr const char* globalBypassId = "global_bypass";
// Freeze's ID while it was a host parameter, which a session or a Preset saved then still holds. Freeze is no longer one:
// it plays now and is never saved (SettingsReader::setFreeze), so clap-validator's reload checks hold.
inline constexpr const char* formerFreezeId = "freeze";

// Mix, Distance, Shimmer, Duck, Size, Modulation, Diffusion and Width read in percent: the host parameter holds the
// percent, Settings the share.
inline constexpr double percent = 100.0;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// The Spaces' names in their order, the stops on Space; and Space's text, "Hall" at a stop and "Hall 40% Plate"
// between, and back.
juce::StringArray spaceNames();
juce::String spaceText (float value);
float spaceFromText (const juce::String& text);
// The Note Value choices in their order, each as plugkit's ValueText writes it ("1/16 dotted").
inline juce::StringArray noteValueNames() { return plugkit::ui::valueText::noteValueNames (noteValueCount); }
// The text a Shimmer Pitch interval reads as, "+12 st"; the choices in their order.
juce::String intervalText (int semitones);
juce::StringArray intervalNames();

// Reads the Engine's Settings from the host parameters: lock-free, so the audio thread reads it once per block.
class SettingsReader
{
public:
    explicit SettingsReader (juce::AudioProcessorValueTreeState& parameters);
    Settings read() const;

    // Freeze, which no host parameter holds: the Freeze button sets it, and loading a Preset or restoring a session turns
    // it off, so it is never saved and never comes back on. Any thread.
    void setFreeze (bool on) { freeze.store (on); }
    bool freezeOn() const { return freeze.load(); }

private:
    std::atomic<float>* space;
    std::atomic<float>* decay;
    std::atomic<float>* preDelay;
    std::atomic<float>* preDelaySync;
    std::atomic<float>* preDelayNote;
    std::atomic<float>* mix;
    std::atomic<float>* tone;
    std::atomic<float>* distance;
    std::atomic<float>* shimmer;
    std::atomic<float>* duck;
    std::atomic<float>* gate;
    std::atomic<float>* gateThreshold;
    std::atomic<float>* size;
    std::atomic<float>* lowCut;
    std::atomic<float>* lowDecay;
    std::atomic<float>* highDecay;
    std::atomic<float>* lowDecayFrequency;
    std::atomic<float>* highDecayFrequency;
    std::atomic<float>* character;
    std::atomic<float>* width;
    std::atomic<float>* shimmerPitch;
    std::atomic<float>* gateHold;
    std::atomic<float>* gateRelease;
    std::atomic<float>* keySource;
    std::atomic<float>* duckGateBypass;
    std::atomic<float>* gateAuto;
    std::atomic<float>* gateHoldSync;
    std::atomic<float>* gateHoldNote;
    // Each post EQ Band's fields, Band 2 first.
    struct PostBand
    {
        std::atomic<float>*inUse, *bypass, *shape, *frequency, *gain, *q, *slope;
    };
    std::array<PostBand, 4> postBands {};
    std::atomic<float>* inputGain;
    std::atomic<float>* inputPan;
    plugkit::ui::OutputParameterReader output;
    std::atomic<float>* globalBypass;
    std::atomic<bool> freeze { false };
};

} // namespace reverb1::parameters
