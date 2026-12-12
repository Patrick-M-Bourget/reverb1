#include "Parameters.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/PresetSettings.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace
{

float value (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            return ranged->convertFrom0to1 (ranged->getValue());
    FAIL ("No host parameter has the ID " << id);
    return 0.0f;
}

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            ranged->setValueNotifyingHost (ranged->convertTo0to1 (plain));
}

} // namespace

TEST_CASE ("A saved session restores every parameter in a new instance, with Freeze off")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor saved;
    namespace ids = reverb1::parameters;
    // A value away from its default for each parameter, as the host saves it.
    const std::vector<std::pair<const char*, float>> values {
        { ids::spaceId, 3.0f },          { ids::decayId, 7.5f },          { ids::preDelayId, 123.5f },
        { ids::preDelaySyncId, 1.0f },   { ids::preDelayNoteId, 9.0f },   { ids::mixId, 62.5f },
        { ids::toneId, 2500.0f },        { ids::distanceId, 70.0f },      { ids::shimmerId, 40.0f },
        { ids::duckId, 35.0f },          { ids::gateId, 1.0f },           { ids::gateThresholdId, -22.5f },
        { ids::freezeId, 1.0f },         { ids::sizeId, 150.0f },         { ids::lowCutId, 300.0f },
        { ids::lowDecayId, 1.8f },       { ids::highDecayId, 0.3f },      { ids::modulationId, 55.0f },
        { ids::diffusionId, 45.0f },     { ids::widthId, 120.0f },        { ids::shimmerPitchId, 4.0f },
        { ids::gateHoldId, 500.0f },     { ids::gateReleaseId, 400.0f },  { ids::keySourceId, 1.0f },
        { ids::outputGainId, -7.5f },    { ids::globalBypassId, 1.0f },
    };
    for (const auto& [id, plain] : values)
        set (saved, id, plain);
    juce::MemoryBlock state;
    saved.getStateInformation (state);

    host::TemporaryProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (const auto& [id, plain] : values)
    {
        CAPTURE (id);
        // Freeze restores off: the tail it held is not saved, so held on it would hold silence.
        const float expected = juce::String (id) == ids::freezeId ? 0.0f : plain;
        CHECK (std::abs (value (restored, id) - expected) <= 1.0e-3f * std::max (1.0f, std::abs (expected)));
    }
}

TEST_CASE ("A state of another plugin's type changes nothing")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, reverb1::parameters::outputGainId, 3.0f);
    juce::MemoryBlock other;
    juce::AudioProcessor::copyXmlToBinary (juce::XmlElement ("not_reverb1"), other);
    processor.setStateInformation (other.getData(), static_cast<int> (other.getSize()));
    CHECK (value (processor, reverb1::parameters::outputGainId) == 3.0f);
}

TEST_CASE ("Every Factory Preset is bundled, and Default loads with Output Gain at 0 dB")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    set (processor, reverb1::parameters::outputGainId, 6.0f);
    auto& session = processor.session();
    const auto factory = session.presetLibrary().factoryPresets();
    // One bundled for each file in presets/factory.
    CHECK (factory.size()
           == static_cast<size_t> (juce::File (REVERB1_FACTORY_PRESETS).getNumberOfChildFiles (juce::File::findFiles, "*.reverb1preset")));
    const auto found = std::find_if (factory.begin(), factory.end(), [] (const auto& preset) { return preset.name == "Default"; });
    REQUIRE (found != factory.end());
    REQUIRE (session.loadPreset (found->preset, found->name));
    CHECK (value (processor, reverb1::parameters::outputGainId) == 0.0f);
    CHECK (session.loadedPresetName() == "Default");
}

TEST_CASE ("Global Bypass is plugkit's, so Presets and A/B sides leave it out")
{
    CHECK (juce::String (reverb1::parameters::globalBypassId) == plugkit::ui::globalBypassId);
}
