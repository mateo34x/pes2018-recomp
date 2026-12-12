// SPDX-License-Identifier: GPL-3.0-only
#include "ios/read_only_mount.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fcntl.h>
#include <limits>
#include <unistd.h>

namespace
{
    namespace fs = std::filesystem;
    constexpr off_t Offset = 3 * (off_t(1) << 30) + 47;
    constexpr std::array<uint8_t, 6> Marker{'C', 'P', 'K', ' ', 3, 7};

    bool WriteSparse(const fs::path& path)
    {
        const int fd = open(path.c_str(), O_CREAT | O_WRONLY | O_EXCL, 0600);
        if (fd < 0) return false;
        const auto written = pwrite(fd, Marker.data(), Marker.size(), Offset);
        const bool closed = close(fd) == 0;
        return written == ssize_t(Marker.size()) && closed;
    }

    bool Check(const fs::path& temporary)
    {
        const auto root = temporary / "media";
        const auto outside = temporary / "outside";
        fs::create_directories(root / "data");
        fs::create_directory(outside);
        if (!WriteSparse(root / "data" / "sample.cpk") || !WriteSparse(outside / "hidden.cpk")) return false;
        fs::create_symlink(outside / "hidden.cpk", root / "link.cpk");
        fs::create_directory_symlink(outside, root / "linked-dir");
        if (mkfifo((root / "pipe").c_str(), 0600) != 0) return false;

        ios_host::ReadOnlyMount mount(root.c_str());
        std::error_code error;
        const auto symlinkRoot = root / "linked-dir";
        if (!mount || ios_host::ReadOnlyMount(symlinkRoot.c_str()) ||
            ios_host::ReadOnlyMount((symlinkRoot.string() + "/").c_str())) return false;
        for (auto path : {"", "/data/sample.cpk", "data/../../outside/hidden.cpk", "data//sample.cpk", "data/./sample.cpk",
                          "data\\sample.cpk", "game:/sample.cpk", "linked-dir/hidden.cpk", "link.cpk", "pipe", "data"})
        {
            if (mount.Open(path, error) || !error) return false;
        }

        fs::rename(root, temporary / "moved-media");
        fs::create_directory(root);
        const auto file = mount.Open("data/sample.cpk", error);
        std::array<uint8_t, 12> result{};
        struct stat info{};
        if (!file || error || !file.Stat(info) || info.st_size != Offset + off_t(Marker.size())) return false;
        if (file.ReadAt(Offset, result, error) != Marker.size() || error ||
            !std::equal(Marker.begin(), Marker.end(), result.begin())) return false;
        if (file.ReadAt(uint64_t(Offset) + 4, result, error) != 2 || error || result[0] != 3 || result[1] != 7) return false;
        return file.ReadAt(std::numeric_limits<uint64_t>::max(), result, error) == 0 &&
            error == std::errc::value_too_large;
    }
}

int main()
{
    char directory[] = "/tmp/read-only-mount.XXXXXX";
    if (!mkdtemp(directory)) return 1;
    bool passed = false;
    try { passed = Check(directory); }
    catch (const fs::filesystem_error& error) { std::fprintf(stderr, "%s\n", error.what()); }
    std::error_code ignored;
    fs::remove_all(directory, ignored);
    if (passed) return 0;
    std::fputs("Folder isolation, path handling or bounded read failed\n", stderr);
    return 1;
}
