// SPDX-License-Identifier: AGPL-3.0-or-later

// httplib.h pulls in winsock2.h on Windows, which must come before windows.h
// (included by JUCE), so it goes first.
#include <httplib.h>

#include "LocalServer.h"

#include "JsonUtil.h"
#include "StreamKey.h"
#include "WebAssets.h"

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <random>
#include <thread>

namespace audiotrackcast
{
namespace
{
using namespace std::chrono_literals;

constexpr int portsToTry = 10;
constexpr auto offerTimeout = 2000ms;
constexpr auto unconnectedTimeout = std::chrono::seconds (30);

const std::string listenIdPattern = "([A-Za-z0-9_-]{22})";
const std::string peerIdPattern = "([A-Za-z0-9_-]{8,32})";

std::string randomPeerId()
{
    std::random_device device;
    uint8_t bytes[12];
    for (auto& byte : bytes)
        byte = (uint8_t) (device() & 0xff);
    return base64url (bytes, sizeof (bytes)).toStdString();
}

std::string asset (const char* data, int size)
{
    return std::string (data, (size_t) size);
}

// The listener page is shared with the relay. Its <meta> tag tells the page
// which signaling to use.
std::string listenerPage()
{
    auto page = asset (WebAssets::listen_html, WebAssets::listen_htmlSize);
    const std::string relayTag = R"(<meta name="audiotrackcast-signaling" content="relay">)";
    const std::string localTag = R"(<meta name="audiotrackcast-signaling" content="local">)";
    if (const auto pos = page.find (relayTag); pos != std::string::npos)
        page.replace (pos, relayTag.size(), localTag);
    return page;
}

// Fonts, styles, scripts and images under /assets/ (relay/public/assets/),
// by file name.
struct StaticFile
{
    std::string content;
    std::string type;
};

std::map<std::string, StaticFile> staticAssets()
{
    static const std::map<std::string, std::string> types {
        { ".css", "text/css; charset=utf-8" }, { ".js", "text/javascript; charset=utf-8" },
        { ".woff2", "font/woff2" },            { ".svg", "image/svg+xml" },
        { ".png", "image/png" },               { ".txt", "text/plain; charset=utf-8" },
    };
    std::map<std::string, StaticFile> files;
    for (int i = 0; i < WebAssets::namedResourceListSize; ++i)
    {
        const std::string name = WebAssets::originalFilenames[i];
        const auto dot = name.rfind ('.');
        const auto type = dot == std::string::npos ? types.end() : types.find (name.substr (dot));
        if (type == types.end() || name == "listen.js")
            continue;
        int size = 0;
        const char* data = WebAssets::getNamedResource (WebAssets::namedResourceList[i], size);
        files[name] = { asset (data, size), type->second };
    }
    return files;
}

void sendJson (httplib::Response& response, int status, const juce::var& body)
{
    response.status = status;
    response.set_header ("Cache-Control", "no-store");
    response.set_content (json::toString (body), "application/json");
}

void sendError (httplib::Response& response, int status, const char* code)
{
    sendJson (response, status, json::object ({ { "error", code } }));
}

// Without this, httplib sets SO_REUSEPORT on macOS, which would let a second
// DAW listen on the same port and steal connections. SO_REUSEADDR only allows
// rebinding a port in TIME_WAIT; on Windows, claim the port exclusively.
void socketOptions (socket_t sock)
{
    int one = 1;
#ifdef _WIN32
    setsockopt (sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*> (&one), sizeof (one));
#else
    setsockopt (sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof (one));
#endif
}
} // namespace

struct LocalPublisher::Stream
{
    std::shared_ptr<PeerHub> hub;
    std::string listenId;
    std::atomic<bool> live { false };
    std::atomic<int> bitrate { 128000 };
    std::atomic<uint64_t> epoch { 0 };
    std::atomic<bool> replaced { false };
};

struct LocalPublisher::Server
{
    // Returns the running server for this requested port, or starts one.
    static std::shared_ptr<Server> acquire (int requestedPort)
    {
        static std::mutex registryMutex;
        static std::map<int, std::weak_ptr<Server>> registry;

        const std::scoped_lock lock (registryMutex);
        if (auto existing = registry[requestedPort].lock(); existing != nullptr && existing->port > 0)
            return existing;

        auto server = std::make_shared<Server> (requestedPort);
        registry[requestedPort] = server;
        return server;
    }

