// The tail and the latency the Engine reports, held against what it plays: Global Bypass passes the input delayed by
// exactly the latency (none), and the tail falls below -60 dB of the input within the reported tail once the input
// stops, in every Space, with Global Bypass on or off (a tail rings out under Global Bypass: plugkit's docs/adr/0005).
// The last cases pin the tank-limited tail: Pre-delay plus Distance's onset plus 1.2 times the longest band's RT60, and an infinite tail under
// Freeze or at Infinite, so the host keeps calling.

#include "Play.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

using reverb1::Engine;
using reverb1::Settings;

namespace
{

// A deterministic noise-like signal in [-0.5, 0.5], the same on both channels.
reverb1::test::Channels signal (std::size_t length)
{
    std::vector<float> samples (length);
    unsigned state = 12345u;
    for (auto& sample : samples)
    {
        state = state * 1664525u + 1013904223u;
        sample = static_cast<float> (state >> 8) / static_cast<float> (1u << 24) - 0.5f;
    }
    return { samples, samples };
}

} // namespace

TEST_CASE ("Global Bypass passes the input delayed by exactly the Engine's latency")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    const Settings settings { .decaySeconds = 8.0, .mix = 0.5, .output = { .gainDb = -12.0 }, .globalBypass = true };
    auto engine = reverb1::test::prepared (settings, sampleRate);

    const auto latency = static_cast<std::size_t> (Engine::latencySamplesFor (settings, sampleRate));
    const auto input = signal (static_cast<std::size_t> (sampleRate / 2.0) + latency);
    auto output = input;
    reverb1::test::play (*engine, output);
    for (std::size_t i = latency; i < input[0].size(); ++i)
        REQUIRE (output[0][i] == input[0][i - latency]);
}

TEST_CASE ("The tail falls below -60 dB within the Engine's tail once the input stops, with Global Bypass on or off")
{
    const double sampleRate = GENERATE (44100.0, 96000.0);
    const bool bypassed = GENERATE (false, true);
    const auto space = GENERATE (reverb1::Space::room, reverb1::Space::chamber, reverb1::Space::hall, reverb1::Space::plate);
    // The longest band rings longest: Low Decay x2 on a 1 s Decay is 2 s in the bass.
    const Settings settings { .space = space, .decaySeconds = 1.0, .preDelayMs = 120.0, .mix = 1.0, .lowCutHz = 0.0,
                              .lowDecay = 2.0, .output = { .gainDb = 6.0 }, .globalBypass = bypassed };
    // Into the tail first, then Global Bypass halfway through the input: what is already in it rings out.
    auto playing = settings;
    playing.globalBypass = false;
    auto engine = reverb1::test::prepared (playing, sampleRate);

    const auto stopsAt = static_cast<std::size_t> (sampleRate / 4.0);
    const auto silentFrom = stopsAt + static_cast<std::size_t> (std::ceil (Engine::tailSecondsFor (settings) * sampleRate));
    auto input = signal (stopsAt);
    for (auto& channel : input)
        channel.resize (silentFrom + static_cast<std::size_t> (sampleRate / 2.0));
    auto first = input, rest = input;
    for (auto& channel : first)
        channel.resize (stopsAt / 2);
    for (auto& channel : rest)
        channel.erase (channel.begin(), channel.begin() + static_cast<std::ptrdiff_t> (stopsAt / 2));
    reverb1::test::play (*engine, first);
    engine->setSettings (settings);
    reverb1::test::play (*engine, rest);

    // -60 dB of the loudest the input reaches (0.5), at the Output Gain the tail plays at (Global Bypass plays at unity).
    const float floor = 0.5f * 1.0e-3f * (bypassed ? 1.0f : 2.0f);
    float after = 0.0f;
    for (std::size_t i = silentFrom - stopsAt / 2; i < rest[0].size(); ++i)
        after = std::max ({ after, std::abs (rest[0][i]), std::abs (rest[1][i]) });
    CHECK (after < floor);
}

TEST_CASE ("The tank-limited tail is Pre-delay plus Distance's onset plus 1.2 times the longest band's RT60, and infinite under Freeze or at Infinite")
{
    const auto infinity = std::numeric_limits<double>::infinity();
    CHECK (std::abs (Engine::tailSecondsFor ({ .decaySeconds = 2.4, .preDelayMs = 20.0, .distance = 0.0, .lowDecay = 1.0 }) - (0.02 + 1.2 * 2.4)) < 1.0e-12);
    // Far away the tail starts 20 ms later.
    CHECK (std::abs (Engine::tailSecondsFor ({ .decaySeconds = 2.4, .preDelayMs = 20.0, .distance = 1.0, .lowDecay = 1.0 }) - (0.04 + 1.2 * 2.4)) < 1.0e-12);
    // Low Decay under x1 leaves Decay the longest band; over it, the bass rings longest.
    CHECK (std::abs (Engine::tailSecondsFor ({ .decaySeconds = 2.0, .preDelayMs = 0.0, .distance = 0.0, .lowDecay = 0.5 }) - 2.4) < 1.0e-12);
    CHECK (std::abs (Engine::tailSecondsFor ({ .decaySeconds = 2.0, .preDelayMs = 0.0, .distance = 0.0, .lowDecay = 1.5 }) - 3.6) < 1.0e-12);
    // Synced at 120 BPM, 1/16 is 125 ms; at 60 BPM, 250 ms.
    const Settings synced { .decaySeconds = 1.0, .preDelaySync = true, .distance = 0.0, .lowDecay = 1.0 };
    CHECK (std::abs (Engine::tailSecondsFor (synced, 120.0) - 1.325) < 1.0e-12);
    CHECK (std::abs (Engine::tailSecondsFor (synced, 60.0) - 1.45) < 1.0e-12);
    // A tail that never falls.
    CHECK (Engine::tailSecondsFor ({ .decaySeconds = reverb1::infiniteDecay }) == infinity);
    CHECK (Engine::tailSecondsFor ({ .decaySeconds = 0.3, .freeze = true }) == infinity);
    CHECK (Engine::tailSecondsFor ({ .freeze = true, .globalBypass = true }) == infinity);
}

TEST_CASE ("The Engine has no latency at any setting or sample rate")
{
    const double sampleRate = GENERATE (44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0);
    for (const bool bypassed : { false, true })
        for (const auto space : reverb1::spaces)
            for (const double shimmer : { 0.0, 1.0 })
                CHECK (Engine::latencySamplesFor ({ .space = space, .shimmer = shimmer, .globalBypass = bypassed }, sampleRate) == 0);
}
