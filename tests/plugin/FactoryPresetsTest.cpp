// The Factory Presets (presets/factory, the spec's Factory presets): Default, and eleven more in five groups by job, each
// listed by its name in its group (Factory/Group in the Preset browser), in the spec's order, with its Try note. Each
// loads and sets every host parameter it names to the value it holds, and every other one to its default, so loading
// one never leaves a setting behind. None holds Freeze, Global Bypass or anything of the view, and Freeze never comes
// back on from a Preset, so a Preset always plays. With Lock Mix on, a Preset keeps Mix. Each plays a burst without
// clipping and rings on after it, and the ones whose name says how they ring (Endless, Gated snare, the ducked ones)
// ring that way.

#include "Parameters.h"
#include "TemporaryProcessor.h"

#include <plugkit/test/Measure.h>
#include <plugkit/test/Signals.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <vector>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
namespace ids = reverb1::parameters;
using plugkit::test::Channels;

namespace
{

juce::RangedAudioParameter* parameter (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() == id)
            return ranged;
    return nullptr;
}

float plainValue (const juce::RangedAudioParameter& p) { return p.convertFrom0to1 (p.getValue()); }
float plainDefault (const juce::RangedAudioParameter& p) { return p.convertFrom0to1 (p.getDefaultValue()); }

void set (juce::AudioProcessor& processor, const juce::String& id, float plain)
{
    auto* p = parameter (processor, id);
    REQUIRE (p != nullptr);
    p->setValueNotifyingHost (p->convertTo0to1 (plain));
}

// Each PARAM a Preset holds, by its ID.
std::map<juce::String, float> settingsOf (const juce::ValueTree& preset)
{
    std::map<juce::String, float> settings;
    for (const auto& child : preset)
        if (child.hasType ("PARAM"))
            settings[child.getProperty ("id").toString()] = static_cast<float> (child.getProperty ("value").toString().getDoubleValue());
    return settings;
}

// Moves every host parameter but Global Bypass off its default, so a load that leaves one alone shows.
void moveEverything (juce::AudioProcessor& processor)
{
    for (auto* p : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && ranged->getParameterID() != ids::globalBypassId)
            ranged->setValueNotifyingHost (ranged->getDefaultValue() < 0.5f ? 0.9f : 0.1f);
}

const juce::StringArray groups { "Vocals", "Drums", "Instruments", "Ambient", "Utility" };

// The spec's Factory presets table: each Preset's Settings, the defaults with what its row names.
std::map<juce::String, reverb1::Settings> specSettings()
{
    using reverb1::Space;
    const auto with = [] (const std::function<void (reverb1::Settings&)>& change) {
        reverb1::Settings settings;
        change (settings);
        return settings;
    };
    return {
        { "Vocal plate", with ([] (auto& s) {
              s.space = Space::plate;
              s.decaySeconds = 1.6;
              s.preDelayMs = 40.0;
              s.duck = 0.3;
          }) },
        { "Ducked hall", with ([] (auto& s) {
              s.space = Space::hall;
              s.decaySeconds = 2.8;
              s.preDelaySync = true;
              s.preDelayNote = { plugkit::NoteLength::sixteenth, plugkit::NoteFeel::straight };
              s.duck = 0.6;
          }) },
        { "Drum room", with ([] (auto& s) {
              s.space = Space::room;
              s.decaySeconds = 0.7;
              s.distance = 0.25;
              s.lowDecay = 0.8;
          }) },
        { "Gated snare", with ([] (auto& s) {
              s.space = Space::plate;
              s.decaySeconds = 2.0;
              s.gateOn = true;
              s.gateThresholdDb = -30.0;
              s.gateHoldMs = 250.0;
              s.gateReleaseMs = 40.0;
          }) },
        { "Warm chamber", with ([] (auto& s) {
              s.space = Space::chamber;
              s.decaySeconds = 1.4;
              s.toneHz = 5000.0;
          }) },
        { "Concert hall", with ([] (auto& s) {
              s.space = Space::hall;
              s.decaySeconds = 2.4;
              s.distance = 0.6;
          }) },
        { "Shimmer cloud", with ([] (auto& s) {
              s.space = Space::hall;
              s.decaySeconds = 6.0;
              s.shimmer = 0.45;
              s.shimmerSemitones = 12;
              s.modulation = 0.6;
          }) },
        { "Endless", with ([] (auto& s) {
              s.space = Space::hall;
              s.decaySeconds = reverb1::infiniteDecay;
              s.toneHz = 4000.0;
          }) },
        { "Dark cave", with ([] (auto& s) {
              s.space = Space::hall;
              s.decaySeconds = 9.0;
              s.toneHz = 2500.0;
              s.size = 2.0;
          }) },
        { "Tiny ambience", with ([] (auto& s) {
              s.space = Space::room;
              s.decaySeconds = 0.3;
              s.mix = 0.15;
              s.distance = 0.1;
          }) },
        { "Send: hall 100% wet", with ([] (auto& s) {
              s.space = Space::hall;
              s.decaySeconds = 2.2;
              s.mix = 1.0;
          }) },
    };
}

