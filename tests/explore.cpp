#include "explore.hpp"
#include "console.hpp"
#include "fixture.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

using nextmud::Event;
using nextmud::Explorer;
using nextmud::Kind;
using nextmud::Pack;
using nextmud::RoomId;
using test_data::Bytes;

constexpr RoomId start{1, 1};
constexpr nextmud::CharacterChoice trainee{"Hill Folk", "Scout"};

Bytes& add_room(nextmud::World& world, RoomId id, std::string_view name) {
    auto& image = world.definitions[{Kind::room, id.map, id.room}].image;
    image.resize(1544);
    test_data::put32(image, 0, id.map);
    test_data::put32(image, 4, id.room);
    std::ranges::copy(name, image.data() + 261);
    return image;
}

nextmud::World trail() {
    nextmud::World world;
    auto& pond = add_room(world, start, "Pond");
    auto& ridge = add_room(world, {1, 2}, "Ridge");
    auto& grove = add_room(world, {2, 1}, "Grove");
    test_data::put32(pond, 0x338, 2);
    test_data::put32(ridge, 0x338 + 4, 1);
    test_data::put32(pond, 0x338 + 4 * 4, 1);
    test_data::put16(pond, 0x360 + 4 * 2, 8);
    test_data::put32(pond, 0x374 + 4 * 4, 2);
    test_data::put32(grove, 0x338 + 7 * 4, 1);
    test_data::put16(grove, 0x360 + 7 * 2, 8);
    test_data::put32(grove, 0x374 + 7 * 4, 1);
    for (auto slot : {2, 3, 5, 6, 7, 8, 9}) {
        test_data::put32(pond, 0x338 + slot * 4, 2);
    }
    test_data::put16(pond, 0x360 + 2 * 2, 6); // Hidden.
    test_data::put16(pond, 0x360 + 3 * 2, 7); // Door.
    test_data::put16(pond, 0x360 + 5 * 2, 2); // Key.
    test_data::put16(pond, 0x360 + 6 * 2, 0xffff);
    test_data::put32(pond, 0x374 + 7 * 4, 1);
    test_data::put16(pond, 0x39c + 8 * 2, 1);
    test_data::put32(pond, 0x3b0 + 9 * 4, 1);
    return world;
}

nextmud::World school() {
    auto world = trail();
    auto add = [&](Kind kind, std::uint16_t id, std::string_view name) -> Bytes& {
        auto& image = world.definitions[{kind, id}].image;
        image.resize(kind == Kind::race ? 126 : 156);
        test_data::put16(image, 0, id);
        std::ranges::copy(name, image.data() + 2);
        return image;
    };
    auto& race = add(Kind::race, 7, "Hill Folk");
    test_data::put16(race, 32, 30);
    test_data::put16(race, 34, 23);
    test_data::put16(race, 36, 20);
    test_data::put16(race, 40, 38);
    test_data::put16(race, 42, 17);
    test_data::put16(race, 52, 77);
    test_data::put16(race, 74, 4);
    test_data::put16(race, 50, 180); // A bonus alone is not a skill grant.
    test_data::put16(race, 72, 5);
    auto& smith = add(Kind::clas, 3, "Smith");
    test_data::put16(smith, 44, 77);
    test_data::put16(smith, 74, 0xfffe);
    auto& scout = add(Kind::clas, 9, "Scout");
    test_data::put16(scout, 44 + 18, 37);
    test_data::put16(scout, 74 + 18, 0xfffe);
    return world;
}

void health() {
    auto world = school();
    auto& race = world.definitions.at({Kind::race, 7}).image;
    auto& role = world.definitions.at({Kind::clas, 9}).image;
    test_data::put16(race, 38, 33);
    test_data::put16(race, 44, 0xfffe);
    test_data::put16(role, 32, 7);
    test_data::put16(race, 54, 88);
    test_data::put16(race, 76, 3);
    test_data::put16(role, 44, 88);
    test_data::put16(role, 74, 0xffff);
    // 33/2 - 2 + 7 + (33-50)/16 + 3 - 1 = 22, truncating toward zero.
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    for (auto word : {"he", "HeA", "heal", "healt", "health"}) {
        if (render(scout.command(word), false) != "Health:    22/22    [100%]\n" ||
            Explorer(pack).command(word).event != Event::unknown) {
            throw std::runtime_error("show level-one health from race, class and signed bonuses for characters");
        }
    }
    test_data::put16(race, 38, 0xffff);
    const Pack high(encode_pack(world));
    if (render(Explorer(high, trainee).command("he"), false) != "Health: 32767/32767 [100%]\n") {
        throw std::runtime_error("bound maximum HP to a positive signed 16-bit value");
    }
    if (render(scout.command("he"), true) != "\x1b[0;37mHealth:    22/22    [100%]\x1b[0m\n" ||
        scout.command("hel").event != Event::help || scout.command("h").event != Event::unknown ||
        scout.command("health extra").event != Event::unknown || scout.command("heals").event != Event::unknown) {
        throw std::runtime_error("keep health gray, distinct from help and free of trailing arguments");
    }
}

void character_stats() {
    const Pack pack(encode_pack(school()));
    Explorer smith(pack, {"hill folk", "SMITH"});
    // (5 * 30 + 2 * 23 + 17) / 8, rounded down, plus 4 and minus 2.
    const auto expected = "Race: Hill Folk\nClass: Smith\nLevel: 1\nIntellect: 30\nWillpower: 23\n"
                          "Agility: 38\nCharm: 17\nPerception: 28\nPicklocks: 0\n";
    if (render(smith.command("STATS"), false) != expected ||
        Explorer(pack).command("stats").event != Event::unknown) {
        throw std::runtime_error("show derived Perception independently of Picklocks for a character only");
    }
}

bool key_charges_are(Explorer& scout, const std::vector<int>& expected) {
    std::vector<int> charges;
    for (const auto& key : scout.command("keys").carried) {
        charges.push_back(key.charges);
    }
    return charges == expected;
}

void empty_inventory() {
    auto world = school();
    auto& race = world.definitions.at({Kind::race, 7}).image;
    test_data::put16(race, 54, 96);
    test_data::put16(race, 76, 20);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    for (auto word : {"i", "INVE", "inven", "inventory"}) {
        if (render(scout.command(word), false) != "You are carrying Nothing!\nYou have no keys.\n"
                                                  "Wealth: 0 copper farthings\nEncumbrance: 0/1152 - None [0%]\n" ||
            Explorer(pack).command(word).event != Event::unknown) {
            throw std::runtime_error("a new character has empty inventory and race-adjusted carrying capacity");
        }
    }
    for (auto word : {"ke", "key", "keys"}) {
        if (render(scout.command(word), false) != "You have no keys.\n" ||
            Explorer(pack).command(word).event != Event::unknown) {
            throw std::runtime_error("list only carried keys for characters");
        }
    }
    for (auto word : {"in", "inv", "k", "i extra", "keys n"}) {
        if (scout.command(word).event != Event::unknown) {
            throw std::runtime_error("reserve competing shortcuts and reject trailing inventory arguments");
        }
    }
}

Bytes& add_item(nextmud::World& world, std::uint32_t id, std::string_view name) {
    auto& item = world.definitions[{Kind::item, id}].image;
    item.resize(1072);
    test_data::put32(item, 0, id);
    std::ranges::copy(name, item.data() + 173);
    test_data::put16(item, 754, 10);
    test_data::put16(item, 798, 0xffff);
    test_data::put16(item, 926, 1);
    return item;
}

nextmud::World store() {
    auto world = school();
    add_item(world, 10, "Blue Gem");
    auto& key = add_item(world, 11, "Iron Key");
    test_data::put16(key, 756, 7);
    test_data::put16(key, 798, 2);
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    test_data::put32(pond, 0x470 + 16 * 4, 10);
    test_data::put16(pond, 0x4b4 + 16 * 2, 0xffff);
    test_data::put32(pond, 0x5cc, 11);
    return world;
}

void room_items() {
    auto world = store();
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    test_data::put32(pond, 0x5cc + 4, 11); // Repeat placement.
    test_data::put32(pond, 0x5cc + 8, 10); // Already visible.
    add_item(world, 12, "Veil");
    test_data::put32(pond, 0x4d8 + 14 * 4, 12);
    test_data::put32(pond, 0x5cc + 9 * 4, 12); // Already hidden.
    test_data::put16(add_item(world, 13, "Anchor"), 926, 0);
    test_data::put32(pond, 0x5cc + 12, 13);
    test_data::put16(add_item(world, 14, "Limited"), 6, 1);
    test_data::put32(pond, 0x5cc + 16, 14);
    add_item(world, 15, "Bad\x1b[2J");
    test_data::put32(pond, 0x470, 15);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    const std::string view = "Pond\nYou notice Blue Gem, Iron Key here.\nObvious exits: north, northeast\n";
    if (render(scout.command("l"), false) != view || render(scout.command(""), false) != view ||
        render(scout.command("l"), true).find("\x1b[0;36mYou notice Blue Gem, Iron Key here.\x1b[0m\n") == std::string::npos ||
        render(scout.command("exits"), false) != "Obvious exits: north, northeast\n" ||
        render(Explorer(pack).command("l"), false) != "Pond\nObvious exits: north, northeast\n" ||
        scout.command("n").name != "Ridge" || render(scout.command("l s"), false) != view) {
        throw std::runtime_error("show safe floor items and seed missing visible placements once, not hidden items");
    }
}

void pickup() {
    const Pack pack(encode_pack(store()));
    Explorer scout(pack, trainee);
    Explorer other(pack, trainee);
    if (render(scout.command("G Blue Gem"), false) != "You took Blue Gem.\n" ||
        render(scout.command("i"), false) != "You are carrying Blue Gem\nYou have no keys.\n"
                                             "Wealth: 0 copper farthings\nEncumbrance: 10/960 - None [1%]\n" ||
        render(scout.command("ge ir"), false) != "You took Iron Key.\n" ||
        render(scout.command("keys"), false) != "You have the following keys:  Iron Key.\n" ||
        !key_charges_are(scout, {2}) ||
        scout.command("get iron key").event != Event::unavailable || !scout.command("l").items.empty() ||
        scout.command("n").name != "Ridge" || !scout.command("s").items.empty() ||
        render(scout.command("i"), false) != "You are carrying Blue Gem\nYou have the following keys:  Iron Key.\n"
                                             "Wealth: 0 copper farthings\nEncumbrance: 20/960 - None [2%]\n" ||
        other.command("l").items.size() != 2 || Explorer(pack, trainee).command("l").items.size() != 2 ||
        Explorer(pack).command("get blue gem").event != Event::unknown || scout.command("get").event != Event::unknown) {
        throw std::runtime_error("pick up a floor item and a placed key once in this session, retaining charges");
    }
}

void encumbrance() {
    struct Boundary { std::uint16_t weight; std::string_view level; std::string_view color; };
    // The last weight below each cutoff and the first one at or above it.
    constexpr Boundary cases[]{
        {163, "None [16%]", "37"}, {164, "Light [17%]", "32"}, {326, "Light [33%]", "32"},
        {327, "Medium [34%]", "33"}, {643, "Medium [66%]", "33"}, {644, "Heavy [67%]", "31"},
    };
    for (const auto& [weight, level, color] : cases) {
        auto world = store();
        test_data::put16(world.definitions.at({Kind::item, 10}).image, 754, weight);
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        const auto empty = render(scout.command("i"), false);
        const auto expected = "Encumbrance: " + std::to_string(weight) + "/960 - " + std::string(level) + "\n";
        const auto styled = "\x1b[0;" + std::string(color) + "m" + std::string(level) + "\x1b[0m\n";
        if (scout.command("g blue").event != Event::taken || !render(scout.command("i"), false).ends_with(expected) ||
            !render(scout.command("i"), true).ends_with(styled) ||
            scout.command("dro blue").event != Event::dropped || render(scout.command("i"), false) != empty) {
            throw std::runtime_error("recompute encumbrance after pickup and drop at weight " + std::to_string(weight));
        }
    }
}

void long_inventory() {
    nextmud::Reply reply{Event::inventory};
    reply.capacity = 960;
    reply.carried = {{"Blue Gem", 1, false}, {"Painted silver lantern", -1, false},
                     {"Polished copper compass", -1, false}, {"Small pocket mirror", -1, false},
                     {"Iron Key", 1, true}, {"Ivory key to the observatory", -1, true},
                     {"West tower entrance key", 2, true}};
    if (!render(reply, false).starts_with("You are carrying Blue Gem, Painted silver lantern, Polished copper compass,\n"
                                          "Small pocket mirror\n"
                                          "You have the following keys:  Iron Key, Ivory key to the observatory, West\n"
                                          "tower entrance key.\n")) {
        throw std::runtime_error("wrap long inventory and key lists at word breaks without showing charge counts");
    }
}

void inventory_colors() {
    const Pack pack(encode_pack(store()));
    Explorer scout(pack, trainee);
    (void)scout.command("g blue");
    (void)scout.command("g iron");
    const std::string keys = "\x1b[0;37mYou have the following keys:  Iron Key.\x1b[0m\n";
    const auto expected = "\x1b[0;37mYou are carrying Blue Gem\x1b[0m\n" + keys +
                          "\x1b[0;32mWealth: \x1b[0;36m0 copper farthings\x1b[0m\n"
                          "\x1b[0;32mEncumbrance: \x1b[0;36m20/960 - \x1b[0;37mNone [2%]\x1b[0m\n";
    if (render(scout.command("inventory"), true) != expected || render(scout.command("keys"), true) != keys ||
        render(Explorer(pack, trainee).command("ke"), true) != "\x1b[0;37mYou have no keys.\x1b[0m\n") {
        throw std::runtime_error("separate inventory label, value and load colors and reset before the prompt");
    }
}

