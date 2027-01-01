#pragma once

#include "world.hpp"
#include "import_limits.hpp"
#include "room.hpp"

#include <filesystem>
#include <optional>
#include <string_view>

namespace nextmud {

[[nodiscard]] std::vector<std::uint8_t> encode_pack(const World& world);

// Own a verified snapshot. Lookup returns a copy, never a borrowed view into the pack.
class Pack {
public:
    explicit Pack(std::vector<std::uint8_t> bytes);
    // Restore NT offsets with zero-filled field tails; offset identifies the packed row.
    [[nodiscard]] std::optional<Record> find(DefinitionKey key) const;
    // Exact folded name in RACE or CLAS. Reject missing or ambiguous choices.
    [[nodiscard]] Record character_definition(Kind kind, std::string_view name) const;
    // A missing or oversized resource yields nullopt without copying its body.
    [[nodiscard]] std::optional<std::vector<std::uint8_t>> resource(
        std::string_view section, std::string key, std::size_t limit = max_file_size) const;
    [[nodiscard]] const ReferenceReport& references() const { return references_; }
    [[nodiscard]] RoomId room_id(std::size_t index) const;
    [[nodiscard]] std::vector<std::string> help_topics() const;
    [[nodiscard]] std::string identity() const;
    [[nodiscard]] std::size_t count(std::string_view section) const;
private:
    std::vector<std::uint8_t> bytes_;
    ReferenceReport references_;
};

[[nodiscard]] Pack read_pack(const std::filesystem::path& file);
// Use an existing operator-controlled directory with a single writer.
// Verify the saved bytes before atomically replacing an existing valid pack.
[[nodiscard]] Pack publish_pack(const std::filesystem::path& file, const std::vector<std::uint8_t>& bytes);

} // namespace nextmud
