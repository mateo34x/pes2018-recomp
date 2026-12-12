// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <bit>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <span>

namespace apu::pcm
{
    static_assert(sizeof(float) == sizeof(uint32_t));
    inline constexpr uint32_t Frequency = 48000;
    inline constexpr size_t Channels = 6;
    inline constexpr size_t SamplesPerChannel = 256;
    inline constexpr size_t FrameFloats = Channels * SamplesPerChannel;
    inline constexpr size_t FrameBytes = FrameFloats * sizeof(float);

    struct Stereo { float left; float right; };

    // Console channel order is L, R, C, LFE, Ls, Rs.
    inline Stereo Downmix(const float* channels)
    {
        constexpr float surround = 0.7071f;
        const auto sample = [](float value) { return std::isfinite(value) ? value : 0.0f; };
        const float centre = surround * sample(channels[2]);
        const float lfe = 0.5f * sample(channels[3]);
        return {std::clamp(sample(channels[0]) + centre + lfe + surround * sample(channels[4]), -1.0f, 1.0f),
                std::clamp(sample(channels[1]) + centre + lfe + surround * sample(channels[5]), -1.0f, 1.0f)};
    }

    // The guest supplies six consecutive planes of big-endian float32.
    // Decode by bytes so an unaligned guest address is safe to read.
    inline void Interleave(std::span<const uint8_t, FrameBytes> guest,
                           std::span<float, FrameFloats> host)
    {
        for (size_t channel = 0; channel < Channels; ++channel)
        {
            for (size_t sample = 0; sample < SamplesPerChannel; ++sample)
            {
                const size_t guestOffset = (channel * SamplesPerChannel + sample) * sizeof(uint32_t);
                uint32_t bits;
                std::memcpy(&bits, guest.data() + guestOffset, sizeof(bits));
                if constexpr (std::endian::native == std::endian::little) bits = __builtin_bswap32(bits);
                std::memcpy(&host[sample * Channels + channel], &bits, sizeof(bits));
            }
        }
    }
}
