// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

// Addressing: each plugin instance owns a random publish key (kept in the DAW
// project). The public listen id is derived from it, so only the key holder
// can publish to a link, and the relay needs no storage.
//
//   key       = base64url(32 random bytes)                 43 chars, secret
//   listen id = base64url(first 16 bytes of SHA-256(key))  22 chars, public
//
// Must match relay/src/protocol.js (listenIdForKey).
namespace audiotrackcast
{
// Signaling protocol version sent to the relay (?v=). Must stay within the
// relay's MIN_PLUGIN_PROTOCOL..PROTOCOL_VERSION (relay/src/protocol.js).
constexpr int protocolVersion = 1;

juce::String base64url (const void* data, size_t size);
juce::String generatePublishKey();
bool isValidPublishKey (const juce::String& key);
juce::String listenIdForKey (const juce::String& key);

// Accepts "host", "https://host", "wss://host/" etc. Returns "https://host"
// (or "http://..." for local development), or an empty string if unusable.
juce::String normaliseServerUrl (const juce::String& server);

// A connect code is a relay address with the password as fragment,
// "https://relay.example.workers.dev/#password", so one line can be pasted
// into the Relay field. A plain address returns an empty password.
struct RelaySettings
{
    juce::String server;
    juce::String password;
    bool hasPassword = false;
};
RelaySettings parseRelayInput (const juce::String& text);

// https://host/l/<listenId>, the URL the QR code shows.
juce::String listenUrl (const juce::String& server, const juce::String& key);

// Local mode: http://<address>:<port>/l/<listenId>, served by the plugin.
juce::String localListenUrl (const juce::String& address, int port, const juce::String& key);

// wss://host/ws/publish?key=…&pass=…&v=…, the plugin's signaling connection.
juce::String publishSocketUrl (const juce::String& server, const juce::String& key, const juce::String& password);
} // namespace audiotrackcast
