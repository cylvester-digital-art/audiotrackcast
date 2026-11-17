// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "PeerHub.h"

#include <memory>
#include <string>

namespace audiotrackcast
{
// Local mode: publishes one stream on the plugin's own small web server, so
// phones on the same network can listen without the relay or internet.
//
// The server serves the listener page and a small HTTP API:
//
//   GET  /l/<listenId>                           listener page
//   GET  /api/status/<listenId>                  {"live":bool,"listeners":n}
//   POST /api/session/<listenId>                 {"peer":id,"offer":{"type":"offer","sdp":…}}
//   POST /api/session/<listenId>/<peer>/answer   {"type":"answer","sdp":…}
//   POST /api/session/<listenId>/<peer>/leave
//
// One server per requested port is shared by all plugin instances in the
// process. If the port is taken (e.g. by another DAW), the next nine ports
// are tried. The server stops when its last stream is gone.
class LocalPublisher
{
public:
    LocalPublisher (std::shared_ptr<PeerHub> hub, const std::string& listenId, int requestedPort);
    ~LocalPublisher();

    // live: transmitting. While not live, the page stays reachable and shows
    // "not live yet"; no phones are connected.
    void setLive (bool live);
    void setBitrate (int bitrate);

    int port() const;            // the port actually used, 0 if no server is running
    juce::String error() const;  // why the server is not running
    bool replaced() const;       // another instance in this process took over the link

    static constexpr int defaultPort = 47800;
    static constexpr int maxListeners = 50;

private:
    struct Stream;
    struct Server;
    std::shared_ptr<Server> server;
    std::shared_ptr<Stream> stream;

    JUCE_DECLARE_NON_COPYABLE (LocalPublisher)
};
} // namespace audiotrackcast
