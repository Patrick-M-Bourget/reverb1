#pragma once

// reverb1's editor body, in FabFilter Pro-R 2's compact layout (Pat, 2026-12-14; ideas, not its
// look): the visualizer (Visualizer.h) fills the window, with plugkit's Output Meter at its right, and every control sits
// in one thin strip on eq1's floating bell slab centred on the bottom (plugkit's ControlSlab::floatingBounds), the
// visualizer running on behind it.
//
// The strip, left to right: Pre-delay (its Sync icon above it), Character, Shimmer (Shimmer Pitch on its ring, a detent
// per interval) and Distance; the Decay wheel in the middle (plugkit's Wheel), rising into the display through the
// slab's bell, the decay time and the Space's name always in its face, Size as a satellite on its upper-right rim and
// the Space as a dot per choice round its upper left; then Tone, Low Cut, Width and Mix. Duck is on Mix's ring (Pat's
// point 3). Over Mix, eq1's X, power and » (plugkit's SectionIcons) fade in while Duck is up or the Gate is on: X puts
// both back, power is Duck & Gate Bypass, and » opens Duck & Gate as a card floating over the display above Mix
// (plugkit's SlideOutPanel::showAsCard), so the strip never widens: the Gate's threshold fader over the key's level, the
// Gate's on switch, the Key choice, and Gate Release with Hold on its ring. Whether the card is open the processor
// holds while the editor closes and opens again.
//
// Every knob has its name under it, as eq1's: its value shows while the pointer is over it or it is dragged (plugkit's
// Knob Readout, where a double-click types one), and its short plain hint in the help strip under the footer. The
// Pre-delay knob sets its Note Value while Sync is on, else the time in ms. Freeze is a compact pill on the visualizer's
// top bar, after the View Switch. Low Decay and High Decay are the Tail view's LOWS and HIGHS handles. Which view the
// visualizer shows (Tail, Room or Field) the processor holds and saves with the session, in no Preset or A/B side and
// no undo step.

#include "Controls.h"
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/SectionIcons.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"
#include "plugkit/ui/staple/controls/Wheel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace reverb1
{

class Body final : public juce::Component, private plugkit::ui::EditorTick::Client
{
public:
    explicit Body (PluginProcessor& processor);
    ~Body() override;

    void resized() override;
    void paintOverChildren (juce::Graphics& g) override;

    // Which view the visualizer shows: the processor's (PluginProcessor.h).
    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);

    Visualizer& visualizer() { return picture; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    ControlSlab& controlSlab() { return slab; }
    SegmentedSwitch& viewSwitch() { return picture.viewSwitch(); }
    // Decay, with Size as its satellite and the Space as its dots.
    staple::Wheel& decayWheel() { return wheel; }
    staple::Knob& preDelayKnob() { return preDelay; }
    // The small knob on the host parameter with this ID (Character, Shimmer, Distance, Tone, Low Cut, Width, Mix).
    LabelledKnob& labelledKnob (const juce::String& parameterId);
    // The ring on a knob that sets the host parameter with this ID (Shimmer Pitch on Shimmer, Duck on Mix, Gate Hold on
    // Gate Release in the card).
    staple::ParameterRing& ring (const juce::String& parameterId);
    // X, power and » over Mix, and the card they open.
    staple::SectionIcons& duckGateIcons() { return duckGateRow; }
    staple::SlideOutPanel& duckGatePanel() { return duckGate; }
    staple::ChoiceChip& keyChoice() { return keyChip; }
    // The strip's knob names the body draws itself, as laid out (Pre-delay's: its knob changes parameter with Sync).
    juce::StringArray labels() const;
    // The ID of the host parameter the Pre-delay knob sets now: its Note Value while Sync is on, else Pre-delay.
    juce::String preDelayParameterId() const { return preDelayAttachedTo; }
    staple::IconButton& syncButton() { return sync; }
    PillButton& freezeButton() { return freeze; }
    staple::IconButton& gateButton() { return gateOn; }

    // reverb1's own sizes, as plugkit has no token for them: the strip's small knobs and its two a step larger
    // (Distance and Tone, Pro-R 2's), and the Output meter's column.
    static constexpr float smallKnob = 38.0f, mediumKnob = 42.0f;
    static constexpr int outputMeterWidth = staple::tokens::layout::meterWidth;

private:
    // Follows the processor: the level feed into the visualizer and the Gate's fader, the Pre-delay knob's parameter,
    // what is greyed, the view a restored session sets, and Freeze.
    void tick (double seconds) override;
    bool isActive() const override { return picture.isMoving(); }
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint, float diameter);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Attaches the Pre-delay knob to the parameter it sets now, if that changed.
    void attachPreDelay (const Settings& settings);
    // Where the Duck & Gate card may float: over the display, inside its edges.
    juce::Rectangle<int> cardArea() const;

    PluginProcessor& processor;
    Visualizer picture;
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlSlab slab;

    staple::Knob preDelay;
    std::unique_ptr<juce::SliderParameterAttachment> preDelayAttachment;
    juce::String preDelayAttachedTo;
    staple::Wheel wheel;
    staple::IconButton sync { "Sync", staple::Icon::sync };
    PillButton freeze { "Freeze", staple::tokens::colour::freeze };
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment, gateAttachment;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *characterKnob = nullptr, *shimmerKnob = nullptr, *distanceKnob = nullptr, *toneKnob = nullptr,
                 *lowCutKnob = nullptr, *widthKnob = nullptr, *mixKnob = nullptr;
    std::unique_ptr<staple::ParameterRing> shimmerPitchRing, duckRing, holdRing;
    staple::SectionIcons duckGateRow { "Duck & Gate" };
    staple::SlideOutPanel duckGate;
    staple::ChoiceChip keyChip;
    std::unique_ptr<staple::ThresholdAttachment> gateThresholdAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> releaseAttachment;
    // The key's level as last read, for the Gate's fader.
    double keyDb = plugkit::levelFloorDb;
    // Pre-delay's name, which the body draws on the strip's name line.
    juce::Rectangle<int> preDelayLabel;
    Settings shown;
    // Whether the card the processor holds open has been opened since the body was first laid out.
    bool cardRestored = false;
};

} // namespace reverb1
