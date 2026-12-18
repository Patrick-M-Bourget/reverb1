#pragma once

// reverb1's editor body, in FabFilter Pro-R 2's compact layout and proportions (Pat, 2026-12-14; ideas and measurements,
// not its look), in plugkit's refined look: the visualizer (Visualizer.h) fills the window, with plugkit's Output Meter
// at its right, and every control sits in one strip along the bottom (plugkit's ControlStrip: no slab and no dividers,
// a dark gradient under a navy line that rises in a glowing bulge round the Decay wheel), the visualizer running on
// behind the bulge.
//
// The strip, left to right, in three sizes (small 56, medium 92 and the 168 wheel, tokens::knob::refined), spaced as
// Pro-R 2's (tokens::strip: small knobs 104 apart, 120 to a medium one, 180 to the wheel): Pre-delay (a Sync tab over
// it, a music note), Character, Shimmer (Shimmer Pitch on its hairline ring, a detent per interval) and Distance; the
// Decay wheel in the middle (plugkit's Wheel), rising into the bulge, the decay time and the Space's name always in its
// face, Size as a satellite on its upper-right rim showing its value and the Space as a dot per choice round its upper
// left; then Tone, Low Cut, Width and Mix. Duck is on Mix's ring (Pat's point 3). Over Mix, a Duck & Gate tab: its power
// is Duck & Gate Bypass, and its face or » opens Duck & Gate as a card floating over the display above Mix (plugkit's
// SlideOutPanel::showAsCard), so the strip never widens: X (puts Duck and the Gate back) and the Gate's on switch at its
// top, the Gate's threshold fader over the key's level, the Key choice, and Gate Release with Hold on its ring. Whether
// the card is open the processor holds while the editor closes and opens again.
//
// Every knob is refined (a navy face, a thin amber arc, a glyph saying what it does) with its name UPPERCASE under it,
// all on one line: its value shows while the pointer is over it or it is dragged (plugkit's light Knob Readout, where a
// double-click types one), and its short plain hint in the help strip under the footer. The Pre-delay knob sets its
// Note Value while Sync is on, else the time in ms. The view selector (Tail, Room, Field) and Freeze sit at the top left
// of the visualizer. Low Decay and High Decay are the Tail view's LOWS and HIGHS handles. Which view the visualizer shows
// the processor holds and saves with the session, in no Preset or A/B side and no undo step.

#include "Controls.h"
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/ControlStrip.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/SectionTab.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"
#include "plugkit/ui/staple/controls/ViewSelector.h"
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
    staple::ControlStrip& controlStrip() { return strip; }
    // The visualizer's own switch, hidden: it holds the view the view selector shows.
    SegmentedSwitch& viewSwitch() { return picture.viewSwitch(); }
    staple::ViewSelector& viewSelector() { return views; }
    // Decay, with Size as its satellite and the Space as its dots.
    staple::Wheel& decayWheel() { return wheel; }
    staple::Knob& preDelayKnob() { return preDelay; }
    // The small knob on the host parameter with this ID (Character, Shimmer, Distance, Tone, Low Cut, Width, Mix).
    LabelledKnob& labelledKnob (const juce::String& parameterId);
    // The ring on a knob that sets the host parameter with this ID (Shimmer Pitch on Shimmer, Duck on Mix, Gate Hold on
    // Gate Release in the card).
    staple::ParameterRing& ring (const juce::String& parameterId);
    // The Duck & Gate tab over Mix (power and »), the card it opens, and X in the card.
    staple::SectionTab& duckGateTab() { return duckGateRow; }
    staple::IconButton& clearButton() { return clear; }
    staple::SlideOutPanel& duckGatePanel() { return duckGate; }
    staple::ChoiceChip& keyChoice() { return keyChip; }
    // The strip's knob names the body draws itself, as laid out (Pre-delay's: its knob changes parameter with Sync).
    juce::StringArray labels() const;
    // The ID of the host parameter the Pre-delay knob sets now: its Note Value while Sync is on, else Pre-delay.
    juce::String preDelayParameterId() const { return preDelayAttachedTo; }
    juce::Button& syncButton() { return sync.face(); }
    staple::SectionTab& syncTab() { return sync; }
    staple::IconButton& freezeButton() { return freeze; }
    staple::IconButton& gateButton() { return gateOn; }
    staple::IconButton& holdSyncButton() { return holdSync; }

    // The strip's small knobs and its two a step larger (Distance and Tone, Pro-R 2's), and the Output meter's column.
    static constexpr float smallKnob = staple::tokens::knob::refined::small, mediumKnob = staple::tokens::knob::refined::medium;
    static constexpr int outputMeterWidth = staple::tokens::layout::meterWidth;

private:
    // Follows the processor: the level feed into the visualizer and the Gate's fader, the Pre-delay knob's parameter,
    // what is greyed, the view a restored session sets, and Freeze.
    void tick (double seconds) override;
    bool isActive() const override { return picture.isMoving(); }
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint, float diameter,
                           staple::Icon glyph);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Attaches the Pre-delay knob to the parameter it sets now, if that changed.
    void attachPreDelay (const Settings& settings);
    // Where the Duck & Gate card may float: over the display, inside its edges.
    juce::Rectangle<int> cardArea() const;

    PluginProcessor& processor;
    Visualizer picture;
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    staple::ControlStrip strip;
    staple::ViewSelector views;

    staple::Knob preDelay;
    std::unique_ptr<juce::SliderParameterAttachment> preDelayAttachment;
    juce::String preDelayAttachedTo;
    staple::Wheel wheel;
    staple::SectionTab sync { "Sync" };
    staple::IconButton clear { "Clear Duck & Gate", staple::Icon::close };
    staple::IconButton freeze { "Freeze", staple::Icon::freeze };
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    staple::IconButton holdSync { "Gate Hold Sync", staple::Icon::note };
    std::unique_ptr<juce::ButtonParameterAttachment> gateAttachment, holdSyncAttachment;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *characterKnob = nullptr, *shimmerKnob = nullptr, *distanceKnob = nullptr, *toneKnob = nullptr,
                 *lowCutKnob = nullptr, *widthKnob = nullptr, *mixKnob = nullptr;
    std::unique_ptr<staple::ParameterRing> shimmerPitchRing, duckRing, holdRing, holdNoteRing;
    // Puts Hold's ring on Release: its time, or its Note Value while Gate Hold Sync is on.
    void attachHold (const Settings& settings);
    staple::SectionTab duckGateRow { "Duck & Gate" };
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
