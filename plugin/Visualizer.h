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

#include "PluginProcessor.h"
#include "plugkit/ui/AnalyzerSettings.h"
#include "plugkit/ui/AnalyzerSpectrum.h"
#include "plugkit/ui/DecayResponse.h"
#include "plugkit/ui/FieldFloor.h"
#include "plugkit/ui/LoopFilterResponse.h"
#include "plugkit/ui/InputHistory.h"
#include "plugkit/ui/LevelBallistics.h"
#include "plugkit/ui/TimeEffectView.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <vector>

namespace reverb1
{

class Visualizer final : public plugkit::ui::TimeEffectView
{
public:
    explicit Visualizer (PluginProcessor& processor);
    ~Visualizer() override;

    // The level feed's latest reading, seconds after the one before, and the settings now: what the next paint draws.
    void update (const PluginProcessor::Levels& levels, double seconds);
    // Whether it is animating: sound in its picture, the tail ringing, sparks rising, a hit still travelling, or the span
    // easing.
    bool isMoving() const;
    // The input hits still showing, each its age in seconds, newest last.
    const std::vector<double>& hits() const { return hitAges; }
    // How lit a moment seconds after your input is by the hits now: 1 as a hit's sound arrives there, fading after.
    float litAt (double seconds) const;
    // How bright your sound flashes in Room now, 0 to 1.
    float sourceFlash() const;

    // The view (the processor's, which the switch shows).
    PluginProcessor::View view() const;
    void setView (PluginProcessor::View view);

    // The area Tail draws its time along (under the switch row, inside the L and R and the time labels), and the span
    // of time it shows: Tail's width and Field's depth, in seconds after your input.
    juce::Rectangle<float> plotArea() const;
    double span() const { return shownSpan; }
    // Tail's mapping: seconds after your input to x.
    float tailX (double seconds) const;

    // The handles' places, in its own coordinates. Tail: the Pre-delay edge's (at its top), the Tone handle on the top
    // of the tail, the Decay handle at its end, and the Low Decay and High Decay handles on the lower edges of the
    // lows' and the highs' bands. Room: the back corner (Size) and the listener (Distance). Field: the
    // first reflection (Pre-delay), the haze's far edge (Decay) and the Width arrows.
    juce::Point<float> preDelayPoint() const;
    juce::Point<float> tonePoint() const;
    juce::Point<float> decayPoint() const;
    juce::Point<float> lowDecayPoint() const;
    juce::Point<float> highDecayPoint() const;
    juce::Point<float> sizePoint() const;
    juce::Point<float> listenerPoint() const;
    // Room: the outer echo ring's handle, where the ring meets the floor at its right; and the rings' centre on the floor.
    juce::Point<float> roomDecayPoint() const;
    juce::Point<float> ringCentre() const;
    juce::Point<float> widthArrow (bool right) const;
    // Character's handles: Tail's onset knee on the tail's top edge, and Field's on the swirl's right edge. The knee's
    // time after Pre-delay; Field's swirl's centre and its half-width at a Character (a share).
    juce::Point<float> onsetPoint() const;
    juce::Point<float> swirlPoint() const;
    double kneeSecondsAt (double character) const;
    juce::Point<float> swirlCentre() const;
    float swirlHalfWidth (double character) const;
    // "Character · 30%".
    juce::String characterReadout() const;
    // Frequency: where the Low Cut and Tone handles stand on the post EQ's curve, and the Low Decay and High Decay
    // handles on the decay curve, in its own coordinates; and the frequencies the decay handles sit at.
    juce::Point<float> frequencyLowCutPoint() const;
    juce::Point<float> frequencyTonePoint() const;
    juce::Point<float> frequencyLowDecayPoint() const;
    juce::Point<float> frequencyHighDecayPoint() const;
    static constexpr double lowDecayHz = 60.0, highDecayHz = 12000.0;
    // The post EQ's magnitude at hz (Low Cut's and Tone's one-poles), and the decay time there.
    double postMagnitude (double hz) const;
    // The Frequency view's Analyzer spectrum for a tap, for a test of what it shows.
    const plugkit::ui::AnalyzerSpectrum& analyzerSpectrum (AnalysisTap tap) const { return tap == AnalysisTap::input ? inputSpectrum : wetSpectrum; }
    double decaySecondsAt (double hz) const;
    // The readouts on the value pills: "Pre-delay · 20 ms", "Tone · 7 kHz", "Decay · 2.4 s", "Size · 100%",
    // "Distance · 40%", "Width · 100%", and with the Gate on "Gate closes · hold 250 ms".
    juce::String preDelayReadout() const;
    juce::String toneReadout() const;
    juce::String decayReadout() const;
    // "Low Decay · " and "High Decay · " with the multiplier, on a pill while their handle is lit.
    juce::String lowDecayReadout() const;
    juce::String highDecayReadout() const;
    juce::String sizeReadout() const;
    juce::String distanceReadout() const;
    juce::String widthReadout() const;
    juce::String gateReadout() const;
    double gateReleaseSeconds() const;
    // Where the Gate closes, in seconds after your input, while it is on.
    std::optional<double> gateClosesAt() const;

    void resized() override;

