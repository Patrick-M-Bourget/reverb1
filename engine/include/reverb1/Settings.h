#pragma once

// What the Engine plays with: the settings the Plugin Shell reads from its host parameters once per block and hands to
// the audio thread, and what each Space sets inside the reverb. Plain C++, as the whole Engine is.

#include "plugkit/Band.h"
#include "plugkit/EarlyReflections.h"
#include "plugkit/NoteValue.h"
#include "plugkit/OutputStage.h"

#include <array>
#include <limits>
#include <utility>

namespace reverb1
{

// A parameter's range, in its own unit: the one place it is written, which the Plugin Shell's parameters and the
// Engine's tests read.
struct ParameterRange
{
    double low, high;
};

namespace parameterRanges
{
// Decay, the mid band's RT60, in seconds: its top end is Infinite.
inline constexpr ParameterRange decaySeconds { 0.2, 20.0 };
// Pre-delay while Sync is off, in ms.
inline constexpr ParameterRange preDelayMs { 0.0, 500.0 };
// Mix, Distance, Shimmer, Duck and Character, each a share from 0 to 1 (0 to 100%).
inline constexpr ParameterRange share { 0.0, 1.0 };
// Tone, the tank's high cut, in Hz. The plugin never turns it off: its top is its brightest.
inline constexpr ParameterRange toneHz { 1000.0, 20000.0 };
// Size, as a scale of the Space (1 is 100%).
inline constexpr ParameterRange size { 0.5, 2.0 };
// Low Cut, in Hz: its bottom end is Off.
inline constexpr ParameterRange lowCutHz { 20.0, 1000.0 };
// The post EQ's Bands 2 to 5, as eq1's Bands: Frequency in Hz, Gain in dB, Q, and Slope in dB/oct.
inline constexpr ParameterRange postFrequencyHz { 10.0, 30000.0 };
inline constexpr ParameterRange postGainDb { -30.0, 30.0 };
inline constexpr ParameterRange postQ { 0.025, 40.0 };
inline constexpr ParameterRange postSlope { 6.0, 96.0 };
// Low Decay and High Decay: what Decay is multiplied by below and above the tank's crossovers.
inline constexpr ParameterRange lowDecay { 0.5, 2.0 };
inline constexpr ParameterRange highDecay { 0.2, 1.0 };
// Where Low Decay and High Decay take over, in Hz: the tank's crossovers. The high one stays above the low one
// (minCrossoverRatio).
inline constexpr ParameterRange lowDecayHz { 50.0, 1000.0 };
inline constexpr ParameterRange highDecayHz { 1000.0, 16000.0 };
inline constexpr double minCrossoverRatio = 1.25;
// Width, as the wet signal's Side against its Mid (1 is 100%, as it is).
inline constexpr ParameterRange width { 0.0, 1.5 };
// Gate Threshold, in dBFS, and Gate Hold and Gate Release, in ms.
inline constexpr ParameterRange gateThresholdDb { -60.0, 0.0 };
inline constexpr ParameterRange gateHoldMs { 10.0, 1000.0 };
inline constexpr ParameterRange gateReleaseMs { 10.0, 1000.0 };
} // namespace parameterRanges

// The longest Pre-delay the line holds, in seconds: a synced one past it (a long note at a slow tempo) is held at it.
inline constexpr double longestPreDelaySeconds = 2.0;

// A Space: what the reverb's inside is (its early reflections, diffusion, line lengths and modulation), never a knob's
// value. In this order, which never changes, so a choice parameter can store the index.
enum class Space
{
    room,
    chamber,
    hall,
    plate
};
inline constexpr std::array<Space, 4> spaces { Space::room, Space::chamber, Space::hall, Space::plate };
const char* spaceName (Space space);

// What Duck and the Gate listen to: the main input, or the Sidechain. In this order, which never changes.
enum class KeySource
{
    input,
    sidechain
};
inline constexpr std::array<KeySource, 2> keySources { KeySource::input, KeySource::sidechain };
const char* keySourceName (KeySource source);

// The intervals Shimmer Pitch offers, in semitones, in this order, which never changes, so a choice parameter can store
// the index.
inline constexpr std::array<int, 5> shimmerIntervals { -12, 7, 12, 19, 24 };
// The index of the interval among shimmerIntervals nearest semitones.
int shimmerIntervalIndex (int semitones);

// The Note Values a synced Pre-delay can take, 1/64 to 1/2, each straight, dotted or triplet: length by length, the
// three feels of each in turn, so a choice parameter stores the index (plugkit::noteValueAt and noteValueIndex, with
// this count).
inline constexpr int noteValueCount = 6 * 3;

// Decay's Infinite, the top of its range: held in Settings as an infinite RT60.
inline constexpr double infiniteDecay = std::numeric_limits<double>::infinity();

struct Settings
{
    Space space = Space::hall;
    // A stepless Space (Pro-R 2's Space knob): how far from space toward the next (Room, Chamber, Hall, Plate), 0 to 1,
    // the voicing in between (voicing (space, morph)). 0 is space itself; Plate has no next, so it stays 0 there.
    double spaceMorph = 0.0;
    // The mid band's RT60 in seconds (parameterRanges::decaySeconds), or infiniteDecay.
    double decaySeconds = 2.4;
    // Pre-delay: with Sync on its Note Value's length at the host's tempo, else preDelayMs.
    double preDelayMs = 20.0;
    bool preDelaySync = false;
    plugkit::NoteValue preDelayNote { plugkit::NoteLength::sixteenth, plugkit::NoteFeel::straight };
    // The wet share of the output: dry 1 - mix, wet mix.
    double mix = 0.25;
    // Tone (Brightness), the tank's high cut, in Hz, which also shortens the highs' decay (effectiveHighDecay).
    double toneHz = 7000.0;
    // Near (0) to far (1): the early reflections against the tail, and how slowly and diffusely the tail builds
    // (distanceVoicing).
    double distance = 0.4;
    // Shimmer: the share of what feeds back in the tank that goes through the pitch shifter, at shimmerSemitones.
    double shimmer = 0.0;
    // Duck and the Gate on the wet signal, keyed from keySource: Duck lowers it by up to 24 dB while the key is loud,
    // and the Gate closes it while the key is under gateThresholdDb (plugkit's Ducker and wet Gate).
    double duck = 0.0;
    bool gateOn = false;
    double gateThresholdDb = -40.0;
    // Duck & Gate Bypass: Duck and the Gate keep their settings and apply none.
    bool duckGateBypass = false;
    // Freeze: the input into the reverb fades out and the tank holds what rings, losing nothing.
    bool freeze = false;
    double size = 1.0;
    // Low Cut on what enters the reverb, in Hz; 0 is Off. The Frequency view shows it as the post EQ's Band 1.
    double lowCutHz = 80.0;
    // The post EQ's Bands 2 to 5 (Band 1 is Low Cut, Band 6 Brightness, which keep their own stages): eq1's Bands on the
    // wet signal before Width, each out of use until added.
    std::array<plugkit::BandSettings, 4> postBands {};
    double lowDecay = 1.2;
    // High Decay: a trim on the highs' decay, which Tone shortens as well (effectiveHighDecay).
    double highDecay = 0.6;
    // The crossovers where Low Decay and High Decay take over (the Decay EQ's shelves on the Frequency view).
    double lowDecayHz = 250.0;
    double highDecayHz = 4000.0;
    // Character: clean (0) to lively to a chorus-like wash (1), one knob for Modulation, Diffusion and how firm the early
    // reflections sound (characterVoicing). 30% plays as Modulation 30% and Diffusion 80% did.
    double character = 0.3;
    // The wet signal's stereo width: 1 as it is, 0 mono, past 1 wider.
    double width = 1.0;
    int shimmerSemitones = 12;
    double gateHoldMs = 250.0;
    // Gate Hold synced: gateHoldNote's length at the host's tempo in place of gateHoldMs (gateHoldSeconds).
    bool gateHoldSync = false;
    plugkit::NoteValue gateHoldNote { plugkit::NoteLength::eighth, plugkit::NoteFeel::straight };
    // Auto Gate (plugkit's): Gate Threshold follows the key, Gate Attack and Release follow Gate Hold, and
    // gateThresholdDb and gateReleaseMs go unused. On for a new instance; a session or Preset saved with the Gate on
    // before it existed loads with it off, so it sounds as it did.
    bool gateAuto = true;
    double gateReleaseMs = 60.0;
    KeySource keySource = KeySource::input;
    bool keyListen = false; // Momentary audition, never a host parameter.
    // The Output section, plugkit's and eq1's: Output Gain (-infinity to +36 dB), Output Pan, Pan Mode and Phase
    // Invert, last of all (plugkit's OutputStage).
    plugkit::OutputSettings output;
    // Input Gain, in dB, and Input Pan, -1 (Left) to 1 (Right) (Pro-R 2's Input), first of all, before Dry and Wet
    // split (plugkit's InputStage).
    double inputGainDb = 0.0;
    double inputPan = 0.0;
    // Auto Gain: the output brought back to the input's loudness, as plugkit's MeasuredAutoGain measures it, with
    // Output Gain a trim on top.
    bool autoGain = false;
    // Global Bypass, or the host's bypass: the dry signal plays as it is, the Output section gliding back to where it
    // changes nothing (0 dB, centred, not inverted, no Auto Gain), and the tail
    // rings out over it, the input into the reverb faded out (plugkit's docs/adr/0005).
    bool globalBypass = false;

#if defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wfloat-equal" // exactly equal: settings that changed nothing are skipped
#endif
    bool operator== (const Settings&) const = default;
#if defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif
};

// What a Space sets inside the reverb, for as long as it is the Space. Size scales its lengths and its early
// reflections' times on top.
struct SpaceVoicing
{
    plugkit::ReflectionPattern reflections;
    double shortestLineSeconds, longestLineSeconds; // the tank's eight lines at Size 100%
    double diffuserScale;                            // the Diffuser's stage lengths at Size 100%, against plugkit's own
    double modulationScale;                          // the share of the deepest modulation that Modulation 100% gives
    double modulationHz;                             // the tank's first line's modulation rate
    // Between two Spaces, the next one's reflections blended in at blendWeight (EarlyReflections::setBlend).
    plugkit::ReflectionPattern blendToward = plugkit::ReflectionPattern::None;
    double blendWeight = 0.0;
};
SpaceVoicing voicing (Space space);
// Morph of the way from space to the next Space: the lines' lengths in between on a log scale (as heard), the
// Diffuser's scale and the modulation's in between evenly, and the two Spaces' reflections blended. At morph 0 exactly
// voicing (space); at Plate, or morph 0, no blend.
SpaceVoicing voicing (Space space, double morph);

// What Character sets inside the reverb (Pro-R 2's Character, as a macro): the tank's and the Diffuser's modulation, as a
// share of the deepest (Modulation), the Diffuser's Diffusion, and a gain on the early reflections in dB. On one
// piecewise-linear curve through four points: 0% clean (no movement, dense, reflections as they are); 30% the old
// defaults (Modulation 30%, Diffusion 80%); 60% lively (more movement, a little less dense so the echoes show,
// reflections 2 dB firmer); 100% a chorus-like wash (full movement, Diffusion 60% so the chorus stays clear,
// reflections back to 1 dB).
struct CharacterVoicing
{
    double modulation, diffusion, reflectionGainDb;
};
CharacterVoicing characterVoicing (double character);

// What Distance sets besides the early against the late (Pro-R 2's Distance: near is bright and immediate, far builds up
// slowly into a more diffuse tail). How much later the tail starts than the early reflections, in ms, up to
// maxTailOnsetMs far; the early reflections' high cut, a one-pole from 12 kHz just off near to 5 kHz far (0 is none, at
// Distance 0); and the Diffusion added on top of Character's, up to maxExtraDiffusion. At 0 all three are nothing.
inline constexpr double maxTailOnsetMs = 20.0;
inline constexpr double maxExtraDiffusion = 0.15;
struct DistanceVoicing
{
    double tailOnsetMs, earlyHighCutHz, extraDiffusion;
};
DistanceVoicing distanceVoicing (double distance);
// Brightness (Tone, as Pro-R 2's Brightness): a darker Tone also makes the highs die sooner, as a real room's do. The
// factor Tone puts on High Decay, 1 at 20 kHz (or Off) down to 0.5 at 1 kHz, on a log scale of Hz.
double brightnessDecayFactor (double toneHz);
// What the tank's highs ring for, as a multiplier of Decay: High Decay, a trim, times brightnessDecayFactor of Tone.
double effectiveHighDecay (const Settings& settings);
// The tank's crossovers for the settings: Low Decay's and High Decay's frequencies in their ranges, the high one at least
// minCrossoverRatio above the low one.
std::pair<double, double> tankCrossovers (const Settings& settings);

// Gate Hold in seconds: with Sync on its Note Value's length at bpm, else gateHoldMs, within Gate Hold's range.
double gateHoldSeconds (const Settings& settings, double bpm);

// Whether Decay is at Infinite.
bool isInfinite (const Settings& settings);

// Pre-delay in seconds at bpm quarter notes a minute: its Note Value's length while synced, else its ms. Held at
// longestPreDelaySeconds.
double preDelaySeconds (const Settings& settings, double bpm);

} // namespace reverb1
