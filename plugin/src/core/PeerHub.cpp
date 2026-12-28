// SPDX-License-Identifier: AGPL-3.0-or-later
#include "PeerHub.h"

#include "JsonUtil.h"

#include <rtc/rtc.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <map>
#include <mutex>
#include <random>
#include <utility>

namespace audiotrackcast
{
namespace
{
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr int opusPayloadType = 111;

// libdatachannel keeps a global thread pool. Start it with the first hub and
// stop it with the last, so no threads outlive the plugin binary.
std::mutex libraryMutex;
int libraryUsers = 0;

void retainLibrary()
{
    const std::scoped_lock lock (libraryMutex);
    if (libraryUsers++ == 0)
        rtc::Preload();
}

void releaseLibrary()
{
    const std::scoped_lock lock (libraryMutex);
    if (--libraryUsers == 0)
        rtc::Cleanup().wait_for (3s);
}

uint32_t randomSsrc()
{
    std::random_device device;
    return device() | 1u;
}

std::vector<rtc::IceServer> parseIceServers (const juce::var& list)
{
    std::vector<rtc::IceServer> servers;
    if (auto* array = list.getArray())
    {
        for (const auto& entry : *array)
        {
            juce::StringArray urls;
            const auto value = entry["urls"];
            if (auto* urlArray = value.getArray())
                for (const auto& url : *urlArray)
                    urls.add (url.toString());
            else
                urls.add (value.toString());

            for (const auto& url : urls)
            {
                try
                {
                    rtc::IceServer server (url.toStdString());
                    if (entry.hasProperty ("username"))
                    {
                        server.username = entry["username"].toString().toStdString();
                        server.password = entry["credential"].toString().toStdString();
                    }
                    servers.push_back (server);
                }
                catch (const std::exception&)
                {
                    // Skip URLs libdatachannel cannot use.
                }
            }
        }
    }
    return servers;
}

struct Peer
{
    std::string id;
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::Track> track;
    std::atomic<bool> open { false };
    Clock::time_point created = Clock::now();

    // The listener's older connection, still playing until this one is open.
    // Guarded by the hub's mutex.
    std::shared_ptr<Peer> previous;
};

// The connection that carries a listener's audio, or nullptr while connecting.
const Peer* playingPeer (const std::shared_ptr<Peer>& peer)
{
    if (peer->open)
        return peer.get();
    return peer->previous != nullptr && peer->previous->open ? peer->previous.get() : nullptr;
}

void closePeer (const std::shared_ptr<Peer>& peer)
{
    if (peer == nullptr || peer->pc == nullptr)
        return;
    peer->open = false;
    try
    {
        peer->pc->resetCallbacks();
        peer->pc->close();
    }
    catch (const std::exception&)
    {
    }
}
} // namespace

struct PeerHub::Impl : std::enable_shared_from_this<Impl>
{
    // Guards everything below. Never call into libdatachannel while holding
    // it: its callbacks lock it too.
    mutable std::mutex mutex;
    std::map<std::string, std::shared_ptr<Peer>> peers;
    uint64_t epoch = 1;

    std::vector<std::shared_ptr<rtc::Track>> sendList; // only touched by sendAudio's caller

    // Creates the peer connection with one send-only Opus track. Signaling
    // callbacks are set by the caller before the offer is created.
    std::shared_ptr<Peer> makePeer (const std::string& id, const rtc::Configuration& config, int bitrate)
    {
        auto peer = std::make_shared<Peer>();
        peer->id = id;
        peer->pc = std::make_shared<rtc::PeerConnection> (config);

        const std::weak_ptr<Impl> weak = weak_from_this();
        const std::weak_ptr<Peer> weakPeer = peer;
        peer->pc->onStateChange ([weak, weakPeer] (rtc::PeerConnection::State newState) {
            using S = rtc::PeerConnection::State;
            if (newState == S::Failed || newState == S::Closed)
                if (auto self = weak.lock())
                    if (auto p = weakPeer.lock())
                        self->remove (p);
        });

        rtc::Description::Audio media ("audio", rtc::Description::Direction::SendOnly);
        media.addOpusCodec (opusPayloadType,
                            "minptime=10;maxaveragebitrate=" + std::to_string (bitrate)
                                + ";stereo=1;sprop-stereo=1;useinbandfec=1");
        const auto ssrc = randomSsrc();
        media.addSSRC (ssrc, std::string ("audiotrackcast"), std::string ("audiotrackcast"), std::string ("audiotrackcast-audio"));
        peer->track = peer->pc->addTrack (media);

        auto rtpConfig = std::make_shared<rtc::RtpPacketizationConfig> (ssrc, "audiotrackcast", opusPayloadType,
                                                                         rtc::OpusRtpPacketizer::DefaultClockRate);
        auto packetizer = std::make_shared<rtc::OpusRtpPacketizer> (rtpConfig);
        packetizer->addToChain (std::make_shared<rtc::RtcpSrReporter> (rtpConfig));
        packetizer->addToChain (std::make_shared<rtc::RtcpNackResponder>());
        peer->track->setMediaHandler (packetizer);

        peer->track->onOpen ([weak, weakPeer] {
            if (auto self = weak.lock())
                if (auto p = weakPeer.lock())
                    self->opened (p);
        });
        peer->track->onClosed ([weakPeer] {
            if (auto p = weakPeer.lock())
                p->open = false;
        });
        return peer;
    }

