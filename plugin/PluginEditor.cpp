#include "PluginEditor.h"

#include "Parameters.h"

#include <algorithm>
#include <array>

namespace reverb1
{

namespace
{
// A chip reading "<prefix>: <choice>"; a pick writes the choice as one undo step.
staple::ChoiceChip::Config chipConfig (const juce::String& prefix, juce::StringArray names)
{
    staple::ChoiceChip::Config config;
    config.text = [prefix, names] (int choice) { return prefix + ": " + names[choice]; };
    return config;
}

template <typename Choice, std::size_t count>
juce::StringArray namesOf (const std::array<Choice, count>& choices, const char* (*nameOf) (Choice))
{
    juce::StringArray names;
    for (const auto choice : choices)
        names.add (nameOf (choice));
    return names;
}
} // namespace

Footer::Footer (PluginProcessor& p)
    : plugkit::ui::EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p),
      space (*p.parameterState().getParameter (parameters::spaceId), p.session().editHistory(), chipConfig ("Space", namesOf (spaces, spaceName))),
      key (*p.parameterState().getParameter (parameters::keySourceId), p.session().editHistory(), chipConfig ("Key", namesOf (keySources, keySourceName))),
      uiScale (p.session())
{
    setName ("Footer");
    output.makeDraggable();
    outputGainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *p.parameterState().getParameter (parameters::outputGainId), output.outputGain());
    output.outputGain().onValueChange = [this] { tick (0.0); };
    int order = 0;
    for (juce::Component* child : { static_cast<juce::Component*> (&space), static_cast<juce::Component*> (&key),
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
    const auto text = plugkit::ui::outputReadoutText (settings.outputGainDb);
    if (output.getButtonText() != text)
    {
        output.setButtonText (text);
        resized();
    }
    output.setNotApplied (settings.globalBypass);
}

void Footer::resized()
{
    auto row = getLocalBounds().reduced (inset, 0);
    row = row.withSizeKeepingCentre (row.getWidth(), buttonSize);
    uiScale.setBounds (row.removeFromRight (buttonSize));
    row.removeFromRight (gap);
    output.setBounds (row.removeFromRight (std::max (outputWidth, output.getIdealWidth())));
    row.removeFromLeft (gap);
    for (auto* chip : { &space, &key })
    {
        chip->setBounds (row.removeFromLeft (std::min (row.getWidth(), chip->widestIdealWidth())));
        row.removeFromLeft (chipGap);
    }
}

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
