#include "PluginEditor.h"

#include "Parameters.h"

namespace reverb1
{

namespace
{
// eq1's output popover, with no Output Meter toggle (reverb1's meter always shows), Auto Gain's tooltip for a reverb,
// and Input.
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: brings the output back to the input's loudness, so the reverb is heard without a loudness bias";
    // Input Gain with Input Pan on its ring, before Output Gain (Pro-R 2's Input).
    options.input = { parameters::inputGainId, parameters::inputPanId,
                      "Input Gain: the level into the reverb and the dry signal, before anything else. Double-click for 0 dB" };
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& p)
{
    plugkit::ui::PluginFooter::Config config;
    config.globalBypassId = parameters::globalBypassId;
    config.outputGainId = parameters::outputGainId;
    // Output Gain, plus Auto Gain's correction while it is on, as eq1's readout shows its estimate.
    config.read = [&p] {
        const auto settings = p.heldSettings();
        return plugkit::ui::PluginFooter::Reading { settings.output.gainDb + (settings.autoGain ? p.autoGainDb() : 0.0), settings.globalBypass };
    };
    config.popover = outputPopoverOptions();
    return config;
}
} // namespace

Footer::Footer (PluginProcessor& p) : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p)) {}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "reverb1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    content().addAndMakeVisible (bodyComponent);
    bodyComponent.setExplicitFocusOrder (firstFocusOrder);
    footerComponent.uiScaleMenu().onPicked = [this] (int) { applyUiScale(); };
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyComponent.setBounds (area);
}

} // namespace reverb1