void drop_across_maps() {
    auto world = store();
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    test_data::put32(pond, 0x5cc, 0);
    test_data::put32(pond, 0x470, 11);
    test_data::put16(pond, 0x4b4, 1); // One remaining, not the definition's two.
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    if (scout.command("get iron key").event != Event::taken || scout.command("ne").name != "Grove" ||
        scout.command("dr iron").event != Event::unknown || scout.command("drop").event != Event::unknown ||
        render(scout.command("DRO iron"), false) != "You dropped Iron Key.\n" ||
        scout.command("drop iron").event != Event::unavailable ||
        render(scout.command("i"), false) != "You are carrying Nothing!\nYou have no keys.\n"
                                             "Wealth: 0 copper farthings\nEncumbrance: 0/960 - None [0%]\n" ||
        scout.command("sw").items != std::vector<std::string>{"Blue Gem"} ||
        scout.command("ne").items != std::vector<std::string>{"Iron Key"} ||
        scout.command("get iron").event != Event::taken ||
        render(scout.command("ke"), false) != "You have the following keys:  Iron Key.\n" ||
        !key_charges_are(scout, {1}) ||
        render(scout.command("drop iron key"), false) != "You dropped Iron Key.\n" ||
        !Explorer(pack, trainee).command("ne").items.empty()) {
        throw std::runtime_error("drop into the current map only and preserve remaining charges through pickup");
    }
}

void stacked_items() {
    auto world = store();
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    test_data::put16(pond, 0x574 + 16 * 2, 1); // Two copies share one floor slot.
    test_data::put16(world.definitions.at({Kind::item, 10}).image, 754, 480);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    const auto initial = "Pond\nYou notice 2 Blue Gem, Iron Key here.\nObvious exits: north, northeast\n";
    if (render(scout.command("l"), false) != initial || scout.command("get blue").event != Event::taken ||
        scout.command("l").items != std::vector<std::string>{"Blue Gem", "Iron Key"} ||
        scout.command("drop blue").event != Event::dropped || render(scout.command("l"), false) != initial ||
        scout.command("get blue").event != Event::taken || scout.command("get blue").event != Event::taken ||
        scout.command("get blue").event != Event::unavailable || scout.command("get iron").event != Event::full ||
        scout.command("l").items != std::vector<std::string>{"Iron Key"} ||
        render(scout.command("i"), false) != "You are carrying 2 Blue Gem\nYou have no keys.\n"
                                             "Wealth: 0 copper farthings\nEncumbrance: 960/960 - Heavy [100%]\n") {
        throw std::runtime_error("move one copy at a time, preserve a stack and reject excess weight atomically");
    }
}

void transfer_conflicts() {
    auto world = store();
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    auto& ridge = world.definitions.at({Kind::room, 1, 2}).image;
    add_item(world, 12, "Blue Glass");
    test_data::put32(pond, 0x470, 12);
    test_data::put16(add_item(world, 13, "Anchor"), 926, 0);
    test_data::put32(pond, 0x470 + 4, 13);
    test_data::put16(add_item(world, 14, "Relic"), 6, 1);
    test_data::put32(pond, 0x470 + 8, 14);
    add_item(world, 15, "BLUE GEM");
    test_data::put32(ridge, 0x470, 15);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    const auto before = scout.command("l").items;
    for (auto input : {"get blue", "get anchor", "get relic", "get missing"}) {
        if (scout.command(input).event != Event::unavailable || scout.command("l").items != before) {
            throw std::runtime_error("do not take ambiguous, fixed or globally limited items");
        }
    }
    if (scout.command("g blue gem").event != Event::taken || scout.command("n").name != "Ridge" ||
        scout.command("g blue gem").event != Event::unavailable || scout.command("drop blue").event != Event::unavailable ||
        scout.command("l").items != std::vector<std::string>{"BLUE GEM"} ||
        render(scout.command("i"), false) != "You are carrying Blue Gem\nYou have no keys.\n"
                                             "Wealth: 0 copper farthings\nEncumbrance: 10/960 - None [1%]\n") {
        throw std::runtime_error("avoid trapping different item IDs behind indistinguishable names on transfer");
    }
}

nextmud::World vault() {
    auto world = store();
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    auto& vault = add_room(world, {1, 3}, "Vault");
    test_data::put32(pond, 0x338 + 3 * 4, 3);
    test_data::put16(pond, 0x360 + 3 * 2, 2);
    test_data::put32(pond, 0x374 + 3 * 4, 11);
    test_data::put16(pond, 0x39c + 3 * 2, 2);
    test_data::put32(vault, 0x338 + 2 * 4, 1);
    test_data::put16(vault, 0x360 + 2 * 2, 2);
    test_data::put32(vault, 0x374 + 2 * 4, 11);
    test_data::put16(vault, 0x39c + 2 * 2, 2);
    return world;
}

nextmud::World gatehouse(std::uint32_t state = 2) {
    auto world = vault();
    auto& near = world.definitions.at({Kind::room, 1, 1}).image;
    auto& far = world.definitions.at({Kind::room, 1, 3}).image;
    test_data::put16(near, 0x360 + 3 * 2, 11);
    test_data::put32(near, 0x374 + 3 * 4, state);
    test_data::put16(near, 0x39c + 3 * 2, 75); // Guaranteed for Scout, never for Smith.
    test_data::put16(far, 0x360 + 2 * 2, 11);
    test_data::put32(far, 0x374 + 2 * 4, state);
    test_data::put16(far, 0x39c + 2 * 2, 0xffe7); // -25 on the return side.
    return world;
}

void closed_gate() {
    const Pack pack(encode_pack(gatehouse()));
    Explorer scout(pack, trainee);
    if (render(scout.command("exits"), false) != "Obvious exits: north, closed gate west, northeast\n" ||
        render(scout.command("l w"), false) != "Vault\nObvious exits: closed gate east\n" ||
        render(scout.command("w"), true) != "\x1b[1;31mThe gate is closed!\x1b[0m\n" ||
        scout.location() != start || Explorer(pack).command("look w").event != Event::blocked ||
        render(Explorer(pack).command("exits"), false) != "Obvious exits: north, northeast\n") {
        throw std::runtime_error("characters can see through a locked gate without passing through it");
    }
}

void gate_lock() {
    const Pack pack(encode_pack(gatehouse()));
    Explorer smith(pack, {"Hill Folk", "Smith"});
    if (render(smith.command("pi w"), false) != "Your skill fails you this time.\n" ||
        smith.command("g iron").event != Event::taken || smith.command("use iron w").event != Event::unavailable ||
        !key_charges_are(smith, {2}) || render(smith.command("op w"), false) != "The gate is locked.\n") {
        throw std::runtime_error("neither a bonus alone nor an unrelated key can unlock a gate");
    }
    Explorer scout(pack, trainee);
    if (render(scout.command("pick west"), false) != "You successfully unlocked the gate.\n" ||
        render(scout.command("w"), true) != "\x1b[1;31mThe gate is Closed!\x1b[0m\n" ||
        render(scout.command("pick w"), false) != "Your skill fails you this time.\n" ||
        render(scout.command("l w"), false) != "Vault\nObvious exits: closed gate east\n" ||
        scout.location() != start || render(smith.command("open west"), false) != "The gate is locked.\n") {
        throw std::runtime_error("picking a gate unlocks without opening or affecting another session");
    }
}

void gate_round_trip() {
    const Pack pack(encode_pack(gatehouse()));
    Explorer scout(pack, trainee);
    if (scout.command("pi w").event != Event::gate_unlocked ||
        render(scout.command("op west"), false) != "The gate is now open.\n" ||
        render(scout.command("exits"), false) != "Obvious exits: north, open gate west, northeast\n" ||
        render(scout.command("w"), false) != "Vault\nObvious exits: open gate east\n" ||
        render(scout.command("cl e"), false) != "The gate is now closed.\n" ||
        render(scout.command("e"), false) != "The gate is Closed!\n" || scout.location() != RoomId{1, 3} ||
        scout.command("look east").exits != std::vector<std::string>{"north", "closed gate west", "northeast"} ||
        render(scout.command("open e"), false) != "The gate is now open.\n" ||
        scout.command("east").name != "Pond" || scout.location() != start ||
        render(Explorer(pack, trainee).command("open w"), false) != "The gate is locked.\n") {
        throw std::runtime_error("share gate changes across a round trip and close without relocking");
    }
}

void relock_gate() {
    const Pack pack(encode_pack(gatehouse(0)));
    Explorer smith(pack, {"Hill Folk", "Smith"}, nextmud::Practice::doors, [](int) { return 25; });
    const std::string close_first = "You must close the gate before you may lock it.\n";
    if (smith.command("bas w").event != Event::gate_bashed ||
        render(smith.command("lock w"), false) != "There is no benefit to locking in that direction.\n" ||
        smith.command("w").name != "Vault" || render(smith.command("loc e"), true) != close_first ||
        smith.command("cl e").event != Event::gate_closed ||
        render(smith.command("lock e"), false) != "The gate is now locked.\n" ||
        render(smith.command("lock e"), false) != close_first || smith.command("l e").name != "Pond" ||
        smith.command("e").event != Event::blocked_locked_gate || smith.command("op e").event != Event::gate_locked ||
        Explorer(pack, trainee).command("op w").event != Event::gate_locked) {
        throw std::runtime_error("a negative gate modifier allows relocking without skill, not automatic closure");
    }
}

void startup_gate() {
    const Pack pack(encode_pack(gatehouse(0)));
    Explorer scout(pack, trainee);
    if (scout.command("op w").event != Event::gate_locked || scout.command("w").event != Event::blocked_locked_gate ||
        render(scout.command("l w"), false) != "Vault\nObvious exits: closed gate east\n" ||
        scout.location() != start || scout.command("pi w").event != Event::gate_unlocked ||
        scout.command("op w").event != Event::gate_opened ||
        render(scout.command("w"), false) != "Vault\nObvious exits: open gate east\n" ||
        Explorer(pack, trainee).command("west").event != Event::blocked_locked_gate ||
        scout.command("e").name != "Pond" || scout.command("w").name != "Vault") {
        throw std::runtime_error("lock a stored-open gate at session start, not on every visit");
    }
}

void repeated_gate_commands() {
    const Pack pack(encode_pack(gatehouse(0)));
    Explorer scout(pack, trainee);
    if (scout.command("pi w").event != Event::gate_unlocked || scout.command("op w").event != Event::gate_opened ||
        render(scout.command("open w"), false) != "The gate was already open.\n" ||
        scout.command("close w").event != Event::gate_closed ||
        render(scout.command("close w"), true) !=
            "\x1b[1;31mThat gate is not open. Closing it will do nothing!\x1b[0m\n" ||
        scout.command("w").event != Event::blocked_closed_gate || scout.command("op w").event != Event::gate_opened) {
        throw std::runtime_error("report redundant gate operations without changing the latch");
    }
}

void vertical_gate() {
    auto world = school();
    auto& lower = world.definitions.at({Kind::room, 1, 1}).image;
    auto& upper = world.definitions.at({Kind::room, 1, 2}).image;
    test_data::put16(lower, 0x360 + 8 * 2, 11);
    test_data::put32(upper, 0x338 + 9 * 4, 1);
    test_data::put16(upper, 0x360 + 9 * 2, 11);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee, nextmud::Practice::doors, [](int) { return 0; });
    if (scout.command("op u").event != Event::gate_locked || scout.command("pi u").event != Event::gate_unlocked ||
        scout.command("op u").event != Event::gate_opened ||
        render(scout.command("exits"), false) != "Obvious exits: north, northeast, open trap door above\n" ||
        render(scout.command("u"), false) != "Ridge\nObvious exits: south, open trap door below\n" ||
        scout.command("close d").event != Event::gate_closed ||
        render(scout.command("l down"), false).find("closed trap door above") == std::string::npos ||
        scout.command("d").event != Event::blocked_closed_gate ||
        scout.command("s").name != "Pond" || scout.command("up").event != Event::blocked_closed_gate ||
        scout.command("lock u").event != Event::no_lock_benefit || scout.command("n").name != "Ridge" ||
        scout.command("loc d").event != Event::gate_relocked || scout.command("s").name != "Pond" ||
        scout.command("op u").event != Event::gate_locked) {
        throw std::runtime_error("label vertical gates as trap doors and keep parallel exits independent");
    }
}

void default_gate_reset_count() {
    auto world = gatehouse(0);
    test_data::put32(world.definitions.at({Kind::room, 1, 1}).image, 0x3b0 + 3 * 4, 1);
    for (auto count : {0U, 1U}) {
        test_data::put32(world.definitions.at({Kind::room, 1, 3}).image, 0x3b0 + 2 * 4, count);
        const Pack pack(encode_pack(world));
        Explorer smith(pack, {"Hill Folk", "Smith"}, nextmud::Practice::doors, [](int) { return 25; });
        if (smith.command("l w").name != "Vault" || smith.command("w").event != Event::blocked_locked_gate ||
            smith.command("pi w").event != Event::gate_pick_failed ||
            smith.command("bas w").event != Event::gate_bashed ||
            smith.command("w").name != "Vault" || smith.command("cl e").event != Event::gate_closed ||
            smith.command("loc e").event != Event::gate_relocked ||
            smith.command("e").event != Event::blocked_locked_gate ||
            smith.command("op e").event != Event::gate_locked) {
            throw std::runtime_error("keep sight, startup locks and manual relocking on gates with reset count one");
        }
    }
}

