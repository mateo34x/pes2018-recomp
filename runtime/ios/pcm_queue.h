// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../apu/pcm_frame.h"

#include <array>
#include <atomic>

namespace ios_host::audio
{
    // The producer publishes whole APU blocks. Core Audio can consume any
    // number of samples and does not lock, allocate, or log from the callback.
    class PcmQueue
    {
    public:
        static constexpr size_t BlockSamples = apu::pcm::SamplesPerChannel;
        static constexpr size_t Capacity = 32 * BlockSamples;

        bool Push(std::span<const float, apu::pcm::FrameFloats> input)
        {
            const auto write = write_.load(std::memory_order_relaxed);
            const auto read = read_.load(std::memory_order_acquire);
            if (Capacity - (write - read) < BlockSamples) return false;
            for (size_t i = 0; i < BlockSamples; ++i)
                samples_[(write + i) % Capacity] = apu::pcm::Downmix(input.data() + i * apu::pcm::Channels);
            write_.store(write + BlockSamples, std::memory_order_release);
            return true;
        }

        size_t Pull(float* left, float* right, size_t requested)
        {
            const auto read = read_.load(std::memory_order_relaxed);
            const auto write = write_.load(std::memory_order_acquire);
            const auto count = std::min<size_t>(requested, write - read);
            for (size_t i = 0; i < count; ++i)
            {
                const auto& sample = samples_[(read + i) % Capacity];
                left[i] = sample.left;
                right[i] = sample.right;
            }
            std::fill_n(left + count, requested - count, 0.0f);
            std::fill_n(right + count, requested - count, 0.0f);
            read_.store(read + count, std::memory_order_release);
            return count;
        }

        size_t QueuedSamples() const
        {
            // Called by the producer while submissions are serialized.
            return write_.load(std::memory_order_relaxed) - read_.load(std::memory_order_acquire);
        }

    private:
        static_assert(std::atomic<uint32_t>::is_always_lock_free);
        static_assert((Capacity & (Capacity - 1)) == 0);
        std::array<apu::pcm::Stereo, Capacity> samples_{};
        alignas(64) std::atomic<uint32_t> write_{0};
        alignas(64) std::atomic<uint32_t> read_{0};
    };
}
