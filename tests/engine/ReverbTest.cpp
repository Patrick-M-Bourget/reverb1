// The reverb as the spec's Tests measure it: its RT60 is Decay within 10% for every Space; High Decay x0.5 halves the
// high band's RT60; its echoes are dense by 100 ms in Hall and by 10 ms in Plate; Freeze holds the tail within 0.5 dB
// over 30 s and lets nothing new in; a synced Pre-delay of 1/16 at 120 BPM puts the first reflection 125 ms late;
// Shimmer raises the tail's spectral centroid as it rings, and Shimmer 0% leaves it bit for bit as with no shifter;
// Infinite holds the tail, and holds it under its ceiling while the input plays on; and the wet level is the one the
// Engine's header documents. Character's default plays as the old Modulation and Diffusion did, and Decay reads true
// at either end of it. Far away the tail starts later and the early reflections are darker, and at Distance 0 neither.

#include "Play.h"

#include "plugkit/Svf.h"

#include <plugkit/test/Decay.h>
#include <plugkit/test/Signals.h>
#include <plugkit/test/Spectrum.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace reverb1;
using reverb1::test::Channels;
using reverb1::test::impulseResponse;
using reverb1::test::plainTail;
using reverb1::test::play;
using reverb1::test::prepared;

namespace
{

constexpr double sampleRate = 48000.0;
// The echo density (plugkit's echoDensity, Gaussian noise reading 1) a Space's echoes are dense by.
constexpr double echoDensityFloor = 0.7;

double rmsDb (const std::vector<float>& samples, std::size_t from, std::size_t count)
{
    return plugkit::test::rmsDb (samples.data() + from, static_cast<int> (count));
}

// A response through a band: two second-order high-passes at low and two low-passes at high (Butterworth SVFs), so
// the band's edges fall at 24 dB an octave, as plugkit's own tank test reads its bands.
std::vector<float> band (const std::vector<float>& response, double low, double high, double rate)
{
    const auto highPass = plugkit::svf (plugkit::SvfShape::highPass, low, 0.7071, 0.0, rate);
    const auto lowPass = plugkit::svf (plugkit::SvfShape::lowPass, high, 0.7071, 0.0, rate);
    plugkit::SvfState a, b, c, d;
    std::vector<float> out (response.size());
    for (std::size_t n = 0; n < response.size(); ++n)
        out[n] = static_cast<float> (d.process (lowPass, c.process (lowPass, b.process (highPass, a.process (highPass, static_cast<double> (response[n]))))));
    return out;
}

// The spectral centroid, in Hz, of the 4096 samples from from on: the amplitude-weighted mean of the bins' frequencies.
double centroidHz (const std::vector<float>& samples, std::size_t from)
{
    const std::vector<float> piece (samples.begin() + static_cast<std::ptrdiff_t> (from),
                                    samples.begin() + static_cast<std::ptrdiff_t> (from) + plugkit::test::spectrumLength);
    const auto spectrum = plugkit::test::amplitudes (piece);
    double weighted = 0.0, total = 0.0;
    for (std::size_t b = 1; b < spectrum.size(); ++b)
    {
        weighted += spectrum[b] * static_cast<double> (b);
        total += spectrum[b];
    }
    return weighted / total * sampleRate / plugkit::test::spectrumLength;
}

} // namespace

TEST_CASE ("Short tank decay follows the dial across Space, Size and Character", "[response]")
{
    for (const auto space : spaces)
        for (const double size : { 0.5, 1.0, 2.0 })
            for (const double character : { 0.0, 0.3, 1.0 })
                for (const double decay : { 0.2, 0.25, 0.3, 0.4, 0.5, 0.8, 1.0 })
                {
                    auto settings = plainTail (space, decay);
                    settings.size = size;
                    settings.character = character;
                    auto engine = prepared (settings);
                    const auto response = impulseResponse (*engine, sampleRate, 2.0);
                    const double measured = plugkit::test::rt60 (response, sampleRate);
                    const double late = plugkit::test::rt60 (response, sampleRate, -25.0, -55.0);
                    INFO ("short-grid " << spaceName (space) << "," << size << "," << character << "," << decay
                                        << "," << measured << "," << late);
                    CHECK (std::abs (measured / decay - 1.0) < 0.1);
                }
}

