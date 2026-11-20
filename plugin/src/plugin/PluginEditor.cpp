// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PluginEditor.h"

#include "Strings.h"

using ui::Text;
using ui::tr;
namespace colour = ui::colour;

namespace
{
constexpr int width = 760;
constexpr int height = 440;
constexpr int margin = 24;
constexpr int headerHeight = 54;
constexpr int footerHeight = 50;
constexpr int fieldHeight = 30;

juce::StringArray bitrateLabels()
{
    juce::StringArray labels;
    for (const auto& choice : AudioTrackCastProcessor::bitrateChoices)
        labels.add (choice.upToFirstOccurrenceOf (" ", false, false));
    return labels;
}

void styleField (juce::TextEditor& editor)
{
    editor.setFont (ui::bodyFont (14.0f));
    editor.setIndents (9, 0);
    editor.setJustification (juce::Justification::centredLeft);
}
} // namespace

AudioTrackCastEditor::AudioTrackCastEditor (AudioTrackCastProcessor& p)
    : AudioProcessorEditor (p), audioTrackCastProcessor (p)
{
    setLookAndFeel (&lookAndFeel);

    addAndMakeVisible (languageSwitch);
    addAndMakeVisible (logoLink);

    // Level
    meter.takePeak = [this] (int channel) { return audioTrackCastProcessor.takeInputPeak (channel); };
    meter.takeClipped = [this] { return audioTrackCastProcessor.takeInputClipped(); };
    addAndMakeVisible (meter);

    // Stream
    addAndMakeVisible (transmitSwitch);
    transmitAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioTrackCastProcessor.getParameters(), "transmit", transmitSwitch);

    bitrateControl.setItems (bitrateLabels());
    addAndMakeVisible (bitrateControl);
    if (auto* parameter = audioTrackCastProcessor.getParameters().getParameter ("bitrate"))
    {
        bitrateAttachment = std::make_unique<juce::ParameterAttachment> (
            *parameter, [this] (float index) { bitrateControl.setSelectedIndex ((int) index, juce::dontSendNotification); });
        bitrateControl.onChange = [this] (int index) { bitrateAttachment->setValueAsCompleteGesture ((float) index); };
        bitrateAttachment->sendInitialUpdate();
    }

    // Connection
    modeControl.onChange = [this] (int index) {
        audioTrackCastProcessor.setLocalMode (index == 0);
        updateModeControls();
        refresh();
    };
    addAndMakeVisible (modeControl);

    addressBox.onChange = [this] {
        const int id = addressBox.getSelectedId();
        if (id == 1)
            audioTrackCastProcessor.setLocalAddress ({});
        else if (id >= 2 && id - 2 < (int) shownAddresses.size())
            audioTrackCastProcessor.setLocalAddress (shownAddresses[(size_t) (id - 2)].address);
        refresh();
    };
    addChildComponent (addressBox);

    styleField (portEditor);
    portEditor.setInputRestrictions (5, "0123456789");
    portEditor.setText (juce::String (audioTrackCastProcessor.getLocalPort()), false);
    portEditor.onReturnKey = [this] { commitPort(); };
    portEditor.onFocusLost = [this] { commitPort(); };
    addChildComponent (portEditor);

    styleField (relayEditor);
    relayEditor.setText (audioTrackCastProcessor.getServer(), false);
    relayEditor.onReturnKey = [this] { commitServer(); };
    relayEditor.onFocusLost = [this] { commitServer(); };
    addChildComponent (relayEditor);

    styleField (passwordEditor);
    passwordEditor.setPasswordCharacter ((juce::juce_wchar) 0x2022);
    passwordEditor.setText (audioTrackCastProcessor.getPassword(), false);
    passwordEditor.onReturnKey = [this] { commitPassword(); };
    passwordEditor.onFocusLost = [this] { commitPassword(); };
    addChildComponent (passwordEditor);

    // Access
    addAndMakeVisible (qr);
    linkLabel.setFont (ui::bodyFont (12.0f));
    linkLabel.setColour (juce::Label::textColourId, colour::soft);
    linkLabel.setJustificationType (juce::Justification::topLeft);
    linkLabel.setMinimumHorizontalScale (1.0f);
    linkLabel.setBorderSize ({});
    addAndMakeVisible (linkLabel);

    copyButton.onClick = [this] {
        juce::SystemClipboard::copyTextToClipboard (audioTrackCastProcessor.getListenUrl());
        copyButton.setButtonText (tr (Text::copied));
        juce::Timer::callAfterDelay (1500, [safe = juce::Component::SafePointer (this)] {
            if (safe != nullptr)
                safe->copyButton.setButtonText (tr (Text::copyLink));
        });
    };
    openButton.onClick = [this] { juce::URL (audioTrackCastProcessor.getListenUrl()).launchInDefaultBrowser(); };
    saveQrButton.onClick = [this] { saveQrCode(); };
    newLinkButton.onClick = [this] { confirmNewLink(); };
    for (auto* button : { &copyButton, &openButton, &saveQrButton, &newLinkButton })
        addAndMakeVisible (button);

    ui::Language::get().addChangeListener (this);
    setSize (width, height);
    applyLanguage();
    startTimerHz (10);
}

