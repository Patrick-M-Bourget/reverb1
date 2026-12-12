#include "PluginProcessor.h"

#include "FactoryPresets.h"
#include "PluginEditor.h"

#include "plugkit/NoSubnormals.h"
#include "plugkit/ui/HostTransport.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace reverb1
{

namespace
{

const juce::Identifier versionProperty { "version" };

// Brings a saved state, or a Preset, from an older version up to stateVersion, one version at a time.
void migrate (juce::ValueTree& state)
{
    const int version = state.getProperty (versionProperty, 0);
    if (version < 1)
        state.setProperty (versionProperty, 1, nullptr);
    // 1 to 2: A/B Compare. The settings are side A's, B is a copy of them, and neither has a Loaded Preset.
    if (version < 2)
    {
        state.appendChild (plugkit::ui::ABCompare::initialState(), nullptr);
        state.setProperty (versionProperty, 2, nullptr);
    }
    // Freeze never comes back on: a Preset always plays when it loads, and a restored session's tail is gone, so a
    // Freeze held on would hold silence. Whatever a Preset file or a saved session holds, it loads with Freeze off.
    for (auto setting : state)
        if (setting.hasType ("PARAM") && setting.getProperty ("id").toString() == parameters::freezeId)
            setting.setProperty ("value", 0.0, nullptr);
}

// The Factory Presets the plugin bundles (presets/factory). Default is one file named Default; each other is named
// "Group – Name" and lists as Name in its group (Factory/Group in the Preset browser), the groups and their Presets in
// the spec's order by job, each with its one-line Try note, shown under the browser's list while it is highlighted.
// A name no file can take (it has a colon, which Windows refuses and macOS's Finder shows as a slash) gives the
// file's name after "Group – " as file.
struct FactoryPresetInfo
{
    const char* group;
    const char* name;
    const char* hint;
    const char* file = nullptr; // where it isn't name
};
const std::vector<FactoryPresetInfo>& factoryPresetInfo()
{
    static const std::vector<FactoryPresetInfo> info {
        { "Vocals", "Vocal plate", "Try: Lead vocals that stay upfront." },
        { "Vocals", "Ducked hall", "Try: Slow songs, tail blooms in the gaps." },
        { "Drums", "Drum room", "Try: Room mics without the room." },
        { "Drums", "Gated snare", "Try: The 80s snare." },
        { "Instruments", "Warm chamber", "Try: Acoustic guitar, piano." },
        { "Instruments", "Concert hall", "Try: Strings, orchestral." },
        { "Ambient", "Shimmer cloud", "Try: Pads, guitar swells." },
        { "Ambient", "Endless", "Try: Drones; play a chord and press Freeze." },
        { "Ambient", "Dark cave", "Try: Sound design, cinematic hits." },
        { "Utility", "Tiny ambience", "Try: Dry mixes that need a little air." },
        { "Utility", "Send: hall 100% wet", "Try: On an aux send.", "Send hall 100% wet" },
    };
    return info;
}

std::vector<plugkit::ui::PresetLibrary::FactoryPresetData> factoryPresets (const juce::String& fileExtension)
{
    const auto dash = juce::String::fromUTF8 (" \xe2\x80\x93 ");
    std::map<juce::String, plugkit::ui::PresetLibrary::FactoryPresetData> files; // by file name, without the extension
    for (int i = 0; i < FactoryPresets::namedResourceListSize; ++i)
    {
        int size = 0;
        const auto* data = FactoryPresets::getNamedResource (FactoryPresets::namedResourceList[i], size);
        const auto fileName = juce::String::fromUTF8 (FactoryPresets::originalFilenames[i]).upToLastOccurrenceOf (fileExtension, false, false);
        files[fileName] = { fileName, data, size };
    }
    std::vector<plugkit::ui::PresetLibrary::FactoryPresetData> presets;
    for (const auto& [group, name, hint, file] : factoryPresetInfo())
        if (const auto found = files.extract (juce::String (group) + dash + (file != nullptr ? file : name)))
            presets.push_back ({ name, found.mapped().data, found.mapped().size, group, hint });
    // Default, and any file the table doesn't name, in Factory itself.
    for (const auto& [fileName, data] : files)
        presets.push_back (data);
    return presets;
}

plugkit::ui::Session::Config sessionConfig (juce::File userSettingsFile, juce::File presetFolder)
{
    plugkit::ui::Session::Config config;
    config.productName = "reverb1";
    // The root type is the saved state's, reverb1. The extension and the type are permanent once released: a Preset
    // file keeps both.
    config.presetFileExtension = ".reverb1preset";
    // Lock Mix, in the preset bar, keeps Mix when a Preset loads.
    config.mixParameterId = parameters::mixId;
    config.factoryPresets = factoryPresets (config.presetFileExtension);
    config.stateVersion = PluginProcessor::stateVersion;
    config.migrate = migrate;
    config.window = PluginProcessor::window;
    config.userSettingsFile = std::move (userSettingsFile);
    config.presetFolder = std::move (presetFolder);
    return config;
}

} // namespace

PluginProcessor::PluginProcessor() : PluginProcessor (plugkit::ui::UserSettings::defaultFile ("reverb1"), {}) {}

PluginProcessor::PluginProcessor (juce::File userSettingsFile, juce::File presetFolder)
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "reverb1", parameters::createLayout()),
      sessionState (*this, parameters, sessionConfig (std::move (userSettingsFile), std::move (presetFolder)))
{
}

void PluginProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    engine.prepare (sampleRate, maximumExpectedSamplesPerBlock, getMainBusNumOutputChannels());
    sidechainCopy.setSize (2, std::max (maximumExpectedSamplesPerBlock, 1));
    sidechainHeard.store (false);
    publishedSincePrepare = false;
    latency.reportNow (Engine::latencySamplesFor (reader.read(), sampleRate));
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Stereo out, from a stereo or a mono track, with a stereo, mono or no Sidechain.
    const auto& input = layouts.getMainInputChannelSet();
    const auto sidechain = layouts.getChannelSet (true, 1);
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
           && (input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo())
           && (sidechain.isDisabled() || sidechain == juce::AudioChannelSet::mono() || sidechain == juce::AudioChannelSet::stereo());
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, false);
}

void PluginProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    play (buffer, true);
}

void PluginProcessor::play (juce::AudioBuffer<float>& buffer, bool hostBypassed)
{
    const plugkit::NoSubnormals noSubnormals;
    // Host Automation arrives on the audio thread, so the Settings are read here, once per block, and handed over
    // only when they differ from the last. The host's bypass rides along, as Global Bypass.
    auto settings = reader.read();
    settings.globalBypass = settings.globalBypass || hostBypassed;
    if (! publishedSincePrepare || settings != publishedSettings)
    {
        publishedSettings = settings;
        publishedSincePrepare = true;
        engine.setSettings (settings);
        // A setting that changes the latency reaches the host from the message thread, a timer tick later.
        latency.post (Engine::latencySamplesFor (settings, getSampleRate()));
    }

    const auto transport = plugkit::ui::hostTransport (getPlayHead());
    engine.setTransport (transport);
    lastTempo.store (transport.tempo());

    auto main = getBusBuffer (buffer, false, 0);
    const auto sidechainBuffer = getBusBuffer (buffer, true, 1);
    const int samples = main.getNumSamples();
    const int keyChannels = std::min (sidechainBuffer.getNumChannels(), 2);
    if (keyChannels > 0 && ! sidechainHeard.load (std::memory_order_relaxed))
    {
        float level = 0.0f;
        for (int ch = 0; ch < keyChannels; ++ch)
            level = std::max (level, sidechainBuffer.getMagnitude (ch, 0, samples));
        if (std::isfinite (level) && level > 0.0f)
            sidechainHeard.store (true, std::memory_order_relaxed);
    }

    // A mono track feeds both sides: its input is copied to the second channel, which the host's buffer may share with
    // the Sidechain's first, so the Sidechain is copied aside first, a piece at a time.
    const bool monoInput = getMainBusNumInputChannels() == 1 && main.getNumChannels() == 2;
    const int piece = monoInput && keyChannels > 0 ? sidechainCopy.getNumSamples() : std::max (samples, 1);
    for (int start = 0; start < samples; start += piece)
    {
        const int length = std::min (piece, samples - start);
        std::array<const float*, 2> keyPointers {};
        for (int ch = 0; ch < keyChannels; ++ch)
        {
            const float* from = sidechainBuffer.getReadPointer (ch, start);
            if (monoInput)
            {
                sidechainCopy.copyFrom (ch, 0, from, length);
                from = sidechainCopy.getReadPointer (ch);
            }
            keyPointers[static_cast<std::size_t> (ch)] = from;
        }
        if (monoInput)
            main.copyFrom (1, start, main, 0, start, length);
        std::array<float*, 2> mainPointers {};
        for (int ch = 0; ch < main.getNumChannels(); ++ch)
            mainPointers[static_cast<std::size_t> (ch)] = main.getWritePointer (ch, start);
        const ConstAudioBlock sidechain { keyPointers.data(), keyChannels, length };
        engine.process ({ mainPointers.data(), main.getNumChannels(), length }, keyChannels > 0 ? &sidechain : nullptr);
    }
}

bool PluginProcessor::sidechainConnected() const
{
    return getChannelCountOfBus (true, 1) > 0 && sidechainHeard.load (std::memory_order_relaxed);
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (const auto xml = sessionState.saved().createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;
    sessionState.restore (juce::ValueTree::fromXml (*xml));
}

} // namespace reverb1

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new reverb1::PluginProcessor();
}
