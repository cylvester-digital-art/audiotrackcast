// SPDX-License-Identifier: AGPL-3.0-or-later
// audiotrackcast-cli: streams a stereo test tone (440 Hz left, 660 Hz right) or an
// audio file through the same engine as the plugin. For testing the relay,
// Local mode and phones without a DAW.
//
//   audiotrackcast-cli --server http://localhost:8787 [--password PW]   (Internet mode)
//   audiotrackcast-cli --local [--port 47800]                         (Local mode)
//       [--key KEY] [--file song.wav] [--seconds 30] [--rate 44100] [--bitrate 128000]
//   audiotrackcast-cli --selftest [group]

#include "SelfTest.h"

#include "core/NetworkAddresses.h"
#include "core/StreamEngine.h"
#include "core/StreamKey.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <rtc/rtc.hpp>

#include <chrono>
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
} // namespace

int main (int argc, char* argv[])
{
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));

    if (args.contains ("--selftest"))
        return selfTest (argument (args, "--selftest"));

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
