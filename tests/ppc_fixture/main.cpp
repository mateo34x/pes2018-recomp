// SPDX-License-Identifier: GPL-3.0-only
#include "probe.h"

#include <cstdio>
#include <cstdlib>
#include <unistd.h>

int main()
{
    char path[] = "/tmp/pes-ppc-fixture.XXXXXX";
    if (!mkdtemp(path)) { std::perror("mkdtemp"); return 1; }
    for (int pass = 0; pass < 2; ++pass)
    {
        if (const char* failure = RunPpcFixture(path))
        {
            std::fprintf(stderr, "PowerPC fixture failed: %s\n", failure);
            rmdir(path);
            return 2;
        }
    }
    return rmdir(path) == 0 ? 0 : 3;
}
