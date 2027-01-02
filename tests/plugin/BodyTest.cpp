// The editor's body: the strip's controls (the Decay wheel with Size and the Space on it), each on its host parameter
// and titled for a screen reader; no Advanced; Gate over Width and its card; the Pre-delay knob following
// Sync; the visualizer's view, kept with the session but in no Preset and no undo step, the view staying as a Preset loads; the Gate reading Off while off; the
// preset bar's modified mark; the Key meter and its Gate Threshold line; the visualizer's drags
// (Pre-delay, Tone and Decay in Tail; Size and Distance in Room; Pre-delay, Decay and Width in Field); Freeze's tint,
// caption, with no state light; Duck's band; no Space name in the corner; the missing-Sidechain message; the level feed; Tab's order;
// and the snapshots.

#include "Parameters.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/KeyMeter.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/FooterReadout.h"
#include "plugkit/ui/PresetBar.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/LookAndFeel.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <set>

using Catch::Matchers::WithinAbs;
using Editor = harness::OpenEditor<host::TemporaryProcessor>;
namespace ids = reverb1::parameters;
using View = reverb1::PluginProcessor::View;

namespace
{

reverb1::PluginEditor& editorOf (Editor& host) { return dynamic_cast<reverb1::PluginEditor&> (*host.editor); }
reverb1::Body& bodyOf (Editor& host) { return editorOf (host).body(); }

const juce::String minus = juce::String::fromUTF8 ("\xe2\x88\x92");
const juce::String dot = juce::String::fromUTF8 (" \xc2\xb7 ");

// A Note Value's choice, as its host parameter holds it.
float noteChoice (plugkit::NoteLength length, plugkit::NoteFeel feel = plugkit::NoteFeel::straight)
{
    return static_cast<float> (plugkit::noteValueIndex ({ length, feel }, reverb1::noteValueCount));
}

// A press and a release at the centre of target, as the mouse makes them (Button's own are protected).
void click (juce::Component& target)
{
    const auto at = target.getLocalBounds().toFloat().getCentre();
    target.mouseDown (harness::mouseEvent (target, at, juce::ModifierKeys::leftButtonModifier, at));
    target.mouseUp (harness::mouseEvent (target, at, {}, at));
}

// A drag on target from one point to another: one press, one move and one release.
void drag (juce::Component& target, juce::Point<float> from, juce::Point<float> to)
{
    target.mouseDown (harness::mouseEvent (target, from, juce::ModifierKeys::leftButtonModifier, from));
    target.mouseDrag (harness::mouseEvent (target, to, juce::ModifierKeys::leftButtonModifier, from));
    target.mouseUp (harness::mouseEvent (target, to, {}, from));
}

// Waits until the visualizer's span has eased onto one of its steps, so a drag lands where the picture stands.
void settleSpan (Editor& host)
{
    host.settle (200);
    host.settleUntil ([&] {
        const double span = bodyOf (host).visualizer().span();
        return std::find (std::begin (reverb1::Visualizer::spanSteps), std::end (reverb1::Visualizer::spanSteps), span)
               != std::end (reverb1::Visualizer::spanSteps);
    });
}

// Plays seconds of hits into the main input as a host would, block by block: every 0.5 s a 440 Hz tone at -6 dBFS that
// dies away over a tenth of a second, with a 60 Hz tone at sidechain (a gain) on the Sidechain. Each 20 ms block lets
// the editor's tick take the level feed as it comes.
void playHits (Editor& host, double seconds, double sidechain = 0.0)
{
    constexpr int block = 960;
    host.processor.prepareToPlay (48000.0, block);
    const int mainChannels = host.processor.getMainBusNumInputChannels();
    const int keyChannels = host.processor.getChannelCountOfBus (true, 1);
    juce::AudioBuffer<float> buffer (std::max (host.processor.getTotalNumInputChannels(), host.processor.getTotalNumOutputChannels()), block);
    juce::MidiBuffer midi;
    for (int b = 0, n = 0; b < static_cast<int> (seconds * 50.0); ++b)
    {
        buffer.clear();
        for (int i = 0; i < block; ++i, ++n)
        {
            const double t = n / 48000.0;
            const double hit = 0.5 * std::exp (-std::fmod (t, 0.5) / 0.1) * std::sin (2.0 * std::numbers::pi * 440.0 * t);
            const double key = sidechain * std::sin (2.0 * std::numbers::pi * 60.0 * t);
            for (int ch = 0; ch < mainChannels; ++ch)
                buffer.setSample (ch, i, static_cast<float> (hit));
            for (int ch = 0; ch < keyChannels; ++ch)
                buffer.setSample (mainChannels + ch, i, static_cast<float> (key));
        }
        host.processor.processBlock (buffer, midi);
        host.settle (20);
    }
}

// Closes the editor and opens a new one on the same processor, as a host does.
void reopen (Editor& host)
{
    host.editor.reset (host.processor.createEditor());
    host.editor->addToDesktop (0);
    host.editor->setVisible (true);
    host.settle();
}

juce::MemoryBlock savedSession (juce::AudioProcessor& processor)
{
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    return state;
}

// Takes the Sidechain away, as a host with none connected does.
void removeSidechain (Editor& host)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.inputBuses.add (juce::AudioChannelSet::disabled());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    REQUIRE (host.processor.setBusesLayout (layout));
}

// The window at its default size, at 100%, for check.sh screens (REVERB1_SCREENS).
void writeShot (Editor& host, const juce::String& name)
{
    settleSpan (host);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, name, {}, 1.0f);
}

} // namespace

TEST_CASE ("The strip: Pre-delay, Shimmer, Distance, the Decay wheel, Tone with Low Cut, Character and Width, each titled with its hint")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    const std::pair<const char*, const char*> strip[] = { { ids::shimmerId, "Blend a pitch-shifted tail. Set the interval on the outer ring." },
                                                          { ids::distanceId, "Near to far" },  { ids::toneId, "Turn the centre for a darker or brighter tail. The outer ring cuts bass." },
                                                          { ids::characterId, "Clean to lively to chorus" },
                                                          { ids::widthId, "Duck" } };
    int lastX = body.preDelayKnob().getBounds().getCentreX();
    const int nameLine = body.getLocalPoint (&body.labelledKnob (ids::widthId), juce::Point<int> (0, body.labelledKnob (ids::widthId).labelTop())).y;
    for (const auto& [id, hint] : strip)
    {
        CAPTURE (id);
        auto& k = body.labelledKnob (id);
        CHECK (k.isShowing());
        CHECK (k.hintText().contains (hint));
        CHECK (k.knob().getTitle() == (juce::String (id) == ids::toneId ? "Brightness" : host.parameter (id).getName (64)));
        // Left to right, the wheel between Distance and Tone, every name on one line.
        const int x = k.getBounds().getCentreX();
        if (juce::String (id) == ids::toneId)
        {
            CHECK (body.decayWheel().getBounds().getCentreX() > lastX);
            CHECK (body.decayWheel().getBounds().getCentreX() < x);
        }
        CHECK (x > lastX);
        lastX = x;
        CHECK (body.getLocalPoint (&k, juce::Point<int> (0, k.labelTop())).y == nameLine);
    }
    // Distance and Tone a step larger, as Pro-R 2's.
    CHECK (body.labelledKnob (ids::distanceId).knob().getDiameter() == reverb1::Body::mediumKnob);
    CHECK (body.labelledKnob (ids::characterId).knob().getDiameter() == reverb1::Body::smallKnob);
    CHECK (body.preDelayKnob().getTitle() == "Pre-delay");
    CHECK (staple::helpAt (&body.preDelayKnob()).text == "Gap before the space");
    CHECK (body.labels().contains ("Pre-delay"));

    // The Decay wheel: the time and the Space in its face, Size on its rim, the Space as its dots; its name on the line.
    auto& wheel = body.decayWheel();
    CHECK (wheel.labelText() == "Decay");
    CHECK (wheel.valueText() == reverb1::decayReadout (reverb1::Settings {}.decaySeconds));
    CHECK (wheel.knob().getDiameter() == staple::tokens::knob::refined::wheel);
    CHECK (wheel.getLook() == staple::Knob::Look::refined);
    CHECK (wheel.satellite()->getDiameter() == staple::tokens::knob::refined::satellite);
    REQUIRE (wheel.satellite() != nullptr);
    CHECK (wheel.satellite()->getTitle() == host.parameter (ids::sizeId).getName (64));
    REQUIRE (wheel.choiceDots() != nullptr);
    CHECK (wheel.choiceDots()->count() == 4);
    CHECK (wheel.choiceDots()->chosen() == static_cast<int> (reverb1::Space::hall));
    CHECK (wheel.choiceDots()->chosenName() == "Hall");
    CHECK (body.getLocalPoint (&wheel, juce::Point<int> (0, wheel.labelTop())).y == nameLine);
    // It rises into the strip's bulge, above the strip's line, and the display runs on behind the bulge.
    const auto& controlStrip = body.controlStrip();
    const int line = controlStrip.getY() + juce::roundToInt (controlStrip.bulgeHeight());
    CHECK (body.getLocalArea (&wheel.knob(), wheel.knob().getLocalBounds()).getCentreY() - static_cast<int> (wheel.knob().getFaceRadius()) < line);
    CHECK (body.visualizer().getBottom() == line);
    CHECK (controlStrip.bulgeHeight() > 0.0f);
    // Every knob refined, with a glyph; the rings hairlines.
    for (auto* id : { ids::characterId, ids::shimmerId, ids::distanceId, ids::toneId, ids::widthId })
    {
        CAPTURE (id);
        CHECK (body.labelledKnob (id).knob().getLook() == staple::Knob::Look::refined);
        CHECK (body.labelledKnob (id).knob().getGlyph().has_value());
    }
    CHECK (body.preDelayKnob().getLook() == staple::Knob::Look::refined);
    CHECK (body.ring (ids::shimmerPitchId).getStyle() == staple::ParameterRing::Style::hairline);
    CHECK (body.ring (ids::duckId).getStyle() == staple::ParameterRing::Style::hairline);
    const auto sync = body.syncButton().getBounds();
    CHECK (sync == staple::Wheel::cornerBounds (body.preDelayKnob(), body, staple::Wheel::Corner::upperRight));
    CHECK (sync.getCentreX() > body.preDelayKnob().getBounds().getCentreX());
    CHECK (sync.getCentreY() < body.preDelayKnob().getBounds().getCentreY());
    CHECK (body.ring (ids::shimmerPitchId).getBounds() == body.getLocalArea (&body.labelledKnob (ids::shimmerId).knob(), body.labelledKnob (ids::shimmerId).knob().getLocalBounds()));
    CHECK (body.ring (ids::duckId).getBounds() == body.getLocalArea (&body.labelledKnob (ids::widthId).knob(), body.labelledKnob (ids::widthId).knob().getLocalBounds()));
    CHECK (staple::helpAt (&body.ring (ids::duckId)).title == "Duck");
    // Gate tab over Width, unlit until it does something; its card closed.
    CHECK (body.duckGateTab().isVisible());
    CHECK_FALSE (body.duckGateTab().isLit());
    CHECK (body.duckGateTab().getBottom() < body.labelledKnob (ids::widthId).getBounds().getCentreY());
    CHECK_FALSE (body.duckGatePanel().isVisible());
}

