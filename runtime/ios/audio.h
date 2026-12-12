// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../apu/pcm_frame.h"

namespace ios_host::audio
{
    // Main thread. Inactive and interrupted scenes discard queued audio.
    const char* SetSceneActive(bool active);
    const char* SetInterrupted(bool interrupted, bool shouldResume);
    const char* Start();
    void Stop();

    // Guest mixer threads can submit while the main thread starts or stops
    // audio. Success means the block was queued for AVAudioEngine.
    bool IsRunning();
    uint32_t QueuedBlocks();
    bool SubmitGuestPcm(std::span<const uint8_t, apu::pcm::FrameBytes> guest);
}
