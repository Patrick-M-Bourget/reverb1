// Duck and the Gate (the spec's Tests, as delay1's): Duck 0 and Gate Off leave the wet bit for bit; a loud key lowers
// the wet by up to 24 dB; with the Gate on, the tail plays while the key is over Gate Threshold, stays open for Gate
// Hold once it drops under, then closes over Gate Release without a click; Key Source Sidechain listens to the
// Sidechain only, and with none connected Duck doesn't duck and the Gate stays open. Neither touches the tank, so the
// tail comes back at its full level once Duck lets go.

#include "Play.h"

#include <plugkit/test/Measure.h>
#include <plugkit/test/Signals.h>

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

constexpr double sampleRate = 48000.0;

// An all-wet Hall, 3 s long.
reverb1::Settings wetHall()
{
    return { .decaySeconds = 3.0, .mix = 1.0 };
}

Channels tone (int samples, float level, double hz = 220.0)
{
    Channels audio (2, std::vector<float> (static_cast<std::size_t> (samples)));
    for (auto& channel : audio)
        for (int i = 0; i < samples; ++i)
            channel[static_cast<std::size_t> (i)] = level * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * i / sampleRate));
    return audio;
}

float peak (const std::vector<float>& samples, std::size_t from, std::size_t to)
{
    float most = 0.0f;
    for (auto i = from; i < std::min (to, samples.size()); ++i)
        most = std::max (most, std::abs (samples[i]));
    return most;
}

double rms (const std::vector<float>& samples, std::size_t from, std::size_t to)
{
    double sum = 0.0;
    for (auto i = from; i < to; ++i)
        sum += static_cast<double> (samples[i]) * samples[i];
    return std::sqrt (sum / static_cast<double> (to - from));
}

double ratioDb (const std::vector<float>& a, const std::vector<float>& b, std::size_t from, std::size_t to)
{
    return 20.0 * std::log10 (rms (a, from, to) / rms (b, from, to));
}

} // namespace

TEST_CASE ("Duck 0 and Gate Off leave the wet bit for bit, whatever the key does")
{
    auto settings = wetHall();
    settings.mix = 0.5;
    auto keyed = settings;
    keyed.keySource = reverb1::KeySource::sidechain;
    auto plainEngine = prepared (settings), keyedEngine = prepared (keyed);
    auto a = plugkit::test::noise (2, 48000, 9);
    auto b = a;
    const auto loud = tone (48000, 0.9f);
    play (*plainEngine, a);
    play (*keyedEngine, b, &loud);
    CHECK (a == b);
}

TEST_CASE ("A loud key lowers the wet by Duck's share of 24 dB, and a quiet one not at all")
{
    for (const double duck : { 0.25, 0.5, 1.0 })
    {
        CAPTURE (duck);
        auto ducked = wetHall();
        ducked.duck = duck;
        auto plainEngine = prepared (wetHall()), duckedEngine = prepared (ducked);
        // A steady key at -6 dBFS, over Duck Full: the whole of Duck's depth once it settles.
        auto a = tone (48000, 0.5f), b = a;
        play (*plainEngine, a);
        play (*duckedEngine, b);
        CHECK (std::abs (ratioDb (b[0], a[0], 24000, 48000) + duck * reverb1::Engine::fullDuckDb) < 0.5);

        // A key at -60 dBFS, under Duck Floor: nothing.
        auto quietA = tone (48000, 0.001f), quietB = quietA;
        auto quietPlain = prepared (wetHall()), quietDucked = prepared (ducked);
        play (*quietPlain, quietA);
        play (*quietDucked, quietB);
        CHECK (std::abs (ratioDb (quietB[0], quietA[0], 24000, 48000)) < 0.01);
    }
}

TEST_CASE ("Duck lets the tail back up once the key stops, and never ducks what is in the tank")
{
    auto settings = wetHall();
    settings.duck = 1.0;
    auto engine = prepared (settings);
    auto plainEngine = prepared (wetHall());
    // A tone for half a second, then two seconds of silence: the tail in the silence comes back to its level.
    auto audio = tone (120000, 0.5f);
    std::fill (audio[0].begin() + 24000, audio[0].end(), 0.0f);
    std::fill (audio[1].begin() + 24000, audio[1].end(), 0.0f);
    auto reference = audio;
    play (*engine, audio);
    play (*plainEngine, reference);
    // Well after Duck's release (250 ms), the tail matches the unducked one: the tank held it at full level.
    CHECK (std::abs (ratioDb (audio[0], reference[0], 108000, 120000)) < 0.1);
}

