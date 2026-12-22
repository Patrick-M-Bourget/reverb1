#pragma once

#include "plugkit/ui/WetGateBinding.h"

// reverb1's editor body, in FabFilter Pro-R 2's compact layout and proportions (Pat, 2026-12-14; ideas and measurements,
// not its look), in plugkit's refined look: the visualizer (Visualizer.h) fills the window, with plugkit's Output Meter
// at its right, and every control sits in one strip along the bottom (plugkit's ControlStrip: no slab and no dividers,
// a dark gradient under a navy line that rises in a glowing bulge round the Decay wheel), the visualizer running on
// behind the bulge.
//
// The shared seven-control strip places Pre-delay, Shimmer and Distance before the Decay wheel,
// with Tone, Character and Width after it. Size is the satellite, Space the dots. Shimmer Pitch,
// Low Cut and Duck use the rings on Shimmer, Tone and Width. The Gate tab above Width opens
// a card for threshold and timing. Key and Mix live in the footer and Output tray respectively.
//
// Every knob is refined (a navy face, a thin amber arc, a glyph saying what it does) with its name UPPERCASE under it,
// all on one line: its value shows while the pointer is over it or it is dragged (plugkit's light Knob Readout, where a
// double-click types one), and its short plain hint in the help strip under the footer. The Pre-delay knob sets its
// Note Value while Sync is on, else the time in ms. The view tabs (Tail, Room, Field, Frequency) and Freeze sit at the top left
// of the visualizer. Low Decay and High Decay are the Tail view's LOWS and HIGHS handles. Which view the visualizer shows
// the processor holds and saves with the session, in no Preset or A/B side and no undo step.

#include "Controls.h"
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ControlStrip.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/SectionTab.h"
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
    void visibilityChanged() override;
    void paintOverChildren (juce::Graphics& g) override;

    // Which view the visualizer shows: the processor's (PluginProcessor.h).
    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);

    Visualizer& visualizer() { return picture; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    staple::ControlStrip& controlStrip() { return strip; }
    SegmentedSwitch& viewSwitch() { return picture.viewSwitch(); }
    // Decay, with Size as its satellite and the Space as its dots.
    staple::Wheel& decayWheel() { return wheel; }
    staple::Knob& preDelayKnob() { return preDelay; }
    // The small knob on the host parameter with this ID (Shimmer, Distance, Tone, Character, Width).
    LabelledKnob& labelledKnob (const juce::String& parameterId);
    // The ring on a knob that sets the host parameter with this ID (Low Cut on Tone, Shimmer Pitch on Shimmer, Duck on Width, Gate Hold on
    // Gate Release in the card).
    staple::ParameterRing& ring (const juce::String& parameterId);
    // The Gate tab above Width and its timing card.
    staple::SectionTab& duckGateTab() { return duckGateRow; }
    staple::SlideOutPanel& duckGatePanel() { return duckGate; }
    // The strip's knob names the body draws itself, as laid out (Pre-delay's: its knob changes parameter with Sync).
    juce::StringArray labels() const;
    // The ID of the host parameter the Pre-delay knob sets now: its Note Value while Sync is on, else Pre-delay.
    juce::String preDelayParameterId() const { return preDelayAttachedTo; }
    juce::Button& syncButton() { return sync; }
    staple::IconButton& keyListenButton() { return keyListen; }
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

    PluginProcessor& processor;
    Visualizer picture;
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    staple::ControlStrip strip;

    staple::Knob preDelay;
    std::unique_ptr<juce::SliderParameterAttachment> preDelayAttachment;
    juce::String preDelayAttachedTo;
    double lastNoteSeconds = 0.0;
    staple::Wheel wheel;
    staple::IconButton sync { "Sync", staple::Icon::note };
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment;
    staple::IconButton keyListen { "Key Listen", staple::Icon::headphones };
    staple::IconButton freeze { "Freeze", staple::Icon::freeze };
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    staple::IconButton holdSync { "Gate Hold Sync", staple::Icon::note };
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *characterKnob = nullptr, *shimmerKnob = nullptr, *distanceKnob = nullptr, *toneKnob = nullptr,
                 *widthKnob = nullptr;
    staple::SectionTab duckGateRow { "Gate" };
    staple::SlideOutPanel duckGate;
    // Ring destructors detach from the knobs, including Release inside duckGate.
    std::unique_ptr<staple::ParameterRing> shimmerPitchRing, lowCutRing, duckRing, holdRing, holdNoteRing;
    std::unique_ptr<plugkit::ui::WetGateBinding> wetGate;
    // The key's level as last read, for the Gate's fader.
    double keyDb = plugkit::levelFloorDb;
    // Pre-delay's name, which the body draws on the strip's name line.
    juce::Rectangle<int> preDelayLabel;
    Settings shown;
    // Whether the card the processor holds open has been opened since the body was first laid out.
    bool cardRestored = false;
};

} // namespace reverb1