void unsupported_gates() {
    for (int field = 0; field < 9; ++field) {
        auto world = gatehouse();
        auto& near = world.definitions.at({Kind::room, 1, 1}).image;
        auto& far = world.definitions.at({Kind::room, 1, 3}).image;
        switch (field) {
        case 0: test_data::put32(far, 0x338 + 8, 2); break;
        case 1: test_data::put16(far, 0x360 + 4, 7); break;
        case 2: test_data::put32(far, 0x374 + 8, 0); break;
        case 3: test_data::put32(near, 0x3b0 + 12, 2); break;
        case 4: test_data::put32(far, 0x3d8 + 8, 1); break;
        case 5: test_data::put16(far, 0x5fa, 1); break;
        case 6: test_data::put32(near, 0x338 + 12, 1); break;
        case 7:
            test_data::put32(near, 0x374 + 12, 1);
            test_data::put32(far, 0x374 + 8, 1);
            break;
        case 8:
            test_data::put32(near, 0x3b0 + 12, 1);
            test_data::put32(far, 0x3b0 + 8, 0xffffffff);
            break;
        default: throw std::logic_error("unknown gate fixture");
        }
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        if (render(scout.command("exits"), false) != "Obvious exits: north, northeast\n" ||
            scout.command("look w").event != Event::blocked || scout.command("w").event != Event::blocked ||
            scout.command("pi w").event != Event::unavailable || scout.command("op w").event != Event::unavailable ||
            scout.command("cl w").event != Event::unavailable ||
            render(scout.command("loc w"), false) != "There are no exits to the west!\n" || scout.location() != start) {
            throw std::runtime_error("unsupported gate exposed or usable: " + std::to_string(field));
        }
    }
}

void key_door() {
    auto world = vault();
    auto& spare = add_item(world, 12, "Brass Key");
    test_data::put16(spare, 756, 7);
    test_data::put32(world.definitions.at({Kind::room, 1, 1}).image, 0x5cc + 4, 12);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    if (scout.command("use iron key w").event != Event::unavailable ||
        scout.command("g brass").event != Event::taken || scout.command("use brass w").event != Event::unavailable ||
        scout.command("open w").event != Event::locked || scout.command("pi w").event != Event::unavailable ||
        render(scout.command("l w"), false) != "The door is closed in that direction!\n" ||
        render(scout.command("w"), true) != "\x1b[1;31mThere is a closed door in that direction!\x1b[0m\n" ||
        scout.command("g iron").event != Event::taken || scout.command("use iron n").event != Event::unavailable ||
        scout.command("us iron key west").event != Event::unlocked ||
        render(scout.command("look west"), true) != "The door is closed in that direction!\n" ||
        render(scout.command("w"), false) != "There is a closed door in that direction!\n" ||
        scout.command("use iron w").event != Event::unavailable ||
        render(scout.command("keys"), false) != "You have the following keys:  Brass Key, Iron Key.\n" ||
        !key_charges_are(scout, {-1, 1}) ||
        scout.command("open w").event != Event::opened || scout.command("l w").name != "Vault" ||
        render(scout.command("w"), false) != "Vault\nObvious exits: open door east\n" ||
        scout.command("close e").event != Event::closed || scout.command("open e").event != Event::opened ||
        scout.command("e").name != "Pond" || Explorer(pack, trainee).command("open w").event != Event::locked ||
        Explorer(pack).command("w").event != Event::blocked) {
        throw std::runtime_error("a carried matching key spends one charge to unlock both sides without opening");
    }
}

void relock_key_door() {
    const Pack pack(encode_pack(vault()));
    Explorer smith(pack, {"Hill Folk", "Smith"});
    if (smith.command("get iron").event != Event::taken || smith.command("use iron w").event != Event::unlocked ||
        render(smith.command("lock w"), false) != "The door is now locked.\n" || !key_charges_are(smith, {1}) ||
        smith.command("op w").event != Event::locked || smith.command("use iron w").event != Event::unlocked ||
        !smith.command("keys").carried.empty() || smith.command("open w").event != Event::opened ||
        smith.command("w").name != "Vault" || smith.command("cl e").event != Event::closed ||
        smith.command("loc e").event != Event::relocked || smith.command("op e").event != Event::locked ||
        smith.command("use iron e").event != Event::unavailable ||
        render(smith.command("e"), false) != "There is a closed door in that direction!\n") {
        throw std::runtime_error("relocking a key door neither spends nor requires a key");
    }
}

void key_charges() {
    for (int remaining : {-1, 0, 1}) {
        auto world = vault();
        auto& key = world.definitions.at({Kind::item, 11}).image;
        test_data::put16(key, 798, static_cast<std::uint16_t>(remaining));
        test_data::put16(key, 758, 119);
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        const auto expected = remaining == 0 ? Event::unavailable : Event::unlocked;
        if (scout.command("g iron").event != Event::taken || scout.command("us w").event != Event::unknown ||
            scout.command("use iron key st").event != Event::unknown || scout.command("use iron w").event != expected ||
            scout.command("op w").event != (remaining ? Event::opened : Event::locked)) {
            throw std::runtime_error("only use a charged or reusable key on a valid direction");
        }
        const auto contents = render(scout.command("i"), false);
        if ((remaining == 1 && contents != "You are carrying Nothing!\nYou have no keys.\n"
                                           "Wealth: 0 copper farthings\nEncumbrance: 0/960 - None [0%]\n") ||
            (remaining != 1 && (!key_charges_are(scout, {remaining}) ||
                contents != "You are carrying Nothing!\nYou have the following keys:  Iron Key.\n"
                            "Wealth: 0 copper farthings\nEncumbrance: 10/960 - None [1%]\n"))) {
            throw std::runtime_error("the last charge consumes the key and frees its weight");
        }
    }
}

void duplicate_keys() {
    auto world = vault();
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    test_data::put32(pond, 0x470, 11); // Spent key in slot zero.
    test_data::put32(pond, 0x470 + 4, 11);
    test_data::put16(pond, 0x4b4 + 2, 0xfffe); // Use the definition's two charges.
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    if (scout.command("get iron").event != Event::taken || scout.command("get iron").event != Event::taken ||
        scout.command("use iron w").event != Event::unlocked ||
        render(scout.command("keys"), false) != "You have the following keys:  2 Iron Keys.\n" ||
        !key_charges_are(scout, {0, 1})) {
        throw std::runtime_error("a spent key must not mask a usable copy with the same ID");
    }
}

void restricted_keys() {
    for (int field = 0; field < 8; ++field) {
        auto world = vault();
        auto& key = world.definitions.at({Kind::item, 11}).image;
        auto& room = world.definitions.at({Kind::room, 1, 3}).image;
        switch (field) {
        case 0: test_data::put32(room, 0x374 + 8, 10); break; // Different key.
        case 1: test_data::put32(room, 0x3d8 + 8, 1); break; // Timer or gate.
        case 2: test_data::put16(room, 0x5fa, 1); break;
        case 3: test_data::put16(key, 756, 3); break; // Ordinary item.
        case 4: test_data::put16(key, 804, 1); break; // Use restrictions.
        case 5: test_data::put16(key, 758 + 38, 28); break; // Unsupported ability.
        case 6: key[1066] = 1; break; // Special depletion.
        case 7: test_data::put32(room, 0x3b0 + 8, 1); break; // Not a reset count on a key door.
        default: throw std::logic_error("unknown key fixture");
        }
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        (void)scout.command("get iron");
        const auto before = scout.command("i");
        if (scout.command("use iron w").event != Event::unavailable || scout.command("w").event != Event::blocked ||
            render(scout.command("exits"), false) != "Obvious exits: north, northeast\n" || scout.location() != start) {
            throw std::runtime_error("unsupported keyed exits stay undisclosed and blocked");
        }
        const auto after = scout.command("i");
        if (render(after, false) != render(before, false) || after.carried.size() != 1 || after.carried[0].charges != 2) {
            throw std::runtime_error("unsupported keyed exits never consume charges");
        }
    }
}

void inventory_limits() {
    for (bool key : {false, true}) {
        auto world = store();
        auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
        auto& ridge = world.definitions.at({Kind::room, 1, 2}).image;
        auto& item = world.definitions.at({Kind::item, 10}).image;
        test_data::put16(item, 754, 0);
        test_data::put16(item, 756, key ? 7 : 0);
        const int limit = key ? 50 : 100;
        test_data::put16(pond, 0x574 + 16 * 2, static_cast<std::uint16_t>(limit));
        for (std::size_t i = 0; i < 17; ++i) {
            test_data::put32(ridge, 0x470 + 4 * i, 11);
        }
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        for (int i = 0; i < limit; ++i) {
            if (scout.command("g blue").event != Event::taken) {
                throw std::runtime_error("an available slot must accept a weightless item");
            }
        }
        const auto before = render(scout.command("i"), false);
        if (scout.command("g blue").event != Event::full || scout.command("n").items.size() != 17 ||
            scout.command("drop blue").event != Event::floor_full || render(scout.command("i"), false) != before ||
            scout.command("s").items != std::vector<std::string>{"Blue Gem", "Iron Key"} ||
            scout.command("drop blue").event != Event::dropped ||
            scout.command("g blue").event != Event::taken) {
            throw std::runtime_error("full inventory or floor leaves the original owner and count intact");
        }
    }
}

void status_shortcuts() {
    const Pack pack(encode_pack(school()));
    Explorer scout(pack, trainee);
    Explorer visitor(pack, start);
    const auto expected = render(scout.command("stats"), false);
    for (auto word : {"st", " StA\t", "stat", "statu", "status"}) {
        if (render(scout.command(word), false) != expected || visitor.command(word).event != Event::unknown) {
            throw std::runtime_error("status shortcuts require a character and show the same stats");
        }
    }
    if (scout.command("st extra").event != Event::unknown || scout.command("statl").event != Event::unknown ||
        scout.command("n").name != "Ridge" || scout.command("S").name != "Pond" || scout.location() != start) {
        throw std::runtime_error("status must not claim other commands or the south shortcut");
    }
}

void ambiguous_character() {
    auto world = school();
    auto& copy = world.definitions[{Kind::clas, 11}].image;
    copy = world.definitions.at({Kind::clas, 9}).image;
    test_data::put16(copy, 0, 11);
    copy[2] = 's';
    const Pack pack(encode_pack(world));
    try {
        (void)Explorer(pack, trainee);
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()).starts_with("ambiguous")) {
            return;
        }
        throw;
    }
    throw std::runtime_error("duplicate folded class names must not select an arbitrary record");
}

void picklocks_skill() {
    auto world = school();
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    // floor(2 * (30 + 38 + 10) / 7) + 5 - 2 = 25.
    if (!render(scout.command("stats"), false).ends_with("Picklocks: 25\n")) {
        throw std::runtime_error("class skill combines both starting attributes and signed ability values");
    }
    const nextmud::Character character(pack, trainee);
    if (character.can_pick(-25, 0) || !character.can_pick(-24, 0) ||
        character.can_pick(1, 26) || !character.can_pick(1, 25)) {
        throw std::runtime_error("roll must be strictly below the skill plus signed modifier");
    }
    auto& race = world.definitions.at({Kind::race, 7}).image;
    test_data::put16(race, 50 + 18, 37);
    const Pack granted(encode_pack(world));
    if (nextmud::Character(granted, {"Hill Folk", "Smith"}).picklocks != 27) {
        throw std::runtime_error("a race can grant Picklocks without a class grant");
    }
}

nextmud::World workshop() {
    auto world = school();
    auto& first = add_room(world, {2, 2}, "Porch");
    auto& far = add_room(world, {2, 3}, "Loft");
    auto& grove = world.definitions.at({Kind::room, 2, 1}).image;
    test_data::put32(grove, 0x338, 2);
    test_data::put32(first, 0x338 + 4, 1);
    auto locked = [](Bytes& image, std::size_t slot, std::uint32_t to) {
        test_data::put32(image, 0x338 + 4 * slot, to);
        test_data::put16(image, 0x360 + 2 * slot, 7);
        test_data::put32(image, 0x374 + 4 * slot, 2);
    };
    // A neutral lock at the normal entry point should not outrank a practice bonus.
    auto& shed = add_room(world, {1, 3}, "Shed");
    locked(world.definitions.at({Kind::room, 1, 1}).image, 3, 3);
    locked(shed, 2, 1);
    locked(first, 5, 3);
    locked(far, 6, 2);
    test_data::put16(first, 0x39c + 2 * 5, 75); // Scout succeeds even on a roll of 99.
    return world;
}

void gate_practice() {
    auto world = workshop();
    auto& porch = world.definitions.at({Kind::room, 2, 2}).image;
    auto& loft = world.definitions.at({Kind::room, 2, 3}).image;
    test_data::put16(porch, 0x360 + 5 * 2, 11);
    test_data::put16(loft, 0x360 + 6 * 2, 11);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee, nextmud::Practice::gate);
    if (Explorer(pack, trainee).location() != start || scout.location() != RoomId{2, 2} ||
        scout.command("s").name != "Grove" || scout.command("n").name != "Porch" ||
        scout.command("pi nw").event != Event::gate_unlocked) {
        throw std::runtime_error("gate practice alone selects a locked bonus gate with an independent round trip");
    }
    test_data::put16(porch, 0x39c + 5 * 2, 0xffe7); // -25 cancels Scout's skill.
    test_data::put16(loft, 0x39c + 6 * 2, 75); // Bonus, but no independent return route.
    const Pack reversed(encode_pack(world));
    Explorer walker(reversed, trainee);
    if (walker.command("ne").name != "Grove" || walker.command("n").name != "Porch" ||
        walker.command("pi nw").event != Event::gate_pick_failed || walker.command("nw").event != Event::blocked_locked_gate) {
        throw std::runtime_error("a bonus on the far side must not replace a negative local modifier");
    }
    try {
        (void)Explorer(reversed, trainee, nextmud::Practice::gate);
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()) == "no suitable gate practice room in pack") {
            return;
        }
        throw;
    }
    throw std::runtime_error("gate practice must not silently fall back or start at an isolated gate");
}

