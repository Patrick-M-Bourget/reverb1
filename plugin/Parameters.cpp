#include "Parameters.h"

#include <algorithm>
#include <cmath>

namespace reverb1::parameters
{

namespace
{

// A range that moves evenly.
juce::NormalisableRange<float> linearRange (ParameterRange range)
{
    return { static_cast<float> (range.low), static_cast<float> (range.high) };
}

// A range in percent, of a share from low to high.
juce::NormalisableRange<float> percentRange (ParameterRange range)
{
    return { static_cast<float> (range.low * percent), static_cast<float> (range.high * percent) };
}

// A range that moves evenly in log space, as times, frequencies and multipliers are heard: each doubling takes the
// same travel. The maths runs in double, so a value set by the host survives save and reload exactly. As delay1's.
juce::NormalisableRange<float> logRange (ParameterRange range)
{
    return { static_cast<float> (range.low),
             static_cast<float> (range.high),
             [] (float start, float end, float normalised) {
                 return static_cast<float> (start * std::pow (double { end } / start, double { normalised }));
             },
             [] (float start, float end, float value) {
                 return static_cast<float> (std::log (double { value } / start) / std::log (double { end } / start));
             },
             [] (float, float, float value) { return value; } };
}

// Pre-delay, from 0 ms: even in the square root of the time, so the short times a vocal or a drum takes get most of
// the travel (20 ms sits a fifth of the way along, 125 ms half way).
juce::NormalisableRange<float> squareRootRange (ParameterRange range)
{
    return { static_cast<float> (range.low),
             static_cast<float> (range.high),
             [] (float start, float end, float normalised) {
                 const double root = std::sqrt (double { start }) + normalised * (std::sqrt (double { end }) - std::sqrt (double { start }));
                 return static_cast<float> (root * root);
             },
             [] (float start, float end, float value) {
                 return static_cast<float> ((std::sqrt (double { value }) - std::sqrt (double { start }))
                                            / (std::sqrt (double { end }) - std::sqrt (double { start })));
             },
             [] (float, float, float value) { return value; } };
}

// Fixed-precision text, so value -> text -> value -> text round-trips.
juce::AudioParameterFloatAttributes withText (int decimals, const juce::String& label)
{
    return juce::AudioParameterFloatAttributes()
        .withLabel (label)
        .withStringFromValueFunction ([decimals] (float value, int) { return juce::String (value, decimals); })
        .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue(); });
}

// A frequency's text, in Hz with no decimals, or "Off" at the end of its range that switches the filter off.
juce::AudioParameterFloatAttributes cutText (float offAt)
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("Hz")
        .withStringFromValueFunction ([offAt] (float value, int) {
            return juce::exactlyEqual (value, offAt) ? juce::String ("Off") : juce::String (juce::roundToInt (value));
        })
        .withValueFromStringFunction ([offAt] (const juce::String& text) {
            return text.trim().equalsIgnoreCase ("off") ? offAt : text.getFloatValue();
        });
}

// Decay's text, in seconds with two decimals, or "Infinite" at the top of its range.
juce::AudioParameterFloatAttributes decayAttributes()
{
    const auto top = static_cast<float> (parameterRanges::decaySeconds.high);
    return juce::AudioParameterFloatAttributes()
        .withLabel ("s")
        .withStringFromValueFunction ([top] (float value, int) {
            return decayText (juce::exactlyEqual (value, top) ? infiniteDecay : static_cast<double> (value));
        })
        .withValueFromStringFunction ([top] (const juce::String& text) {
            return text.trim().startsWithIgnoreCase ("inf") ? top : text.getFloatValue();
        });
}

// A multiplier's text: "x1.20".
juce::AudioParameterFloatAttributes multiplierText()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("x")
        .withStringFromValueFunction ([] (float value, int) { return "x" + juce::String (value, 2); })
        .withValueFromStringFunction ([] (const juce::String& text) { return text.trim().trimCharactersAtStart ("xX").getFloatValue(); });
}

std::unique_ptr<juce::AudioParameterFloat> floatParameter (const char* id,
                                                           const juce::String& name,
                                                           juce::NormalisableRange<float> range,
                                                           double defaultValue,
                                                           juce::AudioParameterFloatAttributes attributes)
{
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, std::move (range), static_cast<float> (defaultValue), std::move (attributes));
}

std::unique_ptr<juce::AudioParameterBool> onOff (const char* id, const juce::String& name, bool defaultValue)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, defaultValue);
}

