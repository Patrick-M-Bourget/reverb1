#include "Visualizer.h"

#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/display/AnalyzerLayer.h"

#include "Controls.h"
#include "Parameters.h"
#include "plugkit/EarlyReflections.h"
#include "plugkit/Gate.h"
#include "plugkit/ui/DuckBand.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Tokens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace reverb1
{

namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;
namespace ids = parameters;
namespace valueText = plugkit::ui::valueText;
using View = PluginProcessor::View;

namespace
{
// The picture of the input keeps as long as the longest span; how many readings it keeps.
constexpr double longestSpan = 21.0;
constexpr std::size_t mostReadings = 3200;
// At the bottom right while Freeze holds, kept short so it stays clear of the time axis's labels.
const juce::String frozenCaption = juce::String::fromUTF8 ("FROZEN \xc2\xb7 THE TAIL HOLDS");
const juce::String middleDot = juce::String::fromUTF8 (" \xc2\xb7 ");
const juce::String leftArrow = juce::String::fromUTF8 ("\xe2\x86\x90"), rightArrow = juce::String::fromUTF8 ("\xe2\x86\x92"),
                   upDownArrow = juce::String::fromUTF8 ("\xe2\x86\x95");
// Tail's margins around its plot: the switch row above, the L and R labels at its left, the time labels below.
constexpr float marginTop = 46.0f, marginLeft = 34.0f, marginRight = 18.0f, marginBottom = 24.0f;
// How far the input's picture, and a tail that runs the whole span, take to fade out at the span's end.
constexpr float inputFadeOut = 96.0f;
// Room's: under the switch row, and a little in from the edges.
constexpr float roomTop = 44.0f, roomSide = 16.0f, roomBottom = 10.0f;
// Field: how deep the span's end stands on the floor.
constexpr double spanDepth = 8.0;
// Room's echo rings: how many, and Decay's share of its range on a log scale (Infinite at the top).
constexpr int echoRingCount = 5;
double decayShare (double seconds)
{
    if (std::isinf (seconds) || seconds >= parameterRanges::decaySeconds.high)
        return 1.0;
    const auto& range = parameterRanges::decaySeconds;
    return std::clamp (std::log (seconds / range.low) / std::log (range.high / range.low), 0.0, 1.0);
}
// Tail: how much longer the tail's head builds up at Character 100%, as a share of Decay; and the onset knee, in
// time constants of the build-up (where it stands within about 1 dB of full).
constexpr double onsetSwell = 0.05, kneeAt = 2.5;
// Field: the swirl's half-width at Character 0% and 100%, as a share of the floor's half-width at its depth.
constexpr float swirlLow = 0.4f, swirlHigh = 0.95f;
// Tail: where along Decay the Tone handle stands, as a share of it.
constexpr double toneAt = 0.3;
// How far along its band each of the Low Decay and High Decay handles stands, and the highs' band's height (inside
// the lows'): apart from each other and from Tone's handle on the top edge.
constexpr double lowsAt = 0.6, highsAt = 0.35;
constexpr float highsScale = 0.82f;
// Live signal: a hit is the input rising this far over its recent level (which falls at followFall dB a second), at
// least this loud and this long after the last; at most this many travel at once; and a moment stays lit after a hit's
// sound arrives there for about litSeconds.
constexpr double hitRiseDb = 6.0, hitFloorDb = -50.0, hitGapSeconds = 0.08, followFall = 30.0, litSeconds = 0.2;
constexpr std::size_t mostHits = 8;
// The Gate: how long the picture's hit keeps the key over Gate Threshold before Gate Hold starts.
constexpr double hitSeconds = 0.05;

// A level in dBFS as a share of the picture's 60 dB.
double share60 (double db) { return std::clamp ((db + 60.0) / 60.0, 0.0, 1.0); }

// A steady scatter for the haze, the stars, the sparks and the tail's grain: the same number for the same i and salt
// on every paint, so the picture never flickers.
float scatter (int i, int salt)
{
    auto x = static_cast<std::uint32_t> (i) * 2654435761u + static_cast<std::uint32_t> (salt) * 40503u + 977u;
    x ^= x >> 13;
    x *= 1540483477u;
    x ^= x >> 15;
    return static_cast<float> (x % 16777216u) / 16777216.0f;
}

juce::Point<float> lerp (juce::Point<float> a, juce::Point<float> b, float t) { return a + (b - a) * t; }

// A smooth scatter along x: scatter's values at every cell px, eased between, so the tail's grain reads as a fine,
// continuous texture at any scale rather than as a column of spikes.
float smoothScatter (float x, float cell, int salt)
{
    const float at = x / cell;
    const auto i = static_cast<int> (std::floor (at));
    const float t = at - static_cast<float> (i);
    const float eased = t * t * (3.0f - 2.0f * t);
    return scatter (i, salt) + (scatter (i + 1, salt) - scatter (i, salt)) * eased;
}

// A word drawn on the picture with a thin ring of the well's ground around each letter, so it stays legible over the
// tail's glow, amber or ice blue (Pat's note of Dec 13: the labels lost contrast against the ringing and frozen tail).
void drawLegible (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Justification justification,
                  const juce::Font& font, juce::Colour ink)
{
    juce::GlyphArrangement glyphs;
    glyphs.addFittedText (font, text, area.getX(), area.getY(), area.getWidth(), area.getHeight(), justification, 1, 1.0f);
    juce::Path shape;
    glyphs.createPath (shape);
    g.setColour (colour::bg0.withAlpha (0.78f));
    g.strokePath (shape, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (ink);
    g.fillPath (shape);
}

} // namespace

Visualizer::Visualizer (PluginProcessor& p)
    : TimeEffectView ("Visualizer", { "Tail", "Room", "Field", "Frequency" }),
      processor (p),
      preDelayMs (*p.parameterState().getParameter (ids::preDelayId)),
      preDelayNote (*p.parameterState().getParameter (ids::preDelayNoteId)),
      decay (*p.parameterState().getParameter (ids::decayId)),
      tone (*p.parameterState().getParameter (ids::toneId)),
      character (*p.parameterState().getParameter (ids::characterId)),
      size (*p.parameterState().getParameter (ids::sizeId)),
      distance (*p.parameterState().getParameter (ids::distanceId)),
      width (*p.parameterState().getParameter (ids::widthId)),
      lowDecay (*p.parameterState().getParameter (ids::lowDecayId)),
      highDecay (*p.parameterState().getParameter (ids::highDecayId)),
      lowCut (*p.parameterState().getParameter (ids::lowCutId)),
      history (longestSpan, mostReadings),
      // Where handles overlap, the one added later takes the press.
      decayHandle (addHandle (decay, "Decay", Handle::Axis::horizontal,
                              [this] (double from, float pixels, bool fine) {
                                  const float moved = pixels * (fine ? 0.25f : 1.0f);
                                  const double pre = preDelaySeconds();
                                  const auto range = decay.getNormalisableRange();
                                  double seconds = 0.0;
                                  if (view() == View::field)
                                      seconds = [&] {
                                          const float startY = fieldPoint (pre + shownDecayAt (from), 0.0).y;
                                          const float s = juce::jlimit (0.06f, 0.98f, floor.scaleAt (startY - moved));
                                          return (1.0 / static_cast<double> (s) - 1.0) / spanDepth * shownSpan;
                                      }() - pre;
                                  else
                                  {
                                      const float x = std::min (tailX (pre + shownDecayAt (from)), plotArea().getRight() - handleRadius) + moved;
                                      if (x >= plotArea().getRight() - 1.0f)
                                          return static_cast<double> (range.end);
                                      seconds = timeAtX (x) - pre;
                                  }
                                  return std::clamp (seconds, static_cast<double> (range.start), static_cast<double> (range.end));
                              })),
      toneHandle (addHandle (tone, "Tone", Handle::Axis::vertical,
                             [this] (double from, float pixels, bool fine) {
                                 // Up for brighter: the tail's top moves with Tone, at the handle's level of the tail.
                                 const auto range = tone.getNormalisableRange();
                                 const double at = toneSeconds();
                                 const float level = std::max (0.05f, static_cast<float> (share60 (tailDb (at, shownDecay() * settings.lowDecay))));
                                 const float travel = tallestTail() * 0.65f * level;
                                 const double norm = range.convertTo0to1 (static_cast<float> (from)) + pixels * (fine ? 0.25f : 1.0f) / std::max (1.0f, travel);
                                 return static_cast<double> (range.convertFrom0to1 (static_cast<float> (std::clamp (norm, 0.0, 1.0))));
                             })),
      preDelayHandle (addHandle (preDelayMs, "Pre-delay", Handle::Axis::horizontal,
                                 [this] (double from, float pixels, bool fine) {
                                     const float moved = pixels * (fine ? 0.25f : 1.0f);
                                     // The first reflection stands this long after Pre-delay.
                                     const auto placed = plugkit::placedReflections (voicing (settings.space).reflections, settings.size);
                                     const double first = view() == View::field && placed.count > 0 ? placed.items[0].seconds : 0.0;
                                     const double start = preDelaySecondsAt (from) + first;
                                     if (view() == View::field)
                                     {
                                         const float startY = fieldPoint (start, 0.0).y;
                                         const float s = juce::jlimit (0.06f, 0.98f, floor.scaleAt (startY - moved));
                                         return preDelayValueFor ((1.0 / static_cast<double> (s) - 1.0) / spanDepth * shownSpan - first);
                                     }
                                     return preDelayValueFor (start + static_cast<double> (moved / std::max (1.0f, plotArea().getWidth())) * shownSpan);
                                 })),
      sizeHandle (addHandle (size, "Size", Handle::Axis::horizontal,
                             [this] (double from, float pixels, bool fine) {
                                 // The back corner follows the pointer: the half-width it stands at, back to a Size.
                                 const auto range = size.getNormalisableRange();
                                 const float half = backHalfWidth (from / parameters::percent) + pixels * (fine ? 0.25f : 1.0f);
                                 const float unit = backHalfWidth (1.0) - backHalfWidth (0.0);
                                 const double share = (half - backHalfWidth (0.0)) / std::max (1.0f, unit);
                                 return std::clamp (share * parameters::percent, static_cast<double> (range.start), static_cast<double> (range.end));
                             })),
      distanceHandle (addHandle (distance, "Distance", Handle::Axis::vertical,
                                 [this] (double from, float pixels, bool fine) {
                                     // Up is nearer the sound: less Distance.
                                     const auto range = distance.getNormalisableRange();
                                     const float travel = listenerY (1.0) - listenerY (0.0);
                                     const double share = from / parameters::percent - pixels * (fine ? 0.25f : 1.0f) / std::max (1.0f, travel);
                                     return std::clamp (share * parameters::percent, static_cast<double> (range.start), static_cast<double> (range.end));
                                 })),
      widthLeft (addHandle (width, "Width", Handle::Axis::horizontal,
                            [this] (double from, float pixels, bool fine) {
                                const auto range = width.getNormalisableRange();
                                return plugkit::ui::FieldFloor::widthDraggedBy (from, pixels, fine, false, { range.start, range.end }, plotArea().getWidth() * 0.35f);
                            })),
      widthRight (addHandle (width, "Width", Handle::Axis::horizontal, [this] (double from, float pixels, bool fine) {
          const auto range = width.getNormalisableRange();
          return plugkit::ui::FieldFloor::widthDraggedBy (from, pixels, fine, true, { range.start, range.end }, plotArea().getWidth() * 0.35f);
      })),
      lowDecayHandle (addHandle (lowDecay, "Low Decay", Handle::Axis::horizontal,
                                 [this] (double from, float pixels, bool fine) { return bandDraggedBy (lowDecay, lowsAt, 1.0, from, pixels, fine); })),
      highDecayHandle (addHandle (highDecay, "High Decay", Handle::Axis::horizontal,
                                  [this] (double from, float pixels, bool fine) { return bandDraggedBy (highDecay, highsAt, brightnessDecayFactor (settings.toneHz), from, pixels, fine); })),
      // Frequency's: Low Cut and Tone sideways along the post EQ's curve, Low Decay and High Decay up and down the decay
      // curve's time scale at its shelves.
      frequencyLowCut (addHandle (lowCut, "Low Cut", Handle::Axis::horizontal,
                                  [this] (double from, float pixels, bool fine) {
                                      const auto range = lowCut.getNormalisableRange();
                                      return std::clamp (post.draggedHz (from, pixels, fine), static_cast<double> (range.start), static_cast<double> (range.end));
                                  })),
      frequencyTone (addHandle (tone, "Tone", Handle::Axis::horizontal,
                                [this] (double from, float pixels, bool fine) {
                                    const auto range = tone.getNormalisableRange();
                                    return std::clamp (post.draggedHz (from, pixels, fine), static_cast<double> (range.start), static_cast<double> (range.end));
                                })),
      frequencyLowDecay (addHandle (lowDecay, "Low Decay", Handle::Axis::vertical,
                                    [this] (double from, float pixels, bool fine) {
                                        // The shelf's time moves with the drag; Low Decay is that time over Decay.
                                        const auto range = lowDecay.getNormalisableRange();
                                        const double now = decaySecondsAt (lowDecayHz);
                                        const double to = decayCurve.draggedSeconds (now, -pixels, fine); // the view's pixels count up
                                        return std::clamp (from * to / std::max (now, 1.0e-3), static_cast<double> (range.start), static_cast<double> (range.end));
                                    })),
      frequencyHighDecay (addHandle (highDecay, "High Decay", Handle::Axis::vertical,
                                     [this] (double from, float pixels, bool fine) {
                                         const auto range = highDecay.getNormalisableRange();
                                         const double now = decaySecondsAt (highDecayHz);
                                         const double to = decayCurve.draggedSeconds (now, -pixels, fine); // the view's pixels count up
                                         return std::clamp (from * to / std::max (now, 1.0e-3), static_cast<double> (range.start), static_cast<double> (range.end));
                                     })),
      // Room's: the outer echo ring sideways, the farther it reaches the longer the room rings; at the floor's edge,
      // Infinite.
      roomDecayHandle (addHandle (decay, "Decay", Handle::Axis::horizontal,
                                  [this] (double from, float pixels, bool fine) {
                                      const auto range = decay.getNormalisableRange();
                                      const float shortest = shortestReach(), longest = longestReach();
                                      const float reach = ringReach (from) + pixels * (fine ? 0.25f : 1.0f);
                                      if (reach >= longest - 1.0f)
                                          return static_cast<double> (range.end);
                                      const double share = std::clamp (static_cast<double> ((reach - shortest) / std::max (1.0f, longest - shortest)), 0.0, 1.0);
                                      const auto& seconds = parameterRanges::decaySeconds;
                                      return std::clamp (seconds.low * std::pow (seconds.high / seconds.low, share), static_cast<double> (range.start),
                                                         static_cast<double> (range.end) * 0.999);
                                  })),
      // Character's: Tail's knee sideways along the time axis, Field's swirl edge sideways.
      onsetHandle (addHandle (character, "Character", Handle::Axis::horizontal,
                              [this] (double from, float pixels, bool fine) {
                                  const auto range = character.getNormalisableRange();
                                  const double pre = preDelaySeconds();
                                  const float x = tailX (pre + kneeSecondsAt (from / parameters::percent)) + pixels * (fine ? 0.25f : 1.0f);
                                  const double low = kneeSecondsAt (0.0), high = kneeSecondsAt (1.0);
                                  const double share = (timeAtX (x) - pre - low) / std::max (1.0e-4, high - low);
                                  return std::clamp (share * parameters::percent, static_cast<double> (range.start), static_cast<double> (range.end));
                              })),
      swirlHandle (addHandle (character, "Character", Handle::Axis::horizontal,
                              [this] (double from, float pixels, bool fine) {
                                  const auto range = character.getNormalisableRange();
                                  const float low = swirlHalfWidth (0.0), high = swirlHalfWidth (1.0);
                                  const float half = swirlHalfWidth (from / parameters::percent) + pixels * (fine ? 0.25f : 1.0f);
                                  const double share = (half - low) / std::max (1.0f, high - low);
                                  return std::clamp (share * parameters::percent, static_cast<double> (range.start), static_cast<double> (range.end));
                              }))
{
    // No State Light: the Freeze button, lit while Freeze holds, already says whether the tail rings or holds.
    setFrozenCaption (frozenCaption);
    // At the bottom right, as the mockups place it: the top row names the Space.
    setCaptionPlace (CaptionPlace::bottomRight);
    // The left arrow is the right one's twin: one Width for a screen reader and for Tab.
    widthLeft.setAccessible (false);
    widthLeft.setWantsKeyboardFocus (false);
    // What the view switch and each handle say in the help strip.
    staple::setHelp (viewSwitch(), "What the display shows: the Tail, the Room, the Field, or the decay and tone across Frequency", "View");
    staple::setHelp (decayHandle, "Drag right for a longer tail; left for a shorter one.", "Decay");
    staple::setHelp (toneHandle, "Drag down to darken the tail; its highs die sooner too.", "Brightness");
    staple::setHelp (preDelayHandle, "Drag right to start the reverb later after the sound.", "Pre-delay");
    staple::setHelp (sizeHandle, "Drag right for a bigger space; Decay keeps its time.", "Size");
    staple::setHelp (distanceHandle, "Drag down to move the space farther away: fewer early reflections, more tail.", "Distance");
    for (auto* h : { &widthLeft, &widthRight })
        staple::setHelp (*h, "Drag outward to spread the reverb wider; inward narrows it.", "Width");
    // The Frequency view's handles.
    staple::setHelp (frequencyLowCut, "Drag left or right: cuts the lows below this Frequency", "Low Cut");
    staple::setHelp (frequencyTone, "Drag left or right: darkens the highs above this Frequency", "Brightness");
    staple::setHelp (frequencyLowDecay, "Drag up or down: how long the lows ring", "Low Decay");
    staple::setHelp (frequencyHighDecay, "Drag up or down: how long the highs ring", "High Decay");
    staple::setHelp (lowDecayHandle, "Drag to make the lows ring longer or shorter than Decay.", "Low Decay");
    staple::setHelp (highDecayHandle, "Drag to make the highs ring longer or shorter than Decay.", "High Decay");
    staple::setHelp (onsetHandle, "Drag left or right: an early knee starts hard and dense, a late one swells in", "Character");
    staple::setHelp (swirlHandle, "Drag the cloud's edge left or right: wider swirls are denser and move more", "Character");
    staple::setHelp (roomDecayHandle, "Drag the outer ring left or right: the further it reaches, the longer the room rings", "Decay");
    for (auto* h : { &decayHandle, &toneHandle, &preDelayHandle, &sizeHandle, &distanceHandle, &widthLeft, &widthRight, &lowDecayHandle,
                     &highDecayHandle, &frequencyLowCut, &frequencyTone, &frequencyLowDecay, &frequencyHighDecay, &roomDecayHandle, &onsetHandle, &swirlHandle })
    {
        h->onValueChange = [this] {
            layOut();
            repaint();
        };
        // A drag holds the span it started with, so the tail doesn't rescale under the pointer.
        h->onGrab = [this] { heldSpan = shownSpan; };
        h->onLetGo = [this] {
            heldSpan.reset();
            layOut();
            repaint();
        };
    }
    settings = processor.heldSettings();
    bpm = processor.tempo();
    shownSpan = wantedSpan();
    layOut();
}

Visualizer::~Visualizer() = default;

View Visualizer::view() const { return processor.view(); }

void Visualizer::setView (View v)
{
    TimeEffectView::setView (static_cast<int> (v));
    layOut();
    repaint();
}

void Visualizer::update (const PluginProcessor::Levels& levels, double seconds)
{
    history.add (levels.inputDb, levels.keyDb, seconds);
    tailLevelDb = tailBallistics.update (levels.tailDb, seconds);
    keyLevelDb = keyBallistics.update (levels.keyDb, seconds);
    if (! settings.freeze)
        sparkPhase = std::fmod (sparkPhase + seconds, 1000.0);
    updateAnalyzer (seconds);
    // Hits: the input rising over its recent level. Frozen, the input doesn't reach the tail, so none start.
    for (auto& age : hitAges)
        age += seconds;
    const double lasts = std::min (longestSpan, preDelaySeconds() + shownDecay() + 0.5);
    std::erase_if (hitAges, [lasts] (double age) { return age > lasts; });
    sinceHit += seconds;
    inputFollowDb = std::max (plugkit::levelFloorDb, inputFollowDb - followFall * seconds);
    if (! settings.freeze && levels.inputDb > hitFloorDb && levels.inputDb > inputFollowDb + hitRiseDb && sinceHit > hitGapSeconds)
    {
        if (hitAges.size() >= mostHits)
            hitAges.erase (hitAges.begin());
        hitAges.push_back (0.0);
        sinceHit = 0.0;
    }
    inputFollowDb = std::max (inputFollowDb, levels.inputDb);
    // The span eases to the one the settings ask for, unless a drag holds it.
    if (! heldSpan)
    {
        const double wanted = wantedSpan();
        shownSpan += (wanted - shownSpan) * std::min (1.0, seconds * 10.0);
        if (std::abs (wanted - shownSpan) < wanted * 0.005)
            shownSpan = wanted;
    }
    layOut();
    repaint();
}

float Visualizer::sourceFlash() const
{
    // The newest hit's flash, or the input's level, whichever is brighter; capped so a hit lights, never strobes.
    float flash = static_cast<float> (share60 (history.shownInputDb())) * 0.6f;
    for (const double age : hitAges)
        flash = std::max (flash, static_cast<float> (std::exp (-age / 0.12)));
    return std::min (flash, 1.0f);
}

float Visualizer::litAt (double seconds) const
{
    float lit = 0.0f;
    for (const double age : hitAges)
        if (age >= seconds)
            lit = std::max (lit, static_cast<float> (std::exp (-(age - seconds) / litSeconds)));
    return lit;
}

bool Visualizer::isMoving() const
{
    if (! hitAges.empty())
        return true;
    if (history.shownInputDb() > -70.0 || tailLevelDb > -70.0 || keyLevelDb > -70.0)
        return true;
    if (! heldSpan && std::abs (wantedSpan() - shownSpan) > 0.0)
        return true;
    return history.hasSound (shownSpan, -60.0);
}

// ---- Layout -----------------------------------------------------------------------------------------------------

void Visualizer::openAreaChanged()
{
    floor.setArea (openArea());
    layOut();
}

juce::Rectangle<float> Visualizer::plotArea() const
{
    auto area = openArea();
    area.removeFromTop (marginTop);
    area.removeFromLeft (marginLeft);
    area.removeFromRight (marginRight);
    area.removeFromBottom (marginBottom);
    return area;
}

void Visualizer::resized()
{
    TimeEffectView::resized();
    floor.setArea (openArea());
    layOut();
}

double Visualizer::preDelaySecondsAt (double value) const
{
    auto at = settings;
    if (at.preDelaySync)
        at.preDelayNote = plugkit::noteValueAt (static_cast<int> (std::lround (value)), noteValueCount);
    else
        at.preDelayMs = value;
    return reverb1::preDelaySeconds (at, bpm);
}

double Visualizer::preDelaySeconds() const { return reverb1::preDelaySeconds (settings, bpm); }

double Visualizer::preDelayValueFor (double seconds) const
{
    seconds = std::max (0.0, seconds);
    if (settings.preDelaySync)
    {
        // The Note Value nearest it.
        int nearest = 0;
        double best = 1.0e9;
        for (int i = 0; i < noteValueCount; ++i)
            if (const double off = std::abs (std::log (plugkit::noteSeconds (plugkit::noteValueAt (i, noteValueCount), bpm) / std::max (1.0e-4, seconds))); off < best)
            {
                best = off;
                nearest = i;
            }
        return nearest;
    }
    return std::clamp (seconds * 1000.0, parameterRanges::preDelayMs.low, parameterRanges::preDelayMs.high);
}

double Visualizer::shownDecayAt (double value) const
{
    if (value >= parameterRanges::decaySeconds.high)
        return std::max (0.2, shownSpan - preDelaySeconds());
    return value;
}

double Visualizer::shownDecay() const
{
    return shownDecayAt (std::isinf (settings.decaySeconds) ? parameterRanges::decaySeconds.high : settings.decaySeconds);
}

std::optional<double> Visualizer::gateClosesAt() const
{
    if (! settings.gateOn)
        return std::nullopt;
    return preDelaySeconds() + hitSeconds + settings.gateHoldMs / 1000.0;
}

double Visualizer::wantedSpan() const
{
    const double pre = preDelaySeconds();
    double end = std::isinf (settings.decaySeconds) ? 10.0 : pre + settings.decaySeconds * 1.15;
    if (const auto closes = gateClosesAt())
        end = std::min (end, *closes + gateReleaseSeconds() * 2.0 + 0.1);
    for (const double step : spanSteps)
        if (step >= end)
            return step;
    return spanSteps[std::size (spanSteps) - 1];
}

double Visualizer::toneSeconds() const
{
    // Along the tail, short of where the Gate closes while it is on.
    double at = shownDecay() * toneAt;
    if (const auto closes = gateClosesAt(); closes && ! settings.freeze)
        at = std::min (at, (*closes - preDelaySeconds()) * 0.8);
    return at;
}

double Visualizer::bloomSeconds() const
{
    switch (settings.space)
    {
        case Space::room: return 0.008;
        case Space::chamber: return 0.02;
        case Space::hall: return 0.06;
        case Space::plate: return 0.002;
    }
    return 0.02;
}

double Visualizer::onsetSeconds (double share) const
{
    // Character's low diffusion and its modulation smear the build-up: up to a twentieth of Decay longer.
    return bloomSeconds() + std::clamp (share, 0.0, 1.0) * onsetSwell * std::min (shownDecay(), 8.0);
}

double Visualizer::kneeSecondsAt (double share) const { return kneeAt * onsetSeconds (share); }

double Visualizer::tailDb (double seconds, double rt60) const
{
    const bool held = settings.freeze || std::isinf (settings.decaySeconds);
    double db = held ? -3.0 : -60.0 * seconds / std::max (0.01, rt60);
    db += 20.0 * std::log10 (std::max (1.0e-3, 1.0 - std::exp (-(seconds + 0.001) / onsetSeconds (settings.character))));
    if (const auto closes = gateClosesAt(); closes && ! settings.freeze)
        if (const double past = preDelaySeconds() + seconds - *closes; past > 0.0)
            db -= 60.0 * past / std::max (0.005, gateReleaseSeconds());
    return db;
}

float Visualizer::tallestTail() const { return plotArea().getHeight() / 2.0f - 14.0f; }

float Visualizer::tailHeight (double toneNormalised) const
{
    return tallestTail() * (0.35f + 0.65f * static_cast<float> (std::clamp (toneNormalised, 0.0, 1.0)));
}

float Visualizer::tailX (double seconds) const
{
    const auto plot = plotArea();
    return plot.getX() + static_cast<float> (seconds / shownSpan) * plot.getWidth();
}

double Visualizer::timeAtX (float x) const
{
    const auto plot = plotArea();
    return static_cast<double> ((x - plot.getX()) / std::max (1.0f, plot.getWidth())) * shownSpan;
}

float Visualizer::backHalfWidth (double share) const
{
    const auto area = openArea().reduced (roomSide, 0.0f);
    float scale = 1.0f;
    switch (settings.space)
    {
        case Space::room: scale = 0.72f; break;
        case Space::chamber: scale = 0.86f; break;
        case Space::hall: scale = 1.0f; break;
        case Space::plate: scale = 0.95f; break;
    }
    return area.getWidth() * scale * (0.12f + 0.1f * static_cast<float> (share));
}

juce::Point<float> Visualizer::soundPoint() const
{
    const auto area = openArea().withTrimmedTop (roomTop).withTrimmedBottom (roomBottom);
    const float half = backHalfWidth (settings.size);
    if (settings.space == Space::plate)
        return { area.getCentreX() - half * 0.15f, area.getY() + area.getHeight() * 0.45f + half * 0.38f * 0.55f };
    const float backCentre = area.getY() + area.getHeight() * 0.42f;
    return { area.getCentreX() - half * 0.35f, backCentre + half * 0.47f * 0.55f };
}

float Visualizer::listenerY (double share) const
{
    const auto area = openArea().withTrimmedTop (roomTop).withTrimmedBottom (roomBottom);
    const float near = soundPoint().y + 46.0f, far = area.getBottom() - 26.0f;
    return near + (far - near) * static_cast<float> (std::clamp (share, 0.0, 1.0));
}

juce::Point<float> Visualizer::fieldPoint (double seconds, double pan) const { return floor.point (floor.depthOf (seconds), pan); }

void Visualizer::layOut()
{
    if (layingOut)
        return;
    const juce::ScopedValueSetter<bool> busy (layingOut, true);
    settings = processor.heldSettings();
    bpm = processor.tempo();
    floor.setTimeScale (shownSpan, spanDepth);
    setFrozen (settings.freeze);
    setMessage (settings.keySource == KeySource::sidechain && ! processor.sidechainConnected() ? juce::String (missingSidechainText) : juce::String());
    placeHandles();
}

void Visualizer::placeHandles()
{
    const auto shown = view();
    if (TimeEffectView::view() != static_cast<int> (shown))
        TimeEffectView::setView (static_cast<int> (shown));
    const bool tail = shown == View::tail, room = shown == View::room, field = shown == View::field;
    preDelayHandle.attachTo (settings.preDelaySync ? preDelayNote : preDelayMs);
    for (auto* h : { &preDelayHandle, &decayHandle })
        h->setAxis (field ? Handle::Axis::vertical : Handle::Axis::horizontal);
    preDelayHandle.setVisible (tail || field);
    // In Tail, the Gate's cut hides the tail's end while it lies past where the gate closes.
    const auto closes = gateClosesAt();
    const bool cut = tail && closes && ! settings.freeze && preDelaySeconds() + shownDecay() > *closes;
    decayHandle.setVisible (field || (tail && ! cut));
    toneHandle.setVisible (tail);
    // The bands' handles only while the bands fall: a held tail (Freeze, Infinite) draws no band's length.
    const bool held = settings.freeze || std::isinf (settings.decaySeconds);
    lowDecayHandle.setVisible (tail && ! held && ! closes);
    highDecayHandle.setVisible (tail && ! held && ! closes);
    sizeHandle.setVisible (room);
    distanceHandle.setVisible (room);
    // Freeze holds the tail: the rings stay, but no Decay to drag.
    roomDecayHandle.setVisible (room && ! settings.freeze);
    onsetHandle.setVisible (tail);
    swirlHandle.setVisible (field);
    const bool frequency = shown == View::frequency;
    // The Frequency view's curves are rebuilt only while it shows: other views move these settings often.
    if (frequency)
    {
        const auto area = frequencyArea();
        post.setSize (juce::roundToInt (area.getWidth()), juce::roundToInt (area.getHeight()));
        post.setResponse ([this] (double hz) { return postMagnitude (hz); }, 1);
        decayCurve.setSize (juce::roundToInt (area.getWidth()), juce::roundToInt (area.getHeight()));
        decayCurve.setDecay ([this] (double hz) { return decaySecondsAt (hz); });
    }
    frequencyLowCut.setVisible (frequency);
    frequencyTone.setVisible (frequency);
    // The decay handles only while the tail falls: a held tail rings the same at every Frequency.
    frequencyLowDecay.setVisible (frequency && ! held);
    frequencyHighDecay.setVisible (frequency && ! held);
    if (frequency)
    {
        frequencyLowCut.place (frequencyLowCutPoint());
        frequencyTone.place (frequencyTonePoint());
        frequencyLowDecay.place (frequencyLowDecayPoint());
        frequencyHighDecay.place (frequencyHighDecayPoint());
    }
    preDelayHandle.place (preDelayPoint());
    decayHandle.place (decayPoint());
    toneHandle.place (tonePoint());
    lowDecayHandle.place (lowDecayPoint());
    highDecayHandle.place (highDecayPoint());
    sizeHandle.place (sizePoint());
    distanceHandle.place (listenerPoint());
    roomDecayHandle.place (roomDecayPoint());
    onsetHandle.place (onsetPoint());
    swirlHandle.place (swirlPoint());
    for (auto* arrow : { &widthLeft, &widthRight })
    {
        const bool right = arrow == &widthRight;
        arrow->setVisible (field);
        arrow->place (widthArrow (right), floor.widthGrab (right));
    }
}

juce::Point<float> Visualizer::preDelayPoint() const
{
    if (view() == View::field)
    {
        const auto placed = plugkit::placedReflections (voicing (settings.space).reflections, settings.size);
        return fieldPoint (preDelaySeconds() + (placed.count > 0 ? placed.items[0].seconds : 0.0), 0.0);
    }
    return { tailX (preDelaySeconds()), plotArea().getY() + 12.0f };
}

juce::Point<float> Visualizer::tonePoint() const
{
    const double at = toneSeconds();
    const float level = static_cast<float> (share60 (tailDb (at, shownDecay() * settings.lowDecay)));
    const double norm = tone.getNormalisableRange().convertTo0to1 (static_cast<float> (tone.convertFrom0to1 (tone.getValue())));
    return { tailX (preDelaySeconds() + at), plotArea().getCentreY() - tailHeight (norm) * level };
}

juce::Point<float> Visualizer::decayPoint() const
{
    const double end = preDelaySeconds() + shownDecay();
    if (view() == View::field)
        return fieldPoint (end, 0.0);
    const auto plot = plotArea();
    return { std::min (tailX (end), plot.getRight() - handleRadius), plot.getCentreY() };
}

juce::Point<float> Visualizer::bandPoint (double rt60, double share, float scale) const
{
    const double at = rt60 * share;
    const double norm = tone.getNormalisableRange().convertTo0to1 (static_cast<float> (tone.convertFrom0to1 (tone.getValue())));
    const auto plot = plotArea();
    const float level = static_cast<float> (share60 (tailDb (at, rt60)));
    return { std::min (tailX (preDelaySeconds() + at), plot.getRight() - handleRadius), plot.getCentreY() + tailHeight (norm) * scale * level };
}

juce::Point<float> Visualizer::lowDecayPoint() const { return bandPoint (shownDecay() * settings.lowDecay, lowsAt, 1.0f); }

juce::Point<float> Visualizer::highDecayPoint() const { return bandPoint (shownDecay() * effectiveHighDecay (settings), highsAt, highsScale); }

double Visualizer::bandDraggedBy (const juce::RangedAudioParameter& multiplier, double share, double scale, double from, float pixels,
                                  bool fine) const
{
    // The handle follows the pointer along the band: the time it stands at, back to the band's length and the
    // multiplier of Decay that rings that long. The band rings for Decay times the multiplier times scale (Tone's
    // brightnessDecayFactor on the highs), so the parameter is that over scale.
    const auto range = multiplier.getNormalisableRange();
    const double pre = preDelaySeconds(), decaySeconds = std::max (0.01, shownDecay() * scale);
    const float x = std::min (tailX (pre + decaySeconds * from * share), plotArea().getRight() - handleRadius) + pixels * (fine ? 0.25f : 1.0f);
    const double rt60 = (timeAtX (x) - pre) / share;
    return std::clamp (rt60 / decaySeconds, static_cast<double> (range.start), static_cast<double> (range.end));
}

juce::Point<float> Visualizer::sizePoint() const
{
    const auto area = openArea().withTrimmedTop (roomTop).withTrimmedBottom (roomBottom);
    const float half = backHalfWidth (settings.size);
    if (settings.space == Space::plate)
        return { area.getCentreX() + half * 0.86f, area.getY() + area.getHeight() * 0.45f - half * 0.38f * 1.05f };
    return { area.getCentreX() + half, area.getY() + area.getHeight() * 0.42f - half * 0.47f };
}

juce::Point<float> Visualizer::listenerPoint() const { return { soundPoint().x + backHalfWidth (settings.size) * 0.62f, listenerY (settings.distance) }; }

juce::Point<float> Visualizer::ringCentre() const
{
    // Round your sound in a room; on the floor under where the plate is struck.
    if (settings.space == Space::plate)
    {
        const auto area = openArea().withTrimmedTop (roomTop).withTrimmedBottom (roomBottom).reduced (roomSide, 0.0f);
        return { area.getCentreX() - backHalfWidth (settings.size) * 0.05f, area.getBottom() - area.getHeight() * 0.09f };
    }
    return soundPoint();
}

float Visualizer::ringAspect() const { return settings.space == Space::plate ? 0.16f : 0.3f; }

float Visualizer::shortestReach() const { return backHalfWidth (settings.size) * (settings.space == Space::plate ? 0.6f : 0.85f); }

float Visualizer::longestReach() const
{
    // To the floor's right edge, clear of it by a handle.
    const auto area = openArea().reduced (roomSide, 0.0f);
    return std::max (shortestReach() + 40.0f, area.getRight() - 2.0f * handleRadius - ringCentre().x);
}

float Visualizer::ringReach (double decaySeconds) const
{
    const float shortest = shortestReach();
    return shortest + (longestReach() - shortest) * static_cast<float> (decayShare (decaySeconds));
}

juce::Point<float> Visualizer::roomDecayPoint() const { return ringCentre().translated (ringReach (settings.decaySeconds), 0.0f); }

void Visualizer::paintEchoRings (juce::Graphics& g)
{
    // Rings spread across the floor, evenly out to the outer one, fading as they go: the longer Decay, the farther.
    const auto tint = accent();
    const auto centre = ringCentre();
    const float reach = ringReach (settings.decaySeconds), aspect = ringAspect();
    for (int k = 1; k <= echoRingCount; ++k)
    {
        const float share = static_cast<float> (k) / static_cast<float> (echoRingCount);
        const float r = reach * share;
        g.setColour (tint.withAlpha (0.5f - 0.32f * share));
        g.drawEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r * aspect).withCentre (centre), k == echoRingCount ? 1.4f : 1.0f);
    }
    // Each hit sends a ring outward from Pre-delay on, reaching the outer ring as its Decay ends, fading as it goes.
    const double pre = preDelaySeconds(), decaySeconds = std::max (0.05, shownDecay());
    for (const double age : hitAges)
    {
        const double travelled = (age - pre) / decaySeconds;
        if (travelled <= 0.0 || travelled >= 1.0)
            continue;
        const auto r = reach * static_cast<float> (travelled);
        const auto fade = static_cast<float> (std::pow (1.0 - travelled, 1.5));
        g.setColour (tint.interpolatedWith (colour::text1, 0.35f).withAlpha (0.75f * fade));
        g.drawEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r * aspect).withCentre (centre), 1.0f + 1.2f * fade);
    }
    if (! roomDecayHandle.isVisible())
        return;
    const auto handle = roomDecayPoint();
    g.setColour (tint);
    g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
    g.drawText (leftArrow, juce::Rectangle<float> (handle.x - 30.0f, handle.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
    g.drawText (rightArrow, juce::Rectangle<float> (handle.x + 14.0f, handle.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
}

juce::Point<float> Visualizer::onsetPoint() const
{
    const double at = kneeSecondsAt (settings.character);
    const float level = static_cast<float> (share60 (tailDb (at, shownDecay() * settings.lowDecay)));
    const double norm = tone.getNormalisableRange().convertTo0to1 (static_cast<float> (tone.convertFrom0to1 (tone.getValue())));
    return { tailX (preDelaySeconds() + at), plotArea().getCentreY() - tailHeight (norm) * level };
}

juce::Point<float> Visualizer::swirlCentre() const
{
    // A third of the way into the haze, lifted into its mound.
    const double t = preDelaySeconds() + shownDecay() * 0.3;
    const auto scale = static_cast<float> (plugkit::ui::FieldFloor::scaleOf (floor.depthOf (t)));
    return fieldPoint (t, 0.0).translated (0.0f, -40.0f * scale);
}

float Visualizer::swirlHalfWidth (double share) const
{
    const double t = preDelaySeconds() + shownDecay() * 0.3;
    const float floorHalf = std::max (40.0f, fieldPoint (t, 1.0).x - fieldPoint (t, 0.0).x);
    return floorHalf * (swirlLow + (swirlHigh - swirlLow) * static_cast<float> (std::clamp (share, 0.0, 1.0)));
}

juce::Point<float> Visualizer::swirlPoint() const { return swirlCentre().translated (swirlHalfWidth (settings.character), 0.0f); }

juce::String Visualizer::characterReadout() const
{
    return "Character" + middleDot + readoutText (ids::characterId, settings.character * parameters::percent);
}

juce::Point<float> Visualizer::widthArrow (bool right) const { return floor.widthArrow (right); }

juce::Rectangle<float> Visualizer::frequencyArea() const { return plotArea(); }

double Visualizer::postMagnitude (double hz) const
{
    // Low Cut's one-pole high-pass and Tone's one-pole low-pass, as the engine runs them.
    const double low = (hz / settings.lowCutHz) / std::sqrt (1.0 + (hz / settings.lowCutHz) * (hz / settings.lowCutHz));
    const double high = 1.0 / std::sqrt (1.0 + (hz / settings.toneHz) * (hz / settings.toneHz));
    return (settings.lowCutHz > 0.0 ? low : 1.0) * high;
}

double Visualizer::decaySecondsAt (double hz) const
{
    // A held tail (Freeze, Infinite) rings the same everywhere: drawn at the scale's top.
    if (settings.freeze || std::isinf (settings.decaySeconds))
        return 50.0;
    return plugkit::ui::DecayResponse::tankDecaySeconds (hz, settings.decaySeconds, settings.lowDecay, effectiveHighDecay (settings));
}

juce::Point<float> Visualizer::frequencyLowCutPoint() const { return frequencyArea().getTopLeft() + post.pointOn (settings.lowCutHz); }
juce::Point<float> Visualizer::frequencyTonePoint() const { return frequencyArea().getTopLeft() + post.pointOn (settings.toneHz); }
juce::Point<float> Visualizer::frequencyLowDecayPoint() const { return frequencyArea().getTopLeft() + decayCurve.pointOn (lowDecayHz); }
juce::Point<float> Visualizer::frequencyHighDecayPoint() const { return frequencyArea().getTopLeft() + decayCurve.pointOn (highDecayHz); }

void Visualizer::updateAnalyzer (double seconds)
{
    const bool shown = view() == View::frequency;
    const double sampleRate = plugkit::ui::sampleRateOrAssumed (processor);
    if (const auto capacity = static_cast<std::size_t> (processor.analysisCapacity()); tapSamples.size() != capacity)
        tapSamples = std::vector<float> (capacity);
    const std::pair<AnalysisTap, plugkit::ui::AnalyzerSpectrum*> taps[] = { { AnalysisTap::input, &inputSpectrum },
                                                                           { AnalysisTap::wet, &wetSpectrum } };
    for (auto [tap, spectrum] : taps)
    {
        if (! spectrum->isPrepared() || ! juce::exactlyEqual (spectrum->getSampleRate(), sampleRate)
            || spectrum->getResolution() != analyzer.resolution)
            spectrum->prepare (sampleRate, analyzer.resolution);
        // Always drained, so the taps hold only the newest samples when the view shows again; analysed only while it
        // shows, starting afresh each time it does.
        const int count = processor.readAnalysis (tap, tapSamples.data(), static_cast<int> (tapSamples.size()));
        spectrum->push (tapSamples.data(), count);
        if (shown && ! analyzerShown)
            spectrum->forgetShown();
        if (shown)
            spectrum->update (seconds, analyzer.speed);
    }
    analyzerShown = shown;
}

void Visualizer::paintFrequency (juce::Graphics& g)
{
    // The post EQ in the view's amber under the decay curve in the Lows' blue (band-01).
    const auto area = frequencyArea();
    juce::Graphics::ScopedSaveState state (g);
    g.setOrigin (area.getTopLeft().roundToInt());
    // The Analyzer behind the curves, as eq1 draws it: the wet signal filled, the input a faint line, Peak Hold over
    // the wet one.
    const plugkit::ui::display::DisplayGeometry geometry { .width = juce::roundToInt (area.getWidth()),
                                                           .height = juce::roundToInt (area.getHeight()),
                                                           .lowestFrequency = plugkit::ui::LoopFilterResponse::lowestHz,
                                                           .highestFrequency = plugkit::ui::LoopFilterResponse::highestHz };
    plugkit::ui::display::paintAnalyzer (g, geometry, { .settings = analyzer, .preEq = inputSpectrum, .postEq = wetSpectrum,
                                                        .held = analyzer.peakHold ? &wetSpectrum : nullptr });
    post.paint (g, staple::tokens::colour::curveMain);
    decayCurve.paint (g, staple::tokens::band[0]);
}

juce::String Visualizer::preDelayReadout() const
{
    return "Pre-delay" + middleDot
           + (settings.preDelaySync ? valueText::noteValue (settings.preDelayNote) : valueText::time (settings.preDelayMs));
}

juce::String Visualizer::toneReadout() const
{
    return "Tone" + middleDot + readoutText (ids::toneId, settings.toneHz);
}

juce::String Visualizer::decayReadout() const { return "Decay" + middleDot + reverb1::decayReadout (settings.decaySeconds); }

juce::String Visualizer::lowDecayReadout() const { return "Low Decay" + middleDot + readoutText (ids::lowDecayId, settings.lowDecay); }

juce::String Visualizer::highDecayReadout() const { return "High Decay" + middleDot + readoutText (ids::highDecayId, settings.highDecay); }

juce::String Visualizer::sizeReadout() const { return "Size" + middleDot + readoutText (ids::sizeId, settings.size * parameters::percent); }

juce::String Visualizer::distanceReadout() const
{
    return "Distance" + middleDot + readoutText (ids::distanceId, settings.distance * parameters::percent);
}

juce::String Visualizer::widthReadout() const { return "Width" + middleDot + readoutText (ids::widthId, settings.width * parameters::percent); }

juce::String Visualizer::gateReadout() const
{
    return (settings.gateAuto ? "Auto Gate closes" : "Gate closes") + middleDot + "hold " + valueText::time (settings.gateHoldMs);
}

// Auto Gate's release follows Gate Hold, as the Engine's does.
double Visualizer::gateReleaseSeconds() const
{
    return (settings.gateAuto ? plugkit::dynamics::autoGateReleaseMs (settings.gateHoldMs) : settings.gateReleaseMs) / 1000.0;
}

float Visualizer::hazeDim() const
{
    float dim = 1.0f;
    // Duck pulls the tail down while the key plays.
    dim *= 1.0f - 0.7f * static_cast<float> (settings.duck * share60 (keyLevelDb));
    // A closed Gate: the key under Gate Threshold. Auto's threshold follows the key, so it shows none.
    if (settings.gateOn && ! settings.gateAuto && ! settings.freeze && keyLevelDb < settings.gateThresholdDb)
        dim *= 0.35f;
    return dim;
}

// ---- Painting ---------------------------------------------------------------------------------------------------

void Visualizer::paintView (juce::Graphics& g)
{
    switch (view())
    {
        case View::tail: paintTail (g); break;
        case View::room:
            if (settings.space == Space::plate)
                paintPlate (g);
            else
                paintRoom (g);
            break;
        case View::field: paintField (g); break;
        case View::frequency: paintFrequency (g); break;
    }
}

void Visualizer::paintOverFades (juce::Graphics& g)
{
    // The channels' letters at the Tail's left edge, crisp over its fade: hints, shown while someone looks at the view.
    if (view() == View::tail)
    {
        const float centreY = plotArea().getCentreY();
        g.setColour (colour::text3.withMultipliedAlpha (hintAlpha()));
        g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
    g.drawText ("L", juce::Rectangle<float> (4.0f, centreY - 26.0f, marginLeft - 8.0f, 18.0f), juce::Justification::centred, false);
    g.drawText ("R", juce::Rectangle<float> (4.0f, centreY + 8.0f, marginLeft - 8.0f, 18.0f), juce::Justification::centred, false);
    }
}

void Visualizer::paintSparks (juce::Graphics& g, juce::Rectangle<float> over, float scale)
{
    // Shimmer: sparks rising off the tail, more of them with more Shimmer, each climbing and fading on its own clock.
    if (settings.shimmer <= 0.0)
        return;
    const int count = static_cast<int> (10.0 + 70.0 * settings.shimmer);
    const float rise = over.getHeight();
    for (int i = 0; i < count; ++i)
    {
        const double speed = 0.12 + 0.2 * scatter (i, 31);
        const auto age = static_cast<float> (std::fmod (sparkPhase * speed + scatter (i, 32), 1.0));
        const float x = over.getX() + over.getWidth() * scatter (i, 33) + std::sin (age * 6.0f + static_cast<float> (i)) * 4.0f;
        const float y = over.getBottom() - rise * age;
        const float r = (1.0f + 1.6f * scatter (i, 34)) * scale;
        g.setColour (colour::text1.withAlpha ((1.0f - age) * 0.9f * hazeDim()));
        g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre ({ x, y }));
    }
}

void Visualizer::paintTail (juce::Graphics& g)
{
    const auto plot = plotArea();
    const float centreY = plot.getCentreY();
    const auto tint = accent();
    const double pre = preDelaySeconds();
    const double decaySeconds = shownDecay();
    const double ringing = settings.freeze ? 1.0 : share60 (tailLevelDb);

    // The time grid: a line each step, labelled under the plot, "your input" at 0.
    const double step = shownSpan <= 1.0 ? 0.25 : shownSpan <= 2.0 ? 0.5 : shownSpan <= 5.0 ? 1.0 : shownSpan <= 10.0 ? 2.0 : 5.0;
    g.setFont (staple::font (size::fs2));
    for (double t = step; t < shownSpan * 0.999; t += step)
    {
        const float x = tailX (t);
        g.setColour (colour::gridMinor.withMultipliedAlpha (2.0f));
        g.fillRect (juce::Rectangle<float> (x, plot.getY(), 1.0f, plot.getHeight()));
        if (x + 40.0f < plot.getRight() + marginRight)
        {
            g.setColour (colour::text3);
            g.drawText (plugkit::ui::FieldFloor::timeText (t), juce::Rectangle<float> (x - 30.0f, plot.getBottom() + 4.0f, 60.0f, 16.0f), juce::Justification::centred, false);
        }
    }
    // "your input" only explains: a hint, shown while someone looks at the view.
    g.setColour (colour::text3.withMultipliedAlpha (hintAlpha()));
    g.drawText ("your input", juce::Rectangle<float> (plot.getX() + 4.0f, plot.getBottom() + 4.0f, 100.0f, 16.0f), juce::Justification::centredLeft, false);

    // The input and the key, binned across the span: each bin the loudest reading of its age.
    constexpr int binCount = 180;
    std::array<double, binCount> input {}, key {};
    history.bin (shownSpan, input, key);
    const auto binX = [&] (int bin) { return plot.getX() + plot.getWidth() * static_cast<float> (bin) / static_cast<float> (binCount - 1); };
    // Duck: plugkit's Duck band along the top and bottom edges, deeper where the key plays.
    if (settings.duck > 0.0)
        plugkit::ui::DuckBand::paint (g, plot, plugkit::ui::DuckBand::amounts (key), settings.duck);

    // The centre line and the channels' letters.
    g.setColour (colour::line2);
    g.fillRect (juce::Rectangle<float> (plot.getX(), centreY - 0.5f, plot.getWidth(), 1.0f));
    g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
    g.setColour (colour::text3);

    // The tail: two bands from Pre-delay on, each mirrored about the centre line and grained, falling in dB to -60 at
    // its own time: the lows (Decay times Low Decay), warm, and the highs (Decay times High Decay), paler, inside them.
    const double norm = tone.getNormalisableRange().convertTo0to1 (static_cast<float> (settings.toneHz > 0.0 ? settings.toneHz : parameterRanges::toneHz.high));
    const float height = tailHeight (norm);
    const float start = tailX (pre);
    const auto band = [&] (double rt60, float scale, int salt) {
        juce::Path path;
        path.startNewSubPath (start, centreY);
        std::vector<juce::Point<float>> tops;
        for (float x = start; x <= plot.getRight(); x += 1.0f)
        {
            const double t = timeAtX (x) - pre;
            // A fine grain: a slow swell and a finer shimmer on it, smooth at every pixel.
            const float swell = smoothScatter (x, 11.0f, salt), fine = smoothScatter (x, 3.0f, salt + 7);
            const float grain = settings.freeze ? 0.93f + 0.05f * swell + 0.02f * fine : 0.84f + 0.11f * swell + 0.05f * fine;
            const float h = height * scale * static_cast<float> (share60 (tailDb (t, rt60))) * grain;
            tops.push_back ({ x, h });
            path.lineTo (x, centreY - h);
        }
        for (auto it = tops.rbegin(); it != tops.rend(); ++it)
            path.lineTo (it->x, centreY + it->y);
        path.closeSubPath();
        return path;
    };
    // A band's fill: from its colour at the start to its colour where its Decay ends, and, where it runs on to the end
    // of the span (a long Decay, or Freeze), fading out over the last stretch into the window instead of a cut edge.
    const auto bandFill = [&] (juce::Colour from, juce::Colour to, float end)
    {
        end = std::max (start + 1.0f, end);
        const float right = std::max (start + 2.0f, plot.getRight()), fadeFrom = std::max (start + 1.0f, right - inputFadeOut);
        const auto at = [&] (float x) { return from.interpolatedWith (to, std::clamp ((x - start) / (end - start), 0.0f, 1.0f)); };
        juce::ColourGradient fill (from, start, centreY, at (right).withAlpha (0.0f), right, centreY, false);
        if (end < fadeFrom)
            fill.addColour ((end - start) / (right - start), to);
        fill.addColour ((fadeFrom - start) / (right - start), at (fadeFrom));
        return fill;
    };
    // Lighter while Freeze holds, where the tail fills the whole span: the labels and handles stay clear over it.
    const float alpha = static_cast<float> (0.5 + 0.35 * ringing) * (settings.freeze ? 0.72f : 1.0f);
    const auto lowsEnd = tailX (pre + decaySeconds * settings.lowDecay);
    {
        const auto warm = settings.freeze ? colour::freeze : colour::curveMain;
        const auto deep = settings.freeze ? colour::freeze.withMultipliedAlpha (0.45f) : colour::curveMainDeep;
        g.setGradientFill (bandFill (warm.withMultipliedAlpha (0.8f * alpha), deep.withMultipliedAlpha (0.75f * alpha), lowsEnd));
        g.fillPath (band (decaySeconds * settings.lowDecay, 1.0f, 1));
    }
    {
        const auto pale = (settings.freeze ? colour::freeze : colour::curveMain).interpolatedWith (colour::text1, 0.6f);
        g.setGradientFill (bandFill (pale.withAlpha (0.7f * alpha), pale.withAlpha (0.12f * alpha), tailX (pre + decaySeconds * effectiveHighDecay (settings))));
        g.fillPath (band (decaySeconds * effectiveHighDecay (settings), highsScale, 2));
    }

    // The input, faint grey, travelling along the span from the left edge: mirrored about the centre line. Its
    // oldest end fades out into the window, never a cut, as the view's edges do (eq1's faded borders).
    {
        std::array<double, binCount> envelope {};
        plugkit::ui::InputHistory::envelope (input, envelope);
        juce::Path picture, upper, lower;
        picture.startNewSubPath (binX (0), centreY);
        for (int b = 0; b < binCount; ++b)
        {
            const float x = binX (b), y = static_cast<float> (envelope[static_cast<std::size_t> (b)]) * tallestTail() * 0.8f;
            picture.lineTo (x, centreY - y);
            if (b == 0) { upper.startNewSubPath (x, centreY - y); lower.startNewSubPath (x, centreY + y); }
            else        { upper.lineTo (x, centreY - y);          lower.lineTo (x, centreY + y); }
        }
        for (int b = binCount - 1; b >= 0; --b)
            picture.lineTo (binX (b), centreY + static_cast<float> (envelope[static_cast<std::size_t> (b)]) * tallestTail() * 0.8f);
        picture.closeSubPath();
        const float fadeTo = binX (binCount - 1), fadeFrom = fadeTo - inputFadeOut;
        const auto faded = [&] (float alpha)
        {
            return juce::ColourGradient (colour::text1.withAlpha (alpha), fadeFrom, centreY,
                                         colour::text1.withAlpha (0.0f), fadeTo, centreY, false);
        };
        g.setGradientFill (faded (0.10f));
        g.fillPath (picture);
        g.setGradientFill (faded (0.18f));
        g.strokePath (upper, juce::PathStrokeType (1.0f));
        g.strokePath (lower, juce::PathStrokeType (1.0f));
    }

    // The early reflections: thin ticks after Pre-delay, as tall as they are loud, nearer for less Distance.
    {
        const auto placed = plugkit::placedReflections (voicing (settings.space).reflections, settings.size);
        const float early = static_cast<float> (1.0 - 0.7 * settings.distance);
        g.setColour (tint.withAlpha (0.85f));
        for (const auto& r : placed)
        {
            const float x = tailX (pre + r.seconds), h = height * early * static_cast<float> (r.gain);
            g.fillRect (juce::Rectangle<float> (x - 0.75f, centreY - h, 1.5f, 2.0f * h));
        }
    }

    // Labels on the bands: HIGHS inside, LOWS on the warm band near its end; none on a tail the Gate cuts short. While
    // the bands' handles show, each label stands right of its band's handle, and its readout's pill takes its place
    // while the handle is lit.
    if (lowDecayHandle.isVisible())
    {
        const auto font = staple::capsLabelFont();
        for (const auto* handle : { &lowDecayHandle, &highDecayHandle })
        {
            const bool lows = handle == &lowDecayHandle;
            const auto at = lows ? lowDecayPoint() : highDecayPoint();
            paintHandle (g, *handle);
            if (handle->isLit())
                paintPill (g, at, lows ? lowDecayReadout() : highDecayReadout(), true);
            else
            {
                g.setColour (tint);
                g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
                g.drawText (leftArrow, juce::Rectangle<float> (at.x - 30.0f, at.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
                g.drawText (rightArrow, juce::Rectangle<float> (at.x + 14.0f, at.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
                // Past its right arrow, or before its left one where the band runs to the view's right edge.
                const bool before = at.x + 34.0f + 50.0f > plot.getRight();
                drawLegible (g, lows ? "LOWS" : "HIGHS", juce::Rectangle<float> (before ? at.x - 114.0f : at.x + 34.0f, at.y - 8.0f, 80.0f, 16.0f),
                             before ? juce::Justification::centredRight : juce::Justification::centredLeft, font, colour::text1);
            }
        }
    }
    else if (! gateClosesAt() || settings.freeze)
    {
        const auto font = staple::capsLabelFont();
        const float highsX = tailX (pre + decaySeconds * effectiveHighDecay (settings) * 0.55);
        drawLegible (g, "HIGHS", juce::Rectangle<float> (highsX - 40.0f, centreY - tallestTail() * 0.42f - 8.0f, 80.0f, 16.0f),
                     juce::Justification::centred, font, colour::text1);
        const float lowsX = std::min (tailX (pre + decaySeconds * settings.lowDecay * 0.7), plot.getRight() - 50.0f);
        drawLegible (g, "LOWS", juce::Rectangle<float> (lowsX - 40.0f, centreY + tallestTail() * 0.3f - 8.0f, 80.0f, 16.0f),
                     juce::Justification::centred, font, colour::text1);
    }

    paintSparks (g, juce::Rectangle<float> (start, plot.getY() + 20.0f, std::max (1.0f, lowsEnd - start) * 0.6f, centreY - plot.getY() - 30.0f), 1.0f);

    // Character: the onset knee on the tail's top edge, a thin line down to the centre line, arrows either side.
    if (onsetHandle.isVisible())
    {
        const auto knee = onsetPoint();
        // The build-up traced along the tail's top edge, from its start to the knee.
        {
            juce::Path rise;
            const double lows = decaySeconds * settings.lowDecay;
            for (float x = start; x <= knee.x; x += 1.0f)
            {
                const auto y = centreY - height * static_cast<float> (share60 (tailDb (timeAtX (x) - pre, lows)));
                if (x == start)
                    rise.startNewSubPath (x, centreY);
                rise.lineTo (x, y);
            }
            g.setColour (tint.interpolatedWith (colour::text1, 0.4f).withAlpha (0.9f));
            g.strokePath (rise, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (tint.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (knee.x - 0.5f, knee.y + handleRadius, 1.0f, std::max (0.0f, centreY - knee.y - handleRadius)));
        g.setColour (tint);
        g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
        g.drawText (leftArrow, juce::Rectangle<float> (knee.x - 30.0f, knee.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        g.drawText (rightArrow, juce::Rectangle<float> (knee.x + 14.0f, knee.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        paintHandle (g, onsetHandle);
        paintPill (g, knee, characterReadout(), onsetHandle.isLit());
    }

    // The Gate: a red line where it closes, Gate Hold after the key falls, with its readout.
    std::optional<float> gateX;
    if (const auto closes = gateClosesAt())
    {
        gateX = tailX (*closes);
        const float dashes[] { 4.0f, 4.0f };
        g.setColour (colour::dynRange.withAlpha (0.85f));
        g.drawDashedLine (juce::Line<float> (*gateX, plot.getY(), *gateX, plot.getBottom()), dashes, 2, 1.2f);
        const auto text = gateReadout();
        const float w = static_cast<float> (staple::textWidth (staple::font (size::fs3, staple::Weight::semiBold), text)) + pillPadding;
        const auto pill = juce::Rectangle<float> (*gateX + 16.0f, plot.getY() + 12.0f - pillHeight / 2.0f, w, pillHeight);
        g.setColour (colour::menu);
        g.fillRoundedRectangle (pill, pill.getHeight() / 2.0f);
        g.setColour (colour::dynRange);
        g.drawRoundedRectangle (pill.reduced (0.5f), pill.getHeight() / 2.0f, 1.0f);
        g.setFont (staple::font (size::fs3, staple::Weight::semiBold));
        g.drawText (text, pill, juce::Justification::centred, false);
    }

    // Pre-delay: the edge's handle at its top, a dotted line down from it and arrows either side.
    {
        const auto handle = preDelayPoint();
        const float dots[] { 2.0f, 3.0f };
        g.setColour (tint.withAlpha (0.6f));
        g.drawDashedLine (juce::Line<float> (handle.x, handle.y + handleRadius, handle.x, plot.getBottom()), dots, 2, 1.0f);
        g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
        g.drawText (leftArrow, juce::Rectangle<float> (handle.x - 30.0f, handle.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        g.drawText (rightArrow, juce::Rectangle<float> (handle.x + 14.0f, handle.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        paintHandle (g, preDelayHandle);
        paintPill (g, { handle.x + 18.0f, handle.y }, preDelayReadout(), preDelayHandle.isLit());
    }
    // Tone: a ring on the top of the tail, with its arrow over it; its pill past the gate while the Gate is on.
    {
        const auto handle = tonePoint();
        paintRing (g, handle, toneHandle.isLit(), false);
        g.setColour (tint);
        g.setFont (staple::font (size::fs3, staple::Weight::semiBold));
        g.drawText (upDownArrow, juce::Rectangle<float> (handle.x - 8.0f, handle.y - 34.0f, 16.0f, 18.0f), juce::Justification::centred, false);
        if (gateX)
        {
            const juce::Point<float> anchor { std::max (handle.x, *gateX) + 80.0f, handle.y + 52.0f };
            g.setColour (tint.withAlpha (0.6f));
            g.drawLine (juce::Line<float> (handle, anchor.translated (18.0f, 0.0f)), 1.0f);
            paintPill (g, anchor, toneReadout(), toneHandle.isLit());
        }
        else
        {
            // Right of its arrow, on the Pre-delay pill's row and clear of it.
            const auto preDelay = preDelayPoint();
            const float preDelayEnd = preDelay.x + 18.0f + pillGap
                                      + static_cast<float> (staple::textWidth (staple::font (size::fs3, staple::Weight::semiBold), preDelayReadout())) + pillPadding;
            paintPill (g, { std::max (handle.x + 10.0f - pillGap, preDelayEnd + 12.0f - pillGap), preDelay.y }, toneReadout(), toneHandle.isLit());
        }
    }
    // Decay: the tail's end on the centre line, arrows either side, its pill above and -60 dB under it.
    if (decayHandle.isVisible())
    {
        const auto handle = decayPoint();
        paintHandle (g, decayHandle);
        g.setColour (tint);
        g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
        g.drawText (leftArrow, juce::Rectangle<float> (handle.x - 38.0f, handle.y - 36.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        g.drawText (rightArrow, juce::Rectangle<float> (handle.x + 22.0f, handle.y - 36.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        const auto text = decayReadout();
        const float w = static_cast<float> (staple::textWidth (staple::font (size::fs3, staple::Weight::semiBold), text)) + pillPadding;
        paintPill (g, { handle.x - w / 2.0f - pillGap, handle.y - 64.0f }, text, decayHandle.isLit());
        if (! settings.freeze && ! std::isinf (settings.decaySeconds))
        {
            drawLegible (g, valueText::signedDb (-60.0, { .decimals = 0 }), juce::Rectangle<float> (handle.x + 16.0f, handle.y + 10.0f, 60.0f, 16.0f),
                         juce::Justification::centredLeft, staple::font (size::fs2), colour::text2);
        }
    }
}

void Visualizer::paintRoom (juce::Graphics& g)
{
    const auto tint = accent();
    const auto area = openArea().withTrimmedTop (roomTop).withTrimmedBottom (roomBottom).reduced (roomSide, 0.0f);
    const float half = backHalfWidth (settings.size), halfHeight = std::min (half * 0.47f, area.getHeight() * 0.36f);
    const juce::Point<float> centre { area.getCentreX(), area.getY() + area.getHeight() * 0.42f };
    const auto back = juce::Rectangle<float> (2.0f * half, 2.0f * halfHeight).withCentre (centre);
    // The room's corners at a depth: 0 on the back wall, 1 at the view's edges.
    const juce::Point<float> viewTL { area.getX(), area.getY() + 4.0f }, viewTR { area.getRight(), area.getY() + 4.0f },
        viewBL { area.getX(), area.getBottom() }, viewBR { area.getRight(), area.getBottom() };
    const auto corner = [&] (float depth, bool right, bool top) {
        const auto from = top ? (right ? back.getTopRight() : back.getTopLeft()) : (right ? back.getBottomRight() : back.getBottomLeft());
        const auto to = top ? (right ? viewTR : viewTL) : (right ? viewBR : viewBL);
        return lerp (from, to, depth);
    };
    const double ringing = settings.freeze ? 1.0 : share60 (tailLevelDb);
    const float dim = hazeDim();

    // The haze filling the room: a glow from the back, and the tail's dust, more of it the longer the Space rings. The
    // glow runs out to the view's own edges, where the fades dissolve it into the window: never a cut-off box.
    {
        // Brighter as the tail rings, dying away with it.
        g.setGradientFill (juce::ColourGradient (tint.withAlpha (static_cast<float> (0.05 + 0.2 * ringing) * dim), centre.x, centre.y + halfHeight * 0.4f, tint.withAlpha (0.0f),
                                                 centre.x + half * 2.2f, centre.y, true));
        g.fillRect (getLocalBounds().toFloat());
        const double decayShare = std::isinf (settings.decaySeconds) ? 1.0 : std::clamp (std::log2 (settings.decaySeconds / 0.2) / std::log2 (100.0), 0.0, 1.0);
        const int count = static_cast<int> (80.0 + 260.0 * decayShare);
        for (int i = 0; i < count; ++i)
        {
            const float depth = scatter (i, 1) * scatter (i, 1);
            const float u = scatter (i, 2), v = scatter (i, 3);
            const auto top = lerp (corner (depth, false, true), corner (depth, true, true), u);
            const auto bottom = lerp (corner (depth, false, false), corner (depth, true, false), u);
            const auto at = lerp (top, bottom, 0.1f + 0.85f * v);
            const float r = 0.6f + 1.6f * scatter (i, 4) * (0.5f + depth);
            const float twinkle = 0.4f + 0.6f * scatter (i, 5);
            g.setColour ((i % 3 == 0 ? colour::text1 : tint).withAlpha (static_cast<float> (0.15 + 0.65 * ringing) * twinkle * dim));
            g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (at));
        }
    }

    // The room's edges: the back wall, its corners running out to the view's, and the floor's grid.
    g.setColour (tint.withAlpha (0.35f));
    g.drawRect (back, 1.0f);
    for (const bool right : { false, true })
        for (const bool top : { false, true })
            g.drawLine (juce::Line<float> (corner (0.0f, right, top), corner (1.0f, right, top)), 1.0f);
    g.setColour (tint.withAlpha (0.12f));
    for (int i = -6; i <= 6; ++i)
    {
        const float s = static_cast<float> (i) / 6.0f;
        g.drawLine (juce::Line<float> ({ centre.x + s * half, back.getBottom() }, { centre.x + s * area.getWidth() / 2.0f, area.getBottom() }), 1.0f);
    }
    for (int k = 1; k <= 5; ++k)
    {
        const float depth = std::pow (static_cast<float> (k) / 6.0f, 1.8f);
        g.drawLine (juce::Line<float> (corner (depth, false, false), corner (depth, true, false)), 1.0f);
    }

    paintEchoRings (g);

    // The early reflections: each a ray from your sound to a wall, the ceiling, the floor or the back, and on to you,
    // later ones farther out, louder ones brighter; nearer for less Distance.
    const auto sound = soundPoint();
    const auto listener = listenerPoint();
    const auto placed = plugkit::placedReflections (voicing (settings.space).reflections, settings.size);
    const double latest = placed.count > 0 ? placed.items[placed.count - 1].seconds : 1.0;
    const float early = static_cast<float> (1.0 - 0.6 * settings.distance);
    int index = 0;
    for (const auto& r : placed)
    {
        const float f = static_cast<float> (r.seconds / latest);
        const float depth = 0.12f + 0.55f * f;
        const bool right = r.side == plugkit::ReflectionSide::Right;
        juce::Point<float> wall;
        switch (index % 4)
        {
            case 0: wall = lerp (corner (depth, right, true), corner (depth, right, false), 0.25f + 0.5f * scatter (index, 11)); break;
            case 1: wall = lerp (corner (depth * 0.6f, false, true), corner (depth * 0.6f, true, true), right ? 0.55f + 0.3f * f : 0.45f - 0.3f * f); break;
            case 2: wall = lerp (corner (depth, false, false), corner (depth, true, false), right ? 0.6f + 0.3f * f : 0.4f - 0.3f * f); break;
            default: wall = { back.getX() + back.getWidth() * (right ? 0.65f + 0.3f * scatter (index, 12) : 0.05f + 0.3f * scatter (index, 12)),
                              back.getY() + back.getHeight() * (0.1f + 0.4f * scatter (index, 13)) };
        }
        const float a = (0.25f + 0.6f * static_cast<float> (r.gain)) * early * dim;
        g.setColour (tint.withAlpha (a));
        g.drawLine (juce::Line<float> (sound, wall), 1.0f + static_cast<float> (r.gain));
        g.drawLine (juce::Line<float> (wall, listener), 0.6f + static_cast<float> (r.gain));
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (wall));
        // A hit lights the ray as its reflection arrives, and it fades.
        if (const float lit = litAt (preDelaySeconds() + r.seconds) * early; lit > 0.01f)
        {
            const auto bright = tint.interpolatedWith (colour::text1, 0.55f);
            g.setColour (bright.withAlpha (0.85f * lit));
            g.drawLine (juce::Line<float> (sound, wall), 1.6f + static_cast<float> (r.gain));
            g.drawLine (juce::Line<float> (wall, listener), 1.0f + static_cast<float> (r.gain));
            g.fillEllipse (juce::Rectangle<float> (6.0f + 6.0f * lit, 6.0f + 6.0f * lit).withCentre (wall));
        }
        ++index;
    }

    paintSparks (g, juce::Rectangle<float> (sound.x - half * 0.8f, back.getY() - 10.0f, half * 1.6f, sound.y - back.getY() + 10.0f), 1.0f);

    // Your sound: a glowing dot, flashing with each hit and glowing with the input's level, and its label.
    {
        const float flash = sourceFlash();
        const float glow = 36.0f * (1.0f + 0.7f * flash);
        g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.55f + 0.4f * flash), sound.x, sound.y, tint.withAlpha (0.0f), sound.x + glow, sound.y, true));
        g.fillEllipse (juce::Rectangle<float> (2.0f * glow, 2.0f * glow).withCentre (sound));
        g.setColour (colour::text1);
        g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (sound));
        g.setColour (colour::text2.withMultipliedAlpha (hintAlpha()));
        g.setFont (staple::font (size::fs3));
        g.drawText ("your sound", juce::Rectangle<float> (sound.x - 60.0f, sound.y - 46.0f, 120.0f, 18.0f), juce::Justification::centred, false);
    }

    // The handles: the back corner (Size) and the listener (Distance).
    {
        const auto handle = sizePoint();
        g.setColour (tint);
        g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
        g.drawText (leftArrow, juce::Rectangle<float> (handle.x - 38.0f, handle.y - 34.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        g.drawText (rightArrow, juce::Rectangle<float> (handle.x + 22.0f, handle.y - 34.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        paintHandle (g, sizeHandle);
        paintPill (g, handle, sizeReadout(), sizeHandle.isLit());
    }
    {
        paintRing (g, listener, distanceHandle.isLit(), true);
        g.setColour (colour::text1);
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (listener));
        g.setColour (tint);
        g.setFont (staple::font (size::fs3, staple::Weight::semiBold));
        g.drawText (upDownArrow, juce::Rectangle<float> (listener.x + 12.0f, listener.y - 10.0f, 16.0f, 20.0f), juce::Justification::centred, false);
        paintPill (g, listener.translated (22.0f, 0.0f), distanceReadout(), distanceHandle.isLit());
    }
    if (roomDecayHandle.isVisible())
    {
        paintHandle (g, roomDecayHandle);
        paintPill (g, roomDecayPoint(), decayReadout(), roomDecayHandle.isLit());
    }
}

void Visualizer::paintPlate (juce::Graphics& g)
{
    const auto tint = accent();
    const auto area = openArea().withTrimmedTop (roomTop).withTrimmedBottom (roomBottom).reduced (roomSide, 0.0f);
    const float half = backHalfWidth (settings.size), halfHeight = half * 0.38f;
    const juce::Point<float> centre { area.getCentreX(), area.getY() + area.getHeight() * 0.45f };
    const juce::Point<float> tl { centre.x - half * 0.86f, centre.y - halfHeight * 0.95f }, tr = sizePoint(),
        br { centre.x + half * 0.98f, centre.y + halfHeight * 0.95f }, bl { centre.x - half, centre.y + halfHeight * 1.05f };
    const double ringing = settings.freeze ? 1.0 : share60 (tailLevelDb);
    const float dim = hazeDim();

    // A faint floor under it.
    g.setColour (tint.withAlpha (0.08f));
    for (int i = -6; i <= 6; ++i)
    {
        const float s = static_cast<float> (i) / 6.0f;
        g.drawLine (juce::Line<float> ({ centre.x + s * half, area.getBottom() - area.getHeight() * 0.18f }, { centre.x + s * area.getWidth() / 2.0f, area.getBottom() }), 1.0f);
    }
    g.drawLine (juce::Line<float> ({ area.getX(), area.getBottom() - area.getHeight() * 0.18f }, { area.getRight(), area.getBottom() - area.getHeight() * 0.18f }), 1.0f);
    paintEchoRings (g);

    // The sheet, hung by two wires from its top corners.
    juce::Path sheet;
    sheet.startNewSubPath (tl);
    sheet.lineTo (tr);
    sheet.lineTo (br);
    sheet.lineTo (bl);
    sheet.closeSubPath();
    g.setColour (colour::text3.withAlpha (0.5f));
    g.drawLine (juce::Line<float> (tl, { tl.x, area.getY() - roomTop }), 1.0f);
    g.drawLine (juce::Line<float> (tr, { tr.x, area.getY() - roomTop }), 1.0f);
    g.setColour (colour::fill1);
    g.fillPath (sheet);

    // The ripples, spreading from where the sound strikes it, more of them the longer it rings.
    const juce::Point<float> strike { centre.x - half * 0.05f, centre.y - halfHeight * 0.25f };
    {
        const juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (sheet);
        const double decayShare = std::isinf (settings.decaySeconds) ? 1.0 : std::clamp (std::log2 (settings.decaySeconds / 0.2) / std::log2 (100.0), 0.0, 1.0);
        const int rings = static_cast<int> (5.0 + 9.0 * decayShare);
        const auto drift = static_cast<float> (std::fmod (sparkPhase * 0.6, 1.0));
        for (int k = 0; k < rings; ++k)
        {
            const float rx = half * 0.09f * (static_cast<float> (k) + 1.0f + drift);
            const float fade = 1.0f - static_cast<float> (k) / static_cast<float> (rings);
            g.setColour (tint.withAlpha ((0.2f + 0.6f * fade) * static_cast<float> (0.35 + 0.65 * ringing) * dim));
            g.drawEllipse (juce::Rectangle<float> (2.0f * rx, rx * 0.9f).withCentre (strike), 1.4f);
        }
        for (int i = 0; i < 140; ++i)
        {
            const auto at = lerp (lerp (tl, tr, scatter (i, 21)), lerp (bl, br, scatter (i, 21)), scatter (i, 22));
            g.setColour (tint.withAlpha (0.4f * scatter (i, 23) * static_cast<float> (0.3 + 0.7 * ringing) * dim));
            g.fillEllipse (juce::Rectangle<float> (2.0f, 2.0f).withCentre (at));
        }
    }
    g.setColour (tint.withAlpha (0.45f));
    g.strokePath (sheet, juce::PathStrokeType (1.2f));

    paintSparks (g, juce::Rectangle<float> (strike.x - half * 0.5f, tl.y - 30.0f, half, strike.y - tl.y + 30.0f), 1.0f);

    // Your sound on the sheet, and the listener under it, the plate's sound reaching them from where it is struck.
    const auto sound = soundPoint();
    const auto listener = listenerPoint();
    g.setColour (tint.withAlpha (0.8f));
    g.drawLine (juce::Line<float> (sound, strike), 1.2f);
    g.drawLine (juce::Line<float> (strike, listener), 1.2f);
    {
        const float flash = sourceFlash();
        const float glow = 36.0f * (1.0f + 0.7f * flash);
        g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.55f + 0.4f * flash), sound.x, sound.y, tint.withAlpha (0.0f), sound.x + glow, sound.y, true));
        g.fillEllipse (juce::Rectangle<float> (2.0f * glow, 2.0f * glow).withCentre (sound));
    }
    g.setColour (colour::text1);
    g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (sound));
    g.setColour (colour::text2.withMultipliedAlpha (hintAlpha()));
    g.setFont (staple::font (size::fs3));
    g.drawText ("your sound", juce::Rectangle<float> (sound.x - 150.0f, sound.y - 9.0f, 128.0f, 18.0f), juce::Justification::centredRight, false);

    {
        const auto handle = sizePoint();
        g.setColour (tint);
        g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
        g.drawText (leftArrow, juce::Rectangle<float> (handle.x - 38.0f, handle.y - 34.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        g.drawText (rightArrow, juce::Rectangle<float> (handle.x + 22.0f, handle.y - 34.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        paintHandle (g, sizeHandle);
        paintPill (g, handle, sizeReadout(), sizeHandle.isLit());
    }
    paintRing (g, listener, distanceHandle.isLit(), true);
    g.setColour (colour::text1);
    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (listener));
    g.setColour (tint);
    g.setFont (staple::font (size::fs3, staple::Weight::semiBold));
    g.drawText (upDownArrow, juce::Rectangle<float> (listener.x + 12.0f, listener.y - 10.0f, 16.0f, 20.0f), juce::Justification::centred, false);
    paintPill (g, listener.translated (22.0f, 0.0f), distanceReadout(), distanceHandle.isLit());
    if (roomDecayHandle.isVisible())
    {
        paintHandle (g, roomDecayHandle);
        paintPill (g, roomDecayPoint(), decayReadout(), roomDecayHandle.isLit());
    }
}

void Visualizer::paintField (juce::Graphics& g)
{
    const auto tint = accent();
    const double pre = preDelaySeconds();
    const double decaySeconds = shownDecay();
    const double ringing = settings.freeze ? 1.0 : share60 (tailLevelDb);
    const float dim = hazeDim();
    floor.paintGrid (g);

    // Depth marks in ms and s, nearest first.
    std::vector<plugkit::ui::FieldFloor::Mark> marks;
    for (const double t : { 0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 })
        if (t <= shownSpan)
            marks.push_back ({ floor.depthOf (t), plugkit::ui::FieldFloor::timeText (t) });
    floor.paintDepthMarks (g, marks, decayPoint().y);

    floor.paintInput (g, history.shownInputDb(), hintAlpha());
    // The floor labels "your input" under its dot itself.
    const auto front = floor.inputPoint();

    // Each grain of the haze and the reflections: a round dot, anti-aliased at any scale, with a soft glow round the
    // larger ones (Pat's note of Dec 13: square pixels read as low resolution).
    const auto pixel = [&g] (juce::Point<float> at, float cell, juce::Colour c) {
        if (cell > 3.0f)
        {
            g.setColour (c.withMultipliedAlpha (0.18f));
            g.fillEllipse (juce::Rectangle<float> (cell * 2.2f, cell * 2.2f).withCentre (at));
        }
        g.setColour (c);
        g.fillEllipse (juce::Rectangle<float> (cell, cell).withCentre (at));
    };
    const auto heldColour = settings.freeze ? colour::freeze : colour::curveMain;
    const double swirlAmount = std::clamp (settings.character, 0.0, 1.0);

    // The tail's haze, farthest first: pixels spread wider as the tail widens and fewer as it fades, lifted into a mound.
    {
        constexpr int count = 2600;
        std::vector<int> order (count);
        for (int i = 0; i < count; ++i)
            order[static_cast<std::size_t> (i)] = i;
        const auto timeOf = [&] (int i) { return pre + decaySeconds * std::pow (static_cast<double> (scatter (i, 41)), 1.25); };
        std::sort (order.begin(), order.end(), [&] (int a, int b) { return timeOf (a) > timeOf (b); });
        for (const int i : order)
        {
            const double t = timeOf (i);
            const double level = share60 (tailDb (t - pre, decaySeconds));
            if (scatter (i, 42) > std::pow (level, 0.6))
                continue;
            const double grown = std::min (1.0, (t - pre) / std::max (0.05, decaySeconds * 0.3));
            // Character swirls the grains: each drifts on its own slow orbit, wider the more Character.
            const double orbit = sparkPhase * (0.25 + 0.5 * scatter (i, 47)) + 6.283 * scatter (i, 48);
            const double pan = (scatter (i, 43) * 2.0 - 1.0) * settings.width * (0.3 + 0.7 * grown) + swirlAmount * 0.14 * std::sin (orbit);
            const double scale = plugkit::ui::FieldFloor::scaleOf (floor.depthOf (t));
            if (scale < plugkit::ui::FieldFloor::faintestScale)
                continue;
            const auto onFloor = fieldPoint (t, pan);
            const float lift = scatter (i, 44) * 120.0f * static_cast<float> (scale) * static_cast<float> (0.4 + 0.6 * level)
                               + static_cast<float> (swirlAmount * 14.0 * scale * std::cos (orbit));
            const float cell = std::max (1.2f, 4.6f * static_cast<float> (scale) * (0.45f + 0.55f * scatter (i, 45)));
            // A hit's front lights the grain as it passes, then it fades back to its resting glow.
            const float lit = litAt (t);
            const auto c = (scatter (i, 46) < 0.25f ? heldColour.interpolatedWith (colour::text1, 0.5f) : heldColour)
                               .interpolatedWith (colour::text1, 0.6f * lit)
                               .withAlpha (std::min (1.0f, static_cast<float> ((0.25 + 0.6 * level) * (0.25 + 0.75 * ringing)) * dim + 0.5f * lit));
            pixel (onFloor.translated (0.0f, -lift), cell * (1.0f + 0.4f * lit), c);
        }
    }

    // The early reflections: pixel clusters where they land, left and right, dashed back to your input.
    {
        const auto placed = plugkit::placedReflections (voicing (settings.space).reflections, settings.size);
        const float early = static_cast<float> (1.0 - 0.6 * settings.distance);
        int i = 0;
        for (const auto& r : placed)
        {
            const double t = pre + r.seconds;
            const double side = r.side == plugkit::ReflectionSide::Left ? -1.0 : 1.0;
            const double pan = std::clamp (side * (0.25 + 0.6 * scatter (i, 51)) * settings.width, -1.2, 1.2);
            const auto at = fieldPoint (t, pan);
            const auto scale = static_cast<float> (plugkit::ui::FieldFloor::scaleOf (floor.depthOf (t)));
            const float lit = litAt (t);
            const float radius = (6.0f + 9.0f * static_cast<float> (r.gain)) * scale;
            const float cell = std::max (1.6f, 3.2f * scale);
            juce::Path dashed;
            juce::Path line;
            line.startNewSubPath (front);
            line.lineTo (at);
            const float dashes[] { 2.0f, 4.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, line, dashes, 2);
            g.setColour (tint.withAlpha (0.35f * early));
            g.fillPath (dashed);
            for (float y = -radius; y <= radius; y += cell * 1.6f)
                for (float x = -radius; x <= radius; x += cell * 1.6f)
                    if (x * x + y * y <= radius * radius)
                        pixel (at.translated (x, y - radius * 0.5f), cell,
                               heldColour.interpolatedWith (colour::text1, 0.6f * lit)
                                   .withAlpha (std::min (1.0f, (0.5f + 0.5f * scatter (i * 97 + juce::roundToInt (x * 7.0f + y), 52)) * early * dim + 0.5f * lit)));
            ++i;
        }
    }

    // Each hit's front: a bright ring across the floor at the depth its sound has reached, fading as it travels back.
    for (const double age : hitAges)
    {
        const double ends = std::min (shownSpan, pre + decaySeconds);
        if (age >= ends)
            continue;
        const auto centre = fieldPoint (age, 0.0);
        const auto scale = static_cast<float> (plugkit::ui::FieldFloor::scaleOf (floor.depthOf (age)));
        const float half = std::max (20.0f * scale, fieldPoint (age, std::max (0.3, settings.width) * 0.9).x - centre.x);
        const auto fade = static_cast<float> (std::pow (1.0 - age / ends, 1.2));
        g.setColour (heldColour.interpolatedWith (colour::text1, 0.6f).withAlpha (0.7f * fade * dim));
        g.drawEllipse (juce::Rectangle<float> (2.0f * half, 2.0f * half * 0.16f).withCentre (centre.translated (0.0f, -6.0f * scale)), 1.0f + 1.6f * fade);
    }

    {
        const auto far = fieldPoint (pre + decaySeconds, 0.0);
        paintSparks (g, juce::Rectangle<float> (far.x - 160.0f, far.y - 120.0f, 320.0f, 140.0f), 1.0f);
    }

    // Character: swirl arcs round the cloud, turning slowly (faster with more), and the handle on their right edge.
    {
        const auto centre = swirlCentre();
        const float half = swirlHalfWidth (settings.character), tall = half * 0.32f;
        const auto turn = static_cast<float> (std::fmod (sparkPhase * (0.04 + 0.16 * swirlAmount), 1.0)) * juce::MathConstants<float>::twoPi;
        g.setColour (tint.withAlpha (static_cast<float> (0.25 + 0.35 * swirlAmount)));
        for (int k = 0; k < 3; ++k)
        {
            const float from = turn + static_cast<float> (k) * juce::MathConstants<float>::twoPi / 3.0f, span = 1.5f;
            juce::Path arc;
            arc.addCentredArc (centre.x, centre.y, half, tall, 0.0f, from, from + span, true);
            g.strokePath (arc, juce::PathStrokeType (1.2f));
            // An arrowhead at the arc's end, along its turn.
            const auto tip = arc.getCurrentPosition();
            juce::Point<float> before;
            {
                juce::Path back;
                back.addCentredArc (centre.x, centre.y, half, tall, 0.0f, from, from + span - 0.12f, true);
                before = back.getCurrentPosition();
            }
            const auto along = (tip - before) / std::max (0.001f, tip.getDistanceFrom (before));
            const juce::Point<float> across { -along.y, along.x };
            juce::Path head;
            head.startNewSubPath (tip - along * 6.0f + across * 3.5f);
            head.lineTo (tip);
            head.lineTo (tip - along * 6.0f - across * 3.5f);
            g.strokePath (head, juce::PathStrokeType (1.2f));
        }
        const auto handle = swirlPoint();
        g.setColour (tint);
        g.setFont (staple::font (size::fs4, staple::Weight::semiBold));
        g.drawText (leftArrow, juce::Rectangle<float> (handle.x - 30.0f, handle.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        g.drawText (rightArrow, juce::Rectangle<float> (handle.x + 14.0f, handle.y - 8.0f, 16.0f, 16.0f), juce::Justification::centred, false);
        paintHandle (g, swirlHandle);
        paintPill (g, handle, characterReadout(), swirlHandle.isLit());
    }

    // The handles: the first reflection (Pre-delay) and the haze's far edge (Decay), on a dashed line across it.
    {
        const auto handle = decayPoint();
        const float dashes[] { 4.0f, 4.0f };
        g.setColour (tint.withAlpha (0.5f));
        g.drawDashedLine (juce::Line<float> (handle.x - 160.0f, handle.y, handle.x - handleRadius - 2.0f, handle.y), dashes, 2, 1.0f);
        g.drawDashedLine (juce::Line<float> (handle.x + 160.0f, handle.y, handle.x + handleRadius + 2.0f, handle.y), dashes, 2, 1.0f);
        paintRing (g, handle, decayHandle.isLit(), true);
        paintPill (g, handle, decayReadout(), decayHandle.isLit());
    }
    {
        const auto handle = preDelayPoint();
        const float dots[] { 2.0f, 3.0f };
        g.setColour (tint.withAlpha (0.6f));
        g.drawDashedLine (juce::Line<float> (handle.x, handle.y + handleRadius, front.x, front.y), dots, 2, 1.0f);
        g.setFont (staple::font (size::fs3, staple::Weight::semiBold));
        g.drawText (upDownArrow, juce::Rectangle<float> (handle.x - 32.0f, handle.y - 10.0f, 16.0f, 20.0f), juce::Justification::centred, false);
        paintHandle (g, preDelayHandle);
        paintPill (g, handle, preDelayReadout(), preDelayHandle.isLit());
    }

    floor.paintWidth (g, widthReadout(), widthLeft.isLit(), widthRight.isLit(), tint, hintAlpha());
}

} // namespace reverb1
