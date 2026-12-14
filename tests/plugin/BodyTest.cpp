// The editor's body: the controls up front and in the advanced row, each on its host parameter and titled for a screen
// reader; the Pre-delay knob following Sync; the footer's selectors; the footer's Advanced and the visualizer's view, kept with the
// session but in no Preset and no undo step, the view staying as a Preset loads; the Gate reading Off while off; the
// preset bar's Lock Mix and its modified mark; the Key meter and its Gate Threshold line; the visualizer's drags
// (Pre-delay, Tone and Decay in Tail; Size and Distance in Room; Pre-delay, Decay and Width in Field); Freeze's tint,
// caption, with no state light; Duck's band; no Space name in the corner; the missing-Sidechain message; the level feed; Tab's order;
// and the snapshots.

#include "Parameters.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/KeyMeter.h"
#include "plugkit/ui/PresetBar.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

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

TEST_CASE ("Up front: Decay, Pre-delay and Mix, Color, Duck & Gate, Freeze on the top bar and Advanced in the footer, each titled and with its hint")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    for (const auto* title : { "Decay", "Pre-delay", "Mix", "Tone", "Distance", "Shimmer" })
    {
        CAPTURE (title);
        host.showing<staple::Knob> (title);
    }
    for (const auto* title : { "Sync", "Freeze", "Advanced controls", "Global Bypass", "Duck & Gate", "Tail", "Room", "Field", "Space", "Lock Mix" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
    CHECK (body.decayControl().hintText() == "How long it rings");
    CHECK (body.preDelayControl().hintText() == "Gap before the space");
    CHECK (body.mixControl().hintText() == "How much space you hear");
    CHECK (body.labelledKnob (ids::toneId).hintText() == "Dark to bright");
    CHECK (body.labelledKnob (ids::distanceId).hintText() == "Near to far");
    CHECK (body.labelledKnob (ids::shimmerId).hintText() == "Rising octaves");
    auto& panel = body.duckGatePanel();
    const auto helpOf = [&body] (juce::Component& c) { return staple::helpAt (&c, &body).text; };
    CHECK (helpOf (panel.firstKnob()) == "Dip while you play");
    CHECK (helpOf (panel.threshold()).startsWith ("Stop with the key"));
    CHECK (helpOf (panel.secondKnob()) == "How fast it closes");
    CHECK (helpOf (body.keyChoice()).startsWith ("What Duck and the Gate listen to"));
    // The defaults read as the spec has them: Shimmer reads 0% (not Off).
    CHECK (body.decayControl().valueText() == "2.40 s");
    CHECK (body.preDelayControl().valueText() == "20 ms");
    CHECK (body.mixControl().valueText() == "25%");
    CHECK (body.labelledKnob (ids::toneId).valueText() == "7.00 kHz");
    CHECK (body.labelledKnob (ids::distanceId).valueText() == "40%");
    CHECK (body.labelledKnob (ids::shimmerId).valueText() == "0%");
    CHECK_FALSE (body.visualizer().hasStateLight());
    // The advanced row waits for the footer's Advanced.
    for (const auto* id : { ids::sizeId, ids::lowDecayId, ids::highDecayId, ids::modulationId, ids::gateHoldId })
    {
        CAPTURE (id);
        CHECK_FALSE (body.labelledKnob (id).isShowing());
    }
    CHECK_FALSE (body.ring (ids::diffusionId).isShowing());
    // Width, Low Cut and Shimmer Pitch on Mix's, Tone's and Shimmer's rings, titled as their parameters.
    for (const auto* id : { ids::widthId, ids::lowCutId, ids::shimmerPitchId })
    {
        CAPTURE (id);
        CHECK (body.ring (id).isShowing());
        CHECK (body.ring (id).getTitle() == host.parameter (id).getName (64));
    }
    CHECK (body.ring (ids::lowCutId).getFill() == staple::ParameterRing::Fill::band);
    CHECK (body.ring (ids::shimmerPitchId).isStepped());
    // Duck & Gate waits, closed, behind the » beside Mix.
    CHECK_FALSE (panel.isShowing());
    // eq1's floating shape: the slab is a bell slab on the body's bottom, centred and as wide as its row, well short of
    // the body's width. The visualizer runs down behind its bell and keeps its picture above it; the Key and Output
    // meters sit at its right in that order, ending above the slab; the view switch sits in the visualizer.
    const auto slab = body.controlSlab().getBounds();
    CHECK (body.controlSlab().bellHeight() == staple::ControlSlab::bell);
    CHECK (slab.getBottom() == body.getHeight());
    CHECK (std::abs (slab.getCentreX() - body.getLocalBounds().getCentreX()) <= 1);
    CHECK (slab.getWidth() < body.getWidth() - 200);
    CHECK (body.visualizer().getBottom() == staple::ControlSlab::displayBottom (slab));
    CHECK (body.visualizer().getBottom() - body.visualizer().coveredBottom() == slab.getY());
    // One meter at the right edge, Out: the key's level is in the Gate's fader.
    CHECK (body.outputMeter().getBottom() <= slab.getY());
    CHECK (body.outputMeter().getX() >= body.visualizer().getRight());
    CHECK (body.outputMeter().getBottom() <= body.visualizer().getBottom());
    CHECK (harness::findChild<plugkit::ui::KeyMeter> (body) == nullptr);
    CHECK (body.viewSwitch().getParentComponent() == &body.visualizer());
    CHECK (body.visualizer().getLocalBounds().contains (body.viewSwitch().getBounds()));
}

TEST_CASE ("The suite's layout: no side column, Freeze compact on the top bar, Sync over Pre-delay, the groups at their own widths on the floating slab")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    const auto inBody = [&body] (juce::Component& c) { return body.getLocalArea (c.getParentComponent(), c.getBounds()); };

    // Freeze: a compact pill with the freeze icon on the visualizer's top bar, a light gap after the View Switch (no
    // State Light: Freeze itself says whether the tail rings or holds), inside the visualizer; it stays put as it lights.
    auto& freeze = body.freezeButton();
    const auto views = inBody (body.viewSwitch());
    CHECK (freeze.isCompact());
    CHECK (freeze.getHeight() == reverb1::PillButton::compactHeight);
    CHECK (freeze.getX() == views.getRight() + plugkit::ui::TimeEffectView::lightGap);
    CHECK (std::abs (freeze.getBounds().getCentreY() - views.getCentreY()) <= 1);
    CHECK (body.visualizer().getBounds().contains (freeze.getBounds()));
    const auto freezeAt = freeze.getBounds();
    host.processor.setFreeze (true);
    host.settleUntil ([&] { return body.visualizer().isFrozen(); });
    CHECK (body.visualizer().isFrozen());
    CHECK (freeze.getBounds() == freezeAt);
    host.processor.setFreeze (false);

    // Sync: an icon above Pre-delay's knob, centred on it.
    auto& sync = body.syncButton();
    const auto syncArea = inBody (sync);
    const auto preDelayKnob = inBody (body.preDelayControl().knob());
    CHECK (std::abs (syncArea.getCentreX() - preDelayKnob.getCentreX()) <= 1);
    CHECK (syncArea.getBottom() <= preDelayKnob.getY());
    CHECK (body.controlSlab().getBounds().contains (syncArea));

    // The main row's two groups, the HeroRow (Decay, Pre-delay and Mix on plugkit's columns) and Color, the group gap
    // apart, fill the floating slab's inside, which is as wide as they are.
    const auto& slab = body.controlSlab().getBounds();
    const int left = inBody (body.decayControl()).getX();
    const int heroesRight = inBody (body.mixControl()).getRight();
    const int colorLeft = body.labelledKnob (ids::toneId).getX(), colorRight = body.labelledKnob (ids::shimmerId).getRight();
    CHECK (body.decayControl().getWidth() == staple::mainPanel::heroColumn);
    CHECK (heroesRight - left == staple::mainPanel::heroesWidth (3));
    CHECK (body.labelledKnob (ids::toneId).getWidth() == staple::tokens::layout::controlColumn);
    const int edgeLeft = left - (slab.getX() + staple::ControlSlab::paddingSide);
    const int edgeRight = slab.getRight() - staple::ControlSlab::paddingSide - colorRight;
    CHECK (std::abs (colorLeft - heroesRight - staple::tokens::layout::groupGap) <= 1);
    CHECK (std::abs (edgeLeft) <= 1);
    CHECK (std::abs (edgeRight) <= 1);
    CHECK_FALSE (sync.getBounds().intersects (freeze.getBounds()));
}

