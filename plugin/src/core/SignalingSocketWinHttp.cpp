// SPDX-License-Identifier: AGPL-3.0-or-later
// Signaling WebSocket via WinHTTP (Windows). Unlike libdatachannel's client
// on Windows, WinHTTP verifies the relay's TLS certificate against the
// Windows certificate store, so the publish password cannot be intercepted.
//
// WinHTTP runs in asynchronous mode: only then may a connection be cancelled
// while an operation is pending. One worker thread starts every operation,
// waits for its result and owns all handles.

#include "SignalingSocket.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <condition_variable>
#include <deque>
#include <iterator>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
 #define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif

namespace audiotrackcast
{
namespace
{
std::wstring widen (const std::string& text)
{
    if (text.empty())
        return {};
    const int length = MultiByteToWideChar (CP_UTF8, 0, text.data(), (int) text.size(), nullptr, 0);
    std::wstring result ((size_t) length, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, text.data(), (int) text.size(), result.data(), length);
    return result;
}

std::string describe (const char* step, DWORD error)
{
    switch (error)
    {
        case ERROR_WINHTTP_SECURE_FAILURE:
        case ERROR_WINHTTP_SECURE_INVALID_CA:
        case ERROR_WINHTTP_SECURE_CERT_CN_INVALID:
        case ERROR_WINHTTP_SECURE_CERT_DATE_INVALID:
            return "The relay's TLS certificate could not be verified";
        case ERROR_WINHTTP_NAME_NOT_RESOLVED:
            return "Relay address not found";
        case ERROR_WINHTTP_CANNOT_CONNECT:
        case ERROR_WINHTTP_TIMEOUT:
            return "Could not reach the relay";
        default:
            return std::string (step) + " failed (WinHTTP error " + std::to_string (error) + ")";
    }
}

class WinHttpSignalingSocket final : public SignalingSocket
{
public:
    explicit WinHttpSignalingSocket (Callbacks cb) : callbacks (std::move (cb)) {}
    ~WinHttpSignalingSocket() override { close(); }

    void open (const std::string& url) override
    {
        worker = std::thread ([this, url] {
            const auto error = run (url);
            closeHandles();
            if (error)
                fire ([&] { if (callbacks.onError) callbacks.onError (*error); });
            fire ([&] { if (callbacks.onClosed) callbacks.onClosed(); });
        });
    }

    bool send (const std::string& text) override
    {
        {
            const std::scoped_lock lock (mutex);
            if (! connected || cancelled)
                return false;
            outbox.push_back (text);
        }
        changed.notify_all();
        return true;
    }

    void close() override
    {
        {
            const std::scoped_lock lock (mutex);
            cancelled = true;
        }
        changed.notify_all();
        if (worker.joinable())
            worker.join();
    }

private:
    using Error = std::optional<std::string>; // empty: closed normally or cancelled

    template <typename Fn>
    void fire (Fn&& fn)
    {
        if (! isCancelled())
            fn();
    }

    bool isCancelled()
    {
        const std::scoped_lock lock (mutex);
        return cancelled;
    }

    // --- Results of asynchronous operations, set by onStatus() ---------------

    struct Results
    {
        bool requestSent = false;
        bool headersReceived = false;
        bool messageRead = false;
        bool messageWritten = false;
        WINHTTP_WEB_SOCKET_STATUS read {};
        DWORD error = NO_ERROR;
    };

    // Called by WinHTTP on its own threads, or on the worker from inside a
    // WinHTTP call (so never call WinHTTP while holding `mutex`).
    static void CALLBACK onStatus (HINTERNET, DWORD_PTR context, DWORD status, LPVOID info, DWORD)
    {
        auto* self = reinterpret_cast<WinHttpSignalingSocket*> (context);
        if (self == nullptr)
            return;

        // Notify while locked: once the worker has seen the last handle
        // close, it may end and this object may be deleted.
        const std::scoped_lock lock (self->mutex);
        auto& results = self->results;
        switch (status)
        {
            case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
                results.requestSent = true;
                break;
            case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
                results.headersReceived = true;
                break;
            case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
                results.read = *static_cast<WINHTTP_WEB_SOCKET_STATUS*> (info);
                results.messageRead = true;
                break;
            case WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE:
                results.messageWritten = true;
                break;
            case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
                // For a WebSocket this is a WINHTTP_WEB_SOCKET_ASYNC_RESULT,
                // which begins with the same structure.
                results.error = static_cast<WINHTTP_ASYNC_RESULT*> (info)->dwError;
                break;
            case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
                --self->watchedHandles;
                break;
            default:
                return;
        }
        self->changed.notify_all();
    }

