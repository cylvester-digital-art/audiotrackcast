// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

#include <memory>

namespace audiotrackcast
{
// Sends the encoded audio to phones over WebRTC, peer to peer, in one of two
// modes:
//
//   Internet: phones find the plugin through the relay (RelayLink).
//   Local:    phones on the same network connect to the plugin's own small
//             web server (LocalPublisher); no relay, no internet needed.
//
// Every encoded Opus packet is sent to all connected listeners (PeerHub).
//
// Thread safety: all methods may be called from any thread.
class Broadcaster
{
public:
    enum class State
    {
        Off,           // not transmitting
        Connecting,    // (re)connecting to the relay
        Online,        // ready for listeners
        Replaced,      // another plugin instance publishes on this link
        Rejected,      // wrong password, invalid key, or the local port is unavailable
    };

    struct Status
    {
        State state = State::Off;
        int listenersConnected = 0; // phones receiving audio
        int listenersJoined = 0;    // phones on the page, including those still connecting
        juce::String message;       // detail for errors
        int localPort = 0;          // Local mode: the port the web server listens on
    };

    Broadcaster();
    ~Broadcaster();

    // Internet mode: connects (or reconnects) to the relay at the given
    // publish URL.
    void startRelay (const juce::String& publishSocketUrl, int bitrate);

    // Local mode: serves this stream on the local web server. While not
    // live, the listener page stays reachable and says "not live yet".
    void startLocal (const juce::String& listenId, int port, bool live, int bitrate);

    void stop();

    // Sends one Opus packet to every connected listener.
    // timestampSeconds: stream time of the packet's first sample.
    void sendAudio (const uint8_t* data, size_t size, double timestampSeconds);

    Status getStatus() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE (Broadcaster)
};
} // namespace audiotrackcast
