#include "Body.h"

#include "plugkit/ui/staple/controls/ParseValue.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Tokens.h"
#include "plugkit/ui/staple/controls/ParseValue.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <tuple>

namespace reverb1
{

namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;
namespace layout = staple::tokens::layout;
namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
using View = PluginProcessor::View;

namespace
{
constexpr float smallKnob = 38.0f;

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
} // namespace

Body::Body (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      picture (p),
      output (p),
      decayHero ("Decay", "How long it rings", staple::tokens::knob::gain),
      preDelayHero ("Pre-delay", preDelayHint, staple::tokens::knob::gain),
      mixHero ("Mix", "How much space you hear", staple::tokens::knob::gain),
      decayAttachment (parameter (ids::decayId), decayHero.knob()),
      mixAttachment (parameter (ids::mixId), mixHero.knob()),
      sizeHero ("Size", "Room size", staple::tokens::knob::gain),
      sizeAttachment (parameter (ids::sizeId), sizeHero.knob()),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Gate Release", "Release", "Unused", ""),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&heroRow), static_cast<juce::Component*> (&mixRow),
                                static_cast<juce::Component*> (&freeze) })
        addAndMakeVisible (*c);

    // The heroes' knobs carry their parameters' names, as the small knobs do, so a screen reader and a test find them
    // by it; the Pre-delay knob's follows the parameter it sets (attachPreDelay).
    for (auto [hero, id] : { std::pair { &decayHero, ids::decayId }, std::pair { &mixHero, ids::mixId }, std::pair { &sizeHero, ids::sizeId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
    }

    toneKnob = &addKnob (ids::toneId, "Tone", "Dark to bright");
    distanceKnob = &addKnob (ids::distanceId, "Distance", "Near to far");
    shimmerKnob = &addKnob (ids::shimmerId, "Shimmer", "Rising octaves");
    sizeKnob = &addKnob (ids::sizeId, "Size (old)", "Room size");
    sizeKnob->setVisible (false);
    lowCutKnob = &addKnob (ids::lowCutId, "Low Cut", "Thin the space");
    preDelayKnob = &addKnob (ids::preDelayId, "Pre-delay", preDelayHint);
    characterKnob = &addKnob (ids::modulationId, "Character", "Clean to lively to chorus (stands in for a new macro)");
    decayKnob = &addKnobSized (ids::decayId, "", "How long it rings", 86.0f);
    sizeSatellite = &addKnobSized (ids::sizeId, "", "Room size", 32.0f);
    toneMedium = &addKnobSized (ids::toneId, "Tone", "Dark to bright", 42.0f);
    distanceMedium = &addKnobSized (ids::distanceId, "Distance", "Near to far", 42.0f);
    mixKnob = &addKnob (ids::mixId, "Mix", "How much space you hear");
    decayKnob->knob().textFromValueFunction = nullptr;
    diffusionKnob = &addKnob (ids::diffusionId, "Diffusion", "Echoes to wash");
    widthKnob = &addKnob (ids::widthId, "Width", "Stereo size");
    lowDecayKnob = &addKnob (ids::lowDecayId, "Low Decay", "Bass length");
    highDecayKnob = &addKnob (ids::highDecayId, "High Decay", "Treble length");
    modulationKnob = &addKnob (ids::modulationId, "Modulation", "Movement");
    holdKnob = &addKnob (ids::gateHoldId, "Hold", "Stays open");
    holdKnob->setAccent (colour::dynRange);

    // The multi-function knobs: Width on Mix's ring, Low Cut on Tone's (the band the space keeps), Shimmer Pitch on
    // Shimmer's (a detent per interval) and Diffusion on Size's, each read as its readout says.
    const auto makeRing = [this] (staple::Knob& dial, const char* id, staple::ParameterRing::Fill fill, const juce::String& help) {
        auto made = std::make_unique<staple::ParameterRing> (dial, parameter (id), fill);
        const juce::String parameterId (id);
        if (! made->isStepped())
        {
            made->textFromValueFunction = [parameterId] (double plain) { return readoutText (parameterId, plain); };
            made->spokenValue = made->textFromValueFunction;
        }
        // What each control does shows in the help strip under the footer, as every knob's hint does (staple::setHelp),
        // so nothing in the body pops up a tooltip of its own.
        staple::setHelp (*made, help, parameter (id).getName (64));
        return made;
    };
    using Fill = staple::ParameterRing::Fill;
    duckRing = makeRing (mixKnob->knob(), ids::duckId, Fill::fromStart, "Duck, on Mix's ring: dip the space while you play");
    distanceRing = makeRing (sizeHero.knob(), ids::distanceId, Fill::fromStart, "Distance, on Size's ring: near to far");
    shimmerPitchRing = makeRing (shimmerKnob->knob(), ids::shimmerPitchId, Fill::fromStart, "Shimmer Pitch, on Shimmer's ring: interval the tail climbs");
    shimmerPitchRing->textFromValueFunction = [] (double choice) { return intervalNames()[juce::roundToInt (choice)]; };
    shimmerPitchRing->spokenValue = shimmerPitchRing->textFromValueFunction;
    addAndMakeVisible (*duckRing);
    sizeHero.addRing (*distanceRing);
    addAndMakeVisible (*shimmerPitchRing);
    addAndMakeVisible (sync);
    // eq1's row above a Dynamic Band's Gain: X, power, ».
    for (auto* icon : { &clearIcon, &bypassIcon, &openIcon })
    {
        icon->setIconSize (icon == &bypassIcon ? 12.0f : 10.0f);
        icon->setRestColour (colour::text2);
    }
    bypassIcon.setClickingTogglesState (true);
    bypassIcon.setOffLook (true);
    // MOCKUP v4: Duck & Gate opens as a card over the display, above Mix, so the strip never widens.
    openIcon.onClick = [this] {
        duckGate.setVisible (! duckGate.isVisible());
        resized();
    };
    clearIcon.onClick = [this] {
        parameter (ids::duckId).setValueNotifyingHost (0.0f);
        parameter (ids::gateId).setValueNotifyingHost (0.0f);
    };
    for (auto* icon : { &clearIcon, &bypassIcon, &openIcon })
        addChildComponent (*icon);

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
    gateOn.setClickingTogglesState (true);
    gateOn.setTitle ("Gate");
    staple::setHelp (gateOn, "Turns the Gate on or off", "Gate");
    gateOn.setLitColour (colour::dynRange);
    gateAttachment = std::make_unique<juce::ButtonParameterAttachment> (parameter (ids::gateId), gateOn);

    // Decay, Pre-delay and Mix in plugkit's HeroRow, with Duck & Gate as eq1's slide-out panel on Mix, as delay1's: the
    // Gate's threshold fader over the key's level, its on switch at the top, the Key choice under it, and Duck and the
    // Gate's release as the panel's knobs. Its » lights while Duck is up or the Gate is on, closed or open.
    for (auto* hero : { &preDelayHero, &decayHero, &sizeHero })
        heroRow.add (*hero);
    addChildComponent (duckGate);
    heroRow.setSectionOn (
        decayHero, [this] {
            const auto settings = processor.heldSettings();
            return settings.duck > 0.0 || settings.gateOn;
        },
        colour::dynRange);
    heroRow.onWidthChange = [this] { resized(); };
    mixRow.onWidthChange = [this] { resized(); };

    auto& fader = duckGate.threshold();
    gateThresholdAttachment = std::make_unique<staple::ThresholdAttachment> (fader, parameter (ids::gateThresholdId), nullptr,
                                                                            &processor.session().editHistory());
    fader.readLevel = [this] { return keyDb; };
    fader.setAuto ("Auto", "A");
    fader.setName (parameter (ids::gateThresholdId).getName (64));
    fader.setTitle (parameter (ids::gateThresholdId).getName (64));
    staple::setHelp (fader, "Stop with the key: the space stops when the key falls under this. The bar is the key's level", "Gate Threshold");
    duckGate.setIcons (nullptr, &gateOn);
    duckGate.setMiddle (&keyChip);
    staple::setHelp (keyChip, "What Duck and the Gate listen to: your input, or a sidechain from your DAW", "Key");
    duckGate.setAccentColour (colour::dynRange);
    duckGate.setKnobs (staple::SlideOutPanel::Knobs::oneWithRing);
    const std::tuple<staple::Knob*, const char*, const char*> panelKnobs[] = {
        { &duckGate.firstKnob(), ids::gateReleaseId, "How fast it closes" },
    };
    for (const auto& [dial, id, help] : panelKnobs)
    {
        dial->setBipolar (false);
        const juce::String parameterId (id);
        dial->setName (parameter (parameterId).getName (64));
        dial->setTitle (parameter (parameterId).getName (64));
        staple::setHelp (*dial, help, parameter (parameterId).getName (64));
    }
    releaseAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::gateReleaseId), duckGate.firstKnob());
    // Hold on Release's ring, as comp1's Release with Hold.
    widthRing = makeRing (duckGate.firstKnob(), ids::gateHoldId, Fill::fromStart, "Hold, on Release's ring: stays open");
    duckGate.addRing (*widthRing);
    for (const auto& [dial, id, help] : panelKnobs)
    {
        const juce::String parameterId (id);
        dial->textFromValueFunction = [parameterId] (double plain) { return readoutText (parameterId, plain); };
    }

    // Tab goes as the eye does: the view and Freeze on its top bar, the main row left to right (the HeroRow orders its
    // knobs, Sync over Pre-delay, Mix's ring, » and the open panel inside it), each small knob before its ring, then the
    // advanced row. The footer's Advanced, which opens it, is the footer's.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (toneKnob), static_cast<juce::Component*> (lowCutKnob),
                                static_cast<juce::Component*> (shimmerKnob), static_cast<juce::Component*> (shimmerPitchRing.get()),
                                static_cast<juce::Component*> (&mixRow), static_cast<juce::Component*> (&heroRow),
                                static_cast<juce::Component*> (diffusionKnob), static_cast<juce::Component*> (widthKnob),
                                static_cast<juce::Component*> (modulationKnob) })
        c->setExplicitFocusOrder (++order);

    picture.onViewPicked = [this] (int choice) { setView (viewAt (choice)); };
    attachPreDelay (processor.heldSettings());
    setView (processor.view());
    setExpanded (processor.expandedView());

    tick (0.0);
}