TEST_CASE ("No Advanced: the footer holds Input, Key, Output and UI Scale; the strip fits the smallest window")
{
    Editor host;
    auto& editor = editorOf (host);
    auto& footer = editor.footer();
    host.settle();
    std::vector<juce::Component*> shown;
    for (auto* c : footer.getChildren())
        if (c->isVisible())
            shown.push_back (c);
    CHECK (shown.size() == 4);
    CHECK (footer.inputReadout().getRight() < footer.outputReadout().getX());
    CHECK (editor.header().globalBypass().isShowing());
    CHECK (footer.outputReadout().getRight() <= footer.uiScaleMenu().getX());
    auto selectors = host.findAll<plugkit::ui::FooterSelector>();
    REQUIRE (selectors.size() == 1);
    auto& key = footer.keyChoice();
    CHECK (selectors.front()->getLabel() == "Key");
    CHECK (selectors.front()->getX() >= footer.inputReadout().getRight());
    CHECK (selectors.front()->getRight() <= footer.outputReadout().getX());
    CHECK (key.getBounds() == selectors.front()->getLocalBounds());
    const auto keyBounds = selectors.front()->getBounds();
    CHECK (key.getButtonText() == "Internal");
    key.pick (1);
    host.settle();
    CHECK (host.processor.heldSettings().keySource == reverb1::KeySource::sidechain);
    CHECK (key.getButtonText() == "External");
    CHECK (selectors.front()->getBounds() == keyBounds);
    host.processor.session().editHistory().undo();
    host.settle();
    CHECK (key.getBounds() == selectors.front()->getLocalBounds());
    CHECK (key.getButtonText() == "Internal");

    // At the smallest window, and the default, every strip control sits on the strip, inside the body.
    constexpr auto window = reverb1::PluginProcessor::window;
    for (const auto size : { window.minimum, window.defaultSize })
    {
        CAPTURE (size.x);
        host.editor->setSize (size.x, size.y);
        host.settle();
        auto& body = bodyOf (host);
        const auto slab = body.controlStrip().getBounds();
        CHECK (body.getLocalBounds().contains (slab));
        for (auto* id : { ids::characterId, ids::shimmerId, ids::distanceId, ids::toneId, ids::widthId })
        {
            CAPTURE (id);
            const auto face = body.getLocalArea (&body.labelledKnob (id).knob(), body.labelledKnob (id).knob().getLocalBounds());
            CHECK (slab.contains (face.getCentre()));
        }
        CHECK (slab.getX() <= body.preDelayKnob().getX());
        CHECK (slab.getRight() >= body.labelledKnob (ids::widthId).getRight());
    }
    CHECK (host.editor->getWidth() == window.defaultSize.x);
}

TEST_CASE ("Every strip control moves its own host parameter: the knobs, their rings, the wheel's satellite and dots, and Sync")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    for (const auto* id : { ids::characterId, ids::shimmerId, ids::distanceId, ids::toneId, ids::widthId })
    {
        CAPTURE (id);
        auto& knob = body.labelledKnob (id).knob();
        knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-6));
        knob.setValue (knob.getMaximum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (1.0, 1.0e-6));
    }
    for (auto [dial, id] : { std::pair { &body.decayWheel().knob(), ids::decayId }, std::pair { body.decayWheel().satellite(), ids::sizeId },
                             std::pair { &body.preDelayKnob(), ids::preDelayId } })
    {
        CAPTURE (id);
        dial->setValue (dial->getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-6));
        dial->setValue (dial->getMaximum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (1.0, 1.0e-6));
    }
    for (const auto* id : { ids::shimmerPitchId, ids::lowCutId, ids::duckId, ids::gateHoldId })
    {
        CAPTURE (id);
        auto& ring = body.ring (id);
        ring.setValue (ring.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-6));
        ring.setValue (ring.getMaximum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (1.0, 1.0e-6));
    }
    body.syncButton().setToggleState (true, juce::sendNotificationSync);
    CHECK (host.value (ids::preDelaySyncId) > 0.5f);
}

TEST_CASE ("The wheel's dots pick the Space, one undo step; a Space moves no knob, and the wheel's face names it")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& dots = *body.decayWheel().choiceDots();
    auto& history = host.processor.session().editHistory();
    const int steps = history.undoSteps();
    const float decay = host.value (ids::decayId), size = host.value (ids::sizeId);
    dots.pick (static_cast<int> (reverb1::Space::plate));
    host.settle();
    CHECK (host.processor.heldSettings().space == reverb1::Space::plate);
    CHECK (history.undoSteps() == steps + 1);
    CHECK (host.value (ids::decayId) == decay);
    CHECK (host.value (ids::sizeId) == size);
    CHECK (dots.chosenName() == "Plate");
    history.undo();
    host.settle();
    CHECK (dots.chosen() == static_cast<int> (reverb1::Space::hall));

    // A drag from Hall's dot half way to Plate's blends them, one more undo step.
    REQUIRE (dots.hasStops());
    const juce::ModifierKeys left { juce::ModifierKeys::leftButtonModifier };
    const auto hall = dots.centreOf (2), between = hall + (dots.centreOf (3) - hall) * 0.5f;
    dots.mouseDown (harness::mouseEvent (dots, hall, left));
    const auto drag = harness::mouseEvent (dots, between, left, hall);
    dots.mouseDrag (drag);
    dots.mouseUp (drag);
    host.settle();
    CHECK (host.processor.heldSettings().space == reverb1::Space::hall);
    CHECK (std::abs (host.processor.heldSettings().spaceMorph - 0.5) < 0.02);
    CHECK (history.undoSteps() == steps + 1);
}

TEST_CASE ("A Space blend from a different dot is one edit and restores the previous blend")
{
    Editor host;
    auto& dots = *bodyOf (host).decayWheel().choiceDots();
    auto& history = host.processor.session().editHistory();
    host.set (ids::spaceId, 0.25f);
    host.set (ids::decayId, 3.25f);
    host.set (ids::sizeId, 137.0f);
    host.settle();
    const auto before = history.undoSteps();
    CHECK (staple::helpAt (&dots).text.contains ("arrow keys"));
    const juce::ModifierKeys left { juce::ModifierKeys::leftButtonModifier };
    const auto hall = dots.centreOf (2);
    const auto between = hall + (dots.centreOf (3) - hall) * 0.4f;
    dots.mouseDown (harness::mouseEvent (dots, hall, left));
    const auto drag = harness::mouseEvent (dots, between, left, hall);
    dots.mouseDrag (drag);
    dots.mouseUp (drag);
    host.settle();
    CHECK_THAT (host.value (ids::spaceId), WithinAbs (2.4, 0.02));
    CHECK (history.undoSteps() == before + 1);
    history.undo();
    host.settle();
    CHECK_THAT (host.value (ids::spaceId), WithinAbs (0.25, 0.001));
    history.redo();
    host.settle();
    CHECK_THAT (host.value (ids::spaceId), WithinAbs (2.4, 0.02));
    CHECK (dots.keyPressed (juce::KeyPress (juce::KeyPress::leftKey)));
    CHECK_THAT (host.value (ids::spaceId), WithinAbs (2.0, 0.001));
    CHECK (dots.keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
    CHECK_THAT (host.value (ids::spaceId), WithinAbs (3.0, 0.001));
    const auto steps = history.undoSteps();
    dots.pick (3);
    CHECK (history.undoSteps() == steps);
    CHECK_THAT (host.value (ids::decayId), WithinAbs (3.25, 0.001));
    CHECK_THAT (host.value (ids::sizeId), WithinAbs (137.0, 0.01));
}

TEST_CASE ("Width carries Duck independently of Gate and the Output Mix")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& tab = body.duckGateTab();
    auto& width = body.labelledKnob (ids::widthId).knob();
    auto& duck = body.ring (ids::duckId);
    host.set (ids::mixId, 100.0f);
    host.set (ids::widthId, 73.0f);
    duck.setValue (42.0, juce::sendNotificationSync);
    host.settle (300);
    CHECK_FALSE (tab.isLit());
    CHECK (tab.powerButton() == nullptr);
    CHECK_THAT (host.value (ids::duckId), WithinAbs (42.0, 0.01));
    CHECK_THAT (width.getValue(), WithinAbs (73.0, 0.01));
    CHECK_THAT (host.value (ids::mixId), WithinAbs (100.0, 0.01));
    CHECK (harness::findChild<staple::Knob> (body, [] (auto& k) { return k.getTitle() == "Mix"; }) == nullptr);
    const auto face = body.getLocalArea (&width, width.getLocalBounds());
    CHECK (tab.getBounds().getX() <= face.getCentreX());
    CHECK (tab.getBounds().getRight() >= face.getCentreX());
    CHECK (tab.getBottom() <= face.getCentreY() - static_cast<int> (width.getFaceRadius()));
    host.set (ids::gateId, 1.0f);
    host.settle (300);
    CHECK (tab.isLit());
    tab.setOpen (true);
    host.settle (300);
    REQUIRE (body.duckGatePanel().isShowing());
    CHECK (harness::findChild<plugkit::ui::FooterReadout> (body.duckGatePanel()) == nullptr);
    click (body.gateButton());
    host.settle();
    CHECK_FALSE (host.processor.heldSettings().gateOn);
    CHECK (duck.isEnabled());
    CHECK_THAT (duck.getValue(), WithinAbs (42.0, 0.01));
}

TEST_CASE ("A saved Duck and Gate bypass can be restored without changing levels or timing")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& ring = body.ring (ids::duckId);
    host.set (ids::duckId, 30.0f);
    host.set (ids::gateId, 1.0f);
    host.set (ids::gateAutoId, 0.0f);
    host.set (ids::duckGateBypassId, 1.0f);
    body.duckGateTab().setOpen (true);
    host.settle (300);
    CHECK_FALSE (ring.isEnabled());
    CHECK (body.labelledKnob (ids::widthId).knob().isEnabled());
    CHECK_FALSE (body.duckGatePanel().threshold().isEnabled());
    CHECK_FALSE (body.duckGatePanel().firstKnob().isEnabled());
    REQUIRE (body.gateButton().isEnabled());
    CHECK (body.gateButton().getTitle() == "Restore Duck and Gate");
    click (body.gateButton());
    host.settle();
    CHECK_FALSE (host.processor.heldSettings().duckGateBypass);
    CHECK (host.processor.heldSettings().gateOn);
    CHECK (ring.isEnabled());
    CHECK_THAT (ring.getValue(), WithinAbs (30.0, 0.01));
    CHECK (body.duckGatePanel().threshold().isEnabled());
    CHECK (body.duckGatePanel().firstKnob().isEnabled());
}

