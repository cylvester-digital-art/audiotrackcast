// SPDX-License-Identifier: AGPL-3.0-or-later

// Before JUCE: on Windows, httplib.h must include winsock2.h before windows.h.
#include <httplib.h>

#include "SelfTest.h"

#include "core/JsonUtil.h"
#include "core/OpusStreamEncoder.h"
#include "core/Preset.h"
#include "core/StreamEngine.h"
#include "core/StreamKey.h"

#include <opus.h>
#include <rtc/rtc.hpp>

#include <chrono>
#include <cmath>
#include <future>
#include <iostream>
#include <mutex>
#include <thread>
#include <utility>

using namespace audiotrackcast;

namespace
{
bool check (const char* name, bool ok)
{
    std::cout << name << ": " << (ok ? "ok" : "FAILED") << "\n" << std::flush;
    return ok;
}

// Encodes a full-scale tone at a host rate, decodes it like a phone would and
// returns the level in dB at a frequency of the result.
double levelAfterCodec (double hostRate, double toneHz, double measuredHz)
{
    int error = 0;
    std::unique_ptr<OpusDecoder, void (*) (OpusDecoder*)> decoder (opus_decoder_create (48000, 2, &error), opus_decoder_destroy);
    std::vector<float> decoded;

    OpusStreamEncoder encoder;
    encoder.setBitrate (256000);
    encoder.setInputSampleRate (hostRate);
    encoder.setPacketCallback ([&] (const uint8_t* data, size_t size) {
        float pcm[OpusStreamEncoder::frameSize * 2];
        const int frames = opus_decode_float (decoder.get(), data, (opus_int32) size, pcm, OpusStreamEncoder::frameSize, 0);
        for (int i = 0; i < frames; ++i)
            decoded.push_back (pcm[2 * i]);
    });

    std::vector<float> tone ((size_t) hostRate); // one second
    for (size_t i = 0; i < tone.size(); ++i)
        tone[i] = 0.9f * (float) std::sin (juce::MathConstants<double>::twoPi * toneHz * (double) i / hostRate);
    for (size_t i = 0; i < tone.size(); i += 512) // DAW-sized blocks
        encoder.push (tone.data() + i, tone.data() + i, (int) juce::jmin ((size_t) 512, tone.size() - i));

    // Hann-windowed DFT bin over half a second, after the codec has settled.
    constexpr size_t start = 12000, length = 24000;
    if (decoded.size() < start + length)
        return 0.0;
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < length; ++i)
    {
        const double window = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (double) i / length);
        const double phase = juce::MathConstants<double>::twoPi * measuredHz * (double) i / 48000.0;
        re += window * decoded[start + i] * std::cos (phase);
        im += window * decoded[start + i] * std::sin (phase);
    }
    return juce::Decibels::gainToDecibels (4.0 * std::sqrt (re * re + im * im) / length / 0.9, -120.0);
}

bool sampleRateTest()
{
    bool ok = true;
    for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        for (const double tone : { 1000.0, 15000.0 })
            ok &= check (("tone " + juce::String (tone / 1000.0) + " kHz at " + juce::String (rate / 1000.0) + " kHz").toRawUTF8(),
                         std::abs (levelAfterCodec (rate, tone, tone)) < 1.0);

    // 30 kHz cannot be carried; it must vanish, not come back as 18 kHz.
    for (const double rate : { 88200.0, 96000.0, 192000.0 })
        ok &= check (("no aliasing at " + juce::String (rate / 1000.0) + " kHz").toRawUTF8(),
                     levelAfterCodec (rate, 30000.0, 18000.0) < -60.0);
    return ok;
}

// An audience scanning the QR code at once: every phone loads the page and
// keeps its connection open, as browsers do. Nobody may have to wait for that.
bool audienceTest()
{
    const auto id = listenIdForKey (generatePublishKey());
    Broadcaster broadcaster;
    broadcaster.startLocal (id, 47910, true, 128000);
    const int port = broadcaster.getStatus().localPort;
    const auto page = "/l/" + id.toStdString();

    constexpr int phones = 100;
    std::vector<std::unique_ptr<httplib::Client>> clients;
    for (int i = 0; i < phones; ++i)
    {
        clients.push_back (std::make_unique<httplib::Client> ("127.0.0.1", port));
        clients.back()->set_keep_alive (true);
    }

    std::atomic<int> loaded { 0 };
    const auto start = std::chrono::steady_clock::now();
    std::vector<std::thread> threads;
    for (auto& client : clients)
        threads.emplace_back ([&] {
            const auto first = client->Get (page);
            const auto second = client->Get ("/listen.js");
            if (first && first->status == 200 && second && second->status == 200)
                ++loaded;
        });
    for (auto& thread : threads)
        thread.join();
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    std::cout << phones << " phones loaded the page in " << elapsed.count() << " s\n";
    return check ("local audience", loaded == phones && elapsed.count() < 3.0);
}