void startup_practice() {
    auto world = workshop();
    auto& porch = world.definitions.at({Kind::room, 2, 2}).image;
    auto& loft = world.definitions.at({Kind::room, 2, 3}).image;
    test_data::put32(porch, 0x374 + 5 * 4, 0);
    test_data::put32(loft, 0x374 + 6 * 4, 0);
    const Pack doors(encode_pack(world));
    Explorer scout(doors, trainee);
    if (scout.location() != RoomId{2, 2} || scout.command("op nw").event != Event::locked) {
        throw std::runtime_error("door practice must recognize a bonus lock seeded from an open pair");
    }
    test_data::put16(porch, 0x360 + 5 * 2, 11);
    test_data::put16(loft, 0x360 + 6 * 2, 11);
    const Pack gates(encode_pack(world));
    Explorer gate(gates, trainee, nextmud::Practice::gate);
    if (gate.location() != RoomId{2, 2} || gate.command("op nw").event != Event::gate_locked) {
        throw std::runtime_error("gate practice must recognize a bonus lock seeded from an open pair");
    }
}

void reset_count_practice() {
    auto world = workshop();
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    auto& shed = world.definitions.at({Kind::room, 1, 3}).image;
    test_data::put16(pond, 0x39c + 3 * 2, 75);
    test_data::put32(shed, 0x3b0 + 2 * 4, 1);
    for (auto count : {0U, 1U}) {
        test_data::put32(pond, 0x3b0 + 3 * 4, count);
        const Pack pack(encode_pack(world));
        if (Explorer(pack, trainee).location() != RoomId{2, 2}) {
            throw std::runtime_error("newly supported pairs must not displace the existing door practice start");
        }
    }
    test_data::put16(pond, 0x360 + 3 * 2, 11);
    test_data::put16(shed, 0x360 + 2 * 2, 11);
    const Pack pack(encode_pack(world));
    Explorer gate(pack, trainee, nextmud::Practice::gate);
    if (gate.location() != start || gate.command("pi w").event != Event::gate_unlocked) {
        throw std::runtime_error("gate practice accepts a bonus pair with an explicit default count");
    }
}

void practice_room() {
    const Pack pack(encode_pack(workshop()));
    Explorer scout(pack, trainee);
    if (scout.location() != RoomId{2, 2} || Explorer(pack).location() != start ||
        render(scout.command(""), false) != "Porch\nObvious exits: south, closed door northwest\n" ||
        render(scout.command("exits"), false) != "Obvious exits: south, closed door northwest\n" ||
        render(Explorer(pack, {2, 2}).command("exits"), false) != "Obvious exits: south\n") {
        throw std::runtime_error("only a character starts beside and sees a supported closed door");
    }
}

void locked_door() {
    const Pack pack(encode_pack(workshop()));
    Explorer smith(pack, {"Hill Folk", "Smith"});
    if (render(smith.command("open nw"), false) != "The door is locked.\n" ||
        render(smith.command("pick northwest"), false) != "You fail to pick the lock.\n" ||
        render(smith.command("nw"), true) != "\x1b[1;31mThe door is closed!\x1b[0m\n" ||
        render(smith.command("l nw"), true) != "The door is closed in that direction!\n" ||
        smith.location() != RoomId{2, 2} ||
        render(smith.command("open nw"), false) != "The door is locked.\n") {
        throw std::runtime_error("a positive modifier must not let an unskilled character unlock a door");
    }
}

void startup_door() {
    auto world = gatehouse(0);
    test_data::put16(world.definitions.at({Kind::room, 1, 1}).image, 0x360 + 3 * 2, 7);
    test_data::put16(world.definitions.at({Kind::room, 1, 3}).image, 0x360 + 2 * 2, 7);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    if (render(scout.command("exits"), false) != "Obvious exits: north, closed door west, northeast\n" ||
        scout.command("op w").event != Event::locked ||
        render(scout.command("l w"), true) != "The door is closed in that direction!\n" ||
        render(scout.command("w"), false) != "The door is closed!\n" ||
        Explorer(pack).command("w").event != Event::blocked ||
        scout.command("pi w").event != Event::unlocked || scout.command("op w").event != Event::opened ||
        render(scout.command("w"), false) != "Vault\nObvious exits: open door east\n" ||
        scout.command("e").name != "Pond" || Explorer(pack, trainee).command("op w").event != Event::locked ||
        scout.command("w").name != "Vault" || scout.command("cl e").event != Event::closed ||
        scout.command("loc e").event != Event::relocked || scout.command("op e").event != Event::locked) {
        throw std::runtime_error("lock a stored-open ordinary pair once, sharing later changes only within the session");
    }
}

void default_door_reset_count() {
    auto world = workshop();
    auto& porch = world.definitions.at({Kind::room, 2, 2}).image;
    auto& loft = world.definitions.at({Kind::room, 2, 3}).image;
    test_data::put32(loft, 0x3b0 + 6 * 4, 1);
    for (auto count : {0U, 1U}) {
        test_data::put32(porch, 0x3b0 + 5 * 4, count);
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        if (scout.location() != RoomId{2, 2} || scout.command("op nw").event != Event::locked ||
            scout.command("l nw").event != Event::blocked_door_view ||
            scout.command("pi nw").event != Event::unlocked ||
            scout.command("op nw").event != Event::opened || scout.command("nw").name != "Loft" ||
            scout.command("cl se").event != Event::closed || scout.command("op se").event != Event::opened ||
            scout.command("se").name != "Porch" || Explorer(pack, trainee).command("op nw").event != Event::locked) {
            throw std::runtime_error("treat an explicit reset count of one like the default on either door side");
        }
    }
}

void unsupported_doors() {
    for (int field = 0; field < 10; ++field) {
        auto world = workshop();
        auto& far = world.definitions.at({Kind::room, 2, 3}).image;
        switch (field) {
        case 0: test_data::put32(far, 0x338 + 6 * 4, 1); break; // Not reciprocal.
        case 1: test_data::put16(far, 0x360 + 6 * 2, 2); break; // Key.
        case 2: test_data::put32(far, 0x374 + 6 * 4, 1); break; // Mismatched initial state.
        case 3: test_data::put32(far, 0x3b0 + 6 * 4, 2); break;
        case 4: test_data::put32(far, 0x3d8 + 6 * 4, 12); break;
        case 5: test_data::put16(far, 0x5fa, 1); break;
        case 6: test_data::put16(far, 0x360 + 6 * 2, 11); break; // Gate.
        case 7: {
            auto& spell = world.definitions[{Kind::spell, 1}].image;
            spell.resize(260);
            test_data::put16(spell, 0, 1);
            test_data::put32(far, 0x600, 1);
            break;
        }
        case 8: test_data::put32(far, 0x374 + 6 * 4, 0); break; // Open opposite locked.
        case 9:
            test_data::put32(world.definitions.at({Kind::room, 2, 2}).image, 0x374 + 5 * 4, 1);
            test_data::put32(far, 0x374 + 6 * 4, 1);
            break;
        default: throw std::logic_error("unknown door fixture");
        }
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        if (scout.location() != start || scout.command("open e").event != Event::unavailable ||
            scout.command("pick n").event != Event::unavailable || scout.location() != start ||
            scout.command("ne").name != "Grove" || scout.command("n").name != "Porch" ||
            render(scout.command("exits"), false) != "Obvious exits: south\n" ||
            scout.command("pick nw").event != Event::unavailable || scout.command("nw").event != Event::blocked ||
            scout.command("look nw").event != Event::blocked || scout.location() != RoomId{2, 2}) {
            throw std::runtime_error("unsupported pair disclosed or traversed: " + std::to_string(field));
        }
    }
}

void picking_unlocks_only() {
    const Pack pack(encode_pack(workshop()));
    Explorer scout(pack, trainee);
    const auto before = render(scout.command("look"), false);
    if (render(scout.command("PI\tnw"), false) != "You unlock the door.\n" ||
        render(scout.command("look"), false) != before ||
        render(scout.command("nw"), true) != "\x1b[1;31mThe door is Closed!\x1b[0m\n" ||
        scout.command("pick nw").event != Event::unavailable || scout.location() != RoomId{2, 2}) {
        throw std::runtime_error("picking unlocks without opening, revealing the destination or moving");
    }
}

void opening_a_pair() {
    const Pack pack(encode_pack(workshop()));
    Explorer scout(pack, trainee);
    Explorer other(pack, trainee);
    (void)scout.command("brief");
    if (scout.command("pick nw").event != Event::unlocked ||
        render(scout.command("OPEN northwest"), false) != "You open the door.\n" ||
        render(scout.command("exits"), false) != "Obvious exits: south, open door northwest\n" ||
        render(scout.command("l nw"), false) != "Loft\nObvious exits: open door southeast\n" ||
        scout.location() != RoomId{2, 2} || scout.command("northwest").name != "Loft" ||
        render(scout.command(""), false) != "Loft\nObvious exits: open door southeast\n" ||
        other.command("open nw").event != Event::locked ||
        Explorer(pack, trainee).command("open nw").event != Event::locked) {
        throw std::runtime_error("opening a door updates both directions in this session only");
    }
}

void search_misses() {
    const Pack pack(encode_pack(school()));
    Explorer scout(pack, trainee);
    const auto before = render(scout.command("look"), false);
    for (auto command : {"sea e", "sear east", "Searc\tEAS", "search east"}) {
        if (render(scout.command(command), false) != "You find nothing to the east.\n" ||
            Explorer(pack).command(command).event != Event::unknown) {
            throw std::runtime_error("search shortcuts require a character and must not reveal unsupported exits");
        }
    }
    for (auto command : {"se n", "sea st", "sea north east", "search ea", "searchx e"}) {
        if (scout.command(command).event != Event::unknown) {
            throw std::runtime_error("search takes a single direction, not another command or extra words");
        }
    }
    if (scout.command("se").event != Event::blocked || scout.command("sea").event != Event::unavailable ||
        render(scout.command("sea n"), true) != "You find nothing to the north.\n" ||
        render(scout.command("sea up"), false) != "You find nothing above you.\n" ||
        render(scout.command("sea d"), false) != "You find nothing below you.\n" ||
        render(scout.command("look"), false) != before || scout.location() != start) {
        throw std::runtime_error("searching must not move, search for items or change a room on a miss");
    }
}

nextmud::World passage(std::pair<std::size_t, std::size_t> slots = {2, 3}) {
    const auto [out, back] = slots;
    auto world = school();
    auto& race = world.definitions.at({Kind::race, 7}).image;
    test_data::put16(race, 74, 89); // Perception 115: even a roll of 99 succeeds.
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    test_data::put32(pond, 0x338 + out * 4, 3);
    test_data::put16(pond, 0x360 + out * 2, 6);
    test_data::put32(pond, 0x374 + out * 4, 2);
    // Replace any restrictions inherited from the trail's vertical exits.
    test_data::put16(pond, 0x39c + out * 2, 0);
    test_data::put32(pond, 0x3b0 + out * 4, 0);
    auto& cave = add_room(world, {1, 3}, "Cave");
    test_data::put32(cave, 0x338 + back * 4, 1);
    test_data::put16(cave, 0x360 + back * 2, 6);
    test_data::put32(cave, 0x374 + back * 4, 2);
    return world;
}

void perception_rolls() {
    const Pack pack(encode_pack(school()));
    const nextmud::Character scout(pack, trainee);
    if (scout.perception != 30 || !scout.can_find_exit(14) || scout.can_find_exit(15)) {
        throw std::runtime_error("discovery requires a roll strictly below Perception minus 15");
    }
    auto world = school();
    test_data::put16(world.definitions.at({Kind::race, 7}).image, 74, 0xffe2);
    const Pack low(encode_pack(world));
    const nextmud::Character novice(low, trainee);
    if (novice.perception != -4 || !novice.can_find_exit(2) || novice.can_find_exit(3) || novice.can_find_exit(-1)) {
        throw std::runtime_error("even negative Perception has a three-roll floor");
    }
    const Pack high(encode_pack(passage()));
    const nextmud::Character expert(high, trainee);
    if (!expert.can_find_exit(99) || expert.can_find_exit(100)) {
        throw std::runtime_error("only accept percentile rolls from 0 through 99");
    }
}

void discover_exit() {
    const Pack pack(encode_pack(passage()));
    Explorer scout(pack, trainee);
    Explorer other(pack, trainee);
    const auto hidden = "Obvious exits: north, northeast\n";
    const auto visible = "Obvious exits: north, secret passage East, northeast\n";
    if (render(scout.command("exits"), false) != hidden || scout.command("e").event != Event::blocked ||
        scout.command("l e").event != Event::blocked ||
        render(scout.command("sea e"), true) != "You discover an exit to the east.\n" ||
        render(scout.command("exits"), false) != visible ||
        render(scout.command(""), false) != "Pond\n" + std::string(visible) ||
        render(scout.command("search east"), false) != "You find nothing to the east.\n" ||
        scout.command("l eas").event != Event::blocked || scout.location() != start) {
        throw std::runtime_error("discover a passage once without moving or seeing through it");
    }
    const auto original = pack.find({Kind::room, 1, 1});
    if (render(other.command("exits"), false) != hidden || other.command("east").event != Event::blocked ||
        render(Explorer(pack, trainee).command("exits"), false) != hidden || !original ||
        nextmud::room_exit(original->image, 2).first != 2) {
        throw std::runtime_error("a discovery must not change the pack or another session");
    }
}

void passage_labels() {
    const Pack pack(encode_pack(passage({1, 0}))); // South, then north.
    Explorer scout(pack, trainee);
    if (scout.command("sea s").event != Event::discovered ||
        render(scout.command("l"), true) != "\x1b[1;36mPond\x1b[0m\n"
                                           "\x1b[0;32mObvious exits: north, secret passage south, northeast\x1b[0m\n" ||
        render(scout.command("s"), false) != "Cave\nObvious exits: NONE!!!\n" ||
        render(scout.command("exits"), true) != "\x1b[0;32mObvious exits: NONE!!!\x1b[0m\n" ||
        scout.command("sea n").event != Event::discovered ||
        render(scout.command("exits"), false) != "Obvious exits: Secret passage north\n") {
        throw std::runtime_error("label discovered exits by passage direction, not destination title");
    }
    const Pack vertical(encode_pack(passage({9, 8}))); // Down, then up.
    Explorer climber(vertical, trainee);
    if (climber.command("sea d").event != Event::discovered ||
        render(climber.command("exits"), false) != "Obvious exits: north, northeast, secret passage below\n" ||
        climber.command("d").name != "Cave") {
        throw std::runtime_error("a passage below still uses the down command");
    }
}