    // The span's steps, in seconds.
    static constexpr double spanSteps[] { 1.0, 2.0, 5.0, 10.0, 20.0 };

private:
    void paintView (juce::Graphics& g) override;
    void paintOverFades (juce::Graphics& g) override;
    // The floating slab covers a new share of the view's bottom (setCoveredBottom): each view keeps its picture above it.
    void openAreaChanged() override;
    // Reads the settings and the tempo, picks the span, and places the handles for the view.
    void layOut();
    void placeHandles();

    void paintTail (juce::Graphics& g);
    void paintRoom (juce::Graphics& g);
    void paintPlate (juce::Graphics& g);
    void paintField (juce::Graphics& g);
    // The Frequency view: the post EQ (Low Cut and Tone) in amber and the decay time per Frequency in blue, on one
    // Frequency axis, after Pro-R 2's Decay Rate display.
    void paintFrequency (juce::Graphics& g);
    // The area Frequency draws in.
    juce::Rectangle<float> frequencyArea() const;
    void paintSparks (juce::Graphics& g, juce::Rectangle<float> over, float scale);

    // The span the settings ask for, one of spanSteps.
    double wantedSpan() const;
    // Pre-delay in seconds, for the settings and the host's tempo, or with Pre-delay's (or its Note Value's) host value
    // at value.
    double preDelaySeconds() const;
    double preDelaySecondsAt (double value) const;
    // The Pre-delay host value (ms, or a Note Value's index while Sync is on) for a Pre-delay of seconds.
    double preDelayValueFor (double seconds) const;
    // Decay in seconds as the picture draws it: Infinite as the span, so its tail runs off the edge.
    double shownDecay() const;
    double shownDecayAt (double value) const;
    // How loud the tail is at seconds after its start, in dB, for a band ringing for rt60 seconds (flat under Freeze),
    // its build by the Space and, with the Gate on, its closing.
    double tailDb (double seconds, double rt60) const;
    double bloomSeconds() const;
    // How long the tail's head takes to build up (a time constant): the Space's bloom, longer with Character.
    double onsetSeconds (double character) const;
    // Where along the tail the Tone handle stands, in seconds after its start.
    double toneSeconds() const;
    // The tail's height at Tone's host value (normalised), from the centre line, at its loudest.
    float tailHeight (double toneNormalised) const;
    float tallestTail() const;
    // Where a band's handle stands on its lower edge: share of the way along a band ringing for rt60 seconds, scale
    // its height (the highs' band is drawn inside the lows').
    juce::Point<float> bandPoint (double rt60, double share, float scale) const;
    // The Low Decay or High Decay multiplier a drag of pixels sideways from the multiplier from lands on, the band ringing
    // for Decay times the multiplier times scale.
    double bandDraggedBy (const juce::RangedAudioParameter& multiplier, double share, double scale, double from, float pixels, bool fine) const;
    // Tail's time for an x.
    double timeAtX (float x) const;
    // Room's back wall half-width at a Size (a share, 1 for 100%), and the listener's y at a Distance (a share).
    float backHalfWidth (double size) const;
    float listenerY (double distance) const;
    juce::Point<float> soundPoint() const;
    // Room's echo rings: how far the outer ring reaches sideways for a Decay in seconds (Infinite reaching the floor's
    // edge), the shortest and longest reach, and the rings' height over their width on the floor.
    float ringReach (double decaySeconds) const;
    float shortestReach() const;
    float longestReach() const;
    float ringAspect() const;
    void paintEchoRings (juce::Graphics& g);
    // How much the haze is dimmed now: by Duck as the key plays, and by a closed Gate.
    float hazeDim() const;
    // Field's depth for a time.
    juce::Point<float> fieldPoint (double seconds, double pan) const;

    PluginProcessor& processor;
    juce::RangedAudioParameter &preDelayMs, &preDelayNote, &decay, &tone, &character, &size, &distance, &width, &lowDecay, &highDecay, &lowCut;
    Settings settings;
    double bpm = plugkit::fallbackBpm;

    plugkit::ui::InputHistory history;
    plugkit::ui::LevelBallistics tailBallistics, keyBallistics;
    double tailLevelDb = plugkit::levelFloorDb, keyLevelDb = plugkit::levelFloorDb;
    double sparkPhase = 0.0;
    std::vector<double> hitAges;
    double inputFollowDb = plugkit::levelFloorDb, sinceHit = 1.0;
    plugkit::ui::FieldFloor floor;
    plugkit::ui::LoopFilterResponse post;
    plugkit::ui::DecayResponse decayCurve;
    // The Frequency view's Analyzer, as eq1's: the input's spectrum and the wet signal's, read from the processor's
    // taps on every tick (drained while another view shows, analysed only while Frequency does).
    plugkit::ui::AnalyzerSettings analyzer;
    plugkit::ui::AnalyzerSpectrum inputSpectrum, wetSpectrum;
    std::vector<float> tapSamples;
    bool analyzerShown = false;
    void updateAnalyzer (double seconds);

    double shownSpan = 5.0;            // the span drawn, easing to the one wanted
    std::optional<double> heldSpan;    // the span a drag started with, held until it ends
    bool layingOut = false;

    Handle &decayHandle, &toneHandle, &preDelayHandle, &sizeHandle, &distanceHandle, &widthLeft, &widthRight, &lowDecayHandle,
        &highDecayHandle, &frequencyLowCut, &frequencyTone, &frequencyLowDecay, &frequencyHighDecay, &roomDecayHandle, &onsetHandle,
        &swirlHandle;
};

} // namespace reverb1