    explicit Server (int requestedPort)
    {
        http.set_socket_options (socketOptions);
        http.set_payload_max_length (64 * 1024);
        http.set_read_timeout (5, 0);
        http.set_write_timeout (5, 0);
        // A connection occupies a server thread for as long as it is open, and
        // browsers keep idle ones open for reuse. When an audience scans the
        // QR code at once, those would block everybody else, so: one request
        // per connection, and little patience with connections that send none.
        http.set_keep_alive_max_count (1);
        http.set_keep_alive_timeout (1);
        http.new_task_queue = [] { return new httplib::ThreadPool (8, 64); };
        addRoutes();

        const int first = juce::jlimit (1024, 65535, requestedPort);
        const int last = juce::jmin (65535, first + portsToTry - 1);
        for (int candidate = first; candidate <= last; ++candidate)
        {
            if (http.bind_to_port ("0.0.0.0", candidate))
            {
                port = candidate;
                break;
            }
            // A failed bind leaves httplib's server unusable until stop().
            http.stop();
        }

        if (port == 0)
            error = "Ports " + juce::String (first) + "-" + juce::String (last) + " are in use. Choose another port.";
        else
            thread = std::thread ([this] { http.listen_after_bind(); });
    }

    ~Server()
    {
        if (thread.joinable())
        {
            http.stop();
            thread.join();
        }
    }

    void add (const std::shared_ptr<Stream>& entry)
    {
        std::shared_ptr<Stream> previous;
        {
            const std::scoped_lock lock (mutex);
            auto& slot = streams[entry->listenId];
            previous = slot;
            slot = entry;
        }
        // Two instances with the same link (e.g. a duplicated track): the
        // newer one wins, as with the relay.
        if (previous != nullptr && previous != entry)
        {
            previous->replaced = true;
            previous->hub->reset();
        }
    }

    void remove (const std::shared_ptr<Stream>& entry)
    {
        const std::scoped_lock lock (mutex);
        if (const auto it = streams.find (entry->listenId); it != streams.end() && it->second == entry)
            streams.erase (it);
    }

    std::shared_ptr<Stream> find (const std::string& listenId)
    {
        const std::scoped_lock lock (mutex);
        const auto it = streams.find (listenId);
        return it != streams.end() ? it->second : nullptr;
    }