// Runs the Local mode web server and connects a WebRTC listener to it over
// loopback, like a phone would (minus the browser).
bool localModeTest()
{
    using namespace std::chrono_literals;
    const auto key = generatePublishKey();
    const auto id = listenIdForKey (key).toStdString();

    Broadcaster broadcaster;
    broadcaster.startLocal (juce::String (id), 47890, true, 128000);
    const int port = broadcaster.getStatus().localPort;
    if (! check ("local server", port > 0))
        return false;

    httplib::Client client ("127.0.0.1", port);
    client.set_read_timeout (5, 0);
    const auto base = "/api/session/" + id;

    const auto page = client.Get ("/l/" + id);
    bool ok = check ("local page", page && page->status == 200
                                       && page->body.find (R"(name="audiotrackcast-signaling" content="local")") != std::string::npos);

    auto status = client.Get ("/api/status/" + id);
    ok &= check ("local status", status && (bool) juce::JSON::parse (juce::String (status->body))["live"]);

    // A listener: offer from the plugin, answer from a libdatachannel peer.
    const auto session = client.Post (base, "", "application/json");
    const auto offer = session && session->status == 200 ? juce::JSON::parse (juce::String (session->body)) : juce::var();
    const auto sdp = offer["offer"]["sdp"].toString().toStdString();
    const auto peerId = offer["peer"].toString().toStdString();
    ok &= check ("local offer", sdp.find ("opus/48000/2") != std::string::npos && sdp.find ("a=candidate") != std::string::npos);
    if (! ok)
        return false;

    auto listener = std::make_shared<rtc::PeerConnection>();
    std::promise<void> gathered, connected;
    std::atomic<bool> gatheredSet { false }, connectedSet { false };
    std::shared_ptr<rtc::Track> received;
    listener->onTrack ([&received] (std::shared_ptr<rtc::Track> track) { received = track; });
    listener->onGatheringStateChange ([&] (rtc::PeerConnection::GatheringState state) {
        if (state == rtc::PeerConnection::GatheringState::Complete && ! gatheredSet.exchange (true))
            gathered.set_value();
    });
    listener->onStateChange ([&] (rtc::PeerConnection::State state) {
        if (state == rtc::PeerConnection::State::Connected && ! connectedSet.exchange (true))
            connected.set_value();
    });
    listener->setRemoteDescription (rtc::Description (sdp, "offer")); // answers automatically
    gathered.get_future().wait_for (3s);
    const auto answer = std::string (listener->localDescription().value());

    auto* answerObject = new juce::DynamicObject();
    answerObject->setProperty ("type", "answer");
    answerObject->setProperty ("sdp", juce::String (answer));
    const auto sent = client.Post (base + "/" + peerId + "/answer",
                                   juce::JSON::toString (juce::var (answerObject), true).toStdString(), "application/json");
    ok &= check ("local answer", sent && sent->status == 204);

    const bool isConnected = connected.get_future().wait_for (10s) == std::future_status::ready;
    ok &= check ("local connection", isConnected);
    for (int i = 0; i < 50 && broadcaster.getStatus().listenersConnected == 0; ++i)
        std::this_thread::sleep_for (100ms);
    ok &= check ("local listener counted", broadcaster.getStatus().listenersConnected == 1);

    const auto left = client.Post (base + "/" + peerId + "/leave", "", "application/json");
    ok &= check ("local leave", left && left->status == 204 && broadcaster.getStatus().listenersJoined == 0);
    listener->close();

    // Same link from a second instance: the newer one takes over.
    {
        Broadcaster other;
        other.startLocal (juce::String (id), 47890, true, 128000);
        ok &= check ("local replace", broadcaster.getStatus().state == Broadcaster::State::Replaced
                                          && other.getStatus().localPort == port);
    }

    // Not transmitting: the page stays, sessions are refused.
    Broadcaster paused;
    paused.startLocal (juce::String (id), 47890, false, 128000);
    status = client.Get ("/api/status/" + id);
    const auto refused = client.Post (base, "", "application/json");
    ok &= check ("local paused", status && ! (bool) juce::JSON::parse (juce::String (status->body))["live"]
                                     && refused && refused->status == 404);

    // Port taken by another program (e.g. the DAW): the next free one is used.
    {
        httplib::Server blocker;
        const bool blocked = blocker.bind_to_port ("0.0.0.0", 47896);
        Broadcaster next;
        next.startLocal (juce::String (generatePublishKey().substring (0, 22)), 47896, true, 128000);
        ok &= check ("local next free port", blocked && next.getStatus().localPort == 47897);
        blocker.stop();
    }
    return ok;
}

