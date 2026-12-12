// SPDX-License-Identifier: GPL-3.0-only
#include "ios/pcm_queue.h"

#include <cstdio>
#include <limits>
#include <thread>

namespace
{
    using ios_host::audio::PcmQueue;
    using namespace apu::pcm;
    using Block = std::array<float, FrameFloats>;

    Block MakeBlock(float left, float right)
    {
        Block frame{};
        for (size_t i = 0; i < SamplesPerChannel; ++i)
        {
            frame[i * Channels] = left;
            frame[i * Channels + 1] = right;
        }
        return frame;
    }

    bool BoundsAndMix()
    {
        PcmQueue queue;
        std::array<float, 300> left, right;
        Block frame = MakeBlock(0.0f, 0.0f);
        frame[2] = 0.5f;
        frame[3] = 0.25f;
        frame[4] = 1.0f;
        frame[0] = std::numeric_limits<float>::quiet_NaN();
        frame[Channels + 1] = -2.0f;
        if (queue.Pull(left.data(), right.data(), left.size()) != 0 || left.back() != 0 || right.back() != 0)
            return false;
        for (size_t block = 0; block < PcmQueue::Capacity / SamplesPerChannel; ++block)
            if (!queue.Push(frame)) return false;
        if (queue.Push(frame) || queue.QueuedSamples() != PcmQueue::Capacity) return false;
        if (queue.Pull(left.data(), right.data(), left.size()) != left.size()) return false;
        if (left[0] != 1.0f || right[0] != 0.47855f || right[1] != -1.0f ||
            left[256] != left[0] || right[256] != right[0] || !queue.Push(frame)) return false;
        auto remaining = PcmQueue::Capacity - left.size() + SamplesPerChannel;
        while (remaining >= left.size())
        {
            if (queue.Pull(left.data(), right.data(), left.size()) != left.size()) return false;
            remaining -= left.size();
        }
        return queue.Pull(left.data(), right.data(), left.size()) == remaining && left[remaining] == 0.0f &&
            right[remaining] == 0.0f && queue.QueuedSamples() == 0;
    }

    bool ConcurrentOrder()
    {
        PcmQueue queue;
        constexpr size_t blocks = 1000;
        std::thread producer([&] {
            for (size_t i = 1; i <= blocks; ++i)
            {
                const float sample = float(i) / 1024.0f;
                const auto frame = MakeBlock(sample, -sample);
                while (!queue.Push(frame)) std::this_thread::yield();
            }
        });
        bool match = true;
        std::array<float, 173> left, right;
        for (size_t received = 0; received < blocks * SamplesPerChannel;)
        {
            const size_t count = queue.Pull(left.data(), right.data(), left.size());
            if (!count) std::this_thread::yield();
            for (size_t i = 0; i < count; ++i, ++received)
            {
                const float value = float(1 + received / SamplesPerChannel) / 1024.0f;
                if (left[i] != value || right[i] != -value) match = false;
            }
        }
        producer.join();
        return match;
    }
}

int main()
{
    if (BoundsAndMix() && ConcurrentOrder()) return 0;
    std::fputs("PCM downmix, buffer bounds or concurrent sample order failed\n", stderr);
    return 1;
}
