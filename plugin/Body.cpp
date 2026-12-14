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

View viewAt (int index) { return index == 1 ? View::room : index == 2 ? View::field : View::tail; }

// The gap between a knob's face and the icons over it.
constexpr int iconGap = 2;
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p),
      output (p),
      preDelay (smallKnob),
      wheel (parameter (ids::decayId), "Decay", staple::tokens::knob::wheel, [] (double seconds) { return decayReadout (seconds); },
             "How long it rings"),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Gate Release", "Release", "Unused", ""),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&preDelay), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&wheel), static_cast<juce::Component*> (&freeze) })
        addAndMakeVisible (*c);

    // The strip, left to right; Distance and Tone a step larger, as Pro-R 2's.
    characterKnob = &addKnob (ids::characterId, "Character", "Clean to lively to chorus", smallKnob);
    shimmerKnob = &addKnob (ids::shimmerId, "Shimmer", "Rising octaves", smallKnob);
    distanceKnob = &addKnob (ids::distanceId, "Distance", "Near to far", mediumKnob);
    toneKnob = &addKnob (ids::toneId, "Tone", "Dark to bright; darker highs also die sooner", mediumKnob);
    lowCutKnob = &addKnob (ids::lowCutId, "Low Cut", "Thin the space", smallKnob);
    widthKnob = &addKnob (ids::widthId, "Width", "Stereo size", smallKnob);
    mixKnob = &addKnob (ids::mixId, "Mix", "How much space you hear", smallKnob);

    // Decay's wheel: Size on its rim, the Space as its dots (Space left the footer).
    wheel.setSatellite (parameter (ids::sizeId), "Size", [] (double plain) { return readoutText (ids::sizeId, plain); }, "Room size");
    wheel.setChoiceDots (parameter (ids::spaceId), "The kind of space: Room, Chamber, Hall or Plate");

    // The multi-function knobs: Shimmer Pitch on Shimmer's ring (a detent per interval), Duck on Mix's (Pat's point 3).
    const auto makeRing = [this] (staple::Knob& dial, const char* id, const juce::String& help) {
        auto made = std::make_unique<staple::ParameterRing> (dial, parameter (id), staple::ParameterRing::Fill::fromStart);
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

    // Pre-delay: its knob sets the time, or its Note Value while Sync is on (attachPreDelay); Sync an icon above it.
    staple::setHelp (preDelay, preDelayHint, "Pre-delay");
    sync.setClickingTogglesState (true);
    sync.setTitle ("Sync");
    staple::setHelp (sync, "Pre-delay in Note Values at the host's tempo", "Sync");
    syncAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::preDelaySyncId), sync);

    freeze.setClickingTogglesState (true);
    staple::setHelp (freeze, "Hold what rings", "Freeze");
    // A compact pill on the visualizer's top bar, as delay1's.
    freeze.setCompact (staple::Icon::freeze);
    // Freeze is no host parameter (PluginProcessor::setFreeze): the button sets it, and tick shows it turned off by a
    // load.
    freeze.setToggleState (processor.freezeOn(), juce::dontSendNotification);
    freeze.onClick = [this] { processor.setFreeze (freeze.getToggleState()); };

    // Duck & Gate: X, power and » over Mix while Duck is up or the Gate is on; » opens the card over the display.
    addChildComponent (duckGateRow);
    duckGateRow.isOn = [this] {
        const auto settings = processor.heldSettings();
        return settings.duck > 0.0 || settings.gateOn;
    };
    duckGateRow.onClear = [this] {
        auto& duck = parameter (ids::duckId);
        auto& gate = parameter (ids::gateId);
        processor.session().editHistory().setAsOneEdit ({ { &duck, duck.convertTo0to1 (0.0f) }, { &gate, 0.0f } });
    };
    duckGateRow.attachBypass (parameter (ids::duckGateBypassId));
    staple::setHelp (duckGateRow.openButton(), "Opens Duck and the Gate: dip the space while you play, or stop it with the key", "Duck & Gate");
    duckGateRow.openButton().setLitColour (colour::dynRange);
    duckGateRow.onOpenChange = [this] (bool open) { processor.setDuckGateOpen (open); };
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
    gateThresholdAttachment = std::make_unique<staple::ThresholdAttachment> (fader, parameter (ids::gateThresholdId), nullptr,
                                                                            &processor.session().editHistory());
    fader.readLevel = [this] { return keyDb; };
    fader.setName (parameter (ids::gateThresholdId).getName (64));
    fader.setTitle (parameter (ids::gateThresholdId).getName (64));
    staple::setHelp (fader, "Stop with the key: the space stops when the key falls under this. The bar is the key's level", "Gate Threshold");
    duckGate.setIcons (nullptr, &gateOn);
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
    holdRing->setColour (colour::dynRange);
    duckGate.addRing (*holdRing);

    // Tab goes as the eye does: the view and Freeze on its top bar, then the strip left to right, each knob's icons
    // before it and its ring after it, the wheel (Decay, Size, then the Space's dots), and the card after Mix's ring.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&freeze),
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

