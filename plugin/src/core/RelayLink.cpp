// SPDX-License-Identifier: AGPL-3.0-or-later
#include "RelayLink.h"

#include "JsonUtil.h"
#include "SignalingSocket.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace audiotrackcast
{
namespace
{
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using State = Broadcaster::State;

// The relay answers pings. If nothing arrives for this long, the connection
// is dead even if the system has not noticed (e.g. after a Wi-Fi change).
constexpr auto pingInterval = 10s;
constexpr auto silenceLimit = 25s;
constexpr auto unconnectedTimeout = std::chrono::seconds (30);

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
    std::vector<std::shared_ptr<SignalingSocket>> retired; // to be closed by the supervisor
    juce::var iceServers;
    uint64_t generation = 0; // bumped per connection; callbacks from older ones are ignored
    uint64_t hubEpoch = 0;   // the hub epoch since the last start()

    State state = State::Off;
    juce::String message;
    int failures = 0;
    Clock::time_point nextAttempt {};
    Clock::time_point lastPing {};
    Clock::time_point lastHeard {};

    std::thread supervisor;

    // Ends the current connection. The supervisor closes the socket, since
    // that may wait for a callback.
    void retireSocketLocked()
    {
        if (socket != nullptr)
            retired.push_back (std::exchange (socket, nullptr));
        ++generation;
    }

    // The connection was lost. Phones that are already connected do not need
    // it (audio goes to them directly), so they are left alone.
    void connectionLostLocked()
    {
        retireSocketLocked();
        if (wanted && state != State::Replaced && state != State::Rejected)
        {
            state = State::Connecting;
            scheduleRetryLocked();
        }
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
            closeRetired (lock);
            if (quit)
                break;

            const auto now = Clock::now();
            if (wanted && socket == nullptr && state == State::Connecting && now >= nextAttempt)
            {
                connect (lock);
            }
            else if (socket != nullptr && now - lastHeard > silenceLimit)
            {
                connectionLostLocked();
                message = "The relay does not answer";
            }
            else if (socket != nullptr && now - lastPing > pingInterval)
            {
                lastPing = now;
                const auto current = socket;
                lock.unlock();
                current->send (R"({"type":"ping"})");
                hub->removeUnconnected (unconnectedTimeout);
                lock.lock();
            }
        }
        closeRetired (lock);
    }

    void closeRetired (std::unique_lock<std::mutex>& lock)
    {
        while (! retired.empty())
        {
            const auto closing = std::exchange (retired, {});
            lock.unlock();
            for (const auto& old : closing)
                old->close();
            lock.lock();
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
        lastPing = lastHeard = Clock::now();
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
            connectionLostLocked();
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
        {
            const std::scoped_lock lock (mutex);
            if (gen != generation)
                return;
            connectionLostLocked();
        }
        wake.notify_all();
    }

    void onSocketMessage (uint64_t gen, const std::string& text)
    {
        const auto msg = json::parse (text);
        const auto type = msg["type"].toString();
        {
            const std::scoped_lock lock (mutex);
            if (gen != generation)
                return;
            lastHeard = Clock::now();
        }

        if (type == "welcome")
        {
            {
                const std::scoped_lock lock (mutex);
                if (gen != generation)
                    return;
                const auto servers = msg["iceServers"];
                iceServers = servers.isArray() && servers.size() > 0 ? servers : defaultIceServers();
                state = State::Online;
                message.clear();
            }
            // After a reconnect this includes phones that are still playing.
            // The listener page ignores the new offer then; phones that did
            // lose their connection take it.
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
            {
                const std::scoped_lock lock (mutex);
                if (gen != generation)
                    return;
                state = State::Replaced;
                message = "Another plugin instance is now using this link";
            }
            hub->reset(); // its listeners belong to the other instance now
        }
        else if (type == "error")
        {
            const auto code = msg["code"].toString();
            const bool rejected = code == "auth" || code == "invalid-key" || code == "plugin-outdated" || code == "relay-outdated";
            {
                const std::scoped_lock lock (mutex);
                if (gen != generation)
                    return;
                message = msg["message"].toString();
                if (rejected)
                    state = State::Rejected;
            }
            if (rejected)
                hub->reset();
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
    {
        const std::scoped_lock lock (impl->mutex);
        impl->quit = true;
        impl->wanted = false;
        impl->retireSocketLocked();
    }
    impl->wake.notify_all();
    impl->supervisor.join(); // closes the socket
    impl->hub->reset();
}

void RelayLink::start (const juce::String& publishSocketUrl, int bitrate)
{
    const auto newUrl = publishSocketUrl.toStdString();
    {
        const std::scoped_lock lock (impl->mutex);
        impl->bitrate = bitrate;
        const bool needsRestart = ! impl->wanted || newUrl != impl->url
                               || impl->state == State::Replaced || impl->state == State::Rejected;
        if (! needsRestart)
            return;
        impl->retireSocketLocked();
        impl->wanted = false; // the supervisor waits until everything is set below
    }

    // Phones of the previous link or relay go; later callbacks from there
    // carry an older epoch and are refused.
    const auto epoch = impl->hub->reset();
    {
        const std::scoped_lock lock (impl->mutex);
        impl->hubEpoch = epoch;
        impl->wanted = ! newUrl.empty();
        impl->url = newUrl;
        impl->state = impl->wanted ? State::Connecting : State::Off;
        impl->message.clear();
        impl->failures = 0;
        impl->nextAttempt = Clock::now();
    }
    impl->wake.notify_all();
}

void RelayLink::stop()
{
    {
        const std::scoped_lock lock (impl->mutex);
        if (! impl->wanted && impl->socket == nullptr)
            return;
        impl->retireSocketLocked();
        impl->wanted = false;
        impl->url.clear();
        impl->state = State::Off;
        impl->message.clear();
    }
    impl->hub->reset();
    impl->wake.notify_all();
}

Broadcaster::State RelayLink::getState (juce::String& message) const
{
    const std::scoped_lock lock (impl->mutex);
    message = impl->message;
    return impl->state;
}
} // namespace audiotrackcast
