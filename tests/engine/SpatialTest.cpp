// Width preserves the mid channel. The first reflections depend on the mid input,
// which also lets a polarity control isolate the early path during Distance changes.
#include "Play.h"

#include <plugkit/test/Measure.h>
#include <plugkit/test/Signals.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace
{

using reverb1::test::Channels;
constexpr int rate = 48000;
constexpr double frequency = 440.0;

reverb1::Settings hall()
{
    auto s = reverb1::test::plainTail (reverb1::Space::hall, 2.5);
    s.toneHz = 20000.0;
    s.distance = 0.0;
    s.character = 0.0;
    return s;
}

Channels impulse (double width, float right)
{
    auto s = hall();
    s.width = width;
    auto engine = reverb1::test::prepared (s);
    Channels x (2, std::vector<float> (rate));
    x[0][0] = 1.0f;
    x[1][0] = right;
    reverb1::test::play (*engine, x);
    return x;
}

double step (double from, double to, float polarity, int changes = 1)
{
    auto s = hall();
    s.distance = from;
    auto engine = reverb1::test::prepared (s);
    auto tone = plugkit::test::sine (frequency, -18.0, rate, rate);
    Channels x { tone, tone };
    for (auto& sample : x[1])
        sample *= polarity;
    constexpr int block = 512;
    for (int start = 0; start < rate; start += block)
    {
        const int change = start / block - 71;
        if (change >= 0 && change < changes)
        {
            s.distance = change % 2 == 0 ? to : from;
            engine->setSettings (s);
        }
        float* channels[] = { x[0].data() + start, x[1].data() + start };
        engine->process (channels, 2, std::min (block, rate - start));
    }
    return plugkit::test::discontinuity (x, frequency, rate, rate / 2);
}

} // namespace

TEST_CASE ("Hall Width scales side only and zero Width folds to mono")
{
    const auto base = impulse (1.0, 1.0f);
    for (const double width : { 0.0, 0.5, 1.2, 1.5 })
    {
        const auto y = impulse (width, 1.0f);
        double worstMid = 0.0, worstSide = 0.0, sidePeak = 0.0;
        for (std::size_t i = 0; i < y[0].size(); ++i)
        {
            const double mid = static_cast<double> (y[0][i]) + y[1][i];
            const double side = static_cast<double> (y[0][i]) - y[1][i];
            const double original = static_cast<double> (base[0][i]) - base[1][i];
            sidePeak = std::max (sidePeak, std::abs (original));
            worstMid = std::max (worstMid, std::abs (mid - base[0][i] - base[1][i]));
            worstSide = std::max (worstSide, std::abs (side - width * original));
        }
        CAPTURE (width);
        REQUIRE (sidePeak > 0.01);
        CHECK (worstMid < 1.0e-6);
        CHECK (worstSide < 1.0e-6);
        if (width == 0.0)
            CHECK (y[0] == y[1]);
    }
}

TEST_CASE ("Opposite input polarity removes the first Hall reflections but leaves a stereo tail")
{
    const auto same = impulse (1.0, 1.0f);
    const auto opposite = impulse (1.0, -1.0f);
    constexpr int beforeTank = rate / 40;
    for (std::size_t ch = 0; ch < 2; ++ch)
    {
        const auto peak = [] (auto first, auto last)
        {
            float value = 0.0f;
            for (; first != last; ++first)
                value = std::max (value, std::abs (*first));
            return value;
        };
        CHECK (peak (same[ch].begin(), same[ch].begin() + beforeTank) > 0.01f);
        CHECK (peak (opposite[ch].begin(), opposite[ch].begin() + beforeTank) < 1.0e-7f);
        CHECK (peak (opposite[ch].begin() + beforeTank, opposite[ch].end()) > 0.001f);
    }
}

TEST_CASE ("Distance automation controls isolate the early path at zero")
{
    const double crossing = step (0.0, 0.0001, 1.0f);
    const double reverse = step (0.0001, 0.0, 1.0f);
    const double interior = step (0.0001, 0.0002, 1.0f);
    const double cancelled = step (0.0, 0.0001, -1.0f);
    CAPTURE (crossing, reverse, interior, cancelled);
    CHECK (crossing < plugkit::test::clickLimit);
    CHECK (reverse < plugkit::test::clickLimit);
    CHECK (interior < plugkit::test::clickLimit);
    CHECK (cancelled < plugkit::test::clickLimit);
    // Reverse the fade before it settles. Dropping the filter state here reintroduces the edge.
    CHECK (step (0.0001, 0.0, 1.0f, 8) < plugkit::test::clickLimit);
    CHECK (step (0.0, 1.0, 1.0f) < plugkit::test::clickLimit);
    CHECK (step (1.0, 0.0, 1.0f) < plugkit::test::clickLimit);
}

TEST_CASE ("Shimmer and Size enter a playing Hall without an immediate output jump")
{
    constexpr int change = 71 * 512;
    const auto render = [] (double shimmer, double size)
    {
        auto settings = hall();
        auto engine = reverb1::test::prepared (settings);
        const auto tone = plugkit::test::sine (frequency, -18.0, rate, rate);
        Channels audio { tone, tone };
        float* start[] = { audio[0].data(), audio[1].data() };
        for (int i = 0; i < rate; i += 512)
        {
            if (i == change)
            {
                settings.shimmer = shimmer;
                settings.size = size;
                engine->setSettings (settings);
            }
            float* block[] = { start[0] + i, start[1] + i };
            engine->process (block, 2, std::min (512, rate - i));
        }
        return audio;
    };

    const auto reference = render (0.0, 1.0);
    for (const bool shimmer : { false, true })
    {
        const auto moved = shimmer ? render (0.5, 1.0) : render (0.0, 2.0);
        // Shimmer enters through the tank feedback. Size can affect the first sample as the glide starts.
        const int quiet = shimmer ? rate / 50 : 1;
        float first = 0.0f, later = 0.0f;
        for (std::size_t ch = 0; ch < 2; ++ch)
            for (std::size_t i = change; i < moved[ch].size(); ++i)
            {
                const float delta = std::abs (moved[ch][i] - reference[ch][i]);
                auto& peak = i < static_cast<std::size_t> (change + quiet) ? first : later;
                peak = std::max (peak, delta);
            }
        CAPTURE (shimmer, first, later);
        CHECK (first < 1.0e-5f);
        CHECK (later > 0.001f);
    }
}

TEST_CASE ("Shortening Hall Decay at 96 kHz keeps a playing tone smooth")
{
    constexpr int sr = 96000;
    constexpr int block = 512;
    constexpr int change = 141 * block; // First host block at or after 750 ms.
    auto settings = hall();
    auto engine = reverb1::test::prepared (settings, sr);
    auto tone = plugkit::test::sine (frequency, -18.0, sr, sr);
    constexpr std::size_t fade = sr / 20;
    for (std::size_t i = 0; i < fade; ++i)
        tone[i] *= static_cast<float> (0.5 - 0.5 * std::cos (std::numbers::pi * static_cast<double> (i) / fade));
    Channels audio { tone, tone };
    for (int i = 0; i < sr; i += block)
    {
        if (i == change)
        {
            settings.decaySeconds = 0.2;
            engine->setSettings (settings);
        }
        float* data[] = { audio[0].data() + i, audio[1].data() + i };
        engine->process (data, 2, std::min (block, sr - i));
    }
    CHECK (plugkit::test::discontinuity (audio, frequency, sr, sr / 2) < plugkit::test::clickLimit);
}
