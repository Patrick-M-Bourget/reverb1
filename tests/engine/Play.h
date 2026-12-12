#pragma once

// What reverb1's Engine tests share: an Engine prepared with settings, audio played through it a host's block at a time
// with the Sidechain's matching samples beside it, and the plain reverb a test measures.

#include "reverb1/Engine.h"

#include <plugkit/test/Signals.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <vector>

namespace reverb1::test
{

using plugkit::test::Channels;

// An Engine prepared at sampleRate for stereo blocks of up to 512, with settings (and transport) from the start.
inline std::unique_ptr<Engine> prepared (const Settings& settings, double sampleRate = 48000.0, const plugkit::Transport& transport = {})
{
    auto engine = std::make_unique<Engine>();
    engine->setSettings (settings);
    engine->setTransport (transport);
    engine->prepare (sampleRate, 512, 2);
    return engine;
}

// Plays audio through engine in place, in blocks of blockSize, the Sidechain's matching samples beside it (or none).
inline void play (Engine& engine, Channels& audio, const Channels* sidechain = nullptr, int blockSize = 512)
{
    const int length = static_cast<int> (audio[0].size());
    std::vector<float*> main (audio.size());
    std::vector<const float*> key;
    for (int start = 0; start < length; start += blockSize)
    {
        const int n = std::min (blockSize, length - start);
        for (std::size_t ch = 0; ch < audio.size(); ++ch)
            main[ch] = audio[ch].data() + start;
        key.clear();
        if (sidechain != nullptr)
            for (const auto& channel : *sidechain)
                key.push_back (channel.data() + start);
        const plugkit::ConstAudioBlock keyBlock { key.data(), static_cast<int> (key.size()), n };
        engine.process ({ main.data(), static_cast<int> (main.size()), n }, sidechain != nullptr ? &keyBlock : nullptr);
    }
}

// The reverb alone, as a test measures it: all wet, no Pre-delay, Low Cut and Tone off, Low Decay and High Decay at x1,
// and no early reflections (Distance 100%), the other settings at their defaults.
inline Settings plainTail (Space space, double decaySeconds)
{
    Settings settings;
    settings.space = space;
    settings.decaySeconds = decaySeconds;
    settings.mix = 1.0;
    settings.preDelayMs = 0.0;
    settings.lowCutHz = 0.0;
    settings.toneHz = 0.0;
    settings.lowDecay = 1.0;
    settings.highDecay = 1.0;
    settings.distance = 1.0;
    return settings;
}

// The left output's response to a unit impulse on both channels, seconds long.
inline std::vector<float> impulseResponse (Engine& engine, double sampleRate, double seconds)
{
    Channels audio (2, std::vector<float> (static_cast<std::size_t> (seconds * sampleRate)));
    audio[0][0] = audio[1][0] = 1.0f;
    play (engine, audio);
    return audio[0];
}

} // namespace reverb1::test
