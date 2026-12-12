#pragma once

// reverb1's host parameters: their IDs, which are permanent once released (hosts save sessions and automation by
// them), their layout, and the Engine's Settings read from them on the audio thread.

#include "reverb1/Settings.h"

#include <juce_audio_processors/juce_audio_processors.h>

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
inline constexpr const char* freezeId = "freeze";
inline constexpr const char* sizeId = "size";
inline constexpr const char* lowCutId = "low_cut";
inline constexpr const char* lowDecayId = "low_decay";
inline constexpr const char* highDecayId = "high_decay";
inline constexpr const char* modulationId = "modulation";
inline constexpr const char* diffusionId = "diffusion";
inline constexpr const char* widthId = "width";
inline constexpr const char* shimmerPitchId = "shimmer_pitch";
inline constexpr const char* gateHoldId = "gate_hold";
inline constexpr const char* gateReleaseId = "gate_release";
inline constexpr const char* keySourceId = "key_source";
inline constexpr const char* outputGainId = "output_gain";
// plugkit's: in no Preset or A/B side, and toggled by Cmd-B (plugkit/ui/PresetSettings.h).
inline constexpr const char* globalBypassId = "global_bypass";

// Mix, Distance, Shimmer, Duck, Size, Modulation, Diffusion and Width read in percent: the host parameter holds the
// percent, Settings the share.
inline constexpr double percent = 100.0;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// The text a Note Value reads as, "1/16 dotted"; the Note Value choices in their order.
juce::String noteValueText (plugkit::NoteValue value);
juce::StringArray noteValueNames();
// The text a Shimmer Pitch interval reads as, "+12 st"; the choices in their order.
juce::String intervalText (int semitones);
juce::StringArray intervalNames();
// Decay's text: its seconds, or "Infinite" at the top of its range.
juce::String decayText (double seconds);

// Reads the Engine's Settings from the host parameters: lock-free, so the audio thread reads it once per block.
class SettingsReader
{
public:
    explicit SettingsReader (juce::AudioProcessorValueTreeState& parameters);
    Settings read() const;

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
    std::atomic<float>* freeze;
    std::atomic<float>* size;
    std::atomic<float>* lowCut;
    std::atomic<float>* lowDecay;
    std::atomic<float>* highDecay;
    std::atomic<float>* modulation;
    std::atomic<float>* diffusion;
    std::atomic<float>* width;
    std::atomic<float>* shimmerPitch;
    std::atomic<float>* gateHold;
    std::atomic<float>* gateRelease;
    std::atomic<float>* keySource;
    std::atomic<float>* outputGain;
    std::atomic<float>* globalBypass;
};

} // namespace reverb1::parameters
