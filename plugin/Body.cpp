#include "Body.h"

#include "Parameters.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Layout.h"
#include "plugkit/ui/staple/Tokens.h"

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

// Shimmer Pitch's segments, one an interval of shimmerIntervals.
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
      shimmerPitch ("Shimmer Pitch", intervalNames(), [this] (int choice) {
          if (shimmerPitchAttachment != nullptr)
              shimmerPitchAttachment->setValueAsCompleteGesture (static_cast<float> (choice));
      }),
      duckGate (parameterRanges::gateThresholdDb.low, parameterRanges::gateThresholdDb.high, "Duck", "Duck", "Gate Release", "Release"),
      keyChip (parameter (ids::keySourceId), p.session().editHistory(), {})
{
    setName ("Body");
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&output),
                                static_cast<juce::Component*> (&outputLabel), static_cast<juce::Component*> (&slab),
                                static_cast<juce::Component*> (&heroRow), static_cast<juce::Component*> (&sync),
                                static_cast<juce::Component*> (&freeze), static_cast<juce::Component*> (&shimmerPitch) })
        addAndMakeVisible (*c);

    // The heroes' knobs carry their parameters' names, as the small knobs do, so a screen reader and a test find them
    // by it; the Pre-delay knob's follows the parameter it sets (attachPreDelay).
    for (auto [hero, id] : { std::pair { &decayHero, ids::decayId }, std::pair { &mixHero, ids::mixId } })
    {
        const auto name = parameter (id).getName (64);
        hero->knob().setName (name);
        hero->knob().setTitle (name);
    }

    toneKnob = &addKnob (ids::toneId, "Tone", "Dark to bright");
    distanceKnob = &addKnob (ids::distanceId, "Distance", "Near to far");
    shimmerKnob = &addKnob (ids::shimmerId, "Shimmer", "Rising octaves");
    sizeKnob = &addKnob (ids::sizeId, "Size", "Room size");
    lowCutKnob = &addKnob (ids::lowCutId, "Low Cut", "Thin the space");
    diffusionKnob = &addKnob (ids::diffusionId, "Diffusion", "Echoes to wash");
    widthKnob = &addKnob (ids::widthId, "Width", "Stereo size");
    lowDecayKnob = &addKnob (ids::lowDecayId, "Low Decay", "Bass length");
    highDecayKnob = &addKnob (ids::highDecayId, "High Decay", "Treble length");
    modulationKnob = &addKnob (ids::modulationId, "Modulation", "Movement");
    holdKnob = &addKnob (ids::gateHoldId, "Hold", "Stays open");
    holdKnob->setAccent (colour::dynRange);

    shimmerPitchAttachment = std::make_unique<juce::ParameterAttachment> (parameter (ids::shimmerPitchId), [this] (float value) {
        shimmerPitch.setChosen (juce::roundToInt (value));
    });
    shimmerPitchAttachment->sendInitialUpdate();
    // What each control does shows in the help strip under the footer, as every knob's hint does (staple::setHelp), so
    // nothing in the body pops up a tooltip of its own.
    staple::setHelp (shimmerPitch, "Interval the tail climbs", "Shimmer Pitch");

    sync.setClickingTogglesState (true);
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
    for (auto* hero : { &decayHero, &preDelayHero })
        heroRow.add (*hero);
    heroRow.add (mixHero, &duckGate, "Duck & Gate", "Opens Duck and the Gate: dip the space while you play, or stop it with the key");
    heroRow.setSectionOn (
        mixHero, [this] {
            const auto settings = processor.heldSettings();
            return settings.duck > 0.0 || settings.gateOn;
        },
        colour::dynRange);
    heroRow.onWidthChange = [this] { resized(); };
    heroRow.onPanelShown = [this] (HeroControl&, bool open) { processor.setDuckGateOpen (open); };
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
    const std::tuple<staple::Knob*, const char*, const char*> panelKnobs[] = {
        { &duckGate.firstKnob(), ids::duckId, "Dip while you play" },
        { &duckGate.secondKnob(), ids::gateReleaseId, "How fast it closes" },
    };
    for (const auto& [dial, id, help] : panelKnobs)
    {
        dial->setBipolar (false);
        const juce::String parameterId (id);
        dial->setName (parameter (parameterId).getName (64));
        dial->setTitle (parameter (parameterId).getName (64));
        staple::setHelp (*dial, help, parameter (parameterId).getName (64));
    }
    duckAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::duckId), duckGate.firstKnob());
    releaseAttachment = std::make_unique<juce::SliderParameterAttachment> (parameter (ids::gateReleaseId), duckGate.secondKnob());
    for (const auto& [dial, id, help] : panelKnobs)
    {
        const juce::String parameterId (id);
        dial->textFromValueFunction = [parameterId] (double plain) { return readoutText (parameterId, plain); };
    }

    // Tab goes as the eye does: the view and Freeze on its top bar, Sync, the main row left to right (the HeroRow orders
    // its knobs, Mix's » and the open panel inside it), then the advanced row.
    // The footer's Advanced, which opens it, is the footer's.
    int order = 0;
    for (juce::Component* c : { static_cast<juce::Component*> (&picture), static_cast<juce::Component*> (&freeze),
                                static_cast<juce::Component*> (&sync), static_cast<juce::Component*> (&heroRow),
                                static_cast<juce::Component*> (&toneKnob->knob()),
                                static_cast<juce::Component*> (&distanceKnob->knob()), static_cast<juce::Component*> (&shimmerKnob->knob()),
                                static_cast<juce::Component*> (&sizeKnob->knob()),
                                static_cast<juce::Component*> (&lowCutKnob->knob()), static_cast<juce::Component*> (&diffusionKnob->knob()),
                                static_cast<juce::Component*> (&widthKnob->knob()), static_cast<juce::Component*> (&lowDecayKnob->knob()),
                                static_cast<juce::Component*> (&highDecayKnob->knob()), static_cast<juce::Component*> (&modulationKnob->knob()),
                                static_cast<juce::Component*> (&shimmerPitch), static_cast<juce::Component*> (&holdKnob->knob()) })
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
    preDelayAttachedTo = id;
}

