// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginEditor.h"

namespace
{
const juce::Colour background { 0xff141519 };
const juce::Colour panel { 0xff1d1e23 };
const juce::Colour text { 0xfff1f1ee };
const juce::Colour muted { 0xff9a9ca3 };
const juce::Colour accent { 0xffe5484d };
const juce::Colour ok { 0xff3fb56f };
const juce::Colour warn { 0xffd9a21b };

// JUCE reads plain char literals as ASCII; build non-ASCII text from UTF-8.
const juce::String dot = juce::String::fromUTF8 (" \xc2\xb7 ");
const juce::String ellipsis = juce::String::fromUTF8 ("\xe2\x80\xa6");

constexpr int width = 600;
constexpr int height = 340;
constexpr int margin = 20;
} // namespace

AudioTrackCastEditor::AudioTrackCastEditor (AudioTrackCastProcessor& p)
    : AudioProcessorEditor (p), audioTrackCastProcessor (p)
{
    auto& lf = getLookAndFeel();
    lf.setColour (juce::TextButton::buttonColourId, panel);
    lf.setColour (juce::TextButton::textColourOffId, text);
    lf.setColour (juce::ComboBox::backgroundColourId, panel);
    lf.setColour (juce::ComboBox::outlineColourId, panel.brighter (0.15f));
    lf.setColour (juce::TextEditor::backgroundColourId, panel);
    lf.setColour (juce::TextEditor::outlineColourId, panel.brighter (0.15f));
    lf.setColour (juce::TextEditor::focusedOutlineColourId, accent);
    lf.setColour (juce::ToggleButton::tickColourId, accent);

    addAndMakeVisible (qr);

    linkLabel.setColour (juce::Label::textColourId, muted);
    linkLabel.setFont (juce::FontOptions (12.0f));
    linkLabel.setJustificationType (juce::Justification::topLeft);
    linkLabel.setMinimumHorizontalScale (1.0f);
    addAndMakeVisible (linkLabel);

    copyButton.onClick = [this] {
        juce::SystemClipboard::copyTextToClipboard (audioTrackCastProcessor.getListenUrl());
        copyButton.setButtonText ("Copied");
        juce::Timer::callAfterDelay (1500, [safe = juce::Component::SafePointer (this)] {
            if (safe != nullptr)
                safe->copyButton.setButtonText ("Copy link");
        });
    };
    openButton.onClick = [this] { juce::URL (audioTrackCastProcessor.getListenUrl()).launchInDefaultBrowser(); };
    addAndMakeVisible (copyButton);
    addAndMakeVisible (openButton);

    transmitButton.setColour (juce::ToggleButton::textColourId, text);
    addAndMakeVisible (transmitButton);

    bitrateBox.addItemList (AudioTrackCastProcessor::bitrateChoices, 1);
    addAndMakeVisible (bitrateBox);

    transmitAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioTrackCastProcessor.getParameters(), "transmit", transmitButton);
    bitrateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioTrackCastProcessor.getParameters(), "bitrate", bitrateBox);

    modeBox.addItem ("Local network", 1);
    modeBox.addItem ("Internet", 2);
    modeBox.setTooltip ("Local network: phones on the same Wi-Fi as this computer, no internet needed. "
                        "Internet: phones anywhere, through a relay.");
    modeBox.onChange = [this] {
        audioTrackCastProcessor.setLocalMode (modeBox.getSelectedId() == 1);
        updateModeControls();
        refresh();
    };
    addAndMakeVisible (modeBox);

    addressBox.setTooltip ("The network phones connect through. Automatic picks Wi-Fi or Ethernet.");
    addressBox.onChange = [this] {
        const int id = addressBox.getSelectedId();
        if (id == 1)
            audioTrackCastProcessor.setLocalAddress ({});
        else if (id >= 2 && id - 2 < (int) shownAddresses.size())
            audioTrackCastProcessor.setLocalAddress (shownAddresses[(size_t) (id - 2)].address);
        refresh();
    };
    addChildComponent (addressBox);

    portEditor.setInputRestrictions (5, "0123456789");
    portEditor.setText (juce::String (audioTrackCastProcessor.getLocalPort()), false);
    portEditor.setTooltip ("Web server port. If it is taken, the next free one is used.");
    portEditor.onReturnKey = [this] { commitPort(); };
    portEditor.onFocusLost = [this] { commitPort(); };
    addChildComponent (portEditor);

    for (auto* label : { &modeLabel, &relayLabel, &passwordLabel, &addressLabel, &portLabel })
    {
        label->setColour (juce::Label::textColourId, muted);
        label->setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (label);
    }

    relayEditor.setText (audioTrackCastProcessor.getServer(), false);
    relayEditor.setTextToShowWhenEmpty ("Relay address or connect code", muted.withAlpha (0.6f));
    relayEditor.onReturnKey = [this] { commitServer(); };
    relayEditor.onFocusLost = [this] { commitServer(); };
    addAndMakeVisible (relayEditor);

    passwordEditor.setPasswordCharacter ((juce::juce_wchar) 0x2022);
    passwordEditor.setText (audioTrackCastProcessor.getPassword(), false);
    passwordEditor.setTextToShowWhenEmpty ("optional", muted.withAlpha (0.6f));
    passwordEditor.onReturnKey = [this] { commitPassword(); };
    passwordEditor.onFocusLost = [this] { commitPassword(); };
    addAndMakeVisible (passwordEditor);

    newLinkButton.setTooltip ("Create a new link for this track. The old link and QR code stop working.");
    newLinkButton.onClick = [this] { confirmNewLink(); };
    addAndMakeVisible (newLinkButton);

    setSize (width, height);
    updateModeControls();
    refresh();
    startTimerHz (10);
}

