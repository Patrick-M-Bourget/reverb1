// reverb1's host parameters as a host and the Engine see them: the IDs sessions are saved by, the Settings read from
// them (percent to share, Decay's Infinite top, Low Cut's Off end, Tone's 20 kHz top), and the choices' names.

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <set>

namespace
{

juce::RangedAudioParameter& parameter (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            return *ranged;
    FAIL ("No host parameter has the ID " << id);
    throw std::logic_error ("unreachable");
}

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    auto& p = parameter (processor, id);
    p.setValueNotifyingHost (p.convertTo0to1 (plain));
}

} // namespace

TEST_CASE ("The host parameters are the spec's, under IDs that never change")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    std::set<juce::String> expected { "space",      "decay",      "pre_delay",     "pre_delay_sync", "pre_delay_note",
                                            "mix",        "tone",       "distance",      "shimmer",        "duck",
                                            "gate",       "gate_threshold", "size",           "low_cut",
                                            "low_decay",  "high_decay", "low_decay_frequency", "high_decay_frequency", "character",     "width",
                                            "shimmer_pitch", "gate_hold", "gate_release", "key_source", "duck_gate_bypass", "gate_auto",
                                            "gate_hold_sync", "gate_hold_note", "input_gain", "input_pan", "output_gain",
                                            "auto_gain",  "output_pan", "pan_mode",      "phase_invert",   "global_bypass" };
    // The post EQ's Bands 2 to 5 (Band 1 is Low Cut and Band 6 Brightness, under their own IDs).
    for (int slot = 2; slot <= 5; ++slot)
        for (const auto* field : { "in_use", "bypass", "shape", "frequency", "gain", "q", "slope" })
            expected.insert ("band" + juce::String (slot) + "_" + field);
    std::set<juce::String> ids;
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            ids.insert (ranged->getParameterID());
    CHECK (ids == expected);
}

TEST_CASE ("A new instance holds the Engine's default Settings")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto held = processor.heldSettings();
    const reverb1::Settings defaults;
    // The host holds each as a float, so a value can differ in its last bits.
    const auto near = [] (double a, double b) { return std::abs (a - b) <= 1.0e-5 * std::max (1.0, std::abs (b)); };
    CHECK (held.space == defaults.space);
    CHECK (near (held.decaySeconds, defaults.decaySeconds));
    CHECK (near (held.preDelayMs, defaults.preDelayMs));
    CHECK (held.preDelaySync == defaults.preDelaySync);
    CHECK (held.preDelayNote == defaults.preDelayNote);
    CHECK (near (held.mix, defaults.mix));
    CHECK (near (held.toneHz, defaults.toneHz));
    CHECK (near (held.distance, defaults.distance));
    CHECK (near (held.shimmer, defaults.shimmer));
    CHECK (near (held.duck, defaults.duck));
    CHECK (held.gateOn == defaults.gateOn);
    CHECK (near (held.gateThresholdDb, defaults.gateThresholdDb));
    CHECK (held.freeze == defaults.freeze);
    CHECK (near (held.size, defaults.size));
    CHECK (near (held.lowCutHz, defaults.lowCutHz));
    CHECK (near (held.lowDecay, defaults.lowDecay));
    CHECK (near (held.highDecay, defaults.highDecay));
    CHECK (near (held.lowDecayHz, defaults.lowDecayHz));
    CHECK (near (held.highDecayHz, defaults.highDecayHz));
    CHECK (near (held.character, defaults.character));
    CHECK (near (held.width, defaults.width));
    CHECK (held.shimmerSemitones == defaults.shimmerSemitones);
    CHECK (near (held.gateHoldMs, defaults.gateHoldMs));
    CHECK (near (held.gateReleaseMs, defaults.gateReleaseMs));
    CHECK (held.gateHoldSync == defaults.gateHoldSync);
    CHECK (held.gateHoldNote == defaults.gateHoldNote);
    CHECK (held.gateAuto == defaults.gateAuto);
    CHECK (held.keySource == defaults.keySource);
    CHECK (near (held.inputGainDb, defaults.inputGainDb));
    CHECK (near (held.inputPan, defaults.inputPan));
    CHECK (near (held.output.gainDb, defaults.output.gainDb));
    CHECK (held.globalBypass == defaults.globalBypass);
}

