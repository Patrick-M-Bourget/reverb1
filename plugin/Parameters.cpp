#include "Parameters.h"

#include "plugkit/InputStage.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/eq/BandParameters.h"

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
        .withStringFromValueFunction ([top] (float value, int) { return juce::exactlyEqual (value, top) ? juce::String ("Infinite") : juce::String (value, 2); })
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


juce::String spaceText (float value)
{
    const float clamped = std::clamp (value, 0.0f, static_cast<float> (spaces.size() - 1));
    const int lower = static_cast<int> (clamped);
    const int percent = juce::roundToInt ((clamped - static_cast<float> (lower)) * 100.0f);
    if (percent == 0)
        return spaceName (spaces[static_cast<std::size_t> (lower)]);
    if (percent == 100)
        return spaceName (spaces[static_cast<std::size_t> (lower + 1)]);
    return juce::String (spaceName (spaces[static_cast<std::size_t> (lower)])) + " " + juce::String (percent) + "% "
           + spaceName (spaces[static_cast<std::size_t> (lower + 1)]);
}

float spaceFromText (const juce::String& text)
{
    // The first Space named, then a percent toward the next where one is written ("Hall 40% Plate").
    const auto words = juce::StringArray::fromTokens (text.trim(), " ", "");
    for (std::size_t i = 0; i < spaces.size(); ++i)
        if (words.size() > 0 && words[0].equalsIgnoreCase (spaceName (spaces[i])))
        {
            const float toward = words.size() > 1 && words[1].endsWithChar ('%') ? words[1].getFloatValue() / 100.0f : 0.0f;
            return std::clamp (static_cast<float> (i) + toward, 0.0f, static_cast<float> (spaces.size() - 1));
        }
    return text.getFloatValue();
}

juce::StringArray spaceNames()
{
    juce::StringArray names;
    for (const auto space : spaces)
        names.add (spaceName (space));
    return names;
}

