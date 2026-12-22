#include "Parameters.h"
#include "TemporaryProcessor.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/PresetSettings.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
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
        { ids::sizeId, 150.0f },         { ids::lowCutId, 300.0f },
        { ids::lowDecayId, 1.8f },       { ids::highDecayId, 0.3f },      { ids::characterId, 55.0f },
        { ids::widthId, 120.0f },        { ids::shimmerPitchId, 4.0f },
        { ids::gateHoldId, 500.0f },     { ids::gateReleaseId, 400.0f },  { ids::keySourceId, 1.0f },
        { ids::outputGainId, -7.5f },    { ids::globalBypassId, 1.0f },
        { ids::gateAutoId, 0.0f },       { ids::gateHoldSyncId, 1.0f },   { ids::gateHoldNoteId, 5.0f },
        { ids::inputGainId, -6.5f },     { ids::inputPanId, 40.0f },
    };
    for (const auto& [id, plain] : values)
        set (saved, id, plain);
    saved.setFreeze (true);
    juce::MemoryBlock state;
    saved.getStateInformation (state);

    host::TemporaryProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (const auto& [id, plain] : values)
    {
        CAPTURE (id);
        CHECK (std::abs (value (restored, id) - plain) <= 1.0e-3f * std::max (1.0f, std::abs (plain)));
    }
    // Freeze restores off: the tail it held is not saved, so held on it would hold silence.
    CHECK_FALSE (restored.freezeOn());
}

TEST_CASE ("Freeze is no host parameter, so a host's saved state reloads exactly, frozen or not")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    namespace ids = reverb1::parameters;
    for (const auto* parameter : processor.getParameters())
        if (const auto* withId = dynamic_cast<const juce::AudioProcessorParameterWithID*> (parameter))
            CHECK (withId->getParameterID() != juce::String (ids::formerFreezeId));

    // clap-validator's reload check: save, load, save again, and the two match, with Freeze on when saved.
    processor.setFreeze (true);
    juce::MemoryBlock first, second;
    processor.getStateInformation (first);
    processor.setStateInformation (first.getData(), static_cast<int> (first.getSize()));
    processor.getStateInformation (second);
    CHECK (first == second);

    // A session saved while Freeze was a host parameter, held on, loads with it gone and Freeze off.
    auto xml = juce::AudioProcessor::getXmlFromBinary (first.getData(), static_cast<int> (first.getSize()));
    REQUIRE (xml != nullptr);
    auto* former = xml->createNewChildElement ("PARAM");
    former->setAttribute ("id", ids::formerFreezeId);
    former->setAttribute ("value", 1.0);
    juce::MemoryBlock older;
    juce::AudioProcessor::copyXmlToBinary (*xml, older);
    processor.setFreeze (true);
    processor.setStateInformation (older.getData(), static_cast<int> (older.getSize()));
    CHECK_FALSE (processor.freezeOn());
    juce::MemoryBlock resaved;
    processor.getStateInformation (resaved);
    CHECK_FALSE (harness::savedNames (harness::savedState (resaved)).contains (ids::formerFreezeId));
}

TEST_CASE ("A session saved before Gate Auto keeps its Gate Threshold where the Gate was on, and takes Auto where it was off")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    namespace ids = reverb1::parameters;
    for (const bool gateOn : { true, false })
    {
        CAPTURE (gateOn);
        host::TemporaryProcessor saved;
        set (saved, ids::gateId, gateOn ? 1.0f : 0.0f);
        set (saved, ids::gateThresholdId, -22.5f);
        juce::MemoryBlock state;
        saved.getStateInformation (state);
        // As version 2 saved it: no Gate Auto, Gate Hold Sync or Input, here or on A/B Compare's other side.
        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
        REQUIRE (xml != nullptr);
        xml->setAttribute ("version", 2);
        std::function<void (juce::XmlElement&)> strip = [&strip] (juce::XmlElement& element) {
            for (auto* child = element.getFirstChildElement(); child != nullptr;)
            {
                auto* next = child->getNextElement();
                const auto id = child->getStringAttribute ("id");
                if (child->hasTagName ("PARAM") && (id == ids::gateAutoId || id == ids::gateHoldSyncId || id == ids::gateHoldNoteId
                                                    || id == ids::inputGainId || id == ids::inputPanId))
                    element.removeChildElement (child, true);
                else
                    strip (*child);
                child = next;
            }
        };
        strip (*xml);
        juce::MemoryBlock older;
        juce::AudioProcessor::copyXmlToBinary (*xml, older);

        host::TemporaryProcessor restored;
        set (restored, ids::gateHoldSyncId, 1.0f);
        set (restored, ids::inputGainId, 6.0f);
        restored.setStateInformation (older.getData(), static_cast<int> (older.getSize()));
        CHECK (value (restored, ids::gateAutoId) == (gateOn ? 0.0f : 1.0f));
        CHECK (value (restored, ids::gateThresholdId) == -22.5f);
        // The rest take their defaults.
        CHECK (value (restored, ids::gateHoldSyncId) == 0.0f);
        CHECK (value (restored, ids::inputGainId) == 0.0f);
        CHECK (value (restored, ids::inputPanId) == 0.0f);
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
    // Output Gain is skewed like eq1's, so its normalised round trip is close, not exact.
    CHECK_THAT (value (processor, reverb1::parameters::outputGainId), Catch::Matchers::WithinAbs (3.0, 1.0e-4));
}

TEST_CASE ("Every Factory Preset is bundled, and Default preserves Output Gain")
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
    CHECK_THAT (value (processor, reverb1::parameters::outputGainId), Catch::Matchers::WithinAbs (6.0, 1.0e-4));
    CHECK (session.loadedPresetName() == "Default");
}

TEST_CASE ("Global Bypass is plugkit's, so Presets and A/B sides leave it out")
{
    CHECK (juce::String (reverb1::parameters::globalBypassId) == plugkit::ui::globalBypassId);
}
