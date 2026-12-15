// The Analyzer's taps (Engine::readAnalysis): the input before the reverb and the wet signal it gives back, each its
// channels' mean, for the Frequency view.

#include "Play.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using reverb1::AnalysisTap;
using reverb1::test::Channels;
using reverb1::test::play;
using reverb1::test::prepared;

TEST_CASE ("The input tap holds the input's mean as played; the wet tap the reverb's, at any Mix")
{
    // All dry: the wet signal still reaches its tap, before Mix.
    const reverb1::Settings settings { .mix = 0.0 };
    auto engine = prepared (settings);
    constexpr int samples = 4800;
    Channels audio (2, std::vector<float> (samples));
    for (int i = 0; i < samples; ++i)
    {
        const auto s = static_cast<std::size_t> (i);
        audio[0][s] = 0.5f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 440.0 * i / 48000.0));
        audio[1][s] = 0.25f * audio[0][s];
    }
    const auto input = audio;
    play (*engine, audio);

    std::vector<float> read (static_cast<std::size_t> (engine->analysisCapacity()));
    REQUIRE (read.size() >= samples);
    const int count = engine->readAnalysis (AnalysisTap::input, read.data(), static_cast<int> (read.size()));
    REQUIRE (count == samples);
    float worst = 0.0f;
    for (std::size_t i = 0; i < samples; ++i)
        worst = std::max (worst, std::abs (read[i] - 0.5f * (input[0][i] + input[1][i])));
    CHECK (worst < 1.0e-6f);

    const int wetCount = engine->readAnalysis (AnalysisTap::wet, read.data(), static_cast<int> (read.size()));
    CHECK (wetCount == samples);
    float wetPeak = 0.0f;
    for (int i = 0; i < wetCount; ++i)
        wetPeak = std::max (wetPeak, std::abs (read[static_cast<std::size_t> (i)]));
    CHECK (wetPeak > 0.001f);

    // A read takes what it returns; skipAnalysis drops the rest.
    CHECK (engine->readAnalysis (AnalysisTap::input, read.data(), static_cast<int> (read.size())) == 0);
    auto more = input;
    play (*engine, more);
    engine->skipAnalysis (AnalysisTap::wet);
    CHECK (engine->readAnalysis (AnalysisTap::wet, read.data(), static_cast<int> (read.size())) == 0);
}
