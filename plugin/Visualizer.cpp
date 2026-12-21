#include "Visualizer.h"

#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/display/AnalyzerLayer.h"

#include "Controls.h"
#include "Parameters.h"
#include "plugkit/EarlyReflections.h"
#include "plugkit/Gate.h"
#include "plugkit/ui/DuckBand.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace reverb1
{

namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
using View = PluginProcessor::View;
namespace
{
const juce::String middleDot = juce::String::fromUTF8 (" \xc2\xb7 ");
} // namespace

Visualizer::Visualizer (PluginProcessor& p)
    : ReverbVisualizer ({ *p.parameterState().getParameter (ids::preDelayId),
                          *p.parameterState().getParameter (ids::decayId),
                          *p.parameterState().getParameter (ids::toneId),
                          *p.parameterState().getParameter (ids::characterId),
                          *p.parameterState().getParameter (ids::sizeId),
                          *p.parameterState().getParameter (ids::distanceId),
                          *p.parameterState().getParameter (ids::widthId),
                          *p.parameterState().getParameter (ids::lowDecayId),
                          *p.parameterState().getParameter (ids::highDecayId) }, true),
      processor (p)
{
    // The Frequency view's EQs, each a display with eq1's floating node card (no Band panel), one shown at a time (the tabs pick
    // it). The Post EQ's display reads the Analyzer's taps, and the Decay EQ draws its spectra.
    postEq.analyzerShown = [this] { return view() == View::frequency; };
    postEq.display().paintUnder = [this] (juce::Graphics& g, const plugkit::ui::display::DisplayGeometry& shape) {
        paintDecayCurve (g, shape, false);
    };
    decayEq.display().paintUnder = [this] (juce::Graphics& g, const plugkit::ui::display::DisplayGeometry& shape) {
        plugkit::ui::display::paintAnalyzer (g, shape, { .settings = postEq.analyzerSettings(),
                                                         .preEq = postEq.display().spectrum (plugkit::ui::eq::Tap::preEq),
                                                         .postEq = postEq.display().spectrum (plugkit::ui::eq::Tap::postEq) });
        paintDecayCurve (g, shape, true);
    };
    for (auto* layer : { &postEq, &decayEq })
    {
        addControl (layer->display());
        // The Frequency view reveals the selected layer.
        layer->display().setVisible (false);
    }
    for (auto* tab : { &postTab, &decayTab })
    {
        const bool decayTabbed = tab == &decayTab;
        tab->face().onClick = [this, decayTabbed] { showDecayEq (decayTabbed); };
        tab->isOn = [this, decayTabbed] { return decayShown == decayTabbed; };
        addChildComponent (*tab);
    }
    staple::setHelp (postTab.face(), "EQ the reverb: Low Cut, Brightness and up to four of eq1's Bands", "Post EQ");
    staple::setHelp (decayTab.face(), "How long each end rings: the Low Decay and High Decay shelves and where they take over", "Decay EQ");
    syncOptions();
    resetSpan();
    setView (processor.view());
}

Visualizer::~Visualizer()
{
    for (auto* layer : { &postEq, &decayEq })
    {
        removeControl (layer->display());
    }
}

void Visualizer::showDecayEq (bool decay)
{
    decayShown = decay;
    layoutFrequency (view() == View::frequency);
    postTab.repaint();
    decayTab.repaint();
}

View Visualizer::view() const { return processor.view(); }

void Visualizer::setView (View v)
{
    ReverbVisualizer::setView (static_cast<ReverbVisualizer::View> (v));
}

void Visualizer::syncOptions()
{
    current = processor.heldSettings();
    auto* note = dynamic_cast<juce::AudioParameterChoice*> (processor.parameterState().getParameter (ids::preDelayNoteId));
    setOptions ({ .space = static_cast<ReverbVisualizer::Space> (current.space),
                  .freeze = current.freeze, .gateOn = ! current.duckGateBypass && current.gateOn, .gateAuto = current.gateAuto,
                  .gateHoldMs = current.gateHoldMs, .gateReleaseMs = current.gateReleaseMs,
                  .gateThresholdDb = current.gateThresholdDb, .shimmer = current.shimmer, .duck = current.duckGateBypass ? 0.0 : current.duck,
                  .preDelayNote = current.preDelaySync ? note : nullptr, .bpm = processor.tempo() });
    setMessage (! current.duckGateBypass && current.keySource == KeySource::sidechain && ! processor.sidechainConnected() ? juce::String (missingSidechainText) : juce::String());
}

void Visualizer::update (const PluginProcessor::Levels& levels, double seconds)
{
    syncOptions();
    ReverbVisualizer::update ({ levels.inputDb, levels.keyDb, levels.tailDb }, seconds);
}

void Visualizer::layoutFrequency (bool frequency)
{
    // The Frequency view's curves are rebuilt only while it shows: other views move these settings often.
    if (frequency)
    {
        const auto area = frequencyArea();
        decayCurve.setSize (juce::roundToInt (area.getWidth()), juce::roundToInt (area.getHeight()));
        decayCurve.setDecay ([this] (double hz) { return decaySecondsAt (hz); });
    }
    for (auto* layer : { &postEq, &decayEq })
    {
        layer->setBounds (eqArea().toNearestInt());
        const bool shows = frequency && decayShown == (layer == &decayEq);
        layer->display().setVisible (shows);
    }
    // The tabs at the right of the top row, over the display's right edge.
    float right = eqArea().getRight();
    for (auto* tab : { &decayTab, &postTab })
    {
        const auto w = static_cast<float> (tab->idealWidth()), h = static_cast<float> (staple::SectionTab::idealHeight());
        tab->setBounds (juce::Rectangle<float> (right - w, topRow().getCentreY() - h / 2.0f, w, h).toNearestInt());
        tab->setVisible (frequency);
        right -= w + 8.0f;
    }
}

juce::String Visualizer::characterReadout() const
{
    return "Character" + middleDot + readoutText (ids::characterId, current.character * parameters::percent);
}

juce::Rectangle<float> Visualizer::eqArea() const { return openArea().withTop (plotArea().getY()); }

juce::Rectangle<float> Visualizer::frequencyArea() const
{
    // The EQ display's 20 Hz to 20 kHz, where the decay curve draws.
    const auto area = eqArea();
    const plugkit::ui::display::DisplayGeometry shape { .width = juce::roundToInt (area.getWidth()), .height = juce::roundToInt (area.getHeight()) };
    const float left = shape.xOf (plugkit::ui::DecayResponse::lowestHz), right = shape.xOf (plugkit::ui::DecayResponse::highestHz);
    return { area.getX() + left, area.getY(), right - left, area.getHeight() };
}

double Visualizer::decaySecondsAt (double hz) const
{
    // A held tail (Freeze, Infinite) rings the same everywhere: drawn at the scale's top.
    if (current.freeze || std::isinf (current.decaySeconds))
        return 50.0;
    const auto [low, high] = tankCrossovers (current);
    return plugkit::ui::DecayResponse::tankDecaySeconds (hz, current.decaySeconds, current.lowDecay, effectiveHighDecay (current), low, high);
}

void Visualizer::paintDecayCurve (juce::Graphics& g, const plugkit::ui::display::DisplayGeometry& shape, bool edited)
{
    // Faint behind the Post EQ, where it only shows what rings; full on the Decay EQ, which edits it.
    // The decay time per Frequency in the Lows' blue (band-01), after Pro-R 2's Decay Rate display, from the display's
    // 20 Hz to its 20 kHz, under the EQ's curves.
    const float left = shape.xOf (plugkit::ui::DecayResponse::lowestHz);
    juce::Graphics::ScopedSaveState state (g);
    g.setOrigin (juce::Point<float> (left, 0.0f).roundToInt());
    if (! edited)
        g.beginTransparencyLayer (0.45f);
    decayCurve.paint (g, staple::tokens::band[0]);
    if (! edited)
        g.endTransparencyLayer();
}

const plugkit::ui::AnalyzerSpectrum& Visualizer::analyzerSpectrum (AnalysisTap tap) const
{
    return postEq.display().spectrum (tap == AnalysisTap::input ? plugkit::ui::eq::Tap::preEq : plugkit::ui::eq::Tap::postEq);
}

juce::String Visualizer::preDelayReadout() const
{
    return "Pre-delay" + middleDot
           + (current.preDelaySync ? valueText::noteValue (current.preDelayNote) : valueText::time (current.preDelayMs));
}

juce::String Visualizer::toneReadout() const
{
    return "Tone" + middleDot + readoutText (ids::toneId, current.toneHz);
}

juce::String Visualizer::decayReadout() const { return "Decay" + middleDot + reverb1::decayReadout (current.decaySeconds); }

juce::String Visualizer::lowDecayReadout() const { return "Low Decay" + middleDot + readoutText (ids::lowDecayId, current.lowDecay); }

juce::String Visualizer::highDecayReadout() const { return "High Decay" + middleDot + readoutText (ids::highDecayId, current.highDecay); }

juce::String Visualizer::sizeReadout() const { return "Size" + middleDot + readoutText (ids::sizeId, current.size * parameters::percent); }

juce::String Visualizer::distanceReadout() const
{
    return "Distance" + middleDot + readoutText (ids::distanceId, current.distance * parameters::percent);
}

juce::String Visualizer::widthReadout() const { return "Width" + middleDot + readoutText (ids::widthId, current.width * parameters::percent); }

juce::String Visualizer::gateReadout() const
{
    return (current.gateAuto ? "Auto Gate closes" : "Gate closes") + middleDot + "hold " + valueText::time (current.gateHoldMs);
}

// Auto Gate's release follows Gate Hold, as the Engine's does.
} // namespace reverb1