TEST_CASE ("With the Gate on, the tail plays while the key is over Gate Threshold, holds for Gate Hold, then closes")
{
    auto settings = wetHall();
    settings.gateOn = true;
    settings.gateAuto = false;
    settings.gateThresholdDb = -30.0;
    settings.gateHoldMs = 250.0;
    settings.gateReleaseMs = 40.0;
    auto gated = prepared (settings);
    auto open = prepared (wetHall());
    // A tone for half a second, faded out over 20 ms, then silence.
    auto audio = tone (96000, 0.5f, 1000.0);
    for (auto& channel : audio)
        for (std::size_t i = 23040; i < channel.size(); ++i)
            channel[i] *= i < 24000 ? static_cast<float> (24000 - i) / 960.0f : 0.0f;
    auto reference = audio;
    play (*gated, audio);
    play (*open, reference);
    // While the key plays, the tail comes through as it would ungated, and for most of Gate Hold after.
    CHECK (std::abs (ratioDb (audio[0], reference[0], 12000, 24000)) < 0.1);
    CHECK (std::abs (ratioDb (audio[0], reference[0], 25000, 34000)) < 0.1);
    // After Gate Hold and Gate Release the ungated tail rings on and the gated one is silent.
    CHECK (peak (reference[0], 48000, 96000) > 0.01f);
    CHECK (peak (audio[0], 48000, 96000) < 1.0e-6f);
}

TEST_CASE ("Auto Gate opens on a key at any level, where Gate Threshold set at the top would keep it shut, and closes after Gate Hold")
{
    // A tone for half a second, faded out over 20 ms, then silence.
    const auto toneThenSilence = [] (float level) {
        auto audio = tone (96000, level, 1000.0);
        for (auto& channel : audio)
            for (std::size_t i = 23040; i < channel.size(); ++i)
                channel[i] *= i < 24000 ? static_cast<float> (24000 - i) / 960.0f : 0.0f;
        return audio;
    };
    auto settings = wetHall();
    settings.gateOn = true;
    settings.gateThresholdDb = 0.0;
    settings.gateHoldMs = 250.0;
    for (const float level : { 0.5f, 0.06f, 0.008f })
    {
        CAPTURE (level);
        auto audio = toneThenSilence (level), reference = audio;
        auto gated = prepared (settings);
        auto open = prepared (wetHall());
        play (*gated, audio);
        play (*open, reference);
        // While the key plays the tail comes through as it would ungated, then closes after Gate Hold.
        CHECK (std::abs (ratioDb (audio[0], reference[0], 12000, 24000)) < 0.5);
        CHECK (peak (reference[0], 48000, 96000) > 0.001f * level);
        CHECK (peak (audio[0], 48000, 96000) < 1.0e-6f);
    }
    // With Auto off the same Gate Threshold at the top shuts it once Gate Hold and Gate Release from the start are over.
    settings.gateAuto = false;
    auto audio = toneThenSilence (0.2f);
    auto shut = prepared (settings);
    play (*shut, audio);
    CHECK (peak (audio[0], 20000, 24000) < 1.0e-6f);
}

TEST_CASE ("Gate Hold synced is its Note Value's length at the tempo, within Gate Hold's range")
{
    reverb1::Settings settings;
    settings.gateHoldMs = 120.0;
    CHECK (std::abs (reverb1::gateHoldSeconds (settings, 120.0) - 0.12) < 1.0e-9);
    settings.gateHoldSync = true;
    settings.gateHoldNote = { plugkit::NoteLength::eighth, plugkit::NoteFeel::straight };
    CHECK (std::abs (reverb1::gateHoldSeconds (settings, 120.0) - 0.25) < 1.0e-9);
    settings.gateHoldNote = { plugkit::NoteLength::quarter, plugkit::NoteFeel::straight };
    CHECK (std::abs (reverb1::gateHoldSeconds (settings, 60.0) - 1.0) < 1.0e-9);
    // A half note at 60 bpm is 2 s: Gate Hold's top, 1 s.
    settings.gateHoldNote = { plugkit::NoteLength::half, plugkit::NoteFeel::straight };
    CHECK (std::abs (reverb1::gateHoldSeconds (settings, 60.0) - 1.0) < 1.0e-9);
}

