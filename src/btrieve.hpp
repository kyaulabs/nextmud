#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace nextmud {

struct StringField {
    std::size_t offset;
    std::size_t width;
    std::size_t count;
    bool must_be_empty = false;
};

struct DatabaseLayout {
    const char* name;
    std::size_t page_size;
    std::size_t fixed;
    std::size_t stride;
    StringField strings[4]{};
};

// Worldgroup NT offsets in the logical image, not the packed conversion maps.
// The first ten layouts are in update type order (1–10).
inline constexpr DatabaseLayout databases[]{
    {"WCCRACE2.VIR", 4096, 126, 128, {{2, 30, 1}, {92, 6, 1}}},
    {"WCCCLAS2.VIR", 4096, 156, 158, {{2, 30, 1}, {94, 6, 1}}},
    {"WCCMP002.VIR", 4096, 1544, 1546, {{261, 53, 1}, {314, 71, 7}, {811, 13, 1}, {1092, 30, 1, true}}},
    {"WCCSHOP2.VIR", 4096, 504, 506, {{4, 40, 1}, {44, 53, 3}}},
    {"WCCITEM2.VIR", 4096, 1072, 1072, {{173, 30, 1}, {203, 61, 9}}},
    {"WCCSPEL2.VIR", 4096, 260, 262, {{2, 30, 1}, {32, 51, 2}, {140, 21, 1}, {250, 6, 1}}},
    {"WCCKNMS2.VIR", 1536, 756, 758, {{54, 30, 1}, {468, 71, 4}}},
    {"WCCMSG2.VIR", 4096, 256, 258, {{4, 82, 3}}},
    {"WCCTEXT2.VIR", 2048, 24, 30, {{24, 2000, 1}}},
    {"WCCACTS2.VIR", 4096, 1010, 1012, {{0, 30, 1}, {30, 80, 11}}},
    {"WCCUPDA2.DAT", 4096, 2020, 2020},
};

struct Record {
    std::size_t offset; // Byte offset in the unpacked database or verified pack.
    std::vector<std::uint8_t> image;
};

// Return owned logical images, including bytes after NUL, without slot metadata.
// Only the named stock database layouts are supported. Throws on malformed input.
[[nodiscard]] std::vector<Record> read_records(std::string_view name,
                                               std::span<const std::uint8_t> bytes);

} // namespace nextmud