bool Body::isExpanded() const { return processor.expandedView(); }

void Body::setExpanded (bool expanded)
{
    processor.setExpandedView (expanded);
    expandedShown = expanded;
    for (auto* k : { sizeKnob, lowCutKnob, diffusionKnob, widthKnob, lowDecayKnob, highDecayKnob, modulationKnob, holdKnob })
        k->setVisible (expanded);
    shimmerPitch.setVisible (expanded);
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
    const int heroHeight = heroRow.idealHeight();
    const int smallRow = toneKnob->idealHeight();
    // Sync and Color's caption on the caption line, the knobs under it with their names on one line along the bottom.
    const int captionRow = std::max (captionHeight, syncHeight);
    const int mainRow = captionRow + std::max (heroHeight, smallRow);
    const int advancedRow = expanded ? captionHeight + smallRow + advancedGap : 0;
    // The rows' groups at their natural widths: the main row's HeroRow (Decay, Pre-delay and Mix, wider while the Duck
    // & Gate panel is open) and Color; the advanced row's Space, Tail and Gate.
    const std::vector<int> mainGroups { heroRow.idealWidth(), 3 * layout::controlColumn };
    const std::vector<int> advancedGroups { 4 * layout::controlColumn, 3 * layout::controlColumn + shimmerPitchWidth, layout::controlColumn };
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
        caption ("Space", x = lefts[0]);
        for (auto* k : { sizeKnob, lowCutKnob, diffusionKnob, widthKnob })
            place (k);
        caption ("Tail", x = lefts[1]);
        for (auto* k : { lowDecayKnob, highDecayKnob, modulationKnob })
            place (k);
        {
            // Shimmer Pitch: the switch level with the knobs' faces, and its name under it on their names' line.
            const juce::Rectangle<int> slot (x, y + captionHeight, w (shimmerPitchWidth), smallRow);
            const int face = slot.getY() + lowCutKnob->knob().getIdealSize() / 2;
            const int switchWidth = std::min (slot.getWidth() - 8, shimmerPitch.idealWidth());
            shimmerPitch.setBounds (juce::Rectangle<int> (switchWidth, SegmentedSwitch::height).withCentre ({ slot.getCentreX(), face }));
            words.push_back ({ "Shimmer Pitch", slot.withTrimmedTop (lowCutKnob->labelTop()).withHeight (LabelledKnob::labelHeight), Words::Kind::label });
        }
        caption ("Gate", x = lefts[2]);
        place (holdKnob);
        // A hairline between the advanced row and the main row.
        dividers.push_back (toSlab ({ content.getX(), content.getY() - advancedGap / 2, content.getWidth(), 1 }));
    }

    const int y = content.getY();
    const auto [lefts, fit] = spread (mainGroups, y, mainRow, 6);
    const auto w = [fit] (int natural) { return static_cast<int> (std::floor (natural * fit)); };
    const auto caption = [&] (const juce::String& name, int x) { words.push_back ({ name, { x + 6, y, 200, captionHeight }, Words::Kind::caption }); };
    const int knobTop = y + (mainRow - smallRow);

    // Decay, Pre-delay and Mix in the HeroRow, their names on the row's name line.
    int x = lefts[0];
    heroRow.setBounds (x, y + mainRow - heroHeight, w (mainGroups[0]), heroHeight);
    {
        // Sync, a small pill on the caption line over Pre-delay, centred on it (the 92 px column leaves no room right
        // of its name).
        const auto hero = getLocalArea (&heroRow, preDelayHero.getBounds());
        sync.setBounds (juce::Rectangle<int> (syncWidth, syncHeight).withCentre ({ hero.getCentreX(), y + captionRow / 2 }));
    }
    caption ("Color", x = lefts[1]);
    for (auto* k : { toneKnob, distanceKnob, shimmerKnob })
    {
        k->setBounds (x, knobTop, w (layout::controlColumn), smallRow);
        x += w (layout::controlColumn);
    }

    slab.setDividers (std::move (dividers));
}

} // namespace reverb1
