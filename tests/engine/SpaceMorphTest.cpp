// A stepless Space (Pro-R 2's Space knob): between two Spaces the voicing is in between, at the ends exactly theirs,
// and sweeping Room to Plate over 2 s makes no click.

#include "Play.h"

#include <plugkit/test/Measure.h>
#include <plugkit/test/Signals.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using reverb1::Space;
using reverb1::voicing;

namespace
{
constexpr std::array spaces { Space::room, Space::chamber, Space::hall, Space::plate };

bool same (const reverb1::SpaceVoicing& a, const reverb1::SpaceVoicing& b)
{
    return a.reflections == b.reflections && a.shortestLineSeconds == b.shortestLineSeconds && a.longestLineSeconds == b.longestLineSeconds
           && a.diffuserScale == b.diffuserScale && a.modulationScale == b.modulationScale && a.modulationHz == b.modulationHz
           && a.blendToward == b.blendToward && a.blendWeight == b.blendWeight;
}
} // namespace

TEST_CASE ("A Space morphed 0 is that Space exactly, morphed 1 has the next one's lines, and Plate never morphs")
{
    for (std::size_t i = 0; i < spaces.size(); ++i)
    {
        CAPTURE (i);
        CHECK (same (voicing (spaces[i], 0.0), voicing (spaces[i])));
        if (spaces[i] == Space::plate)
        {
            CHECK (same (voicing (spaces[i], 0.7), voicing (spaces[i])));
            continue;
        }
        const auto end = voicing (spaces[i], 1.0), next = voicing (spaces[i + 1]);
        CHECK (std::abs (end.shortestLineSeconds - next.shortestLineSeconds) < 1.0e-12);
        CHECK (std::abs (end.longestLineSeconds - next.longestLineSeconds) < 1.0e-12);
        CHECK (std::abs (end.diffuserScale - next.diffuserScale) < 1.0e-12);
        CHECK (std::abs (end.modulationScale - next.modulationScale) < 1.0e-12);
        CHECK (end.blendToward == next.reflections);
        CHECK (end.blendWeight == 1.0);

        // Half way, the lines are the geometric mean of the two Spaces', as a length is heard.
        const auto half = voicing (spaces[i], 0.5), here = voicing (spaces[i]);
        CHECK (std::abs (half.longestLineSeconds - std::sqrt (here.longestLineSeconds * next.longestLineSeconds)) < 1.0e-12);
        CHECK (half.reflections == here.reflections);
        CHECK (half.blendWeight == 0.5);
    }
}

TEST_CASE ("Sweeping the Space from Room to Plate over 2 s makes no click")
{
    constexpr double sampleRate = 48000.0;
    constexpr double frequency = 440.0;
    reverb1::Settings settings { .space = Space::room, .decaySeconds = 1.5, .mix = 0.5 };
    auto engine = reverb1::test::prepared (settings, sampleRate);
    const int length = static_cast<int> (3.0 * sampleRate);
    const auto tone = plugkit::test::sine (frequency, -12.0, sampleRate, length);
    plugkit::test::Channels audio { tone, tone };
    std::vector<float*> pointers (2);
    constexpr int block = 256;
    for (int start = 0; start < length; start += block)
    {
        // 0 (Room) to 3 (Plate) from 0.5 s to 2.5 s, a block at a time as a host's automation moves it.
        const double position = std::clamp ((start / sampleRate - 0.5) / 2.0, 0.0, 1.0) * 3.0;
        const auto index = static_cast<std::size_t> (std::min (std::floor (position), 3.0));
        settings.space = spaces[index];
        settings.spaceMorph = position - static_cast<double> (index);
        engine->setSettings (settings);
        const int count = std::min (block, length - start);
        pointers = { audio[0].data() + start, audio[1].data() + start };
        engine->process ({ pointers.data(), 2, count }, nullptr);
    }
    CHECK (plugkit::test::discontinuity (audio, frequency, sampleRate, static_cast<std::size_t> (0.4 * sampleRate)) < plugkit::test::clickLimit);
}
