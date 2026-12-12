// SPDX-License-Identifier: GPL-3.0-only
#include "kernel/dispatcher_services.h"
#include "kernel/objects.h"
#include "crash.h"
#include "guest.h"
#ifdef PES_IOS_REAL_GUEST
#include "guest_memory.h"
#include <atomic>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>
#endif

#include <array>
#include <chrono>
#include <cstdio>
#include <thread>

// The dispatcher uses the same big-endian header access as the full runtime.
// This test supplies only its memory and logging integration points.
namespace
{
    #ifdef PES_IOS_REAL_GUEST
    constexpr uint32_t Header = guest::kCachedBase + 0x10000;
    uint32_t nextHeader = Header;
    #else
    constexpr uint32_t Header = 64;
    alignas(16) std::array<uint8_t, 128> memory{};
    #endif
}

#ifndef PES_IOS_REAL_GUEST
uint8_t* guest::Base() { return memory.data(); }
#endif
uint32_t kernel::AllocateGuest(uint32_t size, uint32_t alignment)
{
#ifdef PES_IOS_REAL_GUEST
    if (!alignment || (alignment & (alignment - 1)) || alignment > 4096 || size > 4096) return 0;
    const uint32_t address = (nextHeader + alignment - 1) & ~(alignment - 1);
    if (address > Header + 0x100000 - size || !guest::Commit(address, size)) return 0;
    nextHeader = address + size;
    std::memset(guest::Base() + address, 0, size);
    return address;
#else
    return size <= memory.size() - Header && Header % alignment == 0 ? Header : 0;
#endif
}
void kernel::ReportWaits() {}
const char* crash::CurrentThreadName() { return "kernel test"; }

#ifdef PES_IOS_REAL_GUEST
int pes_ios_dispatcher_probe(const char* directory)
#else
int main()
#endif
{
#ifdef PES_IOS_REAL_GUEST
    if (!guest::Base() && !guest::Initialise({guest::kCachedBase + 0x2000000, 0x4000, 0x4000}, directory)) return 11;
#else
#endif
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
    if (!HeaderOf(event) || ObjectAtAs<Event>(event->guestHeader) != event ||
        LookupHandleAs<Event>(handle) != event || !CloseHandle(handle) || LookupHandle(handle))
        return 5;

#ifdef PES_IOS_REAL_GUEST
    const uint32_t offset = event->guestHeader - guest::kCachedBase;
    volatile uint8_t* physical = guest::Base() + guest::kPhysicalBase + offset;
    event->Set();
    if (physical[4] != 0 || physical[5] != 0 || physical[6] != 0 || physical[7] != 1) return 12;
    event->Reset();
    if (physical[7] != 0) return 13;
    // Exercise host page protection on an isolated far-heap page.
    const long pageSize = sysconf(_SC_PAGESIZE);
    if (pageSize <= 0 || pageSize > 65536) return 15;
    auto* page = guest::Base() + guest::kFarBase;
    if (reinterpret_cast<uintptr_t>(page) % size_t(pageSize)) return 16;
    if (!guest::Commit(guest::kFarBase, uint32_t(pageSize))) return 17;
    page[0] = 0x5A;
    if (mprotect(page, size_t(pageSize), PROT_READ) != 0) return 18;
    const bool preserved = *static_cast<volatile uint8_t*>(page) == 0x5A;
    if (mprotect(page, size_t(pageSize), PROT_READ | PROT_WRITE) != 0) return 19;
    if (!preserved) return 20;
    page[0] = 0xA5;
    if (*static_cast<volatile uint8_t*>(page) != 0xA5) return 21;
    // Synthetic native function dispatch, using the runtime's guest-address table.
    // This is a hand-written fixture, not XenonRecomp output.
    using GuestFunction = uint32_t (*)(uint32_t, uint32_t);
    constexpr uint32_t codeBase = 0x82000000;
    constexpr uint32_t target = codeBase + 4;
    const auto slot = guest::FunctionSlotOffset(target, codeBase);
    if (slot != guest::kFuncTableBase + 8 || !guest::Commit(uint32_t(slot), sizeof(GuestFunction))) return 22;
    GuestFunction function = +[](uint32_t a, uint32_t b) -> uint32_t { return a * 3u + b; };
    std::memcpy(guest::Base() + slot, &function, sizeof(function));
    GuestFunction loaded = nullptr;
    std::memcpy(&loaded, guest::Base() + slot, sizeof(loaded));
    if (loaded != function || loaded(7, 9) != 30) return 23;
    std::atomic<uint32_t> counter{0};
    std::thread worker([&] { for (int i = 0; i < 1000; ++i) counter.fetch_add(1); });
    for (int i = 0; i < 1000; ++i) counter.fetch_add(1);
    worker.join();
    if (counter.load() != 2000) return 14;
#endif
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
