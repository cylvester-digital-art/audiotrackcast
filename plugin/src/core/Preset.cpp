// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Preset.h"

#include "StreamKey.h"

namespace audiotrackcast
{
namespace
{
constexpr const char* formatName = "audiotrackcast-preset";
constexpr int formatVersion = 1;
} // namespace

bool Preset::sameSettings (const Preset& other) const
{
    return key == other.key && local == other.local && server == other.server && password == other.password
        && localPort == other.localPort && localAddress == other.localAddress && bitrateKbps == other.bitrateKbps;
}

juce::String Preset::toJson() const
{
    auto* object = new juce::DynamicObject();
    object->setProperty ("format", formatName);
    object->setProperty ("version", formatVersion);
    object->setProperty ("name", name);
    object->setProperty ("key", key);
    object->setProperty ("mode", local ? "local" : "internet");
    object->setProperty ("relay", server);
    object->setProperty ("password", password);
    object->setProperty ("localPort", localPort);
    object->setProperty ("network", localAddress);
    object->setProperty ("linkAddress", linkAddress);
    object->setProperty ("bitrateKbps", bitrateKbps);
    return juce::JSON::toString (juce::var (object));
}

std::optional<Preset> Preset::fromJson (const juce::String& json)
{
    const auto parsed = juce::JSON::parse (json);
    if (! parsed.isObject() || parsed["format"].toString() != formatName || (int) parsed["version"] > formatVersion)
        return std::nullopt;

    Preset preset;
    preset.name = parsed["name"].toString().trim();
    preset.key = parsed["key"].toString();
    if (preset.name.isEmpty() || ! isValidPublishKey (preset.key))
        return std::nullopt;
    preset.local = parsed["mode"].toString() != "internet";
    preset.server = parsed["relay"].toString();
    preset.password = parsed["password"].toString();
    preset.localPort = juce::jlimit (1024, 65535, parsed.hasProperty ("localPort") ? (int) parsed["localPort"] : 47800);
    preset.localAddress = parsed["network"].toString();
    preset.linkAddress = parsed["linkAddress"].toString();
    preset.bitrateKbps = parsed.hasProperty ("bitrateKbps") ? (int) parsed["bitrateKbps"] : 128;
    return preset;
}

juce::File PresetStore::defaultFolder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    base = base.getChildFile ("Application Support");
#endif
    return base.getChildFile ("CYLVESTER").getChildFile ("AudioTrackCast").getChildFile ("Presets");
}

PresetStore::PresetStore (juce::File presetFolder) : folder (std::move (presetFolder)) {}

juce::File PresetStore::fileFor (const juce::String& name) const
{
    return folder.getChildFile (juce::File::createLegalFileName (name.trim()) + Preset::fileExtension);
}

std::optional<Preset> PresetStore::readFile (const juce::File& file)
{
    if (! file.existsAsFile() || file.getSize() > 64 * 1024)
        return std::nullopt;
    return Preset::fromJson (file.loadFileAsString());
}

bool PresetStore::writeFile (const Preset& preset, const juce::File& file)
{
    if (! file.getParentDirectory().createDirectory())
        return false;
    // Write to a temporary file first, so a crash never leaves half a preset.
    juce::TemporaryFile temp (file);
    if (! temp.getFile().replaceWithText (preset.toJson()))
        return false;
    return temp.overwriteTargetFileWithTemporary();
}

std::vector<Preset> PresetStore::list() const
{
    std::vector<Preset> presets;
    for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + Preset::fileExtension))
        if (auto preset = readFile (file))
            presets.push_back (*preset);
    std::sort (presets.begin(), presets.end(), [] (const Preset& a, const Preset& b) {
        return a.name.compareNatural (b.name) < 0;
    });
    return presets;
}

std::optional<Preset> PresetStore::find (const juce::String& name) const
{
    for (auto& preset : list())
        if (preset.name.equalsIgnoreCase (name.trim()))
            return preset;
    return std::nullopt;
}

std::optional<Preset> PresetStore::findByKey (const juce::String& key) const
{
    for (auto& preset : list())
        if (preset.key == key)
            return preset;
    return std::nullopt;
}

bool PresetStore::save (const Preset& preset)
{
    if (preset.name.trim().isEmpty() || ! isValidPublishKey (preset.key))
        return false;
    // Replace a preset of the same name even if its file name differs.
    for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + Preset::fileExtension))
        if (const auto onDisk = readFile (file); onDisk && onDisk->name.equalsIgnoreCase (preset.name.trim()) && file != fileFor (preset.name))
            file.deleteFile();
    return writeFile (preset, fileFor (preset.name));
}

bool PresetStore::remove (const juce::String& name)
{
    bool removed = false;
    for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + Preset::fileExtension))
        if (const auto preset = readFile (file); preset && preset->name.equalsIgnoreCase (name.trim()))
            removed = (file.moveToTrash() || file.deleteFile()) || removed;
    return removed;
}
} // namespace audiotrackcast