TEST_CASE ("The Gate card above Width holds threshold, power, Auto and Release with Hold on its ring")
{
    Editor host;
    auto& body = bodyOf (host);
    host.set (ids::gateId, 1.0f);
    host.settle (300);
    auto& icons = body.duckGateTab();
    auto& card = body.duckGatePanel();
    // Release shows with Auto Gate off (Auto, a new instance's, sets it from Hold).
    host.set (ids::gateAutoId, 0.0f);
    icons.setOpen (true);
    host.settle();
    REQUIRE (card.isCard());
    CHECK (card.isShowing());
    CHECK (host.processor.duckGateOpen());
    // Above the Gate tab, over the display, the strip no wider for it.
    CHECK (card.getBottom() <= icons.getY());
    CHECK (body.visualizer().getBounds().contains (card.getBounds()));
    CHECK (card.knobs() == staple::SlideOutPanel::Knobs::oneWithRing);
    CHECK (card.firstKnob().getTitle() == host.parameter (ids::gateReleaseId).getName (64));
    CHECK (body.ring (ids::gateHoldId).getBounds() == card.firstKnob().getBounds());
    CHECK (card.isParentOf (&body.gateButton()));
    CHECK_FALSE (card.isParentOf (&editorOf (host).footer().keyChoice()));
    CHECK (card.threshold().getTitle() == host.parameter (ids::gateThresholdId).getName (64));

    auto& releaseDial = card.firstKnob();
    auto& freeRing = body.ring (ids::gateHoldId);
    const auto dragHold = [&] {
        const auto start = releaseDial.getFaceCentre().translated (0, -releaseDial.getFaceRadius() - 4.0f);
        const auto before = freeRing.getValue();
        drag (releaseDial, start, start.translated (0, before < freeRing.getMaximum() / 2 ? -30.0f : 30.0f));
        CHECK (freeRing.getValue() != before);
    };
    // The Gate off greys its fader, Release and Hold.
    host.set (ids::gateId, 0.0f);
    host.settle();
    CHECK_FALSE (freeRing.isEnabled());
    CHECK_FALSE (body.holdSyncButton().isEnabled());
    CHECK_FALSE (card.threshold().isEnabled());
    CHECK_FALSE (card.firstKnob().isEnabled());
    host.set (ids::gateId, 1.0f);
    host.settle();
    CHECK (card.firstKnob().isEnabled());

    // Auto follows the key. Hold stays editable while manual threshold and release are inactive.
    REQUIRE_FALSE (card.threshold().hasAuto());
    auto* automatic = harness::findChild<juce::Button> (card, [] (auto& c) { return c.getTitle() == "Auto Gate"; });
    REQUIRE (automatic != nullptr);
    click (*automatic);
    host.settle();
    CHECK (host.processor.heldSettings().gateAuto);
    CHECK_FALSE (card.threshold().isEnabled());
    CHECK_FALSE (card.firstKnob().isEnabled());
    CHECK (body.ring (ids::gateHoldId).isEnabled());
    dragHold();
    host.set (ids::gateAutoId, 0.0f);
    host.set (ids::gateThresholdId, -30.0f);
    host.settle();
    CHECK (card.threshold().isEnabled());
    CHECK (card.firstKnob().isEnabled());

    // Sync, a note over Release, puts Gate Hold in Note Values: the ring then sets the Note Value.
    auto& sync = body.holdSyncButton();
    CHECK (card.isParentOf (&sync));
    CHECK (sync.getX() > card.firstKnob().getBounds().getCentreX());
    CHECK (sync.getBottom() < card.firstKnob().getBounds().getCentreY());
    CHECK (body.ring (ids::gateHoldId).getParentComponent() == &card);
    REQUIRE (freeRing.commitTypedText ("250 ms"));
    CHECK_FALSE (freeRing.commitTypedText ("3 dB"));
    sync.setToggleState (true, juce::sendNotificationSync);
    host.settle();
    CHECK (host.processor.heldSettings().gateHoldSync);
    CHECK (body.ring (ids::gateHoldNoteId).getParentComponent() == &card);
    CHECK (body.ring (ids::gateHoldNoteId).getBounds() == card.firstKnob().getBounds());
    CHECK (body.ring (ids::gateHoldId).getParentComponent() == nullptr);
    auto& noteRing = body.ring (ids::gateHoldNoteId);
    noteRing.setValue (noteRing.getMaximum(), juce::sendNotificationSync);
    CHECK_THAT (host.parameter (ids::gateHoldNoteId).getValue(), WithinAbs (1.0, 1.0e-6));
    sync.setToggleState (false, juce::sendNotificationSync);
    host.settle();
    CHECK (body.ring (ids::gateHoldId).getParentComponent() == &card);
    CHECK_THAT (freeRing.getValue(), WithinAbs (250.0, 0.01));

    dragHold();
    CHECK (noteRing.getValue() == noteRing.getMaximum());

    // It stays open as the editor closes and opens again, though no Preset or session holds it.
    reopen (host);
    host.settle (200);
    CHECK (bodyOf (host).duckGatePanel().isCard());
    CHECK (bodyOf (host).duckGateTab().isOpen());
    // Escape closes it.
    CHECK (bodyOf (host).duckGatePanel().keyWhileCard (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (host.processor.duckGateOpen());
    CHECK_FALSE (harness::savedXml (host.processor)->toString().contains ("advanced"));
}

TEST_CASE ("Tab goes as the eye does: the view and Freeze, then the strip left to right, each knob's tab before it and its ring after it")
{
    Editor host;
    auto& body = bodyOf (host);
    host.set (ids::duckId, 30.0f);
    host.settle (300);
    juce::KeyboardFocusTraverser traverser;
    const auto all = traverser.getAllComponents (host.editor.get());
    const auto at = [&all] (juce::Component* c) { return std::find (all.begin(), all.end(), c) - all.begin(); };
    const std::vector<juce::Component*> order { &body.viewSwitch().segment (0),
                                                &body.viewSwitch().segment (3),
                                                &body.freezeButton(),
                                                &body.keyListenButton(),
                                                &body.syncButton(),
                                                &body.preDelayKnob(),
                                                &body.labelledKnob (ids::shimmerId).knob(),
                                                &body.ring (ids::shimmerPitchId),
                                                &body.labelledKnob (ids::distanceId).knob(),
                                                &body.decayWheel().knob(),
                                                body.decayWheel().satellite(),
                                                body.decayWheel().choiceDots(),
                                                &body.labelledKnob (ids::toneId).knob(),
                                                &body.ring (ids::lowCutId),
                                                &body.labelledKnob (ids::characterId).knob(),
                                                body.duckGateTab().openButton(),
                                                &body.labelledKnob (ids::widthId).knob(),
                                                &body.ring (ids::duckId) };
    for (size_t i = 0; i + 1 < order.size(); ++i)
    {
        CAPTURE (i);
        CHECK (at (order[i]) < at (order[i + 1]));
    }
    CHECK (at (order.back()) < static_cast<std::ptrdiff_t> (all.size()));
}

TEST_CASE ("Synced Pre-delay reports the line limit only while the tempo is too slow")
{
    struct PlayHead : juce::AudioPlayHead
    {
        double bpm = 30.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo position;
            position.setBpm (bpm);
            position.setIsPlaying (true);
            return position;
        }
    } playHead;
    Editor host;
    auto& knob = bodyOf (host).preDelayKnob();
    host.processor.setPlayHead (&playHead);
    host.set (ids::preDelaySyncId, 1.0f);
    host.set (ids::preDelayNoteId, noteChoice (plugkit::NoteLength::half));
    playHits (host, 0.1);
    host.settleUntil ([&] { return staple::helpAt (&knob).text.startsWith ("Limited"); });
    CHECK (staple::helpAt (&knob).text.startsWith ("Limited to 2.00 s at this tempo"));
    CHECK (staple::helpAt (&knob).text.contains ("4.00 s"));
    CHECK (knob.tooltipValue() == "1/2");
    playHead.bpm = 60.0;
    playHits (host, 0.1);
    const auto hint = [&] { return staple::helpAt (&knob).text; };
    host.settleUntil ([&] { return hint().startsWith ("2.00 s at this tempo"); });
    CHECK (hint().startsWith ("2.00 s at this tempo"));
    playHead.bpm = 120.0;
    playHits (host, 0.1);
    host.settleUntil ([&] { return hint().startsWith ("1.00 s at this tempo"); });
    CHECK (hint().startsWith ("1.00 s at this tempo"));
    CHECK (knob.getDescription() == hint());
    CHECK (knob.tooltipValue() == "1/2");
    host.processor.setPlayHead (nullptr);
}

TEST_CASE ("Switching Pre-delay to Sync mid-drag leaves the selected note alone")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& knob = body.preDelayKnob();
    host.set (ids::preDelayNoteId, noteChoice (plugkit::NoteLength::half));
    host.settle();
    const auto note = host.value (ids::preDelayNoteId);
    const auto initial = host.value (ids::preDelayId);
    const auto down = knob.getFaceCentre();
    const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    knob.mouseDown (harness::mouseEvent (knob, down, mods));
    knob.mouseDrag (harness::mouseEvent (knob, down.translated (0, -20), mods, down));
    const auto moved = host.value (ids::preDelayId);
    REQUIRE (moved > initial);

    host.set (ids::preDelaySyncId, 1.0f);
    host.settleUntil ([&] { return body.preDelayParameterId() == ids::preDelayNoteId; });
    REQUIRE (body.preDelayParameterId() == ids::preDelayNoteId);
    const auto move = harness::mouseEvent (knob, down.translated (0, -45), mods, down);
    knob.mouseDrag (move);
    knob.mouseUp (move);
    CHECK (host.value (ids::preDelayId) == moved);
    CHECK (host.value (ids::preDelayNoteId) == note);
}

TEST_CASE ("The Pre-delay knob sets the Note Value while Sync is on, the time in ms while off")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& knob = body.preDelayKnob();
    CHECK (body.preDelayParameterId() == ids::preDelayId);
    CHECK (knob.getTitle() == "Pre-delay");
    host.set (ids::preDelaySyncId, 1.0f);
    host.set (ids::preDelayNoteId, noteChoice (plugkit::NoteLength::thirtySecond));
    host.settleUntil ([&] { return body.preDelayKnob().tooltipValue() == "1/32"; });
    CHECK (body.preDelayParameterId() == ids::preDelayNoteId);
    CHECK (knob.getTitle() == "Pre-delay Note Value");
    CHECK (body.preDelayKnob().tooltipValue() == "1/32");
    knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
    CHECK (juce::roundToInt (host.value (ids::preDelayNoteId)) == 0);

    // A note typed in, as plugkit's ParseValue reads one: plain, dotted, triplet, or a bare "d" or "t" for the note now.
    // Each is one undo step.
    const auto typed = [&] (const char* text) {
        const int steps = host.processor.session().editHistory().undoSteps();
        CHECK (knob.commitTypedText (text));
        CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
        host.settle();
        return host.processor.heldSettings().preDelayNote;
    };
    using plugkit::NoteFeel, plugkit::NoteLength;
    CHECK (typed ("1/8") == plugkit::NoteValue { NoteLength::eighth, NoteFeel::straight });
    CHECK (body.preDelayKnob().tooltipValue() == "1/8");
    CHECK (typed ("1/4d") == plugkit::NoteValue { NoteLength::quarter, NoteFeel::dotted });
    CHECK (typed ("1/16t") == plugkit::NoteValue { NoteLength::sixteenth, NoteFeel::triplet });
    CHECK (typed ("d") == plugkit::NoteValue { NoteLength::sixteenth, NoteFeel::dotted });
    CHECK (typed ("3/16") == plugkit::NoteValue { NoteLength::eighth, NoteFeel::dotted });
    // A note past reverb1's list (1/64 to 1/2) is held to its end.
    CHECK (typed ("1/1") == plugkit::noteValueAt (reverb1::noteValueCount - 1, reverb1::noteValueCount));

    host.set (ids::preDelaySyncId, 0.0f);
    host.set (ids::preDelayId, 45.0f);
    host.settleUntil ([&] { return body.preDelayKnob().tooltipValue() == "45 ms"; });
    CHECK (body.preDelayParameterId() == ids::preDelayId);
    CHECK (body.preDelayKnob().tooltipValue() == "45 ms");
}

TEST_CASE ("Shimmer Pitch accepts the displayed semitones and leaves Shimmer unchanged")
{
    Editor host;
    auto& pitch = bodyOf (host).ring (ids::shimmerPitchId);
    const auto amount = host.value (ids::shimmerId);
    REQUIRE (pitch.commitTypedText ("+7 st"));
    CHECK_THAT (host.value (ids::shimmerPitchId), WithinAbs (1.0, 1.0e-3));
    CHECK_FALSE (pitch.commitTypedText ("+9 st"));
    CHECK_THAT (host.value (ids::shimmerPitchId), WithinAbs (1.0, 1.0e-3));
    REQUIRE (pitch.commitTypedText ("-12"));
    CHECK_THAT (host.value (ids::shimmerPitchId), WithinAbs (0.0, 1.0e-3));
    CHECK_THAT (host.value (ids::shimmerId), WithinAbs (amount, 1.0e-3));
}