TEST_CASE ("The footer as every plugin's: Global Bypass at the far left, then Space, and at the right Advanced, the Output readout and UI Scale")
{
    Editor host;
    auto& footer = editorOf (host).footer();
    host.settle();
    const auto gap = staple::tokens::footer::gap;
    auto& bypass = footer.globalBypass();
    CHECK (bypass.getX() == staple::tokens::footer::inset);
    CHECK (footer.spaceSelector().getX() == bypass.getRight() + gap);
    CHECK (footer.advancedToggle().getRight() + gap == footer.outputReadout().getX());
    CHECK (footer.outputReadout().getRight() + gap == footer.uiScaleMenu().getX());
    CHECK (footer.spaceSelector().getRight() < footer.advancedToggle().getX());
    for (juce::Component* c : { static_cast<juce::Component*> (&bypass), static_cast<juce::Component*> (&footer.spaceSelector()),
                                static_cast<juce::Component*> (&footer.advancedToggle()), static_cast<juce::Component*> (&footer.outputReadout()) })
        CHECK (c->getHeight() == staple::tokens::footer::itemHeight);

    // Global Bypass: "Bypassed" shows beside it, and the selectors move over to make room.
    const int spaceBefore = footer.spaceSelector().getX();
    host.set (ids::globalBypassId, 1.0f);
    host.settleUntil ([&] { return bypass.isBypassedLabelShown(); });
    host.settle();
    CHECK (bypass.isBypassedLabelShown());
    CHECK (footer.spaceSelector().getX() > spaceBefore);
    host.set (ids::globalBypassId, 0.0f);
}

