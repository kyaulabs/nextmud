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
    agility = archive::u16(lineage.image, 40);

    bool granted = false;
    int adjustment = 0;
    struct Layout { std::size_t ids, values; };
    const auto abilities = [&](archive::Bytes image, Layout layout) {
        for (std::size_t i = 0; i < 10; ++i) {
            const auto id = archive::u16(image, layout.ids + 2 * i);
            if (id == 37 || id == 180) {
                granted |= id == 37; // 180 modifies an existing skill only.
                adjustment += static_cast<std::int16_t>(archive::u16(image, layout.values + 2 * i));
            }
        }
    };
    abilities(lineage.image, {.ids = 50, .values = 72});
    abilities(role.image, {.ids = 44, .values = 74});
    if (granted) {
        const int base = 2 * (intellect + agility + 10 * level) / 7;
        picklocks = std::max(0, base + adjustment);
    }
}

} // namespace nextmud
