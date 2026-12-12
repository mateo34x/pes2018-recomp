// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace kernel
{
    uint32_t AllocateGuest(uint32_t size, uint32_t alignment = 16);
    void ReportWaits();

    // NT system time in 100 ns intervals since 1601-01-01.
    uint64_t SystemTime100ns();
}
