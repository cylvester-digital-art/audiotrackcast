// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Texts of the plugin window in several languages. German is the default.
//
// To add a language: add a column to the table in Strings.cpp and an entry to
// `languages`. The choice applies to every AudioTrackCast window and is kept
// in the user's settings (not in the DAW project).
namespace ui
{
enum class Text
{
    level, stream, connection, access,
    transmit, quality, mode, local, internet,
    network, automatic, noneFound, notConnected, port,
    relay, relayHint, password, optional,
    copyLink, copied, open, saveQr, saveQrTitle, newLink, newLinkTitle, newLinkText, cancel,
    listeners, connectingListeners,
    notTransmitting, connectingRelay, ready, live, replaced, noNetwork, startingServer, portsInUse,
    enterRelay, wrongPassword, pluginOutdated, relayOutdated, invalidKey, refused,
    developedBy,
    preset, noPreset, modified, save, remove, exportPreset, importPreset,
    savePresetTitle, presetName, replaceTitle, replaceText, replace,
    loadTitle, loadText, loadUnsaved, load,
    deleteTitle, deleteText, importFailed, saveFailed,
    addressChangedTitle, addressChangedText,
    creditProject, creditFunding,
    count
};

struct LanguageInfo
{
    const char* code; // "de"
    const char* name; // shown in the switcher: "DE"
};

const std::vector<LanguageInfo>& languages();

class Language : public juce::ChangeBroadcaster,
                 private juce::DeletedAtShutdown
{
public:
    static Language& get();
    ~Language() override { clearSingletonInstance(); }
    JUCE_DECLARE_SINGLETON_INLINE (Language, false)

    int index() const { return current; }
    // Switches all open windows; `remember` keeps the choice for next time.
    void set (int languageIndex, bool remember = true);

    Language();

private:
    juce::PropertiesFile::Options options() const;
    int current = 0;
};

juce::String tr (Text);
} // namespace ui
