// The Plugin Shell's buses: stereo out from a mono or a stereo track, and the optional Sidechain, which keys Duck and
// Gate. The layouts a host can offer, and playing with any of them. Adapted from delay1's tests/plugin/SidechainTest.cpp
// (delay1 at 980dae7).

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include "plugkit/test/OfflineAudition.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <tuple>

namespace
{

juce::AudioProcessor::BusesLayout layoutOf (const juce::AudioChannelSet& main, const juce::AudioChannelSet& sidechain)
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (main);
    layout.inputBuses.add (sidechain);
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    return layout;
}

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            ranged->setValueNotifyingHost (ranged->convertTo0to1 (plain));
}

} // namespace

TEST_CASE ("Mono and stereo tracks play out in stereo, with a stereo, mono or no Sidechain")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo(), none = juce::AudioChannelSet::disabled();
    for (const auto& main : { mono, stereo })
        for (const auto& sidechain : { mono, stereo, none })
        {
            CAPTURE (main.getDescription(), sidechain.getDescription());
            CHECK (processor.checkBusesLayoutSupported (layoutOf (main, sidechain)));
        }
    juce::AudioProcessor::BusesLayout monoOut;
    monoOut.inputBuses.add (mono);
    monoOut.inputBuses.add (none);
    monoOut.outputBuses.add (mono);
    CHECK_FALSE (processor.checkBusesLayoutSupported (monoOut));
    CHECK_FALSE (processor.checkBusesLayoutSupported (layoutOf (stereo, juce::AudioChannelSet::create5point1())));
    CHECK_FALSE (processor.checkBusesLayoutSupported (layoutOf (juce::AudioChannelSet::create5point1(), none)));
}

TEST_CASE ("Without Key Listen the Sidechain is never heard: a loud one leaves the output as it is")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    for (const auto& main : { mono, stereo })
        for (const auto& sidechain : { mono, stereo, juce::AudioChannelSet::disabled() })
        {
            CAPTURE (main.getDescription(), sidechain.getDescription());
            host::TemporaryProcessor processor;
            REQUIRE (processor.setBusesLayout (layoutOf (main, sidechain)));
            processor.prepareToPlay (48000.0, 256);
            const int mainChannels = processor.getMainBusNumInputChannels();
            const int keyChannels = processor.getChannelCountOfBus (true, 1);
            juce::AudioBuffer<float> buffer (std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels()), 256);
            juce::MidiBuffer midi;
            for (int block = 0; block < 100; ++block)
            {
                buffer.clear();
                for (int ch = 0; ch < keyChannels; ++ch)
                    for (int i = 0; i < 256; ++i)
                        buffer.setSample (mainChannels + ch, i, static_cast<float> (std::sin (0.1 * (block * 256 + i))));
                processor.processBlock (buffer, midi);
                for (int ch = 0; ch < 2; ++ch)
                    REQUIRE (buffer.getMagnitude (ch, 0, 256) == 0.0f);
            }
            CHECK (processor.sidechainConnected() == (keyChannels > 0));
            processor.releaseResources();
        }
}

TEST_CASE ("A mono track plays on both sides, and a mono Sidechain sharing its buffer still keys the Gate")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto mono = juce::AudioChannelSet::mono();
    // The host's buffer holds the track in channel 0 and the Sidechain in channel 1, which is also the output's right
    // side. A quiet track (-40 dBFS) all wet, gated at -20 dB on a loud Sidechain: the Gate opens only if the
    // Sidechain is read before the track is copied over it. Dry (Mix 0%), the track comes out the same on both sides.
    const auto play = [&] (float mixPercent, bool keyed) {
        host::TemporaryProcessor processor;
        REQUIRE (processor.setBusesLayout (layoutOf (mono, mono)));
        set (processor, reverb1::parameters::mixId, mixPercent);
        set (processor, reverb1::parameters::keySourceId, 1.0f);
        set (processor, reverb1::parameters::gateId, 1.0f);
        set (processor, reverb1::parameters::gateThresholdId, -20.0f);
        processor.prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> buffer (std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels()), 256);
        juce::MidiBuffer midi;
        double left = 0.0, right = 0.0, difference = 0.0;
        for (int block = 0; block < 200; ++block)
        {
            buffer.clear();
            for (int i = 0; i < 256; ++i)
            {
                const int n = block * 256 + i;
                buffer.setSample (0, i, static_cast<float> (0.01 * std::sin (0.05 * n)));
                if (keyed)
                    buffer.setSample (1, i, static_cast<float> (0.9 * std::sin (0.3 * n)));
            }
            const juce::AudioBuffer<float> input (buffer);
            processor.processBlock (buffer, midi);
            if (block >= 100)
                for (int i = 0; i < 256; ++i)
                {
                    left += buffer.getSample (0, i) * buffer.getSample (0, i);
                    right += buffer.getSample (1, i) * buffer.getSample (1, i);
                    difference = std::max (difference, std::abs (static_cast<double> (buffer.getSample (1, i)) - input.getSample (0, i)));
                }
        }
        processor.releaseResources();
        return std::tuple { left, right, difference };
    };

    const auto [dryLeft, dryRight, dryDifference] = play (0.0f, true);
    CHECK (dryLeft > 0.0);
    CHECK (dryDifference == 0.0);
    CHECK (dryLeft == dryRight);

    const auto [openLeft, openRight, openDifference] = play (100.0f, true);
    const auto [closedLeft, closedRight, closedDifference] = play (100.0f, false);
    CAPTURE (openLeft, openRight, closedLeft, closedRight);
    CHECK (10.0 * std::log10 ((closedLeft + closedRight) / (openLeft + openRight)) < -40.0);
}

