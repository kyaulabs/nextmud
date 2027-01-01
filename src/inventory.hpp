#pragma once

#include "pack.hpp"

#include <map>

namespace nextmud {

struct Reply;

// Temporary character inventory and per-room floors. No pack records are modified.
class Inventory {
public:
    [[nodiscard]] std::vector<std::string> visible(const Pack& pack, archive::Bytes room);
    [[nodiscard]] Reply list(bool keys_only, int capacity) const;
    [[nodiscard]] Reply take(const Pack& pack, archive::Bytes room, std::string_view query, int capacity);
    [[nodiscard]] Reply drop(const Pack& pack, archive::Bytes room, std::string_view query);
    [[nodiscard]] static bool simple_key(const Pack& pack, std::uint32_t id);
    [[nodiscard]] bool use_key(std::string_view query, std::uint32_t required);
private:
    struct Item {
        std::uint32_t id;
        std::string name;
        int weight;
        int charges;
        bool key;
        bool portable;
        int copies;
    };
    using Items = std::vector<Item>;
    [[nodiscard]] Items& floor(const Pack& pack, archive::Bytes room);
    static Items::iterator match(Items& items, std::string_view query);
    static bool conflicts(const Items& items, const Item& incoming);
    [[nodiscard]] int weight() const;
    Items carried_;
    std::map<RoomId, Items> floors_;
};

} // namespace nextmud
