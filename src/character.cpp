#include "character.hpp"

#include <algorithm>

namespace nextmud {
namespace {

std::string name(const Record& record) {
    const auto field = archive::Bytes(record.image).subspan(2, 30);
    return {field.begin(), std::ranges::find(field, 0)};
}

} // namespace

Character::Character(const Pack& pack, CharacterChoice choice) {
    const auto lineage = pack.character_definition(Kind::race, choice.race);
    const auto role = pack.character_definition(Kind::clas, choice.profession);
    race = name(lineage);
    profession = name(role);
    intellect = archive::u16(lineage.image, 32);
    willpower = archive::u16(lineage.image, 34);
    agility = archive::u16(lineage.image, 40);
    charm = archive::u16(lineage.image, 42);
    perception = (5 * intellect + 2 * willpower + charm) / 8;

    const int strength = archive::u16(lineage.image, 36);
    int weight_percent = 100;
    bool granted = false;
    int adjustment = 0;
    struct Layout { std::size_t ids, values; };
    const auto abilities = [&](archive::Bytes image, Layout layout) {
        for (std::size_t i = 0; i < 10; ++i) {
            const auto id = archive::u16(image, layout.ids + 2 * i);
            const auto value = static_cast<std::int16_t>(archive::u16(image, layout.values + 2 * i));
            if (id == 77) {
                perception += value;
            } else if (id == 96) {
                weight_percent += value;
            } else if (id == 37 || id == 180) {
                granted |= id == 37; // 180 modifies an existing skill only.
                adjustment += value;
            }
        }
    };
    abilities(lineage.image, {.ids = 50, .values = 72});
    abilities(role.image, {.ids = 44, .values = 74});
    const std::int64_t base_weight = 48 * strength + 36 * std::max(0, strength - 100);
    capacity = static_cast<int>(std::clamp<std::int64_t>(base_weight * weight_percent / 100, 1, 65'535));
    if (granted) {
        const int base = 2 * (intellect + agility + 10 * level) / 7;
        picklocks = std::max(0, base + adjustment);
    }
}

bool Character::can_find_exit(int roll) const {
    return roll >= 0 && roll < 100 && roll < std::max(3, perception - 15);
}

} // namespace nextmud
