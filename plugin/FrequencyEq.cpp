#include "FrequencyEq.h"

#include "Parameters.h"

#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/DecayResponse.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <cmath>

namespace reverb1
{

namespace eq = plugkit::ui::eq;
namespace ids = parameters;

juce::String FrequencyEq::postIdOf (int slot, const juce::String& field)
{
    if (slot == lowCutSlot)
        return field == eq::field::frequency ? ids::lowCutId : "";
    if (slot == brightnessSlot)
        return field == eq::field::frequency ? ids::toneId : "";
    return ids::postBandId (slot, field.toRawUTF8());
}

juce::String FrequencyEq::decayIdOf (int slot, const juce::String& field)
{
    const bool low = slot == lowDecaySlot;
    if (field == eq::field::frequency)
        return low ? ids::lowDecayFrequencyId : ids::highDecayFrequencyId;
    if (field == eq::field::gain)
        return low ? ids::lowDecayId : ids::highDecayId;
    return "";
}

plugkit::BandSettings FrequencyEq::lowCutBand()
{
    return { .inUse = true, .shape = plugkit::Shape::LowCut, .frequency = 80.0, .q = 0.7071, .slope = 6.0 };
}

plugkit::BandSettings FrequencyEq::brightnessBand()
{
    return { .inUse = true, .shape = plugkit::Shape::HighCut, .frequency = 7000.0, .q = 0.7071, .slope = 6.0 };
}

plugkit::BandSettings FrequencyEq::lowDecayBand()
{
    return { .inUse = true, .shape = plugkit::Shape::LowShelf, .frequency = 250.0, .q = 0.7071, .slope = 6.0 };
}

plugkit::BandSettings FrequencyEq::highDecayBand()
{
    return { .inUse = true, .shape = plugkit::Shape::HighShelf, .frequency = 4000.0, .q = 0.7071, .slope = 6.0 };
}

FrequencyEq::FrequencyEq (PluginProcessor& p, Layer layer)
    : kind (layer), processor (p),
      bands (p.parameterState(), layer == Layer::post ? postSlots : decaySlots, layer == Layer::post ? &FrequencyEq::postIdOf : &FrequencyEq::decayIdOf),
      bandEditing (bands, p.session().editHistory()), eqDisplay (*this, bandEditing)
{
    eqDisplay.cardDuringDrag = true;
    if (layer == Layer::post)
    {
        bands.setFixed (lowCutSlot, lowCutBand());
        bands.setFixed (brightnessSlot, brightnessBand());
        bands.setFixedName (lowCutSlot, "Low Cut");
        bands.setFixedName (brightnessSlot, "Brightness");
        eqDisplay.setDisplayHelp ("Double-click to add a band. Move Low Cut or Brightness sideways to adjust the cutoff.", "Tone & EQ");
    }
    else
    {
        // A multiplier drawn as dB: 2x is +6 dB, 0.5x -6 dB.
        const eq::BandParameters::GainMapping multiplier { .toDb = [] (double times) { return 20.0 * std::log10 (std::max (times, 1.0e-6)); },
                                                           .fromDb = [] (double db) { return std::pow (10.0, db / 20.0); },
                                                           .format = [&p] (double times) {
                                                               const auto settings = p.heldSettings();
                                                               return plugkit::ui::DecayResponse::shelfReadout (times, settings.decaySeconds, settings.freeze);
                                                           } };
        bands.setFixed (lowDecaySlot, lowDecayBand());
        bands.setFixed (highDecaySlot, highDecayBand());
        bands.setGainMapping (lowDecaySlot, multiplier);
        bands.setGainMapping (highDecaySlot, multiplier);
        bands.setFixedName (lowDecaySlot, "Low Decay");
        bands.setFixedName (highDecaySlot, "High Decay");
        eqDisplay.setDisplayHelp ("Move sideways for crossover or vertically for decay. The time estimate is before damping and Gate.", "Decay EQ");
    }
}

FrequencyEq::~FrequencyEq() = default;

void FrequencyEq::setBounds (juce::Rectangle<int> area)
{
    eqDisplay.setBounds (area);
}

plugkit::ui::EditHistory& FrequencyEq::editHistory() { return processor.session().editHistory(); }

double FrequencyEq::sampleRate() const { return plugkit::ui::sampleRateOrAssumed (processor); }

const std::atomic<float>* FrequencyEq::globalBypass() const
{
    return processor.parameterState().getRawParameterValue (ids::globalBypassId);
}

plugkit::ui::AnalyzerSettings FrequencyEq::analyzerSettings() const
{
    // The Decay EQ reads no taps: it draws the Post EQ's spectra (one reader drains each tap).
    if (kind == Layer::decay)
        return EqHost::analyzerSettings();
    // The input as the pre-EQ spectrum (a faint line) and the reverb as the post-EQ one (filled), as eq1 draws them.
    plugkit::ui::AnalyzerSettings settings;
    settings.showSidechain = false;
    if (! analyzerShown())
        settings.showPreEq = settings.showPostEq = false;
    return settings;
}

namespace
{
AnalysisTap tapOf (eq::Tap tap) { return tap == eq::Tap::preEq ? AnalysisTap::input : AnalysisTap::wet; }
} // namespace

int FrequencyEq::readAnalysis (eq::Tap tap, float* destination, int maxSamples)
{
    if (kind == Layer::decay)
        return 0;
    // No sidechain spectrum: the Key is not analysed.
    return tap == eq::Tap::sidechain ? 0 : processor.readAnalysis (tapOf (tap), destination, maxSamples);
}

void FrequencyEq::skipAnalysis (eq::Tap tap)
{
    if (kind == Layer::post && tap != eq::Tap::sidechain)
        processor.skipAnalysis (tapOf (tap));
}

int FrequencyEq::analysisCapacity() const { return kind == Layer::post ? processor.analysisCapacity() : 0; }

} // namespace reverb1
