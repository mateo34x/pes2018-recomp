// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "guest_memory.h"
#include "log.h"

#include <cstring>

namespace guest
{
    // XenonRecomp emits a null-terminated table of PowerPC entry addresses and
    // native functions. The runtime keeps the sparse lookup outside the bank.
    template<typename Mapping>
    size_t InstallFunctionTable(const Mapping* mappings, uint32_t codeBase, uint32_t codeSize)
    {
        if (!Base() || kFuncTableBase + uint64_t(codeSize) * 2 > kFarBase) return 0;
        size_t installed = 0;
        for (auto* entry = mappings; entry->guest || entry->host; ++entry)
        {
            if (!entry->host) continue;
            const uint64_t pc = entry->guest;
            if (pc < codeBase || pc - codeBase >= codeSize || (pc - codeBase) % 4)
            {
                LOGW("function %08zX outside the aligned code range, skipped", entry->guest);
                continue;
            }
            const auto slot = FunctionSlotOffset(uint32_t(pc), codeBase);
            std::memcpy(Base() + slot, &entry->host, sizeof(entry->host));
            ++installed;
        }
        return installed;
    }
}