TEST_CASE ("Short diffuse tails fall below -60 dB by the host end")
{
    for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (const double decay : { 0.2, 0.25 })
        {
            auto settings = plainTail (Space::hall, decay);
            settings.toneHz = 20000.0;
            const auto end = static_cast<std::size_t> (std::ceil (Engine::tailSecondsFor (settings) * rate));
            auto engine = prepared (settings, rate);
            const auto response = impulseResponse (*engine, rate, 1.0);
            REQUIRE (end < response.size());
            float peak = 0.0f;
            for (auto i = end; i < response.size(); ++i)
                peak = std::max (peak, std::abs (response[i]));
            CAPTURE (rate, decay, peak);
            CHECK (peak < 0.001f);
        }
}

TEST_CASE ("Short Hall decay and residual peak at the reported end", "[.measurement]")
{
    for (const double decay : { 0.2, 0.25, 0.3, 0.4, 0.5 })
    {
        const auto settings = plainTail (Space::hall, decay);
        auto engine = prepared (settings);
        const auto response = impulseResponse (*engine, sampleRate, decay + 1.0);
        const double measured = plugkit::test::rt60 (response, sampleRate);
        const double end = Engine::tailSecondsFor (settings);
        float peak = 0.0f;
        for (auto i = static_cast<std::size_t> (std::ceil (end * sampleRate)); i < response.size(); ++i)
            peak = std::max (peak, std::abs (response[i]));
        INFO (decay << " s: RT60 " << measured << " s, end " << end << " s, residual peak " << peak);
        CHECK (measured > 0.0);
        CHECK (std::isfinite (measured));
        CHECK (peak < 0.001f);
    }
}

TEST_CASE ("Hall high band with Tone off and at the host maximum")
{
    constexpr double decay = 2.5;
    for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (const double tone : { 0.0, 20000.0 })
        {
            auto settings = plainTail (Space::hall, decay);
            settings.toneHz = tone;
            auto engine = prepared (settings, rate);
            const auto response = impulseResponse (*engine, rate, decay + 0.5);
            const double high = plugkit::test::rt60 (band (response, 5657.0, 11314.0, rate), rate);
            INFO (rate << " Hz, Tone " << tone << " Hz: high RT60 " << high << " s");
            CHECK (std::isfinite (high));
            CHECK (high > 0.0);
            // Match the existing 48 kHz decay at the bright end of Tone.
            const double reference = tone == 0.0 ? decay : 2.28;
            CHECK (std::abs (high / reference - 1.0) < 0.05);
        }
}

TEST_CASE ("Hall with a flat tank tracks 2.5 seconds at all supported sample rates")
{
    constexpr double decay = 2.5;
    for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        auto engine = prepared (plainTail (Space::hall, decay), rate);
        const double measured = plugkit::test::rt60 (impulseResponse (*engine, rate, decay + 0.5), rate);
        INFO (rate << " Hz: RT60 " << measured << " s");
        CHECK (std::abs (measured / decay - 1.0) < 0.1);
    }
}

TEST_CASE ("The measured RT60 is Decay within 10%, at 0.5, 2.4 and 8 s, in every Space")
{
    for (const auto space : spaces)
        for (const double decay : { 0.5, 2.4, 8.0 })
        {
            auto engine = prepared (plainTail (space, decay));
            const double measured = plugkit::test::rt60 (impulseResponse (*engine, sampleRate, decay + 0.5), sampleRate);
            INFO (spaceName (space) << ", Decay " << decay << " s: RT60 " << measured << " s");
            CHECK (std::abs (measured / decay - 1.0) < 0.1);
        }
}