    // Waits until `done` holds, an operation failed or close() was called.
    // Returns false in the last two cases.
    template <typename Condition>
    bool waitFor (Condition&& done)
    {
        std::unique_lock lock (mutex);
        changed.wait (lock, [&] { return cancelled || results.error != NO_ERROR || done(); });
        return ! cancelled && results.error == NO_ERROR;
    }

    Error failure (const char* step)
    {
        const std::scoped_lock lock (mutex);
        if (cancelled)
            return {};
        return describe (step, results.error);
    }

    // Makes WinHTTP report the handle's operations, and its closing, to this.
    bool watch (HINTERNET handle)
    {
        auto context = reinterpret_cast<DWORD_PTR> (this);
        if (! WinHttpSetOption (handle, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof (context)))
            return false;
        const std::scoped_lock lock (mutex);
        ++watchedHandles;
        return true;
    }

    // Cancels pending operations and waits until WinHTTP is done with this
    // object and its buffers.
    void closeHandles()
    {
        {
            const std::scoped_lock lock (mutex);
            connected = false;
        }
        for (auto* handle : { &websocket, &request, &connection, &session })
            if (*handle != nullptr)
                WinHttpCloseHandle (std::exchange (*handle, nullptr));

        std::unique_lock lock (mutex);
        changed.wait (lock, [this] { return watchedHandles == 0; });
    }

    // --- Worker thread -----------------------------------------------------------

    Error run (std::string url)
    {
        if (auto error = connect (std::move (url)); error || websocket == nullptr)
            return error;
        {
            const std::scoped_lock lock (mutex);
            connected = true;
        }
        fire ([&] { if (callbacks.onOpen) callbacks.onOpen(); });
        return exchangeMessages();
    }

