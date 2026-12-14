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
constexpr float smallKnob = 44.0f;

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
    duckRing = makeRing (mixHero.knob(), ids::duckId, Fill::fromStart, "Duck, on Mix's ring: dip the space while you play");
    distanceRing = makeRing (sizeHero.knob(), ids::distanceId, Fill::fromStart, "Distance, on Size's ring: near to far");
    shimmerPitchRing = makeRing (shimmerKnob->knob(), ids::shimmerPitchId, Fill::fromStart, "Shimmer Pitch, on Shimmer's ring: interval the tail climbs");
    shimmerPitchRing->textFromValueFunction = [] (double choice) { return intervalNames()[juce::roundToInt (choice)]; };
    shimmerPitchRing->spokenValue = shimmerPitchRing->textFromValueFunction;
    mixHero.addRing (*duckRing);
    sizeHero.addRing (*distanceRing);
    addAndMakeVisible (*shimmerPitchRing);
    preDelayHero.setTopIcons ({ &sync });
    // eq1's row above a Dynamic Band's Gain: X, power, ».
    for (auto* icon : { &clearIcon, &bypassIcon, &openIcon })
    {
        icon->setIconSize (icon == &bypassIcon ? 12.0f : 10.0f);
        icon->setRestColour (colour::text2);
    }
    bypassIcon.setClickingTogglesState (true);
    bypassIcon.setOffLook (true);
    openIcon.onClick = [this] { mixRow.showPanel (mixHero, ! mixRow.isPanelOpen (mixHero), true); };
    clearIcon.onClick = [this] {
        parameter (ids::duckId).setValueNotifyingHost (0.0f);
        parameter (ids::gateId).setValueNotifyingHost (0.0f);
    };
    mixHero.setTopIcons ({ &clearIcon, &bypassIcon, &openIcon });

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
    mixRow.add (mixHero, &duckGate, "Duck & Gate", "Opens Duck and the Gate: dip the space while you play, or stop it with the key");
    mixRow.setSectionOn (
        mixHero, [this] {
            const auto settings = processor.heldSettings();
            return settings.duck > 0.0 || settings.gateOn;
        },
        colour::dynRange);
    heroRow.onWidthChange = [this] { resized(); };
    mixRow.onWidthChange = [this] { resized(); };
    mixRow.onPanelShown = [this] (HeroControl&, bool open) { processor.setDuckGateOpen (open); };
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
    if (processor.duckGateOpen())
        heroRow.showPanel (mixHero, true, false);
    tick (0.0);
}

Body::~Body() = default;