TEST_CASE ("Every knob moves its own host parameter, the advanced row's too, and the buttons and Shimmer Pitch theirs")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    body.mainRow().showPanel (body.mixControl(), true, false);
    host.settle();
    for (const auto* id : { ids::decayId, ids::preDelayId, ids::mixId, ids::toneId, ids::distanceId, ids::shimmerId, ids::duckId,
                            ids::sizeId, ids::lowDecayId, ids::highDecayId, ids::modulationId, ids::gateHoldId, ids::gateReleaseId })
    {
        CAPTURE (id);
        auto& knob = host.showing<staple::Knob> (host.parameter (id).getName (64));
        knob.setValue (knob.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-6));
        knob.setValue (knob.getMaximum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (1.0, 1.0e-6));
    }
    CHECK (body.labelledKnob (ids::sizeId).hintText() == "Room size");
    for (const auto* id : { ids::widthId, ids::lowCutId, ids::diffusionId })
    {
        CAPTURE (id);
        auto& ring = body.ring (id);
        ring.setValue (ring.getMinimum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (0.0, 1.0e-6));
        ring.setValue (ring.getMaximum(), juce::sendNotificationSync);
        CHECK_THAT (host.parameter (id).getValue(), WithinAbs (1.0, 1.0e-6));
    }
    const auto helpOf = [&body] (juce::Component& c) { return staple::helpAt (&c, &body).text; };
    CHECK (helpOf (body.ring (ids::lowCutId)).endsWith ("thin the space"));
    CHECK (helpOf (body.ring (ids::diffusionId)).endsWith ("echoes to wash"));
    CHECK (helpOf (body.ring (ids::widthId)).endsWith ("stereo size"));
    CHECK (body.labelledKnob (ids::lowDecayId).hintText() == "Bass length");
    CHECK (body.labelledKnob (ids::highDecayId).hintText() == "Treble length");
    CHECK (body.labelledKnob (ids::modulationId).hintText() == "Movement");
    CHECK (body.labelledKnob (ids::gateHoldId).hintText() == "Stays open");
    // Decay at its top reads Infinite.
    CHECK (body.decayControl().knob().getValue() >= body.decayControl().knob().getMaximum());
    host.settle();
    CHECK (body.decayControl().valueText() == "Infinite");

    click (body.syncButton());
    CHECK (host.value (ids::preDelaySyncId) > 0.5f);
    click (body.gateButton());
    CHECK (host.value (ids::gateId) > 0.5f);
    click (body.freezeButton());
    CHECK (host.processor.freezeOn());

    // Shimmer Pitch on Shimmer's stepped ring: the intervals as the mockups read them, a detent each, a pick one undo
    // step.
    auto& pitch = body.ring (ids::shimmerPitchId);
    CHECK (pitch.numChoices() == 5);
    CHECK (juce::roundToInt (pitch.getValue()) == 2);
    CHECK (pitch.ringValue() == "+12");
    CHECK (pitch.getTextFromValue (0.0) == minus + "12");
    const int steps = host.processor.session().editHistory().undoSteps();
    pitch.commitTypedText ("+24");
    CHECK (host.processor.heldSettings().shimmerSemitones == 24);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    host.set (ids::shimmerPitchId, 1.0f);
    host.settleUntil ([&] { return juce::roundToInt (pitch.getValue()) == 1; });
    CHECK (juce::roundToInt (pitch.getValue()) == 1);
}

