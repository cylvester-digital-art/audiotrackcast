// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "PluginProcessor.h"
#include "QrCodeView.h"

#include <juce_audio_processors/juce_audio_processors.h>

class AudioTrackCastEditor : public juce::AudioProcessorEditor,
                             private juce::Timer
{
public:
    explicit AudioTrackCastEditor (AudioTrackCastProcessor&);
    ~AudioTrackCastEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refresh();
    void commitServer();
    void commitPassword();
    void commitPort();
    void updateModeControls();
    void updateAddressList();
    void confirmNewLink();

    AudioTrackCastProcessor& audioTrackCastProcessor;

    QrCodeView qr;
    juce::Label linkLabel;
    juce::TextButton copyButton { "Copy link" };
    juce::TextButton openButton { "Open" };
    juce::ToggleButton transmitButton { "Transmit" };
    juce::ComboBox bitrateBox;

    juce::Label modeLabel { {}, "Mode" };
    juce::ComboBox modeBox;

    // Internet mode
    juce::Label relayLabel { {}, "Relay" };
    juce::TextEditor relayEditor;
    juce::Label passwordLabel { {}, "Password" };
    juce::TextEditor passwordEditor;

    // Local mode
    juce::Label addressLabel { {}, "Network" };
    juce::ComboBox addressBox;
    juce::Label portLabel { {}, "Port" };
    juce::TextEditor portEditor;
    std::vector<audiotrackcast::LanAddress> shownAddresses;
    juce::String shownSelection;
    juce::TextButton newLinkButton { "New link" };

    // Created after the combo box has its items.
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> transmitAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> bitrateAttachment;

    juce::String statusText;
    juce::Colour statusColour;
    float level = 0.0f;

    juce::Rectangle<int> statusArea, meterArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioTrackCastEditor)
};
