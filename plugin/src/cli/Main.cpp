// SPDX-License-Identifier: AGPL-3.0-or-later
// audiotrackcast-cli: streams a stereo test tone (440 Hz left, 660 Hz right) or an
// audio file through the same engine as the plugin. For testing the relay,
// Local mode and phones without a DAW.
//
//   audiotrackcast-cli --server http://localhost:8787 [--password PW]   (Internet mode)
//   audiotrackcast-cli --local [--port 47800]                         (Local mode)
//       [--key KEY] [--file song.wav] [--seconds 30] [--rate 44100] [--bitrate 128000]
//   audiotrackcast-cli --selftest

// Before JUCE: on Windows, httplib.h must include winsock2.h before windows.h.
#include <httplib.h>

#include "core/NetworkAddresses.h"
#include "core/Preset.h"
#include "core/StreamEngine.h"
#include "core/StreamKey.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <rtc/rtc.hpp>

#include <chrono>
#include <future>
#include <iostream>
#include <thread>

using namespace audiotrackcast;

namespace
{
juce::String argument (const juce::StringArray& args, const juce::String& name, const juce::String& fallback = {})
{
    const auto index = args.indexOf (name);
    return index >= 0 && index + 1 < args.size() ? args[index + 1] : fallback;
}

const char* stateName (Broadcaster::State state)
{
    switch (state)
    {
        case Broadcaster::State::Off:        return "off";
        case Broadcaster::State::Connecting: return "connecting";
        case Broadcaster::State::Online:     return "online";
        case Broadcaster::State::Replaced:   return "replaced";
        case Broadcaster::State::Rejected:   return "rejected";
    }
    return "?";
}

bool check (const char* name, bool ok)
{
    std::cout << name << ": " << (ok ? "ok" : "FAILED") << "\n" << std::flush;
    return ok;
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

int selfTest()
{
    // Must match relay/test/protocol.test.mjs.
    const auto id = listenIdForKey ("audiotrackcast-test-key");
    const bool keyOk = isValidPublishKey (generatePublishKey());
    const bool urlOk = publishSocketUrl ("relay.example.com/", "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", "p w")
                    == "wss://relay.example.com/ws/publish?v=1&key=AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA&pass=p%20w";
    const auto code = parseRelayInput ("https://relay.example.com/#abc%20def");
    const auto plain = parseRelayInput ("relay.example.com");
    const bool codeOk = code.server == "https://relay.example.com/" && code.password == "abc def" && code.hasPassword
                     && plain.server == "relay.example.com" && ! plain.hasPassword;
    std::cout << "listen id: " << id << (id == "sHAUd-vlpW0nbiqTD1AO4Q" ? " (ok)" : " (MISMATCH)") << "\n"
              << "key generation: " << (keyOk ? "ok" : "FAILED") << "\n"
              << "publish url: " << (urlOk ? "ok" : "FAILED") << "\n"
              << "connect code: " << (codeOk ? "ok" : "FAILED") << "\n";
    const bool presetOk = presetTest();
    const bool localOk = localModeTest();
    return id == "sHAUd-vlpW0nbiqTD1AO4Q" && keyOk && urlOk && codeOk && presetOk && localOk ? 0 : 1;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));

    if (args.contains ("--selftest"))
        return selfTest();

    // --server also accepts a connect code (address#password).
    const bool local = args.contains ("--local");
    const auto relay = parseRelayInput (argument (args, "--server"));
    const auto server = relay.server;
    if (! local && normaliseServerUrl (server).isEmpty())
    {
        std::cerr << "usage: audiotrackcast-cli (--server URL [--password PW] | --local [--port N])\n"
                     "                          [--key KEY] [--file PATH] [--seconds N] [--rate HZ] [--bitrate BPS]\n";
        return 2;
    }

    if (args.contains ("--verbose"))
        rtc::InitLogger (rtc::LogLevel::Info);
    else
        rtc::InitLogger (rtc::LogLevel::Warning);

    auto key = argument (args, "--key");
    if (! isValidPublishKey (key))
        key = generatePublishKey();

    const double seconds = argument (args, "--seconds", "0").getDoubleValue();
    double rate = argument (args, "--rate", "44100").getDoubleValue();

    std::unique_ptr<juce::AudioFormatReader> reader;
    if (const auto path = argument (args, "--file"); path.isNotEmpty())
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        reader.reset (formats.createReaderFor (juce::File::getCurrentWorkingDirectory().getChildFile (path)));
        if (reader == nullptr)
        {
            std::cerr << "cannot read " << path << "\n";
            return 2;
        }
        rate = reader->sampleRate;
    }

    StreamEngine engine;
    engine.prepare (rate);

    StreamEngine::Config config;
    config.transmit = true;
    config.local = local;
    config.localPort = argument (args, "--port", "47800").getIntValue();
    config.server = server;
    config.key = key;
    config.password = relay.hasPassword ? relay.password : argument (args, "--password");
    config.bitrate = argument (args, "--bitrate", "128000").getIntValue();
    engine.configure (config);

    std::cout << "key:    " << key << "\n";
    if (local)
    {
        const int port = engine.getStatus().localPort;
        for (const auto& lan : findLanAddresses())
            std::cout << "listen: " << localListenUrl (lan.address, port, key) << "  (" << lan.interfaceName << ")\n";
        std::cout << "listen: " << localListenUrl ("127.0.0.1", port, key) << "  (this computer)\n";
    }
    else
    {
        std::cout << "listen: " << listenUrl (server, key) << "\n";
    }
    std::cout
              << "source: " << (reader ? "file" : "440 Hz left / 660 Hz right") << " at " << rate << " Hz\n"
              << std::flush;

    // Feed 10 ms blocks in real time, like a DAW would.
    const int block = (int) std::lround (rate / 100.0);
    juce::AudioBuffer<float> buffer (2, block);
    juce::int64 position = 0;
    const auto start = std::chrono::steady_clock::now();
    auto lastPrint = start;

    for (int n = 0;; ++n)
    {
        if (reader)
        {
            buffer.clear();
            reader->read (&buffer, 0, block, position % reader->lengthInSamples, true, true);
        }
        else
        {
            for (int i = 0; i < block; ++i)
            {
                const auto t = (double) (position + i) / rate;
                buffer.setSample (0, i, 0.05f * (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * t));
                buffer.setSample (1, i, 0.05f * (float) std::sin (juce::MathConstants<double>::twoPi * 660.0 * t));
            }
        }
        engine.pushAudio (buffer.getArrayOfReadPointers(), 2, block);
        position += block;

        const auto now = std::chrono::steady_clock::now();
        if (now - lastPrint >= std::chrono::seconds (1))
        {
            lastPrint = now;
            const auto status = engine.getStatus();
            std::cout << "[" << (int) std::chrono::duration<double> (now - start).count() << "s] " << stateName (status.state)
                      << ", listeners " << status.listenersConnected << "/" << status.listenersJoined
                      << (status.message.isNotEmpty() ? " - " + status.message : juce::String()) << "\n"
                      << std::flush;
        }

        if (seconds > 0 && now - start >= std::chrono::duration<double> (seconds))
            break;
        std::this_thread::sleep_until (start + std::chrono::milliseconds (10 * (n + 1)));
    }
    return 0;
}