TEST_CASE ("Duck activity follows the measured key and clears during bypass")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, reverb1::parameters::duckId, 50.0f);
    processor.prepareToPlay (48000.0, 256);
    juce::AudioBuffer<float> buffer (processor.getTotalNumInputChannels(), 256);
    juce::MidiBuffer midi;
    const auto play = [&] {
        buffer.clear();
        for (int i = 0; i < 256; ++i)
            buffer.setSample (0, i, 0.5f);
        processor.processBlock (buffer, midi);
    };
    for (int i = 0; i < 100; ++i)
        play();
    CHECK (std::abs (processor.readLevels().duckReductionDb - 12.0) < 0.01);
    processor.processBlockBypassed (buffer, midi);
    CHECK (processor.readLevels().duckReductionDb == 0.0);
    set (processor, reverb1::parameters::duckGateBypassId, 1.0f);
    play();
    CHECK (processor.readLevels().duckReductionDb == 0.0);
    processor.releaseResources();
}

TEST_CASE ("Key Listen hears a mono Sidechain shared with the right output and never comes back with a session")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto mono = juce::AudioChannelSet::mono();
    REQUIRE (processor.setBusesLayout (layoutOf (mono, mono)));
    set (processor, reverb1::parameters::keySourceId, 1.0f);
    processor.prepareToPlay (48000.0, 64);
    processor.setKeyListen (true);
    juce::AudioBuffer<float> audio (2, 257);
    juce::MidiBuffer midi;
    for (int block = 0; block < 64; ++block)
    {
        audio.clear();
        std::fill_n (audio.getWritePointer (1), 257, 0.25f);
        processor.processBlock (audio, midi);
    }
    for (int ch = 0; ch < 2; ++ch)
        CHECK (std::all_of (audio.getReadPointer (ch), audio.getReadPointer (ch) + 257, [] (float sample) { return sample == 0.25f; }));

    juce::MemoryBlock state;
    processor.getStateInformation (state);
    processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK_FALSE (processor.keyListen());
    processor.releaseResources();
}

TEST_CASE ("Key Listen releases on the audio block when External is unavailable or bypassed, without an editor")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto stereo = juce::AudioChannelSet::stereo();
    for (const auto& bus : { juce::AudioChannelSet::disabled(), stereo })
    {
        CAPTURE (bus.getDescription());
        host::TemporaryProcessor processor;
        REQUIRE (processor.setBusesLayout (layoutOf (stereo, bus)));
        processor.prepareToPlay (48000.0, 64);
        juce::AudioBuffer<float> audio (2 + bus.size(), 64);
        audio.clear();
        juce::MidiBuffer midi;
        processor.setKeyListen (true);
        processor.processBlock (audio, midi);
        CHECK (processor.keyListen());

        auto& state = processor.parameterState();
        state.getParameter (reverb1::parameters::keySourceId)->setValueNotifyingHost (1.0f);
        processor.processBlock (audio, midi);
        CHECK (processor.keyListen() == (bus == stereo));
        state.getParameter (reverb1::parameters::keySourceId)->setValueNotifyingHost (0.0f);
        processor.processBlock (audio, midi);
        CHECK (processor.keyListen() == (bus == stereo));

        processor.setKeyListen (true);
        processor.processBlockBypassed (audio, midi);
        CHECK_FALSE (processor.keyListen());
        processor.setKeyListen (true);
        state.getParameter (reverb1::parameters::globalBypassId)->setValueNotifyingHost (1.0f);
        processor.processBlock (audio, midi);
        CHECK_FALSE (processor.keyListen());
        processor.releaseResources();
    }
}

TEST_CASE ("Offline audio excludes a held detector audition from the first sample and resumes it live")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto stereo = juce::AudioChannelSet::stereo();
    REQUIRE (processor.setBusesLayout (layoutOf (stereo, stereo)));
    processor.parameterState().getParameter (reverb1::parameters::keySourceId)->setValueNotifyingHost (1.0f);
    processor.setKeyListen (true);
    plugkit::test::checkOfflineAudition (processor);
}
