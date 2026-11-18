// SPDX-License-Identifier: AGPL-3.0-or-later
// Signaling WebSocket via libdatachannel (macOS, Linux).

#include "SignalingSocket.h"

#include <rtc/rtc.hpp>

#include <atomic>
#include <chrono>
#include <mutex>

namespace audiotrackcast
{
namespace
{
class RtcSignalingSocket final : public SignalingSocket,
                                 public std::enable_shared_from_this<RtcSignalingSocket>
{
public:
    explicit RtcSignalingSocket (Callbacks cb) : callbacks (std::move (cb))
    {
        rtc::WebSocket::Configuration config;
       #if defined(__APPLE__)
        // Mbed TLS cannot read the macOS keychain; use the system CA bundle.
        config.caCertificatePemFile = "/etc/ssl/cert.pem";
       #endif
        config.connectionTimeout = std::chrono::seconds (10);
        socket = std::make_shared<rtc::WebSocket> (config);
    }

    ~RtcSignalingSocket() override { close(); }

    void open (const std::string& url) override
    {
        // Callbacks hold only a weak reference, so a late callback after
        // destruction is a no-op.
        const std::weak_ptr<RtcSignalingSocket> weak = weak_from_this();
        socket->onOpen ([weak] {
            if (auto self = weak.lock())
                self->fire ([&] { if (self->callbacks.onOpen) self->callbacks.onOpen(); });
        });
        socket->onMessage ([weak] (rtc::message_variant data) {
            if (auto* text = std::get_if<std::string> (&data))
                if (auto self = weak.lock())
                    self->fire ([&] { if (self->callbacks.onMessage) self->callbacks.onMessage (*text); });
        });
        socket->onError ([weak] (std::string error) {
            if (auto self = weak.lock())
                self->fire ([&] { if (self->callbacks.onError) self->callbacks.onError (error); });
        });
        socket->onClosed ([weak] {
            if (auto self = weak.lock())
                self->fire ([&] { if (self->callbacks.onClosed) self->callbacks.onClosed(); });
        });
        socket->open (url);
    }

    bool send (const std::string& text) override
    {
        try
        {
            return socket->isOpen() && socket->send (text);
        }
        catch (const std::exception&)
        {
            return false;
        }
    }

    bool isOpen() const override { return socket->isOpen(); }

    void close() override
    {
        {
            const std::scoped_lock lock (callbackMutex);
            if (closed.exchange (true))
                return;
        }
        try
        {
            socket->resetCallbacks();
            socket->close();
        }
        catch (const std::exception&)
        {
        }
    }

private:
    template <typename Fn>
    void fire (Fn&& fn)
    {
        const std::scoped_lock lock (callbackMutex);
        if (! closed)
            fn();
    }

    Callbacks callbacks;
    std::shared_ptr<rtc::WebSocket> socket;
    std::recursive_mutex callbackMutex;
    std::atomic<bool> closed { false };
};
} // namespace

std::shared_ptr<SignalingSocket> SignalingSocket::create (Callbacks callbacks)
{
    return std::make_shared<RtcSignalingSocket> (std::move (callbacks));
}
} // namespace audiotrackcast