TEST_CASE ("Character's default plays as Modulation 30% and Diffusion 80% did, and Decay reads true at every Character")
{
    const auto defaults = characterVoicing (Settings {}.character);
    CHECK (std::abs (defaults.modulation - 0.3) < 1.0e-12);
    CHECK (std::abs (defaults.diffusion - 0.8) < 1.0e-12);
    CHECK (std::abs (defaults.reflectionGainDb) < 1.0e-12);
    // Clean to lively to chorus: the wobble only grows and the Diffuser only thins as Character rises.
    double lastModulation = -1.0, lastDiffusion = 2.0;
    for (int step = 0; step <= 20; ++step)
    {
        const auto v = characterVoicing (step / 20.0);
        CHECK (v.modulation >= lastModulation);
        CHECK (v.diffusion <= lastDiffusion);
        lastModulation = v.modulation;
        lastDiffusion = v.diffusion;
    }
    CHECK (std::abs (characterVoicing (0.0).modulation) < 1.0e-12);
    CHECK (std::abs (characterVoicing (1.0).modulation - 1.0) < 1.0e-12);
    CHECK (std::abs (characterVoicing (2.0).modulation - 1.0) < 1.0e-12);
    constexpr double decay = 2.4;
    for (const double character : { 0.0, 1.0 })
    {
        auto settings = plainTail (Space::hall, decay);
        settings.character = character;
        auto engine = prepared (settings);
        const double measured = plugkit::test::rt60 (impulseResponse (*engine, sampleRate, decay + 0.5), sampleRate);
        INFO ("Character " << character << ": RT60 " << measured << " s");
        CHECK (std::abs (measured / decay - 1.0) < 0.1);
    }
}

TEST_CASE ("High Decay x0.5 gives a high band's RT60 half the mid band's")
{
    // At 96 kHz, where the band-limiting SVFs are exact over the high band (12 to 24 kHz). The mid band, 500 Hz to
    // 1 kHz, sits an octave clear of the tank's crossovers (250 Hz and 4 kHz).
    constexpr double rate = 96000.0;
    constexpr double decay = 2.4;
    for (const auto space : spaces)
    {
        auto settings = plainTail (space, decay);
        settings.highDecay = 0.5;
        auto engine = prepared (settings, rate);
        const auto response = impulseResponse (*engine, rate, decay + 0.5);
        const double mid = plugkit::test::rt60 (band (response, 500.0, 1000.0, rate), rate);
        const double high = plugkit::test::rt60 (band (response, 12000.0, 24000.0, rate), rate);
        INFO (spaceName (space) << ": mid " << mid << " s, high " << high << " s");
        CHECK (std::abs (mid / decay - 1.0) < 0.1);
        CHECK (std::abs (high / mid / 0.5 - 1.0) < 0.1);
    }
}

TEST_CASE ("Far away the tail starts later and the early reflections are darker; at Distance 0 neither")
{
    const auto none = distanceVoicing (0.0);
    CHECK ((none.tailOnsetMs == 0.0 && none.earlyHighCutHz == 0.0 && none.extraDiffusion == 0.0));
    const auto far = distanceVoicing (1.0);
    CHECK (std::abs (far.tailOnsetMs - maxTailOnsetMs) < 1.0e-12);
    CHECK (std::abs (far.earlyHighCutHz - 5000.0) < 1.0e-9);
    CHECK (std::abs (far.extraDiffusion - maxExtraDiffusion) < 1.0e-12);
    CHECK (std::abs (distanceVoicing (1.0e-9).earlyHighCutHz - 12000.0) < 1.0e-3);

    // At Distance 100% only the tail plays: nothing before its 20 ms onset, then the tail.
    {
        auto settings = plainTail (Space::hall, 2.4);
        auto engine = prepared (settings);
        const auto response = impulseResponse (*engine, sampleRate, 0.1);
        const auto onset = static_cast<std::size_t> (maxTailOnsetMs / 1000.0 * sampleRate);
        float before = 0.0f, after = 0.0f;
        for (std::size_t i = 0; i < response.size(); ++i)
            (i < onset ? before : after) = std::max (i < onset ? before : after, std::abs (response[i]));
        INFO ("peak before 20 ms " << before << ", after " << after);
        CHECK (before == 0.0f);
        CHECK (after > 1.0e-3f);
    }

    // The early reflections alone (the first 5 ms, before a far tail's onset): their highs against their mids fall as
    // Distance moves away. Room's pattern lands its first reflections within 5 ms.
    const auto highsOverMids = [] (double distance)
    {
        auto settings = plainTail (Space::room, 2.4);
        settings.distance = distance;
        auto engine = prepared (settings, 96000.0);
        const auto response = impulseResponse (*engine, 96000.0, 0.1);
        const auto highs = band (response, 8000.0, 16000.0, 96000.0), mids = band (response, 1000.0, 2000.0, 96000.0);
        double h = 0.0, m = 0.0;
        for (std::size_t i = 0; i < static_cast<std::size_t> (0.005 * 96000.0); ++i)
        {
            h += static_cast<double> (highs[i]) * highs[i];
            m += static_cast<double> (mids[i]) * mids[i];
        }
        return h / m;
    };
    const double near = highsOverMids (0.25), farther = highsOverMids (0.5), farthest = highsOverMids (0.9);
    INFO ("early highs over mids: Distance 25% " << near << ", 50% " << farther << ", 90% " << farthest);
    CHECK (farther < near * 0.9);
    CHECK (farthest < farther * 0.9);
}

