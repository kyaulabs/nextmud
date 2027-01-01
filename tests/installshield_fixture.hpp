#pragma once

#include "fixture.hpp"

#include <algorithm>
#include <string>

namespace test_data {

struct Member {
    std::string name;
    Bytes content;
    bool is_template = false;
};

// Literal-only DCL: 0 flag + 8 low-first bits per byte, then an end code.
inline void append_dcl(Bytes& bytes, const Bytes& content) {
    bytes.insert(bytes.end(), {0, 6});
    unsigned used = 0;
    auto write = [&](unsigned value, unsigned width) {
        for (unsigned i = 0; i < width; ++i) {
            if (used == 0) {
                bytes.push_back(0);
            }
            bytes.back() |= static_cast<std::uint8_t>(((value >> i) & 1u) << used);
            used = (used + 1) % 8;
        }
    };
    for (auto byte : content) {
        write(unsigned{byte} << 1u, 9);
    }
    write(0xff01, 16);
}

inline Bytes installshield(const std::vector<Member>& members) {
    Bytes bytes(255);
    Bytes table;
    std::uint16_t templates = 0;
    for (const auto& member : members) {
        const auto offset = bytes.size();
        append_dcl(bytes, member.content);
        const auto pos = table.size();
        const auto length = 43 + member.name.size();
        table.resize(pos + length);
        put16(table, pos + 1, member.is_template ? 1 : 0);
        put32(table, pos + 3, static_cast<std::uint32_t>(member.content.size()));
        put32(table, pos + 7, static_cast<std::uint32_t>(bytes.size() - offset));
        put32(table, pos + 11, static_cast<std::uint32_t>(offset));
        put16(table, pos + 23, static_cast<std::uint16_t>(length));
        table[pos + 29] = static_cast<std::uint8_t>(member.name.size());
        std::copy(member.name.begin(), member.name.end(), table.data() + pos + 30);
        if (member.is_template) {
            ++templates;
        }
    }
    const auto dirs = bytes.size();
    bytes.resize(dirs + 30);
    put16(bytes, dirs, static_cast<std::uint16_t>(members.size() - templates));
    put16(bytes, dirs + 2, 11);
    put16(bytes, dirs + 11, templates);
    put16(bytes, dirs + 13, 19);
    put16(bytes, dirs + 15, 8);
    std::copy_n("gcvirdat", 8, bytes.data() + dirs + 17);
    put32(bytes, 0, 0x8c655d13);
    put16(bytes, 12, static_cast<std::uint16_t>(members.size()));
    put32(bytes, 41, static_cast<std::uint32_t>(dirs));
    put32(bytes, 45, 30);
    put16(bytes, 49, 2);
    put32(bytes, 51, static_cast<std::uint32_t>(bytes.size()));
    put32(bytes, 55, static_cast<std::uint32_t>(table.size()));
    bytes.insert(bytes.end(), table.begin(), table.end());
    put32(bytes, 18, static_cast<std::uint32_t>(bytes.size()));
    return bytes;
}

} // namespace test_data
