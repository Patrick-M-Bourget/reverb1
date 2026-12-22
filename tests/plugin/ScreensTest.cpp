// The editor at its default size, at 2x, with a hall ringing, for a design review: the advanced row closed, opened by
// the footer's Advanced, and Freeze on; then each view (Tail, Room, Field) ringing and frozen; then the help strip
// saying what Tone does with the pointer on it, and eq1's output popover open from the footer; Tail's Low Decay and High Decay handles at rest, hovered and stretched; and each view with and without the pointer over it. Hidden; run it alone with REVERB1_SCREENS set.

#include "FrequencyEq.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/HelpStrip.h"
#include "plugkit/ui/staple/Help.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using Editor = harness::OpenEditor<host::TemporaryProcessor>;

namespace
{

// Hits into the main input, every 0.5 s a 440 Hz tone dying over a tenth of a second, block by block, the editor's
// tick taking the level feed as it comes.
void playHits (Editor& host, double seconds)
{
    constexpr int block = 960;
    host.processor.prepareToPlay (48000.0, block);
    const int mainChannels = host.processor.getMainBusNumInputChannels();
    juce::AudioBuffer<float> buffer (std::max (host.processor.getTotalNumInputChannels(), host.processor.getTotalNumOutputChannels()), block);
    juce::MidiBuffer midi;
    for (int b = 0, n = 0; b < static_cast<int> (seconds * 50.0); ++b)
    {
        buffer.clear();
        for (int i = 0; i < block; ++i, ++n)
        {
            const double t = n / 48000.0;
            const double hit = 0.5 * std::exp (-std::fmod (t, 0.5) / 0.1) * std::sin (2.0 * std::numbers::pi * 440.0 * t);
            for (int ch = 0; ch < mainChannels; ++ch)
                buffer.setSample (ch, i, static_cast<float> (hit));
        }
        host.processor.processBlock (buffer, midi);
        host.settle (20);
    }
}

// A press and a release at the centre of target, as the mouse makes them.
void click (juce::Component& target)
{
    const auto at = target.getLocalBounds().toFloat().getCentre();
    target.mouseDown (harness::mouseEvent (target, at, juce::ModifierKeys::leftButtonModifier, at));
    target.mouseUp (harness::mouseEvent (target, at, {}, at));
}

// The pointer resting on the EQ display's node at hz and db (its Display Range 12 dB), and leaving it.
void restOn (Editor& host, reverb1::FrequencyEq& eq, double hz, double db)
{
    auto& display = eq.display();
    const plugkit::ui::display::DisplayGeometry shape { .width = display.getWidth(), .height = display.getHeight() };
    const juce::Point<float> at { shape.xOf (hz), shape.yOf (db) };
    // The card shows once the pointer has rested a moment.
    for (int i = 0; i < 40; ++i)
    {
        display.mouseMove (harness::mouseEvent (display, at, {}, at));
        host.settle (20);
    }
}

void leave (reverb1::FrequencyEq& eq)
{
    auto& display = eq.display();
    display.mouseExit (harness::mouseEvent (display, {}, {}, {}));
}

void shot (Editor& host, const juce::String& name)
{
    host.settle (200);
    host.settleAnimations();
    harness::writeSnapshot (*host.editor, name, {}, 2.0f);
}

} // namespace