TEST_CASE ("Tone keeps Brightness independent of the Low Cut ring, from Off clockwise")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& tone = body.labelledKnob (ids::toneId);
    auto& lowCut = body.ring (ids::lowCutId);
    CHECK (tone.labelText() == "Tone");
    CHECK (staple::helpAt (&tone.knob()).title == "Brightness");
    CHECK (lowCut.ringTitle() == "Low Cut");
    CHECK (lowCut.getFill() == staple::ParameterRing::Fill::fromStart);
    CHECK (lowCut.getStyle() == staple::ParameterRing::Style::hairline);
    CHECK (body.getLocalArea (&tone.knob(), tone.knob().getLocalBounds()) == lowCut.getBounds());
    const auto brightness = host.value (ids::toneId);
    REQUIRE (lowCut.commitTypedText ("Off"));
    CHECK (lowCut.ringValue() == "Off");
    const auto start = tone.knob().getFaceCentre().translated (0, -tone.knob().getDiameter() / 2 - 8);
    REQUIRE (tone.knob().isOnRing (start));
    drag (tone.knob(), start, start.translated (60, 0));
    CHECK (host.value (ids::lowCutId) > 20);
    CHECK_THAT (host.value (ids::toneId), WithinAbs (brightness, 0.01));
    REQUIRE (lowCut.commitTypedText ("150 Hz"));
    CHECK_FALSE (lowCut.commitTypedText ("12 dB"));
    REQUIRE (tone.knob().commitTypedText ("4.5k"));
    CHECK_THAT (host.value (ids::lowCutId), WithinAbs (150.0, 0.01));
    CHECK_THAT (host.value (ids::toneId), WithinAbs (4500.0, 0.1));
}

TEST_CASE ("Typed values take plugkit's shortcuts: a k for thousands on Tone, a % on Mix")
{
    Editor host;
    host.settle();
    auto& tone = host.showing<staple::Knob> ("Brightness");
    CHECK (tone.commitTypedText ("4.5k"));
    CHECK_THAT (host.value (ids::toneId), WithinAbs (4500.0, 1.0));
    auto& mix = *editorOf (host).footer().outputPopover().mixKnob();
    CHECK (mix.commitTypedText ("40%"));
    CHECK_THAT (host.value (ids::mixId), WithinAbs (40.0, 1.0e-3));
}

TEST_CASE ("The Tail, Room and Field switch picks the view, saved with the session in no undo step; a Preset's load never changes it")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK (body.view() == View::tail);
    CHECK (body.viewSwitch().chosen() == 0);
    const int steps = host.processor.session().editHistory().undoSteps();
    click (body.viewSwitch().segment (1));
    host.settle();
    CHECK (host.processor.view() == View::room);
    CHECK (body.visualizer().view() == View::room);
    click (body.viewSwitch().segment (2));
    host.settle();
    CHECK (host.processor.view() == View::field);
    CHECK (body.viewSwitch().chosen() == 2);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);

    // A Preset's load leaves the view as it is.
    {
        host::TemporaryProcessor other;
        other.setView (View::tail);
        REQUIRE (host.processor.session().loadPreset (other.session().presetState(), "Test"));
    }
    host.settle();
    CHECK (bodyOf (host).view() == View::field);

    reopen (host);
    CHECK (bodyOf (host).view() == View::field);
    CHECK (bodyOf (host).viewSwitch().chosen() == 2);

    const auto session = savedSession (host.processor);
    {
        host::TemporaryProcessor other;
        CHECK (other.view() == View::tail);
        other.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
        CHECK (other.view() == View::field);
    }
    // A session restored while the editor is open switches it back.
    {
        host::TemporaryProcessor other;
        const auto tail = savedSession (other);
        host.processor.setStateInformation (tail.getData(), static_cast<int> (tail.getSize()));
    }
    host.settleUntil ([&] { return bodyOf (host).viewSwitch().chosen() == 0; });
    CHECK (bodyOf (host).view() == View::tail);
    CHECK (bodyOf (host).visualizer().view() == View::tail);
}

TEST_CASE ("A changed Preset shows its name with the modified mark, never Custom")
{
    Editor host;
    host.settle();
    {
        host::TemporaryProcessor other;
        REQUIRE (host.processor.session().loadPreset (other.session().presetState(), "Big hall"));
    }
    host.set (ids::decayId, 6.0f);
    auto* name = harness::findChild<plugkit::ui::PresetNameButton> (*host.editor);
    REQUIRE (name != nullptr);
    host.settleUntil ([&] { return name->showsModified(); });
    CHECK (name->showsModified());
    CHECK (name->getButtonText() == "Big hall");
    CHECK_FALSE (name->getButtonText().containsIgnoreCase ("Custom"));
}

TEST_CASE ("The Gate's fader shows the key's level: the input, or the Sidechain on Key Source Sidechain, and nothing with none connected")
{
    Editor host;
    auto& body = bodyOf (host);
    body.duckGateTab().setOpen (true);
    host.set (ids::gateId, 1.0f);
    playHits (host, 0.6);
    auto& fader = body.duckGatePanel().threshold();
    CHECK (fader.levelShown() > -20.0);
    CHECK (fader.levelShown() < 0.0);

    // On the Sidechain, a quieter key than the input (the fader's level falls at 20 dB/s).
    host.set (ids::keySourceId, static_cast<float> (reverb1::KeySource::sidechain));
    playHits (host, 1.5, 0.05);
    CHECK (fader.levelShown() < -20.0);
    CHECK (fader.levelShown() > -32.0);

    // With no Sidechain bus at all, nothing.
    host.editor.reset();
    removeSidechain (host);
    reopen (host);
    playHits (host, 0.4);
    CHECK (bodyOf (host).duckGatePanel().threshold().levelShown() < -59.0);
}

TEST_CASE ("In Tail, dragging the Pre-delay edge sideways sets Pre-delay (a Note Value while Sync is on), one undo step")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    settleSpan (host);
    CHECK (picture.preDelayReadout() == "Pre-delay" + dot + "20 ms");
    const auto from = picture.preDelayPoint();
    CHECK (picture.hitTest (juce::roundToInt (from.x), juce::roundToInt (from.y)));
    const float perSecond = picture.plotArea().getWidth() / static_cast<float> (picture.span());
    const int steps = host.processor.session().editHistory().undoSteps();
    drag (picture, from, from.translated (perSecond * 0.1f, 0.0f));
    CHECK_THAT (host.value (ids::preDelayId), WithinAbs (120.0, 3.0));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // Sync on: the nearest Note Value, 1/8 at 120 BPM being 0.25 s.
    host.set (ids::preDelaySyncId, 1.0f);
    host.set (ids::preDelayNoteId, noteChoice (plugkit::NoteLength::sixteenth));
    settleSpan (host);
    const auto at = picture.preDelayPoint();
    const float now = picture.plotArea().getWidth() / static_cast<float> (picture.span());
    drag (picture, at, at.translated (now * 0.125f, 0.0f));
    CHECK (juce::roundToInt (host.value (ids::preDelayNoteId)) == plugkit::noteValueIndex ({ plugkit::NoteLength::eighth, plugkit::NoteFeel::straight }, reverb1::noteValueCount));
    host.settle();
    CHECK (picture.preDelayReadout() == "Pre-delay" + dot + "1/8");
}

TEST_CASE ("A gated Tail keeps Brightness and Character independently draggable")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    host.set (ids::gateId, 1.0f);
    settleSpan (host);
    const auto tone = picture.tonePoint();
    const auto character = host.value (ids::characterId);
    CHECK (tone.getDistanceFrom (picture.onsetPoint()) >= 26.0f);
    drag (picture, tone, tone.translated (0.0f, 25.0f));
    settleSpan (host);
    CHECK (host.value (ids::toneId) < 7000.0f);
    CHECK_THAT (host.value (ids::characterId), WithinAbs (character, 1.0e-6));
    const auto darker = host.value (ids::toneId);
    const auto knee = picture.onsetPoint();
    drag (picture, knee, knee.translated (25.0f, 0.0f));
    CHECK (host.value (ids::characterId) > character);
    CHECK_THAT (host.value (ids::toneId), WithinAbs (darker, 1.0e-6));
}

TEST_CASE ("In Tail, dragging the top of the tail up brightens Tone and the tail's end sideways sets Decay, a double-click resetting it")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    settleSpan (host);
    CHECK (picture.toneReadout() == "Brightness" + dot + "7.00 kHz");
    CHECK (picture.decayReadout() == "Decay" + dot + "2.40 s");
    const auto tone = picture.tonePoint();
    CHECK (picture.hitTest (juce::roundToInt (tone.x), juce::roundToInt (tone.y)));
    int steps = host.processor.session().editHistory().undoSteps();
    drag (picture, tone, tone.translated (0.0f, -20.0f));
    CHECK (host.value (ids::toneId) > 7500.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    settleSpan (host);
    const auto darker = picture.tonePoint();
    drag (picture, darker, darker.translated (0.0f, 60.0f));
    CHECK (host.value (ids::toneId) < 7000.0f);

    settleSpan (host);
    const auto end = picture.decayPoint();
    CHECK (picture.hitTest (juce::roundToInt (end.x), juce::roundToInt (end.y)));
    const float perSecond = picture.plotArea().getWidth() / static_cast<float> (picture.span());
    steps = host.processor.session().editHistory().undoSteps();
    drag (picture, end, end.translated (perSecond * 1.0f, 0.0f));
    CHECK_THAT (host.value (ids::decayId), WithinAbs (3.4, 0.05));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    settleSpan (host);
    picture.mouseDoubleClick (harness::mouseEvent (picture, picture.decayPoint(), juce::ModifierKeys::leftButtonModifier));
    CHECK_THAT (host.value (ids::decayId), WithinAbs (2.4, 0.01));
}

TEST_CASE ("In Tail, the LOWS and HIGHS handles stretch their bands sideways: Low Decay and High Decay, one undo step each")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    settleSpan (host);
    CHECK (picture.lowDecayReadout().startsWith ("Low Decay" + dot));
    CHECK (picture.highDecayReadout().startsWith ("High Decay" + dot));
    const float perSecond = picture.plotArea().getWidth() / static_cast<float> (picture.span());

    // Low Decay x1.2 of Decay's 2.4 s: the lows ring 2.88 s, their handle 0.6 of the way along, below the centre line.
    const auto lows = picture.lowDecayPoint();
    CHECK (lows.y > picture.plotArea().getCentreY());
    CHECK (picture.hitTest (juce::roundToInt (lows.x), juce::roundToInt (lows.y)));
    int steps = host.processor.session().editHistory().undoSteps();
    drag (picture, lows, lows.translated (perSecond * 0.6f, 0.0f)); // 1.728 s to 2.328 s: the lows ring 3.88 s
    CHECK_THAT (host.value (ids::lowDecayId), WithinAbs (3.88 / 2.4, 0.02));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // High Decay x0.6 with Tone at 7 kHz (its factor about 0.82): the highs ring 2.4 s x 0.6 x the factor, their handle
    // 0.35 of the way along; 0.2 s left of it they ring 0.2 / 0.35 s less, which is High Decay over the factor.
    settleSpan (host);
    const auto highs = picture.highDecayPoint();
    CHECK (highs.y > picture.plotArea().getCentreY());
    CHECK (picture.hitTest (juce::roundToInt (highs.x), juce::roundToInt (highs.y)));
    steps = host.processor.session().editHistory().undoSteps();
    drag (picture, highs, highs.translated (-perSecond * 0.2f, 0.0f));
    const double brightness = reverb1::brightnessDecayFactor (7000.0);
    CHECK_THAT (host.value (ids::highDecayId), WithinAbs ((2.4 * 0.6 * brightness - 0.2 / 0.35) / (2.4 * brightness), 0.02));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // Each stops at its range, and a double-click sets it back to its default.
    settleSpan (host);
    const auto shorter = picture.highDecayPoint();
    drag (picture, shorter, shorter.translated (-perSecond * 2.0f, 0.0f));
    CHECK_THAT (host.value (ids::highDecayId), WithinAbs (0.2, 1.0e-4));
    settleSpan (host);
    picture.mouseDoubleClick (harness::mouseEvent (picture, picture.lowDecayPoint(), juce::ModifierKeys::leftButtonModifier));
    CHECK_THAT (host.value (ids::lowDecayId), WithinAbs (1.2, 0.01));
}

