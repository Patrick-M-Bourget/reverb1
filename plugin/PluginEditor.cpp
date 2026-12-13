#include "PluginEditor.h"

#include "Parameters.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>

namespace reverb1
{

namespace
{
// eq1's output popover, with no Output Meter toggle (reverb1's meter always shows), and Auto Gain's tooltip for a
// reverb.
plugkit::ui::OutputPopover::Options outputPopoverOptions()
{
    plugkit::ui::OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: brings the output back to the input's loudness, so the reverb is heard without a loudness bias";
    return options;
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      bypass (p.parameterState(), parameters::globalBypassId),
      space (*p.parameterState().getParameter (parameters::spaceId), p.session().editHistory(), "Space"),
      key (*p.parameterState().getParameter (parameters::keySourceId), p.session().editHistory(), "Key"),
      popover (p, p.parameterState(), outputPopoverOptions()),
      uiScale (p.session())
{
    setName ("Footer");
    staple::setHelp (key, "What Duck and the Gate listen to: your input, or a sidechain from your DAW", "Key");
    // "Bypassed" fades in beside the power button, and the selectors move over to make room for it.
    bypass.onChange = [this] (bool) {
        tick (0.0);
        resized();
    };
    output.makeDraggable();
    outputGainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *p.parameterState().getParameter (parameters::outputGainId), output.outputGain());
    output.outputGain().onValueChange = [this] { tick (0.0); };
    popover.attachTo (output, *this);
    int order = 0;
    for (juce::Component* child : { static_cast<juce::Component*> (&bypass), static_cast<juce::Component*> (&space),
                                    static_cast<juce::Component*> (&key), static_cast<juce::Component*> (&advanced),
                                    static_cast<juce::Component*> (&output), static_cast<juce::Component*> (&uiScale) })
    {
        addAndMakeVisible (*child);
        child->setExplicitFocusOrder (++order);
    }
    tick (0.0);
}

void Footer::tick (double)
{
    const auto settings = processor.heldSettings();
    // Output Gain, plus Auto Gain's correction while it is on, as eq1's readout shows its estimate.
    const auto text = plugkit::ui::outputReadoutText (settings.output.gainDb + (settings.autoGain ? processor.autoGainDb() : 0.0),
                                                      plugkit::ui::outputGainSilentDb);
    if (output.getButtonText() != text)
    {
        output.setButtonText (text);
        resized();
    }
    output.setNotApplied (settings.globalBypass);
}

void Footer::resized()
{
    namespace footer = staple::tokens::footer;
    auto row = getLocalBounds().reduced (footer::inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), footer::itemHeight);
    bypass.setBounds (row.removeFromLeft (bypass.getIdealWidth()));
    row.removeFromLeft (footer::gap);
    uiScale.setBounds (row.removeFromRight (footer::itemHeight));
    row.removeFromRight (footer::gap);
    output.setBounds (row.removeFromRight (std::max (footer::outputWidth, output.getIdealWidth())));
    row.removeFromRight (footer::gap);
    advanced.setBounds (row.removeFromRight (advanced.getIdealWidth()));
    row.removeFromRight (footer::gap);
    for (auto* selector : { &space, &key })
    {
        selector->setBounds (row.removeFromLeft (std::min (row.getWidth(), selector->getIdealWidth())));
        row.removeFromLeft (footer::gap);
    }
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { "reverb1", parameters::globalBypassId }), bodyComponent (p), footerComponent (p)
{
    content().addAndMakeVisible (bodyComponent);
    bodyComponent.setExplicitFocusOrder (firstFocusOrder);
    footerComponent.uiScaleMenu().onPicked = [this] (int) { applyUiScale(); };
    // The footer's Advanced opens and closes the body's advanced row, and shows it open or closed as the body does,
    // a restored session included.
    footerComponent.advancedToggle().onToggle = [this] (bool open) { bodyComponent.setExpanded (open); };
    bodyComponent.onExpandedChange = [this] (bool expanded) { footerComponent.advancedToggle().setOpen (expanded); };
    footerComponent.advancedToggle().setOpen (bodyComponent.isExpanded());
    open (footerComponent);
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    bodyComponent.setBounds (area);
}

} // namespace reverb1