// Waits until the condition holds; false after the timeout.
template <typename Condition>
bool eventually (std::chrono::seconds timeout, Condition&& condition)
{
    const auto end = std::chrono::steady_clock::now() + timeout;
    while (! condition())
    {
        if (std::chrono::steady_clock::now() > end)
            return false;
        std::this_thread::sleep_for (std::chrono::milliseconds (20));
    }
    return true;
}

// A relay with one waiting phone, both on this computer.
class FakeRelay
{
public:
    FakeRelay() : server (configuration()), url ("ws://127.0.0.1:" + std::to_string (server.port()) + "/ws/publish?v=1")
    {
        server.onClient ([this] (std::shared_ptr<rtc::WebSocket> client) {
            std::shared_ptr<rtc::WebSocket> previous; // destroyed after unlocking: that waits for callbacks
            {
                const std::scoped_lock lock (mutex);
                previous = std::exchange (plugin, client);
            }
            client->onOpen ([this, weak = std::weak_ptr (client)] {
                ++connections;
                if (auto c = weak.lock())
                    c->send (std::string (R"({"type":"welcome","listeners":["phone"],"iceServers":[{"urls":"stun:127.0.0.1:9"}]})"));
            });
            client->onMessage ([this, weak = std::weak_ptr (client)] (rtc::message_variant data) {
                const auto* text = std::get_if<std::string> (&data);
                if (text == nullptr)
                    return;
                const auto message = json::parse (*text);
                if (message["type"].toString() == "signal")
                    onSignal (message["data"]);
                else if (answersPings)
                    if (auto c = weak.lock())
                        c->send (std::string (R"({"type":"pong"})"));
            });
        });
    }

    ~FakeRelay()
    {
        server.stop();
        dropPlugin();
        replacePhone (nullptr);
    }

    void dropPlugin()
    {
        std::shared_ptr<rtc::WebSocket> client;
        {
            const std::scoped_lock lock (mutex);
            client = std::exchange (plugin, nullptr);
        }
        if (client != nullptr)
            client->forceClose();
    }

    std::atomic<bool> answersPings { true };
    std::atomic<bool> phoneTakesOffers { true };
    std::atomic<int> connections { 0 };
    std::atomic<int> offers { 0 };
    std::atomic<int> packets { 0 }; // audio packets the phone received

private:
    static rtc::WebSocketServer::Configuration configuration()
    {
        rtc::WebSocketServer::Configuration config;
        config.port = 0; // any free one
        config.bindAddress = "127.0.0.1";
        return config;
    }

    void replacePhone (std::shared_ptr<rtc::PeerConnection> next)
    {
        {
            const std::scoped_lock lock (mutex);
            std::swap (phone, next);
        }
        if (next != nullptr)
            next->close();
    }

    // Only called by the plugin connection's thread.
    void onSignal (const juce::var& data)
    {
        if (const auto description = data["description"]; description.isObject())
        {
            ++offers;
            if (! phoneTakesOffers)
                return;
            replacePhone (std::make_shared<rtc::PeerConnection>());
            phone->onLocalDescription ([this] (rtc::Description answer) {
                reply (json::object ({ { "description", json::object ({ { "type", "answer" }, { "sdp", juce::String (std::string (answer)) } }) } }));
            });
            phone->onLocalCandidate ([this] (rtc::Candidate candidate) {
                reply (json::object ({ { "candidate", json::object ({ { "candidate", juce::String (candidate.candidate()) },
                                                                       { "mid", juce::String (candidate.mid()) } }) } }));
            });
            phone->onTrack ([this] (std::shared_ptr<rtc::Track> received) {
                received->onMessage ([this] (rtc::message_variant) { ++packets; });
                track = received;
            });
            phone->setRemoteDescription (rtc::Description (description["sdp"].toString().toStdString(), "offer"));
        }
        else if (phoneTakesOffers && phone != nullptr)
        {
            const auto candidate = data["candidate"];
            phone->addRemoteCandidate (rtc::Candidate (candidate["candidate"].toString().toStdString(), candidate["mid"].toString().toStdString()));
        }
    }

