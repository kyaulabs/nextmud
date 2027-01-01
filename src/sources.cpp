#include "sources.hpp"
#include "archive_bytes.hpp"
#include "installshield.hpp"
#include "zip.hpp"

#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <linux/openat2.h>
#include <memory>
#include <set>
#include <stdexcept>
#include <string_view>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace nextmud {
namespace {

using Buffer = std::vector<std::uint8_t>;
constexpr char installer[] = "WCCMMUD.Z";

struct Input {
    int fd;
    struct stat info{};

    explicit Input(const std::filesystem::path& path, int parent = AT_FDCWD) {
        open_how options{};
        options.flags = O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY;
        options.resolve = RESOLVE_NO_SYMLINKS;
        fd = static_cast<int>(syscall(SYS_openat2, parent, path.c_str(), &options, sizeof(options)));
        if (fd < 0) {
            throw std::system_error(errno, std::generic_category(), "cannot open import source");
        }
        if (fstat(fd, &info) != 0) {
            const int error = errno;
            close(fd);
            throw std::system_error(error, std::generic_category(), "cannot inspect import source");
        }
    }
    ~Input() {
        if (fd >= 0) {
            close(fd);
        }
    }
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;

    Buffer read_file() const {
        if (!S_ISREG(info.st_mode) || info.st_size < 0 || std::cmp_greater(info.st_size, max_file_size)) {
            throw std::runtime_error("expected a regular file within the import size limit");
        }
        Buffer bytes(static_cast<std::size_t>(info.st_size));
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const auto count = read(fd, bytes.data() + offset, bytes.size() - offset);
            if (count < 0 && errno == EINTR) {
                continue;
            }
            if (count <= 0) {
                throw std::runtime_error("short read from import source");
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

Buffer read_directory(Input& input, ExpansionBudget& budget) {
    auto close_dir = [](DIR* dir) { closedir(dir); };
    std::unique_ptr<DIR, decltype(close_dir)> directory(fdopendir(input.fd), close_dir);
    if (!directory) {
        throw std::system_error(errno, std::generic_category(), "cannot open import directory");
    }
    input.fd = -1; // fdopendir owns the descriptor now.
    const int parent = dirfd(directory.get());
    std::set<std::string> names;
    std::string match;
    for (;;) {
        errno = 0;
        const auto* entry = readdir(directory.get());
        if (!entry) {
            if (errno != 0) {
                throw std::system_error(errno, std::generic_category(), "cannot read import directory");
            }
            break;
        }
        const std::string_view name = entry->d_name;
        if (name == "." || name == "..") {
            continue;
        }
        const auto folded = archive::component(name);
        if (names.size() >= max_entries || !names.insert(folded).second) {
            throw std::runtime_error("duplicate path or too many import directory entries");
        }
        struct stat info{};
        if (fstatat(parent, entry->d_name, &info, AT_SYMLINK_NOFOLLOW) != 0 || S_ISLNK(info.st_mode)) {
            throw std::runtime_error("unsafe import directory entry");
        }
        if (folded == installer) {
            match = name;
        }
    }
    if (match.empty()) {
        throw std::runtime_error("directory: missing root WCCMMUD.Z");
    }
    const Input file(match, parent);
    auto bytes = file.read_file();
    if (!budget.charge(bytes.size())) {
        throw std::runtime_error("WCCMMUD.Z: expansion budget exceeded");
    }
    return bytes;
}

Buffer read_installer(const std::filesystem::path& source, ExpansionBudget& budget) {
    Input input(source);
    if (S_ISDIR(input.info.st_mode)) {
        return read_directory(input, budget);
    }
    auto root = read_zip(input.read_file(), budget, installer);
    if (root.empty()) {
        throw std::runtime_error("ZIP: missing root WCCMMUD.Z");
    }
    return std::move(root.begin()->second);
}

} // namespace

SourceFiles read_sources(const std::filesystem::path& source) {
    ExpansionBudget budget;
    const auto bytes = read_installer(source, budget);
    const auto index = index_installshield(bytes);
    auto read_member = [&](const std::string& name) {
        const auto entry = index.find(name);
        if (entry == index.end()) {
            throw std::runtime_error("WCCMMUD.Z: missing root " + name);
        }
        try {
            return read_installshield_member(bytes, entry->second, budget);
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(name + ": " + error.what());
        }
    };

    SourceFiles files;
    for (const auto name : {"WCCRACE2.VIR", "WCCCLAS2.VIR", "WCCMP002.VIR", "WCCSHOP2.VIR",
                            "WCCITEM2.VIR", "WCCSPEL2.VIR", "WCCKNMS2.VIR", "WCCMSG2.VIR",
                            "WCCTEXT2.VIR", "WCCACTS2.VIR", "WCCUPDA2.DAT", "WCCMMHLP.MSG",
                            "WCCTEXT.MSG", "WCCMAP01.ANS"}) {
        files.emplace(name, read_member(name));
    }
    for (const std::string type : {"BAN", "EMB", "HSE", "STA", "STO"}) {
        const auto name = "WCC" + type + ".ZIP";
        const auto nested = read_member(name);
        try {
            auto members = read_zip(nested, budget);
            if (members.empty()) {
                throw std::runtime_error("empty resource archive");
            }
            for (auto& [key, content] : members) {
                if (!key.ends_with('.' + type)) {
                    throw std::runtime_error("unexpected resource extension");
                }
                files.emplace(name + '/' + key, std::move(content));
            }
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(name + ": " + error.what());
        }
    }
    return files;
}

} // namespace nextmud