TEST_CASE ("The Pre-delay knob sets the Note Value while Sync is on, the time in ms while off")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& knob = body.preDelayControl().knob();
    CHECK (body.preDelayParameterId() == ids::preDelayId);
    CHECK (knob.getTitle() == "Pre-delay");
    host.set (ids::preDelaySyncId, 1.0f);
    host.set (ids::preDelayNoteId, noteChoice (plugkit::NoteLength::thirtySecond));
    host.settleUntil ([&] { return body.preDelayControl().valueText() == "1/32"; });
    CHECK (body.preDelayParameterId() == ids::preDelayNoteId);
    CHECK (knob.getTitle() == "Pre-delay Note Value");
    CHECK (body.preDelayControl().valueText() == "1/32");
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
    CHECK (body.preDelayControl().valueText() == "1/8");
    CHECK (typed ("1/4d") == plugkit::NoteValue { NoteLength::quarter, NoteFeel::dotted });
    CHECK (typed ("1/16t") == plugkit::NoteValue { NoteLength::sixteenth, NoteFeel::triplet });
    CHECK (typed ("d") == plugkit::NoteValue { NoteLength::sixteenth, NoteFeel::dotted });
    CHECK (typed ("3/16") == plugkit::NoteValue { NoteLength::eighth, NoteFeel::dotted });
    // A note past reverb1's list (1/64 to 1/2) is held to its end.
    CHECK (typed ("1/1") == plugkit::noteValueAt (reverb1::noteValueCount - 1, reverb1::noteValueCount));

    host.set (ids::preDelaySyncId, 0.0f);
    host.set (ids::preDelayId, 45.0f);
    host.settleUntil ([&] { return body.preDelayControl().valueText() == "45 ms"; });
    CHECK (body.preDelayParameterId() == ids::preDelayId);
    CHECK (body.preDelayControl().valueText() == "45 ms");
}

TEST_CASE ("Typed values take plugkit's shortcuts: a k for thousands on Tone, a % on Mix")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& tone = host.showing<staple::Knob> ("Tone");
    CHECK (tone.commitTypedText ("4.5k"));
    CHECK_THAT (host.value (ids::toneId), WithinAbs (4500.0, 1.0));
    auto& mix = body.mixControl().knob();
    CHECK (mix.commitTypedText ("40%"));
    CHECK_THAT (host.value (ids::mixId), WithinAbs (40.0, 1.0e-3));
}

TEST_CASE ("The footer's Space selector picks the Space, one undo step; a Space moves no knob")
{
    Editor host;
    auto& footer = editorOf (host).footer();
    host.settle();
    CHECK (footer.spaceSelector().getLabel() == "Space");
    CHECK (footer.spaceSelector().chip().getButtonText() == "Hall");
    host.set (ids::decayId, 5.0f);
    const auto before = host.processor.heldSettings();
    const int steps = host.processor.session().editHistory().undoSteps();
    footer.spaceSelector().chip().pick (static_cast<int> (reverb1::Space::plate));
    const auto held = host.processor.heldSettings();
    CHECK (held.space == reverb1::Space::plate);
    CHECK_THAT (held.decaySeconds, WithinAbs (before.decaySeconds, 1.0e-6));
    CHECK_THAT (held.toneHz, WithinAbs (before.toneHz, 1.0e-6));
    CHECK_THAT (held.size, WithinAbs (before.size, 1.0e-6));
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    host.settleUntil ([&] { return footer.spaceSelector().chip().getButtonText() == "Plate"; });
    CHECK (footer.spaceSelector().chip().getButtonText() == "Plate");
}

TEST_CASE ("The visualizer names no Space in its corner: the footer's Space selector already shows it")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    host.settle();
    CHECK (picture.cornerName().isEmpty());
    host.set (ids::spaceId, static_cast<float> (reverb1::spaces.back()));
    host.settle();
    CHECK (picture.cornerName().isEmpty());
}

