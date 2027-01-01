#pragma once

#include "import_limits.hpp"

#include <cerrno>
#include <cstdint>
#include <fcntl.h>
#include <filesystem>
#include <linux/openat2.h>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <system_error>
#include <unistd.h>
#include <utility>
#include <vector>

namespace nextmud {

// Pin the opened file or directory and reject symlinks throughout the path.
struct Input {
    int fd;
    struct stat info{};

    explicit Input(const std::filesystem::path& path, int parent = AT_FDCWD) {
        open_how options{};
        options.flags = O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY;
        options.resolve = RESOLVE_NO_SYMLINKS;
        fd = static_cast<int>(syscall(SYS_openat2, parent, path.c_str(), &options, sizeof(options)));
        if (fd < 0) {
            throw std::system_error(errno, std::generic_category(), "cannot open input");
        }
        if (fstat(fd, &info) != 0) {
            const int error = errno;
            close(fd);
            throw std::system_error(error, std::generic_category(), "cannot inspect input");
        }
    }
    ~Input() {
        if (fd >= 0) {
            close(fd);
        }
    }
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;

    std::vector<std::uint8_t> read_file(std::size_t limit = max_file_size) const {
        if (!S_ISREG(info.st_mode) || info.st_size < 0 || std::cmp_greater(info.st_size, limit)) {
            throw std::runtime_error("expected a regular file within the size limit");
        }
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(info.st_size));
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const auto count = read(fd, bytes.data() + offset, bytes.size() - offset);
            if (count < 0 && errno == EINTR) {
                continue;
            }
            if (count <= 0) {
                throw std::runtime_error("short read from input");
            }
            offset += static_cast<std::size_t>(count);
        }
        std::uint8_t extra{};
        if (read(fd, &extra, 1) != 0) {
            throw std::runtime_error("input changed or failed during read");
        }
        return bytes;
    }
};

} // namespace nextmud
