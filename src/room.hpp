#pragma once

#include "archive_bytes.hpp"

namespace nextmud {

struct RoomId {
    std::uint32_t map;
    std::uint32_t room;
    bool operator==(const RoomId&) const = default;
};

struct Exit {
    RoomId target;
    std::uint16_t type;
    bool extra_parameters;
};

// The ten slots are parallel arrays, not ten adjacent exit structures.
inline Exit room_exit(archive::Bytes image, std::size_t slot) {
    const auto map = archive::u32(image, 0);
    const auto type = archive::u16(image, 0x360 + 2 * slot);
    const auto first = archive::u32(image, 0x374 + 4 * slot);
    const auto number = archive::u32(image, 0x338 + 4 * slot);
    const bool extra = (type != 8 && first) || archive::u16(image, 0x39c + 2 * slot) ||
                       archive::u32(image, 0x3b0 + 4 * slot) || archive::u32(image, 0x3d8 + 4 * slot);
    return {{type == 8 ? first : map, number}, type, extra};
}

} // namespace nextmud