juce::StringArray noteValueNames()
{
    juce::StringArray names;
    for (int index = 0; index < noteValueCount; ++index)
        names.add (plugkit::ui::valueText::noteValue (plugkit::noteValueAt (index, noteValueCount)));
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

juce::String postBandId (int slot, const char* field) { return "band" + juce::String (slot) + "_" + field; }

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    namespace ranges = parameterRanges;
    const Settings defaults;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    // The choices are each enum's, the Note Values' and the intervals', in their order, which sessions save by index:
    // it never changes.
    // Space is stepless (Pro-R 2's Space knob): 0 Room to 3 Plate, each whole value a Space and between them a morph
    // (Settings::spaceMorph). A session saved while it was a choice holds the same values.
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { spaceId, 1 }, "Space",
                                                             juce::NormalisableRange<float> { 0.0f, static_cast<float> (spaces.size() - 1) },
                                                             static_cast<float> (defaults.space),
                                                             juce::AudioParameterFloatAttributes()
                                                                 .withStringFromValueFunction ([] (float value, int) { return spaceText (value); })
                                                                 .withValueFromStringFunction (spaceFromText)),
                floatParameter (decayId, "Decay", logRange (ranges::decaySeconds), defaults.decaySeconds, decayAttributes()),
                floatParameter (preDelayId, "Pre-delay", squareRootRange (ranges::preDelayMs), defaults.preDelayMs, withText (1, "ms")),
                onOff (preDelaySyncId, "Pre-delay Sync", defaults.preDelaySync),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { preDelayNoteId, 1 }, "Pre-delay Note Value", noteValueNames(),
                                                              plugkit::noteValueIndex (defaults.preDelayNote, noteValueCount)),
                floatParameter (mixId, "Mix", percentRange (ranges::share), defaults.mix * percent, withText (1, "%")),
                floatParameter (toneId, "Tone", logRange (ranges::toneHz), defaults.toneHz, withText (0, "Hz")),
                floatParameter (distanceId, "Distance", percentRange (ranges::share), defaults.distance * percent, withText (1, "%")),
                floatParameter (shimmerId, "Shimmer", percentRange (ranges::share), defaults.shimmer * percent, withText (1, "%")),
                floatParameter (duckId, "Duck", percentRange (ranges::share), defaults.duck * percent, withText (1, "%")),
                onOff (gateId, "Gate", defaults.gateOn),
                floatParameter (gateThresholdId, "Gate Threshold", linearRange (ranges::gateThresholdDb), defaults.gateThresholdDb, withText (1, "dB")),
                floatParameter (sizeId, "Size", percentRange (ranges::size), defaults.size * percent, withText (0, "%")),
                floatParameter (lowCutId, "Low Cut", logRange (ranges::lowCutHz), defaults.lowCutHz, cutText (static_cast<float> (ranges::lowCutHz.low))),
                floatParameter (lowDecayId, "Low Decay", logRange (ranges::lowDecay), defaults.lowDecay, multiplierText()),
                floatParameter (highDecayId, "High Decay", logRange (ranges::highDecay), defaults.highDecay, multiplierText()),
                floatParameter (characterId, "Character", percentRange (ranges::share), defaults.character * percent, withText (1, "%")),
                floatParameter (widthId, "Width", percentRange (ranges::width), defaults.width * percent, withText (1, "%")),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { shimmerPitchId, 1 }, "Shimmer Pitch", intervalNames(),
                                                              shimmerIntervalIndex (defaults.shimmerSemitones)),
                floatParameter (gateHoldId, "Gate Hold", logRange (ranges::gateHoldMs), defaults.gateHoldMs, withText (0, "ms")),
                floatParameter (gateReleaseId, "Gate Release", logRange (ranges::gateReleaseMs), defaults.gateReleaseMs, withText (0, "ms")),
                choiceParameter (keySourceId, "Key Source", keySources, keySourceName, defaults.keySource),
                onOff (duckGateBypassId, "Duck & Gate Bypass", defaults.duckGateBypass),
                onOff (gateAutoId, "Gate Auto", defaults.gateAuto),
                onOff (gateHoldSyncId, "Gate Hold Sync", defaults.gateHoldSync),
                std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { gateHoldNoteId, 1 }, "Gate Hold Note Value", noteValueNames(),
                                                              plugkit::noteValueIndex (defaults.gateHoldNote, noteValueCount)),
                floatParameter (inputGainId, "Input Gain", linearRange ({ plugkit::inputGainLowDb, plugkit::inputGainHighDb }),
                                defaults.inputGainDb, withText (1, "dB")),
                floatParameter (inputPanId, "Input Pan", linearRange ({ plugkit::inputPanLowPercent, plugkit::inputPanHighPercent }),
                                defaults.inputPan * percent, withText (1, "%")));
    // The post EQ's Bands 2 to 5, out of use until added on the Frequency view, so an older session plays as it did.
    const plugkit::BandSettings band;
    for (int slot = firstPostBand; slot <= lastPostBand; ++slot)
    {
        const auto id = [slot] (const char* field) { return postBandId (slot, field); };
        const auto name = "Band " + juce::String (slot) + " ";
        namespace field = plugkit::ui::eq::field;
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id (field::inUse), 1 }, name + "In Use", band.inUse),
                    std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id (field::bypass), 1 }, name + "Bypass", band.bypass),
                    std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id (field::shape), 1 }, name + "Shape",
                                                                  plugkit::ui::eq::shapeNames(), static_cast<int> (band.shape)),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id (field::frequency), 1 }, name + "Frequency",
                                                                 logRange (ranges::postFrequencyHz), static_cast<float> (band.frequency), withText (1, "Hz")),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id (field::gain), 1 }, name + "Gain",
                                                                 linearRange (ranges::postGainDb), static_cast<float> (band.gain), withText (2, "dB")),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id (field::q), 1 }, name + "Q", logRange (ranges::postQ),
                                                                 static_cast<float> (band.q), withText (3, "")),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id (field::slope), 1 }, name + "Slope",
                                                                 linearRange (ranges::postSlope), static_cast<float> (band.slope), withText (1, "dB/oct")));
    }
    plugkit::ui::addOutputParameters (layout);
    layout.add (onOff (globalBypassId, "Global Bypass", false));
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
      size (parameters.getRawParameterValue (sizeId)),
      lowCut (parameters.getRawParameterValue (lowCutId)),
      lowDecay (parameters.getRawParameterValue (lowDecayId)),
      highDecay (parameters.getRawParameterValue (highDecayId)),
      character (parameters.getRawParameterValue (characterId)),
      width (parameters.getRawParameterValue (widthId)),
      shimmerPitch (parameters.getRawParameterValue (shimmerPitchId)),
      gateHold (parameters.getRawParameterValue (gateHoldId)),
      gateRelease (parameters.getRawParameterValue (gateReleaseId)),
      keySource (parameters.getRawParameterValue (keySourceId)),
      duckGateBypass (parameters.getRawParameterValue (duckGateBypassId)),
      gateAuto (parameters.getRawParameterValue (gateAutoId)),
      gateHoldSync (parameters.getRawParameterValue (gateHoldSyncId)),
      gateHoldNote (parameters.getRawParameterValue (gateHoldNoteId)),
      postBands ([&parameters] {
          std::array<PostBand, 4> bands {};
          for (int slot = firstPostBand; slot <= lastPostBand; ++slot)
          {
              namespace field = plugkit::ui::eq::field;
              const auto raw = [&parameters, slot] (const char* name) { return parameters.getRawParameterValue (postBandId (slot, name)); };
              bands[static_cast<std::size_t> (slot - firstPostBand)] = { raw (field::inUse), raw (field::bypass), raw (field::shape), raw (field::frequency),
                                                                         raw (field::gain), raw (field::q), raw (field::slope) };
          }
          return bands;
      }()),
      inputGain (parameters.getRawParameterValue (inputGainId)),
      inputPan (parameters.getRawParameterValue (inputPanId)),
      output (parameters),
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
    std::array<plugkit::BandSettings, 4> postBandSettings {};
    for (std::size_t b = 0; b < postBands.size(); ++b)
    {
        const auto& band = postBands[b];
        postBandSettings[b] = { .inUse = isOn (band.inUse),
                                .bypass = isOn (band.bypass),
                                .shape = static_cast<plugkit::Shape> (std::clamp (indexOf (band.shape), 0, plugkit::ui::eq::shapeNames().size() - 1)),
                                .frequency = plainOf (band.frequency),
                                .gain = plainOf (band.gain),
                                .q = plainOf (band.q),
                                .slope = plainOf (band.slope) };
    }
    const float spacePosition = std::clamp (space->load(), 0.0f, static_cast<float> (spaces.size() - 1));
    const auto lower = std::min (static_cast<std::size_t> (spacePosition), spaces.size() - 1);
    return { .space = spaces[lower],
             .spaceMorph = static_cast<double> (spacePosition) - static_cast<double> (lower),
             // Infinite at the top of Decay's range, Off at the bottom of Low Cut's. Tone never turns off: its top is its
             // brightest, 20 kHz.
             .decaySeconds = decaySeconds >= ranges::decaySeconds.high ? infiniteDecay : decaySeconds,
             .preDelayMs = plainOf (preDelay),
             .preDelaySync = isOn (preDelaySync),
             .preDelayNote = plugkit::noteValueAt (indexOf (preDelayNote), noteValueCount),
             .mix = shareOf (mix),
             .toneHz = toneHz,
             .distance = shareOf (distance),
             .shimmer = shareOf (shimmer),
             .duck = shareOf (duck),
             .gateOn = isOn (gate),
             .gateThresholdDb = plainOf (gateThreshold),
             .duckGateBypass = isOn (duckGateBypass),
             .freeze = freeze.load(),
             .size = shareOf (size),
             .lowCutHz = lowCutHz <= ranges::lowCutHz.low ? 0.0 : lowCutHz,
             .postBands = postBandSettings,
             .lowDecay = plainOf (lowDecay),
             .highDecay = plainOf (highDecay),
             .character = shareOf (character),
             .width = shareOf (width),
             .shimmerSemitones = shimmerIntervals[static_cast<std::size_t> (interval)],
             .gateHoldMs = plainOf (gateHold),
             .gateHoldSync = isOn (gateHoldSync),
             .gateHoldNote = plugkit::noteValueAt (indexOf (gateHoldNote), noteValueCount),
             .gateAuto = isOn (gateAuto),
             .gateReleaseMs = plainOf (gateRelease),
             .keySource = choiceOf (keySource, keySources),
             .output = output.read(),
             .inputGainDb = plainOf (inputGain),
             .inputPan = plainOf (inputPan) / percent,
             .autoGain = output.autoGain(),
             .globalBypass = isOn (globalBypass) };
}

} // namespace reverb1::parameters
