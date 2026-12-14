#pragma once

// reverb1's editor body, laid out as delay1's and gate1's are: the visualizer (Visualizer.h) fills the top, with plugkit's
// Output Meter at its right,
// and the controls sit on one slab in eq1's floating shape: a bell slab centred on the bottom, as wide as its rows,
// with the visualizer running on behind it and no outline round it (plugkit's ControlSlab::floatingBounds; Pat, Dec 13).
//
// Up front, in two groups, each keeping its knobs' columns:
// Decay, Pre-delay (with its Sync icon above it) and Mix as large knobs in plugkit's HeroRow; and Color, with Tone,
// Distance and Shimmer. Four knobs are multi-function knobs (Pat, 2026-12-14, as eq1's band Gain with its range ring),
// a second parameter on the knob's ring (plugkit's ParameterRing): Width on Mix's, Low Cut on Tone's (the band the
// space keeps, from Low Cut up to Tone on one 20 Hz to 20 kHz scale), Shimmer Pitch on Shimmer's (a detent per
// interval) and Diffusion on Size's. Duck & Gate is eq1's slide-out panel on Mix (plugkit's SlideOutPanel), as
// delay1's: a » beside Mix's name opens it, lit while Duck is up or the Gate is on; in it the Gate's threshold fader
// over the key's level, the Gate's on switch, the Key choice, and Duck and Gate Release. Closed by default; the
// processor remembers whether it is open while the editor closes and opens again. Every knob has its name
// under it, as eq1's: its value shows while the pointer is over it or it is dragged (plugkit's Knob Readout, where a
// double-click types one), and its short plain hint, what it does, in the help strip under the footer. The Pre-delay knob sets its Note Value while Sync is on, else the time in ms. Freeze is a
// compact pill on the visualizer's top bar, after the View Switch (no State Light: Freeze, lit, says the tail holds). Space is
// the footer's selector.
//
// The footer's Advanced (plugkit-ui's FooterAdvanced) opens the advanced row above the main row: Space (Size, with
// Diffusion on its ring); Tail (Low Decay, High Decay, Modulation); and the Gate's Hold. The slab
// grows up over the visualizer for it, and wider only as far as that row needs. What Duck and the Gate listen to is the
// Key choice in their panel. Whether it is open, and which view the visualizer shows (the Tail, Room and
// Field switch in its top-left corner), the processor holds and saves with the session, in no Preset or A/B side and
// no undo step.

#include "Controls.h"
#include "PluginProcessor.h"
#include "Visualizer.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/MeterLabel.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/controls/ChoiceChip.h"
#include "plugkit/ui/staple/controls/HeroRow.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"
#include "plugkit/ui/staple/controls/Knob.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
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
    // After the advanced row opens or closes, by setExpanded or a restored session: the footer's Advanced shows it.
    std::function<void (bool expanded)> onExpandedChange;
    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);

    Visualizer& visualizer() { return picture; }
    plugkit::ui::OutputMeter& outputMeter() { return output; }
    ControlSlab& controlSlab() { return slab; }
    SegmentedSwitch& viewSwitch() { return picture.viewSwitch(); }
    HeroControl& decayControl() { return decayHero; }
    HeroControl& preDelayControl() { return preDelayHero; }
    HeroControl& mixControl() { return mixHero; }
    // Decay, Pre-delay and Mix, with the Duck & Gate panel on Mix.
    staple::HeroRow& mainRow() { return heroRow; }
    void openDuckGateForMockup() { duckGate.setVisible (true); resized(); }
    staple::SlideOutPanel& duckGatePanel() { return duckGate; }
    staple::ChoiceChip& keyChoice() { return keyChip; }
    // The small knob on the host parameter with this ID (Tone, Distance, Shimmer, Size, Low Decay, High Decay,
    // Modulation, Gate Hold).
    LabelledKnob& labelledKnob (const juce::String& parameterId);
    // The ring on a knob that sets the host parameter with this ID (Width on Mix, Low Cut on Tone, Shimmer Pitch on
    // Shimmer, Diffusion on Size).
    staple::ParameterRing& ring (const juce::String& parameterId);
    // The group captions the body draws, as laid out (the advanced row's only: the main row has none).
    juce::StringArray captions() const
    {
        juce::StringArray names;
        for (const auto& w : words)
            if (w.kind == Words::Kind::caption)
                names.add (w.text);
        return names;
    }
    // The ID of the host parameter the Pre-delay knob sets now: its Note Value while Sync is on, else Pre-delay.
    juce::String preDelayParameterId() const { return preDelayAttachedTo; }
    staple::IconButton& syncButton() { return sync; }
    PillButton& freezeButton() { return freeze; }
    staple::IconButton& gateButton() { return gateOn; }

    // The layout's shared numbers are plugkit's (staple::tokens::layout: the gap, a small knob's column, the gap
    // between groups, the advanced row's gap above the main row and the caption line). These are reverb1's own, as
    // plugkit has no token for them: Duck & Gate's wider columns (room for the Gate's on switch), the Key meter (which
    // carries the shared dB scale) and the Output meter beside it, and the Gate's on switch beside its name: an icon button in a panel (plugkit's Buttons
    // README), as gate1's and delay1's, and how far right of the Gate knob's centre it sits.
    static constexpr int outputMeterWidth = staple::tokens::layout::meterWidth;