TEST_CASE ("The LOWS and HIGHS handles hide while the tail is held (Freeze) and while the Gate is on")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    settleSpan (host);
    const auto lows = picture.lowDecayPoint(), highs = picture.highDecayPoint();
    CHECK (picture.hitTest (juce::roundToInt (lows.x), juce::roundToInt (lows.y)));
    click (bodyOf (host).freezeButton());
    settleSpan (host);
    CHECK_FALSE (picture.hitTest (juce::roundToInt (picture.lowDecayPoint().x), juce::roundToInt (picture.lowDecayPoint().y)));
    CHECK_FALSE (picture.hitTest (juce::roundToInt (picture.highDecayPoint().x), juce::roundToInt (picture.highDecayPoint().y)));
    click (bodyOf (host).freezeButton());
    host.set (ids::gateId, 1.0f);
    settleSpan (host);
    CHECK_FALSE (picture.hitTest (juce::roundToInt (picture.lowDecayPoint().x), juce::roundToInt (picture.lowDecayPoint().y)));
    host.set (ids::duckGateBypassId, 1.0f);
    settleSpan (host);
    CHECK (picture.hitTest (juce::roundToInt (picture.lowDecayPoint().x), juce::roundToInt (picture.lowDecayPoint().y)));
    host.set (ids::duckGateBypassId, 0.0f);
    host.set (ids::gateId, 0.0f);
    settleSpan (host);
    CHECK (picture.hitTest (juce::roundToInt (highs.x), juce::roundToInt (highs.y)));
}

TEST_CASE ("The span fits the tail in steps: 5 s by default, longer for a long Decay, 1 s for a gated one")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    settleSpan (host);
    CHECK_THAT (picture.span(), WithinAbs (5.0, 1.0e-9));
    // It eases to the new span over a few ticks.
    host.set (ids::decayId, 8.0f);
    host.settleUntil ([&] { return picture.span() > 9.999; });
    CHECK_THAT (picture.span(), WithinAbs (10.0, 1.0e-9));
    host.set (ids::decayId, 2.0f);
    host.set (ids::preDelayId, 8.0f);
    host.set (ids::gateId, 1.0f);
    host.settleUntil ([&] { return picture.span() < 1.001; });
    CHECK_THAT (picture.span(), WithinAbs (1.0, 1.0e-9));
}

TEST_CASE ("In Room, dragging the back corner sideways sets Size and the listener up and down sets Distance")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    click (body.viewSwitch().segment (1));
    host.settle();
    auto& picture = body.visualizer();
    REQUIRE (picture.view() == View::room);
    CHECK (picture.sizeReadout() == "Size" + dot + "100%");
    CHECK (picture.distanceReadout() == "Distance" + dot + "40%");
    const auto corner = picture.sizePoint();
    CHECK (picture.hitTest (juce::roundToInt (corner.x), juce::roundToInt (corner.y)));
    int steps = host.processor.session().editHistory().undoSteps();
    drag (picture, corner, corner.translated (30.0f, 0.0f));
    CHECK (host.value (ids::sizeId) > 110.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    host.settle();
    const auto listener = picture.listenerPoint();
    CHECK (picture.hitTest (juce::roundToInt (listener.x), juce::roundToInt (listener.y)));
    steps = host.processor.session().editHistory().undoSteps();
    drag (picture, listener, listener.translated (0.0f, -30.0f)); // up: nearer the sound
    CHECK (host.value (ids::distanceId) < 35.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    host.settle();
    const auto nearer = picture.listenerPoint();
    drag (picture, nearer, nearer.translated (0.0f, 60.0f));
    CHECK (host.value (ids::distanceId) > 40.0f);

    // A Plate draws as a sheet, its corner still Size.
    host.set (ids::spaceId, static_cast<float> (reverb1::Space::plate));
    host.settle();
    const auto plate = picture.sizePoint();
    CHECK (picture.hitTest (juce::roundToInt (plate.x), juce::roundToInt (plate.y)));
}

TEST_CASE ("In Room, dragging the outer echo ring outward lengthens Decay, to Infinite at the floor's edge, one undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    click (body.viewSwitch().segment (1));
    host.settle();
    auto& picture = body.visualizer();
    REQUIRE (picture.view() == View::room);
    const auto ring = picture.roomDecayPoint();
    CHECK (picture.hitTest (juce::roundToInt (ring.x), juce::roundToInt (ring.y)));
    // On the rings' centre line, right of your sound, clear of the listener's handle.
    CHECK (ring.y == picture.ringCentre().y);
    CHECK (ring.x > picture.ringCentre().x);
    CHECK (ring.getDistanceFrom (picture.listenerPoint()) > 30.0f);

    int steps = host.processor.session().editHistory().undoSteps();
    drag (picture, ring, ring.translated (40.0f, 0.0f));
    CHECK (host.value (ids::decayId) > 3.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    host.settle();
    CHECK (picture.roomDecayPoint().x > ring.x + 30.0f);

    // Inward shortens it; a double-click sets it back to 2.4 s.
    const auto longer = picture.roomDecayPoint();
    drag (picture, longer, longer.translated (-120.0f, 0.0f));
    CHECK (host.value (ids::decayId) < 2.4f);
    host.settle();
    picture.mouseDoubleClick (harness::mouseEvent (picture, picture.roomDecayPoint(), juce::ModifierKeys::leftButtonModifier));
    CHECK_THAT (host.value (ids::decayId), WithinAbs (2.4, 0.01));

    // To the floor's edge: Infinite.
    host.settle();
    const auto at = picture.roomDecayPoint();
    drag (picture, at, at.translated (2000.0f, 0.0f));
    CHECK (host.value (ids::decayId) >= static_cast<float> (reverb1::parameterRanges::decaySeconds.high));
    host.settle();
    CHECK (picture.roomDecayPoint().x < static_cast<float> (picture.getWidth()));

    // Freeze holds the tail: no Decay handle. A Plate keeps its rings on the floor under the sheet.
    click (body.freezeButton());
    host.settle();
    const auto frozen = picture.roomDecayPoint();
    CHECK_FALSE (picture.hitTest (juce::roundToInt (frozen.x), juce::roundToInt (frozen.y)));
    click (body.freezeButton());
    host.set (ids::decayId, 2.4f);
    host.set (ids::spaceId, static_cast<float> (reverb1::Space::plate));
    host.settle();
    const auto plate = picture.roomDecayPoint();
    CHECK (picture.hitTest (juce::roundToInt (plate.x), juce::roundToInt (plate.y)));
    drag (picture, plate, plate.translated (30.0f, 0.0f));
    CHECK (host.value (ids::decayId) > 2.6f);
}

TEST_CASE ("Character has a handle in Tail (the onset knee) and in Field (the swirl's edge): drag right for more, one undo step each")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    settleSpan (host);
    REQUIRE (picture.view() == View::tail);
    CHECK (picture.characterReadout() == "Character" + dot + "30%");

    // Tail: the knee on the tail's top edge, after Pre-delay and before the Tone handle; later with more Character.
    const auto knee = picture.onsetPoint();
    CHECK (knee.y < picture.plotArea().getCentreY());
    CHECK (knee.x > picture.preDelayPoint().x);
    CHECK (knee.x < picture.tonePoint().x);
    CHECK (picture.hitTest (juce::roundToInt (knee.x), juce::roundToInt (knee.y)));
    CHECK (picture.kneeSecondsAt (1.0) > picture.kneeSecondsAt (0.0));
    int steps = host.processor.session().editHistory().undoSteps();
    drag (picture, knee, knee.translated (20.0f, 0.0f));
    CHECK (host.value (ids::characterId) > 40.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    settleSpan (host);
    CHECK (picture.onsetPoint().x > knee.x + 10.0f);
    const auto later = picture.onsetPoint();
    drag (picture, later, later.translated (-400.0f, 0.0f));
    CHECK_THAT (host.value (ids::characterId), WithinAbs (0.0, 1.0e-4));
    settleSpan (host);
    picture.mouseDoubleClick (harness::mouseEvent (picture, picture.onsetPoint(), juce::ModifierKeys::leftButtonModifier));
    CHECK_THAT (host.value (ids::characterId), WithinAbs (30.0, 0.01));

    // Field: the swirl's right edge, wider with more Character.
    click (body.viewSwitch().segment (2));
    settleSpan (host);
    REQUIRE (picture.view() == View::field);
    const auto edge = picture.swirlPoint();
    CHECK (edge.x > picture.swirlCentre().x);
    CHECK (picture.swirlHalfWidth (1.0) > picture.swirlHalfWidth (0.0));
    CHECK (picture.hitTest (juce::roundToInt (edge.x), juce::roundToInt (edge.y)));
    steps = host.processor.session().editHistory().undoSteps();
    drag (picture, edge, edge.translated (30.0f, 0.0f));
    CHECK (host.value (ids::characterId) > 35.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    settleSpan (host);
    const auto wider = picture.swirlPoint();
    drag (picture, wider, wider.translated (2000.0f, 0.0f));
    CHECK_THAT (host.value (ids::characterId), WithinAbs (100.0, 1.0e-4));
}

TEST_CASE ("Input hits light Room and Field: one hit per onset, each lighting a moment as its sound arrives there, none while frozen")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    click (body.viewSwitch().segment (1));
    settleSpan (host);
    CHECK (picture.hits().empty());
    // Each tick hands over one audio block's 20 ms, however slowly the runner plays them: a hit's age and the input's
    // fall between hits then follow the audio played, not the machine's speed.
    host.fixTickSeconds (0.02);

    // Hits every 0.5 s for 1.2 s: three onsets, three hits, the newest youngest.
    playHits (host, 1.2);
    REQUIRE (picture.hits().size() == 3);
    CHECK (picture.hits().back() < picture.hits().front());
    CHECK (picture.isMoving());
    CHECK (picture.sourceFlash() > 0.0f);

    // A moment lights as the newest hit's sound arrives there and fades after (earlier moments more); a later one isn't lit yet.
    const double newest = picture.hits().back();
    CHECK (picture.litAt (newest) > 0.99f);
    CHECK (picture.litAt (newest - 0.1) > picture.litAt (newest - 0.4));
    CHECK (picture.litAt (picture.hits().front() + 0.05) == 0.0f);

    // They travel, then end once past the tail.
    host.set (ids::decayId, 0.5f);
    settleSpan (host);
    host.settleUntil ([&] { return picture.hits().empty(); });
    CHECK (picture.hits().empty());

    // Frozen, the input doesn't reach the tail: no hits.
    click (body.freezeButton());
    playHits (host, 1.2);
    CHECK (picture.hits().empty());
}

TEST_CASE ("In Field, dragging the first reflection farther lengthens Pre-delay, the haze's far edge sets Decay, and the edge arrows set Width")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    click (body.viewSwitch().segment (2));
    host.set (ids::preDelayId, 60.0f);
    settleSpan (host);
    auto& picture = body.visualizer();
    REQUIRE (picture.view() == View::field);
    const auto first = picture.preDelayPoint();
    CHECK (picture.hitTest (juce::roundToInt (first.x), juce::roundToInt (first.y)));
    drag (picture, first, first.translated (0.0f, -20.0f)); // up the floor: farther
    CHECK (host.value (ids::preDelayId) > 80.0f);
    settleSpan (host);
    const auto farther = picture.preDelayPoint();
    drag (picture, farther, farther.translated (0.0f, 20.0f));
    CHECK_THAT (host.value (ids::preDelayId), WithinAbs (60.0, 10.0));

    settleSpan (host);
    const auto edge = picture.decayPoint();
    CHECK (picture.hitTest (juce::roundToInt (edge.x), juce::roundToInt (edge.y)));
    const int steps = host.processor.session().editHistory().undoSteps();
    drag (picture, edge, edge.translated (0.0f, -15.0f));
    CHECK (host.value (ids::decayId) > 2.6f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);

    // Width, at its 100% default: the right arrow dragged a third of its throw inwards narrows it by half the range's
    // third (1.5 / 3), and the left a sixth outwards widens it back.
    settleSpan (host);
    CHECK (picture.widthReadout() == juce::String::fromUTF8 ("Width \xc2\xb7 100%"));
    const float throw_ = picture.plotArea().getWidth() * 0.35f;
    const auto right = picture.widthArrow (true);
    CHECK (picture.hitTest (juce::roundToInt (right.x), juce::roundToInt (right.y)));
    drag (picture, right, right.translated (-throw_ / 3.0f, 0.0f));
    CHECK_THAT (host.value (ids::widthId), WithinAbs (50.0, 1.5));
    host.settle();
    const auto left = picture.widthArrow (false);
    drag (picture, left, left.translated (-throw_ / 6.0f, 0.0f));
    CHECK_THAT (host.value (ids::widthId), WithinAbs (75.0, 1.5));
}

TEST_CASE ("The view's hints (L and R, your input) show only while the pointer is over it")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    juce::Point<int> pointer { -10000, -10000 };
    picture.pointerOnScreen = [&pointer] { return pointer; };
    host.settle (60);
    CHECK (picture.hintAlpha() < 0.01f);
    pointer = picture.getScreenBounds().getCentre();
    host.settleUntil ([&] { return picture.hintAlpha() > 0.99f; });
    CHECK (picture.hintAlpha() > 0.99f);
    pointer = { -10000, -10000 };
    host.settleUntil ([&] { return picture.hintAlpha() < 0.01f; });
    CHECK (picture.hintAlpha() < 0.01f);
}

