#pragma once

#include "Body.h"
#include "PluginProcessor.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/PluginFooter.h"
#include "plugkit/ui/FooterSelector.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace reverb1
{

// PlugKit's Input and Output trays, Key selector and UI Scale.
class Footer final : public plugkit::ui::PluginFooter
{
public:
    explicit Footer (PluginProcessor& processor);
    staple::ChoiceChip& keyChoice() { return key.chip(); }

private:
    plugkit::ui::FooterSelector key;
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

private:
    Body bodyComponent;
    Footer footerComponent;
};

} // namespace reverb1
