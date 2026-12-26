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
      parameters (*this, nullptr, "AudioTrackCast", createLayout()),
      key (audiotrackcast::generatePublishKey()),
      server (AUDIOTRACKCAST_DEFAULT_SERVER)
{
    // New instances start in Local mode unless the build has a relay preset.
    localMode = server.isEmpty();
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

// Parameters can change on the audio thread (automation); configuration is
// applied from the message thread instead.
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

void AudioTrackCastProcessor::applyConfig()
{
    if (! active)
        return;

    audiotrackcast::StreamEngine::Config config;
    config.transmit = parameters.getRawParameterValue ("transmit")->load() > 0.5f;
    const auto index = juce::jlimit (0, (int) std::size (bitrates) - 1,
                                     (int) parameters.getRawParameterValue ("bitrate")->load());
    config.bitrate = bitrates[index];
    config.local = localMode;
    config.localPort = localPort;
    config.server = server;
    config.key = key;
    config.password = password;
    engine.configure (config);
}

juce::String AudioTrackCastProcessor::getListenUrl() const
{
#if AUDIOTRACKCAST_SNAPSHOT
    if (demoUrl.isNotEmpty())
        return demoUrl;
#endif
    if (! localMode)
        return audiotrackcast::listenUrl (server, key);

    // The server may have moved to the next free port.
    const int port = engine.getStatus().localPort;
    return port > 0 ? audiotrackcast::localListenUrl (getEffectiveAddress(), port, key) : juce::String();
}

juce::String AudioTrackCastProcessor::getEffectiveAddress() const
{
    for (const auto& lan : lanAddresses)
        if (lan.address == localAddress)
            return localAddress;
    return lanAddresses.empty() ? juce::String() : lanAddresses.front().address;
}

void AudioTrackCastProcessor::setLocalMode (bool shouldBeLocal)
{
    localMode = shouldBeLocal;
    applyConfig();
}

void AudioTrackCastProcessor::setLocalPort (int port)
{
    localPort = juce::jlimit (1024, 65535, port);
    applyConfig();
}

void AudioTrackCastProcessor::setLocalAddress (const juce::String& address)
{
    localAddress = address;
}

void AudioTrackCastProcessor::setServer (const juce::String& input)
{
    // Accepts a plain address or a connect code (address#password).
    const auto relay = audiotrackcast::parseRelayInput (input);
    server = relay.server;
    if (relay.hasPassword)
        password = relay.password;
    applyConfig();
}

void AudioTrackCastProcessor::setPassword (const juce::String& newPassword)
{
    password = newPassword;
    applyConfig();
}

void AudioTrackCastProcessor::createNewLink()
{
    key = audiotrackcast::generatePublishKey();
    applyConfig();
}

audiotrackcast::Preset AudioTrackCastProcessor::makePreset (const juce::String& name) const
{
    audiotrackcast::Preset preset;
    preset.name = name.trim();
    preset.key = key;
    preset.local = localMode;
    preset.server = server;
    preset.password = password;
    preset.localPort = localPort;
    preset.localAddress = localAddress;
    preset.linkAddress = localMode ? getEffectiveAddress() : juce::String();
    const auto index = juce::jlimit (0, (int) std::size (bitrates) - 1, (int) parameters.getRawParameterValue ("bitrate")->load());
    preset.bitrateKbps = bitrates[index] / 1000;
    return preset;
}

void AudioTrackCastProcessor::applyPreset (const audiotrackcast::Preset& preset)
{
    key = preset.key;
    localMode = preset.local;
    server = preset.server;
    password = preset.password;
    localPort = juce::jlimit (1024, 65535, preset.localPort);
    localAddress = preset.localAddress;
    presetName = preset.name;

    // Nearest available quality.
    int index = 0;
    for (int i = 0; i < (int) std::size (bitrates); ++i)
        if (std::abs (bitrates[i] / 1000 - preset.bitrateKbps) < std::abs (bitrates[index] / 1000 - preset.bitrateKbps))
            index = i;
    if (auto* parameter = parameters.getParameter ("bitrate"))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) index));

    applyConfig();
}

void AudioTrackCastProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty ("key", key, nullptr);
    state.setProperty ("server", server, nullptr);
    state.setProperty ("password", password, nullptr);
    state.setProperty ("mode", localMode ? "local" : "internet", nullptr);
    state.setProperty ("localPort", localPort, nullptr);
    state.setProperty ("localAddress", localAddress, nullptr);
    state.setProperty ("preset", presetName, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AudioTrackCastProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    if (const auto savedKey = state.getProperty ("key").toString(); audiotrackcast::isValidPublishKey (savedKey))
        key = savedKey;
    server = state.getProperty ("server", server).toString();
    password = state.getProperty ("password").toString();
    const auto mode = state.getProperty ("mode").toString();
    localMode = mode.isNotEmpty() ? mode == "local" : server.isEmpty();
    localPort = juce::jlimit (1024, 65535, (int) state.getProperty ("localPort", 47800));
    localAddress = state.getProperty ("localAddress").toString();
    presetName = state.getProperty ("preset").toString();
    parameters.replaceState (state);
    applyConfig();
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
