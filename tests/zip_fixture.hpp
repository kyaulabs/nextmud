#pragma once

#include "fixture.hpp"

#include <string>

namespace test_data {

struct ZipFile {
    std::string name;
    Bytes packed;
    std::uint32_t size;
    std::uint32_t crc;
    std::uint16_t method = 0;
};

inline Bytes zip(const std::vector<ZipFile>& files) {
    Bytes out;
    Bytes directory;
    for (const auto& file : files) {
        const auto local = out.size();
        const auto entry = directory.size();
        out.resize(local + 30);
        directory.resize(entry + 46);
        put32(out, local, 0x04034b50);
        put32(directory, entry, 0x02014b50);
        put32(directory, entry + 42, static_cast<std::uint32_t>(local));
        auto fields = [&](Bytes& target, std::size_t offset) {
            put16(target, offset, 20);
            put16(target, offset + 4, file.method);
            put32(target, offset + 10, file.crc);
            put32(target, offset + 14, static_cast<std::uint32_t>(file.packed.size()));
            put32(target, offset + 18, file.size);
            put16(target, offset + 22, static_cast<std::uint16_t>(file.name.size()));
            target.insert(target.end(), file.name.begin(), file.name.end());
        };
        fields(out, local + 4);
        fields(directory, entry + 6);
        out.insert(out.end(), file.packed.begin(), file.packed.end());
    }
    const auto start = out.size();
    out.insert(out.end(), directory.begin(), directory.end());
    const auto end = out.size();
    out.resize(end + 22);
    put32(out, end, 0x06054b50);
    put16(out, end + 8, static_cast<std::uint16_t>(files.size()));
    put16(out, end + 10, static_cast<std::uint16_t>(files.size()));
    put32(out, end + 12, static_cast<std::uint32_t>(directory.size()));
    put32(out, end + 16, static_cast<std::uint32_t>(start));
    return out;
}

} // namespace test_data