    // Stores the peer under its id unless the epoch is stale. A connection it
    // replaces keeps playing until the new one is open. Returns false (and
    // closes the peer) if refused.
    bool insert (uint64_t peerEpoch, const std::shared_ptr<Peer>& peer)
    {
        std::vector<std::shared_ptr<Peer>> closing;
        bool accepted = false;
        {
            const std::scoped_lock lock (mutex);
            if (peerEpoch == epoch)
            {
                auto& slot = peers[peer->id];
                if (slot != nullptr)
                {
                    auto older = std::exchange (slot->previous, nullptr);
                    auto playing = slot->open ? slot : older;
                    closing.push_back (slot->open ? older : slot);
                    if (playing != nullptr && playing->open)
                        peer->previous = playing;
                    else
                        closing.push_back (playing);
                }
                slot = peer;
                accepted = true;
            }
        }
        for (const auto& old : closing)
            closePeer (old);
        if (! accepted)
            closePeer (peer);
        return accepted;
    }

    // The peer's track is open: it takes over from the older connection.
    void opened (const std::shared_ptr<Peer>& peer)
    {
        std::shared_ptr<Peer> replaced;
        {
            const std::scoped_lock lock (mutex);
            peer->open = true;
            replaced = std::exchange (peer->previous, nullptr);
        }
        closePeer (replaced);
    }

    // Removes one connection. If the listener has an older one that is still
    // playing, that one stays.
    void remove (const std::shared_ptr<Peer>& peer)
    {
        {
            const std::scoped_lock lock (mutex);
            const auto it = peers.find (peer->id);
            if (it == peers.end())
                return;
            if (it->second == peer)
            {
                if (auto older = std::exchange (peer->previous, nullptr); older != nullptr && older->open)
                    it->second = older;
                else
                    peers.erase (it);
            }
            else if (it->second->previous == peer)
            {
                it->second->previous = nullptr;
            }
            else
            {
                return;
            }
        }
        closePeer (peer);
    }

    // Removes a listener with all connections.
    void removeListener (const std::string& id)
    {
        std::shared_ptr<Peer> peer, older;
        {
            const std::scoped_lock lock (mutex);
            const auto it = peers.find (id);
            if (it == peers.end())
                return;
            peer = it->second;
            older = std::exchange (peer->previous, nullptr);
            peers.erase (it);
        }
        closePeer (peer);
        closePeer (older);
    }