    // Leaves `websocket` null if cancelled.
    Error connect (std::string url)
    {
        // WinHTTP only knows http(s) URLs; the WebSocket upgrade happens below.
        if (url.rfind ("wss://", 0) == 0)
            url = "https://" + url.substr (6);
        else if (url.rfind ("ws://", 0) == 0)
            url = "http://" + url.substr (5);

        const auto wideUrl = widen (url);
        wchar_t host[256] = {};
        wchar_t path[4096] = {};
        URL_COMPONENTS parts {};
        parts.dwStructSize = sizeof (parts);
        parts.lpszHostName = host;
        parts.dwHostNameLength = (DWORD) std::size (host);
        parts.lpszUrlPath = path;
        parts.dwUrlPathLength = (DWORD) std::size (path);
        parts.dwExtraInfoLength = (DWORD) -1;
        if (! WinHttpCrackUrl (wideUrl.c_str(), 0, 0, &parts))
            return "Invalid relay address";

        std::wstring target (parts.lpszUrlPath, parts.dwUrlPathLength);
        if (parts.lpszExtraInfo != nullptr)
            target.append (parts.lpszExtraInfo, parts.dwExtraInfoLength); // ?query
        const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;

        for (const DWORD access : { (DWORD) WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, (DWORD) WINHTTP_ACCESS_TYPE_DEFAULT_PROXY })
            if (session == nullptr)
                session = WinHttpOpen (L"AudioTrackCast", access, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC);
        if (session != nullptr)
        {
            // resolve, connect, send: 10 s. Receive: unlimited (idle socket).
            WinHttpSetTimeouts (session, 10000, 10000, 10000, 0);
            connection = WinHttpConnect (session, host, parts.nPort, 0);
        }
        if (connection != nullptr)
            request = WinHttpOpenRequest (connection, L"GET", target.c_str(), nullptr, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
        // The WebSocket handle inherits the callback from the request.
        if (request == nullptr
            || WinHttpSetStatusCallback (request, &onStatus, WINHTTP_CALLBACK_FLAG_ALL_NOTIFICATIONS, 0) == WINHTTP_INVALID_STATUS_CALLBACK
            || ! watch (request)
            || ! WinHttpSetOption (request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0))
            return describe ("Opening the connection", GetLastError());

        if (! WinHttpSendRequest (request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0,
                                  reinterpret_cast<DWORD_PTR> (this)))
            return describe ("Connecting", GetLastError());
        if (! waitFor ([this] { return results.requestSent; }))
            return failure ("Connecting");
        if (! WinHttpReceiveResponse (request, nullptr))
            return describe ("Connecting", GetLastError());
        if (! waitFor ([this] { return results.headersReceived; }))
            return failure ("Connecting");

        DWORD status = 0;
        DWORD size = sizeof (status);
        WinHttpQueryHeaders (request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        if (status != 101)
            return "Relay answered HTTP " + std::to_string (status) + " instead of a WebSocket";

        auto* upgraded = WinHttpWebSocketCompleteUpgrade (request, reinterpret_cast<DWORD_PTR> (this));
        if (upgraded == nullptr)
            return describe ("WebSocket upgrade", GetLastError());
        websocket = upgraded;
        if (! watch (websocket))
            return describe ("WebSocket upgrade", GetLastError());
        return {};
    }

    // Receives until the connection ends, and sends what send() queues. One
    // receive and one send may be pending at the same time.
    Error exchangeMessages()
    {
        bool receiving = false;
        for (;;)
        {
            if (! receiving)
            {
                receiving = true;
                if (const auto error = WinHttpWebSocketReceive (websocket, receiveBuffer.data(), (DWORD) receiveBuffer.size(),
                                                                  &unusedSize, &unusedType);
                    error != NO_ERROR)
                    return describe ("Receiving", error);
            }

            if (! waitFor ([this] { return results.messageRead || results.messageWritten || (sending.empty() && ! outbox.empty()); }))
                return failure ("The connection");

            bool startSending = false;
            std::optional<WINHTTP_WEB_SOCKET_STATUS> read;
            {
                const std::scoped_lock lock (mutex);
                if (std::exchange (results.messageWritten, false))
                    sending.clear();
                if (std::exchange (results.messageRead, false))
                    read = results.read;
                if (sending.empty() && ! outbox.empty())
                {
                    sending = std::move (outbox.front()); // must stay in place until written
                    outbox.pop_front();
                    startSending = true;
                }
            }

            if (startSending)
                if (const auto error = WinHttpWebSocketSend (websocket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                                             (PVOID) sending.data(), (DWORD) sending.size());
                    error != NO_ERROR)
                    return describe ("Sending", error);

            if (read)
            {
                receiving = false;
                if (read->eBufferType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE)
                    return {};

                message.append (receiveBuffer.data(), read->dwBytesTransferred);
                if (message.size() > 1024 * 1024)
                    return "Relay message too large";
                if (read->eBufferType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE)
                    fire ([&] { if (callbacks.onMessage) callbacks.onMessage (message); });
                if (read->eBufferType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE
                    || read->eBufferType == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) // never sent by the relay
                    message.clear();
            }
        }
    }

    const Callbacks callbacks;
    std::thread worker;

    // Used by the worker thread only.
    HINTERNET session = nullptr;
    HINTERNET connection = nullptr;
    HINTERNET request = nullptr;
    HINTERNET websocket = nullptr;
    std::vector<char> receiveBuffer = std::vector<char> (64 * 1024);
    DWORD unusedSize = 0; // asynchronous results arrive in onStatus() instead
    WINHTTP_WEB_SOCKET_BUFFER_TYPE unusedType {};
    std::string message; // received so far
    std::string sending; // being sent, empty = none

    // Guarded by `mutex`; `changed` is notified on every change.
    std::mutex mutex;
    std::condition_variable changed;
    bool cancelled = false;
    bool connected = false;
    std::deque<std::string> outbox;
    Results results;
    int watchedHandles = 0;
};
} // namespace

std::shared_ptr<SignalingSocket> SignalingSocket::create (Callbacks callbacks)
{
    return std::make_shared<WinHttpSignalingSocket> (std::move (callbacks));
}
} // namespace audiotrackcast