TEST_CASE ("Percent controls reach the Engine as shares")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    namespace ids = reverb1::parameters;
    set (processor, ids::mixId, 50.0f);
    set (processor, ids::distanceId, 10.0f);
    set (processor, ids::shimmerId, 35.0f);
    set (processor, ids::duckId, 80.0f);
    set (processor, ids::characterId, 100.0f);
    set (processor, ids::widthId, 150.0f);
    set (processor, ids::sizeId, 50.0f);
    set (processor, ids::inputPanId, -25.0f);
    const auto settings = processor.heldSettings();
    const auto near = [] (double a, double b) { return std::abs (a - b) < 1.0e-5; };
    CHECK (near (settings.mix, 0.5));
    CHECK (near (settings.distance, 0.1));
    CHECK (near (settings.shimmer, 0.35));
    CHECK (near (settings.duck, 0.8));
    CHECK (near (settings.character, 1.0));
    CHECK (near (settings.width, 1.5));
    CHECK (near (settings.size, 0.5));
    CHECK (near (settings.inputPan, -0.25));
}

TEST_CASE ("Decay reads Infinite at its top, Low Cut switches off at its bottom, and Tone stays on at its top")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    namespace ids = reverb1::parameters;
    set (processor, ids::decayId, 20.0f);
    set (processor, ids::lowCutId, 20.0f);
    set (processor, ids::toneId, 20000.0f);
    auto settings = processor.heldSettings();
    CHECK (reverb1::isInfinite (settings));
    CHECK (std::isinf (settings.decaySeconds));
    CHECK (settings.lowCutHz == 0.0);
    CHECK (settings.toneHz == 20000.0);
    CHECK (parameter (processor, ids::decayId).getCurrentValueAsText() == "Infinite");
    CHECK (parameter (processor, ids::lowCutId).getCurrentValueAsText() == "Off");
    CHECK (parameter (processor, ids::toneId).getCurrentValueAsText() != "Off");

    set (processor, ids::decayId, 8.0f);
    set (processor, ids::lowCutId, 150.0f);
    set (processor, ids::toneId, 4000.0f);
    settings = processor.heldSettings();
    CHECK_FALSE (reverb1::isInfinite (settings));
    CHECK (std::abs (settings.decaySeconds - 8.0) < 1.0e-4);
    CHECK (std::abs (settings.lowCutHz - 150.0) < 0.01);
    CHECK (std::abs (settings.toneHz - 4000.0) < 0.1);
}

TEST_CASE ("Space between two stops reaches the Engine as the lower Space and a morph toward the next")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    namespace ids = reverb1::parameters;
    set (processor, ids::spaceId, 2.4f);
    auto settings = processor.heldSettings();
    CHECK (settings.space == reverb1::Space::hall);
    CHECK (std::abs (settings.spaceMorph - 0.4) < 1.0e-5);
    set (processor, ids::spaceId, 3.0f);
    settings = processor.heldSettings();
    CHECK (settings.space == reverb1::Space::plate);
    CHECK (settings.spaceMorph == 0.0);
    set (processor, ids::spaceId, 1.0f);
    CHECK (processor.heldSettings().spaceMorph == 0.0);
}

TEST_CASE ("The choices read as their names: Spaces, Note Values, Shimmer Pitch and Key Source")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    namespace ids = reverb1::parameters;
    // Space is stepless: its stops read as the Spaces' names, and between them as a blend, and read back.
    CHECK (reverb1::parameters::spaceNames() == juce::StringArray { "Room", "Chamber", "Hall", "Plate" });
    auto& space = parameter (processor, ids::spaceId);
    CHECK (space.getCurrentValueAsText() == "Hall");
    for (const auto& [value, text] : { std::pair { 0.0f, "Room" }, std::pair { 1.0f, "Chamber" }, std::pair { 2.4f, "Hall 40% Plate" },
                                       std::pair { 0.75f, "Room 75% Chamber" }, std::pair { 3.0f, "Plate" }, std::pair { 1.999f, "Hall" } })
    {
        CAPTURE (value);
        CHECK (reverb1::parameters::spaceText (value) == text);
        CHECK (reverb1::parameters::spaceText (reverb1::parameters::spaceFromText (text)) == text);
    }
    CHECK (reverb1::parameters::spaceFromText ("hall 40% plate") == 2.4f);

    const auto notes = reverb1::parameters::noteValueNames();
    REQUIRE (notes.size() == reverb1::noteValueCount);
    CHECK (notes[plugkit::noteValueIndex (reverb1::Settings {}.preDelayNote, reverb1::noteValueCount)] == "1/16");

    const auto intervals = reverb1::parameters::intervalNames();
    REQUIRE (intervals.size() == static_cast<int> (reverb1::shimmerIntervals.size()));
    CHECK (intervals == juce::StringArray { "-12 st", "+7 st", "+12 st", "+19 st", "+24 st" });
    CHECK (intervals[reverb1::shimmerIntervalIndex (reverb1::Settings {}.shimmerSemitones)] == "+12 st");

    auto* key = dynamic_cast<juce::AudioParameterChoice*> (&parameter (processor, ids::keySourceId));
    REQUIRE (key != nullptr);
    CHECK (key->choices == juce::StringArray { "Input", "Sidechain" });
}