TEST_CASE ("A darker Tone shortens the high band's RT60, and High Decay still trims it")
{
    // Brightness: Tone's factor on High Decay is 1 at 20 kHz (and Off) and 0.5 at 1 kHz, log-spaced.
    CHECK (std::abs (brightnessDecayFactor (20000.0) - 1.0) < 1.0e-12);
    CHECK (std::abs (brightnessDecayFactor (0.0) - 1.0) < 1.0e-12);
    CHECK (std::abs (brightnessDecayFactor (1000.0) - 0.5) < 1.0e-12);
    CHECK (std::abs (brightnessDecayFactor (std::sqrt (20000.0 * 1000.0)) - 0.75) < 1.0e-12);

    // The highs measured above 4 kHz, the tank's high crossover, at 96 kHz as in the High Decay test: Tone's own cut
    // darkens what rings there too, so each step is compared by its RT60, not its level.
    constexpr double rate = 96000.0;
    constexpr double decay = 2.4;
    const auto highRt60 = [&] (double toneHz, double highDecay)
    {
        auto settings = plainTail (Space::hall, decay);
        settings.toneHz = toneHz;
        settings.highDecay = highDecay;
        auto engine = prepared (settings, rate);
        const auto response = impulseResponse (*engine, rate, decay + 0.5);
        return plugkit::test::rt60 (band (response, 4500.0, 9000.0, rate), rate);
    };
    const double bright = highRt60 (20000.0, 1.0), mid = highRt60 (8000.0, 1.0), dark = highRt60 (5000.0, 1.0);
    const double trimmed = highRt60 (8000.0, 0.5);
    INFO ("high band RT60: Tone 20 kHz " << bright << " s, 8 kHz " << mid << " s, 5 kHz " << dark << " s, 8 kHz with High Decay x0.5 " << trimmed << " s");
    CHECK (mid < bright * 0.95);
    CHECK (dark < mid * 0.95);
    // Near the crossover the trim only partly applies, so x0.5 shows as about x0.8 in this band.
    CHECK (trimmed < mid * 0.85);
}

TEST_CASE ("The echoes are dense by 100 ms in Hall and by 10 ms in Plate")
{
    // Each Space at its defaults but all wet, near (Distance 0, so the tail starts with the early reflections) and with
    // no Pre-delay, so time 0 is the input's.
    const auto densityAt = [] (Space space, double fromSeconds, double windowSeconds)
    {
        Settings settings;
        settings.space = space;
        settings.mix = 1.0;
        settings.distance = 0.0;
        settings.preDelayMs = 0.0;
        auto engine = prepared (settings);
        const auto response = impulseResponse (*engine, sampleRate, 0.5);
        const auto density = plugkit::test::echoDensity (response, sampleRate, windowSeconds);
        return density[static_cast<std::size_t> (std::lround (fromSeconds / windowSeconds))];
    };
    const double hall = densityAt (Space::hall, 0.1, 0.02);
    const double plate = densityAt (Space::plate, 0.01, 0.005);
    INFO ("Hall from 100 ms " << hall << ", Plate from 10 ms " << plate);
    // Gaussian noise reads 1.
    CHECK (hall > echoDensityFloor);
    CHECK (plate > echoDensityFloor);
}

