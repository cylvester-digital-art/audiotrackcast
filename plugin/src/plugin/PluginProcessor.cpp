// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "core/StreamKey.h"

const juce::StringArray AudioTrackCastProcessor::bitrateChoices { "64 kbps", "96 kbps", "128 kbps", "160 kbps", "192 kbps", "256 kbps" };

namespace
{
const int bitrates[] = { 64000, 96000, 128000, 160000, 192000, 256000 };
constexpr int defaultBitrateIndex = 2;
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout AudioTrackCastProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "transmit", 1 }, "Transmit", true));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "bitrate", 1 }, "Bitrate",
                                                              bitrateChoices, defaultBitrateIndex));
    return layout;
}

AudioTrackCastProcessor::AudioTrackCastProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "AudioTrackCast", createLayout())
{
    settings.key = audiotrackcast::generatePublishKey();
    // New instances start in Local mode unless the build has a relay preset.
    settings.server = AUDIOTRACKCAST_DEFAULT_SERVER;
    settings.localMode = settings.server.isEmpty();
    startTimerHz (10);
}

AudioTrackCastProcessor::~AudioTrackCastProcessor()
{
    stopTimer();
}

bool AudioTrackCastProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void AudioTrackCastProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    active = true; // the timer starts the stream
}

void AudioTrackCastProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // Never stream an offline bounce: it runs faster than real time.
    if (! isNonRealtime())
        engine.pushAudio (buffer.getArrayOfReadPointers(), getTotalNumInputChannels(), buffer.getNumSamples());

    // Audio passes through unchanged.
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
}

// Parameters and settings can change on other threads (automation, project
// loading); they are applied from the message thread.
void AudioTrackCastProcessor::timerCallback()
{
    if (! active)
        return;

    // Network addresses change when Wi-Fi switches; look again every 2 s.
    if (--ticksUntilAddressRefresh <= 0)
    {
        ticksUntilAddressRefresh = 20;
        lanAddresses = audiotrackcast::findLanAddresses();
    }
    applyConfig();
}

AudioTrackCastProcessor::Settings AudioTrackCastProcessor::getSettings() const
{
    const juce::ScopedLock lock (settingsLock);
    return settings;
}

// Message thread only.
template <typename Fn>
void AudioTrackCastProcessor::changeSettings (Fn&& change)
{
    {
        const juce::ScopedLock lock (settingsLock);
        change (settings);
    }
    applyConfig();
}

void AudioTrackCastProcessor::applyConfig()
{
    if (! active)
        return;

    const auto now = getSettings();
    audiotrackcast::StreamEngine::Config config;
    config.transmit = parameters.getRawParameterValue ("transmit")->load() > 0.5f;
    const auto index = juce::jlimit (0, (int) std::size (bitrates) - 1,
                                     (int) parameters.getRawParameterValue ("bitrate")->load());
    config.bitrate = bitrates[index];
    config.local = now.localMode;
    config.localPort = now.localPort;
    config.server = now.server;
    config.key = now.key;
    config.password = now.password;
    engine.configure (config);
}

juce::String AudioTrackCastProcessor::getListenUrl() const
{
#if AUDIOTRACKCAST_SNAPSHOT
    if (demoUrl.isNotEmpty())
        return demoUrl;
#endif
    const auto now = getSettings();
    if (! now.localMode)
        return audiotrackcast::listenUrl (now.server, now.key);

    // The server may have moved to the next free port.
    const int port = engine.getStatus().localPort;
    return port > 0 ? audiotrackcast::localListenUrl (getEffectiveAddress(), port, now.key) : juce::String();
}

juce::String AudioTrackCastProcessor::getEffectiveAddress() const
{
    const auto chosen = getLocalAddress();
    for (const auto& lan : lanAddresses)
        if (lan.address == chosen)
            return chosen;
    return lanAddresses.empty() ? juce::String() : lanAddresses.front().address;
}

void AudioTrackCastProcessor::setLocalMode (bool shouldBeLocal)
{
    changeSettings ([&] (Settings& s) { s.localMode = shouldBeLocal; });
}

void AudioTrackCastProcessor::setLocalPort (int port)
{
    changeSettings ([&] (Settings& s) { s.localPort = juce::jlimit (1024, 65535, port); });
}

void AudioTrackCastProcessor::setLocalAddress (const juce::String& address)
{
    changeSettings ([&] (Settings& s) { s.localAddress = address; });
}

