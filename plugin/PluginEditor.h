#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/PluginFooter.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace reverb1
{

// The footer along the editor's bottom, plugkit's footer row (PluginFooter) as every plugin's in the suite: Global
// Bypass at the far left (plugkit-ui's FooterBypass); at the right the Output readout, draggable as Output Gain,
// which opens eq1's output popover (plugkit-ui's OutputPopover: Output Gain, Pan Mode, Output Pan, Phase Invert and
// Auto Gain), and the UI Scale menu. It reads the processor on the editor's tick.
class Footer final : public plugkit::ui::PluginFooter
{
public:
    explicit Footer (PluginProcessor& processor);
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
