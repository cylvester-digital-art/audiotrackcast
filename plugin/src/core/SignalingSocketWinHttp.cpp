// SPDX-License-Identifier: AGPL-3.0-or-later
// Signaling WebSocket via WinHTTP (Windows). Unlike libdatachannel's client
// on Windows, WinHTTP verifies the relay's TLS certificate against the
// Windows certificate store, so the publish password cannot be intercepted.

#include "SignalingSocket.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <iterator>
#include <mutex>
#include <optional>
#include <thread>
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

class WinHttpSignalingSocket final : public SignalingSocket,
                                     public std::enable_shared_from_this<WinHttpSignalingSocket>
{
public:
    explicit WinHttpSignalingSocket (Callbacks cb) : callbacks (std::move (cb)) {}

    ~WinHttpSignalingSocket() override
    {
        closed = true;
        const std::scoped_lock lock (handleMutex);
        closeHandlesLocked();
    }

    void open (const std::string& url) override
    {
        // The worker thread keeps the object alive until it has finished.
        std::thread ([self = shared_from_this(), url] { self->run (url); }).detach();
    }

    bool send (const std::string& text) override
    {
        const std::scoped_lock lock (handleMutex);
        if (websocket == nullptr || ! connected)
            return false;
        return WinHttpWebSocketSend (websocket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                     (PVOID) text.data(), (DWORD) text.size())
            == NO_ERROR;
    }

    bool isOpen() const override { return connected; }

    void close() override
    {
        // Waits for a running callback on another thread; re-entrant from
        // inside a callback.
        const std::scoped_lock callbackLock (callbackMutex);
        closed = true;
        connected = false;
        const std::scoped_lock lock (handleMutex);
        closeHandlesLocked(); // cancels any blocking WinHTTP call in run()
    }

private:
    template <typename Fn>
    void fire (Fn&& fn)
    {
        const std::scoped_lock lock (callbackMutex);
        if (! closed)
            fn();
    }

    void fail (const std::string& error)
    {
        connected = false;
        if (! closed)
            fire ([&] { if (callbacks.onError) callbacks.onError (error); });
        fire ([&] { if (callbacks.onClosed) callbacks.onClosed(); });
    }

    void closeHandlesLocked()
    {
        for (auto* handle : { &websocket, &request, &connection, &session })
        {
            if (*handle != nullptr)
            {
                WinHttpCloseHandle (*handle);
                *handle = nullptr;
            }
        }
    }

    // Returns the handle if the socket is still wanted, else nullptr.
    HINTERNET current (HINTERNET WinHttpSignalingSocket::* member)
    {
        const std::scoped_lock lock (handleMutex);
        return closed ? nullptr : this->*member;
    }

    void run (std::string url)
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
            return fail ("Invalid relay address");

        std::wstring target (parts.lpszUrlPath, parts.dwUrlPathLength);
        if (parts.lpszExtraInfo != nullptr)
            target.append (parts.lpszExtraInfo, parts.dwExtraInfoLength); // ?query
        const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;

        std::optional<std::string> failure;
        {
            const std::scoped_lock lock (handleMutex);
            if (closed)
                return;
            session = WinHttpOpen (L"AudioTrackCast", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
            if (session == nullptr)
                session = WinHttpOpen (L"AudioTrackCast", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                       WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
            if (session != nullptr)
            {
                // resolve, connect, send: 10 s. Receive: unlimited (idle socket).
                WinHttpSetTimeouts (session, 10000, 10000, 10000, 0);
                connection = WinHttpConnect (session, host, parts.nPort, 0);
            }
            if (connection != nullptr)
                request = WinHttpOpenRequest (connection, L"GET", target.c_str(), nullptr, WINHTTP_NO_REFERER,
                                              WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
            if (request == nullptr)
            {
                failure = describe ("Opening the connection", GetLastError());
                closeHandlesLocked();
            }
            else
            {
                WinHttpSetOption (request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0);
            }
        }
        if (failure) // reported outside handleMutex
            return fail (*failure);

        auto* req = current (&WinHttpSignalingSocket::request);
        if (req == nullptr)
            return;
        if (! WinHttpSendRequest (req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
            || ! WinHttpReceiveResponse (req, nullptr))
            return fail (describe ("Connecting", GetLastError()));

        DWORD status = 0;
        DWORD size = sizeof (status);
        WinHttpQueryHeaders (req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        if (status != 101)
            return fail ("Relay answered HTTP " + std::to_string (status) + " instead of a WebSocket");

        {
            const std::scoped_lock lock (handleMutex);
            if (closed || request == nullptr)
                return;
            websocket = WinHttpWebSocketCompleteUpgrade (request, 0);
            WinHttpCloseHandle (request);
            request = nullptr;
            if (websocket == nullptr)
            {
                failure = describe ("WebSocket upgrade", GetLastError());
                closeHandlesLocked();
            }
            else
            {
                connected = true;
            }
        }
        if (failure)
            return fail (*failure);
        fire ([&] { if (callbacks.onOpen) callbacks.onOpen(); });

        std::vector<char> buffer (64 * 1024);
        std::string message;
        for (;;)
        {
            auto* ws = current (&WinHttpSignalingSocket::websocket);
            if (ws == nullptr)
                return; // close() was called

            DWORD read = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE type {};
            const auto error = WinHttpWebSocketReceive (ws, buffer.data(), (DWORD) buffer.size(), &read, &type);
            if (error != NO_ERROR)
                return fail (describe ("Receiving", error));

            if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE)
            {
                connected = false;
                fire ([&] { if (callbacks.onClosed) callbacks.onClosed(); });
                return;
            }

            message.append (buffer.data(), read);
            if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE)
            {
                fire ([&] { if (callbacks.onMessage) callbacks.onMessage (message); });
                message.clear();
            }
            else if (type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE)
            {
                message.clear(); // the relay never sends binary
            }
            if (message.size() > 1024 * 1024)
                return fail ("Relay message too large");
        }
    }

    Callbacks callbacks;
    std::recursive_mutex callbackMutex;
    std::mutex handleMutex;
    std::atomic<bool> closed { false };
    std::atomic<bool> connected { false };
    HINTERNET session = nullptr;
    HINTERNET connection = nullptr;
    HINTERNET request = nullptr;
    HINTERNET websocket = nullptr;
};
} // namespace

std::shared_ptr<SignalingSocket> SignalingSocket::create (Callbacks callbacks)
{
    return std::make_shared<WinHttpSignalingSocket> (std::move (callbacks));
}
} // namespace audiotrackcast
