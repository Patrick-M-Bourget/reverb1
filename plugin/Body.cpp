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
namespace stripTokens = staple::tokens::strip;
// The gap between a tab and the knob under it, and under the strip's names.
constexpr int tabGap = 4, bottomGap = 12;
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p),
      output (p),
      preDelay (smallKnob),
      wheel (parameter (ids::decayId), "Decay", refined::wheel, [] (double seconds) { return decayReadout (seconds); },
             "How long it rings"),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Gate Release", "Release", "Unused", ""),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&strip),
                                static_cast<juce::Component*> (&preDelay), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&wheel), static_cast<juce::Component*> (&views),
                                static_cast<juce::Component*> (&freeze) })
        addAndMakeVisible (*c);

    // The view selector in place of the visualizer's switch, which still holds the view.
    picture.viewSwitch().setVisible (false);
    views.setChoices ({ "Tail", "Room", "Field", "Frequency" });
    views.setCurrent (static_cast<int> (processor.view()));
    views.onChange = [this] (int choice) { setView (viewAt (choice)); };
    staple::setHelp (views, "What the display shows: the Tail, the Room, the Field, or the decay and tone across Frequency", "View");

    // Every control in the refined look.
    preDelay.setLook (staple::Knob::Look::refined);
    preDelay.setGlyph (staple::Icon::predelay);
    preDelay.onLitChange = [this] { repaint (preDelayLabel); };

    // The strip, left to right; Distance and Tone a step larger, as Pro-R 2's.
    characterKnob = &addKnob (ids::characterId, "Character", "Clean to lively to chorus", smallKnob, staple::Icon::character);
    shimmerKnob = &addKnob (ids::shimmerId, "Shimmer", "Rising octaves", smallKnob, staple::Icon::shimmer);
    distanceKnob = &addKnob (ids::distanceId, "Distance", "Near to far", mediumKnob, staple::Icon::distance);
    toneKnob = &addKnob (ids::toneId, "Brightness", "Dark to bright; darker highs also die sooner", mediumKnob, staple::Icon::tone);
    lowCutKnob = &addKnob (ids::lowCutId, "Low Cut", "Thin the space", smallKnob, staple::Icon::lowCut);
    widthKnob = &addKnob (ids::widthId, "Width", "Stereo size", smallKnob, staple::Icon::width);
    mixKnob = &addKnob (ids::mixId, "Mix", "How much space you hear", smallKnob, staple::Icon::mix);

    // Decay's wheel: Size on its rim, the Space as its dots (Space left the footer).
    wheel.setSatellite (parameter (ids::sizeId), "Size", [] (double plain) { return readoutText (ids::sizeId, plain); }, "Room size");
    wheel.setStopDots (parameter (ids::spaceId), parameters::spaceNames(),
                       "The kind of space: Room, Chamber, Hall or Plate. Click one, or drag between them to blend");
    wheel.setLook (staple::Knob::Look::refined);

    // The multi-function knobs: Shimmer Pitch on Shimmer's ring (a detent per interval), Duck on Mix's (Pat's point 3).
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
    shimmerPitchRing = makeRing (shimmerKnob->knob(), ids::shimmerPitchId, "Shimmer Pitch, on Shimmer's ring: interval the tail climbs");
    shimmerPitchRing->textFromValueFunction = [] (double choice) { return intervalNames()[juce::roundToInt (choice)]; };
    shimmerPitchRing->spokenValue = shimmerPitchRing->textFromValueFunction;
    duckRing = makeRing (mixKnob->knob(), ids::duckId, "Duck, on Mix's ring: dip the space while you play");
    duckRing->setColour (colour::dynRange);
    for (auto* r : { shimmerPitchRing.get(), duckRing.get() })
        addAndMakeVisible (*r);

    // Pre-delay: its knob sets the time, or its Note Value while Sync is on (attachPreDelay); Sync a tab above it, a music
    // note (Pat's choice).
    staple::setHelp (preDelay, preDelayHint, "Pre-delay");
    sync.setIcon (staple::Icon::note);
    sync.setToggle (parameter (ids::preDelaySyncId));
    staple::setHelp (sync.face(), "Pre-delay in Note Values at the host's tempo", "Sync");

    freeze.setClickingTogglesState (true);
    // A click holds it on; pressed and held, it freezes only while held (Pro-R 2's Freeze).
    freeze.setMomentaryHold (true);
    staple::setHelp (freeze, "Hold what rings: click to keep it, or press and hold to freeze only while held", "Freeze");
    // A compact pill on the visualizer's top bar, as delay1's.
    freeze.setCompact (staple::Icon::freeze);
    // Freeze is no host parameter (PluginProcessor::setFreeze): the button sets it, and tick shows it turned off by a
    // load.
    freeze.setToggleState (processor.freezeOn(), juce::dontSendNotification);
    freeze.onClick = [this] { processor.setFreeze (freeze.getToggleState()); };

    // Duck & Gate: a tab over Mix, lit while Duck is up or the Gate is on; its power the bypass, its face or » opening the
    // card over the display, X in the card.
    addAndMakeVisible (duckGateRow);
    duckGateRow.isOn = [this] {
        const auto settings = processor.heldSettings();
        return settings.duck > 0.0 || settings.gateOn;
    };
    clear.setTitle ("Clear Duck & Gate");
    staple::setHelp (clear, "Puts Duck and the Gate back, so they do nothing", "Clear Duck & Gate");
    clear.onClick = [this] {
        auto& duck = parameter (ids::duckId);
        auto& gate = parameter (ids::gateId);
        processor.session().editHistory().setAsOneEdit ({ { &duck, duck.convertTo0to1 (0.0f) }, { &gate, 0.0f } });
    };
    duckGateRow.setPower (parameter (ids::duckGateBypassId));
    staple::setHelp (*duckGateRow.powerButton(), "Turns Duck and the Gate off, keeping their settings", "Duck & Gate Bypass");
    duckGateRow.setOpener ([this] (bool open) { processor.setDuckGateOpen (open); });
    staple::setHelp (duckGateRow.face(), "Opens Duck and the Gate: dip the space while you play, or stop it with the key", "Duck & Gate");
    staple::setHelp (*duckGateRow.openButton(), "Opens Duck and the Gate: dip the space while you play, or stop it with the key", "Duck & Gate");
    addChildComponent (duckGate);
    duckGateRow.setCard (duckGate, duckGateRow, [this] { return cardArea(); });

    // The card: the Gate's threshold fader over the key's level, its on switch at the top, the Key choice under it, and
    // the Gate's Release with Hold on its ring.
    gateOn.setClickingTogglesState (true);
    gateOn.setTitle ("Gate");
    staple::setHelp (gateOn, "Turns the Gate on or off", "Gate");
    gateOn.setLitColour (colour::dynRange);
    gateAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::gateId), gateOn);
    auto& fader = duckGate.threshold();
    // Auto Gate at the fader's top step: the threshold follows the key, and Release follows Hold.
    fader.setAuto ("Auto", "A");
    gateThresholdAttachment = std::make_unique<staple::ThresholdAttachment> (fader, parameter (ids::gateThresholdId),
                                                                            &parameter (ids::gateAutoId),
                                                                            &processor.session().editHistory());
    fader.readLevel = [this] { return keyDb; };
    fader.setName (parameter (ids::gateThresholdId).getName (64));
    fader.setTitle (parameter (ids::gateThresholdId).getName (64));
    staple::setHelp (fader, "Stop with the key: the space stops when the key falls under this, or at Auto, wherever the key plays. The bar is the key's level",
                     "Gate Threshold");
    duckGate.setIcons (&clear, &gateOn);
    duckGate.setMiddle (&keyChip);
    staple::setHelp (keyChip, "What Duck and the Gate listen to: your input, or a sidechain from your DAW", "Key");
    duckGate.setAccentColour (colour::dynRange);
    duckGate.setKnobs (staple::SlideOutPanel::Knobs::oneWithRing);
    auto& release = duckGate.firstKnob();
    release.setBipolar (false);
    release.setName (parameter (ids::gateReleaseId).getName (64));
    release.setTitle (parameter (ids::gateReleaseId).getName (64));
    staple::setHelp (release, "How fast it closes", parameter (ids::gateReleaseId).getName (64));
    releaseAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::gateReleaseId), release);
    release.textFromValueFunction = [] (double plain) { return readoutText (ids::gateReleaseId, plain); };
    holdRing = makeRing (release, ids::gateHoldId, "Gate Hold, on Release's ring: how long it stays open");
    holdNoteRing = makeRing (release, ids::gateHoldNoteId, "Gate Hold, on Release's ring: how long it stays open, in Note Values");
    holdNoteRing->textFromValueFunction = [] (double choice) { return parameters::noteValueNames()[juce::roundToInt (choice)]; };
    holdNoteRing->spokenValue = holdNoteRing->textFromValueFunction;
    for (auto* r : { holdRing.get(), holdNoteRing.get() })
        r->setColour (colour::dynRange);
    // Sync, a music note over Release and Hold's ring, as Pre-delay's: Gate Hold in Note Values at the host's tempo.
    holdSync.setClickingTogglesState (true);
    holdSync.setTitle (parameter (ids::gateHoldSyncId).getName (64));
    holdSync.setLitColour (colour::dynRange);
    staple::setHelp (holdSync, "Gate Hold in Note Values at the host's tempo", "Sync");
    holdSyncAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::gateHoldSyncId), holdSync);
    duckGate.setKnobIcon (&holdSync);
    attachHold (processor.heldSettings());

    // Tab goes as the eye does: the view and Freeze on its top bar, then the strip left to right, each knob's icons
    // before it and its ring after it, the wheel (Decay, Size, then the Space's dots), and the card after Mix's ring.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&views), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&picture),
                                static_cast<juce::Component*> (&sync), static_cast<juce::Component*> (&preDelay),
                                static_cast<juce::Component*> (characterKnob), static_cast<juce::Component*> (shimmerKnob),
                                static_cast<juce::Component*> (shimmerPitchRing.get()), static_cast<juce::Component*> (distanceKnob),
                                static_cast<juce::Component*> (&wheel), static_cast<juce::Component*> (toneKnob),
                                static_cast<juce::Component*> (lowCutKnob), static_cast<juce::Component*> (widthKnob),
                                static_cast<juce::Component*> (&duckGateRow), static_cast<juce::Component*> (mixKnob),
                                static_cast<juce::Component*> (duckRing.get()), static_cast<juce::Component*> (&duckGate) })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (viewAt (choice)); };
    attachPreDelay (processor.heldSettings());
    setView (processor.view());
    tick (0.0);
}

