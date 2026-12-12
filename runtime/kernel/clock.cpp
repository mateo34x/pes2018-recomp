// SPDX-License-Identifier: GPL-3.0-only
#include "dispatcher_services.h"

#include <chrono>
#include <ratio>

uint64_t kernel::SystemTime100ns()
{
    using namespace std::chrono;
    using NtTicks = duration<int64_t, std::ratio<1, 10'000'000>>;
    constexpr uint64_t EpochOffset = 116444736000000000ull;
    return EpochOffset + duration_cast<NtTicks>(system_clock::now().time_since_epoch()).count();
}
