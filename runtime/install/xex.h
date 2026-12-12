#pragma once
// An XEX2 as the disc carries it, or as a title update leaves it, turned into
// the memory image the recompiled code was made from: decrypted with the
// retail key and its basic compression undone, where it has either -- what
// tools/xexdump.py writes as default.pe, made at every launch instead of kept
// on disk.
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace install::xex
{
    struct Info
    {
        uint32_t titleId = 0;
        uint32_t mediaId = 0;
        uint32_t imageBase = 0;
        uint32_t entryPoint = 0;
        uint32_t version = 0;
        uint32_t baseVersion = 0;
    };

    // Accepts just the header bytes when they contain the optional headers
    // and execution information. It does not read the executable payload.
    bool ReadInfo(std::span<const uint8_t> header, Info& info);

    // False, with `error` saying why, for anything but encryption none/normal
    // and compression none/basic -- all the disc and a patched executable use.
    bool Image(const std::vector<uint8_t>& file, std::vector<uint8_t>& image, std::string& error);
}
