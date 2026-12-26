// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <functional>
#include <vector>

struct OpusEncoder;

namespace audiotrackcast
{
// Resamples stereo audio from the host rate to 48 kHz and encodes it into
// 20 ms Opus packets. Not real-time safe: runs on the engine's worker thread.
class OpusStreamEncoder
{
public:
    static constexpr int sampleRate = 48000;
    static constexpr int channels = 2;
    static constexpr int frameSize = 960; // 20 ms at 48 kHz
    static constexpr double frameSeconds = 0.020;

    // Called once per encoded packet.
    using PacketCallback = std::function<void (const uint8_t* data, size_t size)>;

    OpusStreamEncoder();
    ~OpusStreamEncoder();

    void setPacketCallback (PacketCallback callback) { onPacket = std::move (callback); }
    void setBitrate (int bitsPerSecond);
    void setInputSampleRate (double rate);

    // Pushes audio at the input sample rate.
    void push (const float* left, const float* right, int numSamples);
    void reset();

private:
    void appendResampled (const float* const* inputs, int numSamples);
    void stage (int channel, const float* input, int numSamples);
    void appendToFrame (const float* const* samples, int numSamples);
    void encodeFrame();

    OpusEncoder* encoder = nullptr;
    PacketCallback onPacket;
    double inputRate = 48000.0;

    // Host rates above 48 kHz: removes what 48 kHz cannot carry before
    // resampling. The interpolator does not filter; without this, ultrasonic
    // content would fold back into the audible range.
    std::vector<float> lowPass;               // FIR taps, empty = not needed
    std::vector<float> filterInput[channels]; // last taps-1 samples, then the new chunk

    juce::WindowedSincInterpolator interpolators[channels];
    std::vector<float> staging[channels];  // input-rate samples awaiting resampling
    int stagingCount = 0;
    std::vector<float> resampled[channels];
    std::vector<float> frame;              // interleaved 48 kHz samples awaiting encoding
    int frameCount = 0;
    std::vector<uint8_t> packet;
};
} // namespace audiotrackcast
