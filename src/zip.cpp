#include "zip.hpp"
#include "archive_bytes.hpp"

#define ZLIB_CONST
#include <zlib.h>

#include <algorithm>
#include <cstddef>
#include <stdexcept>

namespace nextmud {
namespace {

using archive::Bytes;
using archive::slice;
using archive::u16;
using archive::u32;

std::string folded_path(Bytes name) {
    std::string path;
    while (!name.empty()) {
        const auto slash = std::ranges::find(name, '/');
        const auto count = static_cast<std::size_t>(slash - name.begin());
        path += archive::component(name.first(count));
        if (slash == name.end()) {
            break;
        }
        path += '/';
        name = name.subspan(count + 1);
    }
    return path;
}

void check_extra(Bytes fields) {
    while (!fields.empty()) {
        if (u16(fields, 0) == 1) {
            throw std::runtime_error("ZIP: unsupported ZIP64 extra field");
        }
        const auto field = slice(fields, 0, 4u + u16(fields, 2));
        fields = fields.subspan(field.size());
    }
}

void check_profile(Bytes header, const std::string& path) {
    const auto method = u16(header, 10);
    const auto allowed_flags = method == 8 ? 0x806u : 0x800u; // UTF-8 and DEFLATE options
    const auto attributes = u32(header, 38);
    const auto unix_type = (attributes >> 16u) & 0170000u;
    const bool directory = path.back() == '/';
    if (u16(header, 6) > 20 || u16(header, 34) != 0 || (method != 0 && method != 8) ||
        (u16(header, 8) & ~allowed_flags) != 0 || (attributes & 0x400u) != 0 ||
        (unix_type != 0 && unix_type != (directory ? 0040000u : 0100000u)) ||
        ((attributes & 0x10u) != 0 && !directory) || (directory && u32(header, 24) != 0)) {
        throw std::runtime_error("ZIP: unsupported entry " + path);
    }
    if (u32(header, 24) > max_file_size) {
        throw std::runtime_error("ZIP: file exceeds expansion budget");
    }
    if (method == 0 && u32(header, 20) != u32(header, 24)) {
        throw std::runtime_error("ZIP: invalid stored length");
    }
}

std::vector<std::uint8_t> expand(Bytes packed, std::uint32_t size, unsigned method) {
    if (method == 0 && packed.size() == size) {
        return {packed.begin(), packed.end()};
    }
    if (method != 8) {
        throw std::runtime_error("ZIP: invalid stored size or unsupported method");
    }

    std::vector<std::uint8_t> output(size);
    // Raw DEFLATE has no zlib wrapper. Even an empty stream needs output space.
    std::uint8_t dummy{};
    z_stream stream{};
    stream.next_in = packed.data();
    stream.avail_in = static_cast<uInt>(packed.size());
    stream.next_out = size == 0 ? &dummy : output.data();
    stream.avail_out = size == 0 ? 1 : size;
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        throw std::runtime_error("ZIP: cannot initialize DEFLATE");
    }
    const int status = inflate(&stream, Z_FINISH);
    inflateEnd(&stream);
    if (status != Z_STREAM_END || stream.avail_in != 0 || stream.total_out != size) {
        throw std::runtime_error("ZIP: invalid DEFLATE stream or length");
    }
    return output;
}

} // namespace

SourceFiles read_zip(Bytes bytes, ExpansionBudget& budget, std::string_view only) {
    if (bytes.size() < 22 || bytes.size() > max_file_size) {
        throw std::runtime_error("ZIP: invalid archive size");
    }
    const auto end = bytes.last(22);
    const auto count = u16(end, 10);
    const auto start = u32(end, 16);
    if (u32(end, 0) != 0x06054b50 || u32(end, 4) != 0 || u16(end, 8) != count ||
        u16(end, 20) != 0 || count > max_entries || start > bytes.size() - 22 ||
        u32(end, 12) != bytes.size() - 22 - start) {
        throw std::runtime_error("ZIP: invalid central directory");
    }
    auto directory = bytes.subspan(start, u32(end, 12));
    const auto data = bytes.first(start);
    struct Member {
        Bytes packed;
        std::uint32_t size;
        std::uint32_t crc;
        unsigned method;
    };
    archive::Ranges ranges;
    std::map<std::string, Member> members;
    for (unsigned i = 0; i < count; ++i) {
        const auto header = slice(directory, 0, 46);
        const auto length = u16(header, 28);
        const auto entry = slice(directory, 0, 46u + length + u16(header, 30) + u16(header, 32));
        directory = directory.subspan(entry.size());
        if (u32(header, 0) != 0x02014b50 || length == 0 || length > 255) {
            throw std::runtime_error("ZIP: invalid file entry " + std::to_string(i));
        }
        const auto name = entry.subspan(46, length);
        const auto path = folded_path(name);
        if (only.empty() && path.find('/') != std::string::npos) {
            throw std::runtime_error("ZIP: resource archives must be flat");
        }
        check_profile(header, path);
        check_extra(entry.subspan(46u + length, u16(header, 30)));
        const std::size_t offset = u32(header, 42);
        const auto local = slice(data, offset, 30);
        // The local and central records must agree on the stream, even for
        // unselected entries. Never use a second name to decide what to read.
        if (u32(local, 0) != 0x04034b50 || u16(local, 4) != u16(header, 6) ||
            u16(local, 6) != u16(header, 8) || u16(local, 8) != u16(header, 10) ||
            u32(local, 14) != u32(header, 16) ||
            u32(local, 18) != u32(header, 20) || u32(local, 22) != u32(header, 24) ||
            u16(local, 26) != length || !std::ranges::equal(name, slice(data, offset + 30, length))) {
            throw std::runtime_error("ZIP: inconsistent local header at byte " + std::to_string(offset));
        }
        check_extra(slice(data, offset + 30 + length, u16(local, 28)));
        const auto begin = offset + 30 + length + u16(local, 28);
        const auto packed = slice(data, begin, u32(header, 20));
        ranges.emplace_back(offset, begin + packed.size());
        const Member member{packed, u32(header, 24), u32(header, 16), u16(header, 10)};
        if (!members.emplace(path, member).second) {
            throw std::runtime_error("ZIP: duplicate path " + path);
        }
    }
    archive::check_disjoint(ranges);
    if (!directory.empty()) {
        throw std::runtime_error("ZIP: central directory count mismatch");
    }
    for (const auto& [path, member] : members) {
        const auto prefix = path + '/';
        const auto child = members.lower_bound(prefix);
        if (child != members.end() && child->first.starts_with(prefix)) {
            throw std::runtime_error("ZIP: file/directory conflict at " + path);
        }
    }

    SourceFiles result;
    for (const auto& [path, member] : members) {
        if (path.back() == '/' || (!only.empty() && path != only)) {
            continue;
        }
        if (!budget.charge(member.size)) {
            throw std::runtime_error("ZIP: expansion budget exceeded");
        }
        auto& content = result[path];
        content = expand(member.packed, member.size, member.method);
        if (crc32(0, content.data(), member.size) != member.crc) {
            throw std::runtime_error("ZIP: CRC mismatch in " + path);
        }
    }
    return result;
}

} // namespace nextmud
