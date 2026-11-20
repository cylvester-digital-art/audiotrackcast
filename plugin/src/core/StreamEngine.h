// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Broadcaster.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace audiotrackcast
{
// Audio thread → lock-free FIFO → worker thread (resample, Opus, send).
//
// pushAudio() is the only real-time call: it copies samples and never locks,
// allocates or touches the network.
class StreamEngine
{
public:
    struct Config
    {
        bool transmit = false;
        bool local = false;     // Local mode: phones on this network, no relay
        int localPort = 47800;  // Local mode: web server port
        juce::String server;    // Internet mode: relay address
        juce::String key;
        juce::String password;
        int bitrate = 128000;

        bool operator== (const Config&) const = default;
    };

    StreamEngine();
    ~StreamEngine();

    // Message thread (or any non-audio thread).
    void prepare (double hostSampleRate);
    void configure (const Config& config);
    Broadcaster::Status getStatus() const { return broadcaster.getStatus(); }
    // Input meter: the highest sample of a channel (0 = left, 1 = right)
    // since the last call, so no peak between two screen updates is missed.
    float takePeak (int channel) noexcept { return peaks[channel & 1].exchange (0.0f); }
    // True once if a sample reached full scale (0 dBFS) since the last call.
    bool takeClipped() noexcept { return clipped.exchange (false); }

    // Audio thread. Mono input is sent to both channels.
    void pushAudio (const float* const* channels, int numChannels, int numSamples) noexcept;

private:
    void run();

    static constexpr int fifoSize = 1 << 19; // ~2.7 s at 192 kHz

    juce::AbstractFifo fifo { fifoSize };
    juce::AudioBuffer<float> fifoBuffer { 2, fifoSize };
    std::atomic<double> hostRate { 48000.0 };
    std::atomic<bool> transmitting { false };
    std::atomic<int> bitrate { 128000 };
    std::atomic<float> peaks[2] { 0.0f, 0.0f };
    std::atomic<bool> clipped { false };

    Broadcaster broadcaster;
    Config current;
    std::mutex configMutex;

    std::thread worker;
    std::atomic<bool> quit { false };
    std::mutex wakeMutex;
    std::condition_variable wake;
};
} // namespace audiotrackcast