void checkClose (double held, double wanted)
{
    if (std::isinf (wanted))
        CHECK (std::isinf (held));
    else if (std::abs (wanted) < 1.0e-9)
        CHECK_THAT (held, WithinAbs (0.0, 1.0e-6));
    else
        CHECK_THAT (held, WithinRel (wanted, 1.0e-4));
}

// Every field of held as wanted: the settings the Engine plays.
void checkSettings (const reverb1::Settings& held, const reverb1::Settings& wanted)
{
    CHECK (held.space == wanted.space);
    checkClose (held.decaySeconds, wanted.decaySeconds);
    checkClose (held.preDelayMs, wanted.preDelayMs);
    CHECK (held.preDelaySync == wanted.preDelaySync);
    CHECK (held.preDelayNote == wanted.preDelayNote);
    checkClose (held.mix, wanted.mix);
    checkClose (held.toneHz, wanted.toneHz);
    checkClose (held.distance, wanted.distance);
    checkClose (held.shimmer, wanted.shimmer);
    checkClose (held.duck, wanted.duck);
    CHECK (held.gateOn == wanted.gateOn);
    checkClose (held.gateThresholdDb, wanted.gateThresholdDb);
    CHECK (held.freeze == wanted.freeze);
    checkClose (held.size, wanted.size);
    checkClose (held.lowCutHz, wanted.lowCutHz);
    checkClose (held.lowDecay, wanted.lowDecay);
    checkClose (held.highDecay, wanted.highDecay);
    checkClose (held.modulation, wanted.modulation);
    checkClose (held.diffusion, wanted.diffusion);
    checkClose (held.width, wanted.width);
    CHECK (held.shimmerSemitones == wanted.shimmerSemitones);
    checkClose (held.gateHoldMs, wanted.gateHoldMs);
    checkClose (held.gateReleaseMs, wanted.gateReleaseMs);
    CHECK (held.keySource == wanted.keySource);
    checkClose (held.outputGainDb, wanted.outputGainDb);
    CHECK (held.globalBypass == wanted.globalBypass);
}

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

int samplesOf (double seconds) { return static_cast<int> (std::lround (seconds * sampleRate)); }

