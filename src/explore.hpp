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
    room, exits, brief, verbose, stats, health, blocked, locked, pick_failed, unlocked, opened, closed,
    gate_locked, gate_pick_failed, gate_unlocked, gate_opened, gate_closed, gate_already_open, gate_not_open,
    blocked_door_view, blocked_locked_door, blocked_closed_door, blocked_key_door,
    blocked_locked_gate, blocked_closed_gate,
    restricted, level_too_low, level_too_high, over_room_limit, low_arena_health,
    no_exit, lock_missing_direction, lock_invalid_direction, no_lock_benefit,
    relocked, close_before_lock, gate_relocked, gate_close_before_lock,
    door_bashed, gate_bashed, bash_failed, bash_open_door, bash_open_gate,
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
    Health health{};
    int damage{};
    bool level_warning{};

    [[nodiscard]] bool ends_session() const {
        return event == Event::quit || (health.maximum > 0 && health.current == 0);
    }
};

inline constexpr std::size_t max_command = 256;
using DoorKey = std::pair<RoomId, std::size_t>; // Lower room ID and its direction slot.

enum class Practice { doors, search, gate, house, class_exit, race_exit, level_exit, arena };

// One transient session. The verified pack must outlive the session.
class Explorer {
public:
    explicit Explorer(const Pack& pack);
    Explorer(Pack&&) = delete;
    Explorer(const Pack& pack, RoomId start);
    Explorer(Pack&&, RoomId) = delete;
    // Optional deterministic rolls for replay. Each result must be in [0, upper).
    using Roll = int (*)(int upper);
    Explorer(const Pack& pack, CharacterChoice choice, Practice practice = Practice::doors, Roll roll = nullptr);
    Explorer(Pack&&, CharacterChoice, Practice = Practice::doors, Roll = nullptr) = delete;
    [[nodiscard]] RoomId location() const { return location_; }
    [[nodiscard]] Reply command(std::string_view input);
private:
    enum class View { full, brief, exits };
    enum class Door { locked, closed, open };
    [[nodiscard]] Reply describe(archive::Bytes room, View view = View::full);
    [[nodiscard]] Door state(DoorKey key) const;
    [[nodiscard]] int roll(int upper) const;
    [[nodiscard]] Reply operate(DoorKey key, std::string_view verb, const Exit& exit);
    const Pack& pack_;
    RoomId location_;
    Record room_;
    bool brief_{};
    Roll roll_{};
    std::optional<Character> character_;
    Inventory inventory_;
    std::map<DoorKey, Door> doors_;
    std::set<std::pair<RoomId, std::size_t>> discoveries_; // One side only, unlike a door.
};

} // namespace nextmud