    std::shared_ptr<Peer> find (const std::string& id) const
    {
        const std::scoped_lock lock (mutex);
        const auto it = peers.find (id);
        return it != peers.end() ? it->second : nullptr;
    }
};

PeerHub::PeerHub()
{
    retainLibrary();
    impl = std::make_shared<Impl>();
}

PeerHub::~PeerHub()
{
    reset();
    impl.reset();
    releaseLibrary();
}

uint64_t PeerHub::reset()
{
    std::vector<std::shared_ptr<Peer>> closing;
    uint64_t newEpoch = 0;
    {
        const std::scoped_lock lock (impl->mutex);
        for (auto& [id, peer] : impl->peers)
        {
            closing.push_back (peer);
            closing.push_back (std::exchange (peer->previous, nullptr));
        }
        impl->peers.clear();
        newEpoch = ++impl->epoch;
    }
    for (auto& peer : closing)
        closePeer (peer);
    return newEpoch;
}

void PeerHub::addPeer (uint64_t epoch, const std::string& id, const juce::var& iceServers, int bitrate, SignalFn signal)
{
    if (id.empty())
        return;

    rtc::Configuration config;
    config.iceServers = parseIceServers (iceServers);

    std::shared_ptr<Peer> peer;
    try
    {
        peer = impl->makePeer (id, config, bitrate);
        peer->pc->onLocalDescription ([signal, id] (rtc::Description description) {
            signal (id, json::object ({ { "description", json::object ({ { "type", juce::String (description.typeString()) },
                                                                         { "sdp", json::fromUtf8 (std::string (description)) } }) } }));
        });
        peer->pc->onLocalCandidate ([signal, id] (rtc::Candidate candidate) {
            signal (id, json::object ({ { "candidate", json::object ({ { "candidate", json::fromUtf8 (candidate.candidate()) },
                                                                       { "mid", json::fromUtf8 (candidate.mid()) } }) } }));
        });
    }
    catch ([[maybe_unused]] const std::exception& e) // only logged in debug builds
    {
        DBG ("AudioTrackCast: could not create peer: " << e.what());
        closePeer (peer);
        return;
    }

    if (! impl->insert (epoch, peer))
        return;

    try
    {
        peer->pc->setLocalDescription(); // creates the offer → onLocalDescription
    }
    catch ([[maybe_unused]] const std::exception& e) // only logged in debug builds
    {
        DBG ("AudioTrackCast: could not create offer: " << e.what());
        impl->remove (peer);
    }
}

std::string PeerHub::addPeerWithOffer (uint64_t epoch, const std::string& id, int bitrate, std::chrono::milliseconds timeout)
{
    if (id.empty())
        return {};

    // No STUN or TURN: on a local network the host candidates are all that
    // is needed, and gathering finishes within milliseconds, even offline.
    const rtc::Configuration config;

    auto gathered = std::make_shared<std::promise<void>>();
    auto done = std::make_shared<std::atomic<bool>> (false);
    auto future = gathered->get_future();

    std::shared_ptr<Peer> peer;
    try
    {
        peer = impl->makePeer (id, config, bitrate);
        peer->pc->onGatheringStateChange ([gathered, done] (rtc::PeerConnection::GatheringState state) {
            if (state == rtc::PeerConnection::GatheringState::Complete && ! done->exchange (true))
                gathered->set_value();
        });
    }
    catch ([[maybe_unused]] const std::exception& e) // only logged in debug builds
    {
        DBG ("AudioTrackCast: could not create peer: " << e.what());
        closePeer (peer);
        return {};
    }

    if (! impl->insert (epoch, peer))
        return {};

    try
    {
        peer->pc->setLocalDescription();
        future.wait_for (timeout); // on timeout, send what has been gathered so far

        if (const auto description = peer->pc->localDescription())
            return std::string (*description);
    }
    catch ([[maybe_unused]] const std::exception& e) // only logged in debug builds
    {
        DBG ("AudioTrackCast: could not create offer: " << e.what());
    }
    impl->remove (peer);
    return {};
}

void PeerHub::applySignal (const std::string& id, const juce::var& data)
{
    const auto peer = impl->find (id);
    if (peer == nullptr)
        return;

    try
    {
        if (const auto description = data["description"]; description.isObject())
        {
            peer->pc->setRemoteDescription (rtc::Description (description["sdp"].toString().toStdString(),
                                                              description["type"].toString().toStdString()));
        }
        else if (const auto candidate = data["candidate"]; candidate.isObject())
        {
            const auto text = candidate["candidate"].toString().toStdString();
            if (! text.empty())
                peer->pc->addRemoteCandidate (rtc::Candidate (text, candidate["mid"].toString().toStdString()));
        }
    }
    catch ([[maybe_unused]] const std::exception& e) // only logged in debug builds
    {
        DBG ("AudioTrackCast: bad signal from listener: " << e.what());
    }
}

bool PeerHub::applyAnswer (const std::string& id, const std::string& sdp)
{
    const auto peer = impl->find (id);
    if (peer == nullptr)
        return false;

    try
    {
        peer->pc->setRemoteDescription (rtc::Description (sdp, "answer"));
        return true;
    }
    catch ([[maybe_unused]] const std::exception& e) // only logged in debug builds
    {
        DBG ("AudioTrackCast: bad answer from listener: " << e.what());
        impl->remove (peer);
        return false;
    }
}

void PeerHub::removePeer (const std::string& id)
{
    impl->removeListener (id);
}

void PeerHub::removeUnconnected (std::chrono::seconds maxAge)
{
    std::vector<std::shared_ptr<Peer>> stale;
    {
        const std::scoped_lock lock (impl->mutex);
        const auto cutoff = Clock::now() - maxAge;
        for (const auto& [id, peer] : impl->peers)
            if (! peer->open && peer->created < cutoff)
                stale.push_back (peer);
    }
    for (const auto& peer : stale)
        impl->remove (peer);
}

void PeerHub::sendAudio (const uint8_t* data, size_t size, double timestampSeconds)
{
    auto& targets = impl->sendList;
    targets.clear();
    {
        const std::scoped_lock lock (impl->mutex);
        for (const auto& [id, peer] : impl->peers)
            if (const auto* playing = playingPeer (peer))
                targets.push_back (playing->track);
    }

    const rtc::FrameInfo info { std::chrono::duration<double> { timestampSeconds } };
    for (const auto& track : targets)
    {
        try
        {
            track->sendFrame (reinterpret_cast<const rtc::byte*> (data), size, info);
        }
        catch (const std::exception&)
        {
            // Track closed meanwhile; its state callback removes it.
        }
    }
    targets.clear();
}

int PeerHub::connectedCount() const
{
    const std::scoped_lock lock (impl->mutex);
    int count = 0;
    for (const auto& [id, peer] : impl->peers)
        if (playingPeer (peer) != nullptr)
            ++count;
    return count;
}

int PeerHub::peerCount() const
{
    const std::scoped_lock lock (impl->mutex);
    return (int) impl->peers.size();
}
} // namespace audiotrackcast
