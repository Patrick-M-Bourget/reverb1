#include "reverb1/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <plugkit/test/AllocationGuard.h>

#include <vector>

TEST_CASE ("Engine does not allocate while processing or taking new settings and transports")
{
    constexpr int blockSize = 512;
    reverb1::Engine engine;
    engine.prepare (48000.0, blockSize, 2);
    std::vector<float> left (blockSize, 0.5f), right (blockSize, -0.5f), key (blockSize, 0.25f);
    float* channels[] = { left.data(), right.data() };
    const float* keyChannels[] = { key.data(), key.data() };

    plugkit::test::AllocationGuard guard;
    for (int block = 0; block < 64; ++block)
    {
        // Every setting moving every block, and blocks of every length.
        reverb1::Settings settings;
        settings.space = reverb1::spaces[static_cast<std::size_t> (block % 4)];
        settings.decaySeconds = block % 8 == 7 ? reverb1::infiniteDecay : 0.2 + 0.3 * block;
        settings.preDelayMs = 7.0 * block;
        settings.preDelaySync = block % 2 == 0;
        settings.preDelayNote = plugkit::noteValueAt (block % reverb1::noteValueCount, reverb1::noteValueCount);
        settings.mix = (block % 11) / 10.0;
        settings.toneHz = block % 4 == 0 ? 0.0 : 1000.0 + 250.0 * block;
        settings.distance = (block % 6) / 5.0;
        settings.shimmer = (block % 5) / 4.0;
        settings.duck = (block % 3) / 2.0;
        settings.gateOn = block % 4 > 1;
        settings.gateThresholdDb = -block;
        settings.freeze = block % 9 > 5;
        settings.size = 0.5 + (block % 7) / 4.0;
        settings.lowCutHz = block % 3 == 0 ? 0.0 : 20.0 + 15.0 * block;
        settings.lowDecay = 0.5 + (block % 4) / 2.0;
        settings.highDecay = 0.2 + (block % 5) / 5.0;
        settings.modulation = (block % 7) / 6.0;
        settings.diffusion = (block % 9) / 8.0;
        settings.width = (block % 7) / 4.0;
        settings.shimmerSemitones = reverb1::shimmerIntervals[static_cast<std::size_t> (block % 5)];
        settings.gateHoldMs = 10.0 + 15.0 * block;
        settings.gateReleaseMs = 10.0 + 15.0 * block;
        settings.keySource = reverb1::keySources[static_cast<std::size_t> (block % 2)];
        settings.output.gainDb = 3.0 * (block % 17) - 24.0;
        settings.output.pan = (block % 5) / 2.0 - 1.0;
        settings.output.panMode = block % 2 == 0 ? plugkit::PanMode::LeftRight : plugkit::PanMode::MidSide;
        settings.output.phaseInvert = block % 3 == 0;
        settings.autoGain = block % 4 != 0;
        settings.globalBypass = block % 5 == 4;
        engine.setSettings (settings);
        plugkit::Transport transport;
        transport.bpm = 60.0 + block;
        transport.playing = true;
        transport.ppqPosition = 0.25 * block;
        engine.setTransport (transport);
        const int length = block % 3 == 0 ? blockSize : 1 + (block * 37) % blockSize;
        const plugkit::ConstAudioBlock sidechain { keyChannels, 2, length };
        engine.process ({ channels, 2, length }, block % 2 == 0 ? &sidechain : nullptr);
    }

    REQUIRE (guard.allocations() == 0);
}
