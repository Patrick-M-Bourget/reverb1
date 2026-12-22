#include "plugkit/ui/ReverbControls.h"
#include "plugkit/ui/TimeEffectView.h"
#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include <algorithm>
#include <cmath>

namespace reverb1
{

namespace colour = staple::tokens::colour;
namespace layout = staple::tokens::layout;
namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
using View = PluginProcessor::View;

namespace
{
constexpr auto mixHint = "Blend dry and wet. Use 100% on a return. The outer ring sets Duck.";
const char* preDelayHint = "Gap before the space";

// Shimmer Pitch's detents read as the mockups do ("+12"), one an interval of shimmerIntervals; its parameter's names
// carry "st".
juce::StringArray intervalNames()
{
    juce::StringArray names;
    for (const int semitones : shimmerIntervals)
        names.add (valueText::semitones (semitones, false));
    return names;
}

View viewAt (int index) { return index == 1 ? View::room : index == 2 ? View::field : index == 3 ? View::frequency : View::tail; }

namespace refined = staple::tokens::knob::refined;
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p),
      output (p),
      preDelay (smallKnob),
      wheel (parameter (ids::decayId), "Decay", refined::wheel, [] (double seconds) { return decayReadout (seconds); },
             "How long it rings"),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Gate Release", "RELEASE", "Unused", ""),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&strip),
                                static_cast<juce::Component*> (&preDelay), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&wheel),
                                static_cast<juce::Component*> (&freeze) })
        addAndMakeVisible (*c);

    // Every control in the refined look.
    preDelay.setLook (staple::Knob::Look::refined);
    preDelay.setGlyph (staple::Icon::predelay);
    preDelay.onLitChange = [this] { repaint (preDelayLabel); };

    // The strip, left to right; Distance and Tone a step larger, as Pro-R 2's.
    shimmerKnob = &addKnob (ids::shimmerId, "Shimmer", "Blend a pitch-shifted tail. Set the interval on the outer ring.", smallKnob, staple::Icon::shimmer);
    distanceKnob = &addKnob (ids::distanceId, "Distance", "Near to far", mediumKnob, staple::Icon::distance);
    toneKnob = &addKnob (ids::toneId, "Tone", {}, mediumKnob, staple::Icon::tone);
    characterKnob = &addKnob (ids::characterId, "Character", "Clean to lively to chorus", smallKnob, staple::Icon::character);
    widthKnob = &addKnob (ids::widthId, "Width", "Set the wet stereo width. 0% is mono, 100% keeps the original width.", smallKnob, staple::Icon::width);
    mixKnob = &addKnob (ids::mixId, "Mix", mixHint, smallKnob, staple::Icon::mix);

    // Decay's wheel: Size on its rim, the Space as its dots (Space left the footer).
    wheel.setSatellite (parameter (ids::sizeId), "Size", [] (double plain) { return readoutText (ids::sizeId, plain); }, "Room size");
    wheel.setStopDots (parameter (ids::spaceId), parameters::spaceNames(),
                       "The kind of space: Room, Chamber, Hall or Plate. Click one, or drag between them to blend");
    wheel.setLook (staple::Knob::Look::refined);
    staple::useDecayEntry (wheel.knob());

    // Shimmer Pitch, Low Cut and Duck share the same ring interaction.
    const auto makeRing = [this] (staple::Knob& dial, const char* id, const juce::String& help) {
        auto made = std::make_unique<staple::ParameterRing> (dial, parameter (id), staple::ParameterRing::Fill::fromStart);
        made->setStyle (staple::ParameterRing::Style::hairline);
        const juce::String parameterId (id);
        if (! made->isStepped())
        {
            made->textFromValueFunction = [parameterId] (double plain) { return readoutText (parameterId, plain); };
            made->spokenValue = made->textFromValueFunction;
        }
        staple::setHelp (*made, help, parameter (id).getName (64));
        return made;
    };
    shimmerPitchRing = makeRing (shimmerKnob->knob(), ids::shimmerPitchId, "Shift the tail by -12, +7, +12, +19 or +24 semitones.");
    shimmerPitchRing->textFromValueFunction = [] (double choice) { return intervalNames()[juce::roundToInt (choice)]; };
    shimmerPitchRing->spokenValue = shimmerPitchRing->textFromValueFunction;
    staple::useSemitoneEntry (*shimmerPitchRing);
    lowCutRing = std::make_unique<staple::ParameterRing> (toneKnob->knob(), parameter (ids::lowCutId));
    plugkit::ui::reverbControls::configureTone (*toneKnob, *lowCutRing);
    duckRing = makeRing (mixKnob->knob(), ids::duckId, "Lower the reverb while the selected key plays. Also available in Duck & Gate.");
    duckRing->setColour (colour::dynRange);
    for (auto* r : { shimmerPitchRing.get(), lowCutRing.get(), duckRing.get() })
        addAndMakeVisible (*r);

    // Pre-delay: its knob sets the time, or its Note Value while Sync is on (attachPreDelay); the note sits on its upper right.
    namespace action = plugkit::ui::timeEffect;
    syncAttachment = action::bindSync (sync, parameter (ids::preDelaySyncId), action::Target::preDelay);
    action::bindFreeze (freeze, "Holds the current reverb tail.", processor.freezeOn(), [this] (bool on) { processor.setFreeze (on); });

    // Duck & Gate: a tab over Mix, lit while Duck is up or the Gate is on; its power the bypass, its face or » opening the
    // card over the display, X in the card.
    addAndMakeVisible (duckGateRow);
    duckGateRow.isOn = [this] {
        const auto settings = processor.heldSettings();
        return settings.duck > 0.0 || settings.gateOn;
    };
    clear.setTitle ("Clear Duck & Gate");
    staple::setHelp (clear, "Reset Duck to zero and turn Gate off. Undo restores both.", "Clear Duck & Gate");
    clear.onClick = [this] {
        auto& duck = parameter (ids::duckId);
        auto& gate = parameter (ids::gateId);
        processor.session().editHistory().setAsOneEdit ({ { &duck, duck.convertTo0to1 (0.0f) }, { &gate, 0.0f } });
    };
    duckGateRow.setPower (parameter (ids::duckGateBypassId));
    addChildComponent (duckGate);
    using Binding = plugkit::ui::WetGateBinding;
    Binding::attachTab (duckGateRow, duckGate, picture, [this] (bool open) { processor.setDuckGateOpen (open); });
    duckGate.setKnobs (staple::SlideOutPanel::Knobs::oneWithRing);
    wetGate = std::make_unique<Binding> (duckGate, gateOn,
                                         Binding::Parameters { parameter (ids::gateId), parameter (ids::gateThresholdId),
                                                               parameter (ids::gateReleaseId), nullptr, &parameter (ids::gateAutoId) },
                                         processor.session().editHistory(), &clear);
    wetGate->bindSectionBypass (parameter (ids::duckGateBypassId), *duckRing, parameter (ids::duckId));
    Binding::configureKey (duckGate, keyChip, [this] { return keyDb; });
    auto& release = duckGate.firstKnob();
    holdRing = std::make_unique<staple::ParameterRing> (release, parameter (ids::gateHoldId));
    holdNoteRing = std::make_unique<staple::ParameterRing> (release, parameter (ids::gateHoldNoteId));
    wetGate->bindHold (*holdRing, *holdNoteRing, holdSync, parameter (ids::gateHoldSyncId), parameter (ids::gateHoldNoteId));

    // Tab goes as the eye does: the view and Freeze on its top bar, then the strip left to right, each knob's icons
    // before it and its ring after it, the wheel (Decay, Size, then the Space's dots), and the card after Mix's ring.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&sync), static_cast<juce::Component*> (&preDelay),
                                static_cast<juce::Component*> (shimmerKnob),
                                static_cast<juce::Component*> (shimmerPitchRing.get()), static_cast<juce::Component*> (distanceKnob),
                                static_cast<juce::Component*> (&wheel), static_cast<juce::Component*> (toneKnob),
                                static_cast<juce::Component*> (lowCutRing.get()), static_cast<juce::Component*> (characterKnob),
                                static_cast<juce::Component*> (widthKnob),
                                static_cast<juce::Component*> (&duckGateRow), static_cast<juce::Component*> (mixKnob),
                                static_cast<juce::Component*> (duckRing.get()), static_cast<juce::Component*> (&duckGate) })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (viewAt (choice)); };
    attachPreDelay (processor.heldSettings());
    setView (processor.view());
    tick (0.0);
}

