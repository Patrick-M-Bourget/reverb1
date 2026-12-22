#include "Parameters.h"

#include "plugkit/InputStage.h"
#include "plugkit/ui/ParameterTable.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/eq/BandParameters.h"

#include <algorithm>
#include <cmath>

namespace reverb1::parameters
{

namespace table = plugkit::ui::parameterTable;

namespace
{

// A share's range in percent, as the host parameter holds it.
juce::NormalisableRange<float> percentRange (ParameterRange range) { return table::linear (range.low * percent, range.high * percent); }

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
        .withValueFromStringFunction ([] (const juce::String& text) { return text.trim().trimCharactersAtStart ("xX" + juce::String::charToString (0x00d7)).getFloatValue(); });
}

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
    table::addTo (
        layout,
        {
            table::Float { spaceId, "Space", table::linear (0.0, static_cast<double> (spaces.size() - 1)), static_cast<double> (defaults.space),
                           juce::AudioParameterFloatAttributes()
                               .withStringFromValueFunction ([] (float value, int) { return spaceText (value); })
                               .withValueFromStringFunction (spaceFromText) },
            table::Float { decayId, "Decay", table::logarithmic (ranges::decaySeconds), defaults.decaySeconds, decayAttributes() },
            table::Float { preDelayId, "Pre-delay", table::squareRoot (ranges::preDelayMs), defaults.preDelayMs, table::fixedText (1, "ms") },
            table::Bool { preDelaySyncId, "Pre-delay Sync", defaults.preDelaySync },
            table::Choice { preDelayNoteId, "Pre-delay Note Value", noteValueNames(), plugkit::noteValueIndex (defaults.preDelayNote, noteValueCount) },
            table::Float { mixId, "Mix", percentRange (ranges::share), defaults.mix * percent, table::fixedText (1, "%") },
            table::Float { toneId, "Tone", table::logarithmic (ranges::toneHz), defaults.toneHz, table::fixedText (0, "Hz") },
            table::Float { distanceId, "Distance", percentRange (ranges::share), defaults.distance * percent, table::fixedText (1, "%") },
            table::Float { shimmerId, "Shimmer", percentRange (ranges::share), defaults.shimmer * percent, table::fixedText (1, "%") },
            table::Float { duckId, "Duck", percentRange (ranges::share), defaults.duck * percent, table::fixedText (1, "%") },
            table::Bool { gateId, "Gate", defaults.gateOn },
            table::Float { gateThresholdId, "Gate Threshold", table::linear (ranges::gateThresholdDb), defaults.gateThresholdDb, table::fixedText (1, "dB") },
            table::Float { sizeId, "Size", percentRange (ranges::size), defaults.size * percent, table::fixedText (0, "%") },
            table::Float { lowCutId, "Low Cut", table::logarithmic (ranges::lowCutHz), defaults.lowCutHz,
                           table::hertzOrOffText (static_cast<float> (ranges::lowCutHz.low)) },
            table::Float { lowDecayId, "Low Decay", table::logarithmic (ranges::lowDecay), defaults.lowDecay, multiplierText() },
            table::Float { highDecayId, "High Decay", table::logarithmic (ranges::highDecay), defaults.highDecay, multiplierText() },
            table::Float { lowDecayFrequencyId, "Low Decay Frequency", table::logarithmic (ranges::lowDecayHz), defaults.lowDecayHz,
                           table::fixedText (0, "Hz") },
            table::Float { highDecayFrequencyId, "High Decay Frequency", table::logarithmic (ranges::highDecayHz), defaults.highDecayHz,
                           table::fixedText (0, "Hz") },
            table::Float { characterId, "Character", percentRange (ranges::share), defaults.character * percent, table::fixedText (1, "%") },
            table::Float { widthId, "Width", percentRange (ranges::width), defaults.width * percent, table::fixedText (1, "%") },
            table::Choice { shimmerPitchId, "Shimmer Pitch", intervalNames(), shimmerIntervalIndex (defaults.shimmerSemitones) },
            table::Float { gateHoldId, "Gate Hold", table::logarithmic (ranges::gateHoldMs), defaults.gateHoldMs, table::fixedText (0, "ms") },
            table::Float { gateReleaseId, "Gate Release", table::logarithmic (ranges::gateReleaseMs), defaults.gateReleaseMs, table::fixedText (0, "ms") },
            table::Choice { keySourceId, "Key Source", table::choiceNames (keySources, keySourceName), static_cast<int> (defaults.keySource) },
            table::Bool { duckGateBypassId, "Duck & Gate Bypass", defaults.duckGateBypass },
            table::Bool { gateAutoId, "Gate Auto", defaults.gateAuto },
            table::Bool { gateHoldSyncId, "Gate Hold Sync", defaults.gateHoldSync },
            table::Choice { gateHoldNoteId, "Gate Hold Note Value", noteValueNames(), plugkit::noteValueIndex (defaults.gateHoldNote, noteValueCount) },
            table::Float { inputGainId, "Input Gain", table::linear (plugkit::inputGainLowDb, plugkit::inputGainHighDb), defaults.inputGainDb,
                           table::fixedText (1, "dB") },
            table::Float { inputPanId, "Input Pan", table::linear (plugkit::inputPanLowPercent, plugkit::inputPanHighPercent), defaults.inputPan * percent,
                           table::fixedText (1, "%") },
        });
    // The post EQ's Bands 2 to 5, out of use until added on the Frequency view, so an older session plays as it did.
    const plugkit::BandSettings band;
    for (int slot = firstPostBand; slot <= lastPostBand; ++slot)
    {
        namespace field = plugkit::ui::eq::field;
        const auto id = [slot] (const char* name) { return postBandId (slot, name); };
        const auto name = "Band " + juce::String (slot) + " ";
        table::addTo (layout,
                      {
                          table::Bool { id (field::inUse), name + "In Use", band.inUse },
                          table::Bool { id (field::bypass), name + "Bypass", band.bypass },
                          table::Choice { id (field::shape), name + "Shape", plugkit::ui::eq::shapeNames(), static_cast<int> (band.shape) },
                          table::Float { id (field::frequency), name + "Frequency", table::logarithmic (ranges::postFrequencyHz), band.frequency,
                                         table::fixedText (1, "Hz") },
                          table::Float { id (field::gain), name + "Gain", table::linear (ranges::postGainDb), band.gain, table::fixedText (2, "dB") },
                          table::Float { id (field::q), name + "Q", table::logarithmic (ranges::postQ), band.q, table::fixedText (3, "") },
                          table::Float { id (field::slope), name + "Slope", table::linear (ranges::postSlope), band.slope, table::fixedText (1, "dB/oct") },
                      });
    }
    plugkit::ui::addOutputParameters (layout);
    table::addTo (layout, { table::Bool { globalBypassId, "Global Bypass", false } });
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
      lowDecayFrequency (parameters.getRawParameterValue (lowDecayFrequencyId)),
      highDecayFrequency (parameters.getRawParameterValue (highDecayFrequencyId)),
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
    const double decaySeconds = table::plainOf (decay);
    const double lowCutHz = table::plainOf (lowCut);
    const double toneHz = table::plainOf (tone);
    const auto interval = std::clamp (table::indexOf (shimmerPitch), 0, static_cast<int> (shimmerIntervals.size()) - 1);
    std::array<plugkit::BandSettings, 4> postBandSettings {};
    for (std::size_t b = 0; b < postBands.size(); ++b)
    {
        const auto& band = postBands[b];
        postBandSettings[b] = { .inUse = table::isOn (band.inUse),
                                .bypass = table::isOn (band.bypass),
                                .shape = static_cast<plugkit::Shape> (std::clamp (table::indexOf (band.shape), 0, plugkit::ui::eq::shapeNames().size() - 1)),
                                .frequency = table::plainOf (band.frequency),
                                .gain = table::plainOf (band.gain),
                                .q = table::plainOf (band.q),
                                .slope = table::plainOf (band.slope) };
    }
    const float spacePosition = std::clamp (space->load(), 0.0f, static_cast<float> (spaces.size() - 1));
    const auto lower = std::min (static_cast<std::size_t> (spacePosition), spaces.size() - 1);
    return { .space = spaces[lower],
             .spaceMorph = static_cast<double> (spacePosition) - static_cast<double> (lower),
             // Infinite at the top of Decay's range, Off at the bottom of Low Cut's. Tone never turns off: its top is its
             // brightest, 20 kHz.
             .decaySeconds = decaySeconds >= ranges::decaySeconds.high ? infiniteDecay : decaySeconds,
             .preDelayMs = table::plainOf (preDelay),
             .preDelaySync = table::isOn (preDelaySync),
             .preDelayNote = plugkit::noteValueAt (table::indexOf (preDelayNote), noteValueCount),
             .mix = table::shareOfPercent (mix),
             .toneHz = toneHz,
             .distance = table::shareOfPercent (distance),
             .shimmer = table::shareOfPercent (shimmer),
             .duck = table::shareOfPercent (duck),
             .gateOn = table::isOn (gate),
             .gateThresholdDb = table::plainOf (gateThreshold),
             .duckGateBypass = table::isOn (duckGateBypass),
             .freeze = freeze.load(),
             .size = table::shareOfPercent (size),
             .lowCutHz = lowCutHz <= ranges::lowCutHz.low ? 0.0 : lowCutHz,
             .postBands = postBandSettings,
             .lowDecay = table::plainOf (lowDecay),
             .highDecay = table::plainOf (highDecay),
             .lowDecayHz = table::plainOf (lowDecayFrequency),
             .highDecayHz = table::plainOf (highDecayFrequency),
             .character = table::shareOfPercent (character),
             .width = table::shareOfPercent (width),
             .shimmerSemitones = shimmerIntervals[static_cast<std::size_t> (interval)],
             .gateHoldMs = table::plainOf (gateHold),
             .gateHoldSync = table::isOn (gateHoldSync),
             .gateHoldNote = plugkit::noteValueAt (table::indexOf (gateHoldNote), noteValueCount),
             .gateAuto = table::isOn (gateAuto),
             .gateReleaseMs = table::plainOf (gateRelease),
             .keySource = table::choiceOf (keySource, keySources),
             .output = output.read(),
             .inputGainDb = table::plainOf (inputGain),
             .inputPan = table::plainOf (inputPan) / percent,
             .autoGain = output.autoGain(),
             .globalBypass = table::isOn (globalBypass) };
}

} // namespace reverb1::parameters
