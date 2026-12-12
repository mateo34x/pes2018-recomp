// SPDX-License-Identifier: GPL-3.0-only
#include "ppc_recomp_shared.h"
#include "guest_memory.h"
#include "ios/input.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <unistd.h>

PPC_FUNC(__imp__XamInputGetState);
PPC_FUNC(__imp__XamInputGetCapabilities);
PPC_FUNC(__imp__XamInputSetState);

// The import trace normally comes from the complete kernel.
namespace kernel { void TraceImport(const char*, uint32_t, const PPCContext&) {} }

namespace
{
    constexpr uint32_t Data = guest::kFarBase + 0x10000;

    uint32_t Call(PPCFunc* import, uint32_t user, uint32_t output = Data)
    {
        PPCContext ctx{};
        ctx.r3.u32 = user;
        ctx.r5.u32 = output;
        import(ctx, guest::Base());
        return ctx.r3.u32;
    }

    bool VerifyInput()
    {
        using namespace ios_host::input;
        if (Axis(-1.2f) != -32768 || Axis(2.0f) != 32767 || Axis(-0.5f) != -16384 ||
            Axis(std::numeric_limits<float>::quiet_NaN()) != 0 || Trigger(0.5f) != 128) return false;

        const Pad physical{true, xinput::A | xinput::RB, 0, 80, 100, 200, 0x1234, -1};
        const Pad touch{true, xinput::Up | xinput::Start | xinput::Y, 255, 0, -100, 32767};
        Pads pads{};
        pads[0] = MergeTouch(physical, touch);
        pads[2] = physical;
        Publish(pads);
        const auto* bytes = guest::Base() + Data;
        const uint8_t expected[] = {0, 0, 0, 1, 0x92, 0x11, 255, 80, 0xFF, 0x9C, 0x7F, 0xFF, 0x12, 0x34, 0xFF, 0xFF};
        for (int poll = 0; poll < 2; ++poll)
        {
            Publish(pads);
            if (Call(__imp__XamInputGetState, 0) || std::memcmp(bytes, expected, sizeof expected)) return false;
        }
        if (Call(__imp__XamInputGetState, 2) || bytes[4] != 0x12 || bytes[5] != 0) return false;
        if (Call(__imp__XamInputGetState, 4) != X_ERROR_DEVICE_NOT_CONNECTED ||
            Call(__imp__XamInputGetState, 0, 0) != X_ERROR_DEVICE_NOT_CONNECTED) return false;
        const uint8_t capabilities[] = {1, 1, 0, 0, 0xF3, 0xFF, 255, 255,
            255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 0};
        if (Call(__imp__XamInputGetCapabilities, 0) || std::memcmp(bytes, capabilities, sizeof capabilities)) return false;
        if (Call(__imp__XamInputSetState, 0) != 50) return false;

        Publish({});
        if (Call(__imp__XamInputGetState, 0) != X_ERROR_DEVICE_NOT_CONNECTED) return false;
        constexpr uint8_t disconnected[16]{};
        if (std::memcmp(bytes, disconnected, sizeof disconnected)) return false;
        Publish(pads);
        return Call(__imp__XamInputGetState, 0) == X_ERROR_SUCCESS && bytes[3] == 3;
    }
}

int main()
{
    char directory[] = "/tmp/pes-ios-input.XXXXXX";
    if (!mkdtemp(directory)) return 1;
    const bool passed = guest::Initialise({PPC_IMAGE_BASE, PPC_IMAGE_SIZE, PPC_CODE_SIZE}, directory) &&
                        guest::Commit(Data, 32) && VerifyInput();
    rmdir(directory);
    if (!passed) std::fputs("iOS XInput state, capabilities or reconnect state was invalid\n", stderr);
    return passed ? 0 : 1;
}