template <typename Choice, std::size_t count>
std::unique_ptr<juce::AudioParameterChoice> choiceParameter (const char* id,
                                                             const juce::String& name,
                                                             const std::array<Choice, count>& choices,
                                                             const char* (*nameOf) (Choice),
                                                             Choice defaultValue)
{
    juce::StringArray names;
    for (const auto choice : choices)
        names.add (nameOf (choice));
    return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, names, static_cast<int> (defaultValue));
}

bool isOn (const std::atomic<float>* value) { return value->load() >= 0.5f; }

int indexOf (const std::atomic<float>* value) { return juce::roundToInt (value->load()); }

template <typename Choice, std::size_t count>
Choice choiceOf (const std::atomic<float>* value, const std::array<Choice, count>& choices)
{
    return choices[static_cast<std::size_t> (std::clamp (indexOf (value), 0, static_cast<int> (count) - 1))];
}

double shareOf (const std::atomic<float>* value) { return static_cast<double> (value->load()) / percent; }

double plainOf (const std::atomic<float>* value) { return static_cast<double> (value->load()); }

} // namespace

juce::String noteValueText (plugkit::NoteValue value)
{
    juce::String text (plugkit::noteLengthName (value.length));
    if (value.feel != plugkit::NoteFeel::straight)
        text << " " << plugkit::noteFeelName (value.feel);
    return text;
}

juce::StringArray noteValueNames()
{
    juce::StringArray names;
    for (int index = 0; index < noteValueCount; ++index)
        names.add (noteValueText (noteValueAt (index)));
    return names;
}

juce::String intervalText (int semitones) { return (semitones > 0 ? "+" : "") + juce::String (semitones) + " st"; }

juce::StringArray intervalNames()
{
    juce::StringArray names;
    for (const int semitones : shimmerIntervals)
        names.add (intervalText (semitones));
    return names;
}

juce::String decayText (double seconds) { return std::isinf (seconds) ? juce::String ("Infinite") : juce::String (seconds, 2); }

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    namespace ranges = parameterRanges;
    const Settings defaults;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // The choices are each enum's, the Note Values' and the intervals', in their order, which sessions save by index:
    // it never changes.
    layout.add (choiceParameter (spaceId, "Space", spaces, spaceName, defaults.space),
                floatParameter (decayId, "Decay", logRange (ranges::decaySeconds), defaults.decaySeconds, decayAttributes()),
                floatParameter (preDelayId, "Pre-delay", squareRootRange (ranges::preDelayMs), defaults.preDelayMs, withText (1, "ms")),
                onOff (preDelaySyncId, "Pre-delay Sync", defaults.preDelaySync),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { preDelayNoteId, 1 }, "Pre-delay Note Value", noteValueNames(),
                                                              noteValueIndex (defaults.preDelayNote)),
                floatParameter (mixId, "Mix", percentRange (ranges::share), defaults.mix * percent, withText (1, "%")),
                floatParameter (toneId, "Tone", logRange (ranges::toneHz), defaults.toneHz, cutText (static_cast<float> (ranges::toneHz.high))),
                floatParameter (distanceId, "Distance", percentRange (ranges::share), defaults.distance * percent, withText (1, "%")),
                floatParameter (shimmerId, "Shimmer", percentRange (ranges::share), defaults.shimmer * percent, withText (1, "%")),
                floatParameter (duckId, "Duck", percentRange (ranges::share), defaults.duck * percent, withText (1, "%")),
                onOff (gateId, "Gate", defaults.gateOn),
                floatParameter (gateThresholdId, "Gate Threshold", linearRange (ranges::gateThresholdDb), defaults.gateThresholdDb, withText (1, "dB")),
                onOff (freezeId, "Freeze", defaults.freeze),
                floatParameter (sizeId, "Size", percentRange (ranges::size), defaults.size * percent, withText (0, "%")),
                floatParameter (lowCutId, "Low Cut", logRange (ranges::lowCutHz), defaults.lowCutHz, cutText (static_cast<float> (ranges::lowCutHz.low))),
                floatParameter (lowDecayId, "Low Decay", logRange (ranges::lowDecay), defaults.lowDecay, multiplierText()),
                floatParameter (highDecayId, "High Decay", logRange (ranges::highDecay), defaults.highDecay, multiplierText()),
                floatParameter (modulationId, "Modulation", percentRange (ranges::share), defaults.modulation * percent, withText (1, "%")),
                floatParameter (diffusionId, "Diffusion", percentRange (ranges::share), defaults.diffusion * percent, withText (1, "%")),
                floatParameter (widthId, "Width", percentRange (ranges::width), defaults.width * percent, withText (1, "%")),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { shimmerPitchId, 1 }, "Shimmer Pitch", intervalNames(),
                                                              shimmerIntervalIndex (defaults.shimmerSemitones)),
                floatParameter (gateHoldId, "Gate Hold", logRange (ranges::gateHoldMs), defaults.gateHoldMs, withText (0, "ms")),
                floatParameter (gateReleaseId, "Gate Release", logRange (ranges::gateReleaseMs), defaults.gateReleaseMs, withText (0, "ms")),
                choiceParameter (keySourceId, "Key Source", keySources, keySourceName, defaults.keySource));
    layout.add (floatParameter (outputGainId, "Output Gain", linearRange (ranges::outputGain), defaults.outputGainDb, withText (2, "dB")),
                onOff (globalBypassId, "Global Bypass", false));
    return layout;
}

