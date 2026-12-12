// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>
#include <system_error>

namespace ios_host
{
    inline constexpr uint64_t AddressSpaceSize = 1ull << 32;
#if defined(__APPLE__)
    struct MemoryMetrics
    {
        uint64_t residentBytes;
        uint64_t footprintBytes;
        uint64_t availableBytes;  // iOS' estimate of how much this process can allocate
    };
    MemoryMetrics ReadMemoryMetrics();
#endif

    // Owns the 32-bit guest range. The three bank windows share their backing.
    class AddressSpace
    {
    public:
        AddressSpace() = default;
        ~AddressSpace();
        AddressSpace(const AddressSpace&) = delete;
        AddressSpace& operator=(const AddressSpace&) = delete;

        std::error_code Reserve(const char* privateDirectory);
        uint8_t* Base() const { return base_; }
        static size_t PageSize();
    private:
        uint8_t* base_ = nullptr;
    };
}
