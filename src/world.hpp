#pragma once

#include "btrieve.hpp"
#include "sources.hpp"

#include <compare>
#include <map>
#include <string>

namespace nextmud {

// Wire values in WCCUPDA2.DAT, in the same order as the definition databases.
enum class Kind : std::uint8_t { race = 1, clas, room, shop, item, spell, monster, message, text, action };

struct DefinitionKey {
    Kind kind;
    // Unsigned ID, (map, room), or (text number, part). Actions use only name.
    std::uint32_t first = 0;
    std::uint32_t second = 0;
    std::string name{};
    auto operator<=>(const DefinitionKey&) const = default;
};

struct UnresolvedLink {
    std::uint32_t number;
    std::uint32_t part;
    std::uint32_t target;
};

struct World {
    std::map<DefinitionKey, Record> definitions;
    SourceFiles help;
    SourceFiles ui;
    SourceFiles maps;
    SourceFiles descriptions;
    std::size_t updates = 0;
    std::size_t short_texts = 0;
    std::size_t exits = 0;
    std::size_t missing_maps = 0;
    std::vector<UnresolvedLink> unresolved_links;
};

// Consume the in-memory files selected by read_sources. Never modify the installation.
[[nodiscard]] World read_world(SourceFiles files);

} // namespace nextmud
