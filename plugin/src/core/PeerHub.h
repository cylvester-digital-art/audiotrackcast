// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

#include <chrono>
#include <functional>
#include <memory>
#include <string>

namespace audiotrackcast
{
// One WebRTC peer connection per listener, and the audio fan-out to them.
// Every Opus packet is encoded once and sent to all connected phones.
//
// Signaling is not done here. RelayLink (Internet mode) and LocalServer
// (Local mode) bring listeners in and pass their answers on.
//
// Thread safety: all methods may be called from any thread. Network callbacks
// run on libdatachannel's own threads.
class PeerHub
{
public:
    // Sends an offer or ICE candidate to one listener (Internet mode).
    using SignalFn = std::function<void (const std::string& peerId, const juce::var& data)>;

    PeerHub();
    ~PeerHub();

    // Closes all peers and returns a new epoch. Adding a peer with an older
    // epoch is refused, so late callbacks from an old relay connection or
    // local session cannot bring listeners back.
    uint64_t reset();

    // Internet mode (trickle ICE): creates a peer for `id` and sends its offer
    // and candidates through `signal`. If the listener is already connected,
    // that connection keeps playing until the new one is open, and stays if
    // the listener does not take the offer.
    // iceServers: JSON list in browser RTCIceServer format.
    void addPeer (uint64_t epoch, const std::string& id, const juce::var& iceServers, int bitrate, SignalFn signal);

    // Local mode (no trickle): creates a peer without STUN/TURN, waits until
    // its candidates are gathered and returns the complete offer SDP, or an
    // empty string on failure.
    std::string addPeerWithOffer (uint64_t epoch, const std::string& id, int bitrate, std::chrono::milliseconds timeout);

    // Internet mode: an answer or ICE candidate from the listener.
    void applySignal (const std::string& id, const juce::var& data);
    // Local mode: the listener's complete answer. False if the peer is unknown.
    bool applyAnswer (const std::string& id, const std::string& sdp);

    void removePeer (const std::string& id);
    // Removes peers that are still not connected after `maxAge`, e.g. phones
    // that left during connection setup without saying so.
    void removeUnconnected (std::chrono::seconds maxAge);

    // Sends one Opus packet to every connected listener. Called from one
    // thread only (the encoder thread).
    // timestampSeconds: stream time of the packet's first sample.
    void sendAudio (const uint8_t* data, size_t size, double timestampSeconds);

    int connectedCount() const; // phones receiving audio
    int peerCount() const;      // including phones still connecting

private:
    struct Impl;
    std::shared_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE (PeerHub)
};
} // namespace audiotrackcast