AudioTrackCastEditor::~AudioTrackCastEditor()
{
    stopTimer();
}

void AudioTrackCastEditor::commitServer()
{
    if (relayEditor.getText().trim() != audioTrackCastProcessor.getServer())
    {
        audioTrackCastProcessor.setServer (relayEditor.getText());
        // A pasted connect code fills in both fields.
        relayEditor.setText (audioTrackCastProcessor.getServer(), false);
        passwordEditor.setText (audioTrackCastProcessor.getPassword(), false);
    }
    refresh();
}

void AudioTrackCastEditor::commitPassword()
{
    if (passwordEditor.getText() != audioTrackCastProcessor.getPassword())
        audioTrackCastProcessor.setPassword (passwordEditor.getText());
    refresh();
}

void AudioTrackCastEditor::commitPort()
{
    const int port = portEditor.getText().getIntValue();
    if (port != audioTrackCastProcessor.getLocalPort() && port > 0)
        audioTrackCastProcessor.setLocalPort (port);
    portEditor.setText (juce::String (audioTrackCastProcessor.getLocalPort()), false);
    refresh();
}

void AudioTrackCastEditor::updateModeControls()
{
    const bool local = audioTrackCastProcessor.isLocalMode();
    modeBox.setSelectedId (local ? 1 : 2, juce::dontSendNotification);

    for (juce::Component* c : { (juce::Component*) &relayLabel, (juce::Component*) &relayEditor,
                                (juce::Component*) &passwordLabel, (juce::Component*) &passwordEditor })
        c->setVisible (! local);
    for (juce::Component* c : { (juce::Component*) &addressLabel, (juce::Component*) &addressBox,
                                (juce::Component*) &portLabel, (juce::Component*) &portEditor })
        c->setVisible (local);

    qr.setPlaceholder (local ? "No network found. Connect this computer to Wi-Fi or Ethernet."
                             : "Enter the relay address below to get a link for this track.");
    updateAddressList();
}

// Rebuilds the address menu when the computer's networks change.
void AudioTrackCastEditor::updateAddressList()
{
    const auto& addresses = audioTrackCastProcessor.getLanAddresses();
    const auto selection = audioTrackCastProcessor.getLocalAddress();
    if (addressBox.getNumItems() > 0 && addresses == shownAddresses && selection == shownSelection)
        return;

    shownAddresses = addresses;
    shownSelection = selection;
    addressBox.clear (juce::dontSendNotification);

    addressBox.addItem ("Automatic (" + (addresses.empty() ? juce::String ("none found") : addresses.front().address) + ")", 1);
    int selectedId = 1;
    for (size_t i = 0; i < addresses.size(); ++i)
    {
        const int id = (int) i + 2;
        addressBox.addItem (addresses[i].address + " (" + addresses[i].interfaceName + ")", id);
        if (addresses[i].address == selection)
            selectedId = id;
    }
    if (selection.isNotEmpty() && selectedId == 1)
    {
        // The chosen network is gone (e.g. Wi-Fi off); the link falls back to automatic.
        addressBox.addItem (selection + " (not connected)", 1000);
        selectedId = 1000;
    }
    addressBox.setSelectedId (selectedId, juce::dontSendNotification);
}

void AudioTrackCastEditor::confirmNewLink()
{
    auto options = juce::MessageBoxOptions::makeOptionsOkCancel (
        juce::MessageBoxIconType::QuestionIcon, "Create a new link?",
        "Phones using the current link or QR code will no longer receive this track.", "New link", "Cancel", this);
    juce::AlertWindow::showAsync (options, [safe = juce::Component::SafePointer (this)] (int result) {
        if (safe != nullptr && result == 1)
        {
            safe->audioTrackCastProcessor.createNewLink();
            safe->refresh();
        }
    });
}

void AudioTrackCastEditor::timerCallback()
{
    refresh();
}

