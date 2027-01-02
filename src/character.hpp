#pragma once

#include "pack.hpp"

namespace nextmud {

struct CharacterChoice {
    std::string_view race;
    std::string_view profession;
};

struct Health {
    int current{};
    int maximum{};
};

// A level-one exploration character, not saved account data.
struct Character {
    Character(const Pack& pack, CharacterChoice choice);

    std::string race;
    std::string profession;
    std::uint16_t race_id;
    std::uint16_t class_id;
    static constexpr int level = 1;
    int intellect;
    int willpower;
    int strength;
    int agility;
    int charm;
    int perception;
    int capacity;
    Health health;
    int picklocks{};
    [[nodiscard]] bool can_find_exit(int roll) const;
    [[nodiscard]] bool can_pick(std::int16_t modifier, int roll) const {
        return picklocks > 0 && roll >= 0 && roll < 100 && roll < picklocks + modifier;
    }
};

} // namespace nextmud
