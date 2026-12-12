// SPDX-License-Identifier: GPL-3.0-only
#include "input.h"

#include <algorithm>
#include <cmath>
#include <mutex>

namespace ios_host::input
{
    namespace
    {
        std::mutex padMutex;
        Pads samples{};
        std::array<uint32_t, samples.size()> packets{};
    }

    int16_t Axis(float value)
    {
        if (!std::isfinite(value)) return 0;
        const float range = value < 0 ? 32768.0f : 32767.0f;
        return int16_t(std::lround(std::clamp(value, -1.0f, 1.0f) * range));
    }

    uint8_t Trigger(float value)
    {
        if (!std::isfinite(value)) return 0;
        return uint8_t(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
    }

    Pad MergeTouch(Pad physical, const Pad& touch)
    {
        physical.connected |= touch.connected;
        physical.buttons |= touch.buttons;
        physical.leftTrigger = std::max(physical.leftTrigger, touch.leftTrigger);
        physical.rightTrigger = std::max(physical.rightTrigger, touch.rightTrigger);
        if (touch.leftX || touch.leftY)
        {
            physical.leftX = touch.leftX;
            physical.leftY = touch.leftY;
        }
        return physical;
    }

    void Publish(const Pads& pads)
    {
        std::lock_guard lock(padMutex);
        for (size_t user = 0; user < samples.size(); ++user)
        {
            const Pad sample = pads[user].connected ? pads[user] : Pad{};
            if (samples[user] != sample)
            {
                samples[user] = sample;
                ++packets[user];
            }
        }
    }

    bool Read(uint32_t user, xinput::State& state)
    {
        state = {};
        std::lock_guard lock(padMutex);
        if (user >= samples.size() || !samples[user].connected) return false;
        const auto& pad = samples[user];
        state.packet = packets[user];
        state.gamepad = {pad.buttons, pad.leftTrigger, pad.rightTrigger,
                         uint16_t(pad.leftX), uint16_t(pad.leftY),
                         uint16_t(pad.rightX), uint16_t(pad.rightY)};
        return true;
    }
}