    void reply (const juce::var& data)
    {
        std::shared_ptr<rtc::WebSocket> client;
        {
            const std::scoped_lock lock (mutex);
            client = plugin;
        }
        if (client != nullptr && client->isOpen())
            client->send (json::toString (json::object ({ { "type", "signal" }, { "from", "phone" }, { "data", data } })));
    }

    std::mutex mutex; // guards `plugin` and `phone`; never call into libdatachannel while holding it
    std::shared_ptr<rtc::WebSocket> plugin;
    std::shared_ptr<rtc::PeerConnection> phone;
    std::shared_ptr<rtc::Track> track;
    rtc::WebSocketServer server;

public:
    const std::string url;
};

// Internet mode: audio must survive a lost relay connection.
bool relayTest()
{
    using namespace std::chrono_literals;
    using State = Broadcaster::State;
    FakeRelay relay;
    Broadcaster broadcaster;

    std::atomic<bool> sending { true };
    std::atomic<int> sent { 0 };
    std::thread audio ([&] {
        const uint8_t packet[] { 0xfc, 0xff, 0xfe }; // an Opus frame of silence
        for (double time = 0.0; sending; time += 0.02)
        {
            broadcaster.sendAudio (packet, sizeof (packet), time);
            ++sent;
            std::this_thread::sleep_for (20ms);
        }
    });
    auto playing = [&] { return broadcaster.getStatus().listenersConnected == 1; };
    auto online = [&] { return broadcaster.getStatus().state == State::Online; };
    // Counts packets instead of time: CI machines can be slow.
    auto sendTen = [&] {
        const int before = sent;
        return eventually (10s, [&] { return sent >= before + 10; });
    };
    auto audioArrives = [&] {
        const int before = relay.packets;
        return sendTen() && eventually (2s, [&] { return relay.packets >= before + 8; });
    };
    auto audioStopped = [&] {
        const int before = relay.packets;
        return sendTen() && relay.packets == before;
    };

    broadcaster.startRelay (relay.url, 128000);
    bool ok = check ("relay connection", eventually (10s, online) && eventually (10s, playing) && audioArrives());

    // The current listener page ignores offers while audio arrives.
    relay.phoneTakesOffers = false;
    relay.dropPlugin();
    ok &= check ("relay lost", eventually (5s, [&] { return ! online(); }));
    ok &= check ("audio while the relay is gone", playing() && audioArrives());
    ok &= check ("relay reconnect", eventually (10s, online) && eventually (5s, [&] { return relay.offers == 2; }));
    ok &= check ("audio after the reconnect", playing() && audioArrives());

    // Pages up to 0.2.1 take the new offer.
    relay.phoneTakesOffers = true;
    relay.dropPlugin();
    ok &= check ("new connection takes over", eventually (10s, [&] { return relay.offers == 3; })
                                                  && eventually (10s, audioArrives) && playing()
                                                  && broadcaster.getStatus().listenersJoined == 1);

    const auto start = std::chrono::steady_clock::now();
    broadcaster.stop();
    const bool quick = std::chrono::steady_clock::now() - start < 500ms;
    std::this_thread::sleep_for (200ms);
    ok &= check ("relay stop", quick && broadcaster.getStatus().listenersJoined == 0 && audioStopped());

    sending = false;
    audio.join();
    return ok;
}

// A connection that is dead without having been closed must be noticed.
bool silentRelayTest()
{
    using namespace std::chrono_literals;
    FakeRelay relay;
    relay.answersPings = false;
    Broadcaster broadcaster;
    broadcaster.startRelay (relay.url, 128000);
    return check ("silent relay noticed", eventually (40s, [&] { return relay.connections >= 2; }));
}

