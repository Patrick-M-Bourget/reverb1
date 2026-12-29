// What the host hears of the Engine's tail and latency: the tail for the settings the host parameters hold, the latency
// at prepareToPlay(), and the latency again after a block plays with a setting changed, once the message thread reports
// it (as LatencyReporter's timer does).

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

namespace
{

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            ranged->setValueNotifyingHost (ranged->convertTo0to1 (plain));
}

void playBlock (juce::AudioProcessor& processor, int blockSize)
{
    juce::AudioBuffer<float> buffer (std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels()), blockSize);
    buffer.clear();
    juce::MidiBuffer midi;
    processor.processBlock (buffer, midi);
}

} // namespace

TEST_CASE ("The host tail covers the Hall diffuser at short Decay and follows Size")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, reverb1::parameters::decayId, 0.2f);
    set (processor, reverb1::parameters::distanceId, 100.0f);
    CHECK (std::abs (processor.getTailLengthSeconds() - 0.54) < 1.0e-6);
    set (processor, reverb1::parameters::sizeId, 200.0f);
    CHECK (std::abs (processor.getTailLengthSeconds() - 1.04) < 1.0e-6);
}

TEST_CASE ("The host is told the Engine's tail for the settings the host parameters hold")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    CHECK (processor.getTailLengthSeconds() == reverb1::Engine::tailSecondsFor (processor.heldSettings()));

    set (processor, reverb1::parameters::outputGainId, -9.0f);
    CHECK (processor.getTailLengthSeconds() == reverb1::Engine::tailSecondsFor (processor.heldSettings()));
    set (processor, reverb1::parameters::globalBypassId, 1.0f);
    CHECK (processor.getTailLengthSeconds() == reverb1::Engine::tailSecondsFor (processor.heldSettings()));
}

TEST_CASE ("The host is told of an endless tail under Freeze and Infinite Decay")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    CHECK (std::isfinite (processor.getTailLengthSeconds()));
    processor.setFreeze (true);
    CHECK (std::isinf (processor.getTailLengthSeconds()));
    processor.setFreeze (false);
    CHECK (std::isfinite (processor.getTailLengthSeconds()));
    set (processor, reverb1::parameters::decayId, 20.0f);
    CHECK (std::isinf (processor.getTailLengthSeconds()));
}

TEST_CASE ("The host is told the Engine's latency at prepareToPlay, and again after a setting changes it")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0 })
    {
        host::TemporaryProcessor processor;
        processor.setRateAndBufferSizeDetails (sampleRate, 512);
        processor.prepareToPlay (sampleRate, 512);
        CHECK (processor.getLatencySamples() == reverb1::Engine::latencySamplesFor (processor.heldSettings(), sampleRate));

        set (processor, reverb1::parameters::outputGainId, 6.0f);
        playBlock (processor, 512);
        processor.reportLatency();
        CHECK (processor.getLatencySamples() == reverb1::Engine::latencySamplesFor (processor.heldSettings(), sampleRate));

        set (processor, reverb1::parameters::globalBypassId, 1.0f);
        playBlock (processor, 512);
        processor.reportLatency();
        CHECK (processor.getLatencySamples() == reverb1::Engine::latencySamplesFor (processor.heldSettings(), sampleRate));
        processor.releaseResources();
    }
}

namespace
{

// A play head at a steady tempo, as a host's is while it plays.
struct SteadyPlayHead : juce::AudioPlayHead
{
    double bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo position;
        position.setBpm (bpm);
        position.setIsPlaying (true);
        return position;
    }
};

} // namespace

TEST_CASE ("The tail follows the host's tempo, once a block has played at it")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    SteadyPlayHead playHead;
    playHead.bpm = 30.0;
    processor.setPlayHead (&playHead);
    processor.prepareToPlay (48000.0, 512);
    // Pre-delay synced to a 1/4: 0.5 s at 120 BPM, 2 s at 30 BPM, so the tail grows by 1.5 s.
    set (processor, reverb1::parameters::preDelaySyncId, 1.0f);
    set (processor, reverb1::parameters::preDelayNoteId,
         static_cast<float> (plugkit::noteValueIndex ({ plugkit::NoteLength::quarter, plugkit::NoteFeel::straight }, reverb1::noteValueCount)));
    const double at120 = processor.getTailLengthSeconds();
    CHECK (std::abs (at120 - reverb1::Engine::tailSecondsFor (processor.heldSettings(), 120.0)) < 1.0e-12);
    playBlock (processor, 512);
    CHECK (processor.tempo() == 30.0);
    CHECK (std::abs (processor.getTailLengthSeconds() - reverb1::Engine::tailSecondsFor (processor.heldSettings(), 30.0)) < 1.0e-12);
    CHECK (std::abs (processor.getTailLengthSeconds() - at120 - 1.5) < 1.0e-9);
    processor.setPlayHead (nullptr);
}