void passage_round_trip() {
    const Pack pack(encode_pack(passage()));
    Explorer scout(pack, trainee);
    std::istringstream input("e\nsea e\nexits\ne\nw\nsearch west\nw\nquit\n");
    std::ostringstream output;
    run_console(scout, input, output, false);
    if (output.str() != "Pond\nObvious exits: north, northeast\n> You cannot go that way.\n"
                        "> You discover an exit to the east.\n> Obvious exits: north, secret passage East, northeast\n"
                        "> Cave\nObvious exits: NONE!!!\n> You cannot go that way.\n"
                        "> You discover an exit to the west.\n> Pond\n"
                        "Obvious exits: north, secret passage East, northeast\n> Goodbye.\n" ||
        scout.location() != start) {
        throw std::runtime_error("each hidden side needs its own search; discoveries survive a return trip");
    }
}

void restricted_searches() {
    for (int field = 0; field < 12; ++field) {
        auto world = passage();
        auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
        auto& cave = world.definitions.at({Kind::room, 1, 3}).image;
        switch (field) {
        case 0: test_data::put32(pond, 0x374 + 2 * 4, 3); break; // Extra flag.
        case 1: test_data::put32(pond, 0x374 + 2 * 4, 4); break; // Not a session discovery.
        case 2: test_data::put16(pond, 0x39c + 2 * 2, 1); break;
        case 3: test_data::put32(pond, 0x3b0 + 2 * 4, 1); break;
        case 4: test_data::put32(cave, 0x3d8 + 3 * 4, 1); break;
        case 5: test_data::put32(cave, 0x338 + 3 * 4, 2); break; // Wrong destination.
        case 6: test_data::put16(cave, 0x360 + 3 * 2, 7); break; // Locked return.
        case 7: test_data::put16(pond, 0x360 + 2 * 2, 9); break; // Trap.
        case 8: test_data::put16(cave, 0x5fa, 1); break;
        case 9: test_data::put16(pond, 0x5fa, 1); break;
        case 10: test_data::put16(cave, 0x360 + 3 * 2, 0); break; // Extra parameters on a plain return.
        case 11: // Even a self-loop with matching opposite slots is ineligible.
            test_data::put32(pond, 0x338 + 2 * 4, 1);
            test_data::put32(pond, 0x338 + 3 * 4, 1);
            test_data::put16(pond, 0x360 + 3 * 2, 6);
            test_data::put32(pond, 0x374 + 3 * 4, 2);
            break;
        default: throw std::logic_error("unknown search fixture");
        }
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        if (render(scout.command("sea e"), false) != "You find nothing to the east.\n" ||
            scout.command("e").event != Event::blocked || scout.command("l e").event != Event::blocked ||
            render(scout.command("exits"), false) != "Obvious exits: north, northeast\n" || scout.location() != start) {
            throw std::runtime_error("unsupported passages stay hidden even with guaranteed search rolls");
        }
    }
}

void plain_return() {
    auto world = passage();
    auto& cave = world.definitions.at({Kind::room, 1, 3}).image;
    test_data::put16(cave, 0x360 + 3 * 2, 0);
    test_data::put32(cave, 0x374 + 3 * 4, 0);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    if (scout.command("sea e").event != Event::discovered || scout.command("e").name != "Cave" ||
        scout.command("w").name != "Pond" || scout.command("ne").name != "Grove" ||
        scout.command("e").event != Event::blocked ||
        render(scout.command("exits"), false) != "Obvious exits: southwest\n") {
        throw std::runtime_error("plain returns stay open and discoveries never cross map boundaries");
    }
}

void search_practice() {
    auto world = workshop();
    auto& ridge = world.definitions.at({Kind::room, 1, 2}).image;
    auto& cache = add_room(world, {1, 4}, "Cache");
    test_data::put32(ridge, 0x338 + 8 * 4, 4);
    test_data::put16(ridge, 0x360 + 8 * 2, 6);
    test_data::put32(ridge, 0x374 + 8 * 4, 2);
    test_data::put32(cache, 0x338 + 9 * 4, 2);
    test_data::put16(world.definitions.at({Kind::race, 7}).image, 74, 89);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee, nextmud::Practice::search);
    if (Explorer(pack).location() != start || Explorer(pack, trainee).location() != RoomId{2, 2} ||
        scout.location() != RoomId{1, 2} || render(scout.command("l"), false) != "Ridge\nObvious exits: south\n" ||
        render(scout.command("sea u"), false) != "You discover an exit above you.\n" ||
        scout.command("up").name != "Cache" || scout.command("dow").name != "Ridge" ||
        scout.command("s").name != "Pond" ||
        render(scout.command("l n"), false) != "Ridge\nObvious exits: south, secret passage above\n") {
        throw std::runtime_error("search practice selects a separate start without disclosing the direction");
    }
}

void lock_visibility() {
    const Pack pack(encode_pack(passage()));
    Explorer scout(pack, trainee);
    const auto missing = "\x1b[1;31mThere are no exits to the east!\x1b[0m\n";
    const auto refusal = "There is no benefit to locking in that direction.\n";
    if (render(scout.command("loc e"), true) != missing ||
        render(scout.command("loc up"), false) != "There are no exits upwards!\n" ||
        render(scout.command("loc d"), false) != "There are no exits downwards!\n" ||
        render(scout.command("loc n"), true) != refusal || render(scout.command("lock ne"), false) != refusal ||
        scout.command("sea e").event != Event::discovered || render(scout.command("lock e"), true) != refusal ||
        render(Explorer(pack, trainee).command("lock east"), true) != missing || scout.command("e").name != "Cave") {
        throw std::runtime_error("lock must not reveal hidden exits or block visible paths");
    }
}

void door_shortcuts() {
    const Pack pack(encode_pack(workshop()));
    Explorer scout(pack, trainee);
    for (auto command : {"p nw", "o nw", "c nw", "pic", "op n w", "cl se extra", "locke nw", "picklocks nw"}) {
        if (scout.command(command).event != Event::unknown) {
            throw std::runtime_error("reject other verbs and malformed door commands");
        }
    }
    if (render(scout.command("loc"), true) != "\x1b[1;31mSyntax: LOCK {Direction}\x1b[0m\n" ||
        render(scout.command("lock no"), false) != "Syntax: LOCK {direction}\n" ||
        render(scout.command("lock nw extra"), true) != "\x1b[1;31mSyntax: LOCK {direction}\x1b[0m\n" ||
        Explorer(pack).command("lock").event != Event::unknown) {
        throw std::runtime_error("distinguish missing and invalid lock directions without taking an action");
    }
    const std::string refusal = "There is no benefit to locking in that direction.\n";
    for (auto word : {"loc nw", "LoCk\tNorthw"}) {
        if (render(scout.command(word), true) != refusal || Explorer(pack).command(word).event != Event::unknown) {
            throw std::runtime_error("loc and lock refuse a bonus side and require a character");
        }
    }
    for (auto word : {"pic nw", "pickl nw", "picklo nw", "pickloc nw", "picklock nw"}) {
        if (Explorer(pack, trainee).command(word).event != Event::unlocked ||
            Explorer(pack).command(word).event != Event::unknown) {
            throw std::runtime_error("picklock prefixes require a character");
        }
    }
    if (scout.command("op nw").event != Event::locked || scout.command("PiC\tNorthw").event != Event::unlocked ||
        render(scout.command("loc nw"), false) != refusal || scout.command("ope nw").event != Event::opened ||
        scout.command("lo nw").name != "Loft" || scout.command("loo").name != "Porch" ||
        scout.command("northw").name != "Loft" ||
        scout.command("cl southe").event != Event::closed ||
        render(scout.command("lo se"), false) != "The door is closed in that direction!\n" ||
        scout.command("op se").event != Event::opened || scout.command("se").name != "Porch") {
        throw std::runtime_error("short verbs and directions must use the same shared door state");
    }
}

void invalid_bash_roll() {
    const Pack pack(encode_pack(workshop()));
    Explorer scout(pack, trainee, nextmud::Practice::doors, [](int upper) { return upper == 100 ? 0 : upper; });
    try {
        (void)scout.command("bas nw");
    } catch (const std::out_of_range&) {
        if (scout.command("op nw").event == Event::locked && scout.command("he").health.current == 1) {
            return;
        }
    }
    throw std::runtime_error("invalid damage roll cannot partially open a door or harm a character");
}

void unsupported_bash() {
    const Pack pack(encode_pack(vault()));
    Explorer scout(pack, trainee, nextmud::Practice::doors, [](int) -> int {
        throw std::runtime_error("unsupported bashes must not roll for damage");
    });
    for (auto word : {"bash w", "bas e", "bash n", "bash s", "bash nw"}) {
        if (scout.command(word).event != Event::unavailable || Explorer(pack).command(word).event != Event::unknown) {
            throw std::runtime_error("never bash key doors, disclose hidden paths or enable combat");
        }
    }
    for (auto word : {"b w", "ba w", "bas", "bash", "bash w extra", "bashx w", "bash no"}) {
        if (scout.command(word).event != Event::unknown) {
            throw std::runtime_error("a directional bash needs bas or bash and exactly one direction");
        }
    }
    if (scout.command("op w").event != Event::locked || scout.command("g iron").event != Event::taken ||
        scout.command("use iron w").event != Event::unlocked || scout.command("bash w").event != Event::unavailable ||
        !key_charges_are(scout, {1}) || scout.command("op w").event != Event::opened) {
        throw std::runtime_error("bash cannot bypass a key or change its charges");
    }
}

void fatal_bash() {
    const Pack pack(encode_pack(workshop())); // Missing health bonuses: clamp the starting HP to one.
    Explorer scout(pack, trainee, nextmud::Practice::doors, [](int upper) { return upper == 100 ? 0 : 2; });
    std::istringstream input("bash nw\nnw\nhealth\n");
    std::ostringstream output;
    run_console(scout, input, output, false);
    if (!output.str().ends_with("> You bashed the door open.\nYou take 3 damage for bashing the door!\n"
                                "Session ended at zero health.\n") ||
        input.peek() != 'n' || scout.command("nw").event != Event::quit || scout.location() != RoomId{2, 2} ||
        render(Explorer(pack, trainee).command("health"), false) != "Health:     1/1     [100%]\n") {
        throw std::runtime_error("zero HP ends this session before the next prompt, read or action");
    }
}

void bash_open_exit() {
    auto world = gatehouse(0);
    test_data::put16(world.definitions.at({Kind::race, 7}).image, 38, 66); // 34 HP.
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee, nextmud::Practice::doors, [](int) { return 0; });
    if (scout.command("pi w").event != Event::gate_unlocked || scout.command("op w").event != Event::gate_opened ||
        render(scout.command("bash w"), false) != "The gate is already open.\n"
                                                  "You take 1 damage for bashing the door!\n" ||
        render(scout.command("hea"), false) != "Health:    33/34    [97%]\n" ||
        scout.command("w").name != "Vault" || scout.command("e").name != "Pond") {
        throw std::runtime_error("the already-open bash response still reaches the injury check");
    }
}

void bash_injury() {
    auto world = gatehouse();
    test_data::put16(world.definitions.at({Kind::race, 7}).image, 38, 50); // 25 HP.
    const Pack pack(encode_pack(world));
    Explorer hurt(pack, trainee, nextmud::Practice::doors, [](int upper) { return upper == 100 ? 24 : upper - 1; });
    Explorer safe(pack, trainee, nextmud::Practice::doors, [](int) { return 25; });
    if (render(hurt.command("bash w"), true) != "You bashed the gate open.\nYou take 3 damage for bashing the door!\n" ||
        render(hurt.command("hea"), true) != "\x1b[0;37mHealth:    22/25    [88%]\x1b[0m\n" ||
        hurt.command("w").name != "Vault" || hurt.command("cl e").event != Event::gate_closed ||
        render(hurt.command("bas e"), false) != "Your attempts to bash through fail!\n"
                                                "You take 3 damage for bashing the door!\n" ||
        render(hurt.command("he"), false) != "Health:    19/25    [76%]\n" ||
        render(safe.command("bas w"), false) != "You bashed the gate open.\n" ||
        render(safe.command("he"), false) != "Health:    25/25    [100%]\n") {
        throw std::runtime_error("bash damage reduces HP but shows the health line only on request");
    }
}

void bash_gate() {
    const Pack pack(encode_pack(gatehouse()));
    // Strength 20 + 75 on the near side. Equality fails, 94 succeeds.
    Explorer miss(pack, trainee, nextmud::Practice::doors, [](int) { return 95; });
    Explorer hit(pack, trainee, nextmud::Practice::doors, [](int) { return 94; });
    const std::string failure = "Your attempts to bash through fail!\n";
    if (render(miss.command("bash w"), true) != failure || miss.command("op w").event != Event::gate_locked ||
        miss.command("l w").name != "Vault" || render(hit.command("bash west"), true) != "You bashed the gate open.\n" ||
        hit.command("w").name != "Vault" || hit.command("cl e").event != Event::gate_closed ||
        render(hit.command("bas e"), false) != failure || hit.command("op e").event != Event::gate_opened) {
        throw std::runtime_error("gate bashing checks local Strength odds and preserves the latch on failure");
    }
}

