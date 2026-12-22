#include "Parameters.h"
#include "PluginEditor.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/HeaderBar.h"
#include "plugkit/ui/HelpStrip.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using Editor = harness::OpenEditor<host::TemporaryProcessor>;

TEST_CASE ("The editor opens with the product's header, on a stereo and on a mono track")
{
    Editor host;
    const auto channels = GENERATE (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono());
    CAPTURE (channels.getDescription());
    host.editor.reset();
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (channels);
    layout.inputBuses.add (juce::AudioChannelSet::disabled());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    REQUIRE (host.processor.setBusesLayout (layout));
    host.processor.prepareToPlay (48000.0, 512);
    host.editor.reset (host.processor.createEditor());
    host.editor->addToDesktop (0);
    host.editor->setVisible (true);

    REQUIRE (dynamic_cast<reverb1::PluginEditor*> (host.editor.get()) != nullptr);
    auto* header = harness::findChild<plugkit::ui::HeaderBar> (*host.editor);
    REQUIRE (header != nullptr);
    CHECK (header->wordmark() == "reverb1");
    auto& footer = dynamic_cast<reverb1::PluginEditor&> (*host.editor).footer();
    auto* key = footer.keyChoice().findParentComponentOfClass<plugkit::ui::FooterSelector>();
    REQUIRE (key != nullptr);
    CHECK (key->getX() == footer.inputReadout().getRight() + staple::tokens::footer::gap);
    CHECK (key->getExplicitFocusOrder() < footer.outputReadout().getExplicitFocusOrder());
    for (const auto* title : { "Presets", "A/B Compare", "Undo", "Redo" })
    {
        CAPTURE (title);
        host.showing<juce::Component> (title);
    }
}

TEST_CASE ("The Output readout reads Output Gain, and greys out under Global Bypass")
{
    Editor host;
    auto& editor = dynamic_cast<reverb1::PluginEditor&> (*host.editor);
    auto& output = editor.footer().outputReadout();
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (0.0));

    host.set (reverb1::parameters::outputGainId, -6.0f);
    host.settleUntil ([&] { return output.getButtonText() == plugkit::ui::outputReadoutText (-6.0); });
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (-6.0));
    CHECK_FALSE (output.isNotApplied());

    host.set (reverb1::parameters::globalBypassId, 1.0f);
    host.settleUntil ([&] { return output.isNotApplied(); });
    CHECK (output.isNotApplied());
}

TEST_CASE ("Input and Output open separate trays and share the main Mix parameter")
{
    Editor host;
    auto& editor = dynamic_cast<reverb1::PluginEditor&> (*host.editor);
    auto& output = editor.footer().outputReadout();
    auto& popover = editor.footer().outputPopover();
    CHECK_FALSE (popover.isOpen());
    auto& input = editor.footer().inputPopover();
    editor.footer().inputReadout().onClick();
    REQUIRE (input.isOpen());
    for (const auto* title : { "Input Gain", "Input Pan" })
        CHECK (harness::findChild<juce::Component> (input, [title] (juce::Component& c) { return c.getTitle() == title; }) != nullptr);
    output.onClick();
    CHECK_FALSE (input.isOpen());
    auto* mix = popover.mixKnob();
    REQUIRE (mix != nullptr);
    mix->setValue (37.0, juce::sendNotificationSync);
    CHECK (std::abs (host.value (reverb1::parameters::mixId) - 37.0f) < 0.001f);
    host.set (reverb1::parameters::mixId, 62.0f);
    CHECK (std::abs (mix->getValue() - 62.0) < 0.001);
    REQUIRE (popover.isOpen());
    for (const auto* title : { "Output Gain", "Output Pan", "Mix" })
    {
        CAPTURE (title);
        CHECK (harness::findChild<juce::Component> (popover, [title] (juce::Component& c) { return c.getTitle() == title; }) != nullptr);
    }

    // The manual trim reads -inf at its silent bottom.
    host.set (reverb1::parameters::outputGainId, plugkit::ui::outputGainSilentDb);
    host.settleUntil ([&] { return output.getButtonText() == plugkit::ui::outputReadoutText (-80.0, plugkit::ui::outputGainSilentDb); });
    CHECK (output.getButtonText() == plugkit::ui::outputReadoutText (-80.0, plugkit::ui::outputGainSilentDb));
}

TEST_CASE ("Every knob's name is under it, and what it does shows in the help strip under the footer")
{
    Editor host;
    auto& editor = dynamic_cast<reverb1::PluginEditor&> (*host.editor);
    auto& strip = editor.helpStrip();
    CHECK (strip.isVisible());
    CHECK (strip.getY() > editor.footer().getBottom());
    auto& tone = host.showing<staple::Knob> ("Brightness");
    CHECK (staple::helpAt (&tone).text == "Turn the centre for a darker or brighter tail. The outer ring cuts bass.");
    CHECK (staple::helpAt (&tone).title == "Brightness");
    auto& decay = host.showing<staple::Knob> ("Decay");
    CHECK (staple::helpAt (&decay).text == "How long it rings");
    strip.showHelpOf (&tone);
    CHECK (strip.shown().text == "Turn the centre for a darker or brighter tail. The outer ring cuts bass.");
}

TEST_CASE ("Cmd-B toggles Global Bypass, as one undo step")
{
    Editor host;
    auto& editor = dynamic_cast<reverb1::PluginEditor&> (*host.editor);
    const int steps = host.processor.session().editHistory().undoSteps();
    CHECK (editor.keyPressed (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value (reverb1::parameters::globalBypassId) == 1.0f);
    CHECK (host.processor.session().editHistory().undoSteps() == steps + 1);
    CHECK (editor.keyPressed (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value (reverb1::parameters::globalBypassId) == 0.0f);
}

TEST_CASE ("Every control says what it does in the help strip, hidden panels' too")
{
    Editor host;
    INFO (staple::describeControlsWithoutHelp (*host.editor, true));
    CHECK (staple::controlsWithoutHelp (*host.editor, true).empty());
}