// Plays input through a new processor with the Factory Preset named name loaded, then change applied to it, in host
// blocks, and returns the output.
Channels playPreset (const juce::String& name, const Channels& input, const std::function<void (juce::AudioProcessor&)>& change = {})
{
    host::TemporaryProcessor processor;
    const auto factory = processor.session().presetLibrary().factoryPresets();
    const auto found = std::find_if (factory.begin(), factory.end(), [&name] (const auto& preset) { return preset.name == name; });
    REQUIRE (found != factory.end());
    REQUIRE (processor.session().loadPreset (found->preset, found->name));
    if (change)
        change (processor);
    processor.prepareToPlay (sampleRate, blockSize);
    const int length = static_cast<int> (input[0].size());
    const int channels = std::max (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels());
    juce::AudioBuffer<float> buffer (channels, blockSize);
    juce::MidiBuffer midi;
    Channels output (2, std::vector<float> (static_cast<std::size_t> (length)));
    for (int start = 0; start < length; start += blockSize)
    {
        const int n = std::min (blockSize, length - start);
        buffer.setSize (channels, n, false, false, true);
        buffer.clear();
        for (int ch = 0; ch < 2; ++ch)
            buffer.copyFrom (ch, 0, input[static_cast<std::size_t> (ch)].data() + start, n);
        processor.processBlock (buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            std::copy_n (buffer.getReadPointer (ch), n, output[static_cast<std::size_t> (ch)].data() + start);
    }
    processor.releaseResources();
    return output;
}

// A hit: burstSeconds of pink noise at -18 dB RMS on both sides, as a snare or a sung phrase, then silence to
// totalSeconds.
constexpr double burstRmsDb = -18.0;
Channels hit (double burstSeconds, double totalSeconds)
{
    auto audio = plugkit::test::pinkNoise (2, samplesOf (burstSeconds), burstRmsDb);
    for (auto& channel : audio)
        channel.resize (static_cast<std::size_t> (samplesOf (totalSeconds)), 0.0f);
    return audio;
}

// The louder side's RMS level in dB from fromSeconds to toSeconds.
double levelDb (const Channels& audio, double fromSeconds, double toSeconds)
{
    double loudest = -1000.0;
    for (const auto& channel : audio)
        loudest = std::max (loudest, plugkit::test::rmsDb (channel.data() + samplesOf (fromSeconds), samplesOf (toSeconds - fromSeconds)));
    return loudest;
}

} // namespace

TEST_CASE ("Default and eleven Factory Presets in five groups by job are bundled, in the spec's order, each with its Try note")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    const auto& library = processor.session().presetLibrary();
    juce::StringArray listed;
    for (const auto& entry : library.listing())
        if (entry.folder.startsWith ("Factory"))
        {
            listed.add (entry.folder + ": " + entry.name);
            CAPTURE (entry.name);
            // Each but Default has a one-line Try note, as the spec's menu shows under the list.
            if (entry.name == "Default")
                CHECK (entry.hint.isEmpty());
            else
            {
                CHECK (entry.hint.startsWith ("Try: "));
                CHECK_FALSE (entry.hint.containsChar ('\n'));
            }
        }
    CHECK (listed
           == juce::StringArray ({ "Factory: Default",
                                   "Factory/Vocals: Vocal plate",
                                   "Factory/Vocals: Ducked hall",
                                   "Factory/Drums: Drum room",
                                   "Factory/Drums: Gated snare",
                                   "Factory/Instruments: Warm chamber",
                                   "Factory/Instruments: Concert hall",
                                   "Factory/Ambient: Shimmer cloud",
                                   "Factory/Ambient: Endless",
                                   "Factory/Ambient: Dark cave",
                                   "Factory/Utility: Tiny ambience",
                                   "Factory/Utility: Send: hall 100% wet" }));

    // The browser's folders: Factory, then the five groups in that order, then User.
    juce::StringArray folders;
    for (const auto& folder : plugkit::ui::PresetLibrary::folders (library.listing()))
        folders.add (folder.path);
    juce::StringArray expected { "Factory" };
    for (const auto& group : groups)
        expected.add ("Factory/" + group);
    expected.add ("User");
    CHECK (folders == expected);
}

TEST_CASE ("Every Factory Preset loads each parameter it holds exactly, and the rest to their defaults")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto factory = session.presetLibrary().factoryPresets();
    REQUIRE (factory.size() == 12);
    for (const auto& preset : factory)
    {
        CAPTURE (preset.name);
        const auto settings = settingsOf (preset.preset);
        // Every setting names a host parameter, inside its range, and never Global Bypass or Freeze.
        for (const auto& [id, value] : settings)
        {
            CAPTURE (id);
            const auto* p = parameter (processor, id);
            REQUIRE (p != nullptr);
            CHECK (id != juce::String (ids::globalBypassId));
            CHECK (id != juce::String (ids::freezeId));
            const auto range = p->getNormalisableRange();
            CHECK (value >= range.start);
            CHECK (value <= range.end);
        }

        moveEverything (processor);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        CHECK (session.loadedPresetName() == preset.name);
        CHECK_FALSE (session.isLoadedPresetModified());
        for (auto* raw : processor.getParameters())
        {
            auto* p = dynamic_cast<juce::RangedAudioParameter*> (raw);
            if (p == nullptr || p->getParameterID() == ids::globalBypassId)
                continue;
            CAPTURE (p->getParameterID());
            const auto found = settings.find (p->getParameterID());
            const float expected = found != settings.end() ? found->second : plainDefault (*p);
            const float loaded = plainValue (*p);
            if (std::abs (expected) < 1.0e-9f)
                CHECK_THAT (loaded, WithinAbs (0.0, 1.0e-6));
            else
                CHECK_THAT (loaded, WithinRel (expected, 1.0e-4f));
        }
    }
}