TEST_CASE ("The footer's Advanced opens the advanced row above the main row; it stays as the editor reopens, is saved with the session, and is in no Preset or undo step")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& advanced = editorOf (host).footer().advancedToggle();
    host.settle();
    CHECK_FALSE (advanced.isOpen());
    const auto advancedAt = advanced.getScreenBounds();
    const auto mainRowTop = [&] { return bodyOf (host).getLocalArea (&bodyOf (host).decayControl(), bodyOf (host).decayControl().getLocalBounds()).getY(); };
    const int topBefore = mainRowTop();
    const auto slabBefore = body.controlSlab().getBounds();
    const int visualizerBottomBefore = body.visualizer().getBottom();
    const int steps = host.processor.session().editHistory().undoSteps();
    click (advanced);
    host.settle();
    CHECK (body.isExpanded());
    CHECK (host.processor.expandedView());
    CHECK (advanced.isOpen());
    // Advanced stays put as the row opens.
    CHECK (advanced.getScreenBounds() == advancedAt);
    CHECK (host.processor.session().editHistory().undoSteps() == steps);
    for (const auto* id : { ids::sizeId, ids::lowDecayId, ids::highDecayId, ids::modulationId, ids::gateHoldId })
    {
        CAPTURE (id);
        auto& k = body.labelledKnob (id);
        CHECK (k.isShowing());
        CHECK (k.getBottom() <= mainRowTop());
    }
    CHECK (body.ring (ids::diffusionId).isShowing());
    // The slab grows up, the visualizer's bottom rising with it so the display still runs just behind the bell, and stays floating: on the bottom,
    // centred, no wider than the advanced row needs and short of the body's width; the main row stays where it was.
    const auto slabOpen = body.controlSlab().getBounds();
    CHECK (slabOpen.getY() < slabBefore.getY());
    CHECK (slabOpen.getBottom() == slabBefore.getBottom());
    CHECK (std::abs (slabOpen.getCentreX() - body.getLocalBounds().getCentreX()) <= 1);
    CHECK (slabOpen.getWidth() >= slabBefore.getWidth());
    CHECK (slabOpen.getWidth() < body.getWidth() - 100);
    CHECK (body.visualizer().getBottom() < visualizerBottomBefore);
    CHECK (body.visualizer().getBottom() == staple::ControlSlab::displayBottom (slabOpen));
    CHECK (body.visualizer().getBottom() - body.visualizer().coveredBottom() == slabOpen.getY());
    CHECK (std::abs (mainRowTop() - topBefore) <= 1);

    reopen (host);
    CHECK (bodyOf (host).isExpanded());
    CHECK (bodyOf (host).labelledKnob (ids::sizeId).isShowing());
    CHECK (editorOf (host).footer().advancedToggle().isOpen());

    const auto session = savedSession (host.processor);
    {
        host::TemporaryProcessor other;
        CHECK_FALSE (other.expandedView());
        other.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
        CHECK (other.expandedView());
    }
    const auto preset = host.processor.session().presetState();
    CHECK_FALSE (preset.hasProperty ("advanced"));
    CHECK_FALSE (preset.hasProperty ("view"));
    host::TemporaryProcessor closed;
    REQUIRE (host.processor.session().loadPreset (closed.session().presetState(), "Test"));
    host.settle();
    CHECK (bodyOf (host).isExpanded());

    // A restored session that closes it closes the row, and the footer's Advanced shows it closed; a second click
    // opens it again.
    {
        host::TemporaryProcessor fresh;
        const auto closedSession = savedSession (fresh);
        host.processor.setStateInformation (closedSession.getData(), static_cast<int> (closedSession.getSize()));
    }
    host.settleUntil ([&] { return ! editorOf (host).footer().advancedToggle().isOpen(); });
    CHECK_FALSE (bodyOf (host).isExpanded());
    CHECK_FALSE (editorOf (host).footer().advancedToggle().isOpen());
    CHECK_FALSE (bodyOf (host).labelledKnob (ids::sizeId).isShowing());
    click (editorOf (host).footer().advancedToggle());
    host.settle();
    CHECK (bodyOf (host).isExpanded());

    // Opened or closed by the body, the footer's Advanced shows it at once, with no tick in between.
    bodyOf (host).setExpanded (false);
    CHECK_FALSE (editorOf (host).footer().advancedToggle().isOpen());
    bodyOf (host).setExpanded (true);
    CHECK (editorOf (host).footer().advancedToggle().isOpen());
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

TEST_CASE ("The preset bar offers Lock Mix, and a changed Preset shows its name with the modified mark, never Custom")
{
    Editor host;
    host.settle();
    auto& lock = host.showing<juce::Button> ("Lock Mix");
    CHECK_FALSE (lock.getToggleState());
    CHECK (host.processor.session().offersLockMix());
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

TEST_CASE ("The Gate's fader and Release grey while the Gate is off, with Hold; on, Tail reads where it closes")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    body.mainRow().showPanel (body.mixControl(), true, false);
    host.settle();
    auto& panel = body.duckGatePanel();
    CHECK_FALSE (body.gateButton().getToggleState());
    CHECK_FALSE (panel.threshold().isEnabled());
    CHECK_FALSE (panel.secondKnob().isEnabled());
    CHECK (panel.firstKnob().isEnabled());
    host.set (ids::gateId, 1.0f);
    host.settleUntil ([&] { return body.gateButton().getToggleState() && body.visualizer().gateClosesAt().has_value(); });
    CHECK (panel.threshold().isEnabled());
    CHECK (panel.secondKnob().isEnabled());
    CHECK (body.labelledKnob (ids::gateHoldId).valueText() == "250 ms");
    // In Tail, the gate's readout.
    CHECK (body.visualizer().gateClosesAt().has_value());
    CHECK (body.visualizer().gateReadout() == "Gate closes" + dot + "hold 250 ms");
    host.set (ids::gateId, 0.0f);
    host.settleUntil ([&] { return ! body.gateButton().getToggleState() && ! body.visualizer().gateClosesAt().has_value(); });
    CHECK_FALSE (body.visualizer().gateClosesAt().has_value());
}

