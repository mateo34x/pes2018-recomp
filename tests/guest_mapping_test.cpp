// SPDX-License-Identifier: GPL-3.0-only
#include "guest_memory.h"

#include <cstdio>
#include <cstdlib>
#include <unistd.h>

int main()
{
    if (guest::Initialise({0xFFFFF000, 0x2000, 0x1000}) || guest::Base()) return 1;
    if (guest::Initialise({guest::kCachedBase, 0x1000, 0xFFFFFFFF}) || guest::Base()) return 2;

    char path[] = "/tmp/pes-guest-map.XXXXXX";
    if (!mkdtemp(path)) { std::perror("mkdtemp"); return 3; }
    struct RemoveDirectory
    {
        const char* path;
        ~RemoveDirectory() { rmdir(path); }
    } cleanup{path};

    constexpr uint32_t ImageOffset = 0x8000;
    const guest::ImageLayout image{guest::kCachedBase + ImageOffset, 0x1000, 0x1000};
    volatile uint8_t* base = guest::Initialise(image, path);
    if (!base || base != guest::Base()) return 4;
    if (guest::Initialise(image, path) || base != guest::Base()) return 5;
    if (!guest::Commit(0xFFFFFFFFu, 1) || guest::Commit(0xFFFFFFFFu, 2)) return 6;

    base[image.base] = 0x5A;
    if (base[guest::kPhysicalBase + ImageOffset] != 0x5A ||
        base[guest::kApertureBase + ImageOffset] != 0x5A) return 7;
    base[guest::kFuncTableBase] = 0xA5;
    return base[guest::kFuncTableBase] == 0xA5 && base[image.base] == 0x5A ? 0 : 8;
}
