// SPDX-License-Identifier: GPL-3.0-only
#include "apu/pcm_frame.h"

#include <array>
#include <bit>

int main()
{
    using namespace apu::pcm;
    std::array<uint8_t, FrameBytes + 1> wire{};
    std::array<float, FrameFloats> samples{};
    auto* guest = wire.data() + 1;
    for (size_t s = 0; s < SamplesPerChannel; ++s)
    {
        for (size_t c = 0; c < Channels; ++c)
        {
            const uint32_t expected = 0x3F000000u | (uint32_t(c) << 16) | uint32_t(s);
            const size_t offset = (c * SamplesPerChannel + s) * 4;
            for (size_t b = 0; b < 4; ++b) guest[offset + b] = uint8_t(expected >> (24 - 8 * b));
        }
    }
    Interleave(std::span<const uint8_t, FrameBytes>(guest, FrameBytes), samples);
    for (size_t s = 0; s < SamplesPerChannel; ++s)
    {
        for (size_t c = 0; c < Channels; ++c)
        {
            const uint32_t expected = 0x3F000000u | (uint32_t(c) << 16) | uint32_t(s);
            if (std::bit_cast<uint32_t>(samples[s * Channels + c]) != expected) return 1;
        }
    }
    return 0;
}
