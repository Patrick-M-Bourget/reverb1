// Input (plugkit's InputStage): Input Gain and Input Pan come first, before Dry and Wet split, so the dry signal
// carries them too; at 0 dB and centred the input is left as it is.

#include "Play.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using reverb1::test::Channels;
using reverb1::test::play;
using reverb1::test::prepared;

namespace
{

Channels tone (int samples)
{
    Channels audio (2, std::vector<float> (static_cast<std::size_t> (samples)));
    for (auto& channel : audio)
        for (int i = 0; i < samples; ++i)
            channel[static_cast<std::size_t> (i)] = 0.5f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 440.0 * i / 48000.0));
    return audio;
}

float peak (const std::vector<float>& samples, std::size_t from)
{
    float most = 0.0f;
    for (auto i = from; i < samples.size(); ++i)
        most = std::max (most, std::abs (samples[i]));
    return most;
}

} // namespace

TEST_CASE ("Input Gain and Input Pan reach the dry signal; at 0 dB and centred the dry plays as it is")
{
    // All dry, so what comes out is the input after Input.
    reverb1::Settings settings { .mix = 0.0 };
    auto audio = tone (24000);
    const auto input = audio;
    auto engine = prepared (settings);
    play (*engine, audio);
    CHECK (std::abs (peak (audio[0], 12000) - peak (input[0], 12000)) < 1.0e-4f);

    settings.inputGainDb = -6.0;
    auto quieter = tone (24000);
    auto turnedDown = prepared (settings);
    play (*turnedDown, quieter);
    CHECK (std::abs (20.0 * std::log10 (peak (quieter[0], 12000) / peak (input[0], 12000)) + 6.0) < 0.05);

    // Panned fully left: the right side goes silent, the left stays.
    settings.inputGainDb = 0.0;
    settings.inputPan = -1.0;
    auto panned = tone (24000);
    auto left = prepared (settings);
    play (*left, panned);
    CHECK (peak (panned[1], 12000) < 1.0e-4f);
    CHECK (std::abs (peak (panned[0], 12000) - peak (input[0], 12000)) < 1.0e-3f);
}
