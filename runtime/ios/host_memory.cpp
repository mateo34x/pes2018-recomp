// SPDX-License-Identifier: GPL-3.0-only
#include "host_memory.h"
#include "../guest_memory.h"

#include <cerrno>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <sys/mman.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#include <mach/mach.h>
#if TARGET_OS_IOS
#include <os/proc.h>
#endif
#endif

namespace ios_host
{
#if defined(__APPLE__)
    MemoryMetrics ReadMemoryMetrics()
    {
        MemoryMetrics metrics{};
        task_vm_info_data_t info{};
        mach_msg_type_number_t words = TASK_VM_INFO_COUNT;
        if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &words) == KERN_SUCCESS)
        {
            if (words >= TASK_VM_INFO_REV0_COUNT) metrics.residentBytes = info.resident_size;
            if (words >= TASK_VM_INFO_REV1_COUNT) metrics.footprintBytes = info.phys_footprint;
        }
#if TARGET_OS_IOS
        metrics.availableBytes = os_proc_available_memory();
#endif
        return metrics;
    }
#endif

    AddressSpace::~AddressSpace()
    {
        if (base_) munmap(base_, AddressSpaceSize);
    }

    size_t AddressSpace::PageSize()
    {
        const long size = sysconf(_SC_PAGESIZE);
        return size > 0 ? static_cast<size_t>(size) : 0;
    }

    std::error_code AddressSpace::Reserve(const char* privateDirectory)
    {
        static_assert(sizeof(size_t) >= sizeof(uint64_t));
        constexpr size_t bankSize = guest::kPhysicalEnd - guest::kPhysicalBase;
        const size_t page = PageSize();
        if (base_) return std::make_error_code(std::errc::device_or_resource_busy);
        if (!privateDirectory || !*privateDirectory || !page || bankSize % page ||
            guest::kCachedBase % page || guest::kPhysicalBase % page || guest::kApertureBase % page)
            return std::make_error_code(std::errc::invalid_argument);

        std::string name = std::string(privateDirectory) + "/guest-bank.XXXXXX";
        const int fd = mkstemp(name.data());
        if (fd < 0) return {errno, std::generic_category()};
        int failure = 0;
        if (unlink(name.c_str()) == -1 || ftruncate(fd, bankSize) == -1) failure = errno;

        void* range = MAP_FAILED;
        if (!failure)
        {
            range = mmap(nullptr, AddressSpaceSize, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANON, -1, 0);
            if (range == MAP_FAILED) failure = errno;
        }
        for (const uint32_t window : {guest::kCachedBase, guest::kPhysicalBase, guest::kApertureBase})
        {
            if (failure) break;
            // MAP_FIXED only replaces addresses inside our own reservation.
            void* const target = static_cast<uint8_t*>(range) + window;
            if (mmap(target, bankSize, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0) == MAP_FAILED)
                failure = errno;
        }
        close(fd);

        if (failure)
        {
            if (range != MAP_FAILED) munmap(range, AddressSpaceSize);
            return {failure, std::generic_category()};
        }
        base_ = static_cast<uint8_t*>(range);
        return {};
    }
}