TEST_CASE ("Duck & Gate slides out beside Mix: the Gate's fader over the key's level, its switch, Key, Duck and Release; the opener lights while it is at work")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    auto& row = body.mainRow();
    auto& mix = body.mixControl();
    auto& panel = body.duckGatePanel();
    REQUIRE (row.opener (mix) != nullptr);
    CHECK (row.opener (mix)->getTitle() == "Duck & Gate");
    CHECK (row.opener (body.decayControl()) == nullptr);
    CHECK (row.opener (body.preDelayControl()) == nullptr);
    CHECK_FALSE (row.isPanelOpen (mix));
    CHECK_FALSE (host.processor.duckGateOpen());
    CHECK_FALSE (row.isSectionLit (mix));
    host.set (ids::duckId, 30.0f);
    host.settleUntil ([&] { return row.isSectionLit (mix); });
    CHECK (row.isSectionLit (mix));
    host.set (ids::duckId, 0.0f);
    host.settleUntil ([&] { return ! row.isSectionLit (mix); });
    CHECK_FALSE (row.isSectionLit (mix));
    host.set (ids::gateId, 1.0f);
    host.settleUntil ([&] { return row.isSectionLit (mix); });
    CHECK (row.isSectionLit (mix));

    const int closedWidth = body.controlSlab().getWidth();
    click (*row.opener (mix));
    host.settleUntil ([&] { return row.isPanelOpen (mix) && panel.getWidth() == staple::tokens::slideOut::width; });
    CHECK (host.processor.duckGateOpen());
    CHECK (panel.isShowing());
    CHECK (body.controlSlab().getWidth() > closedWidth);
    const auto panelArea = body.getLocalArea (&panel, panel.getLocalBounds());
    CHECK (body.controlSlab().getBounds().contains (panelArea));
    CHECK (panelArea.getX() > body.getLocalArea (&mix, mix.getLocalBounds()).getCentreX());
    CHECK (body.gateButton().getParentComponent() == &panel);
    CHECK (body.keyChoice().getParentComponent() == &panel);
    CHECK (body.keyChoice().getButtonText() == "Input");
    for (const auto* title : { "Gate Threshold", "Duck", "Gate Release", "Gate", "Key Source" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }

    // It stays open as the editor closes and opens again, and is in no Preset and no session.
    reopen (host);
    CHECK (bodyOf (host).mainRow().isPanelOpen (bodyOf (host).mixControl()));
    CHECK (bodyOf (host).duckGatePanel().isShowing());
    CHECK_FALSE (host.processor.session().presetState().hasProperty ("duckGate"));
    const auto session = savedSession (host.processor);
    host::TemporaryProcessor other;
    other.setStateInformation (session.getData(), static_cast<int> (session.getSize()));
    CHECK_FALSE (other.duckGateOpen());
}

TEST_CASE ("The Duck & Gate panel's controls move their own parameters, one undo step each")
{
    Editor host;
    auto& body = bodyOf (host);
    body.mainRow().showPanel (body.mixControl(), true, false);
    host.settle();
    auto& panel = body.duckGatePanel();
    auto& history = host.processor.session().editHistory();

    int steps = history.undoSteps();
    click (body.gateButton());
    CHECK (host.value (ids::gateId) > 0.5f);
    CHECK (history.undoSteps() == steps + 1);
    host.settleUntil ([&] { return panel.threshold().isEnabled(); });

    for (auto [dial, id] : { std::pair { &panel.firstKnob(), ids::duckId }, std::pair { &panel.secondKnob(), ids::gateReleaseId } })
    {
        CAPTURE (id);
        CHECK (dial->getTitle() == host.parameter (id).getName (64));
        steps = history.undoSteps();
        const float before = host.parameter (id).getValue();
        const auto centre = dial->getLocalBounds().toFloat().getCentre();
        drag (*dial, centre, centre.translated (0.0f, -40.0f));
        CHECK (host.parameter (id).getValue() > before);
        CHECK (history.undoSteps() == steps + 1);
    }

    auto& fader = panel.threshold();
    const float y = fader.thumbCentreY (fader.getValue());
    const juce::Point<float> from { fader.getWidth() / 2.0f, y };
    steps = history.undoSteps();
    drag (fader, from, from.translated (0.0f, -15.0f));
    CHECK (host.value (ids::gateThresholdId) > -40.0f);
    CHECK (history.undoSteps() == steps + 1);

    steps = history.undoSteps();
    body.keyChoice().pick (static_cast<int> (reverb1::KeySource::sidechain));
    CHECK (host.processor.heldSettings().keySource == reverb1::KeySource::sidechain);
    CHECK (history.undoSteps() == steps + 1);
    host.settleUntil ([&] { return body.keyChoice().getButtonText() == "Sidechain"; });
    CHECK (body.keyChoice().getButtonText() == "Sidechain");
}