void Body::attachHold (const Settings& settings)
{
    auto& wanted = settings.gateHoldSync ? *holdNoteRing : *holdRing;
    if (wanted.getParentComponent() == &duckGate)
        return;
    auto& other = settings.gateHoldSync ? *holdRing : *holdNoteRing;
    other.setVisible (false);
    duckGate.addRing (wanted);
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
    if (id == preDelayAttachedTo)
        return;
    preDelayAttachment.reset();
    auto& p = parameter (id);
    preDelay.setName (p.getName (64));
    preDelay.setTitle (p.getName (64));
    preDelayAttachment = std::make_unique<juce::SliderParameterAttachment> (p, preDelay);
    preDelay.textFromValueFunction = [id] (double plain) { return readoutText (id, plain); };
    // While Sync is on, a note typed into Pre-delay reads as plugkit's ParseValue reads one ("1/8", "1/4d", "1/8t", or a
    // bare "d" or "t" for the current note dotted or as a triplet), held to reverb1's 1/64 to 1/2; anything else as
    // the parameter's own text.
    if (settings.preDelaySync)
        preDelay.valueFromTextFunction = [&p, this] (const juce::String& text) {
            const auto current = plugkit::noteValueAt (juce::roundToInt (preDelay.getValue()), noteValueCount);
            if (const auto typed = staple::parseNoteValue (text, current))
                return static_cast<double> (plugkit::noteValueIndex (*typed, noteValueCount));
            return static_cast<double> (p.convertFrom0to1 (p.getValueForText (text)));
        };
    else
        preDelay.valueFromTextFunction = nullptr;
    preDelayAttachedTo = id;
}

