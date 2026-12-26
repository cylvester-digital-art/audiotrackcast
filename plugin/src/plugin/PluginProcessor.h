// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "core/NetworkAddresses.h"
#include "core/Preset.h"
#include "core/StreamEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

// Pass-through effect: audio is left untouched; a copy is streamed to phones.
class AudioTrackCastProcessor : public juce::AudioProcessor,
                                private juce::Timer
{
public:
    AudioTrackCastProcessor();
    ~AudioTrackCastProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "AudioTrackCast"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Saved with the DAW project, so the link (and its QR code) stays the same.
    struct Settings
    {
        juce::String key; // publish key
        juce::String server;
        juce::String password;
        bool localMode = true;
        int localPort = 47800;
        juce::String localAddress; // empty = automatic
        juce::String presetName;   // last saved or loaded here
    };
    Settings getSettings() const; // any thread

    // Grows whenever the DAW restores saved settings.
    int getRestoreCount() const { return restoreCount; }

    // For the editor (message thread).
    juce::AudioProcessorValueTreeState& getParameters() { return parameters; }
    juce::String getListenUrl() const;

    // Local mode: phones on this computer's network connect to the plugin
    // directly. Internet mode: phones connect through the relay.
    bool isLocalMode() const { return getSettings().localMode; }
    void setLocalMode (bool shouldBeLocal);
    int getLocalPort() const { return getSettings().localPort; }
    void setLocalPort (int port);
    juce::String getLocalAddress() const { return getSettings().localAddress; }
    void setLocalAddress (const juce::String& address);
    const std::vector<audiotrackcast::LanAddress>& getLanAddresses() const { return lanAddresses; }
    juce::String getEffectiveAddress() const; // the address the link uses

    juce::String getServer() const { return getSettings().server; }
    juce::String getPassword() const { return getSettings().password; }
    void setServer (const juce::String& newServer);
    void setPassword (const juce::String& newPassword);
    void createNewLink();

    // Presets: the current link and settings under a name, and back.
    audiotrackcast::Preset makePreset (const juce::String& name) const;
    void applyPreset (const audiotrackcast::Preset&);
    juce::String getKey() const { return getSettings().key; }
    juce::String getPresetName() const { return getSettings().presetName; }
    void setPresetName (const juce::String& name);

    // The DAW's name for the track the plugin is on, if the host tells it.
    void updateTrackProperties (const TrackProperties& properties) override;
    juce::String getTrackName() const;
#if AUDIOTRACKCAST_SNAPSHOT
    // Snapshot tool only: show a made-up link and status (screenshots for
    // the docs, without any real link or credentials).
    void setDemo (const juce::String& url, const audiotrackcast::Broadcaster::Status& status)
    {
        demoUrl = url;
        demoStatus = status;
    }
    audiotrackcast::Broadcaster::Status getStatus() const { return demoUrl.isNotEmpty() ? demoStatus : engine.getStatus(); }
#else
    audiotrackcast::Broadcaster::Status getStatus() const { return engine.getStatus(); }
#endif
    float takeInputPeak (int channel) { return engine.takePeak (channel); }
    bool takeInputClipped() { return engine.takeClipped(); }

    static const juce::StringArray bitrateChoices;

private:
#if AUDIOTRACKCAST_SNAPSHOT
    juce::String demoUrl;
    audiotrackcast::Broadcaster::Status demoStatus;
#endif
    void timerCallback() override;
    void applyConfig();
    template <typename Fn>
    void changeSettings (Fn&& change);
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState parameters;
    audiotrackcast::StreamEngine engine;

    // Hosts may save and restore the state on any thread.
    juce::CriticalSection settingsLock;
    Settings settings;
    std::atomic<int> restoreCount { 0 };

    // Set once the DAW uses the plugin (or opens its window). Before that, as
    // in a plugin scan, it does not touch the network.
    std::atomic<bool> active { false };

    std::vector<audiotrackcast::LanAddress> lanAddresses;

    mutable juce::SpinLock trackNameLock;
    juce::String trackName;
    int ticksUntilAddressRefresh = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioTrackCastProcessor)
};