TEST_CASE ("Key Source Sidechain: the Sidechain keys Duck and the Gate, stereo or mono, and with none connected Duck doesn't duck and the Gate stays open")
{
    auto settings = wetHall();
    settings.keySource = reverb1::KeySource::sidechain;
    settings.duck = 1.0;
    settings.gateOn = true;
    settings.gateThresholdDb = -30.0;

    // No Sidechain: the same as Duck 0 and Gate Off, bit for bit.
    auto none = prepared (settings);
    auto off = prepared (wetHall());
    auto a = tone (48000, 0.5f), b = a;
    play (*none, a);
    play (*off, b);
    CHECK (a == b);

    // A silent Sidechain closes the Gate: the input alone, however loud, doesn't open it.
    const Channels silent (2, std::vector<float> (48000));
    auto closed = prepared (settings);
    auto c = tone (48000, 0.5f);
    play (*closed, c, &silent);
    CHECK (peak (c[0], 24000, 48000) < 1.0e-6f);

    // A loud Sidechain, stereo or mono, opens the Gate and ducks the tail by 24 dB.
    for (const int keyChannels : { 2, 1 })
    {
        CAPTURE (keyChannels);
        const auto key = tone (48000, 0.5f, 90.0);
        Channels loud;
        for (int ch = 0; ch < keyChannels; ++ch)
            loud.push_back (key[0]);
        auto keyed = prepared (settings);
        auto d = tone (48000, 0.5f), e = d;
        play (*keyed, d, &loud);
        auto reference = prepared (wetHall());
        play (*reference, e);
        CHECK (std::abs (ratioDb (d[0], e[0], 24000, 48000) + 24.0) < 0.5);
    }
}

TEST_CASE ("Key Listen follows the selected detector input and stays out of the reverb tank")
{
    auto settings = wetHall();
    settings.keySource = reverb1::KeySource::sidechain;
    settings.duck = 0.3;
    auto reference = prepared (settings);
    auto listening = prepared (settings);
    settings.keyListen = true;
    listening->setSettings (settings);
    const auto external = plugkit::test::noise (2, 24000, 123);
    auto heard = tone (24000, 0.5f);
    auto normal = heard;
    play (*reference, normal, &external, 257);
    play (*listening, heard, &external, 257);
    for (std::size_t ch = 0; ch < 2; ++ch)
        CHECK (std::equal (heard[ch].begin() + 12000, heard[ch].end(), external[ch].begin() + 12000));

    settings.keyListen = false;
    listening->setSettings (settings);
    normal = heard = tone (24000, 0.0f);
    play (*reference, normal);
    play (*listening, heard);
    CHECK (peak (normal[0], 12000, 24000) > 0.0f);
    for (std::size_t ch = 0; ch < 2; ++ch)
        CHECK (std::equal (heard[ch].begin() + 12000, heard[ch].end(), normal[ch].begin() + 12000));
}

TEST_CASE ("Key Listen hears trimmed Internal, silence for absent External and the normal bypass path under Global Bypass")
{
    auto settings = wetHall();
    settings.keyListen = true;
    settings.inputGainDb = -6.0;
    auto engine = prepared (settings);
    const auto input = tone (24000, 0.5f);
    auto audio = input;
    play (*engine, audio);
    CHECK (std::abs (peak (audio[0], 12000, 24000) - 0.25059f) < 0.0001f);

    settings.keySource = reverb1::KeySource::sidechain;
    engine->setSettings (settings);
    audio = input;
    play (*engine, audio);
    CHECK (peak (audio[0], 12000, 24000) == 0.0f);

    settings.globalBypass = true;
    engine = prepared (settings);
    audio = input;
    play (*engine, audio);
    CHECK (audio == input);
}
