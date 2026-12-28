// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "PluginProcessor.h"
#include "QrCodeView.h"
#include "Strings.h"
#include "Theme.h"
#include "Widgets.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Set by CMake (AUDIOTRACKCAST_DOCS_URL); it must not contain "#".
#ifndef AUDIOTRACKCAST_DOCS_URL
 #define AUDIOTRACKCAST_DOCS_URL "https://github.com/cylvester-digital-art/audiotrackcast/tree/main/docs"
#endif

// The plugin window:
//   PRESET      saved streaming setups (link + settings): load, save, delete,
//               export, import
// and four areas:
//   LEVEL       input meter with clip indicator
//   STREAM      transmit switch, status, listeners, quality
//   CONNECTION  Local network or Internet, and its settings
//   ACCESS      QR code, link, copy, open, save QR, new link
class AudioTrackCastEditor : public juce::AudioProcessorEditor,
                             private juce::Timer,
                             private juce::ChangeListener
{
public:
    explicit AudioTrackCastEditor (AudioTrackCastProcessor&);
    ~AudioTrackCastEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override; // language
    void applyLanguage();
    void refresh();
    void commitServer();
    void commitPassword();
    void commitPort();
    void showSettings();
    void showRestoredSettings();
    void updateModeControls();
    void updateAddressList (bool force = false);
    void confirmNewLink();
    void saveQrCode();
    void paintHeading (juce::Graphics&, ui::Text, juce::Rectangle<int> area) const;

    // Presets
    void reloadPresets();
    void updatePresetBox();
    void presetChosen();
    void requestLoad (const audiotrackcast::Preset&);
    void loadPreset (const audiotrackcast::Preset&);
    void checkPresetAddress (const audiotrackcast::Preset&);
    void savePreset();
    void storePreset (const juce::String& name);
    void deletePreset();
    void exportPreset();
    void importPreset();
    std::optional<audiotrackcast::Preset> selectedPreset() const;
    void showMessage (const juce::String& title, const juce::String& text);

    AudioTrackCastProcessor& audioTrackCastProcessor;
    ui::LookAndFeel lookAndFeel;

    ui::LanguageSwitch languageSwitch;
    ui::HelpButton helpButton { AUDIOTRACKCAST_DOCS_URL };
    ui::LevelMeter meter;

    // Stream
    ui::ToggleSwitch transmitSwitch;
    ui::SegmentedControl bitrateControl;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> transmitAttachment;
    std::unique_ptr<juce::ParameterAttachment> bitrateAttachment;

    // Connection
    ui::SegmentedControl modeControl;
    juce::TextEditor relayEditor, passwordEditor;     // Internet
    juce::ComboBox addressBox;                        // Local
    juce::TextEditor portEditor;
    std::vector<audiotrackcast::LanAddress> shownAddresses;
    juce::String shownSelection;
    int shownRestore = 0;

    // Access
    QrCodeView qr;
    juce::Label linkLabel;
    juce::TextButton copyButton, openButton, saveQrButton, newLinkButton;
    std::unique_ptr<juce::FileChooser> fileChooser;

    ui::LogoLink logoLink;

    // Presets
    audiotrackcast::PresetStore presetStore;
    std::vector<audiotrackcast::Preset> presets;
    juce::ComboBox presetBox;
    juce::TextButton savePresetButton, deletePresetButton, exportPresetButton, importPresetButton;
    std::unique_ptr<juce::AlertWindow> nameDialog;
    juce::String shownPresetState;
    int ticksUntilPresetReload = 0;

    // Status, drawn in paint()
    enum class Tone { neutral, good, live, problem };
    juce::String statusText;
    Tone statusTone = Tone::neutral;
    int listeners = 0;
    int connecting = 0;

    // Layout, set in resized()
    juce::Rectangle<int> presetHeading, levelHeading, streamHeading, connectionHeading, accessHeading;
    juce::Rectangle<int> statusArea, listenersArea, qualityLabel, fieldLabels;
    int dividerA = 0, dividerB = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioTrackCastEditor)
};
