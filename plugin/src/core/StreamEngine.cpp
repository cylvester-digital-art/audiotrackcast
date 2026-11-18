// SPDX-License-Identifier: AGPL-3.0-or-later
#include "StreamEngine.h"

#include "OpusStreamEncoder.h"
#include "StreamKey.h"

#include <chrono>

namespace audiotrackcast
{
namespace
{
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr int chunkSize = 4096;
constexpr double maxBacklogSeconds = 0.25; // older audio is dropped to keep latency low
constexpr auto silenceAfter = 100ms;       // host stopped processing → send silence
} // namespace

StreamEngine::StreamEngine()
{
    fifoBuffer.clear();
    worker = std::thread ([this] { run(); });
}

StreamEngine::~StreamEngine()
{
    quit = true;
    wake.notify_all();
    worker.join();
}

void StreamEngine::prepare (double hostSampleRate)
{
    if (hostSampleRate > 0.0)
        hostRate = hostSampleRate;
}

void StreamEngine::configure (const Config& config)
{
    const std::scoped_lock lock (configMutex);
    if (config == current)
        return;
    current = config;

    transmitting = config.transmit;
    bitrate = config.bitrate;

    // Local mode keeps its web server running while not transmitting, so
    // phones that already have the page see "not live yet".
    if (config.local)
    {
        broadcaster.startLocal (listenIdForKey (config.key), config.localPort, config.transmit, config.bitrate);
        return;
    }

    const auto url = publishSocketUrl (config.server, config.key, config.password);
    if (config.transmit && url.isNotEmpty())
        broadcaster.startRelay (url, config.bitrate);
    else
        broadcaster.stop();
}

void StreamEngine::pushAudio (const float* const* channels, int numChannels, int numSamples) noexcept
{
    if (numChannels <= 0 || numSamples <= 0)
        return;

    float peak = 0.0f;
    for (int ch = 0; ch < juce::jmin (numChannels, 2); ++ch)
        for (int i = 0; i < numSamples; ++i)
            peak = juce::jmax (peak, std::abs (channels[ch][i]));
    inputLevel = peak;

    if (! transmitting)
        return;

    const float* left = channels[0];
    const float* right = numChannels > 1 ? channels[1] : channels[0];

    // If the worker fell behind and the FIFO is full, the overflow is dropped.
    const auto scope = fifo.write (numSamples);
    if (scope.blockSize1 > 0)
    {
        fifoBuffer.copyFrom (0, scope.startIndex1, left, scope.blockSize1);
        fifoBuffer.copyFrom (1, scope.startIndex1, right, scope.blockSize1);
    }
    if (scope.blockSize2 > 0)
    {
        fifoBuffer.copyFrom (0, scope.startIndex2, left + scope.blockSize1, scope.blockSize2);
        fifoBuffer.copyFrom (1, scope.startIndex2, right + scope.blockSize1, scope.blockSize2);
    }
}

void StreamEngine::run()
{
    OpusStreamEncoder encoder;
    double packetTime = 0.0;
    encoder.setPacketCallback ([&] (const uint8_t* data, size_t size) {
        broadcaster.sendAudio (data, size, packetTime);
        packetTime += OpusStreamEncoder::frameSeconds;
    });

    std::vector<float> left (chunkSize), right (chunkSize), silence (chunkSize, 0.0f);
    double rate = 0.0;
    int currentBitrate = 0;
    auto lastAudio = Clock::now();
    auto silenceClock = lastAudio;

    while (! quit)
    {
        {
            std::unique_lock lock (wakeMutex);
            wake.wait_for (lock, 5ms);
        }
        if (quit)
            break;

        if (const double newRate = hostRate; std::abs (newRate - rate) > 0.5)
        {
            rate = newRate;
            encoder.setInputSampleRate (rate);
        }
        if (const int newBitrate = bitrate; newBitrate != currentBitrate)
        {
            currentBitrate = newBitrate;
            encoder.setBitrate (newBitrate);
        }

        const auto now = Clock::now();
        int available = fifo.getNumReady();

        if (! transmitting)
        {
            fifo.read (available); // discard
            lastAudio = silenceClock = now;
            continue;
        }

        const int maxBacklog = (int) (rate * maxBacklogSeconds);
        if (available > maxBacklog)
        {
            fifo.read (available - maxBacklog); // discard oldest
            available = maxBacklog;
        }

        if (available > 0)
        {
            while (available > 0)
            {
                const int count = juce::jmin (available, chunkSize);
                const auto scope = fifo.read (count);
                if (scope.blockSize1 > 0)
                {
                    std::copy_n (fifoBuffer.getReadPointer (0, scope.startIndex1), scope.blockSize1, left.begin());
                    std::copy_n (fifoBuffer.getReadPointer (1, scope.startIndex1), scope.blockSize1, right.begin());
                }
                if (scope.blockSize2 > 0)
                {
                    std::copy_n (fifoBuffer.getReadPointer (0, scope.startIndex2), scope.blockSize2, left.begin() + scope.blockSize1);
                    std::copy_n (fifoBuffer.getReadPointer (1, scope.startIndex2), scope.blockSize2, right.begin() + scope.blockSize1);
                }
                encoder.push (left.data(), right.data(), count);
                available -= count;
            }
            lastAudio = silenceClock = now;
        }
        else if (now - lastAudio > silenceAfter)
        {
            // The host stopped calling processBlock (transport stopped, track
            // idle). Keep the stream running in real time with silence so
            // phones stay connected and do not rebuffer.
            const int samplesPerFrame = (int) std::lround (rate * OpusStreamEncoder::frameSeconds);
            while (now - silenceClock >= 20ms)
            {
                encoder.push (silence.data(), silence.data(), juce::jmin (samplesPerFrame, chunkSize));
                silenceClock += 20ms;
            }
        }
    }
}
} // namespace audiotrackcast