Body::~Body()
{
    duckGateRow.setOpener (nullptr);
}

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint, float diameter,
                            staple::Icon glyph)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, diameter,
                                                     [parameterId] (double plain) { return readoutText (parameterId, plain); }, hint));
    knobs.back()->setLook (staple::Knob::Look::refined, glyph);
    addAndMakeVisible (*knobs.back());
    return *knobs.back();
}

staple::ParameterRing& Body::ring (const juce::String& parameterId)
{
    if (parameterId == ids::lowCutId)
        return *lowCutRing;
    if (parameterId == ids::duckId)
        return *duckRing;
    if (parameterId == ids::gateHoldId)
        return *holdRing;
    if (parameterId == ids::gateHoldNoteId)
        return *holdNoteRing;
    jassert (parameterId == ids::shimmerPitchId);
    return *shimmerPitchRing;
}

LabelledKnob& Body::labelledKnob (const juce::String& parameterId)
{
    const auto name = parameter (parameterId).getName (64);
    for (auto& k : knobs)
        if (k->getName() == name)
            return *k;
    jassertfalse;
    return *knobs.front();
}

juce::StringArray Body::labels() const { return { "Pre-delay" }; }

void Body::attachPreDelay (const Settings& settings)
{
    const juce::String id = settings.preDelaySync ? ids::preDelayNoteId : ids::preDelayId;
    const bool rebind = id != preDelayAttachedTo;
    if (rebind)
    {
        preDelayAttachment.reset();
        auto& p = parameter (id);
        preDelayAttachment = std::make_unique<juce::SliderParameterAttachment> (p, preDelay);
        plugkit::ui::timeEffect::configureTime (preDelay, p, settings.preDelaySync, false);
        preDelayAttachedTo = id;
    }
    // The host can change tempo without a knob or Sync edit.
    const bool limited = settings.preDelaySync && plugkit::noteSeconds (settings.preDelayNote, processor.tempo()) > longestPreDelaySeconds;
    if (limited != preDelayLimited || rebind)
    {
        preDelayLimited = limited;
        plugkit::ui::timeEffect::showTimeHelp (preDelay, preDelayHint, limited, longestPreDelaySeconds);
    }
}