TEST_CASE ("Screens for review: the strip, its rings and Duck set, the Duck & Gate card, and Freeze on", "[.screens]")
{
    Editor host;
    auto& body = dynamic_cast<reverb1::PluginEditor&> (*host.editor).body();
    host.settle();

    playHits (host, 1.6);
    shot (host, "closed");

    // The rings set: Shimmer Pitch on Shimmer, and Duck on Mix, which lights the Duck & Gate tab over Mix.
    host.set (reverb1::parameters::shimmerId, 40.0f);
    host.set (reverb1::parameters::shimmerPitchId, 3.0f);
    host.set (reverb1::parameters::duckId, 35.0f);
    playHits (host, 1.2);
    shot (host, "rings-set");
    host.set (reverb1::parameters::duckId, 0.0f);
    host.set (reverb1::parameters::shimmerId, 0.0f);

    // Space between two stops: Hall 40% of the way to Plate, both dots part lit.
    host.set (reverb1::parameters::spaceId, 2.4f);
    playHits (host, 1.2);
    shot (host, "space-between");
    host.set (reverb1::parameters::spaceId, 2.0f);

    click (body.freezeButton());
    playHits (host, 0.8);
    shot (host, "frozen");

    for (const auto [view, name] : { std::pair { reverb1::PluginProcessor::View::tail, "tail" },
                                     std::pair { reverb1::PluginProcessor::View::room, "room" },
                                     std::pair { reverb1::PluginProcessor::View::field, "field" } })
    {
        body.setView (view);
        playHits (host, 0.8);
        shot (host, juce::String (name) + "-frozen");
    }
    click (body.freezeButton());
    for (const auto [view, name] : { std::pair { reverb1::PluginProcessor::View::tail, "tail" },
                                     std::pair { reverb1::PluginProcessor::View::room, "room" },
                                     std::pair { reverb1::PluginProcessor::View::field, "field" },
                                     std::pair { reverb1::PluginProcessor::View::frequency, "frequency" } })
    {
        body.setView (view);
        playHits (host, 1.2);
        shot (host, name);
    }
    // Frequency with a Bell added in Band 2, +4 dB at 2.5 kHz, the pointer resting on it: its floating node card.
    {
        auto& eq = body.visualizer().eq();
        body.setView (reverb1::PluginProcessor::View::frequency);
        if (const auto slot = eq.editing().add (2500.0, 4.0))
            eq.display().selectBand (*slot);
        playHits (host, 1.2);
        restOn (host, eq, 2500.0, 4.0);
        shot (host, "frequency-band");
        eq.display().selectBand (0);
        leave (eq);
        // The Decay EQ: Low Decay and High Decay as shelves, the pointer resting on the low one.
        body.visualizer().showDecayEq (true);
        auto& decay = body.visualizer().decayEqLayer();
        const auto low = decay.editing().band (1).eq;
        playHits (host, 1.2);
        restOn (host, decay, low.frequency, low.gain);
        shot (host, "frequency-decay-eq");
        leave (decay);
        playHits (host, 0.4);
        shot (host, "frequency-decay-eq-rest");
        body.visualizer().showDecayEq (false);
    }

    auto& editor = dynamic_cast<reverb1::PluginEditor&> (*host.editor);
    body.setView (reverb1::PluginProcessor::View::tail);
    auto& tone = host.showing<staple::Knob> ("Brightness");
    const auto at = tone.getLocalBounds().toFloat().getCentre();
    tone.mouseEnter (harness::mouseEvent (tone, at, {}, at));
    editor.helpStrip().showHelpOf (&tone);
    playHits (host, 0.6);
    shot (host, "help-strip-tone");
    tone.mouseExit (harness::mouseEvent (tone, at, {}, at));
    editor.helpStrip().showHelpOf (nullptr);

    // Duck & Gate's card open over Mix, Duck up and the Gate on, in Tail.
    host.set (reverb1::parameters::duckId, 30.0f);
    host.set (reverb1::parameters::gateId, 1.0f);
    host.settle (200);
    body.duckGateTab().setOpen (true);
    playHits (host, 1.2);
    shot (host, "duck-gate-open");
    body.duckGateTab().setOpen (false);

    // The smallest window.
    constexpr auto window = reverb1::PluginProcessor::window;
    host.editor->setSize (window.minimum.x, window.minimum.y);
    playHits (host, 0.8);
    shot (host, "smallest");
    host.editor->setSize (window.defaultSize.x, window.defaultSize.y);

    editor.footer().outputReadout().onClick();
    playHits (host, 0.6);
    shot (host, "output-popover");
}

