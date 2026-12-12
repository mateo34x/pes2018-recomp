// SPDX-License-Identifier: GPL-3.0-only
#include "ios/xenos_probe.h"

#include <cstdio>

int main(int argc, char** argv)
{
    const auto result = ios_host::TranslateColorProbe();
    if (!result.ok || result.instructionCount != 1 || result.interpolatorMask != 1 ||
        result.colourMask != 1 || result.textureMask || result.constantsRead ||
        result.vertexFetchMask || result.writesDepth || result.writesMemory ||
        result.spirv.size() < 5 || result.spirv.front() != 0x07230203u)
    {
        std::fprintf(stderr, "Xenos color probe: %s\n", shader::Describe(result).c_str());
        return 1;
    }
    if (argc == 2)
    {
        std::FILE* file = std::fopen(argv[1], "wb");
        if (!file) return 2;
        const bool wrote = std::fwrite(result.spirv.data(), 4, result.spirv.size(), file) == result.spirv.size();
        if (std::fclose(file) || !wrote) return 3;
    }
    return 0;
}
