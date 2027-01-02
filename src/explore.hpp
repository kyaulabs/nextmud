#pragma once

#include "character.hpp"
#include "inventory.hpp"
#include "room.hpp"

#include <map>
#include <optional>
#include <set>
#include <utility>

namespace nextmud {

enum class Event {
    room, exits, brief, verbose, stats, blocked, locked, closed_door, pick_failed, unlocked, opened, closed,
    gate_locked, gate_pick_failed, gate_unlocked, gate_opened, gate_closed, gate_already_open, gate_not_open,
    blocked_locked_gate, blocked_closed_gate,
    no_exit, lock_missing_direction, lock_invalid_direction, no_lock_benefit,
    relocked, close_before_lock, gate_relocked, gate_close_before_lock,
    search_miss, discovered, inventory, keys, taken, dropped, full, floor_full,
    help, topics, resource, unavailable, quit, unknown
};

struct CarriedItem {
    std::string name;
    int charges;
    bool key;
};

struct Reply {
    Event event;
    std::string name{};
    std::vector<std::string> lines{};
    std::vector<std::string> exits{};
    std::vector<std::uint8_t> body{};
    std::vector<std::string> items{};
    std::vector<CarriedItem> carried{};
    int weight{};
    int capacity{};
};

inline constexpr std::size_t max_command = 256;
using DoorKey = std::pair<RoomId, std::size_t>; // Lower room ID and its direction slot.

enum class Practice { doors, search, gate };

// One transient session. The verified pack must outlive the session.
class Explorer {
public:
    explicit Explorer(const Pack& pack);
    Explorer(Pack&&) = delete;
    Explorer(const Pack& pack, RoomId start);
    Explorer(Pack&&, RoomId) = delete;
    Explorer(const Pack& pack, CharacterChoice choice, Practice practice = Practice::doors);
    Explorer(Pack&&, CharacterChoice, Practice = Practice::doors) = delete;
    [[nodiscard]] RoomId location() const { return location_; }
    [[nodiscard]] Reply command(std::string_view input);
private:
    enum class View { full, brief, exits };
    enum class Door { locked, closed, open };
    [[nodiscard]] Reply describe(archive::Bytes room, View view = View::full);
    [[nodiscard]] Door state(DoorKey key, const Exit& exit) const;
    [[nodiscard]] Reply operate(DoorKey key, std::string_view verb, const Exit& exit);
    const Pack& pack_;
    RoomId location_;
    Record room_;
    bool brief_{};
    std::optional<Character> character_;
    Inventory inventory_;
    std::map<DoorKey, Door> doors_;
    std::set<std::pair<RoomId, std::size_t>> discoveries_; // One side only, unlike a door.
};

} // namespace nextmud
