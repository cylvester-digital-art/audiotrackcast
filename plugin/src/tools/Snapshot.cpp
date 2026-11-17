// SPDX-License-Identifier: AGPL-3.0-or-later
// Renders the plugin window to a PNG without a DAW and without audio I/O.
//   audiotrackcast-snapshot out.png                       (Local mode)
//   audiotrackcast-snapshot out.png relay-url [password]  (Internet mode)
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "snapshot.png");

    AudioTrackCastProcessor processor;
    processor.setLocalMode (argc <= 2);
    if (argc > 3)
        processor.setPassword (argv[3]);
    if (argc > 2)
        processor.setServer (argv[2]);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorAndMakeActive());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (3000); // let it connect and refresh

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    juce::FileOutputStream stream (out);
    stream.setPosition (0);
    stream.truncate();
    juce::PNGImageFormat().writeImageToStream (image, stream);
    processor.editorBeingDeleted (editor.get());
    editor.reset();
    return 0;
}