TEST_CASE ("Each Factory Preset plays the spec's Space and key settings, and the defaults for the rest")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    const auto wanted = specSettings();
    int checked = 0;
    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        if (preset.name == "Default")
            continue;
        CAPTURE (preset.name);
        REQUIRE (wanted.count (preset.name) == 1);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        checkSettings (processor.heldSettings(), wanted.at (preset.name));
        // Each names its Space and its Decay, so a later default moves neither.
        const auto settings = settingsOf (preset.preset);
        CHECK (settings.count (ids::spaceId) == 1);
        CHECK (settings.count (ids::decayId) == 1);
        ++checked;
    }
    CHECK (checked == 11);
}

TEST_CASE ("A Factory Preset holds nothing of the view, so loading one leaves the view, the window and Lock Mix alone")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    session.setEditorSize ({ 1400, 900 });
    session.pickUiScale (125);
    session.setMixLocked (true);
    // What the session saves beside the parameters and A/B Compare: the window's size, the UI Scale, Lock Mix and the
    // version, to which the editor adds its view.
    const auto outsideSettings = [&session] {
        auto saved = session.saved();
        for (int i = saved.getNumChildren(); --i >= 0;)
            saved.removeChild (i, nullptr);
        return saved;
    };
    const auto before = outsideSettings();
    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        CAPTURE (preset.name);
        // A Preset file is its version and its settings, nothing else.
        CHECK (preset.preset.getNumProperties() == 1);
        CHECK (preset.preset.hasProperty ("version"));
        for (const auto& child : preset.preset)
            CHECK (child.hasType ("PARAM"));
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        CHECK (outsideSettings().isEquivalentTo (before));
    }
}

TEST_CASE ("With Lock Mix on, every Factory Preset keeps Mix and loads the rest; off, each loads its own Mix")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();
    REQUIRE (session.offersLockMix());
    const auto wanted = specSettings();
    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        if (preset.name == "Default")
            continue;
        CAPTURE (preset.name);
        session.setMixLocked (true);
        set (processor, ids::mixId, 42.0f);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        auto keptMix = wanted.at (preset.name);
        keptMix.mix = 0.42;
        checkSettings (processor.heldSettings(), keptMix);
        CHECK_FALSE (session.isLoadedPresetModified());

        session.setMixLocked (false);
        set (processor, ids::mixId, 42.0f);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        checkClose (processor.heldSettings().mix, wanted.at (preset.name).mix);
    }
}

TEST_CASE ("Freeze never comes back on from a Preset: not from a Factory Preset, nor a User Preset saved frozen")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    host::TemporaryProcessor processor;
    auto& session = processor.session();

    for (const auto& preset : session.presetLibrary().factoryPresets())
    {
        CAPTURE (preset.name);
        set (processor, ids::freezeId, 1.0f);
        REQUIRE (session.loadPreset (preset.preset, preset.name));
        CHECK (plainValue (*parameter (processor, ids::freezeId)) < 0.5f);
    }

    // A User Preset saved while frozen, loaded again, plays.
    set (processor, ids::decayId, 7.5f);
    set (processor, ids::freezeId, 1.0f);
    const auto saved = session.presetState();
    set (processor, ids::decayId, 1.0f);
    REQUIRE (session.loadPreset (saved, "Frozen"));
    CHECK (plainValue (*parameter (processor, ids::freezeId)) < 0.5f);
    CHECK_THAT (plainValue (*parameter (processor, ids::decayId)), WithinRel (7.5f, 1.0e-4f));
}

