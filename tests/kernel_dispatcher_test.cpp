// SPDX-License-Identifier: GPL-3.0-only
#include "kernel/dispatcher_services.h"
#include "kernel/objects.h"
#include "crash.h"
#include "guest.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <thread>

// The dispatcher uses the same big-endian header access as the full runtime.
// This test supplies only its memory and logging integration points.
namespace
{
    constexpr uint32_t Header = 64;
    alignas(16) std::array<uint8_t, 128> memory{};
}

uint8_t* guest::Base() { return memory.data(); }
uint32_t kernel::AllocateGuest(uint32_t size, uint32_t alignment)
{
    return size <= memory.size() - Header && Header % alignment == 0 ? Header : 0;
}
void kernel::ReportWaits() {}
const char* crash::CurrentThreadName() { return "kernel test"; }

int main()
{
    using namespace std::chrono;
    using namespace kernel;

    constexpr int64_t Poll = 0;
    if (Wait(nullptr, 0, false, &Poll) != X_STATUS_INVALID_PARAMETER) return 1;

    auto event = std::make_shared<Event>();
    event->manualReset = false;
    Semaphore semaphore;
    Dispatcher* pair[]{event.get(), &semaphore};
    if (Wait(pair, 2, false, &Poll) != X_STATUS_TIMEOUT) return 2;
    event->Set();
    if (Wait(pair, 2, true, &Poll) != X_STATUS_TIMEOUT || !event->signalled) return 3;
    semaphore.Release(1);
    if (Wait(pair, 2, true, &Poll) != X_STATUS_SUCCESS || event->signalled || semaphore.count) return 4;

    const uint32_t handle = InsertHandle(event);
    if (HeaderOf(event) != Header || ObjectAtAs<Event>(Header) != event ||
        LookupHandleAs<Event>(handle) != event || !CloseHandle(handle) || LookupHandle(handle))
        return 5;

    auto timer = std::make_shared<Timer>();
    Dispatcher* waits[]{timer.get()};
    constexpr int64_t WaitOneSecond = -10'000'000;
    SetTimer(timer, -10'000, 0);
    if (Wait(waits, 1, false, &WaitOneSecond) != X_STATUS_SUCCESS) return 6;
    SetTimer(timer, -100'000'000, 0);
    if (!CancelTimer(timer) || Wait(waits, 1, false, &Poll) != X_STATUS_TIMEOUT) return 7;

    Mutant mutex;
    waits[0] = &mutex;
    if (Wait(waits, 1, false, &Poll) != X_STATUS_SUCCESS) return 8;
    const auto caller = CurrentThread();
    uintptr_t other = 0;
    uint32_t blocked = 0;
    std::thread contender([&] {
        other = CurrentThread();
        blocked = Wait(waits, 1, false, &Poll);
    });
    contender.join();
    if (caller == other || blocked != X_STATUS_TIMEOUT || mutex.Release() != 1) return 9;

    const auto started = steady_clock::now();
    constexpr int64_t WaitTwoMilliseconds = -20'000;
    waits[0] = event.get();
    if (Wait(waits, 1, false, &WaitTwoMilliseconds) != X_STATUS_TIMEOUT ||
        steady_clock::now() - started < milliseconds(1))
        return 10;
    return 0;
}