    void addRoutes()
    {
        const auto page = listenerPage();
        const auto script = asset (WebAssets::listen_js, WebAssets::listen_jsSize);
        const auto index = asset (WebAssets::index_html, WebAssets::index_htmlSize);

        http.Get ("/", [index] (const httplib::Request&, httplib::Response& response) {
            response.set_header ("Cache-Control", "no-cache");
            response.set_content (index, "text/html; charset=utf-8");
        });

        http.Get ("/listen.js", [script] (const httplib::Request&, httplib::Response& response) {
            response.set_header ("Cache-Control", "no-cache");
            response.set_content (script, "text/javascript; charset=utf-8");
        });

        http.Get ("/assets/([A-Za-z0-9._-]+)", [files = staticAssets()] (const httplib::Request& request, httplib::Response& response) {
            const auto file = files.find (request.matches[1].str());
            if (file == files.end())
            {
                response.status = 404;
                return;
            }
            response.set_header ("Cache-Control", "public, max-age=3600");
            response.set_content (file->second.content, file->second.type);
        });

        http.Get ("/l/" + listenIdPattern + "/?", [page] (const httplib::Request&, httplib::Response& response) {
            response.set_header ("Cache-Control", "no-cache");
            response.set_content (page, "text/html; charset=utf-8");
        });

        http.Get ("/api/status/" + listenIdPattern, [this] (const httplib::Request& request, httplib::Response& response) {
            const auto entry = find (request.matches[1].str());
            const bool live = entry != nullptr && entry->live;
            int listeners = 0;
            if (live)
            {
                entry->hub->removeUnconnected (unconnectedTimeout);
                listeners = entry->hub->connectedCount();
            }
            sendJson (response, 200, json::object ({ { "live", live }, { "listeners", listeners } }));
        });

        http.Post ("/api/session/" + listenIdPattern, [this] (const httplib::Request& request, httplib::Response& response) {
            const auto entry = find (request.matches[1].str());
            if (entry == nullptr || ! entry->live)
                return sendError (response, 404, "not-live");

            entry->hub->removeUnconnected (unconnectedTimeout);
            if (entry->hub->peerCount() >= maxListeners)
                return sendError (response, 429, "full");

            const auto peerId = randomPeerId();
            const auto sdp = entry->hub->addPeerWithOffer (entry->epoch, peerId, entry->bitrate, offerTimeout);
            if (! entry->live)
            {
                entry->hub->removePeer (peerId); // went off while the offer was made
                return sendError (response, 404, "not-live");
            }
            if (sdp.empty())
                return sendError (response, 503, "offer-failed");

            sendJson (response, 200, json::object ({ { "peer", juce::String (peerId) },
                                                     { "offer", json::object ({ { "type", "offer" },
                                                                                { "sdp", json::fromUtf8 (sdp) } }) } }));
        });

        http.Post ("/api/session/" + listenIdPattern + "/" + peerIdPattern + "/answer",
                   [this] (const httplib::Request& request, httplib::Response& response) {
                       const auto entry = find (request.matches[1].str());
                       const auto answer = json::parse (request.body);
                       const auto sdp = answer["sdp"].toString().toStdString();
                       if (entry == nullptr || sdp.empty() || ! entry->hub->applyAnswer (request.matches[2].str(), sdp))
                           return sendError (response, 404, "unknown-session");
                       response.status = 204;
                   });

        http.Post ("/api/session/" + listenIdPattern + "/" + peerIdPattern + "/leave",
                   [this] (const httplib::Request& request, httplib::Response& response) {
                       if (const auto entry = find (request.matches[1].str()))
                           entry->hub->removePeer (request.matches[2].str());
                       response.status = 204;
                   });
    }

    httplib::Server http;
    std::thread thread;
    int port = 0;
    juce::String error;

    std::mutex mutex;
    std::map<std::string, std::shared_ptr<Stream>> streams;
};

LocalPublisher::LocalPublisher (std::shared_ptr<PeerHub> hub, const std::string& listenId, int requestedPort)
{
    stream = std::make_shared<Stream>();
    stream->hub = std::move (hub);
    stream->listenId = listenId;
    stream->epoch = stream->hub->reset();

    server = Server::acquire (requestedPort);
    if (server->port > 0)
        server->add (stream);
}

LocalPublisher::~LocalPublisher()
{
    if (server->port > 0)
        server->remove (stream);
    stream->live = false;
    stream->hub->reset();
    server.reset(); // stops the server if this was its last stream
}

void LocalPublisher::setLive (bool live)
{
    if (live == stream->live)
        return;
    // A new epoch either way: going live starts clean, going off refuses
    // sessions that are being set up.
    if (live)
    {
        stream->epoch = stream->hub->reset();
        stream->live = true;
    }
    else
    {
        stream->live = false;
        stream->epoch = stream->hub->reset();
    }
}

void LocalPublisher::setBitrate (int bitrate)
{
    stream->bitrate = bitrate;
}

int LocalPublisher::port() const
{
    return server->port;
}

juce::String LocalPublisher::error() const
{
    return server->error;
}

bool LocalPublisher::replaced() const
{
    return stream->replaced;
}
} // namespace audiotrackcast
