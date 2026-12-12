// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace apu::pcm
{
    static_assert(sizeof(float) == sizeof(uint32_t));
    inline constexpr uint32_t Frequency = 48000;
    inline constexpr size_t Channels = 6;
    inline constexpr size_t SamplesPerChannel = 256;
    inline constexpr size_t FrameFloats = Channels * SamplesPerChannel;
    inline constexpr size_t FrameBytes = FrameFloats * sizeof(float);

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
