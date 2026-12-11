// SPDX-License-Identifier: AGPL-3.0-or-later
// Renders the plugin window to a PNG without a DAW and without audio I/O.
//   audiotrackcast-snapshot out.png [--en]                        (Local mode)
//   audiotrackcast-snapshot out.png [--en] relay-url [password]   (Internet mode)
// --en shows English (default German) without changing the saved choice.
// --1x renders at normal (non-Retina) resolution instead of 2x.
// --demo shows a made-up link, relay and status for documentation
// --ready: like --demo, but with no listeners yet ("Ready")
// --replaced: like --demo, with the longest status message
// screenshots: no real link, address or password appears.
// Also writes the QR code as the "Save QR" button does, next to it (out-qr.png).
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "plugin/QrCodeView.h"
#include "plugin/Widgets.h"
#include "plugin/Strings.h"

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI gui;

    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));
    const bool english = args.contains ("--en");
    args.removeString ("--en");
    const float scale = args.contains ("--1x") ? 1.0f : 2.0f;
    args.removeString ("--1x");
    const bool ready = args.contains ("--ready"); // demo without listeners
    args.removeString ("--ready");
    const bool replaced = args.contains ("--replaced"); // demo with the longest status message
    args.removeString ("--replaced");
    const bool demo = ready || replaced || args.contains ("--demo");
    args.removeString ("--demo");
    ui::Language::get().set (english ? 1 : 0, false);

    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (args.isEmpty() ? "snapshot.png" : args[0]);

    AudioTrackCastProcessor processor;
    processor.setLocalMode (args.size() <= 1);
    if (args.size() > 2)
        processor.setPassword (args[2]);
    if (args.size() > 1)
        processor.setServer (args[1]);

    if (demo)
    {
        processor.setLocalMode (false);
        processor.setServer ("https://relay.example.com");
        processor.setPassword ("example-password");
        audiotrackcast::Broadcaster::Status status;
        status.state = audiotrackcast::Broadcaster::State::Online;
        status.listenersConnected = ready ? 0 : 12;
        status.listenersJoined = ready ? 0 : 12;
        if (replaced)
            status.state = audiotrackcast::Broadcaster::State::Replaced;
        processor.setDemo ("https://relay.example.com/l/example-listen-id", status);
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorAndMakeActive());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (3000); // let it connect and refresh
    if (demo)
        for (auto* child : editor->getChildren())
            if (auto* meter = dynamic_cast<ui::LevelMeter*> (child))
                meter->showLevels (-11.0f, -13.5f, -6.5f, -8.0f);

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat().writeImageToStream (image, stream);
    QrCodeView qr;
    qr.setText (processor.getListenUrl());
    if (const auto code = qr.renderImage (1600); code.isValid())
    {
        const auto qrFile = out.getSiblingFile (out.getFileNameWithoutExtension() + "-qr.png");
        qrFile.deleteFile();
        juce::FileOutputStream qrStream (qrFile);
        juce::PNGImageFormat().writeImageToStream (code, qrStream);
    }

    processor.editorBeingDeleted (editor.get());
    editor.reset();
    return 0;
}
