// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

namespace audiotrackcast
{
// A named streaming setup that can be loaded again, so a link (and every
// printed QR code for it) can be reused in other projects and on other
// computers.
//
// The publish key is what makes the link: whoever has a preset file can
// stream on that link. Treat preset files like passwords.
struct Preset
{
    juce::String name;
    juce::String key;          // publish key; the link's listen id derives from it
    bool local = true;         // Local network or Internet mode
    juce::String server;       // Internet: relay address
    juce::String password;     // Internet: publish password
    int localPort = 47800;     // Local: web server port
    juce::String localAddress; // Local: chosen network, empty = automatic
    juce::String linkAddress;  // Local: the address the link used when saved
    int bitrateKbps = 128;

    // Same link and settings (ignores the name and linkAddress).
    bool sameSettings (const Preset& other) const;

    juce::String toJson() const;
    static std::optional<Preset> fromJson (const juce::String& json);

    static constexpr const char* fileExtension = ".atcpreset";
};

// Preset files in one folder, one file per preset.
class PresetStore
{
public:
    // macOS: ~/Library/Application Support/CYLVESTER/AudioTrackCast/Presets
    // Windows: %APPDATA%\CYLVESTER\AudioTrackCast\Presets
    static juce::File defaultFolder();

    explicit PresetStore (juce::File folder = defaultFolder());

    std::vector<Preset> list() const; // sorted by name
    std::optional<Preset> find (const juce::String& name) const;
    std::optional<Preset> findByKey (const juce::String& key) const;

    bool save (const Preset&);                       // creates or replaces
    bool remove (const juce::String& name);          // moves the file to the trash
    juce::File fileFor (const juce::String& name) const;

    static std::optional<Preset> readFile (const juce::File&);
    static bool writeFile (const Preset&, const juce::File&);

private:
    juce::File folder;
};
} // namespace audiotrackcast