TEST_CASE ("The Gate's fader shows the key's level: the input, or the Sidechain on Key Source Sidechain, and nothing with none connected")
{
    Editor host;
    auto& body = bodyOf (host);
    body.mainRow().showPanel (body.mixControl(), true, false);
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

TEST_CASE ("In Tail, dragging the top of the tail up brightens Tone and the tail's end sideways sets Decay, a double-click resetting it")
{
    Editor host;
    auto& picture = bodyOf (host).visualizer();
    settleSpan (host);
    CHECK (picture.toneReadout() == "Tone" + dot + "7.00 kHz");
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

    // High Decay x0.6: the highs ring 1.44 s, their handle 0.35 of the way along.
    settleSpan (host);
    const auto highs = picture.highDecayPoint();
    CHECK (highs.y > picture.plotArea().getCentreY());
    CHECK (picture.hitTest (juce::roundToInt (highs.x), juce::roundToInt (highs.y)));
    steps = host.processor.session().editHistory().undoSteps();
    drag (picture, highs, highs.translated (-perSecond * 0.2f, 0.0f)); // 0.504 s to 0.304 s: the highs ring 0.869 s
    CHECK_THAT (host.value (ids::highDecayId), WithinAbs (0.869 / 2.4, 0.02));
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

TEST_CASE ("Freeze tints the view ice blue, the state light reading Frozen, and lights the Freeze button")
{
    Editor host;
    auto& body = bodyOf (host);
    auto& picture = body.visualizer();
    host.settle();
    CHECK_FALSE (picture.isFrozen());
    CHECK (picture.accent() == staple::tokens::colour::curveMain);
    host.processor.setFreeze (true);
    host.settleUntil ([&] { return picture.isFrozen(); });
    CHECK (picture.isFrozen());
    CHECK (picture.accent() == staple::tokens::colour::freeze);
    CHECK (body.freezeButton().getToggleState());
    host.processor.setFreeze (false);
    host.settleUntil ([&] { return ! picture.isFrozen(); });
    CHECK_FALSE (picture.isFrozen());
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
    host.settleUntil ([&] { return picture.message().isNotEmpty(); });
    CHECK (juce::String (picture.message()) == reverb1::Visualizer::missingSidechainText);
    playHits (host, 0.2, 0.5);
    host.settleUntil ([&] { return picture.message().isEmpty(); });
    CHECK (picture.message().isEmpty());

    host.editor.reset();
    removeSidechain (host);
    reopen (host);
    playHits (host, 0.2, 0.5);
    CHECK (juce::String (bodyOf (host).visualizer().message()) == reverb1::Visualizer::missingSidechainText);
    host.set (ids::keySourceId, static_cast<float> (reverb1::KeySource::input));
    host.settleUntil ([&] { return bodyOf (host).visualizer().message().isEmpty(); });
    CHECK (bodyOf (host).visualizer().message().isEmpty());
}

TEST_CASE ("The level feed: the input's peak, the key's (the input, or the Sidechain on Key Source Sidechain), and the tail's")
{
    Editor host;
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
    CHECK_THAT (levels.inputDb, WithinAbs (-12.04, 0.05));
    CHECK_THAT (levels.keyDb, WithinAbs (-12.04, 0.05));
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

TEST_CASE ("Tab goes as the eye does: the view and Freeze, the main row left to right, then the advanced row")
{
    Editor host;
    auto& body = bodyOf (host);
    body.setExpanded (true);
    host.settle();
    const auto orderOf = [] (juce::Component& c) { return c.getExplicitFocusOrder(); };
    CHECK (orderOf (body.visualizer()) < orderOf (body.freezeButton()));
    CHECK (orderOf (body.freezeButton()) < orderOf (body.mainRow()));
    // Sync before Pre-delay's knob, inside its hero.
    CHECK (orderOf (body.syncButton()) < orderOf (body.preDelayControl().knob()));
    CHECK (orderOf (body.mainRow()) < orderOf (body.labelledKnob (ids::toneId)));
    CHECK (orderOf (body.labelledKnob (ids::toneId)) < orderOf (body.ring (ids::lowCutId)));
    CHECK (orderOf (body.ring (ids::lowCutId)) < orderOf (body.labelledKnob (ids::distanceId)));
    CHECK (orderOf (body.labelledKnob (ids::shimmerId)) < orderOf (body.ring (ids::shimmerPitchId)));
    CHECK (orderOf (body.ring (ids::shimmerPitchId)) < orderOf (body.labelledKnob (ids::sizeId)));
    CHECK (orderOf (body.labelledKnob (ids::modulationId)) < orderOf (body.labelledKnob (ids::gateHoldId)));

    // The traversal itself: Decay, Pre-delay and Mix, Mix's », then the open panel's controls, then Color.
    body.mainRow().showPanel (body.mixControl(), true, false);
    host.settle();
    juce::KeyboardFocusTraverser traverser;
    const auto all = traverser.getAllComponents (host.editor.get());
    const auto at = [&all] (juce::Component* c) { return std::find (all.begin(), all.end(), c) - all.begin(); };
    auto& opener = *body.mainRow().opener (body.mixControl());
    CHECK (at (&body.decayControl().knob()) < at (&body.preDelayControl().knob()));
    CHECK (at (&body.preDelayControl().knob()) < at (&body.mixControl().knob()));
    CHECK (at (&body.mixControl().knob()) < at (&opener));
    CHECK (at (&opener) < at (&body.duckGatePanel().firstKnob()));
    CHECK (at (&body.duckGatePanel().firstKnob()) < at (&body.labelledKnob (ids::toneId).knob()));
}

TEST_CASE ("The editor's snapshots: Tail, advanced, Room on a Hall and a Plate, Field, frozen Room and Field, the Gate and Duck on Tail")
{
    Editor host;
    auto& footer = editorOf (host).footer();
    auto& body = bodyOf (host);
    // The defaults: a concert hall.
    playHits (host, 1.6);
    writeShot (host, "tail-default");

    // A vocal plate, the advanced row open: Decay 1.6 s, Pre-delay 40 ms, Mix 20%, Tone 9 kHz, Distance 30%, Duck 30%,
    // Size 90%, Low Cut 150 Hz, Diffusion 90%, Low Decay x1.0, High Decay x0.7.
    footer.spaceSelector().chip().pick (static_cast<int> (reverb1::Space::plate));
    host.set (ids::decayId, 1.6f);
    host.set (ids::preDelayId, 40.0f);
    host.set (ids::mixId, 20.0f);
    host.set (ids::toneId, 9000.0f);
    host.set (ids::distanceId, 30.0f);
    host.set (ids::duckId, 30.0f);
    host.set (ids::sizeId, 90.0f);
    host.set (ids::lowCutId, 150.0f);
    host.set (ids::diffusionId, 90.0f);
    host.set (ids::lowDecayId, 1.0f);
    host.set (ids::highDecayId, 0.7f);
    body.setExpanded (true);
    playHits (host, 1.2);
    writeShot (host, "tail-advanced");
    body.setExpanded (false);
    body.setView (View::room);
    playHits (host, 0.6);
    writeShot (host, "room-plate");

    // A shimmer cloud in a Hall: Decay 6 s, Pre-delay 1/16 synced, Mix 40%, Tone 6 kHz, Distance 55%, Shimmer 45%,
    // Size 140%.
    footer.spaceSelector().chip().pick (static_cast<int> (reverb1::Space::hall));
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
    footer.spaceSelector().chip().pick (static_cast<int> (reverb1::Space::room));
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
    footer.spaceSelector().chip().pick (static_cast<int> (reverb1::Space::hall));
    host.set (ids::decayId, static_cast<float> (reverb1::parameterRanges::decaySeconds.high));
    host.processor.setFreeze (true);
    playHits (host, 0.6);
    writeShot (host, "frozen-field");

    // A gated snare on a Plate in Tail: Decay 2 s, Pre-delay 8 ms, Mix 30%, Tone 8 kHz, Distance 20%, the Gate on at
    // -30 dB with Hold 250 ms.
    host.processor.setFreeze (false);
    body.setView (View::tail);
    footer.spaceSelector().chip().pick (static_cast<int> (reverb1::Space::plate));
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
    // The Duck & Gate panel close up, at 2x, with Gate Threshold at -30 dB over the key's level.
    {
        body.mainRow().showPanel (body.mixControl(), true, false);
        playHits (host, 0.6);
        auto& panel = body.duckGatePanel();
        harness::writeSnapshot (*host.editor, "key-gate", host.editor->getLocalArea (&panel, panel.getLocalBounds().expanded (12)), 2.0f);
        body.mainRow().showPanel (body.mixControl(), false, false);
    }

    // Duck on a Hall in Tail: Duck 60%, the Gate off.
    host.set (ids::gateId, 0.0f);
    footer.spaceSelector().chip().pick (static_cast<int> (reverb1::Space::hall));
    host.set (ids::decayId, 2.4f);
    host.set (ids::preDelayId, 20.0f);
    host.set (ids::duckId, 60.0f);
    playHits (host, 1.6);
    writeShot (host, "duck-on-tail");
}

TEST_CASE ("The main row has no group captions, as eq1's panel has none; the advanced row keeps Space, Tail and Gate")
{
    Editor host;
    auto& body = bodyOf (host);
    host.settle();
    CHECK (body.captions().isEmpty());
    body.setExpanded (true);
    host.settle();
    CHECK (body.captions() == juce::StringArray { "Space", "Tail", "Gate" });
}