AudioTrackCastEditor::~AudioTrackCastEditor()
{
    ui::Language::get().removeChangeListener (this);
    stopTimer();
    setLookAndFeel (nullptr);
}

void AudioTrackCastEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    applyLanguage();
}

void AudioTrackCastEditor::applyLanguage()
{
    transmitSwitch.setButtonText (tr (Text::transmit));
    modeControl.setItems ({ tr (Text::local), tr (Text::internet) });
    relayEditor.setTextToShowWhenEmpty (tr (Text::relayHint), colour::soft.withMultipliedAlpha (0.6f));
    passwordEditor.setTextToShowWhenEmpty (tr (Text::optional), colour::soft.withMultipliedAlpha (0.6f));
    copyButton.setButtonText (tr (Text::copyLink));
    openButton.setButtonText (tr (Text::open));
    saveQrButton.setButtonText (tr (Text::saveQr));
    newLinkButton.setButtonText (tr (Text::newLink));
    updateModeControls();
    updateAddressList (true);
    refresh();
    repaint();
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
    modeControl.setSelectedIndex (local ? 0 : 1, juce::dontSendNotification);

    relayEditor.setVisible (! local);
    passwordEditor.setVisible (! local);
    addressBox.setVisible (local);
    portEditor.setVisible (local);

    qr.setPlaceholder (local ? tr (Text::noNetwork) : tr (Text::enterRelay));
    repaint (fieldLabels);
}

// Rebuilds the network menu when the computer's networks change.
void AudioTrackCastEditor::updateAddressList (bool force)
{
    const auto& addresses = audioTrackCastProcessor.getLanAddresses();
    const auto selection = audioTrackCastProcessor.getLocalAddress();
    if (! force && addressBox.getNumItems() > 0 && addresses == shownAddresses && selection == shownSelection)
        return;

    shownAddresses = addresses;
    shownSelection = selection;
    addressBox.clear (juce::dontSendNotification);

    addressBox.addItem (tr (Text::automatic) + " (" + (addresses.empty() ? tr (Text::noneFound) : addresses.front().address) + ")", 1);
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
        addressBox.addItem (selection + " (" + tr (Text::notConnected) + ")", 1000);
        selectedId = 1000;
    }
    addressBox.setSelectedId (selectedId, juce::dontSendNotification);
}

void AudioTrackCastEditor::confirmNewLink()
{
    auto options = juce::MessageBoxOptions()
                       .withIconType (juce::MessageBoxIconType::NoIcon)
                       .withTitle (tr (Text::newLinkTitle))
                       .withMessage (tr (Text::newLinkText))
                       .withButton (tr (Text::newLink))
                       .withButton (tr (Text::cancel))
                       .withAssociatedComponent (this);
    juce::AlertWindow::showAsync (options, [safe = juce::Component::SafePointer (this)] (int result) {
        if (safe != nullptr && result == 1)
        {
            safe->audioTrackCastProcessor.createNewLink();
            safe->refresh();
        }
    });
}