Body::~Body()
{
    duckGateRow.onOpenChange = nullptr;
}

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint, float diameter)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, diameter,
                                                     [parameterId] (double plain) { return readoutText (parameterId, plain); }, hint));
    addAndMakeVisible (*knobs.back());
    return *knobs.back();
}

staple::ParameterRing& Body::ring (const juce::String& parameterId)
{
    if (parameterId == ids::duckId)
        return *duckRing;
    if (parameterId == ids::gateHoldId)
        return *holdRing;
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
}

juce::Rectangle<int> Body::cardArea() const
{
    // Over the display, under its top bar, down to the strip's icons.
    const auto display = picture.getBounds();
    const int top = display.getY() + 2 * layout::gap + PillButton::compactHeight;
    const int bottom = slab.getY() + ControlSlab::bell + ControlSlab::paddingTop;
    return juce::Rectangle<int>::leftTopRightBottom (display.getX() + layout::gap, top, display.getRight() - layout::gap, bottom);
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
    if (freeze.getToggleState() != settings.freeze)
        freeze.setToggleState (settings.freeze, juce::dontSendNotification);
    attachPreDelay (settings);

    // What does nothing now is greyed: the Gate's fader, Release and Hold while it is off.
    for (juce::Component* c : { static_cast<juce::Component*> (&duckGate.threshold()), static_cast<juce::Component*> (&duckGate.firstKnob()) })
        if (c->isEnabled() != settings.gateOn)
            c->setEnabled (settings.gateOn);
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
    const bool live = isEnabled();
    staple::paintKnobName (g, { "Pre-delay", live }, preDelayLabel);
}

