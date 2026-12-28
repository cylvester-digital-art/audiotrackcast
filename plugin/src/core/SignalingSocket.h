// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>
#include <string>

namespace audiotrackcast
{
// Text WebSocket to the relay, for signaling only (no audio).
//
// Implementations: SignalingSocketRtc.cpp (libdatachannel, macOS/Linux) and
// SignalingSocketWinHttp.cpp (Windows' WinHTTP, which verifies the relay's
// certificate against the Windows certificate store).
//
// Callbacks run on an internal thread. After close() returns, no callback
// runs any more and that thread is done, so close() must not be called from
// inside a callback, nor while holding a lock that a callback takes.
class SignalingSocket
{
public:
    struct Callbacks
    {
        std::function<void()> onOpen;
        std::function<void (const std::string& text)> onMessage;
        std::function<void (const std::string& error)> onError;
        std::function<void()> onClosed;
    };

    static std::shared_ptr<SignalingSocket> create (Callbacks callbacks);

    virtual ~SignalingSocket() = default;

    // Starts connecting to ws:// or wss:// url. Failures arrive as onError + onClosed.
    virtual void open (const std::string& url) = 0;
    virtual bool send (const std::string& text) = 0;
    virtual void close() = 0;
};
} // namespace audiotrackcast