TEST_CASE ("Freeze holds the tail within 0.5 dB over 30 s, and lets no new input in")
{
    const auto second = static_cast<std::size_t> (sampleRate);
    auto settings = plainTail (Space::hall, 1.0);
    settings.highDecay = 0.5;
    settings.toneHz = 3000.0;
    // Noise for a second, then Freeze, with the input silent for the half second Freeze takes to fade it out, and then
    // either loud noise again or silence: the two play the same, bit for bit.
    const auto render = [&] (bool playOn)
    {
        auto engine = prepared (settings);
        auto first = plugkit::test::noise (2, static_cast<int> (second), 3);
        play (*engine, first);
        auto frozen = settings;
        frozen.freeze = true;
        engine->setSettings (frozen);
        Channels rest (2, std::vector<float> (31 * second));
        if (playOn)
        {
            const auto loud = plugkit::test::noise (2, static_cast<int> (31 * second), 4);
            for (std::size_t ch = 0; ch < 2; ++ch)
                std::copy (loud[ch].begin() + static_cast<std::ptrdiff_t> (second / 2), loud[ch].end(),
                           rest[ch].begin() + static_cast<std::ptrdiff_t> (second / 2));
        }
        play (*engine, rest);
        return rest;
    };
    const auto silent = render (false);
    const auto played = render (true);
    CHECK (silent == played);

    for (std::size_t ch = 0; ch < 2; ++ch)
    {
        const double reference = rmsDb (silent[ch], second, second);
        for (std::size_t from = 2 * second; from + second <= silent[ch].size(); from += second)
        {
            INFO ("channel " << ch << ", second " << from / second);
            CHECK (std::abs (rmsDb (silent[ch], from, second) - reference) < 0.5);
        }
    }
}

TEST_CASE ("Pre-delay synced to 1/16 at 120 BPM puts the first reflection 125 ms late, and follows the tempo")
{
    // Room's first reflection lands 3.1 ms after the input at Size 100%. With Character 0 (no wobble) the reverb is the same
    // whenever the impulse arrives, so the whole response moves.
    auto settings = plainTail (Space::room, 1.0);
    settings.distance = 0.0;
    settings.character = 0.0;
    const auto firstSound = [] (const std::vector<float>& response)
    {
        std::size_t i = 0;
        while (i < response.size() && response[i] == 0.0f)
            ++i;
        return i;
    };
    const auto reflection = static_cast<std::size_t> (std::lround (0.0031 * sampleRate));
    auto unsynced = prepared (settings);
    const auto at0 = impulseResponse (*unsynced, sampleRate, 1.0);
    CHECK (firstSound (at0) == reflection);

    settings.preDelaySync = true;
    settings.preDelayNote = { plugkit::NoteLength::sixteenth, plugkit::NoteFeel::straight };
    for (const double bpm : { 120.0, 60.0 })
    {
        plugkit::Transport transport;
        transport.bpm = bpm;
        auto synced = prepared (settings, sampleRate, transport);
        const auto response = impulseResponse (*synced, sampleRate, 1.5);
        const auto late = static_cast<std::size_t> (std::lround (15.0 / bpm * sampleRate));
        INFO (bpm << " BPM: 1/16 is " << late << " samples");
        CHECK (firstSound (response) == late + reflection);
        bool same = true;
        for (std::size_t i = 0; i < at0.size() && i + late < response.size(); ++i)
            same = same && response[i + late] == at0[i];
        CHECK (same);
    }
}

TEST_CASE ("Pre-delay, Distance and Width return to their fixed taps after moving")
{
    Settings settings;
    settings.preDelayMs = 23.5;
    settings.distance = 0.7;
    auto fixed = prepared (settings);
    auto moving = prepared (settings);
    for (bool away : { true, false })
    {
        auto next = settings;
        if (away)
        {
            next.preDelayMs = 0.0;
            next.distance = 0.0;
            next.width = 0.25;
        }
        moving->setSettings (next);
        Channels silence (2, std::vector<float> (48000));
        play (*fixed, silence);
        play (*moving, silence, nullptr, 37);
    }
    auto reference = plugkit::test::noise (2, 24000, 177);
    auto result = reference;
    play (*fixed, reference);
    play (*moving, result, nullptr, 37);
    CHECK (result == reference);
}

