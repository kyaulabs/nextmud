#include "pack.hpp"
#include "input.hpp"

#include <cerrno>
#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace nextmud {
namespace {

[[noreturn]] void failure(const char* context) {
    throw std::system_error(errno, std::generic_category(), context);
}

// All names are relative to the same pinned, operator-controlled directory.
class Temporary {
    int parent_;
    std::string name_;
    int fd_;
public:
    explicit Temporary(int parent) : parent_(parent) {
        std::uint64_t nonce{};
        if (getrandom(&nonce, sizeof(nonce), 0) != sizeof(nonce)) {
            throw std::runtime_error("cannot generate temporary pack name");
        }
        name_ = ".nextmud-" + std::to_string(nonce) + ".tmp";
        fd_ = openat(parent_, name_.c_str(), O_WRONLY | O_CLOEXEC | O_CREAT | O_EXCL, 0600);
        if (fd_ < 0) {
            failure("cannot create temporary pack");
        }
    }
    Temporary(const Temporary&) = delete;
    Temporary& operator=(const Temporary&) = delete;
    ~Temporary() {
        if (fd_ >= 0) {
            close(fd_);
        }
        if (!name_.empty()) {
            unlinkat(parent_, name_.c_str(), 0);
        }
    }

    Pack write_and_check(const std::vector<std::uint8_t>& bytes) {
        std::size_t pos = 0;
        while (pos < bytes.size()) {
            const auto n = write(fd_, bytes.data() + pos, bytes.size() - pos);
            if (n < 0 && errno == EINTR) {
                continue;
            }
            if (n <= 0) {
                failure("cannot write temporary pack");
            }
            pos += static_cast<std::size_t>(n);
        }
        if (fchmod(fd_, 0400) || fsync(fd_) || close(std::exchange(fd_, -1))) {
            failure("cannot finish temporary pack");
        }
        auto saved = Input(name_, parent_).read_file(max_pack_size);
        if (saved != bytes) {
            throw std::runtime_error("temporary pack changed during verification");
        }
        return Pack(std::move(saved));
    }

    void publish(const std::filesystem::path& name, bool replace) {
        if (renameat2(parent_, name_.c_str(), parent_, name.c_str(), replace ? 0 : RENAME_NOREPLACE)) {
            failure("cannot publish pack");
        }
        name_.clear();
    }
};

} // namespace

Pack read_pack(const std::filesystem::path& file) {
    return Pack(Input(file).read_file(max_pack_size));
}

Pack publish_pack(const std::filesystem::path& file, const std::vector<std::uint8_t>& bytes) {
    const auto name = file.filename();
    const Input parent(file.has_parent_path() ? file.parent_path() : ".");
    struct stat info{};
    const bool replace = fstatat(parent.fd, name.c_str(), &info, AT_SYMLINK_NOFOLLOW) == 0;
    if (replace) {
        if (!S_ISREG(info.st_mode)) {
            throw std::runtime_error("output is not a regular pack file");
        }
        // A mistaken output argument must not replace a source, save or unrelated file.
        static_cast<void>(Pack(Input(name, parent.fd).read_file(max_pack_size)));
    } else if (errno != ENOENT) {
        failure("cannot inspect output");
    }
    Temporary temp(parent.fd);
    auto pack = temp.write_and_check(bytes);
    temp.publish(name, replace);
    return pack;
}

} // namespace nextmud
