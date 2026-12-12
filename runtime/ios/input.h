// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../kernel/xinput_state.h"

#include <array>

namespace ios_host::input
{
    struct Pad
    {
        bool connected = false;
        uint16_t buttons = 0;
        uint8_t leftTrigger = 0, rightTrigger = 0;
        int16_t leftX = 0, leftY = 0, rightX = 0, rightY = 0;

        bool operator==(const Pad&) const = default;
    };

    using Pads = std::array<Pad, 4>;

    int16_t Axis(float value);
    uint8_t Trigger(float value);
    Pad MergeTouch(Pad physical, const Pad& touch);

    // UIKit publishes complete samples on the main thread. Guest threads only
    // read the snapshots, including during suspend and controller disconnect.
    void Publish(const Pads& pads);
    bool Read(uint32_t user, xinput::State& state);
}
