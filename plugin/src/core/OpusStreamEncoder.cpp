// SPDX-License-Identifier: AGPL-3.0-or-later
#include "OpusStreamEncoder.h"

#include <opus.h>

#include <cmath>

namespace audiotrackcast
{
namespace
{
constexpr int stagingCapacity = 16384;  // input samples per channel
constexpr int maxChunk = stagingCapacity / 2;
constexpr int interpolatorMargin = 64;  // keep a few input samples ahead of the resampler

// Kaiser-windowed sinc low-pass: flat to 20 kHz (where Opus stops anyway),
// 80 dB down from 28 kHz, which is what would alias to below 20 kHz.
std::vector<float> designLowPass (double inputRate)
{
    constexpr double passband = 20000.0, stopband = 28000.0, attenuationDb = 80.0;
    const double beta = 0.1102 * (attenuationDb - 8.7);
    const int half = (int) std::ceil ((attenuationDb - 7.95) / (14.36 * (stopband - passband) / inputRate) / 2.0);

    // Modified Bessel function I0 (std::cyl_bessel_i is missing in libc++).
    auto bessel = [] (double x) {
        double sum = 1.0, term = 1.0;
        for (int k = 1; term > sum * 1.0e-12; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    };

    const double cutoff = (passband + stopband) / inputRate; // relative to Nyquist
    std::vector<double> taps;
    double total = 0.0;
    for (int n = -half; n <= half; ++n)
    {
        const double x = juce::MathConstants<double>::pi * cutoff * n;
        const double position = (double) n / half;
        taps.push_back ((n == 0 ? 1.0 : std::sin (x) / x) * bessel (beta * std::sqrt (1.0 - position * position)));
        total += taps.back();
    }

    std::vector<float> result;
    for (const double tap : taps)
        result.push_back ((float) (tap / total)); // unity gain at DC
    return result;
}
} // namespace

OpusStreamEncoder::OpusStreamEncoder()
{
    int error = 0;
    encoder = opus_encoder_create (sampleRate, channels, OPUS_APPLICATION_AUDIO, &error);
    jassert (error == OPUS_OK && encoder != nullptr);

    opus_encoder_ctl (encoder, OPUS_SET_SIGNAL (OPUS_SIGNAL_MUSIC));
    opus_encoder_ctl (encoder, OPUS_SET_COMPLEXITY (8));
    opus_encoder_ctl (encoder, OPUS_SET_VBR (1));
    // In-band FEC lets receivers recover single lost UDP packets.
    opus_encoder_ctl (encoder, OPUS_SET_INBAND_FEC (1));
    opus_encoder_ctl (encoder, OPUS_SET_PACKET_LOSS_PERC (5));
    setBitrate (128000);

    for (auto& buffer : staging)
        buffer.assign (stagingCapacity, 0.0f);
    for (auto& buffer : resampled)
        buffer.assign (stagingCapacity, 0.0f);
    frame.assign (frameSize * channels, 0.0f);
    packet.assign (4000, 0);
}

OpusStreamEncoder::~OpusStreamEncoder()
{
    if (encoder != nullptr)
        opus_encoder_destroy (encoder);
}

void OpusStreamEncoder::setBitrate (int bitsPerSecond)
{
    opus_encoder_ctl (encoder, OPUS_SET_BITRATE (juce::jlimit (32000, 320000, bitsPerSecond)));
}

void OpusStreamEncoder::setInputSampleRate (double rate)
{
    if (rate <= 0.0)
        return;
    inputRate = rate;
    lowPass = rate > sampleRate + 0.5 ? designLowPass (rate) : std::vector<float>();
    reset();
}

void OpusStreamEncoder::reset()
{
    for (auto& interpolator : interpolators)
        interpolator.reset();
    for (auto& buffer : filterInput)
        buffer.assign (lowPass.empty() ? 0 : lowPass.size() - 1 + (size_t) maxChunk, 0.0f);
    stagingCount = 0;
    frameCount = 0;
    opus_encoder_ctl (encoder, OPUS_RESET_STATE);
}

void OpusStreamEncoder::push (const float* left, const float* right, int numSamples)
{
    // Feed in chunks that always fit the staging buffer.
    for (int offset = 0; offset < numSamples; offset += maxChunk)
    {
        const float* inputs[channels] = { left + offset, right + offset };
        const int count = juce::jmin (numSamples - offset, maxChunk);
        if (std::abs (inputRate - sampleRate) < 0.5)
            appendToFrame (inputs, count);
        else
            appendResampled (inputs, count);
    }
}

void OpusStreamEncoder::appendResampled (const float* const* inputs, int numSamples)
{
    for (int ch = 0; ch < channels; ++ch)
        stage (ch, inputs[ch], numSamples);
    stagingCount += numSamples;

    const double ratio = inputRate / sampleRate;
    const int numOut = juce::jmin ((int) ((stagingCount - interpolatorMargin) / ratio), stagingCapacity);
    if (numOut <= 0)
        return;

    int consumed = 0;
    for (int ch = 0; ch < channels; ++ch)
        consumed = interpolators[ch].process (ratio, staging[ch].data(), resampled[ch].data(), numOut);

    for (int ch = 0; ch < channels; ++ch)
        std::move (staging[ch].begin() + consumed, staging[ch].begin() + stagingCount, staging[ch].begin());
    stagingCount -= consumed;

    const float* outputs[channels] = { resampled[0].data(), resampled[1].data() };
    appendToFrame (outputs, numOut);
}

// Copies one channel to the end of its staging buffer, low-passed if needed.
void OpusStreamEncoder::stage (int channel, const float* input, int numSamples)
{
    float* output = staging[channel].data() + stagingCount;
    if (lowPass.empty())
    {
        std::copy_n (input, numSamples, output);
        return;
    }

    auto& history = filterInput[channel];
    const auto overlap = lowPass.size() - 1;
    std::copy_n (input, numSamples, history.begin() + (std::ptrdiff_t) overlap);

    std::fill_n (output, numSamples, 0.0f);
    for (size_t tap = 0; tap < lowPass.size(); ++tap)
        juce::FloatVectorOperations::addWithMultiply (output, history.data() + tap, lowPass[tap], numSamples);

    std::copy_n (history.begin() + numSamples, overlap, history.begin());
}

void OpusStreamEncoder::appendToFrame (const float* const* samples, int numSamples)
{
    for (int offset = 0; offset < numSamples;)
    {
        const int count = juce::jmin (numSamples - offset, frameSize - frameCount);
        for (int i = 0; i < count; ++i)
            for (int ch = 0; ch < channels; ++ch)
                frame[(size_t) ((frameCount + i) * channels + ch)] = samples[ch][offset + i];
        frameCount += count;
        offset += count;
        if (frameCount == frameSize)
            encodeFrame();
    }
}

void OpusStreamEncoder::encodeFrame()
{
    const auto bytes = opus_encode_float (encoder, frame.data(), frameSize, packet.data(), (opus_int32) packet.size());
    frameCount = 0;
    if (bytes > 0 && onPacket)
        onPacket (packet.data(), (size_t) bytes);
}
} // namespace audiotrackcast