void bash_door() {
    auto world = workshop();
    test_data::put16(world.definitions.at({Kind::race, 7}).image, 38, 50);
    test_data::put16(world.definitions.at({Kind::room, 2, 2}).image, 0x39c + 2 * 5, 80);
    const Pack pack(encode_pack(world));
    Explorer smith(pack, {"Hill Folk", "Smith"}, nextmud::Practice::doors, [](int upper) { return upper - 1; });
    if (render(smith.command("BaS\tnorthw"), false) != "You bashed the door open.\n" ||
        render(smith.command("bash nw"), false) != "The door is already open.\n" ||
        smith.location() != RoomId{2, 2} || smith.command("lo nw").name != "Loft" ||
        smith.command("nw").name != "Loft" || smith.command("se").name != "Porch" ||
        Explorer(pack, trainee).command("open nw").event != Event::locked) {
        throw std::runtime_error("bash opens both sides without Picklocks, moving or changing another session");
    }
}

void relock_door() {
    auto world = workshop();
    // Walk around the door to check the lock from the other side.
    test_data::put32(world.definitions.at({Kind::room, 2, 3}).image, 0x338 + 4, 2);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    const std::string close_first = "You must close the door before you may lock it.\n";
    if (scout.command("pi nw").event != Event::unlocked || scout.command("op nw").event != Event::opened ||
        scout.command("nw").name != "Loft" || render(scout.command("lock se"), true) != close_first ||
        scout.command("lo se").name != "Porch" || scout.command("cl se").event != Event::closed ||
        render(scout.command("loc se"), true) != "The door is now locked.\n" ||
        render(scout.command("lock se"), false) != close_first ||
        scout.command("op se").event != Event::locked || scout.command("s").name != "Porch" ||
        scout.command("op nw").event != Event::locked || scout.command("pi nw").event != Event::unlocked) {
        throw std::runtime_error("relock from the neutral side and require unlocking from either side");
    }
}

void door_return_trip() {
    const Pack pack(encode_pack(workshop()));
    Explorer scout(pack, trainee);
    std::istringstream input("pick nw\nopen nw\nnw\nclose se\nlook\nse\nopen se\nse\nquit\n");
    std::ostringstream output;
    run_console(scout, input, output, false);
    if (output.str() != "Porch\nObvious exits: south, closed door northwest\n"
                        "> You unlock the door.\n> You open the door.\n"
                        "> Loft\nObvious exits: open door southeast\n> You close the door.\n"
                        "> Loft\nObvious exits: closed door southeast\n> The door is Closed!\n"
                        "> You open the door.\n> Porch\nObvious exits: south, open door northwest\n> Goodbye.\n" ||
        scout.location() != RoomId{2, 2}) {
        throw std::runtime_error("close from the far side without relocking, reopen and return");
    }
}

nextmud::World house() {
    auto world = school();
    auto& room = world.definitions.at({Kind::room, 1, 2}).image;
    room[261] = 0;
    std::copy_n("FILE DESCRIPTION", 16, room.data() + 314);
    std::copy_n("loft.hse", 8, room.data() + 385);
    const std::string body = "Lantern Loft\r\n  Old beams.  \r\nCaf\x82";
    world.descriptions["LOFT.HSE"].assign(body.begin(), body.end());
    return world;
}

void house_look() {
    const Pack pack(encode_pack(house()));
    Explorer player(pack, start);
    const auto view = player.command("l n");
    if (player.location() != start || view.name != "Lantern Loft" ||
        view.lines != std::vector<std::string>{"Lantern Loft", "  Old beams.  ", "Caf\x82"} ||
        render(view, false) != "Lantern Loft\nLantern Loft\n  Old beams.  \nCafé\nObvious exits: south\n") {
        throw std::runtime_error("use the first house line as both title and start of the full description");
    }
}

void house_views() {
    const Pack pack(encode_pack(house()));
    Explorer scout(pack, trainee);
    (void)scout.command("brief");
    const auto short_view = "Lantern Loft\nObvious exits: south\n";
    if (render(scout.command("n"), false) != short_view || render(scout.command(""), false) != short_view ||
        render(scout.command("exits"), false) != "Obvious exits: south\n" ||
        render(scout.command("look"), true) != "\x1b[1;36mLantern Loft\x1b[0m\n"
                                               "\x1b[0;37mLantern Loft\x1b[0m\n\x1b[0;37m  Old beams.  \x1b[0m\n"
                                               "\x1b[0;37mCafé\x1b[0m\n\x1b[0;32mObvious exits: south\x1b[0m\n") {
        throw std::runtime_error("brief arrival and Enter keep the house title without the body");
    }
}

void unavailable_house() {
    auto world = house();
    auto& room = world.definitions.at({Kind::room, 1, 2}).image;
    std::copy_n("Ridge", 5, room.data() + 261);
    world.descriptions["LOFT.STO"] = {'X'};
    const auto expect_fallback = [&] {
        const Pack pack(encode_pack(world));
        Explorer player(pack, start);
        if (render(player.command("n"), false) != "Ridge\nObvious exits: south\n" ||
            player.command("").name != "Ridge" || player.command("s").name != "Pond") {
            throw std::runtime_error("missing or unsupported house references retain the room, not file metadata");
        }
    };
    for (std::string key : {"lost.hse", "../loft.hse", "loft.sto", ""}) {
        std::ranges::copy(key, room.data() + 385);
        room[385 + key.size()] = 0;
        expect_fallback();
    }
    std::copy_n("loft.hse", 9, room.data() + 385);
    room[456] = 'X'; // A nonempty section selector is not a plain house description.
    expect_fallback();
}

void house_body() {
    auto world = house();
    auto& body = world.descriptions.at("LOFT.HSE");
    const auto view = [&] {
        const Pack pack(encode_pack(world));
        return Explorer(pack, start).command("n");
    };
    body = Bytes(65'536, 'a');
    body[1] = '\n';
    if (view().lines.at(1).size() != 65'534) {
        throw std::runtime_error("a house at the resource limit must retain its final line");
    }
    body.push_back('b');
    const auto fallback = "(Unnamed room)\nObvious exits: south\n";
    if (render(view(), false) != fallback) {
        throw std::runtime_error("do not use an oversized house even for its title");
    }
    body.clear();
    for (int i = 0; i < 501; ++i) {
        body.insert(body.end(), {'A', '\r', '\n'});
    }
    if (view().lines.size() != 500) {
        throw std::runtime_error("limit the house description to 500 lines");
    }
    const std::string source = "Hall\x1b[31m\r\n\r\nBell\x1b[2J\rSteps\n";
    body.assign(source.begin(), source.end());
    if (render(view(), true) != "\x1b[1;36mHall\x1b[0m\n\x1b[0;37mHall\x1b[0m\n\x1b[0;37m\x1b[0m\n"
                                "\x1b[0;37mBell\x1b[0m\n\x1b[0;37mSteps\x1b[0m\n"
                                "\x1b[0;32mObvious exits: south\x1b[0m\n") {
        throw std::runtime_error("preserve blank lines and strip house controls before coloring the room");
    }
    for (const auto& invalid : {Bytes{}, Bytes{'\n', 'X'}, Bytes{'X', '\n', 0, 'Y'}}) {
        body = invalid;
        if (render(view(), false) != fallback) {
            throw std::runtime_error("ignore house files with an empty title or embedded NUL");
        }
    }
}

void house_practice() {
    auto world = house();
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee, nextmud::Practice::house);
    if (scout.location() != RoomId{1, 2} || scout.command("s").name != "Pond" ||
        scout.command("l n").name != "Lantern Loft" || scout.command("n").lines.size() != 3 ||
        Explorer(pack, trainee).location() != start) {
        throw std::runtime_error("house practice selects a bundled room with a return trip only when requested");
    }
    const auto no_start = [&] {
        const Pack invalid(encode_pack(world));
        try {
            Explorer player(invalid, trainee, nextmud::Practice::house);
        } catch (const std::runtime_error& error) {
            if (std::string_view(error.what()) == "no suitable house practice room in pack") {
                return;
            }
            throw;
        }
        throw std::runtime_error("house practice must not start on a restricted or incomplete round trip");
    };
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    auto& loft = world.definitions.at({Kind::room, 1, 2}).image;
    for (auto* room : {&loft, &pond}) {
        for (auto offset : {0x43c, 0x5fa}) {
            (*room)[offset] = 1;
            no_start();
            (*room)[offset] = 0;
        }
    }
    test_data::put32(pond, 0x338, 0);
    no_start();
    test_data::put32(pond, 0x338, 2);
    world.descriptions.clear();
    no_start();
}

void brief_refresh() {
    auto world = trail();
    std::copy_n("Ripples", 7, world.definitions.at({Kind::room, 1, 1}).image.data() + 314);
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    std::istringstream input("\r\n\nl\nquit\n");
    std::ostringstream output;
    run_console(player, input, output, false);
    if (output.str() != "Pond\nRipples\nObvious exits: north, northeast\n"
                        "> Pond\nObvious exits: north, northeast\n> Pond\nObvious exits: north, northeast\n"
                        "> Pond\nRipples\nObvious exits: north, northeast\n> Goodbye.\n" ||
        player.location() != start) {
        throw std::runtime_error("Enter refreshes the room without description lines");
    }
}

void visible_exits() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    const std::vector<std::string> expected{"north", "northeast"};
    const auto exits = player.command("exits");
    if (render(exits, false) != "Obvious exits: north, northeast\n") {
        throw std::runtime_error("introduce comma-separated directions with the obvious exits heading");
    }
    if (exits.event != Event::exits || exits.exits != expected || player.command("l").exits != expected) {
        throw std::runtime_error("only ordinary and plain map exits should be listed");
    }
}

void mode_shortcuts() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    for (auto word : {"br", "b", "v", "ve", "ver", "verbx", "quit now", "quite", "q extra"}) {
        if (player.command(word).event != Event::unknown) {
            throw std::runtime_error("unassigned or unrelated commands must not change modes or quit");
        }
    }
    for (auto word : {"bri", "brie", "qu", "QUI", "quie", "quiet"}) {
        if (player.command(word).event != Event::brief || player.command("verb").event != Event::verbose) {
            throw std::runtime_error("quiet and brief share a mode; qu and qui must not quit");
        }
    }
    if (player.command("verbo").event != Event::verbose || player.command("verbos").event != Event::verbose ||
        player.command("Q").event != Event::quit || player.command("x").event != Event::quit) {
        throw std::runtime_error("recognize verbose prefixes and exact quit shortcuts");
    }
}

void movement_views() {
    auto world = trail();
    std::copy_n("Boulders", 8, world.definitions.at({Kind::room, 1, 2}).image.data() + 314);
    std::copy_n("Trees", 5, world.definitions.at({Kind::room, 2, 1}).image.data() + 314);
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    Explorer other(pack, start);
    if (render(player.command(" BrIeF "), false) != "Brief mode enabled.\n" ||
        render(player.command("n"), false) != "Ridge\nObvious exits: south\n" ||
        player.command("look").lines != std::vector<std::string>{"Boulders"} ||
        player.command("s").name != "Pond" || !player.command("ne").lines.empty() ||
        other.command("north").lines != std::vector<std::string>{"Boulders"} ||
        render(player.command("VERBOSE"), false) != "Verbose mode enabled.\n" ||
        player.command("sw").name != "Pond" || player.command("ne").lines != std::vector<std::string>{"Trees"} ||
        !player.command("").lines.empty()) {
        throw std::runtime_error("brief and verbose control movement descriptions per session");
    }
}

void directional_look() {
    auto world = trail();
    std::copy_n("Trees", 5, world.definitions.at({Kind::room, 2, 1}).image.data() + 314);
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    (void)player.command("brief");
    if (render(player.command("L\t NE"), false) != "Grove\nTrees\nObvious exits: southwest\n" ||
        player.command("look north").name != "Ridge" || player.location() != start ||
        player.command("l").name != "Pond" || player.command("look n e").event != Event::unknown) {
        throw std::runtime_error("look in one direction without changing rooms or using brief mode");
    }
    for (auto input : {"l east", "look w", "look nw", "l se", "l sw", "l s"}) {
        const auto reply = player.command(input);
        if (reply.event != Event::blocked || !reply.name.empty() || !reply.exits.empty() ||
            !reply.lines.empty() || player.location() != start) {
            throw std::runtime_error("directional look must not reveal restricted paths");
        }
    }
    if (!player.command("ne").lines.empty() || player.location() != RoomId{2, 1}) {
        throw std::runtime_error("directional look must not change the arrival mode");
    }
}

void direction_shortcuts() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    for (auto word : {"no", "nor", "nort", "so", "sou", "sout", "ea", "we", "wes", "do", "sea", "northx"}) {
        if (player.command(word).event != Event::unknown) {
            throw std::runtime_error("directions do not accept every unambiguous prefix");
        }
    }
    for (auto word : {"eas", "dow", "northw", "southe", "se", "southw"}) {
        if (player.command(word).event != Event::blocked) {
            throw std::runtime_error("short directions must still check access");
        }
    }
    if (player.command("look northe").name != "Grove" || player.command("l nort").event != Event::unknown ||
        player.location() != start || player.command("Northea").name != "Grove" ||
        player.command("southwes").name != "Pond" || player.location() != start) {
        throw std::runtime_error("use the same directional shortcuts to inspect, move and return");
    }
}

void movement() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    Explorer other(pack, start);
    if (player.command("N").name != "Ridge" || player.command("south").name != "Pond" ||
        player.command("NE").name != "Grove" || player.location() != RoomId{2, 1} ||
        other.location() != start || player.command(" Southwest ").name != "Pond" || player.location() != start) {
        throw std::runtime_error("expected independent local and cross-map movement and return");
    }
}

nextmud::World checkpoint(std::uint16_t type, std::uint32_t first, std::uint16_t second = 0) {
    auto world = school();
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    test_data::put16(pond, 0x360, type);
    test_data::put32(pond, 0x374, first);
    test_data::put16(pond, 0x39c, second);
    test_data::put32(pond, 0x3b0, 47);
    return world;
}