SettingsReader::SettingsReader (juce::AudioProcessorValueTreeState& parameters)
    : space (parameters.getRawParameterValue (spaceId)),
      decay (parameters.getRawParameterValue (decayId)),
      preDelay (parameters.getRawParameterValue (preDelayId)),
      preDelaySync (parameters.getRawParameterValue (preDelaySyncId)),
      preDelayNote (parameters.getRawParameterValue (preDelayNoteId)),
      mix (parameters.getRawParameterValue (mixId)),
      tone (parameters.getRawParameterValue (toneId)),
      distance (parameters.getRawParameterValue (distanceId)),
      shimmer (parameters.getRawParameterValue (shimmerId)),
      duck (parameters.getRawParameterValue (duckId)),
      gate (parameters.getRawParameterValue (gateId)),
      gateThreshold (parameters.getRawParameterValue (gateThresholdId)),
      freeze (parameters.getRawParameterValue (freezeId)),
      size (parameters.getRawParameterValue (sizeId)),
      lowCut (parameters.getRawParameterValue (lowCutId)),
      lowDecay (parameters.getRawParameterValue (lowDecayId)),
      highDecay (parameters.getRawParameterValue (highDecayId)),
      modulation (parameters.getRawParameterValue (modulationId)),
      diffusion (parameters.getRawParameterValue (diffusionId)),
      width (parameters.getRawParameterValue (widthId)),
      shimmerPitch (parameters.getRawParameterValue (shimmerPitchId)),
      gateHold (parameters.getRawParameterValue (gateHoldId)),
      gateRelease (parameters.getRawParameterValue (gateReleaseId)),
      keySource (parameters.getRawParameterValue (keySourceId)),
      outputGain (parameters.getRawParameterValue (outputGainId)),
      globalBypass (parameters.getRawParameterValue (globalBypassId))
{
}

Settings SettingsReader::read() const
{
    namespace ranges = parameterRanges;
    const double decaySeconds = plainOf (decay);
    const double lowCutHz = plainOf (lowCut);
    const double toneHz = plainOf (tone);
    const auto interval = std::clamp (indexOf (shimmerPitch), 0, static_cast<int> (shimmerIntervals.size()) - 1);
    return { .space = choiceOf (space, spaces),
             // Infinite at the top of Decay's range, Off at the bottom of Low Cut's and the top of Tone's.
             .decaySeconds = decaySeconds >= ranges::decaySeconds.high ? infiniteDecay : decaySeconds,
             .preDelayMs = plainOf (preDelay),
             .preDelaySync = isOn (preDelaySync),
             .preDelayNote = noteValueAt (indexOf (preDelayNote)),
             .mix = shareOf (mix),
             .toneHz = toneHz >= ranges::toneHz.high ? 0.0 : toneHz,
             .distance = shareOf (distance),
             .shimmer = shareOf (shimmer),
             .duck = shareOf (duck),
             .gateOn = isOn (gate),
             .gateThresholdDb = plainOf (gateThreshold),
             .freeze = isOn (freeze),
             .size = shareOf (size),
             .lowCutHz = lowCutHz <= ranges::lowCutHz.low ? 0.0 : lowCutHz,
             .lowDecay = plainOf (lowDecay),
             .highDecay = plainOf (highDecay),
             .modulation = shareOf (modulation),
             .diffusion = shareOf (diffusion),
             .width = shareOf (width),
             .shimmerSemitones = shimmerIntervals[static_cast<std::size_t> (interval)],
             .gateHoldMs = plainOf (gateHold),
             .gateReleaseMs = plainOf (gateRelease),
             .keySource = choiceOf (keySource, keySources),
             .outputGainDb = plainOf (outputGain),
             .globalBypass = isOn (globalBypass) };
}

} // namespace reverb1::parameters
