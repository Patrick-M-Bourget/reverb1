#include "FrequencyEq.h"

#include "Parameters.h"

#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

namespace reverb1
{

namespace eq = plugkit::ui::eq;
namespace ids = parameters;

juce::String FrequencyEq::idOf (int slot, const juce::String& field)
{
    if (slot == lowCutSlot)
        return field == eq::field::frequency ? ids::lowCutId : "";
    if (slot == brightnessSlot)
        return field == eq::field::frequency ? ids::toneId : "";
    return ids::postBandId (slot, field.toRawUTF8());
}

plugkit::BandSettings FrequencyEq::lowCutBand()
{
    return { .inUse = true, .shape = plugkit::Shape::LowCut, .frequency = 80.0, .q = 0.7071, .slope = 6.0 };
}

plugkit::BandSettings FrequencyEq::brightnessBand()
{
    return { .inUse = true, .shape = plugkit::Shape::HighCut, .frequency = 7000.0, .q = 0.7071, .slope = 6.0 };
}

FrequencyEq::FrequencyEq (PluginProcessor& p)
    : processor (p), bands (p.parameterState(), slots, &FrequencyEq::idOf),
      bandEditing (bands, p.session().editHistory()), eqDisplay (*this, bandEditing), bandPanel (*this, bandEditing)
{
    bands.setFixed (lowCutSlot, lowCutBand());
    bands.setFixed (brightnessSlot, brightnessBand());
    staple::setHelp (eqDisplay,
                     "Double-click to add a Band and EQ the reverb; drag a Band to move it. Bands 1 and 6 are Low Cut and Brightness",
                     "Post EQ");
    eqDisplay.onSelectionChanged = [this] (int slot) { bandPanel.show (slot); };
    bandPanel.onSelectBand = [this] (int slot) { eqDisplay.selectBand (slot); };
}

FrequencyEq::~FrequencyEq() = default;

void FrequencyEq::setBounds (juce::Rectangle<int> area)
{
    eqDisplay.setBounds (area);
    // The card floats over the display's bottom edge, centred, as eq1's panel sits under its display.
    bandPanel.setAnchor ({ area.getCentreX(), area.getBottom() - 6 });
}

plugkit::ui::EditHistory& FrequencyEq::editHistory() { return processor.session().editHistory(); }

double FrequencyEq::sampleRate() const { return plugkit::ui::sampleRateOrAssumed (processor); }

const std::atomic<float>* FrequencyEq::globalBypass() const
{
    return processor.parameterState().getRawParameterValue (ids::globalBypassId);
}

plugkit::ui::AnalyzerSettings FrequencyEq::analyzerSettings() const
{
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
    // No sidechain spectrum: the Key is not analysed.
    return tap == eq::Tap::sidechain ? 0 : processor.readAnalysis (tapOf (tap), destination, maxSamples);
}

void FrequencyEq::skipAnalysis (eq::Tap tap)
{
    if (tap != eq::Tap::sidechain)
        processor.skipAnalysis (tapOf (tap));
}

int FrequencyEq::analysisCapacity() const { return processor.analysisCapacity(); }

FrequencyEq::CardGround::CardGround (plugkit::ui::eq::BandPanel& c) : card (c)
{
    setInterceptsMouseClicks (false, false);
    setVisible (false);
    card.addComponentListener (this);
}

FrequencyEq::CardGround::~CardGround() { card.removeComponentListener (this); }

void FrequencyEq::CardGround::follow()
{
    setVisible (card.isVisible());
    if (card.getParentComponent() == getParentComponent())
        setBounds (card.slabBounds());
}

void FrequencyEq::CardGround::paint (juce::Graphics& g)
{
    g.setColour (staple::tokens::colour::bg0.withAlpha (0.92f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), staple::tokens::size::r3);
}

} // namespace reverb1