void AudioTrackCastEditor::saveQrCode()
{
    // About 1600 px: sharp when printed at A6 to A4 or projected.
    const auto image = qr.renderImage (1600);
    if (! image.isValid())
        return;

    auto name = audioTrackCastProcessor.getTrackName().removeCharacters ("\\/:*?\"<>|").trim();
    if (name.isEmpty())
        name = audioTrackCastProcessor.getListenUrl().fromLastOccurrenceOf ("/", false, false).substring (0, 6);
    const auto suggested = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                               .getChildFile ("AudioTrackCast QR " + name + ".png");

    fileChooser = std::make_unique<juce::FileChooser> (tr (Text::saveQrTitle), suggested, "*.png");
    const auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;
    fileChooser->launchAsync (flags, [image] (const juce::FileChooser& chooser) {
        auto file = chooser.getResult();
        if (file == juce::File())
            return;
        file = file.withFileExtension ("png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        if (stream.openedOk())
            juce::PNGImageFormat().writeImageToStream (image, stream);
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
    for (auto* button : { &copyButton, &openButton, &saveQrButton })
        button->setEnabled (url.isNotEmpty());

    const auto status = audioTrackCastProcessor.getStatus();
    const bool transmitOn = transmitSwitch.getToggleState();
    using State = audiotrackcast::Broadcaster::State;

    juce::String text;
    Tone tone = Tone::neutral;
    int newListeners = 0, newConnecting = 0;

    if (url.isEmpty() && local && status.state == State::Rejected)
    {
        text = tr (Text::portsInUse);
        tone = Tone::problem;
    }
    else if (url.isEmpty() && local)
    {
        text = audioTrackCastProcessor.getLanAddresses().empty() ? tr (Text::noNetwork) : tr (Text::startingServer);
        tone = Tone::problem;
    }
    else if (url.isEmpty())
    {
        text = tr (Text::enterRelay);
        tone = Tone::problem;
    }
    else if (! transmitOn)
    {
        text = tr (Text::notTransmitting);
    }
    else
    {
        switch (status.state)
        {
            case State::Off:
            case State::Connecting:
                text = tr (Text::connectingRelay);
                break;
            case State::Online:
                newListeners = status.listenersConnected;
                newConnecting = juce::jmax (0, status.listenersJoined - status.listenersConnected);
                text = newListeners > 0 ? tr (Text::live) : tr (Text::ready);
                tone = newListeners > 0 ? Tone::live : Tone::good;
                break;
            case State::Replaced:
                text = tr (Text::replaced);
                tone = Tone::problem;
                break;
            case State::Rejected:
            {
                // The relay's messages are English; show ours instead.
                const auto& m = status.message;
                text = m.containsIgnoreCase ("password")       ? tr (Text::wrongPassword)
                     : m.containsIgnoreCase ("update the")     ? tr (Text::pluginOutdated)
                     : m.containsIgnoreCase ("relay is older") ? tr (Text::relayOutdated)
                     : m.containsIgnoreCase ("key")            ? tr (Text::invalidKey)
                                                               : tr (Text::refused);
                tone = Tone::problem;
                break;
            }
        }
    }

    if (text != statusText || tone != statusTone || newListeners != listeners || newConnecting != connecting)
    {
        statusText = text;
        statusTone = tone;
        listeners = newListeners;
        connecting = newConnecting;
        repaint (statusArea.getUnion (listenersArea));
    }
}

void AudioTrackCastEditor::paintHeading (juce::Graphics& g, Text heading, juce::Rectangle<int> area) const
{
    g.setColour (colour::soft);
    g.setFont (ui::headingFont (10.0f));
    g.drawText (tr (heading), area, juce::Justification::centredLeft);
}

void AudioTrackCastEditor::paint (juce::Graphics& g)
{
    g.fillAll (colour::black);

    // Header
    g.setColour (colour::strong);
    g.setFont (ui::headingFont (15.0f));
    g.drawText ("AUDIOTRACKCAST", margin, 0, 320, headerHeight, juce::Justification::centredLeft);
    g.setColour (colour::line);
    g.drawHorizontalLine (headerHeight, 0.0f, (float) width);
    g.drawHorizontalLine (height - footerHeight, 0.0f, (float) width);
    g.drawVerticalLine (dividerA, (float) headerHeight, (float) (height - footerHeight));
    g.drawVerticalLine (dividerB, (float) headerHeight, (float) (height - footerHeight));

    paintHeading (g, Text::level, levelHeading);
    paintHeading (g, Text::stream, streamHeading);
    paintHeading (g, Text::connection, connectionHeading);
    paintHeading (g, Text::access, accessHeading);

    // Status: dot and text
    auto status = statusArea;
    const auto dot = status.removeFromLeft (10).withSizeKeepingCentre (8, 8).toFloat();
    switch (statusTone)
    {
        case Tone::live:    g.setColour (colour::accent); g.fillEllipse (dot); break;
        case Tone::good:    g.setColour (colour::white);  g.fillEllipse (dot); break;
        case Tone::neutral: g.setColour (colour::faint);  g.fillEllipse (dot); break;
        case Tone::problem: g.setColour (colour::strong); g.drawEllipse (dot.reduced (0.75f), 1.5f); break;
    }
    status.removeFromLeft (10);
    g.setColour (statusTone == Tone::neutral ? colour::soft : colour::strong);
    g.setFont (ui::bodyFont (15.0f));
    g.drawFittedText (statusText, status, juce::Justification::centredLeft, 2);

    // Listener count, like a counter on a broadcast desk
    auto counter = listenersArea;
    g.setColour (listeners > 0 ? colour::white : colour::soft);
    g.setFont (ui::bodyFont (30.0f));
    g.drawText (juce::String (listeners), counter.removeFromTop (32), juce::Justification::centredRight);
    g.setColour (colour::soft);
    g.setFont (ui::bodyFont (11.0f));
    auto caption = tr (Text::listeners);
    if (connecting > 0)
        caption << "  +" << tr (Text::connectingListeners).replace ("%d", juce::String (connecting));
    g.drawText (caption, counter, juce::Justification::topRight);

    // Field captions
    g.setFont (ui::bodyFont (11.0f));
    g.drawText (tr (Text::quality), qualityLabel, juce::Justification::bottomLeft);
    const bool local = audioTrackCastProcessor.isLocalMode();
    auto captions = fieldLabels;
    const auto first = captions.removeFromLeft (fieldLabels.getWidth() - 106);
    g.drawText (tr (local ? Text::network : Text::relay), first, juce::Justification::bottomLeft);
    captions.removeFromLeft (10);
    g.drawText (tr (local ? Text::port : Text::password), captions, juce::Justification::bottomLeft);

    // Version, bottom left
    g.setColour (colour::faint);
    g.drawText ("v" AUDIOTRACKCAST_VERSION, margin, height - footerHeight, 120, footerHeight, juce::Justification::centredLeft);
}

void AudioTrackCastEditor::resized()
{
    auto header = juce::Rectangle<int> (0, 0, width, headerHeight).reduced (margin, 0);
    languageSwitch.setBounds (header.removeFromRight (languageSwitch.getIdealWidth() + 4).withSizeKeepingCentre (languageSwitch.getIdealWidth() + 4, 28));

    logoLink.setBounds (width - margin - 124, height - footerHeight + 9, 124, 32);

    auto body = juce::Rectangle<int> (0, headerHeight, width, height - headerHeight - footerHeight).reduced (margin, 18);

    // LEVEL
    auto level = body.removeFromLeft (70);
    levelHeading = level.removeFromTop (14);
    level.removeFromTop (14);
    meter.setBounds (level);
    body.removeFromLeft (20);
    dividerA = body.getX();
    body.removeFromLeft (20);

    // ACCESS (right)
    auto access = body.removeFromRight (236);
    body.removeFromRight (20);
    dividerB = body.getRight();
    body.removeFromRight (20);
    accessHeading = access.removeFromTop (14);
    access.removeFromTop (14);
    const int qrSize = 170;
    qr.setBounds (access.removeFromTop (qrSize).withWidth (qrSize));
    access.removeFromTop (10);
    linkLabel.setBounds (access.removeFromTop (30));
    access.removeFromTop (6);
    const int buttonWidth = (access.getWidth() - 8) / 2;
    auto row = access.removeFromTop (28);
    copyButton.setBounds (row.removeFromLeft (buttonWidth));
    openButton.setBounds (row.removeFromRight (buttonWidth));
    access.removeFromTop (8);
    row = access.removeFromTop (28);
    saveQrButton.setBounds (row.removeFromLeft (buttonWidth));
    newLinkButton.setBounds (row.removeFromRight (buttonWidth));

    // STREAM (middle, top)
    auto middle = body;
    streamHeading = middle.removeFromTop (14);
    middle.removeFromTop (12);
    auto streamRow = middle.removeFromTop (48);
    listenersArea = streamRow.removeFromRight (120);
    transmitSwitch.setBounds (streamRow.removeFromTop (30).withWidth (180));
    statusArea = juce::Rectangle<int> (middle.getX(), middle.getY() + 2, middle.getWidth(), 22);
    middle.removeFromTop (28);
    qualityLabel = middle.removeFromTop (18);
    middle.removeFromTop (4);
    bitrateControl.setBounds (middle.removeFromTop (fieldHeight));

    // CONNECTION (middle, bottom)
    middle.removeFromTop (22);
    connectionHeading = middle.removeFromTop (14);
    middle.removeFromTop (12);
    modeControl.setBounds (middle.removeFromTop (fieldHeight));
    middle.removeFromTop (4);
    fieldLabels = middle.removeFromTop (18);
    middle.removeFromTop (4);
    auto fields = middle.removeFromTop (fieldHeight);
    const auto second = fields.removeFromRight (96);
    fields.removeFromRight (10);
    addressBox.setBounds (fields);
    relayEditor.setBounds (fields);
    portEditor.setBounds (second);
    passwordEditor.setBounds (second);
}
