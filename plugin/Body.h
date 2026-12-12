#pragma once

// reverb1's editor body, laid out as delay1's and gate1's are: the visualizer (Visualizer.h) fills the top, with plugkit's
// Key meter (Gate Threshold's red line on it while the Gate is on) and Output Meter at its right, sharing one dB scale,
// and the controls sit on one slab along the bottom (the spec's Layout and visualizer).
//
// Up front, in three groups: Decay, Pre-delay (with its Sync button) and Mix as large knobs; Color, with Tone, Distance
// and Shimmer; and Duck & Gate, with Duck and the Gate's knob, Gate Threshold, with its on switch. Freeze and Show
// advanced sit at the right. Every knob has a short plain hint under it. The Pre-delay knob sets its Note Value while
// Sync is on, else the time in ms. Space and Key (Key Source) are the footer's chips.
//
// "Show advanced" opens the advanced row above the main row: Space (Size, Low Cut, Diffusion, Width); Tail (Low Decay,
// High Decay, Modulation, Shimmer Pitch); the Gate's Hold and Release; and a note on what Duck and the Gate listen to.
// Whether it is open, and which view the visualizer shows (the Tail, Room and Field switch in its top-left corner, which
// the visualizer's frame draws with the state light: Ringing or Frozen), the processor holds and saves with the
// session, in no Preset or A/B side and no undo step.

#include "Controls.h"
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/KeyMeter.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <utility>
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

    // Whether the advanced row shows, and which view the visualizer shows: the processor's (PluginProcessor.h).
    bool isExpanded() const;
    void setExpanded (bool expanded);
    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);

    // The state light's word: "Ringing", or "Frozen" while Freeze holds.
    juce::String stateText() const { return picture.stateText(); }

    Visualizer& visualizer() { return picture; }
    plugkit::ui::KeyMeter& keyMeter() { return key; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    ControlSlab& controlSlab() { return slab; }
    SegmentedSwitch& viewSwitch() { return picture.viewSwitch(); }
    SegmentedSwitch& shimmerPitchSwitch() { return shimmerPitch; }
    HeroControl& decayControl() { return decayHero; }
    HeroControl& preDelayControl() { return preDelayHero; }
    HeroControl& mixControl() { return mixHero; }
    // The small knob on the host parameter with this ID (Tone, Distance, Shimmer, Duck, Gate Threshold, Size, Low Cut,
    // Diffusion, Width, Low Decay, High Decay, Modulation, Gate Hold, Gate Release).
    LabelledKnob& labelledKnob (const juce::String& parameterId);
    // The ID of the host parameter the Pre-delay knob sets now: its Note Value while Sync is on, else Pre-delay.
    juce::String preDelayParameterId() const { return preDelayAttachedTo; }
    PillButton& syncButton() { return sync; }
    PillButton& freezeButton() { return freeze; }
    PillButton& expandButton() { return expand; }
    staple::IconButton& gateButton() { return gateOn; }

    static constexpr int gap = 12, groupGap = 30, column = 80, advancedColumn = 84, gateColumn = 92, sideColumn = 168, captionHeight = 18,
                         advancedGap = 18, keyMeterWidth = 54, outputMeterWidth = 30, noteWidth = 100, shimmerPitchWidth = 160,
                         gateAdvancedColumn = 100;

private:
    // Follows the processor: the level feed into the visualizer and the Key meter, the Pre-delay knob's parameter, the readings and what
    // is greyed, the view and the advanced row a restored session sets, and the state light.
    void tick (double seconds) override;
    bool isActive() const override { return picture.isMoving() || key.isMoving(); }
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Attaches the Pre-delay knob to the parameter it sets now, if that changed.
    void attachPreDelay (const Settings& settings);

    PluginProcessor& processor;
    Visualizer picture;
    plugkit::ui::KeyMeter key;
    plugkit::ui::MeterLabel keyLabel { "Key" };
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlSlab slab { ControlSlab::Shape::flat };

    HeroControl decayHero, preDelayHero, mixHero;
    std::unique_ptr<juce::SliderParameterAttachment> preDelayAttachment;
    juce::String preDelayAttachedTo;
    juce::SliderParameterAttachment decayAttachment, mixAttachment;
    PillButton sync { "Sync" };
    PillButton freeze { "Freeze", palette::ice };
    PillButton expand { "Show advanced" };
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment, freezeAttachment, gateAttachment;
    // Shimmer Pitch's switch reads the intervals as the mockups do ("+12"), its parameter's names carrying "st".
    SegmentedSwitch shimmerPitch;
    std::unique_ptr<juce::ParameterAttachment> shimmerPitchAttachment;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *toneKnob = nullptr, *distanceKnob = nullptr, *shimmerKnob = nullptr, *duckKnob = nullptr, *gateKnob = nullptr;
    LabelledKnob *sizeKnob = nullptr, *lowCutKnob = nullptr, *diffusionKnob = nullptr, *widthKnob = nullptr;
    LabelledKnob *lowDecayKnob = nullptr, *highDecayKnob = nullptr, *modulationKnob = nullptr, *holdKnob = nullptr, *releaseKnob = nullptr;

    // The captions and words the body draws over the slab, each in its area: an amber group caption, a control's
    // label (as a knob's) or a grey hint.
    struct Words
    {
        enum class Kind
        {
            caption,
            label,
            hint
        };
        juce::String text;
        juce::Rectangle<int> area;
        Kind kind;
    };
    std::vector<Words> words;
    Settings shown;
};

} // namespace reverb1