TEST_CASE ("Screens for review: Tail's Low Decay and High Decay handles, at rest, hovered and stretched", "[.screens]")
{
    Editor host;
    auto& body = dynamic_cast<reverb1::PluginEditor&> (*host.editor).body();
    body.setView (reverb1::PluginProcessor::View::tail);
    host.settle();
    playHits (host, 1.2);
    shot (host, "tail-band-handles");

    // The pointer over the LOWS handle: its readout's pill in place of its label.
    auto& picture = body.visualizer();
    const auto hover = [&] (juce::Point<float> at, bool on) {
        if (auto* handle = picture.getComponentAt (at.toInt()); handle != nullptr && handle != &picture)
        {
            const auto local = handle->getLocalPoint (&picture, at);
            if (on)
                handle->mouseEnter (harness::mouseEvent (*handle, local, {}, local));
            else
                handle->mouseExit (harness::mouseEvent (*handle, local, {}, local));
        }
    };
    const auto lows = picture.lowDecayPoint();
    hover (lows, true);
    playHits (host, 0.6);
    shot (host, "tail-low-decay-hovered");
    hover (lows, false);

    // Longer lows and shorter highs: Low Decay x1.8, High Decay x0.3.
    host.set (reverb1::parameters::lowDecayId, 1.8f);
    host.set (reverb1::parameters::highDecayId, 0.3f);
    playHits (host, 1.2);
    shot (host, "tail-band-handles-stretched");
}

TEST_CASE ("Screens for review: each view with the pointer away (no hints) and over it (hints shown)", "[.screens]")
{
    Editor host;
    auto& body = dynamic_cast<reverb1::PluginEditor&> (*host.editor).body();
    auto& picture = body.visualizer();
    juce::Point<int> pointer { -10000, -10000 };
    picture.pointerOnScreen = [&pointer] { return pointer; };
    host.settle();
    for (const auto [view, name] : { std::pair { reverb1::PluginProcessor::View::tail, "tail" },
                                     std::pair { reverb1::PluginProcessor::View::room, "room" },
                                     std::pair { reverb1::PluginProcessor::View::field, "field" } })
    {
        body.setView (view);
        pointer = { -10000, -10000 };
        playHits (host, 1.2);
        shot (host, juce::String (name) + "-pointer-away");
        // Over an empty stretch of the view, near its top right, clear of the handles.
        pointer = picture.getScreenBounds().getTopRight() + juce::Point<int> (-60, 80);
        playHits (host, 0.6);
        shot (host, juce::String (name) + "-pointer-over");
    }
}

TEST_CASE ("Screens for review: Room's echo rings and their Decay handle, at rest, hovered, longer and on a Plate", "[.screens]")
{
    Editor host;
    auto& body = dynamic_cast<reverb1::PluginEditor&> (*host.editor).body();
    auto& picture = body.visualizer();
    body.setView (reverb1::PluginProcessor::View::room);
    host.settle();
    playHits (host, 1.2);
    shot (host, "room-decay-rings");

    // The pointer over the outer ring's handle: its readout's pill.
    const auto ring = picture.roomDecayPoint();
    auto* handle = picture.getComponentAt (ring.toInt());
    REQUIRE (handle != nullptr);
    REQUIRE (handle != &picture);
    const auto local = handle->getLocalPoint (&picture, ring);
    handle->mouseEnter (harness::mouseEvent (*handle, local, {}, local));
    playHits (host, 0.6);
    shot (host, "room-decay-hovered");
    handle->mouseExit (harness::mouseEvent (*handle, local, {}, local));

    // A long Decay reaches farther, a short one stays close; a Plate's rings spread on the floor under the sheet.
    host.set (reverb1::parameters::decayId, 9.0f);
    playHits (host, 1.2);
    shot (host, "room-decay-long");
    host.set (reverb1::parameters::decayId, 0.5f);
    playHits (host, 1.2);
    shot (host, "room-decay-short");
    host.set (reverb1::parameters::decayId, 2.4f);
    host.set (reverb1::parameters::spaceId, static_cast<float> (reverb1::Space::plate));
    playHits (host, 1.2);
    shot (host, "plate-decay-rings");
}

