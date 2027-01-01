#pragma once

#include "btrieve_fixture.hpp"
#include "sources.hpp"

#include <algorithm>
#include <array>

namespace test_data {

constexpr std::size_t fixed_slot = 4 * 4096 + 8;
constexpr std::size_t text_slot = 4 * 2048 + 8;
constexpr std::size_t body = 5 * 2048 + 16;

// Store two updates per physical page, in reverse sequence order.
inline std::size_t update_at(std::size_t type) {
    const auto index = 10 - type;
    return (1 + index / 2) * 4096 + 6 + (index % 2) * 2020;
}

inline nextmud::SourceFiles world_files() {
    nextmud::SourceFiles files;
    auto updates = v5(2020);
    updates.resize(std::size_t{6} * 4096);
    put16(updates, 0x28, 6);
    put16(updates, 0x1c, 10);
    for (std::size_t i = 1; i <= 5; ++i) {
        updates[i * 4096 + 5] = 0x80;
    }
    constexpr std::array names{"WCCRACE2.VIR", "WCCCLAS2.VIR", "WCCMP002.VIR", "WCCSHOP2.VIR",
                               "WCCITEM2.VIR", "WCCSPEL2.VIR", "WCCKNMS2.VIR", "WCCMSG2.VIR",
                               "WCCTEXT2.VIR", "WCCACTS2.VIR"};
    constexpr std::array<std::uint16_t, 10> widths{126, 156, 1544, 504, 1072, 260, 756, 256, 24, 1010};
    for (std::size_t type = 1; type <= names.size(); ++type) {
        const std::uint16_t size = type == 7 ? 1536 : type == 9 ? 2048 : 4096;
        const auto width = widths[type - 1];
        auto& bytes = files[names[type - 1]];
        bytes = type == 5 ? v5(width) : v6(size, width, type == 9);
        const std::size_t slot = type == 5 ? 4096 + 6 : 4u * size + 8;
        if (type != 5) {
            bytes[slot - 2] = 1;
        }
        if (type == 9) {
            put16(bytes, size + 0x28, 3);
            page_id<'V'>(bytes, 2u * size + 12, 5);
            page_id<'V'>(bytes, std::size_t{5} * size, 2);
            bytes[slot + 25] = 2;
            put16(bytes, 5u * size + 10, 1);
            put16(bytes, bytes.size() - 2, 12);
            put16(bytes, bytes.size() - 4, 2016);
            bytes[body - 1] = 255;
            bytes[body] = 'T';
        } else if (type == 10) {
            bytes[slot] = 'g';
            bytes[slot + 1] = 'O';
        } else if (type == 1 || type == 2 || type == 6) {
            put16(bytes, slot, 0x8001);
            bytes[slot + 2] = 'A';
        } else {
            put32(bytes, slot, 0x80000001);
            if (type == 3) {
                put32(bytes, slot + 4, 42);
            }
        }
        const auto at = update_at(type);
        put32(updates, at, static_cast<std::uint32_t>(type));
        updates[at + 4] = static_cast<std::uint8_t>(type);
        std::copy_n(bytes.data() + slot, width, updates.data() + at + 8);
        if (type == 9) {
            std::copy_n(bytes.data() + body, 1988, updates.data() + at + 32);
        }
    }
    files["WCCUPDA2.DAT"] = std::move(updates);
    files["WCCMMHLP.MSG"] = {'A', 'B', 'C', 'D', '1', ' ', '{', 'h', '}'};
    files["WCCTEXT.MSG"] = {'A', 'B', 'C', 'D', '1', ' ', '{', 'u', '{', 'i', '}', 0x80, '}'};
    files["WCCMAP01.ANS"] = {0x1b, 0xff, '\r', '\n'};
    for (std::string type : {"BAN", "EMB", "HSE", "STA", "STO"}) {
        files["WCC" + type + ".ZIP/TEST." + type] = {'l', 'a', 's', 't'};
    }
    return files;
}

} // namespace test_data