void class_exit() {
    const Pack pack(encode_pack(checkpoint(13, 9)));
    Explorer scout(pack, trainee);
    Explorer smith(pack, {"Hill Folk", "Smith"});
    if (scout.command("n").name != "Ridge" || scout.command("s").name != "Pond" ||
        render(smith.command("north"), true) != "\x1b[1;31mYou may not go through this exit!\x1b[0m\n" ||
        smith.location() != start || Explorer(pack).command("n").event != Event::blocked) {
        throw std::runtime_error("a required class admits only the matching pack ID and preserves position on denial");
    }
}

void race_exit() {
    auto world = checkpoint(14, 7);
    auto& race = world.definitions[{Kind::race, 9}].image;
    race.resize(126);
    test_data::put16(race, 0, 9);
    std::copy_n("Coast Folk", 10, race.data() + 2);
    const Pack pack(encode_pack(world));
    Explorer hill(pack, trainee);
    Explorer coast(pack, {"Coast Folk", "Scout"});
    if (hill.command("n").name != "Ridge" || hill.command("s").name != "Pond" ||
        coast.command("l n").name != "Ridge" || coast.command("n").event != Event::restricted ||
        coast.location() != start) {
        throw std::runtime_error("a race restriction compares race IDs independently of the class");
    }
}

void excluded_id() {
    const Pack classes(encode_pack(checkpoint(13, 0, 3)));
    const Pack races(encode_pack(checkpoint(14, 0, 7)));
    Explorer scout(classes, trainee);
    Explorer smith(classes, {"Hill Folk", "Smith"});
    if (scout.command("n").name != "Ridge" || render(smith.command("n"), false) != "You may not go through this exit!\n" ||
        Explorer(races, trainee).command("n").event != Event::restricted) {
        throw std::runtime_error("parameter two excludes one class or race when no ID is required");
    }
}

void level_exit() {
    for (const auto& world : {checkpoint(15, 1, 1), checkpoint(15, 0, 1), checkpoint(15, 1)}) {
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        if (scout.command("n").name != "Ridge" || scout.command("s").name != "Pond") {
            throw std::runtime_error("level ranges include both endpoints and zero leaves a side unbounded");
        }
    }
    const Pack pack(encode_pack(checkpoint(15, 2, 99)));
    Explorer scout(pack, trainee);
    const auto denial = "\x1b[1;31mYou have not progressed far enough to go through this exit!\x1b[0m\n";
    if (scout.command("l n").name != "Ridge" || render(scout.command("n"), true) != denial ||
        scout.location() != start) {
        throw std::runtime_error("deny a level-one character below the exit minimum without hiding the room");
    }
    // The console only creates level-one characters. Check the upper-bound reply separately.
    if (render(nextmud::Reply{Event::level_too_high}, false) != "You have progressed too far to go through this exit!\n") {
        throw std::runtime_error("distinguish a level above the maximum from one below the minimum");
    }
}

void restricted_round_trip() {
    auto world = checkpoint(13, 9);
    auto& ridge = world.definitions.at({Kind::room, 1, 2}).image;
    test_data::put16(ridge, 0x360 + 2, 13);
    test_data::put32(ridge, 0x374 + 4, 9);
    test_data::put32(ridge, 0x3b0 + 4, 48);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    if (scout.command("n").name != "Ridge" || scout.command("s").name != "Pond" || scout.location() != start) {
        throw std::runtime_error("matching restrictions allow a round trip even with different third parameters");
    }
}

void unsupported_requirements() {
    const auto hidden = [](const nextmud::World& world) {
        const Pack pack(encode_pack(world));
        Explorer scout(pack, trainee);
        if (scout.location() != start || scout.command("n").event != Event::blocked ||
            scout.command("l n").event != Event::blocked || scout.command("lock n").event != Event::no_exit ||
            render(scout.command("exits"), false) != "Obvious exits: northeast\n" || scout.location() != start) {
            throw std::runtime_error("invalid or unsafe requirements must stay indistinguishable from missing exits");
        }
    };
    for (const auto& world : {checkpoint(13, 0), checkpoint(13, 9, 3), checkpoint(13, 7), checkpoint(14, 9),
                              checkpoint(13, 0x10009), checkpoint(14, 0, 0xffff), checkpoint(15, 0),
                              checkpoint(15, 2, 1), checkpoint(15, 0, 0xffff), checkpoint(15, 65536)}) {
        hidden(world);
    }
    for (int i = 0; i < 9; ++i) {
        auto world = checkpoint(13, 9);
        auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
        auto& ridge = world.definitions.at({Kind::room, 1, 2}).image;
        switch (i) {
        case 0: test_data::put32(pond, 0x338, 1); break;
        case 1: test_data::put32(ridge, 0x338 + 4, 0); break;
        case 2: test_data::put32(pond, 0x3d8, 1); break;
        case 3: test_data::put32(ridge, 0x3b0 + 4, 1); break;
        case 4:
            test_data::put16(pond, 0x43c, 2);
            test_data::put16(pond, 0x464, 1); // Allow the start, not the special exit combination.
            break;
        case 5: test_data::put16(ridge, 0x5fa, 1); break;
        case 6: test_data::put16(ridge, 0x43c, 1); break;
        case 7:
        case 8:
            test_data::put16(ridge, 0x360 + 2, 13);
            test_data::put32(ridge, 0x374 + 4, i == 7 ? 3 : 9);
            test_data::put32(ridge, 0x3d8 + 4, i == 8 ? 1 : 0);
            break;
        default: throw std::logic_error("unknown restriction fixture");
        }
        hidden(world);
    }
}

void restricted_view() {
    const Pack pack(encode_pack(checkpoint(13, 3)));
    Explorer scout(pack, trainee);
    Explorer observer(pack);
    if (render(scout.command("exits"), false) != "Obvious exits: north, northeast\n" ||
        scout.command("look n").name != "Ridge" || scout.location() != start ||
        scout.command("lock n").event != Event::no_lock_benefit ||
        scout.command("bash n").event != Event::unavailable || scout.command("n").event != Event::restricted ||
        observer.command("look n").event != Event::blocked ||
        render(observer.command("exits"), false) != "Obvious exits: northeast\n") {
        throw std::runtime_error("a visible restriction prevents movement but not inspection by a character");
    }
}

void restriction_practice() {
    using nextmud::Practice;
    auto world = checkpoint(13, 3);
    auto& ridge = world.definitions.at({Kind::room, 1, 2}).image;
    auto& grove = world.definitions.at({Kind::room, 2, 1}).image;
    auto& yard = add_room(world, {2, 2}, "Yard");
    test_data::put32(grove, 0x338, 2);
    test_data::put16(grove, 0x360, 14);
    test_data::put32(grove, 0x374, 7);
    test_data::put32(yard, 0x338 + 4, 1);
    auto& loft = add_room(world, {1, 3}, "Loft");
    test_data::put32(ridge, 0x338, 3);
    test_data::put16(ridge, 0x360, 15);
    test_data::put16(ridge, 0x39c, 1);
    test_data::put32(loft, 0x338 + 4, 2);
    const Pack pack(encode_pack(world));
    Explorer role(pack, trainee, Practice::class_exit);
    Explorer race(pack, trainee, Practice::race_exit);
    Explorer level(pack, trainee, Practice::level_exit);
    if (role.location() != start || role.command("n").event != Event::restricted ||
        race.location() != RoomId{2, 1} || race.command("n").name != "Yard" || race.command("s").name != "Grove" ||
        level.location() != RoomId{1, 2} || level.command("n").name != "Loft" || level.command("s").name != "Ridge") {
        throw std::runtime_error("restriction practice selects the requested exit type without granting access");
    }
}

void room_level_limit() {
    auto world = school();
    auto& ridge = world.definitions.at({Kind::room, 1, 2}).image;
    test_data::put16(ridge, 0x43c, 2);
    test_data::put16(ridge, 0x464, 1);
    test_data::put16(world.definitions.at({Kind::room, 2, 1}).image, 0x43c, 2); // Zero is a real cap.
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    if (scout.command("n").name != "Ridge" || scout.command("s").name != "Pond" ||
        render(scout.command("ne"), false) != "You have progressed too far for this room.\n"
                                              "You are not permitted in that room!\n" ||
        scout.location() != start || Explorer(pack).command("ne").name != "Grove") {
        throw std::runtime_error("apply the destination level cap inclusively to characters across maps");
    }
}

void room_level_start() {
    auto world = school();
    test_data::put16(world.definitions.at({Kind::room, 1, 1}).image, 0x43c, 2);
    const Pack pack(encode_pack(world));
    if (Explorer(pack).location() != start || Explorer(pack, trainee).location() != RoomId{1, 2}) {
        throw std::runtime_error("character fallback must not start above a room level cap");
    }
    test_data::put16(world.definitions.at({Kind::room, 1, 2}).image, 0x43c, 2);
    test_data::put16(world.definitions.at({Kind::room, 2, 1}).image, 0x43c, 2);
    const Pack closed(encode_pack(world));
    try {
        (void)Explorer(closed, trainee);
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()) == "no suitable character starting room in pack") {
            return;
        }
        throw;
    }
    throw std::runtime_error("refuse a character start when every room is above the level limit");
}

void room_level_look() {
    auto world = gatehouse();
    test_data::put16(world.definitions.at({Kind::room, 1, 3}).image, 0x43c, 2);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee);
    const auto view = scout.command("l w");
    const std::string expected = "You have progressed too far for this room.\nVault\nObvious exits: closed gate east\n";
    if (view.event != Event::room || render(view, false) != expected ||
        scout.command("w").event != Event::blocked_locked_gate || scout.command("pi w").event != Event::gate_unlocked ||
        scout.command("op w").event != Event::gate_opened || scout.command("w").event != Event::over_room_limit ||
        scout.location() != start || scout.command("cl w").event != Event::gate_closed) {
        throw std::runtime_error("warn before the view but check the gate before denying room entry");
    }
}

void arena_entry() {
    auto world = gatehouse(0);
    test_data::put16(world.definitions.at({Kind::race, 7}).image, 38, 50); // 25 HP.
    test_data::put16(world.definitions.at({Kind::room, 1, 2}).image, 0x43c, 5);
    auto& vault = world.definitions.at({Kind::room, 1, 3}).image;
    test_data::put16(vault, 0x43c, 5);
    test_data::put32(vault, 0x338, 2);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee, nextmud::Practice::doors, [](int) { return 0; });
    for (int i = 0; i < 13; ++i) {
        (void)scout.command("bas w");
    }
    if (scout.command("he").health.current != 12 || scout.command("w").name != "Vault" ||
        scout.command("bas e").damage != 1 || scout.command("n").name != "Ridge" || scout.command("s").name != "Pond") {
        throw std::runtime_error("test half HP rounded down on entry, not within or leaving an arena");
    }
    const std::string denied = "You are not healthy enough to enter that room.\nYou are not permitted in that room!\n";
    if (render(scout.command("l n"), false) != "Ridge\nObvious exits: south\n" ||
        render(scout.command("n"), false) != denied ||
        render(scout.command("w"), false) != denied || scout.location() != start ||
        scout.command("he").health.current != 11 || Explorer(pack, trainee).command("n").name != "Ridge") {
        throw std::runtime_error("low HP blocks arena entry through plain exits and open gates, not inspection");
    }
}

void arena_practice() {
    auto world = school();
    // Reject the earlier map change from Pond even though it has a return route.
    test_data::put16(world.definitions.at({Kind::room, 2, 1}).image, 0x43c, 5);
    auto& ridge = world.definitions.at({Kind::room, 1, 2}).image;
    auto& ring = add_room(world, {1, 3}, "Ring");
    test_data::put16(ring, 0x43c, 5);
    test_data::put32(ridge, 0x338 + 9 * 4, 3);
    test_data::put32(ring, 0x338 + 8 * 4, 2);
    const Pack pack(encode_pack(world));
    Explorer scout(pack, trainee, nextmud::Practice::arena);
    if (Explorer(pack, trainee).location() != start || scout.location() != RoomId{1, 2} ||
        scout.command("l d").name != "Ring" || scout.command("d").name != "Ring" || scout.command("u").name != "Ridge") {
        throw std::runtime_error("arena practice starts outside a plain, same-map entrance with an opposite return");
    }
    const auto reject = [&] {
        const Pack unsafe(encode_pack(world));
        try {
            (void)Explorer(unsafe, trainee, nextmud::Practice::arena);
        } catch (const std::runtime_error& error) {
            if (std::string_view(error.what()) == "no suitable arena practice room in pack") {
                return;
            }
            throw;
        }
        throw std::runtime_error("arena practice must reject spells, special starts and missing opposite returns");
    };
    for (auto* endpoint : {&ridge, &ring}) {
        test_data::put16(*endpoint, 0x5fa, 1);
        reject();
        test_data::put16(*endpoint, 0x5fa, 0);
    }
    test_data::put16(ridge, 0x43c, 1);
    reject();
    test_data::put16(ridge, 0x43c, 0);
    test_data::put32(ring, 0x338 + 8 * 4, 0);
    test_data::put32(ring, 0x338, 2);
    reject();
}

void restricted_paths() {
    auto world = trail();
    auto& pond = world.definitions.at({Kind::room, 1, 1}).image;
    test_data::put32(pond, 0x3d8 + 4 * 4, 1);
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    for (auto verb : {"search", "open west", "unlock nw", "pick west", "n extra", "n;east"}) {
        if (player.command(verb).event != Event::unknown) {
            throw std::runtime_error("unsupported actions must not reveal or unlock more paths");
        }
    }
    for (auto direction : {"s", "east", "west", "ne", "nw", "se", "sw", "u", "down"}) {
        const auto reply = player.command(direction);
        if (reply.event != Event::blocked || !reply.exits.empty() || !reply.name.empty() ||
            !reply.lines.empty() || player.location() != start) {
            throw std::runtime_error("blocked and missing paths must be indistinguishable");
        }
    }
    if (player.command("look").exits != std::vector<std::string>{"north"}) {
        throw std::runtime_error("unexpected exit disclosure");
    }
}

