#pragma once

// The visualizer that fills the top of reverb1's editor, drawn from the Engine's Settings and the processor's level feed
// (the spec's Layout and visualizer), in three views on one switch: Tail, Room and Field.
//
// Tail: time runs left to right after your input, level up and down from the centre line. Your input shows as a faint
// grey picture travelling along it, Pre-delay as the gap before the space, the early reflections as thin amber ticks,
// and the tail as a glowing slope that falls to -60 dB at Decay: a warm band for the lows, ringing for Decay times Low
// Decay, and a paler one inside it for the highs, ringing for Decay times High Decay. Five handles: the Pre-delay edge
// sideways sets Pre-delay (the nearest Note Value while Sync is on), the top of the tail up and down sets Tone, the
// tail's end sideways sets Decay, and a handle on each band's lower edge, LOWS and HIGHS, sideways stretches that band:
// Low Decay and High Decay (hidden while the tail is held, by Freeze or an Infinite Decay, and while the Gate is on).
// The tail's head builds up over a time that follows Character, and a knee on its top edge where the build-up ends sets
// Character sideways: early for a hard, dense start, late for a soft swell. With the Gate on the view fits the short gated tail, a red line where the gate closes
// after Gate Hold. Duck draws plugkit's Duck band along the top and bottom edges, deeper where the key plays.
//
// Room: the Space as a room in perspective (Room, Chamber, Hall), its size following the Space and Size, with a
// glowing dot for your sound, a listener's dot, the early reflections as rays off its walls and the tail as a haze; a
// Plate draws as a hanging sheet with ripples. Echo rings spread across the floor from your sound (under the plate's
// strike), fading as they go, reaching farther the longer Decay rings. Three handles: the back corner (or the plate's)
// sideways sets Size, the listener up and down sets Distance, nearer the sound up, and the outer echo ring sideways sets
// Decay (hidden while Freeze holds the tail; at the floor's edge for an Infinite Decay).
//
// Field: plugkit's stereo floor (FieldFloor), depth being time after your input. The early reflections land as pixel
// clusters left and right, the tail as a haze of pixels that spreads as it widens and thins as it fades. Three moves,
// delay1's: the first reflection nearer or farther sets Pre-delay, the haze's far edge sets Decay, and the arrows at the
// floor's edges set Width. Character swirls the haze: its grains drift and smear more as it rises, with swirl arcs
// round the cloud, and a handle on the arcs' right edge sideways sets Character, wider for more.
//
// Room and Field play the audio. Each input hit (a rise of the input's level over its recent level) flashes your sound
// in Room, lights the reflection rays in the order they arrive, and sends an echo ring outward across the floor that
// fades over the decay; in Field it starts a bright front at 0 ms that travels back through the time-depth at real time,
// lighting the grains as their delay comes up. Both glow with the tail's level and fade as it dies (full while frozen).
// No new work on the audio thread: hits come from the level feed the tick already reads.
//
// In every view Shimmer shows as sparks rising off the tail, Duck dims the haze while it pulls the tail down, and a
// closed Gate dims it. Freeze tints the view ice blue and holds the tail flat, its caption at the bottom right; there is
// no State Light and no Space name in the corner (the Freeze button and the footer's Space selector show both). With Key on Sidechain and no Sidechain
// connected, it says so in its centre. The Tail and Field time span rescales in steps (1, 2, 5, 10 or 20 s), easing to
// the new one, never during a drag.
//
// Its hints (L and R, "your input", "your sound", and Field's Width arrows at rest) show only while the pointer is over
// the view or it has keyboard focus, at the kit's hintAlpha, as eq1 shows nothing beyond its handles until then.
//
// It is drawn in plugkit's Time-effect View (plugkit/ui/TimeEffectView.h), as every time effect in the suite is: the
// frame, the switch with the state light, Freeze's tint and caption, the message and the value pills are the kit's.
// Every drag is one gesture, one undo step (Shift for fine), and a double-click sets the setting back to its default; a
// screen reader reads the handles as sliders.

#include "FrequencyEq.h"
#include "PluginProcessor.h"
#include "plugkit/ui/AnalyzerSettings.h"
#include "plugkit/ui/AnalyzerSpectrum.h"
#include "plugkit/ui/DecayResponse.h"
#include "plugkit/ui/FieldFloor.h"
#include "plugkit/ui/InputHistory.h"
#include "plugkit/ui/LevelBallistics.h"
#include "plugkit/ui/ReverbVisualizer.h"
#include "plugkit/ui/staple/controls/SectionTab.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <vector>

namespace reverb1
{

class Visualizer final : public plugkit::ui::ReverbVisualizer
{
public:
    explicit Visualizer (PluginProcessor& processor);
    ~Visualizer() override;

    // The level feed's latest reading, seconds after the one before, and the settings now: what the next paint draws.
    void update (const PluginProcessor::Levels& levels, double seconds);
    using View = PluginProcessor::View;
    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);

    FrequencyEq& eq() { return postEq; }
    FrequencyEq& decayEqLayer() { return decayEq; }
    void showDecayEq (bool decay);
    bool isDecayEqShown() const { return decayShown; }
    staple::SectionTab& postEqTab() { return postTab; }
    staple::SectionTab& decayEqTab() { return decayTab; }
    static constexpr double lowDecayHz = 60.0, highDecayHz = 12000.0;
    // The Frequency view's Analyzer spectrum for a tap, for a test of what it shows, and the decay time at hz.
    const plugkit::ui::AnalyzerSpectrum& analyzerSpectrum (AnalysisTap tap) const;
    double decaySecondsAt (double hz) const;
    // The readouts on the value pills: "Pre-delay · 20 ms", "Tone · 7 kHz", "Decay · 2.4 s", "Size · 100%",
    // "Distance · 40%", "Width · 100%", and with the Gate on "Gate closes · hold 250 ms".
    juce::String preDelayReadout() const override;
    juce::String toneReadout() const override;
    juce::String decayReadout() const override;
    // "Low Decay · " and "High Decay · " with the multiplier, on a pill while their handle is lit.
    juce::String lowDecayReadout() const override;
    juce::String highDecayReadout() const override;
    juce::String sizeReadout() const override;
    juce::String distanceReadout() const override;
    juce::String widthReadout() const override;
    juce::String gateReadout() const override;

    juce::String characterReadout() const override;

private:
    void syncOptions();
    void layoutFrequency (bool frequency) override;
    void paintDecayCurve (juce::Graphics& g, const plugkit::ui::display::DisplayGeometry& shape, bool edited);
    juce::Rectangle<float> eqArea() const;
    juce::Rectangle<float> frequencyArea() const;

    PluginProcessor& processor;
    reverb1::Settings current;
    plugkit::ui::DecayResponse decayCurve;
    // The Frequency view's EQ, whose display reads the analysis taps on the editor's tick (drained while another view
    // shows, analysed only while Frequency does).
    FrequencyEq postEq { processor, FrequencyEq::Layer::post }, decayEq { processor, FrequencyEq::Layer::decay };
    staple::SectionTab postTab { "Post EQ" }, decayTab { "Decay EQ" };
    bool decayShown = false;

};

} // namespace reverb1
