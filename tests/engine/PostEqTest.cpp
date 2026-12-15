// The Frequency view's EQs: the post EQ (Bands 2 to 5, eq1's Bands on the wet signal before Width, through plugkit's
// BandEq), and the Decay EQ's crossovers, where Low Decay and High Decay take over in the tank.

#include "Play.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using reverb1::test::Channels;
using reverb1::test::play;
using reverb1::test::prepared;

namespace
{
// A second of a sine at hz, both channels, then the reverb's output.
Channels played (const reverb1::Settings& settings, double hz)
{
    auto engine = prepared (settings);
    constexpr int samples = 48000;
    Channels audio (2, std::vector<float> (samples));
    for (int i = 0; i < samples; ++i)
        audio[0][static_cast<std::size_t> (i)] = audio[1][static_cast<std::size_t> (i)] =
            0.25f * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * i / 48000.0));
    play (*engine, audio);
    return audio;
}

// The RMS of the second half, in dB.
double laterLevelDb (const Channels& audio)
{
    double sum = 0.0;
    const auto half = audio[0].size() / 2;
    for (const auto& channel : audio)
        for (auto i = half; i < channel.size(); ++i)
            sum += static_cast<double> (channel[i]) * channel[i];
    return 10.0 * std::log10 (sum / static_cast<double> (audio.size() * half));
}
} // namespace

TEST_CASE ("Out of use, the post EQ's Bands leave the reverb bit for bit, whatever else they hold")
{
    const reverb1::Settings plain;
    auto held = plain;
    for (auto& band : held.postBands)
        band = { .inUse = false, .shape = plugkit::Shape::HighShelf, .frequency = 3000.0, .gain = 12.0, .q = 2.0 };
    CHECK (played (plain, 1000.0) == played (held, 1000.0));
}

TEST_CASE ("A Bell in the post EQ lifts the reverb at its Frequency by its Gain, and leaves an octave away nearly alone")
{
    reverb1::Settings settings { .mix = 1.0 };
    const double plainAt2k = laterLevelDb (played (settings, 2000.0));
    const double plainAt250 = laterLevelDb (played (settings, 250.0));
    settings.postBands[1] = { .inUse = true, .shape = plugkit::Shape::Bell, .frequency = 2000.0, .gain = 12.0, .q = 4.0 };
    const double liftedAt2k = laterLevelDb (played (settings, 2000.0));
    const double liftedAt250 = laterLevelDb (played (settings, 250.0));
    CHECK (std::abs (liftedAt2k - plainAt2k - 12.0) < 1.0);
    CHECK (std::abs (liftedAt250 - plainAt250) < 0.5);
}

TEST_CASE ("The Decay EQ's crossovers move where High Decay takes over, and the high one stays above the low one")
{
    // High Decay 0.2: a 2 kHz tone rings shorter, so it sustains lower, once the high crossover is moved below it.
    reverb1::Settings settings { .mix = 1.0, .highDecay = 0.2, .highDecayHz = 16000.0 };
    const double above = laterLevelDb (played (settings, 2000.0));
    settings.highDecayHz = 1000.0;
    const double below = laterLevelDb (played (settings, 2000.0));
    CHECK (below < above - 2.0);

    // The defaults are the tank's own, so a session from before plays the same.
    CHECK (reverb1::tankCrossovers ({}) == std::pair { 250.0, 4000.0 });
    const auto held = reverb1::tankCrossovers ({ .lowDecayHz = 1000.0, .highDecayHz = 1000.0 });
    CHECK (held.second >= held.first * reverb1::parameterRanges::minCrossoverRatio);
}