void AudioTrackCastEditor::refresh()
{
    updateAddressList();

    const auto url = audioTrackCastProcessor.getListenUrl();
    const bool local = audioTrackCastProcessor.isLocalMode();
    qr.setText (url);
    linkLabel.setText (url, juce::dontSendNotification);
    copyButton.setEnabled (url.isNotEmpty());
    openButton.setEnabled (url.isNotEmpty());

    const auto status = audioTrackCastProcessor.getStatus();
    const bool transmitOn = transmitButton.getToggleState();
    using State = audiotrackcast::Broadcaster::State;

    juce::String newText;
    juce::Colour newColour = muted;
    if (url.isEmpty() && local && status.state == State::Rejected)
    {
        newText = status.message; // e.g. ports in use
        newColour = accent;
    }
    else if (url.isEmpty() && local)
    {
        newText = audioTrackCastProcessor.getLanAddresses().empty()
                      ? juce::String ("No network: connect this computer to Wi-Fi or Ethernet")
                      : "Starting local server" + ellipsis;
        newColour = warn;
    }
    else if (url.isEmpty())
    {
        newText = "Set the relay address below";
        newColour = warn;
    }
    else if (! transmitOn)
    {
        newText = "Not transmitting";
    }
    else
    {
        switch (status.state)
        {
            case State::Off:
            case State::Connecting:
                newText = "Connecting to relay" + ellipsis;
                if (status.message.isNotEmpty())
                    newText << " (" << status.message << ")";
                newColour = warn;
                break;
            case State::Online:
                if (status.listenersConnected > 0)
                    newText << "Live" << dot << status.listenersConnected << (status.listenersConnected == 1 ? " listener" : " listeners");
                else
                    newText = "Ready" + dot + "waiting for listeners";
                if (const int connecting = status.listenersJoined - status.listenersConnected; connecting > 0)
                    newText << dot << connecting << " connecting";
                newColour = ok;
                break;
            case State::Replaced:
                newText = "Another AudioTrackCast uses this link. Click New link.";
                newColour = accent;
                break;
            case State::Rejected:
                newText = status.message.isNotEmpty() ? status.message : juce::String ("Relay refused the connection");
                newColour = accent;
                break;
        }
    }

    const float newLevel = juce::jmax (audioTrackCastProcessor.getInputLevel(), level * 0.85f);
    const bool levelChanged = std::abs (newLevel - level) > 0.002f;
    level = newLevel;

    if (newText != statusText || newColour != statusColour)
    {
        statusText = newText;
        statusColour = newColour;
        repaint (statusArea);
    }
    if (levelChanged)
        repaint (meterArea);
}

void AudioTrackCastEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);

    g.setColour (muted);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("AUDIOTRACKCAST", margin, 14, 200, 18, juce::Justification::centredLeft);

    // Status
    auto status = statusArea;
    g.setColour (statusColour);
    g.fillEllipse (status.removeFromLeft (10).withSizeKeepingCentre (10, 10).toFloat());
    status.removeFromLeft (8);
    g.setColour (text);
    g.setFont (juce::FontOptions (15.0f));
    g.drawFittedText (statusText, status, juce::Justification::centredLeft, 2);

    // Input meter (shows what the track sends)
    g.setColour (panel);
    g.fillRoundedRectangle (meterArea.toFloat(), 3.0f);
    const auto db = juce::Decibels::gainToDecibels (level, -60.0f);
    const auto fraction = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    g.setColour (level > 0.98f ? accent : ok);
    g.fillRoundedRectangle (meterArea.toFloat().withWidth ((float) meterArea.getWidth() * fraction), 3.0f);
}

void AudioTrackCastEditor::resized()
{
    auto area = getLocalBounds().reduced (margin);
    area.removeFromTop (22);

    // Bottom: mode and its settings
    auto settings = area.removeFromBottom (48);
    area.removeFromBottom (14);
    auto labels = settings.removeFromTop (18);
    auto row = settings;
    auto place = [&labels] (juce::Component& control, juce::Label& label, juce::Rectangle<int> bounds) {
        control.setBounds (bounds);
        label.setBounds (labels.withWidth (bounds.getWidth()).withX (bounds.getX() - 4));
    };

    newLinkButton.setBounds (row.removeFromRight (90));
    row.removeFromRight (10);
    const auto modeBounds = row.removeFromLeft (130);
    row.removeFromLeft (10);
    const auto thirdBounds = row.removeFromRight (110);
    row.removeFromRight (10);
    const auto secondBounds = row;

    place (modeBox, modeLabel, modeBounds);
    place (relayEditor, relayLabel, secondBounds);
    place (passwordEditor, passwordLabel, thirdBounds);
    place (addressBox, addressLabel, secondBounds);
    place (portEditor, portLabel, thirdBounds);

    // Left: QR code
    const int qrSize = juce::jmin (area.getHeight(), 210);
    qr.setBounds (area.removeFromLeft (qrSize).withSizeKeepingCentre (qrSize, qrSize));
    area.removeFromLeft (20);

    // Right: status, link, controls
    statusArea = area.removeFromTop (40);
    area.removeFromTop (4);
    linkLabel.setBounds (area.removeFromTop (34).translated (-4, 0));
    area.removeFromTop (8);
    auto buttons = area.removeFromTop (28);
    copyButton.setBounds (buttons.removeFromLeft (100));
    buttons.removeFromLeft (8);
    openButton.setBounds (buttons.removeFromLeft (70));
    area.removeFromTop (18);
    auto controls = area.removeFromTop (28);
    transmitButton.setBounds (controls.removeFromLeft (110).translated (-4, 0));
    bitrateBox.setBounds (controls.removeFromRight (110));
    area.removeFromTop (14);
    meterArea = area.removeFromTop (6);
}