// Plug-ins removed at any moment of connecting, as when a project is closed.
// This relay does not use libdatachannel, so the plug-in is its last user and
// has to shut it down.
bool relayShutdownTest()
{
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;

    httplib::Server relay;
    relay.WebSocket ("/ws/publish", [] (const httplib::Request&, httplib::ws::WebSocket& plugin) {
        plugin.send (R"({"type":"welcome","listeners":["phone"],"iceServers":[]})");
        for (std::string message; plugin.read (message);) {}
    });
    const int port = relay.bind_to_any_port ("127.0.0.1");
    std::thread server ([&] { relay.listen_after_bind(); });
    relay.wait_until_ready();

    auto slowest = Clock::duration::zero();
    auto removeAfter = [&] (const std::string& url, std::chrono::milliseconds delay) {
        auto broadcaster = std::make_unique<Broadcaster>();
        broadcaster->startRelay (url, 128000);
        std::this_thread::sleep_for (delay);
        const auto start = Clock::now();
        broadcaster.reset();
        slowest = std::max (slowest, Clock::now() - start);
    };
    for (int i = 0; i < 20; ++i)
        removeAfter ("ws://127.0.0.1:" + std::to_string (port) + "/ws/publish", i * 20ms);
    for (int i = 0; i < 5; ++i)
        removeAfter ("ws://192.0.2.1:9/", i * 100ms); // never answers

    relay.stop();
    server.join();
    std::cout << "slowest removal: " << std::chrono::duration<double> (slowest).count() << " s\n";
    return check ("relay shutdown", slowest < 1s);
}

// Presets: a saved preset brings back exactly the same link and settings.
bool presetTest()
{
    const juce::TemporaryFile folder;
    const PresetStore store (folder.getFile());

    Preset preset;
    preset.name = juce::String::fromUTF8 ("Bühne / Links");
    preset.key = generatePublishKey();
    preset.local = false;
    preset.server = "https://relay.example.com";
    preset.password = "p\"w";
    preset.localPort = 47801;
    preset.localAddress = "192.168.1.20";
    preset.linkAddress = "192.168.1.20";
    preset.bitrateKbps = 192;

    auto mutableStore = store;
    bool ok = check ("preset save", mutableStore.save (preset) && mutableStore.list().size() == 1);
    const auto loaded = store.find (juce::String::fromUTF8 ("BüHNE / LINKS")); // names match ignoring (ASCII) case
    ok &= check ("preset load", loaded && loaded->sameSettings (preset) && loaded->name == preset.name
                                    && listenIdForKey (loaded->key) == listenIdForKey (preset.key));
    ok &= check ("preset by key", store.findByKey (preset.key).has_value());

    auto renamed = preset;
    renamed.bitrateKbps = 64;
    renamed.name = juce::String::fromUTF8 ("bühne / links"); // same name, other case: replaced
    ok &= check ("preset replace", mutableStore.save (renamed) && mutableStore.list().size() == 1
                                       && mutableStore.list().front().bitrateKbps == 64);

    const bool rejected = ! Preset::fromJson ("{\"format\":\"audiotrackcast-preset\",\"version\":1,\"name\":\"x\",\"key\":\"short\"}")
                       && ! Preset::fromJson ("not json") && ! Preset::fromJson ("{}");
    ok &= check ("preset validation", rejected);

    ok &= check ("preset delete", mutableStore.remove (preset.name) && mutableStore.list().empty());
    folder.getFile().deleteRecursively();
    return ok;
}
bool keyTest()
{
    // Must match relay/test/protocol.test.mjs.
    bool ok = check ("listen id", listenIdForKey ("audiotrackcast-test-key") == "sHAUd-vlpW0nbiqTD1AO4Q");
    ok &= check ("key generation", isValidPublishKey (generatePublishKey()));
    ok &= check ("publish url", publishSocketUrl ("relay.example.com/", "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", "p w")
                                    == "wss://relay.example.com/ws/publish?v=1&key=AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA&pass=p%20w");
    const auto code = parseRelayInput ("https://relay.example.com/#abc%20def");
    const auto plain = parseRelayInput ("relay.example.com");
    ok &= check ("connect code", code.server == "https://relay.example.com/" && code.password == "abc def" && code.hasPassword
                                     && plain.server == "relay.example.com" && ! plain.hasPassword);
    return ok;
}
} // namespace

int selfTest (const juce::String& only)
{
    const std::pair<const char*, bool (*)()> tests[] {
        { "keys", keyTest },
        { "presets", presetTest },
        { "rates", sampleRateTest },
        { "local", localModeTest },
        { "audience", audienceTest },
        { "relay", relayTest },
        { "shutdown", relayShutdownTest },
        { "silence", silentRelayTest }, // takes 25 s
    };

    bool ok = true, found = false;
    for (const auto& [name, test] : tests)
    {
        if (only.isEmpty() || only == name)
        {
            found = true;
            ok &= test();
        }
    }
    return ok && found ? 0 : 1;
}
