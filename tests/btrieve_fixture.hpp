#pragma once

#include "fixture.hpp"

namespace test_data {

template<char type>
void page_id(Bytes& bytes, std::size_t at, std::uint32_t number) {
    bytes.at(at) = static_cast<std::uint8_t>(number >> 16u);
    bytes.at(at + 1) = static_cast<std::uint8_t>(type);
    put16(bytes, at + 2, static_cast<std::uint16_t>(number));
}

inline Bytes v5(std::uint16_t fixed) {
    Bytes bytes(std::size_t{2} * 4096);
    bytes[7] = 4;
    put16(bytes, 8, 4096);
    put32(bytes, 0x10, 0xffffffff);
    put16(bytes, 0x16, fixed);
    put16(bytes, 0x18, fixed);
    put16(bytes, 0x1c, 1);
    put16(bytes, 0x28, 2);
    bytes[4096 + 5] = 0x80;
    return bytes;
}

inline Bytes v6(std::uint16_t size, std::uint16_t fixed, bool variable = false) {
    Bytes bytes(std::size_t{6} * size);
    for (std::size_t i = 0; i < 2; ++i) {
        const auto fc = i * size;
        put16(bytes, fc, 0x4346);
        put32(bytes, fc + 4, i == 0 ? 1 : 65536);
        put16(bytes, fc + 8, size);
        put32(bytes, fc + 0x10, 0xffffffff);
        put16(bytes, fc + 0x16, fixed);
        put16(bytes, fc + 0x18, static_cast<std::uint16_t>(fixed + (variable ? 6 : 2)));
        put16(bytes, fc + 0x1c, static_cast<std::uint16_t>(i));
        put16(bytes, fc + 0x28, 2);
        if (variable) {
            bytes.at(fc + 0x38) = 0xff;
            put16(bytes, fc + 0x106, 1);
        }
        const auto pat = (i + 2) * size;
        put16(bytes, pat, 0x5050);
        put16(bytes, pat + 2, 1);
        put32(bytes, pat + 4, i == 0 ? 3 : 2);
        page_id<'D'>(bytes, pat + 8, i == 0 ? 4 : 5);
        const auto data = (i + 4) * size;
        page_id<'D'>(bytes, data, 1);
        bytes.at(data + 5) = 0x80;
    }
    return bytes;
}

} // namespace test_data