void Body::resized()
{
    auto area = getLocalBounds();
    const int column = layout::controlColumn;
    const int iconRow = staple::SectionIcons::height + iconGap;
    // The strip's height: the icons over the knobs, and the tallest small knob with its name (Mix, with Duck's ring).
    int knobHeight = 0;
    for (auto& k : knobs)
        knobHeight = std::max (knobHeight, k->idealHeight());
    const int rowHeight = iconRow + knobHeight;
    const int wheelColumn = wheel.idealWidth();
    const int sideWidth = 4 * column;
    const int contentWidth = 2 * sideWidth + wheelColumn + 2 * layout::groupGap;

    // eq1's floating shape: the bell slab centred on the bottom, as wide as the strip, the visualizer running on behind
    // its bell (ControlSlab::floatingBounds and displayBottom).
    const auto slabBounds = ControlSlab::floatingBounds (area, contentWidth, rowHeight);
    slab.setBounds (slabBounds);

    // The visualizer, down behind the bell, and the Output meter at its right, ending above the slab.
    auto top = area.withBottom (ControlSlab::displayBottom (slabBounds));
    auto meters = top.removeFromRight (outputMeterWidth).withBottom (slabBounds.getY());
    top.removeFromRight (layout::gap);
    outputLabel.setBounds (meters.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
    output.setBounds (meters);
    picture.setBounds (top);
    // The part of the visualizer the slab covers, which it keeps its picture above; the wheel rises over it.
    picture.setCoveredBottom (top.getBottom() - slabBounds.getY());

    // Freeze, compact, on the visualizer's top bar: a light gap after the View Switch (TimeEffectView::afterSwitch).
    {
        const auto views = picture.viewSwitch().getBounds() + picture.getPosition();
        const int x = plugkit::ui::TimeEffectView::afterSwitch (views.getRight());
        freeze.setBounds (juce::Rectangle<int> (freeze.idealWidth(), PillButton::compactHeight).withPosition (x, views.getCentreY() - PillButton::compactHeight / 2));
    }

    // Narrower than the strip needs, its columns shrink together (never the knobs).
    const auto content = ControlSlab::contentArea (slabBounds);
    const double fit = std::min (1.0, static_cast<double> (content.getWidth()) / contentWidth);
    const auto scaled = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };
    const int nameTop = content.getBottom() - LabelledKnob::labelHeight;
    int x = content.getX();

    // A small knob in its column, its name on the strip's name line.
    const auto place = [&] (LabelledKnob& k) {
        k.setBounds (x, nameTop - k.labelTop(), scaled (column), k.idealHeight());
        x += scaled (column);
    };
    const auto faceOf = [this] (staple::Knob& k) { return getLocalArea (&k, k.getLocalBounds()).toFloat(); };

    // Pre-delay, its name drawn by the body, Sync over it.
    {
        const int side = preDelay.getIdealSize();
        preDelay.setBounds (x + (scaled (column) - side) / 2, nameTop - LabelledKnob::gap - side, side, side);
        preDelayLabel = { x, nameTop, scaled (column), LabelledKnob::labelHeight };
        const auto face = faceOf (preDelay).getCentre();
        const int icon = staple::tokens::sectionIcons::icon;
        sync.setBounds (juce::Rectangle<int> (icon, icon).withCentre ({ juce::roundToInt (face.x),
                                                                        juce::roundToInt (face.y - preDelay.getFaceRadius()) - iconGap - icon / 2 }));
        x += scaled (column);
    }
    for (auto* k : { characterKnob, shimmerKnob, distanceKnob })
        place (*k);
    std::vector<juce::Rectangle<int>> dividers;
    const auto divider = [&] {
        const int middle = x + scaled (layout::groupGap) / 2;
        dividers.push_back (juce::Rectangle<int> (middle, content.getY() + 6, 1, content.getHeight() - 12) - slabBounds.getPosition());
        x += scaled (layout::groupGap);
    };
    divider();

    // The Decay wheel, its name on the name line, rising over the slab's top into the display.
    wheel.setBounds (x + (scaled (wheelColumn) - wheelColumn) / 2, nameTop - wheel.labelTop(), wheelColumn, wheel.idealHeight());
    x += scaled (wheelColumn);
    divider();

    for (auto* k : { toneKnob, lowCutKnob, widthKnob, mixKnob })
        place (*k);
    for (auto [r, k] : { std::pair { shimmerPitchRing.get(), shimmerKnob }, std::pair { duckRing.get(), mixKnob } })
        r->setBounds (getLocalArea (&k->knob(), k->knob().getLocalBounds()));

    // X, power and » over Mix, clear of Duck's ring.
    {
        const auto face = faceOf (mixKnob->knob()).getCentre();
        const int ringTop = juce::roundToInt (face.y) - mixKnob->knob().getIdealSize() / 2;
        duckGateRow.setBounds (juce::Rectangle<int> (staple::SectionIcons::idealWidth(), staple::SectionIcons::height)
                                   .withCentre ({ juce::roundToInt (face.x), ringTop + 4 - staple::SectionIcons::height / 2 }));
    }
    slab.setDividers (std::move (dividers));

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
