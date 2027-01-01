#include "installshield.hpp"

#include <algorithm>
#include <cstddef>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace nextmud {
namespace {

using Bytes = std::span<const std::uint8_t>;
constexpr std::size_t header_size = 59;
constexpr std::size_t max_file_size = std::size_t{128} * 1024 * 1024;
constexpr unsigned max_entries = 1024;

Bytes slice(Bytes bytes, std::size_t offset, std::size_t size) {
    if (offset > bytes.size() || size > bytes.size() - offset) {
        throw std::runtime_error("WCCMMUD.Z: range outside archive or table");
    }
    return bytes.subspan(offset, size);
}

std::uint16_t u16(Bytes bytes, std::size_t offset) {
    const auto field = slice(bytes, offset, 2);
    return static_cast<std::uint16_t>(field[0] | (unsigned{field[1]} << 8u));
}

std::uint32_t u32(Bytes bytes, std::size_t offset) {
    return u16(bytes, offset) | (std::uint32_t{u16(bytes, offset + 2)} << 16u);
}

std::string component(Bytes bytes) {
    if (bytes.empty() || bytes.size() > 255 || bytes.front() == '.') {
        throw std::runtime_error("WCCMMUD.Z: unsafe path component");
    }
    std::string name;
    for (auto byte : bytes) {
        if (byte >= 'a' && byte <= 'z') {
            byte -= 'a' - 'A';
        }
        if (!(byte >= 'A' && byte <= 'Z') && !(byte >= '0' && byte <= '9') &&
            byte != '_' && byte != '-' && byte != '.') {
            throw std::runtime_error("WCCMMUD.Z: unsafe path component");
        }
        name.push_back(static_cast<char>(byte));
    }
    return name;
}

} // namespace

ArchiveIndex index_installshield(Bytes archive) {
    if (archive.size() < header_size || archive.size() > max_file_size ||
        u32(archive, 0) != 0x8c655d13 || u32(archive, 18) != archive.size()) {
        throw std::runtime_error("WCCMMUD.Z: invalid header signature or size");
    }
    const auto file_count = u16(archive, 12);
    const auto directory_count = u16(archive, 49);
    if (file_count > max_entries || directory_count > max_entries) {
        throw std::runtime_error("WCCMMUD.Z: header entry count exceeds limit");
    }

    std::vector<std::pair<std::size_t, std::size_t>> ranges{{0, header_size}};
    auto region = [&](std::size_t offset, std::size_t size) {
        const auto bytes = slice(archive, offset, size);
        ranges.emplace_back(offset, offset + size);
        return bytes;
    };
    auto directories = region(u32(archive, 41), u32(archive, 45));
    auto files = region(u32(archive, 51), u32(archive, 55));
    struct Directory {
        std::string prefix;
        unsigned remaining;
    };
    std::vector<Directory> folders;
    std::set<std::string> directory_names;
    for (unsigned i = 0; i < directory_count; ++i) {
        const auto entry = slice(directories, 0, u16(directories, 2));
        const auto length = u16(entry, 4);
        if (entry.size() != 11u + length) {
            throw std::runtime_error("WCCMMUD.Z: invalid directory table entry " + std::to_string(i));
        }
        const auto name = length == 0 ? "" : component(entry.subspan(6, length));
        if (!directory_names.insert(name).second) {
            throw std::runtime_error("WCCMMUD.Z: duplicate path in directory table");
        }
        folders.push_back({name.empty() ? "" : name + '/', u16(entry, 0)});
        directories = directories.subspan(entry.size());
    }

    if (!directories.empty()) {
        throw std::runtime_error("WCCMMUD.Z: trailing directory table data");
    }

    ArchiveIndex index;
    for (unsigned i = 0; i < file_count; ++i) {
        const auto entry = slice(files, 0, u16(files, 23));
        const auto directory = u16(entry, 1);
        if (entry.size() < 43 || entry.size() != 43u + entry[29] ||
            directory >= folders.size() || !folders[directory].remaining) {
            throw std::runtime_error("WCCMMUD.Z: invalid file table entry " + std::to_string(i));
        }
        --folders[directory].remaining;
        const auto path = folders[directory].prefix + component(entry.subspan(30, entry[29]));
        const ArchiveMember member{u32(entry, 11), u32(entry, 7), u32(entry, 3)};
        if (member.unpacked_size > max_file_size || member.packed_size == 0) {
            throw std::runtime_error("WCCMMUD.Z: size out of range in file entry " + std::to_string(i));
        }
        region(member.offset, member.packed_size);
        if (directory_names.contains(path) || !index.emplace(path, member).second) {
            throw std::runtime_error("WCCMMUD.Z: duplicate path in file entry " + std::to_string(i));
        }
        files = files.subspan(entry.size());
    }
    if (!files.empty() || std::ranges::any_of(folders, &Directory::remaining)) {
        throw std::runtime_error("WCCMMUD.Z: table counts disagree");
    }

    std::ranges::sort(ranges);
    for (std::size_t i = 1; i < ranges.size(); ++i) {
        if (ranges[i].first < ranges[i - 1].second) {
            throw std::runtime_error("WCCMMUD.Z: overlapping regions at byte " +
                                     std::to_string(ranges[i].first));
        }
    }
    return index;
}

} // namespace nextmud
