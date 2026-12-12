// SPDX-License-Identifier: GPL-3.0-only
#include "ios/host_memory.h"
#include "guest_memory.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <unistd.h>

int main()
{
#if defined(__APPLE__)
    const auto metrics = ios_host::ReadMemoryMetrics();
    if (!metrics.residentBytes || !metrics.footprintBytes)
    {
        std::fprintf(stderr, "Missing Darwin process memory metrics\n");
        return 8;
    }
#endif
    char path[] = "/tmp/pes-ios-memory.XXXXXX";
    if (!mkdtemp(path)) { std::perror("mkdtemp"); return 1; }
    struct RemoveDirectory
    {
        const char* path;
        ~RemoveDirectory() { rmdir(path); }
    } cleanup{path};

    ios_host::AddressSpace space;
    if (!space.Reserve((std::string(path) + "/missing").c_str()) || space.Base()) return 2;
    if (const auto error = space.Reserve(path))
    {
        std::fprintf(stderr, "%s\n", error.message().c_str());
        return 3;
    }
    if (!std::filesystem::is_empty(path) || !space.Reserve(path)) return 4;
    const size_t page = ios_host::AddressSpace::PageSize();
    // The three addresses alias the same file mapping. Force the compiler
    // to read each virtual address rather than reuse cached C++ values.
    volatile uint8_t* base = space.Base();
    auto* cached = base + guest::kCachedBase + page;
    auto* physical = base + guest::kPhysicalBase + page;
    auto* aperture = base + guest::kApertureBase + page;
    *cached = 42;
    if (*physical != 42 || *aperture != 42)
    {
        std::fprintf(stderr, "A cached-window write did not reach both aliases (host page %zu)\n", page);
        return 5;
    }
    *aperture = 91;
    if (*physical != 91 || *cached != 91)
    {
        std::fprintf(stderr, "An aperture write did not reach both aliases (host page %zu)\n", page);
        return 6;
    }
    base[ios_host::AddressSpaceSize - 1] = 137;
    return base[ios_host::AddressSpaceSize - 1] == 137 ? 0 : 7;
}
