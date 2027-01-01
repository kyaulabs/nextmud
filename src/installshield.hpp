#pragma once

#include <cstdint>
#include <map>
#include <span>
#include <string>

namespace nextmud {

struct ArchiveMember {
    std::uint32_t offset;
    std::uint32_t packed_size;
    std::uint32_t unpacked_size;
};

using ArchiveIndex = std::map<std::string, ArchiveMember>;

// Keys are uppercase ASCII paths. Offsets refer to the supplied WCCMMUD.Z bytes.
// Throws std::runtime_error for malformed metadata; does not decompress streams.
[[nodiscard]] ArchiveIndex index_installshield(std::span<const std::uint8_t> archive);

} // namespace nextmud