Body::~Body() = default;

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
}

LabelledKnob& Body::addKnobSized (const juce::String& parameterId, const juce::String& label, const juce::String& hint, float diameter)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, diameter,
                                                     [parameterId] (double plain) { return readoutText (parameterId, plain); }, hint));
    addAndMakeVisible (*knobs.back());
    return *knobs.back();
}

void Body::mouseDown (const juce::MouseEvent& e)
{
    for (const auto& [area, index] : spaceMarks)
        if (area.contains (e.getPosition()))
        {
            auto& p = parameter (ids::spaceId);
            p.setValueNotifyingHost (p.convertTo0to1 (static_cast<float> (index)));
            repaint();
        }
}

LabelledKnob& Body::addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint)
{
    knobs.push_back (std::make_unique<LabelledKnob> (parameter (parameterId), label, smallKnob,
                                                     [parameterId] (double plain) { return readoutText (parameterId, plain); }, hint));
    addAndMakeVisible (*knobs.back());
    return *knobs.back();
}

staple::ParameterRing& Body::ring (const juce::String& parameterId)
{
    if (parameterId == ids::widthId)
        return *widthRing;
    if (parameterId == ids::lowCutId)
        return *lowCutRing;
    if (parameterId == ids::shimmerPitchId)
        return *shimmerPitchRing;
    jassert (parameterId == ids::diffusionId);
    return *diffusionRing;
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

void Body::attachPreDelay (const Settings& settings)
{
    const juce::String id = settings.preDelaySync ? ids::preDelayNoteId : ids::preDelayId;
    if (id == preDelayAttachedTo)
        return;
    preDelayAttachment.reset();
    auto& p = parameter (id);
    auto& dial = preDelayHero.knob();
    dial.setName (p.getName (64));
    dial.setTitle (p.getName (64));
    preDelayAttachment = std::make_unique<juce::SliderParameterAttachment> (p, dial);
    // While Sync is on, a note typed into Pre-delay reads as plugkit's ParseValue reads one ("1/8", "1/4d", "1/8t", or a
    // bare "d" or "t" for the current note dotted or as a triplet), held to reverb1's 1/64 to 1/2; anything else as
    // the parameter's own text.
    if (settings.preDelaySync)
        dial.valueFromTextFunction = [&p, &dial] (const juce::String& text) {
            const auto current = plugkit::noteValueAt (juce::roundToInt (dial.getValue()), noteValueCount);
            if (const auto typed = staple::parseNoteValue (text, current))
                return static_cast<double> (plugkit::noteValueIndex (*typed, noteValueCount));
            return static_cast<double> (p.convertFrom0to1 (p.getValueForText (text)));
        };
    preDelayAttachedTo = id;
}

bool Body::isExpanded() const { return processor.expandedView(); }

void Body::setExpanded (bool expanded)
{
    processor.setExpandedView (false);
    expandedShown = false;
    juce::ignoreUnused (expanded);
    for (auto* k : { sizeKnob, lowDecayKnob, highDecayKnob, holdKnob, distanceKnob, toneKnob, diffusionKnob, modulationKnob })
        k->setVisible (false);
    heroRow.setVisible (false);
    mixRow.setVisible (false);
    resized();
    repaint();
    if (onExpandedChange)
        onExpandedChange (expanded);
}

View Body::view() const { return processor.view(); }

void Body::setView (View v)
{
    processor.setView (v);
    picture.setView (v);
}

void Body::tick (double seconds)
{
    // A restored session can change the view and open or close the advanced row.
    if (expandedShown != processor.expandedView())
        setExpanded (processor.expandedView());
    if (picture.viewSwitch().chosen() != static_cast<int> (processor.view()))
        setView (processor.view());

    const auto levels = processor.readLevels();
    picture.update (levels, seconds);
    keyDb = levels.keyDb;

    const auto settings = processor.heldSettings();
    if (freeze.getToggleState() != settings.freeze)
        freeze.setToggleState (settings.freeze, juce::dontSendNotification);
    attachPreDelay (settings);
    // MOCKUP: X, power and » show while Duck & Gate does anything (or its panel is open), as eq1's on a Dynamic Band.
    const bool duckGateOn = settings.duck > 0.0 || settings.gateOn || duckGate.isVisible();
    for (auto* icon : { &clearIcon, &bypassIcon, &openIcon })
        icon->setVisible (duckGateOn);
    openIcon.setIconRotation (duckGate.isVisible() ? -juce::MathConstants<float>::halfPi : juce::MathConstants<float>::halfPi * 0.0f);
    decayHero.setValueText (decayReadout (settings.decaySeconds));
    preDelayHero.setValueText (settings.preDelaySync ? valueText::noteValue (settings.preDelayNote) : valueText::time (settings.preDelayMs));
    mixHero.setValueText (readoutText (ids::mixId, settings.mix * parameters::percent));

    // What does nothing now is greyed: the Gate's Hold, and its fader and Release in the panel, while it is off.
    holdKnob->setAccent (settings.gateOn ? colour::dynRange : colour::text3.withMultipliedAlpha (staple::tokens::readout::offAlpha));
    for (juce::Component* c : { static_cast<juce::Component*> (&duckGate.threshold()), static_cast<juce::Component*> (&duckGate.secondKnob()) })
        if (c->isEnabled() != settings.gateOn)
            c->setEnabled (settings.gateOn);
    if (! (settings == shown))
    {
        for (auto& k : knobs)
            k->repaint();
        shown = settings;
    }
}

void Body::paintOverChildren (juce::Graphics& g)
{
    {
        const auto chosen = juce::roundToInt (parameter (ids::spaceId).convertFrom0to1 (parameter (ids::spaceId).getValue()));
        const char* names[] = { "Room", "Chamber", "Hall", "Plate" };
        for (const auto& [area, index] : spaceMarks)
        {
            const bool on = index == chosen;
            g.setColour (on ? colour::curveMain : staple::tokens::readout::hint);
            const float d = on ? 7.0f : 4.0f;
            g.fillEllipse (area.toFloat().withSizeKeepingCentre (d, d));
        }
        // The decay time in Decay's face, always shown.
        const auto face = getLocalArea (&decayKnob->knob(), decayKnob->knob().getLocalBounds()).toFloat();
        g.setColour (colour::curveMain);
        g.setFont (staple::readoutLabelFont().withHeight (19.0f));
        g.drawText (decayReadout (shown.decaySeconds), face.withSizeKeepingCentre (80.0f, 26.0f).translated (0.0f, 5.0f), juce::Justification::centred, false);
        // The Space it plays, small over the time.
        g.setFont (staple::readoutLabelFont().withHeight (11.0f));
        g.setColour (staple::tokens::readout::label);
        g.drawText (juce::String (names[juce::jlimit (0, 3, chosen)]).toUpperCase(), face.withSizeKeepingCentre (80.0f, 12.0f).translated (0.0f, -13.0f),
                    juce::Justification::centred, false);
        // Size's value in its face.
        const auto satellite = getLocalArea (&sizeSatellite->knob(), sizeSatellite->knob().getLocalBounds()).toFloat();
        g.setFont (staple::readoutLabelFont().withHeight (8.5f));
        g.setColour (staple::tokens::readout::label);
        g.drawText ("SIZE", satellite.withSizeKeepingCentre (40.0f, 12.0f), juce::Justification::centred, false);
    }
    for (const auto& w : words)
    {
        if (w.kind == Words::Kind::caption)
        {
            g.setFont (staple::captionFont());
            g.setColour (colour::curveMain);
            g.drawText (w.text.toUpperCase(), w.area, juce::Justification::centredLeft, false);
        }
        else if (w.kind == Words::Kind::label)
        {
            g.setFont (staple::readoutLabelFont());
            g.setColour (staple::tokens::readout::label);
            g.drawText (w.text, w.area, juce::Justification::centred, false);
        }
        else
        {
            g.setFont (staple::readoutLabelFont());
            g.setColour (staple::tokens::readout::hint);
            g.drawFittedText (w.text, w.area, juce::Justification::centred, 7, 1.0f);
        }
    }
}

void Body::resized()
{
    // MOCKUP v4 (Pat, Dec 14: as compact as Pro-R 2): a thin strip across the window, every knob small and even, the
    // Decay wheel in the middle rising into the display through the slab's bell, toggles small above their knobs, and
    // Duck & Gate as a card over the display. The display gets the rest.
    auto area = getLocalBounds();
    const int iconRow = 14;
    // Laid out by the faces, not the knobs' bounds (which keep room for a ring): the toggles, a face, its name.
    const int labelPart = toneMedium->idealHeight() - toneMedium->knob().getIdealSize();
    const int rowHeight = iconRow + 30 + 42 + labelPart;
    const int contentWidth = area.getWidth() - 160;
    const auto slabBounds = ControlSlab::floatingBounds (area, contentWidth, rowHeight);
    slab.setBounds (slabBounds);

    auto top = area.withBottom (ControlSlab::displayBottom (slabBounds));
    auto meters = top.removeFromRight (outputMeterWidth).withBottom (slabBounds.getY());
    top.removeFromRight (layout::gap);
    outputLabel.setBounds (meters.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
    output.setBounds (meters);
    picture.setBounds (top);
    picture.setCoveredBottom (top.getBottom() - slabBounds.getY());
    {
        const auto views = picture.viewSwitch().getBounds() + picture.getPosition();
        const int x = plugkit::ui::TimeEffectView::afterSwitch (views.getRight());
        freeze.setBounds (juce::Rectangle<int> (freeze.idealWidth(), PillButton::compactHeight).withPosition (x, views.getCentreY() - PillButton::compactHeight / 2));
    }

    auto content = ControlSlab::contentArea (slabBounds);
    words.clear();
    const int bottom = content.getY() + rowHeight;
    const int centreWidth = 170;
    auto left = content.withWidth ((content.getWidth() - centreWidth) / 2);
    auto right = content.withLeft (left.getRight() + centreWidth);
    const auto spreadKnobs = [&] (juce::Rectangle<int> band, std::initializer_list<LabelledKnob*> ks) {
        const int column = band.getWidth() / static_cast<int> (ks.size());
        int x = band.getX();
        for (auto* k : ks)
        {
            k->setBounds (x, bottom - k->idealHeight(), column, k->idealHeight());
            x += column;
        }
    };
    spreadKnobs (left, { preDelayKnob, characterKnob, shimmerKnob, distanceMedium });
    spreadKnobs (right, { toneMedium, lowCutKnob, widthKnob, mixKnob });
    shimmerPitchRing->setBounds (getLocalArea (&shimmerKnob->knob(), shimmerKnob->knob().getLocalBounds()));
    duckRing->setBounds (getLocalArea (&mixKnob->knob(), mixKnob->knob().getLocalBounds()));
    const auto faceOf = [this] (LabelledKnob* k) { return getLocalArea (&k->knob(), k->knob().getLocalBounds()); };
    {
        const auto face = faceOf (preDelayKnob);
        sync.setBounds (juce::Rectangle<int> (18, 18).withCentre ({ face.getCentreX(), face.getCentreY() - 21 - 14 }));
    }
    {
        const auto face = faceOf (mixKnob);
        int x = face.getCentreX() - (3 * 16 + 2 * 6) / 2;
        for (auto* icon : { &clearIcon, &bypassIcon, &openIcon })
        {
            icon->setBounds (x, face.getCentreY() - 21 - 22, 16, 16);
            x += 22;
        }
        if (duckGate.isVisible())
        {
            const int w = duckGate.idealWidth(), h = staple::tokens::slideOut::height;
            duckGate.setBounds (juce::Rectangle<int> (w, h).withPosition (std::min (face.getCentreX() - w / 2, picture.getRight() - w - 12),
                                                                          slabBounds.getY() - h - 12));
            duckGate.toFront (false);
        }
    }

    // Decay in the middle, its name on the strip's name line, the wheel rising into the display.
    const int wheelX = left.getRight();
    // Its face rises out of the strip into the display; its name stays on the strip's name line.
    decayKnob->setBounds (wheelX, bottom - decayKnob->idealHeight() - 30, centreWidth, decayKnob->idealHeight());
    const auto face = faceOf (decayKnob);
    {
        const auto nameArea = mixKnob->getBounds();
        words.push_back ({ "Decay", { wheelX, nameArea.getBottom() - labelPart + 4, centreWidth, labelPart - 4 }, Words::Kind::label });
    }
    const float r = 43.0f;
    {
        const int side = sizeSatellite->knob().getIdealSize();
        const auto at = face.toFloat().getCentre().getPointOnCircumference (r + 16.0f * 0.6f, 0.80f);
        sizeSatellite->setBounds (juce::Rectangle<int> (side, side).withCentre (at.toInt()));
        sizeSatellite->toFront (false);
    }
    spaceMarks.clear();
    {
        const auto c = face.toFloat().getCentre();
        const float angles[] = { -2.0f, -1.45f, -0.9f, -0.35f };
        for (int i = 0; i < 4; ++i)
            spaceMarks.push_back ({ juce::Rectangle<int> (14, 14).withCentre (c.getPointOnCircumference (r + 9.0f, angles[i]).toInt()), i });
    }
    slab.setDividers ({});
}

} // namespace reverb1