TEST_CASE ("Freeze temporarily isolates an Infinite tail without changing Decay or Mix")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& decay = body.decayWheel();
    auto& picture = body.visualizer();
    host.set (ids::mixId, 100.0f);
    REQUIRE (decay.knob().commitTypedText ("Infinite"));
    REQUIRE (host.settleUntil ([&] { return decay.valueText() == "Infinite"; }));
    REQUIRE (std::isinf (host.processor.heldSettings().decaySeconds));
    CHECK_FALSE (picture.isFrozen());
    CHECK (staple::helpAt (&body.freezeButton()).text.contains ("block new input"));

    const auto steps = host.processor.session().editHistory().undoSteps();
    for (const bool frozen : { true, false })
    {
        click (body.freezeButton());
        REQUIRE (host.settleUntil ([&] { return picture.isFrozen() == frozen; }));
        CHECK (body.freezeButton().isLit() == frozen);
        CHECK (host.processor.freezeOn() == frozen);
        CHECK (std::isinf (host.processor.heldSettings().decaySeconds));
        CHECK (decay.valueText() == "Infinite");
        CHECK_THAT (host.value (ids::mixId), WithinAbs (100.0, 0.001));
        CHECK (host.processor.session().editHistory().undoSteps() == steps);
    }
    REQUIRE (decay.knob().commitTypedText ("2.4 s"));
    REQUIRE (host.settleUntil ([&] { return decay.valueText() == reverb1::decayReadout (2.4); }));
    CHECK_FALSE (picture.isFrozen());
    CHECK_THAT (host.processor.heldSettings().decaySeconds, WithinAbs (2.4, 0.001));
}

TEST_CASE ("Freeze lights its icon and temporarily replaces the view accent with ice blue")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    host.settle();
    CHECK_FALSE (picture.isFrozen());
    CHECK (picture.accent() == staple::tokens::colour::text1);
    picture.setColour (staple::LookAndFeel::accentId, staple::tokens::colour::greenAccent);
    CHECK (picture.accent() == staple::tokens::colour::greenAccent);
    host.processor.setFreeze (true);
    host.settleUntil ([&] { return picture.isFrozen(); });
    CHECK (picture.isFrozen());
    CHECK (picture.accent() == staple::tokens::colour::freeze);
    CHECK (body.freezeButton().isLit());
    host.processor.setFreeze (false);
    host.settleUntil ([&] { return ! picture.isFrozen(); });
    CHECK_FALSE (picture.isFrozen());
    CHECK_FALSE (body.freezeButton().isLit());
    CHECK (picture.accent() == staple::tokens::colour::greenAccent);
}

TEST_CASE ("Loading a preset releases the pressed icon and key repeat cannot restart the hold")
{
    Editor host;
    host.settle();
    auto& body = bodyOf (host);
    const bool freeze = GENERATE (false, true);
    auto& button = freeze ? body.freezeButton() : body.keyListenButton();
    const auto active = [&] { return freeze ? host.processor.freezeOn() : host.processor.keyListen(); };
    const auto preset = host.processor.session().presetState();
    const juce::KeyPress space (juce::KeyPress::spaceKey);
    button.grabKeyboardFocus();
    REQUIRE (host.hold (space));
    REQUIRE (active());
    REQUIRE (button.isDown());
    REQUIRE (host.processor.session().loadPreset (preset, "Reset"));
    host.settleUntil ([&] { return ! button.getToggleState(); });
    CHECK_FALSE (button.isDown());
    CHECK_FALSE (button.getToggleState());
    CHECK_FALSE (active());
    REQUIRE (host.hold (space));
    CHECK_FALSE (active());
    host.release();
    CHECK_FALSE (active());
    REQUIRE (host.hold (space));
    CHECK (active());
    host.release();
}

TEST_CASE ("Key Listen beside Freeze releases on mouse up, keyboard focus loss, hide and editor close")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& listen = body.keyListenButton();
    host.settle();
    CHECK (listen.isShowing());
    CHECK (listen.getIcon() == staple::Icon::headphones);
    CHECK_FALSE (listen.getBounds().intersects (body.freezeButton().getBounds()));
    CHECK (listen.getBounds() == body.visualizer().keyListenTarget());
    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    listen.setState (juce::Button::buttonNormal);
    CHECK_FALSE (host.processor.keyListen());
    listen.grabKeyboardFocus();
    REQUIRE (host.hold (juce::KeyPress (juce::KeyPress::spaceKey)));
    REQUIRE (host.processor.keyListen());
    CHECK (staple::helpTextOf (listen).contains ("Escape"));
    REQUIRE (listen.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK_FALSE (host.processor.keyListen());
    CHECK (staple::helpTextOf (listen).startsWith ("Hold to hear"));
    host.release();
    REQUIRE (host.hold (juce::KeyPress (juce::KeyPress::spaceKey)));
    REQUIRE (host.processor.keyListen());
    body.freezeButton().grabKeyboardFocus();
    CHECK_FALSE (host.processor.keyListen());
    host.release();

    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    body.setVisible (false);
    CHECK_FALSE (host.processor.keyListen());
    body.setVisible (true);
    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    host.set (ids::globalBypassId, 1.0f);
    host.settleUntil ([&] { return ! listen.isEnabled(); });
    CHECK_FALSE (host.processor.keyListen());
    host.set (ids::globalBypassId, 0.0f);
    host.settleUntil ([&] { return listen.isEnabled(); });
    CHECK_FALSE (host.processor.keyListen());
    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    host.editor.reset();
    CHECK_FALSE (host.processor.keyListen());
}

TEST_CASE ("Freeze holds while pressed: a click keeps it on, as before")
{
    Editor host;
    auto& freeze = bodyOf (host).freezeButton();
    host.settle();
    CHECK (freeze.hasMomentaryHold());
    CHECK (freeze.getIcon() == staple::Icon::freeze);
    CHECK (freeze.getTitle() == "Freeze");
    auto& tabs = bodyOf (host).viewSwitch();
    CHECK (tabs.isVisible());
    const auto tabBounds = bodyOf (host).getLocalArea (&tabs, tabs.getLocalBounds());
    CHECK (freeze.getBounds() == plugkit::ui::TimeEffectView::freezeBounds (tabBounds));
    // A quick click: on at the press, and still on after the release.
    const auto centre = freeze.getLocalBounds().getCentre().toFloat();
    const juce::ModifierKeys left { juce::ModifierKeys::leftButtonModifier };
    freeze.mouseDown (harness::mouseEvent (freeze, centre, left));
    CHECK (host.processor.freezeOn());
    freeze.mouseUp (harness::mouseEvent (freeze, centre, left));
    host.settle();
    CHECK (host.processor.freezeOn());
    host.processor.setFreeze (false);
}

TEST_CASE ("Freeze's caption sits at the bottom right of the view")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    host.settle();
    CHECK (picture.captionPlace() == plugkit::ui::TimeEffectView::CaptionPlace::bottomRight);
    const auto area = picture.captionArea();
    CHECK (area.getBottom() > picture.plotArea().getCentreY());
    CHECK (area.getRight() == static_cast<float> (picture.getWidth() - plugkit::ui::TimeEffectView::cornerRight));
}

TEST_CASE ("Duck draws a red band along the top and bottom of Tail, deeper while the key plays, and none at 0%")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    const auto redAlongTop = [&] {
        const auto plot = picture.plotArea().toNearestInt();
        const auto image = harness::paintImage (picture.getWidth(), picture.getHeight(), [&] (juce::Graphics& g) { picture.paintEntireComponent (g, true); });
        int red = 0;
        for (int x = plot.getX(); x < plot.getRight(); x += 2)
            for (int y = plot.getY(); y < plot.getY() + 12; ++y)
                if (const auto p = image.getPixelAt (x, y); p.getRed() > 40 && p.getRed() > 2 * p.getGreen() && p.getRed() > p.getBlue() + 20)
                    ++red;
        return red;
    };
    playHits (host, 1.0);
    const int none = redAlongTop();
    host.set (ids::duckId, 60.0f);
    playHits (host, 1.0);
    const int ducking = redAlongTop();
    CHECK (none == 0);
    CHECK (ducking > 100);
}

TEST_CASE ("With Key on Sidechain and no Sidechain connected, the visualizer says so")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    host.settle();
    CHECK (picture.message().isEmpty());
    host.set (ids::keySourceId, static_cast<float> (reverb1::KeySource::sidechain));
    // An enabled sidechain with no audio yet is a valid external key.
    playHits (host, 0.2, 0.0);
    CHECK (bodyOf (host).keyListenButton().isEnabled());
    CHECK (picture.message().isEmpty());
    CHECK (editorOf (host).footer().keyChoice().getButtonText() == "External");
    // Listening to a silent send is still an audition. The meter must
    // identify the signal even with the helper closed and the bars empty.
    auto& wet = bodyOf (host);
    auto* caption = harness::findChild<plugkit::ui::MeterLabel> (wet, [] (auto& c) { return c.getName() == "OUT"; });
    REQUIRE (caption != nullptr);
    const auto bounds = caption->getBounds();
    wet.keyListenButton().setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    CHECK (host.settleUntil ([&] { return caption->getName() == "KEY"; }));
    CHECK (wet.outputMeter().getTitle() == "Key Listen Output Meter");
    CHECK (caption->getBounds() == bounds);
    wet.keyListenButton().setState (juce::Button::buttonNormal);
    CHECK (host.settleUntil ([&] { return caption->getName() == "OUT"; }));
    CHECK (wet.outputMeter().getTitle() == "Output Meter");
    playHits (host, 0.2, 0.5);
    host.settleUntil ([&] { return picture.message().isEmpty(); });
    CHECK (picture.message().isEmpty());

    host.editor.reset();
    removeSidechain (host);
    reopen (host);
    playHits (host, 0.2, 0.5);
    CHECK (editorOf (host).footer().keyChoice().getButtonText() == "No bus");
    auto& listen = bodyOf (host).keyListenButton();
    CHECK_FALSE (listen.isEnabled());
    CHECK (staple::helpTextOf (listen).contains ("Enable the sidechain"));
    CHECK (juce::String (bodyOf (host).visualizer().message()) == reverb1::Visualizer::missingSidechainText);
    host.set (ids::keySourceId, static_cast<float> (reverb1::KeySource::input));
    host.settleUntil ([&] { return bodyOf (host).visualizer().message().isEmpty(); });
    CHECK (bodyOf (host).visualizer().message().isEmpty());
    REQUIRE (listen.isEnabled());
    CHECK (staple::helpTextOf (listen).contains ("Hold to hear"));
    listen.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.keyListen());
    REQUIRE (host.settleUntil ([&] { return bodyOf (host).outputMeter().getTitle() == "Key Listen Output Meter"; }));
    host.set (ids::keySourceId, static_cast<float> (reverb1::KeySource::sidechain));
    host.settleUntil ([&] { return ! listen.isEnabled(); });
    CHECK_FALSE (host.processor.keyListen());
    CHECK (bodyOf (host).outputMeter().getTitle() == "Output Meter");
    CHECK (harness::findChild<plugkit::ui::MeterLabel> (bodyOf (host), [] (auto& c) { return c.getName() == "OUT"; }) != nullptr);
    CHECK_FALSE (listen.getToggleState());
}

