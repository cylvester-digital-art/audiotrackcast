// SPDX-License-Identifier: AGPL-3.0-or-later
#include "RelayLink.h"

#include "JsonUtil.h"
#include "SignalingSocket.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace audiotrackcast
{
namespace
{
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using State = Broadcaster::State;

// Used when the relay does not send its own list.
juce::var defaultIceServers()
{
    return juce::JSON::parse (R"([{"urls":"stun:stun.cloudflare.com:3478"}])");
}
} // namespace

struct RelayLink::Impl : std::enable_shared_from_this<Impl>
{
    explicit Impl (std::shared_ptr<PeerHub> h) : hub (std::move (h)) {}

    const std::shared_ptr<PeerHub> hub;

    // Everything below is guarded by `mutex`. Never call into the socket or
    // the hub while holding it: their callbacks lock it too.
    mutable std::mutex mutex;
    std::condition_variable wake;
    bool quit = false;

    bool wanted = false;
    std::string url;
    int bitrate = 128000;

    std::shared_ptr<SignalingSocket> socket;
    juce::var iceServers;
    uint64_t generation = 0; // bumped per connection; callbacks from older ones are ignored
    uint64_t hubEpoch = 0;   // the hub epoch of the current connection

    State state = State::Off;
    juce::String message;
    int failures = 0;
    Clock::time_point nextAttempt {};
    Clock::time_point lastPing {};

    std::thread supervisor;

    // Takes the socket out of the shared state so it can be closed (and the
    // hub reset) after unlocking.
    std::shared_ptr<SignalingSocket> detachLocked()
    {
        auto detached = std::move (socket);
        socket.reset();
        ++generation;
        return detached;
    }

    void closeDetached (const std::shared_ptr<SignalingSocket>& detached)
    {
        hub->reset();
        if (detached != nullptr)
            detached->close();
    }

    void scheduleRetryLocked()
    {
        ++failures;
        const auto delay = std::min (10000, 1000 << std::min (failures - 1, 4));
        nextAttempt = Clock::now() + std::chrono::milliseconds (delay);
    }

    void run()
    {
        std::unique_lock lock (mutex);
        while (! quit)
        {
            wake.wait_for (lock, 250ms);
            if (quit)
                break;

            const auto now = Clock::now();
            if (wanted && socket == nullptr && state == State::Connecting && now >= nextAttempt)
            {
                connect (lock);
            }
            else if (socket != nullptr && now - lastPing > 25s)
            {
                lastPing = now;
                auto current = socket;
                lock.unlock();
                current->send (R"({"type":"ping"})");
                lock.lock();
            }
        }
    }

    void connect (std::unique_lock<std::mutex>& lock)
    {
        const auto gen = ++generation;
        const std::weak_ptr<Impl> weak = weak_from_this();

        SignalingSocket::Callbacks callbacks;
        callbacks.onOpen = [weak, gen] {
            if (auto self = weak.lock())
                self->onSocketOpen (gen);
        };
        callbacks.onMessage = [weak, gen] (const std::string& text) {
            if (auto self = weak.lock())
                self->onSocketMessage (gen, text);
        };
        callbacks.onError = [weak, gen] (const std::string& error) {
            if (auto self = weak.lock())
                self->onSocketError (gen, error);
        };
        callbacks.onClosed = [weak, gen] {
            if (auto self = weak.lock())
                self->onSocketClosed (gen);
        };
        auto ws = SignalingSocket::create (std::move (callbacks));

        socket = ws;
        lastPing = Clock::now();
        const auto target = url;

        lock.unlock();
        bool opened = true;
        try
        {
            ws->open (target);
        }
        catch (const std::exception& e)
        {
            opened = false;
            const std::scoped_lock relock (mutex);
            message = e.what();
        }
        lock.lock();

        if (! opened && gen == generation)
        {
            socket.reset();
            scheduleRetryLocked();
        }
    }

    // --- Signaling ---------------------------------------------------------

    void onSocketOpen (uint64_t gen)
    {
        const std::scoped_lock lock (mutex);
        if (gen != generation)
            return;
        failures = 0;
        message.clear();
    }

    void onSocketError (uint64_t gen, const std::string& error)
    {
        const std::scoped_lock lock (mutex);
        if (gen == generation)
            message = json::fromUtf8 (error);
    }

    void onSocketClosed (uint64_t gen)
    {
        std::shared_ptr<SignalingSocket> detached;
        {
            const std::scoped_lock lock (mutex);
            if (gen != generation)
                return;
            detached = detachLocked();
            if (wanted && state != State::Replaced && state != State::Rejected)
            {
                state = State::Connecting;
                scheduleRetryLocked();
            }
        }
        closeDetached (detached);
        wake.notify_all();
    }

    void onSocketMessage (uint64_t gen, const std::string& text)
    {
        const auto msg = json::parse (text);
        const auto type = msg["type"].toString();

        if (type == "welcome")
        {
            // A fresh relay session: start a new hub epoch for its listeners.
            const auto epoch = hub->reset();
            {
                const std::scoped_lock lock (mutex);
                if (gen != generation)
                    return;
                hubEpoch = epoch;
                const auto servers = msg["iceServers"];
                iceServers = servers.isArray() && servers.size() > 0 ? servers : defaultIceServers();
                state = State::Online;
                message.clear();
            }
            if (auto* array = msg["listeners"].getArray())
                for (const auto& id : *array)
                    addListener (gen, id.toString().toStdString());
        }
        else if (type == "listener-joined")
        {
            addListener (gen, msg["id"].toString().toStdString());
        }
        else if (type == "listener-left")
        {
            if (isCurrent (gen))
                hub->removePeer (msg["id"].toString().toStdString());
        }
        else if (type == "signal")
        {
            if (isCurrent (gen))
                hub->applySignal (msg["from"].toString().toStdString(), msg["data"]);
        }
        else if (type == "replaced")
        {
            const std::scoped_lock lock (mutex);
            if (gen == generation)
            {
                state = State::Replaced;
                message = "Another plugin instance is now using this link";
            }
        }
        else if (type == "error")
        {
            const auto code = msg["code"].toString();
            const std::scoped_lock lock (mutex);
            if (gen != generation)
                return;
            message = msg["message"].toString();
            if (code == "auth" || code == "invalid-key" || code == "plugin-outdated" || code == "relay-outdated")
                state = State::Rejected;
        }
    }

    bool isCurrent (uint64_t gen) const
    {
        const std::scoped_lock lock (mutex);
        return gen == generation;
    }

    void addListener (uint64_t gen, const std::string& id)
    {
        uint64_t epoch = 0;
        juce::var servers;
        int currentBitrate = 0;
        {
            const std::scoped_lock lock (mutex);
            if (gen != generation || socket == nullptr)
                return;
            epoch = hubEpoch;
            servers = iceServers;
            currentBitrate = bitrate;
        }

        const std::weak_ptr<Impl> weak = weak_from_this();
        hub->addPeer (epoch, id, servers, currentBitrate, [weak, gen] (const std::string& to, const juce::var& data) {
            if (auto self = weak.lock())
                self->sendSignal (gen, to, data);
        });
    }

    void sendSignal (uint64_t gen, const std::string& to, const juce::var& data)
    {
        std::shared_ptr<SignalingSocket> ws;
        {
            const std::scoped_lock lock (mutex);
            if (gen != generation)
                return;
            ws = socket;
        }
        if (ws != nullptr)
            ws->send (json::toString (json::object ({ { "type", "signal" }, { "to", juce::String (to) }, { "data", data } })));
    }
};

RelayLink::RelayLink (std::shared_ptr<PeerHub> hub)
{
    impl = std::make_shared<Impl> (std::move (hub));
    impl->supervisor = std::thread ([raw = impl.get()] { raw->run(); });
}

RelayLink::~RelayLink()
{
    std::shared_ptr<SignalingSocket> detached;
    {
        const std::scoped_lock lock (impl->mutex);
        impl->quit = true;
        impl->wanted = false;
        detached = impl->detachLocked();
    }
    impl->wake.notify_all();
    impl->supervisor.join();
    impl->closeDetached (detached);
}

void RelayLink::start (const juce::String& publishSocketUrl, int bitrate)
{
    std::shared_ptr<SignalingSocket> detached;
    {
        const std::scoped_lock lock (impl->mutex);
        impl->bitrate = bitrate;
        const auto newUrl = publishSocketUrl.toStdString();
        const bool needsRestart = ! impl->wanted || newUrl != impl->url
                               || impl->state == State::Replaced || impl->state == State::Rejected;
        if (! needsRestart)
            return;

        detached = impl->detachLocked();
        impl->wanted = ! newUrl.empty();
        impl->url = newUrl;
        impl->state = impl->wanted ? State::Connecting : State::Off;
        impl->message.clear();
        impl->failures = 0;
        impl->nextAttempt = Clock::now();
    }
    impl->closeDetached (detached);
    impl->wake.notify_all();
}

void RelayLink::stop()
{
    std::shared_ptr<SignalingSocket> detached;
    {
        const std::scoped_lock lock (impl->mutex);
        if (! impl->wanted && impl->socket == nullptr)
            return;
        detached = impl->detachLocked();
        impl->wanted = false;
        impl->url.clear();
        impl->state = State::Off;
        impl->message.clear();
    }
    impl->closeDetached (detached);
}

Broadcaster::State RelayLink::getState (juce::String& message) const
{
    const std::scoped_lock lock (impl->mutex);
    message = impl->message;
    return impl->state;
}
} // namespace audiotrackcast
