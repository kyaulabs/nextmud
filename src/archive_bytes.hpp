#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nextmud::archive {

using Bytes = std::span<const std::uint8_t>;

inline Bytes slice(Bytes bytes, std::size_t offset, std::size_t size) {
    if (offset > bytes.size() || size > bytes.size() - offset) {
        throw std::runtime_error("range outside archive or table at offset " + std::to_string(offset));
    }
    return bytes.subspan(offset, size);
}

using Ranges = std::vector<std::pair<std::size_t, std::size_t>>;

inline void check_disjoint(Ranges& ranges) {
    std::ranges::sort(ranges);
    for (std::size_t i = 1; i < ranges.size(); ++i) {
        if (ranges[i].first < ranges[i - 1].second) {
            throw std::runtime_error("overlapping regions at byte " + std::to_string(ranges[i].first));
        }
    }
}

inline std::uint16_t u16(Bytes bytes, std::size_t offset) {
    const auto field = slice(bytes, offset, 2);
    return static_cast<std::uint16_t>(field[0] | (unsigned{field[1]} << 8u));
}

inline std::uint32_t u32(Bytes bytes, std::size_t offset) {
    return u16(bytes, offset) | (std::uint32_t{u16(bytes, offset + 2)} << 16u);
}

inline std::string component(std::string_view name) {
    if (name.empty() || name.size() > 255 || name.front() == '.') {
        throw std::runtime_error("unsafe path component");
    }
    std::string folded(name);
    for (char& c : folded) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
        if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
            c != '_' && c != '-' && c != '.') {
            throw std::runtime_error("unsafe path component");
        }
    }
    return folded;
}

inline std::string component(Bytes bytes) {
    return component(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

} // namespace nextmud::archive
