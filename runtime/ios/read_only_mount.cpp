// SPDX-License-Identifier: GPL-3.0-only
#include "read_only_mount.h"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <limits>
#include <string>
#include <unistd.h>
#include <utility>

namespace ios_host
{
    ReadOnlyFile::~ReadOnlyFile() { if (fd_ >= 0) close(fd_); }

    ReadOnlyFile::ReadOnlyFile(ReadOnlyFile&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}

    ReadOnlyFile& ReadOnlyFile::operator=(ReadOnlyFile&& other) noexcept
    {
        if (this != &other)
        {
            if (fd_ >= 0) close(fd_);
            fd_ = std::exchange(other.fd_, -1);
        }
        return *this;
    }

    bool ReadOnlyFile::Stat(struct stat& info) const
    {
        return fd_ >= 0 && fstat(fd_, &info) == 0 && S_ISREG(info.st_mode);
    }

    size_t ReadOnlyFile::ReadAt(uint64_t offset, std::span<uint8_t> bytes, std::error_code& error) const
    {
        error.clear();
        if (offset > uint64_t(std::numeric_limits<off_t>::max()) ||
            bytes.size() > uint64_t(std::numeric_limits<off_t>::max()) - offset)
        {
            error = std::make_error_code(std::errc::value_too_large);
            return 0;
        }
        size_t read = 0;
        while (read < bytes.size())
        {
            const auto length = std::min(bytes.size() - read, size_t(std::numeric_limits<ssize_t>::max()));
            const auto done = pread(fd_, bytes.data() + read, length, off_t(offset + read));
            if (done < 0)
            {
                if (errno == EINTR) continue;
                error.assign(errno, std::generic_category());
                break;
            }
            if (done == 0) break;
            read += size_t(done);
        }
        return read;
    }

    ReadOnlyMount::ReadOnlyMount(const char* directory)
    {
        if (!directory || !*directory) return;
        std::string_view path(directory);
        // A trailing slash makes POSIX follow the final component as a
        // directory even with O_NOFOLLOW. File URLs may include it.
        while (path.size() > 1 && path.back() == '/') path.remove_suffix(1);
        const std::string name(path);
        root_ = ReadOnlyFile(open(name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    }

    ReadOnlyFile ReadOnlyMount::Open(std::string_view relative, std::error_code& error) const
    {
        error.clear();
        if (!root_)
        {
            error = std::make_error_code(std::errc::bad_file_descriptor);
            return {};
        }
        ReadOnlyFile subdirectory;
        int parent = root_.fd_;
        for (;;)
        {
            const auto separator = relative.find('/');
            const auto component = relative.substr(0, separator);
            if (component.empty() || component == "." || component == ".." ||
                component.find_first_of("\\:") != std::string_view::npos ||
                component.find('\0') != std::string_view::npos)
            {
                error = std::make_error_code(std::errc::invalid_argument);
                return {};
            }
            const bool last = separator == std::string_view::npos;
            const int flags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC | (last ? O_NONBLOCK : O_DIRECTORY);
            const std::string name(component);
            ReadOnlyFile file(openat(parent, name.c_str(), flags));
            if (!file)
            {
                error.assign(errno, std::generic_category());
                return {};
            }
            if (last)
            {
                struct stat info{};
                if (file.Stat(info)) return file;
                error = std::make_error_code(std::errc::invalid_argument);
                return {};
            }
            subdirectory = std::move(file);
            parent = subdirectory.fd_;
            relative.remove_prefix(separator + 1);
        }
    }
}