View Body::view() const { return processor.view(); }

void Body::setView (View v)
{
    processor.setView (v);
    picture.setView (v);
}

void Body::tick (double seconds)
{
    // A restored session can change the view.
    if (picture.viewSwitch().chosen() != static_cast<int> (processor.view()))
        setView (processor.view());

    const auto levels = processor.readLevels();
    picture.update (levels, seconds);
    keyDb = levels.keyDb;

    const auto settings = processor.heldSettings();
    plugkit::ui::timeEffect::showFreeze (freeze, settings.freeze);
    attachPreDelay (settings);
    if (! (settings == shown))
    {
        if (settings.duckGateBypass != shown.duckGateBypass)
            mixKnob->setHint (settings.duckGateBypass ? "Blend dry and wet. Switch Duck & Gate back on above Mix to edit the ring."
                                                     : mixHint);
        for (auto& k : knobs)
            k->repaint();
        wheel.repaint();
        shown = settings;
    }
}

void Body::paintOverChildren (juce::Graphics& g)
{
    // Pre-delay's name, on the strip's name line as the LabelledKnobs' are.
    staple::KnobName name { "Pre-delay", isEnabled() };
    name.refined = true;
    name.lit = preDelay.isLit();
    staple::paintKnobName (g, name, preDelayLabel);
}

void Body::resized()
{
    auto area = getLocalBounds();
    namespace controls = plugkit::ui::reverbControls;
    const float wheelSide = wheel.knob().getDiameter();
    const auto stripBounds = controls::stripBounds (area, *toneKnob, wheelSide);
    strip.setBounds (stripBounds);
    const int line = staple::ControlStrip::displayBottom (stripBounds, wheelSide);

    // The visualizer, down behind the bulge to the strip's line, and the Output meter at its right, ending above the
    // bulge.
    auto top = area.withBottom (line);
    auto meters = top.removeFromRight (outputMeterWidth).withBottom (stripBounds.getY());
    top.removeFromRight (layout::gap);
    outputLabel.place (output, meters);
    picture.setBounds (top);
    picture.setCoveredBottom (staple::ControlStrip::coveredDisplay (wheelSide));

    // Keep the four views one click away and Freeze next to them, as in Delay1.
    freeze.setBounds (picture.freezeTarget());

    const auto pre = controls::layOut (strip, wheel, *shimmerKnob, *distanceKnob, *toneKnob, *characterKnob, *widthKnob, *mixKnob,
                                     *shimmerPitchRing, *lowCutRing, *duckRing, duckGateRow);
    const int side = preDelay.getIdealSize();
    preDelay.setBounds (pre.getCentreX() - side / 2, pre.getY() - side / 2, side, side);
    preDelayLabel = { pre.getX(), pre.getBottom(), pre.getWidth(), LabelledKnob::labelHeight };
    sync.setBounds (staple::Wheel::cornerBounds (preDelay, *this, staple::Wheel::Corner::upperRight));

    // The card the processor holds open comes back with the editor; an open card follows the layout.
    if (! getLocalBounds().isEmpty())
    {
        if (! cardRestored)
        {
            cardRestored = true;
            if (processor.duckGateOpen())
                duckGateRow.setOpen (true);
        }
        else if (duckGate.isCard())
            duckGate.showAsCard (duckGateRow, picture.duckGateArea(), &duckGateRow);
    }
}

} // namespace reverb1
