#include "explore.hpp"
#include "console.hpp"
#include "fixture.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {

using nextmud::Event;
using nextmud::Explorer;
using nextmud::Kind;
using nextmud::Pack;
using nextmud::RoomId;
using test_data::Bytes;

constexpr RoomId start{1, 1};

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

void brief_refresh() {
    auto world = trail();
    std::copy_n("Ripples", 7, world.definitions.at({Kind::room, 1, 1}).image.data() + 314);
    const Pack pack(encode_pack(world));
    Explorer player(pack, start);
    std::istringstream input("\r\n\nl\nquit\n");
    std::ostringstream output;
    run_console(player, input, output, false);
    if (output.str() != "Pond\nRipples\nExits: north, northeast\n"
                        "> Pond\nExits: north, northeast\n> Pond\nExits: north, northeast\n"
                        "> Pond\nRipples\nExits: north, northeast\n> Goodbye.\n" ||
        player.location() != start) {
        throw std::runtime_error("Enter refreshes the room without description lines");
    }
}

void visible_exits() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    const std::vector<std::string_view> expected{"north", "northeast"};
    const auto exits = player.command("exits");
    if (render(exits, false) != "Exits: north, northeast\n") {
        throw std::runtime_error("expected comma-separated exits");
    }
    if (exits.event != Event::exits || exits.exits != expected || player.command("l").exits != expected) {
        throw std::runtime_error("only ordinary and plain map exits should be listed");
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
        render(player.command("n"), false) != "Ridge\nExits: south\n" ||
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
    if (render(player.command("L\t NE"), false) != "Grove\nTrees\nExits: southwest\n" ||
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
    if (player.command("look").exits != std::vector<std::string_view>{"north"}) {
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
                              "\x1b[0;32mExits: north, west\x1b[0m\n" ||
        render(room, false) != "Pond\nMist\nCafé\nExits: north, west\n") {
        throw std::runtime_error("apply only console colors to sanitized room fields");
    }
}

void movement_colors() {
    const Pack pack(encode_pack(trail()));
    Explorer player(pack, start);
    std::istringstream input("exits\ns\ne\nquit\n");
    std::ostringstream output;
    run_console(player, input, output, true);
    if (output.str() != "\x1b[1;36mPond\x1b[0m\n\x1b[0;32mExits: north, northeast\x1b[0m\n"
                        "> \x1b[0;32mExits: north, northeast\x1b[0m\n"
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
    if (output.str() != "Pond\nExits: north, northeast\n> Unknown command. Type help.\n"
                        "> You cannot go that way.\n> Ridge\nExits: south\n"
                        "> Pond\nExits: north, northeast\n> Grove\nExits: southwest\n"
                        "> Pond\nExits: north, northeast\n> Not available.\n> Goodbye.\n" ||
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
    if (output.str() != "Pond\nExits: north, northeast\n> Command too long.\n"
                        "> Ridge\nExits: south\n> Goodbye.\n") {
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
        brief_refresh();
        visible_exits();
        movement_views();
        directional_look();
        movement();
        restricted_paths();
        help();
        help_menu();
        named_help();
        repeated_heading();
        help_prefixes();
        topic_list();
        topic_layout();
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
