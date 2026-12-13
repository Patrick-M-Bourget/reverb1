#include "Controls.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"

#include <algorithm>
#include <cmath>

namespace reverb1
{

namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;

juce::String decayReadout (double seconds)
{
    if (std::isinf (seconds) || seconds >= parameterRanges::decaySeconds.high)
        return "Infinite";
    return valueText::time (seconds * 1000.0);
}

juce::String readoutText (const juce::String& id, double plain)
{
    namespace ranges = parameterRanges;
    if (id == ids::mixId || id == ids::distanceId || id == ids::shimmerId || id == ids::duckId || id == ids::sizeId
        || id == ids::modulationId || id == ids::diffusionId || id == ids::widthId)
        return valueText::percent (plain);
    if (id == ids::decayId)
        return decayReadout (plain);
    if (id == ids::toneId)
        return plain >= ranges::toneHz.high ? juce::String ("Off") : valueText::frequency (plain);
    if (id == ids::lowCutId)
        return plain <= ranges::lowCutHz.low ? juce::String ("Off") : valueText::frequency (plain);
    if (id == ids::lowDecayId || id == ids::highDecayId)
        return valueText::multiplier (plain);
    if (id == ids::gateThresholdId)
        return valueText::signedDb (plain);
    if (id == ids::preDelayNoteId)
        return valueText::noteValue (plugkit::noteValueAt (juce::roundToInt (plain), noteValueCount));
    if (id == ids::shimmerPitchId)
        return parameters::intervalText (shimmerIntervals[static_cast<std::size_t> (
            std::clamp (juce::roundToInt (plain), 0, static_cast<int> (shimmerIntervals.size()) - 1))]);
    if (id == ids::preDelayId || id == ids::gateHoldId || id == ids::gateReleaseId)
        return valueText::time (plain);
    return valueText::number (plain);
}

} // namespace reverb1
