// SPDX-License-Identifier: AGPL-3.0-or-later
#include "StreamKey.h"

#include <juce_cryptography/juce_cryptography.h>

#include <cstring>
#include <random>

namespace audiotrackcast
{
juce::String base64url (const void* data, size_t size)
{
    return juce::Base64::toBase64 (data, size)
        .replaceCharacter ('+', '-')
        .replaceCharacter ('/', '_')
        .trimCharactersAtEnd ("=");
}

juce::String generatePublishKey()
{
    // std::random_device draws from the OS CSPRNG on macOS and Windows.
    std::random_device device;
    uint8_t bytes[32];
    for (auto& byte : bytes)
        byte = static_cast<uint8_t> (device() & 0xff);
    return base64url (bytes, sizeof (bytes));
}

bool isValidPublishKey (const juce::String& key)
{
    return key.length() == 43
        && key.containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_");
}

juce::String listenIdForKey (const juce::String& key)
{
    const auto utf8 = key.toRawUTF8();
    const juce::SHA256 hash (utf8, std::strlen (utf8));
    const auto digest = hash.getRawData();
    return base64url (digest.getData(), 16);
}

juce::String normaliseServerUrl (const juce::String& server)
{
    auto url = server.trim().upToFirstOccurrenceOf ("#", false, false);
    if (url.isEmpty())
        return {};

    if (url.startsWithIgnoreCase ("wss://"))
        url = "https://" + url.substring (6);
    else if (url.startsWithIgnoreCase ("ws://"))
        url = "http://" + url.substring (5);
    else if (! url.startsWithIgnoreCase ("https://") && ! url.startsWithIgnoreCase ("http://"))
        url = "https://" + url;

    while (url.endsWithChar ('/'))
        url = url.dropLastCharacters (1);

    const auto host = url.fromFirstOccurrenceOf ("://", false, false);
    if (host.isEmpty() || host.containsAnyOf (" \t\r\n"))
        return {};
    return url;
}

RelaySettings parseRelayInput (const juce::String& text)
{
    RelaySettings settings;
    const auto trimmed = text.trim();
    settings.server = trimmed.upToFirstOccurrenceOf ("#", false, false).trim();
    if (trimmed.containsChar ('#'))
    {
        settings.password = juce::URL::removeEscapeChars (trimmed.fromFirstOccurrenceOf ("#", false, false));
        settings.hasPassword = settings.password.isNotEmpty();
    }
    return settings;
}

juce::String listenUrl (const juce::String& server, const juce::String& key)
{
    const auto base = normaliseServerUrl (server);
    if (base.isEmpty() || ! isValidPublishKey (key))
        return {};
    return base + "/l/" + listenIdForKey (key);
}

juce::String localListenUrl (const juce::String& address, int port, const juce::String& key)
{
    if (address.isEmpty() || port <= 0 || ! isValidPublishKey (key))
        return {};
    return "http://" + address + ":" + juce::String (port) + "/l/" + listenIdForKey (key);
}

juce::String publishSocketUrl (const juce::String& server, const juce::String& key, const juce::String& password)
{
    auto base = normaliseServerUrl (server);
    if (base.isEmpty() || ! isValidPublishKey (key))
        return {};

    base = base.startsWithIgnoreCase ("https://") ? "wss://" + base.substring (8) : "ws://" + base.substring (7);
    auto url = base + "/ws/publish?v=" + juce::String (protocolVersion) + "&key=" + key;
    if (password.isNotEmpty())
        url << "&pass=" << juce::URL::addEscapeChars (password, true);
    return url;
}
} // namespace audiotrackcast