TEST_CASE ("Screens for review: Character's handles, Tail's onset knee and Field's swirl, at 0%, 30% hovered and 100%", "[.screens]")
{
    Editor host;
    auto& body = dynamic_cast<reverb1::PluginEditor&> (*host.editor).body();
    auto& picture = body.visualizer();
    host.settle();
    const auto hover = [&] (juce::Point<float> at, bool on) {
        if (auto* handle = picture.getComponentAt (at.toInt()); handle != nullptr && handle != &picture)
        {
            const auto local = handle->getLocalPoint (&picture, at);
            if (on)
                handle->mouseEnter (harness::mouseEvent (*handle, local, {}, local));
            else
                handle->mouseExit (harness::mouseEvent (*handle, local, {}, local));
        }
    };
    for (const auto [view, name] : { std::pair { reverb1::PluginProcessor::View::tail, "tail" },
                                     std::pair { reverb1::PluginProcessor::View::field, "field" } })
    {
        body.setView (view);
        const bool tail = view == reverb1::PluginProcessor::View::tail;
        host.set (reverb1::parameters::characterId, 30.0f);
        playHits (host, 1.2);
        const auto at = tail ? picture.onsetPoint() : picture.swirlPoint();
        hover (at, true);
        playHits (host, 0.6);
        shot (host, juce::String (name) + "-character-hovered");
        hover (at, false);
        for (const float percent : { 0.0f, 100.0f })
        {
            host.set (reverb1::parameters::characterId, percent);
            playHits (host, 1.2);
            shot (host, juce::String (name) + "-character-" + juce::String (juce::roundToInt (percent)));
        }
    }
}

TEST_CASE ("Snapshots: the help strip under the pointer on the controls that gained a line", "[.screens]")
{
    Editor host;
    host.settleAnimations();
    auto* strip = harness::findChild<plugkit::ui::HelpStrip> (*host.editor);
    REQUIRE (strip != nullptr);
    for (const auto* title : { "Output Meter", "View", "Decay", "Pre-delay", "Size", "Distance", "Low Decay" })
    {
        // The control whose own line has that title, as the pointer over it shows.
        auto* control = harness::findChild<juce::Component> (*host.editor, [title] (juce::Component& c) {
            return staple::helpTextOf (c).isNotEmpty() && staple::helpAt (&c).title == title;
        });
        REQUIRE (control != nullptr);
        strip->showHelpOf (control);
        if (juce::String (title) == "Output Meter")
            CHECK (strip->shown().text.endsWith ("dBFS"));
        host.settle();
        harness::writeSnapshot (*host.editor, juce::String ("help-") + juce::String (title).toLowerCase().replace (" ", "-"), {}, 2.0f);
    }
}

TEST_CASE ("Screens for review: Room and Field playing the input, just after a hit and later in its tail", "[.screens]")
{
    Editor host;
    auto& body = dynamic_cast<reverb1::PluginEditor&> (*host.editor).body();
    host.settle();
    for (const auto [view, name] : { std::pair { reverb1::PluginProcessor::View::room, "room" },
                                     std::pair { reverb1::PluginProcessor::View::field, "field" } })
    {
        body.setView (view);
        // Hits at 0, 0.5 and 1 s: taken 0.12 s and 0.4 s after the last, as the tick left them (no settling).
        for (const auto [seconds, when] : { std::pair { 1.12, "hit" }, std::pair { 1.4, "later" } })
        {
            playHits (host, seconds);
            harness::writeSnapshot (*host.editor, juce::String (name) + "-live-" + when, {}, 2.0f);
        }
    }
}