void help() {
    auto world = trail();
    world.help["HELP1"] = {'h', 'i', 0x80};
    world.help["LEARN"] = {'x'};
    world.ui["HELP1"] = {'u'};
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    const auto list = player.command("help");
    const auto reply = player.command("HELP   help1");
    if (list.event != Event::help || list.lines != std::vector<std::string>{"HELP1", "LEARN"} ||
        reply.event != Event::resource || reply.body != world.help.at("HELP1") ||
        player.command("help none").event != Event::unavailable || player.location() != start) {
        throw std::runtime_error("expected a list and exact lookup of help topics, not UI messages");
    }
}

void help_menu() {
    auto world = trail();
    const std::string menu = "\x1b[2J\x1b[1;33mPaths\x1b[0m - trail guide\r\n";
    world.help["HL1B0"] = Bytes(menu.begin(), menu.end());
    world.help["HL1T1"] = {'p', 'a', 't', 'h', 's'};
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    const auto reply = player.command("help");
    if (render(reply, false) != "Paths - trail guide\n" ||
        render(reply, true) != "\x1b[1;33mPaths\x1b[0m - trail guide\x1b[0m\n") {
        throw std::runtime_error("show the help menu without raw IDs or screen controls");
    }
}

nextmud::World guide() {
    auto world = trail();
    auto topic = [&](const std::string& suffix, std::string_view aliases, char body) {
        world.help["HL1T" + suffix] = Bytes(aliases.begin(), aliases.end());
        world.help["HL1B" + suffix] = {static_cast<std::uint8_t>(body)};
    };
    topic("1", "  Trails  Walk Paths", 'a');
    topic("1A", "Trailhead  Routes Paths", 'b');
    topic("2", "Trail", 'c');
    world.help["HL1T3"] = {'L', 'o', 's', 't'};
    world.ui["HL1B3"] = {'u'};
    return world;
}

void help_shortcuts() {
    const Pack pack(encode_pack(guide()));
    Explorer player(pack, start);
    if (player.command("hel").event != Event::help || player.command("?").event != Event::help ||
        render(player.command("HeL\t routes"), false) != "b\n" || render(player.command("? trail"), false) != "c\n" ||
        player.command("hel topics").event != Event::topics || player.command("he").event != Event::unknown ||
        player.command("h").event != Event::unknown || player.command("?trail").event != Event::unknown) {
        throw std::runtime_error("help shortcuts keep topic lookup separate and reserve he for health");
    }
}

void named_help() {
    const Pack pack(encode_pack(guide()));
    Explorer player(pack, start);
    if (render(player.command("HELP   wAlK"), false) != "a\n" ||
        render(player.command("help\troutes"), false) != "b\n" ||
        render(player.command("help trail"), false) != "c\n" ||
        player.command("help paths").event != Event::unavailable ||
        player.command("help lost").event != Event::unavailable ||
        player.command("help walk paths").event != Event::unavailable) {
        throw std::runtime_error("use unique help aliases with matching body suffixes");
    }
}

void repeated_heading() {
    auto world = guide();
    world.help["HL1T1A"] = {'T', 'r', 'a', 'i', 'l', 's', ' ', 'T', 'r', 'a', 'i', 'l'};
    world.help["HL1T10"] = {'T', 'r', 'a', 'i', 'l'};
    world.help["HL1B10"] = {'d'};
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    if (render(player.command("help TRAIL"), false) != "c\n" ||
        player.command("help trai").event != Event::unavailable) {
        throw std::runtime_error("prefer the first exact heading in topic order, not an alias or prefix");
    }
}

void help_prefixes() {
    const Pack pack(encode_pack(guide()));
    Explorer player(pack, start);
    if (render(player.command("help trailh"), false) != "b\n" ||
        player.command("help trai").event != Event::unavailable ||
        player.command("help pat").event != Event::unavailable) {
        throw std::runtime_error("resolve shortened menu labels only when one page matches");
    }
}

void topic_list() {
    auto world = guide();
    world.help["HL1T4"] = {27, '[', '2', 'J'};
    world.help["HL1B4"] = {'x'};
    world.help["HL1T10"] = {'T', 'r', 'a', 'i', 'l', ' ', 'x'};
    world.help["HL1T9999"] = {'A', 'i', 'd', ' ', '?'};
    world.help["HL1B9999"] = {'z'};
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    const auto list = player.command("help topics");
    if (list.lines != std::vector<std::string>{"", "Trailhead", "Trail", "Lost", "Trail", "Aid ?"} ||
        render(list, true).find('\x1b') != std::string::npos ||
        player.command("help Aid ?").event != Event::unavailable ||
        render(player.command("help Aid"), false) != "z\n" ||
        player.command("help lost").event != Event::unavailable ||
        render(player.command("help walk"), false) != "a\n") {
        throw std::runtime_error("list safe headings in numeric order, independently of alias lookup");
    }
}

void topic_layout() {
    auto world = trail();
    world.help["HL1T1"] = Bytes(70, 'a');
    world.help["HL1T2"] = {'R', 'i', 'd', 'g', 'e'};
    world.help["HL1T3"] = {'L', 'a', 'k', 'e'};
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    const auto list = player.command("HELP TOPICS");
    const auto expected = "Available help topics:\n" + std::string(70, 'a') + ", Ridge,\nLake.\n";
    if (render(list, false) != expected || render(list, true) != expected) {
        throw std::runtime_error("wrap the comma-separated list at 78 columns including punctuation");
    }
}

void information_shortcuts() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    if (player.command("ma").event != Event::unavailable || player.command("exi").event != Event::exits ||
        player.command("exit").event != Event::exits || player.command("e").event != Event::blocked ||
        player.command("m").event != Event::unknown || player.command("ex").event != Event::unknown ||
        player.command("exi n").event != Event::unknown || player.command("ma extra").event != Event::unknown) {
        throw std::runtime_error("map and exit list shortcuts start at ma and exi; e stays east");
    }
}

void maps() {
    auto world = trail();
    world.maps["WATER.ANS"] = {0x1b, '[', '0', 'm', 0xdb};
    std::copy_n("water.ans", 9, world.definitions.at({Kind::room, 1, 1}).image.data() + 811);
    std::copy_n("lost.ans", 8, world.definitions.at({Kind::room, 1, 2}).image.data() + 811);
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    const auto reply = player.command("MAP");
    if (reply.event != Event::resource || reply.body != world.maps.at("WATER.ANS") ||
        player.command("n").event != Event::room || player.command("map").event != Event::unavailable) {
        throw std::runtime_error("expected exact map lookup with no fallback");
    }
}

void resource_limit() {
    auto world = trail();
    world.help["LIMIT"] = Bytes(65'536, 'a');
    world.help["LARGE"] = Bytes(65'537, 'b');
    world.help["HL1T1"] = {'l', 'a', 'r', 'g', 'e'};
    world.help["HL1B1"] = {'x'};
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    if (player.command("help limit").body.size() != 65'536 ||
        player.command("help large").event != Event::unavailable) {
        throw std::runtime_error("expected bounded console resource reads");
    }
}

void plain_output() {
    nextmud::Reply reply{Event::resource};
    reply.body = {0x82, '\r', '\n', 0xdb, 0xb3, 0xc4, '\t', 'x', 0, 7, 127, '\r', 'y'};
    if (render(reply, false) != "é\n█│─\tx\ny\n") {
        throw std::runtime_error("expected CP437 decoded to UTF-8 and safe line endings");
    }
}

void safe_colors() {
    nextmud::Reply reply{Event::resource};
    const std::string source = "\x1b[31;1mRed\x1b[2J\x1b[?25l\x1b[8m!\x1b]0;title\a\x1b[10;3H\x1b[123456m";
    reply.body.assign(source.begin(), source.end());
    if (render(reply, false) != "Red!\n" || render(reply, true) != "\x1b[31;1mRed!\x1b[0m\n") {
        throw std::runtime_error("allow only bounded style codes and reset before the next prompt");
    }
}

void room_colors() {
    nextmud::Reply room{Event::room, "P\x1b[31mond", {"Mist\x1b[2J", "Caf\x82"}, {"north", "west"}};
    if (render(room, true) != "\x1b[1;36mPond\x1b[0m\n"
                              "\x1b[0;37mMist\x1b[0m\n\x1b[0;37mCafé\x1b[0m\n"
                              "\x1b[0;32mObvious exits: north, west\x1b[0m\n" ||
        render(room, false) != "Pond\nMist\nCafé\nObvious exits: north, west\n") {
        throw std::runtime_error("apply only console colors to sanitized room fields");
    }
}

void movement_colors() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    std::istringstream input("exits\ns\ne\nquit\n");
    std::ostringstream output;
    run_console(player, input, output, true);
    if (output.str() != "\x1b[1;36mPond\x1b[0m\n\x1b[0;32mObvious exits: north, northeast\x1b[0m\n"
                        "> \x1b[0;32mObvious exits: north, northeast\x1b[0m\n"
                        "> \x1b[1;31mYou cannot go that way.\x1b[0m\n"
                        "> \x1b[1;31mYou cannot go that way.\x1b[0m\n> Goodbye.\n") {
        throw std::runtime_error("color missing and hidden paths identically and reset before prompts");
    }
}

void transcript() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    std::istringstream input("search\ne\nn\r\ns\nne\nsw\nmap\nquit\nn\n");
    std::ostringstream output;
    run_console(player, input, output, false);
    if (output.str() != "Pond\nObvious exits: north, northeast\n> Unknown command. Type help.\n"
                        "> You cannot go that way.\n> Ridge\nObvious exits: south\n"
                        "> Pond\nObvious exits: north, northeast\n> Grove\nObvious exits: southwest\n"
                        "> Pond\nObvious exits: north, northeast\n> Not available.\n> Goodbye.\n" ||
        player.location() != start || input.peek() != 'n') {
        throw std::runtime_error("unexpected local exploration transcript");
    }
}

void bounded_input() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    const std::string invalid = std::string(5000, ' ') + "n";
    if (player.command(invalid).event != Event::unknown) {
        throw std::runtime_error("oversized command reached movement");
    }
    std::istringstream input(invalid + "\n" + std::string(255, ' ') + "n\r\nquit\n");
    std::ostringstream output;
    run_console(player, input, output, false);
    if (output.str() != "Pond\nObvious exits: north, northeast\n> Command too long.\n"
                        "> Ridge\nObvious exits: south\n> Goodbye.\n") {
        throw std::runtime_error("reject the entire oversized line; resume at the next command");
    }
}

void starting_room() {
    auto world = trail();
    add_room(world, {0, 1}, "No exits");
    auto& trap = add_room(world, {0, 2}, "One way");
    test_data::put32(trap, 0x338, 1);
    const Pack pack(encode_pack(world));
    if (Explorer(pack).location() != start) {
        throw std::runtime_error("prefer a room with a supported return route to a dead end");
    }
}

void look() {
    nextmud::World world;
    auto& image = add_room(world, start, "Pond");
    std::copy_n("Ripples", 7, image.data() + 314);
    std::copy_n("Mist", 4, image.data() + 314 + std::size_t{6} * 71);
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    for (const auto* input : {"look", " L ", "LoOk"}) {
        const auto reply = player.command(input);
        if (reply.event != Event::room || reply.name != "Pond" ||
            reply.lines != std::vector<std::string>{"Ripples", "Mist"} || player.location() != start) {
            throw std::runtime_error("look should return the name and occupied description lines in order");
        }
    }
}

} // namespace

int main() {
    try {
        look();
        character_stats();
        health();
        empty_inventory();
        room_items();
        pickup();
        long_inventory();
        inventory_colors();
        encumbrance();
        drop_across_maps();
        stacked_items();
        transfer_conflicts();
        closed_gate();
        gate_lock();
        gate_round_trip();
        relock_gate();
        startup_gate();
        repeated_gate_commands();
        vertical_gate();
        default_gate_reset_count();
        unsupported_gates();
        key_door();
        relock_key_door();
        key_charges();
        duplicate_keys();
        restricted_keys();
        inventory_limits();
        status_shortcuts();
        ambiguous_character();
        picklocks_skill();
        practice_room();
        gate_practice();
        startup_practice();
        reset_count_practice();
        locked_door();
        startup_door();
        default_door_reset_count();
        unsupported_doors();
        picking_unlocks_only();
        opening_a_pair();
        search_misses();
        perception_rolls();
        passage_labels();
        discover_exit();
        passage_round_trip();
        restricted_searches();
        plain_return();
        search_practice();
        lock_visibility();
        door_shortcuts();
        relock_door();
        bash_door();
        bash_gate();
        bash_injury();
        bash_open_exit();
        fatal_bash();
        unsupported_bash();
        invalid_bash_roll();
        door_return_trip();
        house_look();
        house_views();
        unavailable_house();
        house_body();
        house_practice();
        brief_refresh();
        visible_exits();
        mode_shortcuts();
        movement_views();
        directional_look();
        direction_shortcuts();
        movement();
        class_exit();
        race_exit();
        excluded_id();
        level_exit();
        restricted_round_trip();
        unsupported_requirements();
        restricted_view();
        restriction_practice();
        room_level_limit();
        room_level_look();
        arena_entry();
        arena_practice();
        room_level_start();
        restricted_paths();
        help();
        help_menu();
        help_shortcuts();
        named_help();
        repeated_heading();
        help_prefixes();
        topic_list();
        topic_layout();
        information_shortcuts();
        maps();
        resource_limit();
        plain_output();
        safe_colors();
        room_colors();
        movement_colors();
        transcript();
        bounded_input();
        starting_room();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