TEST_CASE ("The level feed: the input's peak, the key's (the input, or the Sidechain on Key Source Sidechain), and the tail's")
{
    Editor host;
    host.set (ids::inputGainId, -6.0f);
    playHits (host, 0.6);
    host.editor.reset();
    host.processor.readLevels();
    juce::AudioBuffer<float> buffer (4, 960);
    juce::MidiBuffer midi;
    buffer.clear();
    for (int i = 0; i < 960; ++i)
    {
        buffer.setSample (0, i, 0.25f);
        buffer.setSample (1, i, 0.25f);
        buffer.setSample (2, i, 0.05f); // the Sidechain
    }
    host.processor.processBlock (buffer, midi);
    auto levels = host.processor.readLevels();
    CHECK_THAT (levels.inputDb, WithinAbs (-18.04, 0.05));
    CHECK_THAT (levels.keyDb, WithinAbs (-18.04, 0.05));
    CHECK (levels.tailDb > plugkit::levelFloorDb);
    host.set (ids::keySourceId, static_cast<float> (reverb1::KeySource::sidechain));
    for (int ch = 0; ch < 2; ++ch)
        buffer.clear (ch, 0, 960);
    for (int i = 0; i < 960; ++i)
        buffer.setSample (2, i, 0.05f);
    host.processor.processBlock (buffer, midi);
    levels = host.processor.readLevels();
    CHECK_THAT (levels.keyDb, WithinAbs (-26.02, 0.05));
    levels = host.processor.readLevels();
    CHECK (levels.inputDb <= plugkit::levelFloorDb);
    CHECK (levels.keyDb <= plugkit::levelFloorDb);
}

TEST_CASE ("The editor's snapshots: Tail, a Plate in Tail, Room on a Hall and a Plate, Field, frozen Room and Field, the Gate and Duck on Tail")
{
    Editor host;
    auto& body = bodyOf (host);
    // The defaults: a concert hall.
    playHits (host, 1.6);
    writeShot (host, "tail-default");

    // A vocal plate: Decay 1.6 s, Pre-delay 40 ms, Mix 20%, Tone 9 kHz, Distance 30%, Duck 30%,
    // Size 90%, Low Cut 150 Hz, Character 15%, Low Decay x1.0, High Decay x0.7.
    body.decayWheel().choiceDots()->pick (static_cast<int> (reverb1::Space::plate));
    host.set (ids::decayId, 1.6f);
    host.set (ids::preDelayId, 40.0f);
    host.set (ids::mixId, 20.0f);
    host.set (ids::toneId, 9000.0f);
    host.set (ids::distanceId, 30.0f);
    host.set (ids::duckId, 30.0f);
    host.set (ids::sizeId, 90.0f);
    host.set (ids::lowCutId, 150.0f);
    host.set (ids::characterId, 15.0f);
    host.set (ids::lowDecayId, 1.0f);
    host.set (ids::highDecayId, 0.7f);
    playHits (host, 1.2);
    writeShot (host, "tail-plate");
    body.setView (View::room);
    playHits (host, 0.6);
    writeShot (host, "room-plate");

    // A shimmer cloud in a Hall: Decay 6 s, Pre-delay 1/16 synced, Mix 40%, Tone 6 kHz, Distance 55%, Shimmer 45%,
    // Size 140%.
    body.decayWheel().choiceDots()->pick (static_cast<int> (reverb1::Space::hall));
    host.set (ids::decayId, 6.0f);
    host.set (ids::preDelaySyncId, 1.0f);
    host.set (ids::preDelayNoteId, noteChoice (plugkit::NoteLength::sixteenth));
    host.set (ids::mixId, 40.0f);
    host.set (ids::toneId, 6000.0f);
    host.set (ids::distanceId, 55.0f);
    host.set (ids::shimmerId, 45.0f);
    host.set (ids::sizeId, 140.0f);
    host.set (ids::duckId, 0.0f);
    host.set (ids::lowCutId, 80.0f);
    host.set (ids::lowDecayId, 1.2f);
    host.set (ids::highDecayId, 0.6f);
    playHits (host, 1.2);
    writeShot (host, "room-hall");
    host.processor.setFreeze (true);
    playHits (host, 0.6);
    writeShot (host, "frozen-room");

    // A drum room in Field: a Room, Decay 1.2 s, Pre-delay 10 ms, Size 80%, Width 120%, no Shimmer.
    host.processor.setFreeze (false);
    body.decayWheel().choiceDots()->pick (static_cast<int> (reverb1::Space::room));
    host.set (ids::preDelaySyncId, 0.0f);
    host.set (ids::decayId, 1.2f);
    host.set (ids::preDelayId, 10.0f);
    host.set (ids::sizeId, 80.0f);
    host.set (ids::widthId, 120.0f);
    host.set (ids::shimmerId, 0.0f);
    host.set (ids::distanceId, 30.0f);
    body.setView (View::field);
    playHits (host, 1.2);
    writeShot (host, "field");
    body.decayWheel().choiceDots()->pick (static_cast<int> (reverb1::Space::hall));
    host.set (ids::decayId, static_cast<float> (reverb1::parameterRanges::decaySeconds.high));
    host.processor.setFreeze (true);
    playHits (host, 0.6);
    writeShot (host, "frozen-field");

    // A gated snare on a Plate in Tail: Decay 2 s, Pre-delay 8 ms, Mix 30%, Tone 8 kHz, Distance 20%, the Gate on at
    // -30 dB with Hold 250 ms.
    host.processor.setFreeze (false);
    body.setView (View::tail);
    body.decayWheel().choiceDots()->pick (static_cast<int> (reverb1::Space::plate));
    host.set (ids::decayId, 2.0f);
    host.set (ids::preDelayId, 8.0f);
    host.set (ids::mixId, 30.0f);
    host.set (ids::toneId, 8000.0f);
    host.set (ids::distanceId, 20.0f);
    host.set (ids::sizeId, 100.0f);
    host.set (ids::widthId, 100.0f);
    host.set (ids::gateId, 1.0f);
    host.set (ids::gateThresholdId, -30.0f);
    playHits (host, 1.2);
    writeShot (host, "gate-on-tail");
    // The Gate panel close up, at 2x, with Gate Threshold at -30 dB over the key's level.
    {
        body.duckGateTab().setOpen (true);
        playHits (host, 0.6);
        auto& panel = body.duckGatePanel();
        harness::writeSnapshot (*host.editor, "key-gate", host.editor->getLocalArea (&panel, panel.getLocalBounds().expanded (12)), 2.0f);
        body.duckGateTab().setOpen (false);
    }

    // Duck on a Hall in Tail: Duck 60%, the Gate off.
    host.set (ids::gateId, 0.0f);
    body.decayWheel().choiceDots()->pick (static_cast<int> (reverb1::Space::hall));
    host.set (ids::decayId, 2.4f);
    host.set (ids::preDelayId, 20.0f);
    host.set (ids::duckId, 60.0f);
    playHits (host, 1.6);
    writeShot (host, "duck-on-tail");
}