TEST_CASE ("Shimmer at +12 raises the tail's spectral centroid as it rings, and Shimmer 0% plays as with no shifter")
{
    // A 300 Hz tone for 0.2 s into a long, bright Hall.
    const auto render = [] (double shimmer, int semitones)
    {
        auto settings = plainTail (Space::hall, 6.0);
        settings.shimmer = shimmer;
        settings.shimmerSemitones = semitones;
        auto engine = prepared (settings);
        auto audio = plugkit::test::stereo (plugkit::test::sine (300.0, -12.0, sampleRate, static_cast<int> (4 * sampleRate)));
        for (auto& channel : audio)
            std::fill (channel.begin() + static_cast<std::ptrdiff_t> (0.2 * sampleRate), channel.end(), 0.0f);
        play (*engine, audio);
        return audio[0];
    };
    const auto early = static_cast<std::size_t> (0.4 * sampleRate), late = static_cast<std::size_t> (3.0 * sampleRate);

    const auto shimmering = render (0.45, 12);
    const double rising = centroidHz (shimmering, late) / centroidHz (shimmering, early);
    const auto plain = render (0.0, 12);
    const double steady = centroidHz (plain, late) / centroidHz (plain, early);
    INFO ("centroid, 3 s against 0.4 s: Shimmer 45% x" << rising << ", Shimmer 0% x" << steady);
    CHECK (rising > 1.5);
    CHECK (steady < 1.2);

    // At 0% the shifter runs but none of it is heard: every interval plays the same, bit for bit.
    for (const int semitones : shimmerIntervals)
    {
        CAPTURE (semitones);
        CHECK (render (0.0, semitones) == plain);
    }
}

TEST_CASE ("Infinite holds the tail once the input stops, and under its ceiling while the input plays on")
{
    const auto second = static_cast<std::size_t> (sampleRate);
    const auto settings = plainTail (Space::hall, infiniteDecay);

    // Half a second of noise, then silence: the tail holds its level.
    auto held = prepared (settings);
    auto burst = plugkit::test::tailScene (2, sampleRate, 0.5, 10.5);
    for (auto& channel : burst)
        for (auto& sample : channel)
            sample *= 0.1f;
    play (*held, burst);
    const double reference = rmsDb (burst[0], second, second);
    for (std::size_t from = 2 * second; from + second <= burst[0].size(); from += second)
    {
        INFO ("second " << from / second);
        CHECK (std::abs (rmsDb (burst[0], from, second) - reference) < 0.5);
    }

    // Loud noise all the way: the tail rises to its ceiling and stays there.
    auto fed = prepared (settings);
    auto loud = plugkit::test::noise (2, static_cast<int> (20 * second), 5);
    play (*fed, loud);
    for (std::size_t from = 0; from + second <= loud[0].size(); from += second)
    {
        INFO ("second " << from / second << ": " << rmsDb (loud[0], from, second) << " dBFS");
        CHECK (rmsDb (loud[0], from, second) < Engine::infiniteCeilingDb + 1.5);
    }
    CHECK (rmsDb (loud[0], 19 * second, second) > Engine::infiniteCeilingDb - 3.0);
}

TEST_CASE ("Hall at its defaults, all wet, plays steady noise 3 dB under the input, and Size doesn't move its level")
{
    const auto second = static_cast<std::size_t> (sampleRate);
    const auto levelAt = [&] (double size)
    {
        Settings settings;
        settings.mix = 1.0;
        settings.size = size;
        auto engine = prepared (settings);
        auto audio = plugkit::test::pinkNoise (2, static_cast<int> (8 * second), -20.0, 6);
        play (*engine, audio);
        return 0.5 * (rmsDb (audio[0], 4 * second, 4 * second) + rmsDb (audio[1], 4 * second, 4 * second)) + 20.0;
    };
    const double atDefault = levelAt (1.0);
    INFO ("Hall at its defaults: " << atDefault << " dB against the input");
    CHECK (std::abs (atDefault + 3.0) < 1.0);
    for (const double size : { 0.5, 2.0 })
    {
        CAPTURE (size);
        CHECK (std::abs (levelAt (size) - atDefault) < 1.0);
    }
}
