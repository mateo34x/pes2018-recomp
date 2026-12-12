// SPDX-License-Identifier: GPL-3.0-only
#include "install/xex.h"
#include "install/crypto.h"
#include <cstring>

namespace
{
    void Put(std::vector<uint8_t>& bytes, size_t offset, uint32_t value)
    {
        for (size_t i = 0; i < 4; ++i)
            bytes[offset + i] = uint8_t(value >> (24 - 8 * i));
    }
}

int main()
{
    std::vector<uint8_t> bytes(0x50);
    std::memcpy(bytes.data(), "XEX2", 4);
    Put(bytes, 0x14, 3);
    Put(bytes, 0x18, 0x00040006);
    Put(bytes, 0x1c, 0x30);
    Put(bytes, 0x20, 0x00010100);
    Put(bytes, 0x24, 0x82123456);
    Put(bytes, 0x28, 0x00010201);
    Put(bytes, 0x2c, 0x82000000);
    Put(bytes, 0x30, 0x12345678);
    Put(bytes, 0x34, 0x11);
    Put(bytes, 0x38, 0x10);
    Put(bytes, 0x3c, 0x76543210);
    install::xex::Info info;
    if (!install::xex::ReadInfo(std::span<const uint8_t>(bytes).first(0x48), info)) return 1;
    if (info.titleId != 0x76543210 || info.mediaId != 0x12345678 || info.version != 0x11 || info.baseVersion != 0x10 ||
        info.entryPoint != 0x82123456 || info.imageBase != 0x82000000) return 2;
    Put(bytes, 0x1c, 0xfffffffc);
    if (install::xex::ReadInfo(bytes, info)) return 3;
    Put(bytes, 0x14, 0xffffffff);
    if (install::xex::ReadInfo(bytes, info)) return 4;

    install::crypto::Sha256 hash;
    hash.Update("ab", 2);
    hash.Update("c", 1);
    return hash.FinalHex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" ? 0 : 5;
}