TEST_CASE ("Frequency is eq1's EQ over the post EQ: Low Cut and Brightness as fixed Bands, Bands 2 to 5 added, the decay shelves lifted")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    auto& eq = picture.eq();
    auto& display = eq.display();
    click (body.viewSwitch().segment (3));
    host.settle (200);
    CHECK (host.processor.view() == reverb1::PluginProcessor::View::frequency);
    CHECK (body.viewSwitch().chosen() == 3);
    CHECK (display.isVisible());
    CHECK (picture.plotArea().getY() <= static_cast<float> (display.getY()) + 1.0f);

    // Bands 1 and 6 are Low Cut and Tone, always in use, fixed; Bands 2 to 5 start out of use.
    auto& editing = eq.editing();
    CHECK (editing.band (1).eq.inUse);
    CHECK (editing.band (1).eq.shape == plugkit::Shape::LowCut);
    CHECK_THAT (static_cast<double> (editing.band (1).eq.frequency), Catch::Matchers::WithinRel (static_cast<double> (host.value (ids::lowCutId)), 1.0e-4));
    CHECK (editing.band (6).eq.inUse);
    CHECK (editing.band (6).eq.shape == plugkit::Shape::HighCut);
    CHECK_THAT (static_cast<double> (editing.band (6).eq.frequency), Catch::Matchers::WithinRel (static_cast<double> (host.value (ids::toneId)), 1.0e-4));
    CHECK_FALSE (editing.canDelete (1));
    CHECK_FALSE (editing.canDelete (6));
    for (int slot = 2; slot <= 5; ++slot)
        CHECK_FALSE (editing.band (slot).eq.inUse);

    // Moving Band 6 moves Brightness (Tone's ID), one undo step; Band 1 moves Low Cut. Neither has a Gain to change.
    auto& history = host.processor.session().editHistory();
    {
        const double before = host.value (ids::toneId);
        const int steps = history.undoSteps();
        editing.beginDrag ({ 6 });
        editing.dragBy (0.5, 6.0);
        editing.endDrag();
        CHECK_THAT (host.value (ids::toneId), Catch::Matchers::WithinRel (before * 0.5, 0.01));
        CHECK (history.undoSteps() == steps + 1);
    }
    {
        const double before = host.value (ids::lowCutId);
        editing.beginDrag ({ 1 });
        editing.dragBy (2.0, 0.0);
        editing.endDrag();
        CHECK_THAT (host.value (ids::lowCutId), Catch::Matchers::WithinRel (before * 2.0, 0.01));
    }

    host.settle();
    CHECK_THAT (body.ring (ids::lowCutId).getValue(), WithinAbs (host.value (ids::lowCutId), 0.01));
    CHECK_THAT (body.labelledKnob (ids::toneId).knob().getValue(), WithinAbs (host.value (ids::toneId), 0.01));

    // A double-click on the display adds a Bell in Band 2, which the Engine then runs, selected. No Band panel: its
    // settings are on the node's floating card.
    {
        const auto at = juce::Point<float> (display.getWidth() * 0.5f, display.getHeight() * 0.3f);
        display.mouseDoubleClick (harness::mouseEvent (display, at));
        host.settle (100);
        CHECK (host.value (ids::postBandId (2, "in_use")) > 0.5);
        CHECK (host.processor.heldSettings().postBands[0].inUse);
        CHECK (host.processor.heldSettings().postBands[0].gain > 0.0);
        CHECK (display.selection() == std::set<int> { 2 });
    }

    // The Decay EQ tab: Low Decay and High Decay as shelves, each as high as its multiplier, at its crossover.
    CHECK (picture.decaySecondsAt (reverb1::Visualizer::lowDecayHz) > picture.decaySecondsAt (reverb1::Visualizer::highDecayHz));
    auto& layers = picture.layerSwitch();
    const auto pickLayer = [&] (int index) {
        const int steps = history.undoSteps();
        auto& button = layers.segment (index);
        const auto at = host.editor->getLocalPoint (&button, button.getLocalBounds().getCentre());
        auto* target = host.editor->getComponentAt (at);
        REQUIRE (target == &button);
        click (*target);
        host.settle (50);
        CHECK (layers.chosen() == index);
        CHECK (button.getToggleState());
        CHECK (history.undoSteps() == steps);
    };
    CHECK (layers.isVisible());
    CHECK (layers.chosen() == 0);
    pickLayer (1);
    auto& decayEq = picture.decayEqLayer();
    CHECK (picture.isDecayEqShown());
    CHECK (decayEq.display().isVisible());
    CHECK_FALSE (display.isVisible());
    {
        auto& shelves = decayEq.editing();
        const auto low = shelves.band (1).eq, high = shelves.band (2).eq;
        CHECK (low.shape == plugkit::Shape::LowShelf);
        CHECK (high.shape == plugkit::Shape::HighShelf);
        CHECK_THAT (low.frequency, Catch::Matchers::WithinRel (250.0, 1.0e-4));
        CHECK_THAT (high.frequency, Catch::Matchers::WithinRel (4000.0, 1.0e-4));
        CHECK_THAT (low.gain, Catch::Matchers::WithinAbs (20.0 * std::log10 (static_cast<double> (host.value (ids::lowDecayId))), 1.0e-3));
        CHECK_FALSE (shelves.canDelete (1));
        const auto& format = shelves.parameters().gainMapping (1).format;
        REQUIRE (format);
        const auto times = juce::String::charToString (0x00d7);
        const auto approx = juce::String::fromUTF8 (" ≈ ");
        host.set (ids::decayId, 2.0f);
        CHECK (format (1.5) == "1.50" + times + approx + "3.00 s");
        const auto& treble = shelves.parameters().gainMapping (2).format;
        REQUIRE (treble);
        CHECK (treble (0.25) == "0.25" + times + approx + "500 ms");
        host.processor.setFreeze (true);
        CHECK (format (1.5) == "1.50" + times + dot + "Frozen");
        host.set (ids::decayId, 20.0f);
        host.processor.setFreeze (false);
        CHECK (treble (0.25) == "0.25" + times + dot + "Infinite");
        host.set (ids::decayId, 2.4f);
        CHECK (format (1.5) == "1.50" + times + approx + "3.60 s");
        auto& multiplier = host.parameter (ids::lowDecayId);
        CHECK_THAT (multiplier.convertFrom0to1 (multiplier.getValueForText (format (1.5))), WithinAbs (1.5, 0.001));

        // Up 6 dB on the low shelf doubles Low Decay (within its range); sideways moves the crossover. One undo step.
        const double before = host.value (ids::lowDecayId);
        const int steps = history.undoSteps();
        shelves.beginDrag ({ 1 });
        shelves.dragBy (0.5, 20.0 * std::log10 (1.5));
        shelves.endDrag();
        CHECK_THAT (static_cast<double> (host.value (ids::lowDecayId)), Catch::Matchers::WithinRel (before * 1.5, 0.01));
        CHECK_THAT (static_cast<double> (host.value (ids::lowDecayFrequencyId)), Catch::Matchers::WithinRel (125.0, 0.01));
        CHECK (history.undoSteps() == steps + 1);
        host.settle (50);
        CHECK_THAT (host.processor.heldSettings().lowDecayHz, Catch::Matchers::WithinRel (125.0, 0.01));
        // Down on the high shelf: shorter highs.
        const double highBefore = host.value (ids::highDecayId);
        shelves.beginDrag ({ 2 });
        shelves.dragBy (1.0, -3.0);
        shelves.endDrag();
        CHECK (host.value (ids::highDecayId) < highBefore);
    }
    pickLayer (0);
    CHECK (display.selection() == std::set<int> { 2 });
    CHECK (display.isVisible());
    CHECK_FALSE (decayEq.display().isVisible());

    // Another view hides the EQ.
    click (body.viewSwitch().segment (0));
    host.settle (50);
    CHECK_FALSE (display.isVisible());

    CHECK_FALSE (layers.isVisible());

    // The view is saved with the session and comes back.
    click (body.viewSwitch().segment (3));
    host.settle (50);
    const auto saved = harness::savedXml (host.processor);
    CHECK (saved->toString().contains ("frequency"));
}

TEST_CASE ("Field preserves the post EQ: Band 2's settings and undo step survive the view round trip")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    auto& display = picture.eq().display();
    click (body.viewSwitch().segment (3));
    host.settle (200);
    REQUIRE (picture.view() == View::frequency);
    REQUIRE (body.viewSwitch().chosen() == 3);

    // Band 2 starts out of use, so the double-click is what enables it.
    REQUIRE (! host.processor.heldSettings().postBands[0].inUse);
    const auto at = juce::Point<float> (static_cast<float> (display.getWidth()) * 0.5f, static_cast<float> (display.getHeight()) * 0.3f);
    display.mouseDoubleClick (harness::mouseEvent (display, at));
    host.settle (100);
    REQUIRE (host.value (ids::postBandId (2, "in_use")) > 0.5);
    const auto held = host.processor.heldSettings().postBands[0];
    REQUIRE (held.inUse);
    REQUIRE (held.gain > 0.0);
    const int steps = host.processor.session().editHistory().undoSteps();
    REQUIRE (steps > 0);

    click (body.viewSwitch().segment (2));
    settleSpan (host);
    REQUIRE (picture.view() == View::field);
    REQUIRE (body.viewSwitch().chosen() == 2);

    click (body.viewSwitch().segment (3));
    host.settle (200);
    REQUIRE (picture.view() == View::frequency);
    REQUIRE (body.viewSwitch().chosen() == 3);
    const auto after = host.processor.heldSettings().postBands[0];
    CHECK (after.inUse == held.inUse);
    CHECK (after.frequency == held.frequency);
    CHECK (after.gain == held.gain);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
}

TEST_CASE ("Field hits keep ageing through Frequency and return during uninterrupted playback", "[reverb67]")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    click (body.viewSwitch().segment (2));
    settleSpan (host);
    REQUIRE (picture.view() == View::field);
    REQUIRE (picture.hits().empty());

    // Prepare once, then feed the same processor continuously. playHits would re-prepare the Engine on every call.
    constexpr int block = 960;
    constexpr double tickSeconds = 0.02;
    host.fixTickSeconds (tickSeconds);
    host.processor.prepareToPlay (48000.0, block);
    juce::AudioBuffer<float> buffer (std::max (host.processor.getTotalNumInputChannels(), host.processor.getTotalNumOutputChannels()), block);
    juce::MidiBuffer midi;
    const int mainChannels = host.processor.getMainBusNumInputChannels();
    auto playBlock = [&] (bool hit) {
        buffer.clear();
        if (hit)
            for (int i = 0; i < block; ++i)
                for (int ch = 0; ch < mainChannels; ++ch)
                    buffer.setSample (ch, i, static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * 440.0 * i / 48000.0)));
        const int before = host.editorTick().count();
        host.processor.processBlock (buffer, midi);
        REQUIRE (host.settleUntil ([&] { return host.editorTick().count() > before; }));
    };

    const auto settings = host.processor.heldSettings();
    const int steps = host.processor.session().editHistory().undoSteps();

    playBlock (true);
    REQUIRE (picture.hits().size() == 1);
    const double originalAge = picture.hits().front();
    const int originalTick = host.editorTick().count();

    click (body.viewSwitch().segment (3));
    REQUIRE (host.settleUntil ([&] { return picture.view() == View::frequency && picture.eq().display().isVisible(); }));

    // Twenty silent blocks allow the input follower to fall below the first hit, while the existing tail keeps
    // playing. Count actual editor ticks, not wall time or an assumed one timer callback per audio block.
    for (int i = 0; i < 20; ++i)
        playBlock (false);
    REQUIRE (picture.hits().size() == 1);
    const auto expectedAge = [&] { return originalAge + tickSeconds * (host.editorTick().count() - originalTick); };
    CHECK_THAT (picture.hits().front(), WithinAbs (expectedAge(), 1.0e-8));
    CHECK (picture.hits().front() > originalAge);

    // An onset while Frequency shows must be retained too, not just the one recorded before entering it.
    playBlock (true);
    REQUIRE (picture.hits().size() == 2);
    CHECK_THAT (picture.hits().front(), WithinAbs (expectedAge(), 1.0e-8));
    CHECK (picture.hits().back() < picture.hits().front());
    const auto agesInFrequency = picture.hits();
    const int frequencyTick = host.editorTick().count();

    click (body.viewSwitch().segment (2));
    REQUIRE (host.settleUntil ([&] { return picture.view() == View::field && ! picture.eq().display().isVisible(); }));
    playBlock (false);
    REQUIRE (picture.hits().size() == agesInFrequency.size());
    const double elapsed = tickSeconds * (host.editorTick().count() - frequencyTick);
    REQUIRE (elapsed > 0.0);
    for (std::size_t i = 0; i < agesInFrequency.size(); ++i)
        CHECK_THAT (picture.hits()[i], WithinAbs (agesInFrequency[i] + elapsed, 1.0e-8));

    CHECK (host.processor.heldSettings() == settings);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
}

TEST_CASE ("Frequency shows what plays: the input's spectrum and the reverb's, from the moment the view opens")
{
    Editor host;
    auto& body = bodyOf (host);
    const auto& picture = body.visualizer();
    click (body.viewSwitch().segment (3));
    host.settle (100);
    playHits (host, 1.0);
    // The hits are a 440 Hz tone: both spectra show it well above the floor, and far above 5 kHz.
    const auto& input = picture.analyzerSpectrum (reverb1::AnalysisTap::input);
    const auto& wet = picture.analyzerSpectrum (reverb1::AnalysisTap::wet);
    CHECK (input.levelDb (440.0, 0.0) > -60.0);
    CHECK (wet.levelDb (440.0, 0.0) > -60.0);
    CHECK (input.levelDb (440.0, 0.0) > input.levelDb (5000.0, 0.0) + 20.0);
}

TEST_CASE ("Freeze Space taps latch while long holds release on key-up, focus loss and close")
{
    Editor host;
    host.settle();
    auto& body = bodyOf (host);
    auto& freeze = body.freezeButton();
    const juce::KeyPress space (juce::KeyPress::spaceKey);
    freeze.grabKeyboardFocus();
    REQUIRE (host.press (space));
    CHECK (host.processor.freezeOn());
    CHECK_FALSE (freeze.isHeldOn());
    CHECK (staple::helpTextOf (freeze).contains ("Latched"));
    REQUIRE (host.press (space));
    CHECK_FALSE (host.processor.freezeOn());

    REQUIRE (host.hold (space));
    REQUIRE (host.processor.freezeOn());
    REQUIRE (freeze.isHeldOn());
    CHECK (staple::helpTextOf (freeze).contains ("Holding"));
    juce::Thread::sleep (staple::tokens::controls::momentaryHoldMs + 10);
    REQUIRE (host.hold (space)); // Key repeat must not restart the clock.
    host.release();
    CHECK_FALSE (host.processor.freezeOn());
    CHECK_FALSE (freeze.isHeldOn());

    REQUIRE (host.hold (space));
    REQUIRE (host.processor.freezeOn());
    body.keyListenButton().grabKeyboardFocus();
    CHECK_FALSE (host.processor.freezeOn());
    host.release();
    freeze.grabKeyboardFocus();
    REQUIRE (host.hold (space));
    REQUIRE (host.processor.freezeOn());
    host.editor.reset();
    CHECK_FALSE (host.processor.freezeOn());
}