void AudioTrackCastProcessor::setServer (const juce::String& input)
{
    // Accepts a plain address or a connect code (address#password).
    const auto relay = audiotrackcast::parseRelayInput (input);
    changeSettings ([&] (Settings& s) {
        s.server = relay.server;
        if (relay.hasPassword)
            s.password = relay.password;
    });
}

void AudioTrackCastProcessor::setPassword (const juce::String& newPassword)
{
    changeSettings ([&] (Settings& s) { s.password = newPassword; });
}

void AudioTrackCastProcessor::createNewLink()
{
    changeSettings ([] (Settings& s) { s.key = audiotrackcast::generatePublishKey(); });
}

void AudioTrackCastProcessor::setPresetName (const juce::String& name)
{
    changeSettings ([&] (Settings& s) { s.presetName = name; });
}

audiotrackcast::Preset AudioTrackCastProcessor::makePreset (const juce::String& name) const
{
    const auto now = getSettings();
    audiotrackcast::Preset preset;
    preset.name = name.trim();
    preset.key = now.key;
    preset.local = now.localMode;
    preset.server = now.server;
    preset.password = now.password;
    preset.localPort = now.localPort;
    preset.localAddress = now.localAddress;
    preset.linkAddress = now.localMode ? getEffectiveAddress() : juce::String();
    const auto index = juce::jlimit (0, (int) std::size (bitrates) - 1, (int) parameters.getRawParameterValue ("bitrate")->load());
    preset.bitrateKbps = bitrates[index] / 1000;
    return preset;
}

void AudioTrackCastProcessor::applyPreset (const audiotrackcast::Preset& preset)
{
    // Nearest available quality.
    int index = 0;
    for (int i = 0; i < (int) std::size (bitrates); ++i)
        if (std::abs (bitrates[i] / 1000 - preset.bitrateKbps) < std::abs (bitrates[index] / 1000 - preset.bitrateKbps))
            index = i;
    if (auto* parameter = parameters.getParameter ("bitrate"))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) index));

    changeSettings ([&] (Settings& s) {
        s.key = preset.key;
        s.localMode = preset.local;
        s.server = preset.server;
        s.password = preset.password;
        s.localPort = juce::jlimit (1024, 65535, preset.localPort);
        s.localAddress = preset.localAddress;
        s.presetName = preset.name;
    });
}

void AudioTrackCastProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto now = getSettings();
    auto state = parameters.copyState();
    state.setProperty ("key", now.key, nullptr);
    state.setProperty ("server", now.server, nullptr);
    state.setProperty ("password", now.password, nullptr);
    state.setProperty ("mode", now.localMode ? "local" : "internet", nullptr);
    state.setProperty ("localPort", now.localPort, nullptr);
    state.setProperty ("localAddress", now.localAddress, nullptr);
    state.setProperty ("preset", now.presetName, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AudioTrackCastProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    {
        const juce::ScopedLock lock (settingsLock);
        if (const auto savedKey = state.getProperty ("key").toString(); audiotrackcast::isValidPublishKey (savedKey))
            settings.key = savedKey;
        settings.server = state.getProperty ("server", settings.server).toString();
        settings.password = state.getProperty ("password").toString();
        const auto mode = state.getProperty ("mode").toString();
        settings.localMode = mode.isNotEmpty() ? mode == "local" : settings.server.isEmpty();
        settings.localPort = juce::jlimit (1024, 65535, (int) state.getProperty ("localPort", 47800));
        settings.localAddress = state.getProperty ("localAddress").toString();
        settings.presetName = state.getProperty ("preset").toString();
    }
    ++restoreCount; // the timer applies it, and the editor shows it
    parameters.replaceState (state);
}

juce::AudioProcessorEditor* AudioTrackCastProcessor::createEditor()
{
    active = true;
    timerCallback(); // so the window opens with the link
    return new AudioTrackCastEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AudioTrackCastProcessor();
}

void AudioTrackCastProcessor::updateTrackProperties (const TrackProperties& properties)
{
    const juce::SpinLock::ScopedLockType lock (trackNameLock);
    trackName = properties.name.value_or (juce::String());
}

juce::String AudioTrackCastProcessor::getTrackName() const
{
    const juce::SpinLock::ScopedLockType lock (trackNameLock);
    return trackName;
}
