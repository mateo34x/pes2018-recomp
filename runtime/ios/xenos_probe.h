// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../gpu/vulkan/shader_translator.h"

namespace ios_host
{
    // Original Xenos pixel program: exec_end(1, 1), then export oC0 via mul(r0,r0).
    inline shader::Translation TranslateColorProbe()
    {
        constexpr uint32_t words[] = {
            0x00001001, 0x00002000, 0x00000000,
            0xC80F8000, 0x00000000, 0xC1000000,
        };
        return shader::Translate(shader::Type::Pixel, words, sizeof(words) / sizeof(words[0]));
    }
}