juce::RangedAudioParameter& Body::parameter (const juce::String& id)
{
    auto* found = processor.parameterState().getParameter (id);
    jassert (found != nullptr);
    return *found;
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
    processor.setExpandedView (expanded);
    expandedShown = expanded;
    for (auto* k : { diffusionKnob, widthKnob, modulationKnob })
        k->setVisible (expanded);
    for (auto* k : { sizeKnob, lowDecayKnob, highDecayKnob, holdKnob, distanceKnob })
        k->setVisible (false);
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
    const bool duckGateOn = settings.duck > 0.0 || settings.gateOn || mixRow.isPanelOpen (mixHero);
    for (auto* icon : { &clearIcon, &bypassIcon, &openIcon })
        icon->setVisible (duckGateOn);
    openIcon.setIconRotation (mixRow.isPanelOpen (mixHero) ? juce::MathConstants<float>::pi : 0.0f);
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
    using layout::captionHeight, layout::advancedGap, layout::groupGap;
    auto area = getLocalBounds();
    const bool expanded = isExpanded();
    const int heroHeight = std::max (heroRow.idealHeight(), mixRow.idealHeight());
    const int smallRow = toneKnob->idealHeight();
    // Sync (above Pre-delay's knob, inside the HeroRow, which keeps the knobs' faces under it) and Color's caption on the
    // caption line, the knobs under it with their names on one line along the bottom.
    const int iconRow = std::max (preDelayHero.knobTop(), mixHero.knobTop());
    const int captionRow = std::max (captionHeight, iconRow);
    const int mainRow = captionRow + std::max (heroHeight - iconRow, smallRow);
    const int advancedRow = expanded ? captionHeight + smallRow + advancedGap : 0;
    // The rows' groups at their natural widths: the main row's HeroRow (Decay, Pre-delay and Mix, wider while the Duck
    // & Gate panel is open) and Color; the advanced row's Space, Tail and Gate.
    const std::vector<int> mainGroups { 3 * layout::controlColumn, mixRow.idealWidth(), heroRow.idealWidth() };
    const std::vector<int> advancedGroups { 3 * layout::controlColumn };
    const auto rowWidth = [] (const std::vector<int>& groups) {
        return std::accumulate (groups.begin(), groups.end(), 0) + groupGap * static_cast<int> (groups.size() - 1);
    };
    // eq1's floating shape: the bell slab centred on the bottom, as wide as its rows, the visualizer running on behind
    // its bell (ControlSlab::floatingBounds and displayBottom). Open, it grows up over the visualizer, and only as much
    // wider as the advanced row needs.
    const int contentWidth = expanded ? std::max (rowWidth (mainGroups), rowWidth (advancedGroups)) : rowWidth (mainGroups);
    const auto slabBounds = ControlSlab::floatingBounds (area, contentWidth, advancedRow + mainRow);
    slab.setBounds (slabBounds);

    // The visualizer, down behind the bell, and the Output meter at its right, ending above the slab. The key's level
    // shows in the Gate's fader in the Duck & Gate panel.
    auto top = area.withBottom (ControlSlab::displayBottom (slabBounds));
    auto meters = top.removeFromRight (outputMeterWidth).withBottom (slabBounds.getY());
    top.removeFromRight (layout::gap);
    const auto placeMeter = [&meters] (juce::Component& meter, juce::Component& label, int width) {
        auto strip = meters.removeFromLeft (width);
        label.setBounds (strip.removeFromBottom (plugkit::ui::MeterLabel::lineHeight));
        meter.setBounds (strip);
    };
    placeMeter (output, outputLabel, outputMeterWidth);
    picture.setBounds (top);
    // The part of the visualizer the slab covers, which it keeps its picture above.
    picture.setCoveredBottom (top.getBottom() - slabBounds.getY());

    // Freeze, compact, on the visualizer's top bar: a light gap after the View Switch (TimeEffectView::afterSwitch).
    // The view draws no State Light: Freeze, lit while it holds, already says whether the tail rings or holds.
    {
        const auto views = picture.viewSwitch().getBounds() + picture.getPosition();
        const int x = plugkit::ui::TimeEffectView::afterSwitch (views.getRight());
        freeze.setBounds (juce::Rectangle<int> (freeze.idealWidth(), PillButton::compactHeight).withPosition (x, views.getCentreY() - PillButton::compactHeight / 2));
    }

    auto content = ControlSlab::contentArea (slabBounds);
    std::vector<juce::Rectangle<int>> dividers;
    const auto toSlab = [&slabBounds] (juce::Rectangle<int> r) { return r - slabBounds.getPosition(); };
    words.clear();

    // A row of groups, each keeping its columns, spread evenly across the slab (staple::spreadEvenly), with a hairline
    // in the middle of each space between two groups. Where the window is narrower than a row needs, its widths shrink
    // together (never the knobs). Gives each group's left edge and the scale its widths take.
    const auto spread = [&] (const std::vector<int>& naturalWidths, int top, int height, int inset) {
        const int needed = std::accumulate (naturalWidths.begin(), naturalWidths.end(), 0) + groupGap * static_cast<int> (naturalWidths.size() - 1);
        const double fit = std::min (1.0, static_cast<double> (content.getWidth()) / needed);
        std::vector<int> widths;
        for (const int natural : naturalWidths)
            widths.push_back (static_cast<int> (std::floor (natural * fit)));
        auto lefts = staple::spreadEvenly (content.getWidth(), widths, static_cast<int> (std::floor (groupGap * fit)));
        for (size_t g = 0; g < lefts.size(); ++g)
            lefts[g] += content.getX();
        for (size_t g = 0; g + 1 < lefts.size(); ++g)
        {
            const int middle = (lefts[g] + widths[g] + lefts[g + 1]) / 2;
            dividers.push_back (toSlab ({ middle, top + inset, 1, height - 2 * inset }));
        }
        return std::pair { lefts, fit };
    };

    if (expanded)
    {
        const auto row = content.removeFromTop (advancedRow).withTrimmedBottom (advancedGap);
        const int y = row.getY();
        const auto [lefts, fit] = spread (advancedGroups, y, row.getHeight(), 4);
        const auto w = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };
        const auto caption = [&] (const juce::String& name, int x) { words.push_back ({ name, { x, y, 160, captionHeight }, Words::Kind::caption }); };
        int x = 0;
        const auto place = [&] (LabelledKnob* k, int width = layout::controlColumn) {
            k->setBounds (x, y + captionHeight, w (width), smallRow);
            x += w (width);
        };
        caption ("Texture", x = lefts[0]);
        for (auto* k : { diffusionKnob, widthKnob, modulationKnob })
            place (k);
        // A hairline between the advanced row and the main row.
        dividers.push_back (toSlab ({ content.getX(), content.getY() - advancedGap / 2, content.getWidth(), 1 }));
    }

    const int y = content.getY();
    const auto [lefts, fit] = spread (mainGroups, y, mainRow, 6);
    const auto w = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };
    const int knobTop = y + (mainRow - smallRow);

    // MOCKUP: Color (Tone, Low Cut, Shimmer) | Mix | Pre-delay, Decay, Size.
    int x = lefts[0];
    for (auto* k : { toneKnob, lowCutKnob, shimmerKnob })
    {
        k->setBounds (x, knobTop, w (layout::controlColumn), smallRow);
        x += w (layout::controlColumn);
    }
    mixRow.setBounds (lefts[1], y + mainRow - heroHeight, w (mainGroups[1]), heroHeight);
    heroRow.setBounds (lefts[2], y + mainRow - heroHeight, w (mainGroups[2]), heroHeight);
    if (auto* opener = mixRow.opener (mixHero))
        opener->setVisible (false);
    shimmerPitchRing->setBounds (getLocalArea (&shimmerKnob->knob(), shimmerKnob->knob().getLocalBounds()));

    slab.setDividers (std::move (dividers));
}

} // namespace reverb1
