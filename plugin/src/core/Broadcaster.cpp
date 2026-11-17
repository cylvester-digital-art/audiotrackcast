// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Broadcaster.h"

#include "LocalServer.h"
#include "PeerHub.h"
#include "RelayLink.h"

#include <mutex>

namespace audiotrackcast
{
struct Broadcaster::Impl
{
    // Declaration order matters: the publisher and relay link use the hub and
    // are destroyed before it.
    std::shared_ptr<PeerHub> hub = std::make_shared<PeerHub>();
    RelayLink relay { hub };

    mutable std::mutex mutex; // guards the local publisher
    std::unique_ptr<LocalPublisher> local;
    std::string localId;
    int localPort = 0;

    std::unique_ptr<LocalPublisher> takeLocal()
    {
        const std::scoped_lock lock (mutex);
        localId.clear();
        localPort = 0;
        return std::move (local);
    }
};

Broadcaster::Broadcaster() : impl (std::make_unique<Impl>()) {}

Broadcaster::~Broadcaster()
{
    stop();
}

void Broadcaster::startRelay (const juce::String& publishSocketUrl, int bitrate)
{
    impl->takeLocal().reset();
    impl->relay.start (publishSocketUrl, bitrate);
}

void Broadcaster::startLocal (const juce::String& listenId, int port, bool live, int bitrate)
{
    impl->relay.stop();

    const auto id = listenId.toStdString();
    std::unique_ptr<LocalPublisher> previous;
    const std::scoped_lock lock (impl->mutex);
    if (impl->local == nullptr || impl->localId != id || impl->localPort != port || impl->local->replaced())
    {
        // Close the old publisher first, so a port change can reuse its port.
        previous = std::move (impl->local);
        previous.reset();
        impl->local = std::make_unique<LocalPublisher> (impl->hub, id, port);
        impl->localId = id;
        impl->localPort = port;
    }
    impl->local->setBitrate (bitrate);
    impl->local->setLive (live);
}

void Broadcaster::stop()
{
    impl->takeLocal().reset();
    impl->relay.stop();
}

void Broadcaster::sendAudio (const uint8_t* data, size_t size, double timestampSeconds)
{
    impl->hub->sendAudio (data, size, timestampSeconds);
}

Broadcaster::Status Broadcaster::getStatus() const
{
    Status status;
    {
        const std::scoped_lock lock (impl->mutex);
        if (impl->local != nullptr)
        {
            status.localPort = impl->local->port();
            if (impl->local->replaced())
            {
                status.state = State::Replaced;
                status.message = "Another plugin instance is now using this link";
            }
            else if (status.localPort == 0)
            {
                status.state = State::Rejected;
                status.message = impl->local->error();
            }
            else
            {
                status.state = State::Online;
            }
        }
    }
    if (status.localPort == 0 && status.state == State::Off)
        status.state = impl->relay.getState (status.message);

    status.listenersConnected = impl->hub->connectedCount();
    status.listenersJoined = impl->hub->peerCount();
    return status;
}
} // namespace audiotrackcast