TEST_CASE ("Every Factory Preset plays a hit without clipping and rings on after it")
{
    const juce::ScopedJuceInitialiser_GUI juce;
    constexpr double burst = 0.15, total = 2.0;
    const auto input = hit (burst, total);
    for (const auto& [name, settings] : specSettings())
    {
        CAPTURE (name);
        const auto output = playPreset (name, input);
        bool finite = true;
        for (const auto& channel : output)
            finite = finite && std::all_of (channel.begin(), channel.end(), [] (float x) { return std::isfinite (x); });
        CHECK (finite);
        // Never near full scale from a hit at -18 dB RMS: at least 6 dB of headroom.
        const double peakDb = 20.0 * std::log10 (plugkit::test::samplePeak (output));
        CHECK (peakDb < -6.0);
        // Once the hit and the Pre-delay are past, only the reverb plays: it is there, and no louder than the hit.
        const double preDelay = reverb1::preDelaySeconds (settings, plugkit::fallbackBpm);
        const double tail = levelDb (output, burst + preDelay + 0.02, burst + preDelay + 0.1);
        CHECK (tail > -60.0);
        CHECK (tail < burstRmsDb);
        UNSCOPED_INFO (name << ": peak " << peakDb << " dB, tail " << tail << " dB");
    }
}

TEST_CASE ("Endless rings on without falling, Gated snare stops at its Gate, and the ducked Presets dip while you play")
{
    const juce::ScopedJuceInitialiser_GUI juce;

    SECTION ("Endless: Infinite Decay holds the tail's level for seconds after the hit")
    {
        const auto output = playPreset ("Endless", hit (0.15, 6.0));
        const double early = levelDb (output, 1.0, 1.5), late = levelDb (output, 5.5, 6.0);
        CAPTURE (early, late);
        CHECK (early > -50.0);
        CHECK (std::abs (late - early) < 3.0);
    }

    SECTION ("Gated snare: the tail plays through Gate Hold, then stops, where the same plate ungated rings on")
    {
        const auto input = hit (0.15, 1.5);
        // All wet, so what plays is the reverb.
        const auto wet = [] (auto& processor) { set (processor, ids::mixId, 100.0f); };
        const auto gated = playPreset ("Gated snare", input, wet);
        const auto open = playPreset ("Gated snare", input, [&] (auto& processor) {
            wet (processor);
            set (processor, ids::gateId, 0.0f);
        });
        // Inside Gate Hold (250 ms after the hit) the gated tail is the open one.
        const double heldGated = levelDb (gated, 0.2, 0.35), heldOpen = levelDb (open, 0.2, 0.35);
        // Past Hold and Release (40 ms), and a margin, the gated tail is gone and the open one still rings.
        const double pastGated = levelDb (gated, 0.6, 1.0), pastOpen = levelDb (open, 0.6, 1.0);
        CAPTURE (heldGated, heldOpen, pastGated, pastOpen);
        CHECK (std::abs (heldGated - heldOpen) < 1.0);
        CHECK (pastOpen > -50.0);
        CHECK (pastGated < pastOpen - 40.0);
    }

    SECTION ("Vocal plate and Ducked hall: the reverb dips under a phrase, and blooms once it stops")
    {
        for (const juce::String name : { "Vocal plate", "Ducked hall" })
        {
            CAPTURE (name);
            const auto input = hit (1.5, 3.0);
            const auto noDuck = [] (auto& processor) { set (processor, ids::duckId, 0.0f); };
            // All wet, so what plays is the reverb.
            const auto wet = [] (auto& processor) { set (processor, ids::mixId, 100.0f); };
            const auto ducked = playPreset (name, input, wet);
            const auto plain = playPreset (name, input, [&] (auto& processor) {
                wet (processor);
                noDuck (processor);
            });
            const double underDucked = levelDb (ducked, 1.0, 1.5), underPlain = levelDb (plain, 1.0, 1.5);
            const double afterDucked = levelDb (ducked, 2.0, 2.3), afterPlain = levelDb (plain, 2.0, 2.3);
            CAPTURE (underDucked, underPlain, afterDucked, afterPlain);
            CHECK (underDucked < underPlain - 4.0);
            CHECK (afterDucked > afterPlain - 3.0);
        }
    }
}
