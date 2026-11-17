// SPDX-License-Identifier: AGPL-3.0-or-later
#include "OpusStreamEncoder.h"

#include <opus.h>

namespace audiotrackcast
{
namespace
{
constexpr int stagingCapacity = 16384;  // input samples per channel
constexpr int interpolatorMargin = 64;  // keep a few input samples ahead of the resampler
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
    reset();
}

void OpusStreamEncoder::reset()
{
    for (auto& interpolator : interpolators)
        interpolator.reset();
    stagingCount = 0;
    frameCount = 0;
    opus_encoder_ctl (encoder, OPUS_RESET_STATE);
}

void OpusStreamEncoder::push (const float* left, const float* right, int numSamples)
{
    // Feed in chunks that always fit the staging buffer.
    while (numSamples > 0)
    {
        const int chunk = juce::jmin (numSamples, stagingCapacity / 2);
        appendResampled (left, right, chunk);
        left += chunk;
        right += chunk;
        numSamples -= chunk;
    }
}

void OpusStreamEncoder::appendResampled (const float* left, const float* right, int numSamples)
{
    const float* inputs[channels] = { left, right };

    if (std::abs (inputRate - sampleRate) < 0.5)
    {
        // No resampling needed: copy straight into the frame.
        int offset = 0;
        while (offset < numSamples)
        {
            const int count = juce::jmin (numSamples - offset, frameSize - frameCount);
            for (int i = 0; i < count; ++i)
                for (int ch = 0; ch < channels; ++ch)
                    frame[(size_t) ((frameCount + i) * channels + ch)] = inputs[ch][offset + i];
            frameCount += count;
            offset += count;
            encodeReadyFrames();
        }
        return;
    }

    for (int ch = 0; ch < channels; ++ch)
        std::copy (inputs[ch], inputs[ch] + numSamples, staging[ch].begin() + stagingCount);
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

    int offset = 0;
    while (offset < numOut)
    {
        const int count = juce::jmin (numOut - offset, frameSize - frameCount);
        for (int i = 0; i < count; ++i)
            for (int ch = 0; ch < channels; ++ch)
                frame[(size_t) ((frameCount + i) * channels + ch)] = resampled[ch][(size_t) (offset + i)];
        frameCount += count;
        offset += count;
        encodeReadyFrames();
    }
}

void OpusStreamEncoder::encodeReadyFrames()
{
    if (frameCount < frameSize)
        return;

    const auto bytes = opus_encode_float (encoder, frame.data(), frameSize, packet.data(), (opus_int32) packet.size());
    frameCount = 0;
    if (bytes > 0 && onPacket)
        onPacket (packet.data(), (size_t) bytes);
}
} // namespace audiotrackcast
