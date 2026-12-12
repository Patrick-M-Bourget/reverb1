#include "Controls.h"

#include "Parameters.h"

#include <cmath>

namespace reverb1
{

namespace ids = parameters;

namespace
{
const juce::String minus = juce::String::fromUTF8 ("\xe2\x88\x92");

// A number with as many decimals as its size needs: 0.25, 2.5, 25.
juce::String number (double value)
{
    const double magnitude = std::abs (value);
    const int decimals = magnitude < 1.0 ? 2 : magnitude < 10.0 ? 1 : 0;
    auto text = juce::String (magnitude, decimals);
    if (text.containsChar ('.'))
        text = text.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return (value < 0.0 && text != "0" ? minus : juce::String()) + text;
}
} // namespace

juce::String hzText (double hz) { return hz >= 1000.0 ? number (hz / 1000.0) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz"; }

juce::String msText (double ms)
{
    if (ms >= 1000.0)
        return juce::String (ms / 1000.0, 2) + " s";
    return number (ms) + " ms";
}

juce::String decayReadout (double seconds)
{
    if (std::isinf (seconds) || seconds >= parameterRanges::decaySeconds.high)
        return "Infinite";
    return juce::String (seconds, seconds < 10.0 ? 1 : 0) + " s";
}

juce::String readoutText (const juce::String& id, double plain)
{
    namespace ranges = parameterRanges;
    if (id == ids::mixId || id == ids::distanceId || id == ids::shimmerId || id == ids::duckId || id == ids::sizeId
        || id == ids::modulationId || id == ids::diffusionId || id == ids::widthId)
        return juce::String (juce::roundToInt (plain)) + "%";
    if (id == ids::decayId)
        return decayReadout (plain);
    if (id == ids::toneId)
        return plain >= ranges::toneHz.high ? juce::String ("Off") : hzText (plain);
    if (id == ids::lowCutId)
        return plain <= ranges::lowCutHz.low ? juce::String ("Off") : hzText (plain);
    if (id == ids::lowDecayId || id == ids::highDecayId)
        return "x" + juce::String (plain, 1);
    if (id == ids::gateThresholdId)
        return number (std::round (plain)) + " dB";
    if (id == ids::preDelayNoteId)
        return parameters::noteValueText (noteValueAt (std::clamp (juce::roundToInt (plain), 0, noteValueCount - 1)));
    if (id == ids::shimmerPitchId)
        return parameters::intervalText (shimmerIntervals[static_cast<std::size_t> (
            std::clamp (juce::roundToInt (plain), 0, static_cast<int> (shimmerIntervals.size()) - 1))]);
    if (id == ids::preDelayId || id == ids::gateHoldId || id == ids::gateReleaseId)
        return msText (plain);
    return number (plain);
}

} // namespace reverb1
