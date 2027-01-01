#pragma once

#include "import_limits.hpp"

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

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

// Decode a bounded DCL member (uncoded literals, 4 KiB dictionary). A failed
// read throws std::runtime_error and aborts the import, not just this member.
[[nodiscard]] std::vector<std::uint8_t> read_installshield_member(
    std::span<const std::uint8_t> archive, ArchiveMember member, ExpansionBudget& budget);

} // namespace nextmud
