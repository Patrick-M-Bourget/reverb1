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

namespace layout = staple::tokens::layout;
namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
using View = PluginProcessor::View;

namespace
{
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
             "Turn fully clockwise for Infinite to keep adding sound. Freeze holds the tail and blocks new input."),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Gate Release", "RELEASE", "Unused", "")
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&strip),
                                static_cast<juce::Component*> (&preDelay), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&wheel),
                                static_cast<juce::Component*> (&freeze), static_cast<juce::Component*> (&keyListen) })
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
    widthKnob = &addKnob (ids::widthId, plugkit::ui::WetGateBinding::widthCaption, {}, smallKnob, staple::Icon::width);

    // Decay's wheel: Size on its rim, the Space as its dots (Space left the footer).
    wheel.setSatellite (parameter (ids::sizeId), "Size", [] (double plain) { return readoutText (ids::sizeId, plain); }, "Room size");
    wheel.setStopDots (parameter (ids::spaceId), parameters::spaceNames(),
                       "Click a dot or use the arrow keys to choose a space. Drag between dots to blend. Other settings stay put.");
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
    duckRing = std::make_unique<staple::ParameterRing> (widthKnob->knob(), parameter (ids::duckId));
    plugkit::ui::WetGateBinding::configureWidth (*widthKnob, *duckRing);
    for (auto* r : { shimmerPitchRing.get(), lowCutRing.get(), duckRing.get() })
        addAndMakeVisible (*r);

    // Pre-delay: its knob sets the time, or its Note Value while Sync is on (attachPreDelay); the note sits on its upper right.
    namespace action = plugkit::ui::timeEffect;
    syncAttachment = action::bindSync (sync, parameter (ids::preDelaySyncId), action::Target::preDelay);
    action::bindKeyListen (keyListen, [&p] (bool held) { p.setKeyListen (held); });
    action::bindFreeze (freeze, "Hold the current tail and block new input.", processor.freezeOn(), [this] (bool on) { processor.setFreeze (on); });

    addAndMakeVisible (duckGateRow);
    duckGateRow.isOn = [this] {
        const auto settings = processor.heldSettings();
        return settings.gateOn && ! settings.duckGateBypass;
    };
    addChildComponent (duckGate);
    using Binding = plugkit::ui::WetGateBinding;
    Binding::attachTab (duckGateRow, duckGate, picture, [this] (bool open) { processor.setDuckGateOpen (open); });
    duckGate.setKnobs (staple::SlideOutPanel::Knobs::oneWithRing);
    wetGate = std::make_unique<Binding> (duckGate, gateOn,
                                         Binding::Parameters { parameter (ids::gateId), parameter (ids::gateThresholdId),
                                                               parameter (ids::gateReleaseId), nullptr, &parameter (ids::gateAutoId) },
                                         processor.session().editHistory());
    wetGate->bindSectionBypass (parameter (ids::duckGateBypassId), *duckRing, parameter (ids::duckId));
    duckGate.threshold().readLevel = [this] { return keyDb; };
    auto& release = duckGate.firstKnob();
    holdRing = std::make_unique<staple::ParameterRing> (release, parameter (ids::gateHoldId));
    holdNoteRing = std::make_unique<staple::ParameterRing> (release, parameter (ids::gateHoldNoteId));
    wetGate->bindHold (*holdRing, *holdNoteRing, holdSync, parameter (ids::gateHoldSyncId), parameter (ids::gateHoldNoteId));

    // Tab goes as the eye does: the view, Freeze and Key Listen on its top bar, then the strip left to right, each knob's icons
    // before it and its ring after it, the wheel (Decay, Size, then the Space's dots), then Gate, Width and Duck.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&keyListen), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&preDelay),
                                static_cast<juce::Component*> (shimmerKnob),
                                static_cast<juce::Component*> (shimmerPitchRing.get()), static_cast<juce::Component*> (distanceKnob),
                                static_cast<juce::Component*> (&wheel), static_cast<juce::Component*> (toneKnob),
                                static_cast<juce::Component*> (lowCutRing.get()), static_cast<juce::Component*> (characterKnob),
                                static_cast<juce::Component*> (&duckGateRow), static_cast<juce::Component*> (widthKnob),
                                static_cast<juce::Component*> (duckRing.get()), static_cast<juce::Component*> (&duckGate) })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (viewAt (choice)); };
    attachPreDelay (processor.heldSettings());
    setView (processor.view());
    tick (0.0);
}

Body::~Body()
{
    freeze.cancelMomentaryHold();
    processor.setKeyListen (false);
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
        preDelay.cancelUserEdit();
        preDelayAttachment.reset();
        auto& p = parameter (id);
        preDelayAttachment = std::make_unique<juce::SliderParameterAttachment> (p, preDelay);
        plugkit::ui::timeEffect::configureTime (preDelay, p, settings.preDelaySync, false);
        preDelayAttachedTo = id;
    }
    // The host can change tempo without a knob or Sync edit.
    const double seconds = settings.preDelaySync ? plugkit::noteSeconds (settings.preDelayNote, processor.tempo()) : 0.0;
    if (rebind || ! juce::approximatelyEqual (seconds, lastNoteSeconds))
    {
        lastNoteSeconds = seconds;
        plugkit::ui::timeEffect::showTimeHelp (preDelay, preDelayHint, seconds > longestPreDelaySeconds, longestPreDelaySeconds, seconds);
    }
}

View Body::view() const { return processor.view(); }

void Body::setView (View v)
{
    processor.setView (v);
    picture.setView (v);
}

void Body::visibilityChanged()
{
    if (! isShowing())
    {
        keyListen.setState (juce::Button::buttonNormal);
        processor.setKeyListen (false);
    }
}

void Body::tick (double seconds)
{
    // A restored session can change the view.
    if (picture.viewSwitch().chosen() != static_cast<int> (processor.view()))
        setView (processor.view());

    const auto levels = processor.readLevels();
    picture.update (levels, seconds);
    keyDb = levels.keyDb;
    duckRing->setLiveAmount (levels.duckReductionDb / Engine::fullDuckDb);

    const auto settings = processor.heldSettings();
    plugkit::ui::timeEffect::showFreeze (freeze, settings.freeze);
    const bool missingKey = settings.keySource == KeySource::sidechain && ! processor.sidechainConnected();
    if (! plugkit::ui::detector::updateAuditionAvailability (keyListen, settings.globalBypass, missingKey))
        processor.setKeyListen (false);
    const bool listening = processor.keyListen();
    outputLabel.setKeyListen (output, listening);
    if (keyListen.getToggleState() != listening)
        keyListen.setToggleState (listening, juce::dontSendNotification);
    attachPreDelay (settings);
    if (! (settings == shown))
    {
        for (auto& k : knobs)
            k->repaint();
        duckGateRow.repaint();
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
    keyListen.setBounds (picture.keyListenTarget());

    const auto pre = controls::layOut (strip, wheel, *shimmerKnob, *distanceKnob, *toneKnob, *characterKnob, *widthKnob,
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