private:
    // Follows the processor: the level feed into the visualizer and the Key meter, the Pre-delay knob's parameter, the readings and what
    // is greyed, the view and the advanced row a restored session sets, and the state light.
    void tick (double seconds) override;
    bool isActive() const override { return picture.isMoving(); }
    LabelledKnob& addKnob (const juce::String& parameterId, const juce::String& label, const juce::String& hint);
    juce::RangedAudioParameter& parameter (const juce::String& id);
    // Attaches the Pre-delay knob to the parameter it sets now, if that changed.
    void attachPreDelay (const Settings& settings);

    PluginProcessor& processor;
    Visualizer picture;
    plugkit::ui::OutputMeter output;
    plugkit::ui::MeterLabel outputLabel { "Out" };
    ControlSlab slab;

    HeroControl decayHero, preDelayHero, mixHero;
    std::unique_ptr<juce::SliderParameterAttachment> preDelayAttachment;
    juce::String preDelayAttachedTo;
    juce::SliderParameterAttachment decayAttachment, mixAttachment;
    staple::IconButton sync { "Sync", staple::Icon::sync };
    PillButton freeze { "Freeze", staple::tokens::colour::freeze };
    staple::IconButton gateOn { "Gate", staple::Icon::power };
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment, gateAttachment;
    staple::HeroRow heroRow;
    // MOCKUP (Pat, Dec 14): Color | Mix | Pre-delay, Decay, Size. Mix alone in its own row, the time and space heroes in
    // another; X, power and » above Mix as eq1's above a Band's Gain.
    staple::HeroRow mixRow;
    HeroControl sizeHero;
    juce::SliderParameterAttachment sizeAttachment;
    staple::IconButton clearIcon { "Clear Duck & Gate", staple::Icon::close }, bypassIcon { "Duck & Gate Bypass", staple::Icon::power },
        openIcon { "Duck & Gate", staple::Icon::dynamicsOpen };
    std::unique_ptr<staple::ParameterRing> duckRing, distanceRing;
    LabelledKnob *lowCutKnob = nullptr, *diffusionKnob = nullptr, *widthKnob = nullptr;
    // MOCKUP 2 (Pat, Dec 14: no Advanced, push toward Pro-R 2): one row in three sizes, Decay large in the middle with
    // its time in its face, the Spaces around its top and Size beside it.
    LabelledKnob *preDelayKnob = nullptr, *decayKnob = nullptr, *sizeSatellite = nullptr, *characterKnob = nullptr,
                 *toneMedium = nullptr, *distanceMedium = nullptr, *mixKnob = nullptr;
    std::vector<std::pair<juce::Rectangle<int>, int>> spaceMarks;
    void mouseDown (const juce::MouseEvent& e) override;
    LabelledKnob& addKnobSized (const juce::String& parameterId, const juce::String& label, const juce::String& hint, float diameter);
    staple::SlideOutPanel duckGate;
    staple::ChoiceChip keyChip;
    std::unique_ptr<staple::ThresholdAttachment> gateThresholdAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> duckAttachment, releaseAttachment;
    // The key's level as last read, for the Gate's fader.
    double keyDb = plugkit::levelFloorDb;
    std::vector<std::unique_ptr<LabelledKnob>> knobs;
    LabelledKnob *toneKnob = nullptr, *distanceKnob = nullptr, *shimmerKnob = nullptr;
    LabelledKnob* sizeKnob = nullptr;
    std::unique_ptr<staple::ParameterRing> widthRing, lowCutRing, shimmerPitchRing, diffusionRing;
    LabelledKnob *lowDecayKnob = nullptr, *highDecayKnob = nullptr, *modulationKnob = nullptr, *holdKnob = nullptr;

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
    // The advanced row as last laid out, to tell when a restored session opens or closes it.
    bool expandedShown = false;
};

} // namespace reverb1
