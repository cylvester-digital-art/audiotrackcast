// SPDX-License-Identifier: AGPL-3.0-or-later
// Renders the plugin window to a PNG without a DAW and without audio I/O.
//   audiotrackcast-snapshot out.png [--en]                        (Local mode)
//   audiotrackcast-snapshot out.png [--en] relay-url [password]   (Internet mode)
// --en shows English (default German) without changing the saved choice.
// --1x renders at normal (non-Retina) resolution instead of 2x.
// Also writes the QR code as the "Save QR" button does, next to it (out-qr.png).
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "plugin/QrCodeView.h"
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
    ui::Language::get().set (english ? 1 : 0, false);

    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (args.isEmpty() ? "snapshot.png" : args[0]);

    AudioTrackCastProcessor processor;
    processor.setLocalMode (args.size() <= 1);
    if (args.size() > 2)
        processor.setPassword (args[2]);
    if (args.size() > 1)
        processor.setServer (args[1]);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorAndMakeActive());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (3000); // let it connect and refresh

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