View Body::view() const { return processor.view(); }

void Body::setView (View v)
{
    processor.setView (v);
    picture.setView (v);
    views.setCurrent (static_cast<int> (v));
}

juce::Rectangle<int> Body::cardArea() const
{
    // Over the display, under the view selector, down to the strip's line.
    const auto display = picture.getBounds();
    const int top = views.getBottom() + layout::gap;
    const int bottom = strip.getY() + juce::roundToInt (strip.bulgeHeight());
    return juce::Rectangle<int>::leftTopRightBottom (display.getX() + layout::gap, top, display.getRight() - layout::gap, bottom);
}

void Body::tick (double seconds)
{
    // A restored session can change the view.
    if (picture.viewSwitch().chosen() != static_cast<int> (processor.view()) || views.getCurrent() != static_cast<int> (processor.view()))
        setView (processor.view());

    const auto levels = processor.readLevels();
    picture.update (levels, seconds);
    keyDb = levels.keyDb;

    const auto settings = processor.heldSettings();
    if (freeze.getToggleState() != settings.freeze)
        freeze.setToggleState (settings.freeze, juce::dontSendNotification);
    attachPreDelay (settings);
    attachHold (settings);

    // What does nothing now is greyed: the Gate's fader, Release and Hold while it is off, and Release under Auto,
    // which sets it from Hold (Hold, on Release's ring, stays lit).
    if (duckGate.threshold().isEnabled() != settings.gateOn)
        duckGate.threshold().setEnabled (settings.gateOn);
    if (const bool releaseOn = settings.gateOn && ! settings.gateAuto; duckGate.firstKnob().isEnabled() != releaseOn)
        duckGate.firstKnob().setEnabled (releaseOn);
    if (! (settings == shown))
    {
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
    // The strip's rows: the tabs, the knobs (the tallest small or medium knob with its name) and a gap under the names.
    int knobHeight = preDelay.getIdealSize() + LabelledKnob::gap + LabelledKnob::labelHeight;
    for (auto& k : knobs)
        knobHeight = std::max (knobHeight, k->idealHeight());
    const int tabRow = staple::SectionTab::idealHeight() + tabGap;
    const int stripHeight = tabRow + knobHeight + bottomGap;
    const float wheelSide = wheel.knob().getDiameter();
    const auto stripBounds = staple::ControlStrip::bounds (area, stripHeight, wheelSide);
    strip.setBounds (stripBounds);
    const int line = staple::ControlStrip::displayBottom (stripBounds, wheelSide);

    // The visualizer, down behind the bulge to the strip's line, and the Output meter at its right, ending above the
    // bulge.
    auto top = area.withBottom (line);
    auto meters = top.removeFromRight (outputMeterWidth).withBottom (stripBounds.getY());
    top.removeFromRight (layout::gap);
    outputLabel.setBounds (meters.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
    output.setBounds (meters);
    picture.setBounds (top);
    picture.setCoveredBottom (staple::ControlStrip::coveredDisplay (wheelSide));

    // The view selector where the visualizer's switch was, and Freeze after it.
    {
        const auto switchAt = picture.viewSwitch().getBounds() + picture.getPosition();
        const int w = static_cast<int> (staple::tokens::tab::selectorWidth), h = static_cast<int> (staple::tokens::tab::selectorHeight);
        views.setBounds (switchAt.getX(), switchAt.getCentreY() - h / 2, w, h);
        freeze.setBounds (juce::Rectangle<int> (freeze.idealWidth(), PillButton::compactHeight)
                              .withPosition (views.getRight() + layout::gap, views.getBounds().getCentreY() - PillButton::compactHeight / 2));
    }

    // The knobs' centres from the wheel's, as Pro-R 2 spaces them, closer together where the window is narrower.
    const int centre = stripBounds.getCentreX();
    strip.setBulge (static_cast<float> (centre - stripBounds.getX()), wheelSide);
    const int reach = stripTokens::mediumToWheel + stripTokens::toMedium + 2 * stripTokens::smallPitch;
    const int half = reach + juce::roundToInt (refined::small);
    const double fit = std::min (1.0, static_cast<double> (stripBounds.getWidth() / 2 - layout::gap) / half);
    const auto at = [&] (int offset) { return centre + static_cast<int> (std::lround (offset * fit)); };
    const int nameTop = stripBounds.getBottom() - bottomGap - LabelledKnob::labelHeight;
    const int pitch = static_cast<int> (std::lround (stripTokens::smallPitch * fit));

    // A knob centred at x, its name on the strip's name line.
    const auto place = [&] (LabelledKnob& k, int x) {
        const int w = std::max (pitch, k.knob().getIdealSize());
        k.setBounds (x - w / 2, nameTop - k.labelTop(), w, k.idealHeight());
    };
    const int m = stripTokens::mediumToWheel, s1 = m + stripTokens::toMedium, s2 = s1 + stripTokens::smallPitch,
              s3 = s2 + stripTokens::smallPitch;

    // Pre-delay, its name drawn by the body, Sync's tab over it.
    {
        const int side = preDelay.getIdealSize();
        const int x = at (-s3);
        preDelay.setBounds (x - side / 2, nameTop - LabelledKnob::gap - side, side, side);
        preDelayLabel = { x - pitch / 2, nameTop, pitch, LabelledKnob::labelHeight };
    }
    place (*characterKnob, at (-s2));
    place (*shimmerKnob, at (-s1));
    place (*distanceKnob, at (-m));
    // The Decay wheel, its name on the name line, rising into the bulge.
    wheel.setBounds (centre - wheel.idealWidth() / 2, nameTop - wheel.labelTop(), wheel.idealWidth(), wheel.idealHeight());
    place (*toneKnob, at (m));
    place (*lowCutKnob, at (s1));
    place (*widthKnob, at (s2));
    place (*mixKnob, at (s3));
    for (auto [r, k] : { std::pair { shimmerPitchRing.get(), shimmerKnob }, std::pair { duckRing.get(), mixKnob } })
        r->setBounds (getLocalArea (&k->knob(), k->knob().getLocalBounds()));

    // The tabs on one row under the strip's line: Sync over Pre-delay, Duck & Gate over Mix (inside the strip).
    const int tabTop = line + tabGap;
    const int tabHeight = staple::SectionTab::idealHeight();
    sync.setBounds (juce::Rectangle<int> (sync.idealWidth(), tabHeight).withPosition (at (-s3) - sync.idealWidth() / 2, tabTop));
    {
        const int w = duckGateRow.idealWidth();
        const int x = std::min (at (s3) - w / 2, stripBounds.getRight() - layout::gap - w);
        duckGateRow.setBounds (x, tabTop, w, tabHeight);
    }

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
            duckGate.showAsCard (duckGateRow, cardArea(), &duckGateRow);
    }
}

} // namespace reverb1
