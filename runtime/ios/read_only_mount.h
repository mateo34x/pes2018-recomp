// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <system_error>
#include <sys/stat.h>

namespace ios_host
{
    class ReadOnlyFile
    {
    public:
        ReadOnlyFile() = default;
        ~ReadOnlyFile();
        ReadOnlyFile(ReadOnlyFile&& other) noexcept;
        ReadOnlyFile& operator=(ReadOnlyFile&& other) noexcept;

        explicit operator bool() const { return fd_ >= 0; }
        bool Stat(struct stat& info) const;
        size_t ReadAt(uint64_t offset, std::span<uint8_t> bytes, std::error_code& error) const;

    private:
        friend class ReadOnlyMount;
        explicit ReadOnlyFile(int fd) : fd_(fd) {}
        int fd_ = -1;
    };

    class ReadOnlyMount
    {
    public:
        explicit ReadOnlyMount(const char* directory);
        explicit operator bool() const { return bool(root_); }

        // Slash-separated path relative to the mounted directory. Each
        // component is opened without following symlinks.
        ReadOnlyFile Open(std::string_view relative, std::error_code& error) const;

    private:
        ReadOnlyFile root_;
    };
}
