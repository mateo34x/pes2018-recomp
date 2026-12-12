// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../guest.h"

namespace xinput
{
    enum Button : uint16_t
    {
        Up = 0x0001, Down = 0x0002, Left = 0x0004, Right = 0x0008,
        Start = 0x0010, Back = 0x0020, LeftStick = 0x0040, RightStick = 0x0080,
        LB = 0x0100, RB = 0x0200, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000,
    };

    struct Gamepad
    {
        be16 buttons;
        uint8_t leftTrigger;
        uint8_t rightTrigger;
        be16 thumbLX, thumbLY, thumbRX, thumbRY;
    };

    struct State
    {
        be32 packet;
        Gamepad gamepad;
    };
    static_assert(sizeof(Gamepad) == 12 && sizeof(State) == 16);
}
