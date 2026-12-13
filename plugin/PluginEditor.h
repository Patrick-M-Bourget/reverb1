#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/FooterAdvanced.h"
#include "plugkit/ui/FooterBypass.h"
#include "plugkit/ui/FooterSelector.h"
#include "plugkit/ui/OutputPopover.h"
#include "plugkit/ui/OutputReadout.h"
#include "plugkit/ui/UiScaleMenu.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace reverb1
{

// The footer along the editor's bottom, as every plugin's in the suite, laid out with staple::tokens::footer: Global
// Bypass at the far left (plugkit-ui's FooterBypass), then the selectors in eq1's look (FooterSelector): Space ("Hall";
// a pick sets the Space alone, moving no knob) and Key (Key Source, "Input"). At the right, Advanced (plugkit-ui's
// FooterAdvanced), which opens and closes the body's advanced row, then the Output readout, draggable as Output Gain,
// which opens eq1's output popover (plugkit-ui's OutputPopover: Output Gain, Pan Mode, Output Pan, Phase Invert and
// Auto Gain), and the UI Scale menu. It reads the processor on the editor's tick.
class Footer final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Footer (PluginProcessor& processor);

    void resized() override;

    plugkit::ui::FooterBypass& globalBypass() { return bypass; }
    plugkit::ui::FooterSelector& spaceSelector() { return space; }
    plugkit::ui::FooterSelector& keySelector() { return key; }
    plugkit::ui::FooterAdvanced& advancedToggle() { return advanced; }
    plugkit::ui::OutputReadout& outputReadout() { return output; }
    plugkit::ui::OutputPopover& outputPopover() { return popover; }
    plugkit::ui::UiScaleMenu& uiScaleMenu() { return uiScale; }

private:
    void tick (double seconds) override;

    PluginProcessor& processor;
    plugkit::ui::FooterBypass bypass;
    plugkit::ui::FooterSelector space, key;
    plugkit::ui::FooterAdvanced advanced;
    plugkit::ui::OutputReadout output;
    std::unique_ptr<juce::SliderParameterAttachment> outputGainAttachment;
    plugkit::ui::OutputPopover popover;
    plugkit::ui::UiScaleMenu uiScale;
};

// reverb1's editor: plugkit's Editor Shell (the header, the Preset browser, A/B Compare, undo and redo, the UI Scale
// and the editor-wide keys) with the plugin's own body (Body.h): its visualizer, meter and controls, and its footer.
class PluginEditor final : public plugkit::ui::EditorShell
{
public:
    explicit PluginEditor (PluginProcessor& processor);

    // The body's area: what the plugin's own controls fill.
    Body& body() { return bodyComponent; }
    Footer& footer() { return footerComponent; }

protected:
    void layOutBody (juce::Rectangle<int> area) override;

private:
    Body bodyComponent;
    Footer footerComponent;
};

} // namespace reverb1
