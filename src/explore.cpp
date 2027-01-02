#include "explore.hpp"
#include "archive_bytes.hpp"

#include <algorithm>
#include <charconv>
#include <map>
#include <random>
#include <stdexcept>

namespace nextmud {
namespace {

Record room_at(const Pack& pack, RoomId id) {
    auto room = pack.find({Kind::room, id.map, id.room});
    if (!room) {
        throw std::runtime_error("room not found in pack");
    }
    return std::move(*room);
}

std::string text(archive::Bytes bytes) {
    return {bytes.begin(), std::ranges::find(bytes, 0)};
}

constexpr std::size_t resource_limit = 65'536;

bool file_description(archive::Bytes room) {
    return fold_ascii(text(room.subspan(314, 71))) == "FILE DESCRIPTION";
}

std::vector<std::string> house_lines(const Pack& pack, archive::Bytes room, std::size_t limit) {
    auto key = fold_ascii(text(room.subspan(385, 71)));
    if (!key.ends_with(".HSE") || room[456] != 0) { // No section selector in the third field.
        return {};
    }
    const auto body = pack.resource("DESC", std::move(key), resource_limit);
    if (!body || body->empty() || body->front() == '\r' || body->front() == '\n' ||
        std::ranges::find(*body, 0) != body->end()) {
        return {};
    }
    std::vector<std::string> lines;
    archive::Bytes rest(*body);
    while (!rest.empty() && lines.size() < limit) {
        const auto end = std::ranges::find_if(rest, [](auto c) { return c == '\r' || c == '\n'; });
        lines.emplace_back(rest.begin(), end);
        if (end == rest.end()) {
            break;
        }
        const bool crlf = *end == '\r' && end + 1 != rest.end() && end[1] == '\n';
        rest = rest.subspan(lines.back().size() + (crlf ? 2 : 1));
    }
    return lines;
}

// Fixed stopping points keep shortcuts stable even when other commands are unavailable.
struct Word {
    std::string_view name;
    std::size_t minimum;
    std::string_view alias{};

    bool matches(std::string_view token) const {
        return (!alias.empty() && token == alias) || (token.size() >= minimum && name.starts_with(token));
    }
};

constexpr Word directions[]{
    {"north", 5, "n"}, {"south", 5, "s"}, {"east", 3, "e"}, {"west", 4, "w"},
    {"northeast", 6, "ne"}, {"northwest", 6, "nw"}, {"southeast", 6, "se"}, {"southwest", 6, "sw"},
    {"up", 1}, {"down", 3, "d"},
};

std::string_view command_name(std::string_view token) {
    constexpr Word commands[]{
        {"look", 1}, {"exits", 3}, {"map", 2}, {"help", 3, "?"}, {"status", 2, "stats"},
        {"health", 2}, {"brief", 3}, {"quiet", 2}, {"verbose", 4}, {"quit", 4, "q"}, {"x", 1},
        {"picklock", 2}, {"open", 2}, {"close", 2}, {"lock", 3}, {"bash", 3}, {"search", 3},
        {"inventory", 4, "i"}, {"keys", 2}, {"get", 1}, {"drop", 3}, {"use", 2},
    };
    for (const auto& word : commands) {
        if (word.matches(token)) {
            return word.name;
        }
    }
    return {};
}

bool traversable(const Exit& exit) {
    return exit.target.room && ((exit.type == 0 && !exit.first) || exit.type == 8) &&
           !exit.second && !exit.trailing_parameters();
}

bool has_spell(archive::Bytes image) {
    return archive::u16(image, 0x5fa) || archive::u32(image, 0x600);
}

constexpr std::uint16_t gate_type = 11;
constexpr std::uint16_t class_type = 13;
constexpr std::uint16_t race_type = 14;
constexpr std::uint16_t level_type = 15;

bool simple_door(archive::Bytes image, const Exit& exit) {
    // NT queues the same reset count for 0 and 1 on ordinary doors and gates only.
    const bool ordinary = (exit.type == 7 || exit.type == gate_type) && (exit.first == 0 || exit.first == 2) &&
                          exit.third <= 1 && !exit.fourth;
    const bool keyed = exit.type == 2 && exit.first && exit.second == 2 && !exit.trailing_parameters();
    return exit.target.room && (ordinary || keyed) && !has_spell(image);
}

constexpr std::size_t opposite[]{1, 0, 3, 2, 7, 6, 5, 4, 9, 8};

RoomId room_id(archive::Bytes image) {
    return {archive::u32(image, 0), archive::u32(image, 4)};
}

std::uint16_t room_type(archive::Bytes room) {
    return archive::u16(room, 0x43c);
}

bool arena(archive::Bytes room) {
    return room_type(room) == 5;
}

bool plain_room(archive::Bytes room) {
    return !room_type(room) && !has_spell(room);
}

bool over_room_limit(archive::Bytes room) {
    return room_type(room) == 2 && Character::level > archive::u16(room, 0x464);
}

bool valid_requirement(const Pack& pack, const Exit& exit) {
    if (exit.type < class_type || exit.type > level_type || exit.second < 0 || (!exit.first && !exit.second)) {
        return false;
    }
    if (exit.type == level_type) {
        return exit.first <= 65'535 && (!exit.second || exit.first <= static_cast<std::uint32_t>(exit.second));
    }
    if (exit.first && exit.second) {
        return false;
    }
    const auto id = exit.first ? exit.first : static_cast<std::uint32_t>(exit.second);
    return pack.find({exit.type == class_type ? Kind::clas : Kind::race, id}).has_value();
}

bool restricted_exit(const Pack& pack, archive::Bytes room, std::size_t slot, const Exit& exit) {
    if (!exit.target.room || exit.fourth || !valid_requirement(pack, exit) ||
        exit.target == room_id(room) || !plain_room(room)) {
        return false;
    }
    const auto other = room_at(pack, exit.target);
    const auto back = room_exit(other.image, opposite[slot]);
    // The NT class, race and level checks use only the first two parameters.
    const bool same = back.type == exit.type && back.first == exit.first && back.second == exit.second && !back.fourth;
    return plain_room(other.image) && back.target == room_id(room) &&
           (same || (back.type == 0 && traversable(back)));
}

std::optional<Event> restriction_denial(const Character& character, const Exit& exit) {
    if (exit.type == level_type) {
        if (character.level < exit.first) {
            return Event::level_too_low;
        }
        if (exit.second && character.level > exit.second) {
            return Event::level_too_high;
        }
    } else {
        const auto id = exit.type == class_type ? character.class_id : character.race_id;
        if (exit.first ? id != exit.first : id == exit.second) {
            return Event::restricted;
        }
    }
    return std::nullopt;
}

std::string passage_label(std::string_view direction) {
    // The NT exit list has distinct capitalization for north and east.
    std::string label = direction == "north" ? "Secret passage " : "secret passage ";
    if (direction == "east") {
        direction = "East";
    } else if (direction == "up") {
        direction = "above";
    } else if (direction == "down") {
        direction = "below";
    }
    label += direction;
    return label;
}

std::string door_label(const Exit& exit, std::string_view direction, bool open) {
    std::string label = open ? "open " : "closed ";
    const bool gate = exit.type == gate_type;
    if (gate && (direction == "up" || direction == "down")) {
        return label + (direction == "up" ? "trap door above" : "trap door below");
    }
    label += gate ? "gate " : "door ";
    label += direction;
    return label;
}

bool simple_passage(const Exit& exit) {
    return exit.target.room && exit.type == 6 && exit.first == 2 && !exit.second && !exit.trailing_parameters();
}

bool searchable(const Pack& pack, archive::Bytes image, std::size_t slot, const Exit& exit) {
    if (!simple_passage(exit) || exit.target == room_id(image) || has_spell(image)) {
        return false;
    }
    const auto other = room_at(pack, exit.target);
    const auto back = room_exit(other.image, opposite[slot]);
    return !has_spell(other.image) && back.target == room_id(image) &&
           (simple_passage(back) || (back.type == 0 && traversable(back)));
}

// Validate both sides before showing a door. The signed modifiers may differ.
std::optional<Exit> door_return(const Pack& pack, archive::Bytes image, std::size_t slot, const Exit& exit) {
    const auto here = room_id(image);
    if (!simple_door(image, exit) || exit.target == here) {
        return std::nullopt;
    }
    const auto other = room_at(pack, exit.target);
    const auto back = room_exit(other.image, opposite[slot]);
    // Match the stored states before applying startup locks. For type 2, match the key ID.
    if (back.target != here || back.type != exit.type || back.first != exit.first || !simple_door(other.image, back)) {
        return std::nullopt;
    }
    if (exit.type == 2 && !Inventory::simple_key(pack, exit.first)) {
        return std::nullopt;
    }
    return back;
}

std::optional<DoorKey> paired_door(const Pack& pack, archive::Bytes image, std::size_t slot, const Exit& exit) {
    if (!door_return(pack, image, slot, exit)) {
        return std::nullopt;
    }
    const auto here = room_id(image);
    return here < exit.target ? DoorKey{here, slot} : DoorKey{exit.target, opposite[slot]};
}

bool round_trip(const Pack& pack, archive::Bytes room, RoomId id, std::optional<Practice> practice) {
    if ((practice == Practice::house || practice == Practice::arena) && !plain_room(room)) {
        return false;
    }
    for (std::size_t slot = 0; slot < std::size(directions); ++slot) {
        const auto exit = room_exit(room, slot);
        if (!traversable(exit) || exit.target == id) {
            continue;
        }
        const auto next = room_at(pack, exit.target);
        if (practice == Practice::arena) {
            const auto reverse = room_exit(next.image, opposite[slot]);
            if (exit.type == 0 && arena(next.image) && !has_spell(next.image) &&
                reverse.type == 0 && traversable(reverse) && reverse.target == id) {
                return true;
            }
            continue;
        }
        if ((practice == Practice::house && !plain_room(next.image)) || (practice && over_room_limit(next.image))) {
            continue;
        }
        for (std::size_t back = 0; back < std::size(directions); ++back) {
            const auto reverse = room_exit(next.image, back);
            if (traversable(reverse) && reverse.target == id) {
                return true;
            }
        }
    }
    return false;
}

// An exploration entry point, not a claim about the original character spawn.
RoomId starting_room(const Pack& pack, std::optional<Practice> practice = std::nullopt) {
    const auto count = pack.count("ROOM");
    if (!count) {
        throw std::runtime_error("no rooms in pack");
    }
    const auto requirement = practice == Practice::class_exit ? class_type :
                             practice == Practice::race_exit ? race_type :
                             practice == Practice::level_exit ? level_type : 0;
    std::optional<RoomId> first;
    std::optional<RoomId> counted_bonus;
    std::optional<RoomId> fallback;
    for (std::size_t i = 0; i < count; ++i) {
        const auto id = pack.room_id(i);
        const auto room = room_at(pack, id);
        if (practice && over_room_limit(room.image)) {
            continue;
        }
        if (!first) {
            first = id;
        }
        if (practice == Practice::arena) {
            if (round_trip(pack, room.image, id, practice)) {
                return id;
            }
            continue;
        }
        if (practice == Practice::house) {
            if (file_description(room.image) && round_trip(pack, room.image, id, practice) &&
                !house_lines(pack, room.image, 1).empty()) {
                return id;
            }
            continue;
        }
        bool candidate = !practice;
        bool counted = false;
        for (std::size_t slot = 0; !candidate && slot < std::size(directions); ++slot) {
            const auto exit = room_exit(room.image, slot);
            if (requirement) {
                // A supported restriction already guarantees a return for every admitted character.
                if (exit.type == requirement && restricted_exit(pack, room.image, slot, exit)) {
                    return id;
                }
            } else if (practice == Practice::search) {
                candidate = searchable(pack, room.image, slot, exit);
            } else {
                const auto type = practice == Practice::gate ? gate_type : 7;
                if (exit.type != type || exit.second <= 0) {
                    continue;
                }
                if (const auto back = door_return(pack, room.image, slot, exit)) {
                    // Keep existing practice starts ahead of pairs with an explicit reset count.
                    candidate = !exit.third && !back->third;
                    counted = !candidate && !counted_bonus;
                }
            }
        }
        if ((candidate || counted || (practice == Practice::doors && !fallback)) &&
            round_trip(pack, room.image, id, practice)) {
            if (candidate) {
                return id;
            }
            if (counted) {
                counted_bonus = id;
            } else {
                fallback = id;
            }
        }
    }
    if (counted_bonus) {
        return *counted_bonus;
    }
    if (requirement) {
        throw std::runtime_error("no suitable restriction practice room in pack");
    }
    if (practice == Practice::search) {
        throw std::runtime_error("no suitable search practice room in pack");
    }
    if (practice == Practice::gate) {
        throw std::runtime_error("no suitable gate practice room in pack");
    }
    if (practice == Practice::house) {
        throw std::runtime_error("no suitable house practice room in pack");
    }
    if (practice == Practice::arena) {
        throw std::runtime_error("no suitable arena practice room in pack");
    }
    if (!first) {
        throw std::runtime_error("no suitable character starting room in pack");
    }
    return fallback.value_or(*first);
}

} // namespace

Reply Explorer::describe(archive::Bytes room, View view) {
    Reply reply{view == View::exits ? Event::exits : Event::room};
    for (std::size_t i = 0; i < std::size(directions); ++i) {
        const auto exit = room_exit(room, i);
        if (traversable(exit) || (character_ && restricted_exit(pack_, room, i, exit))) {
            reply.exits.emplace_back(directions[i].name);
        } else if (discoveries_.contains({room_id(room), i})) {
            reply.exits.push_back(passage_label(directions[i].name));
        } else if (character_) {
            if (const auto key = paired_door(pack_, room, i, exit)) {
                reply.exits.push_back(door_label(exit, directions[i].name, state(*key) == Door::open));
            }
        }
    }
    if (view == View::exits) {
        return reply;
    }
    if (character_) {
        reply.items = inventory_.visible(pack_, room);
    }
    reply.name = text(room.subspan(261, 53));
    if (file_description(room)) {
        // The NT title pass stops at one line. The full pass starts again at line one.
        reply.lines = house_lines(pack_, room, view == View::brief ? 1 : 500);
        if (!reply.lines.empty()) {
            reply.name = reply.lines.front();
            if (view == View::brief) {
                reply.lines.clear();
            }
        }
        return reply;
    }
    if (view == View::brief) {
        return reply;
    }
    for (std::size_t i = 0; i < 7; ++i) {
        auto line = text(room.subspan(314 + i * 71, 71));
        if (!line.empty()) {
            reply.lines.push_back(std::move(line));
        }
    }
    return reply;
}

namespace {

std::string_view trim(std::string_view input) {
    const auto start = input.find_first_not_of(" \t");
    if (start == input.npos) {
        return {};
    }
    return input.substr(start, input.find_last_not_of(" \t") - start + 1);
}

Reply resource(const Pack& pack, std::string_view section, const std::string& key) {
    if (auto value = pack.resource(section, key, resource_limit)) {
        Reply reply{Event::resource};
        reply.body = std::move(*value);
        return reply;
    }
    return {Event::unavailable};
}

using Topics = std::map<std::string, std::string>;

void add_aliases(Topics& topics, std::string_view words, const std::string& body) {
    auto rest = trim(words);
    while (!rest.empty()) {
        const auto word = rest.substr(0, rest.find(' '));
        auto [it, inserted] = topics.try_emplace(fold_ascii(std::string(word)), body);
        if (!inserted && it->second != body) {
            it->second.clear();
        }
        rest = trim(rest.substr(word.size()));
    }
}

Reply help_topic(const Pack& pack, std::string query) {
    query = fold_ascii(std::move(query));
    const auto keys = pack.help_topics();
    if (std::ranges::binary_search(keys, query)) {
        return resource(pack, "HELP", query);
    }
    const bool listing = query == "TOPICS";
    std::multimap<unsigned, std::string> headings;
    Topics topics;
    std::string heading_body;
    unsigned heading_number{};
    std::size_t remaining = 65'536;
    for (const auto& key : keys) {
        if (!key.starts_with("HL1T")) {
            continue;
        }
        const auto body = "HL1B" + key.substr(4);
        if (!listing && !std::ranges::binary_search(keys, body)) {
            continue;
        }
        const auto names = pack.resource("HELP", key, 128);
        if (!names || names->size() > remaining) {
            return {Event::unavailable}; // Never use a partial index.
        }
        remaining -= names->size();
        if (!std::ranges::all_of(*names, [](auto c) { return c >= 32 && c <= 126; })) {
            continue;
        }
        const std::string words(names->begin(), names->end());
        if (!listing) {
            add_aliases(topics, words, body);
        }
        // The pack sorts keys lexically. Order by number, retaining suffix order within a number.
        unsigned number{};
        const auto parsed = std::from_chars(key.data() + 4, key.data() + key.size(), number);
        if (parsed.ec != std::errc{} || words.empty()) {
            continue;
        }
        const auto heading = key == "HL1T9999" ? words : words.substr(0, words.find(' '));
        if (listing) {
            headings.emplace(number, heading);
        } else if (fold_ascii(heading) == query && (heading_body.empty() || number < heading_number)) {
            heading_body = body;
            heading_number = number;
        }
    }
    if (listing) {
        Reply reply{headings.empty() ? Event::help : Event::topics};
        for (auto& entry : headings) {
            reply.lines.push_back(std::move(entry.second));
        }
        return reply;
    }
    auto match = topics.lower_bound(query);
    if (match == topics.end() || !match->first.starts_with(query)) {
        return {Event::unavailable};
    }
    // A display label can contain several words. Only disambiguate an exact keyword.
    const auto& body = match->first == query && !heading_body.empty() ? heading_body : match->second;
    if (body.empty()) {
        return {Event::unavailable};
    }
    if (match->first != query) {
        for (++match; match != topics.end() && match->first.starts_with(query); ++match) {
            if (match->second != body) {
                return {Event::unavailable};
            }
        }
    }
    return resource(pack, "HELP", body);
}

} // namespace

Explorer::Explorer(const Pack& pack) : Explorer(pack, starting_room(pack)) {}

Explorer::Explorer(const Pack& pack, RoomId start)
    : pack_(pack), location_(start), room_(room_at(pack, start)) {}

Explorer::Explorer(const Pack& pack, CharacterChoice choice, Practice practice, Roll roller)
    : Explorer(pack, starting_room(pack, practice)) {
    character_.emplace(pack, choice);
    roll_ = roller;
}

int Explorer::roll(int upper) const {
    if (!roll_) {
        std::random_device random;
        return std::uniform_int_distribution<int>(0, upper - 1)(random);
    }
    const int result = roll_(upper);
    if (result < 0 || result >= upper) {
        throw std::out_of_range("invalid exploration roll");
    }
    return result;
}

Explorer::Door Explorer::state(DoorKey key) const {
    if (const auto it = doors_.find(key); it != doors_.end()) {
        return it->second;
    }
    // NT fresh-world preload locks even pairs stored as open. Never rewrite the pack.
    return Door::locked;
}

Reply Explorer::operate(DoorKey key, std::string_view verb, const Exit& exit) {
    const auto door = state(key);
    const bool gate = exit.type == gate_type;
    if (verb == "open") {
        if (door == Door::locked) {
            return {gate ? Event::gate_locked : Event::locked};
        }
        if (door == Door::open) {
            return {gate ? Event::gate_already_open : Event::unavailable};
        }
        doors_[key] = Door::open;
        return {gate ? Event::gate_opened : Event::opened};
    }
    if (verb == "close") {
        if (door != Door::open) {
            return {gate ? Event::gate_not_open : Event::unavailable};
        }
        doors_[key] = Door::closed;
        return {gate ? Event::gate_closed : Event::closed};
    }
    if (verb == "lock") {
        // For key doors parameter two is the initial state, not a picking modifier.
        if (exit.type != 2 && exit.second > 0) {
            return {Event::no_lock_benefit};
        }
        if (door != Door::closed) {
            return {gate ? Event::gate_close_before_lock : Event::close_before_lock};
        }
        doors_[key] = Door::locked;
        return {gate ? Event::gate_relocked : Event::relocked};
    }
    if (character_ && verb == "bash" && exit.type != 2) {
        const bool success = door != Door::open && roll(100) < character_->strength + exit.second;
        // Even an already open door reaches the separate injury check.
        const int damage = roll(100) < 25 ? 1 + roll(3) : 0;
        Event result = Event::bash_failed;
        if (door == Door::open) {
            result = gate ? Event::bash_open_gate : Event::bash_open_door;
        } else if (success) {
            doors_[key] = Door::open;
            result = gate ? Event::gate_bashed : Event::door_bashed;
        }
        auto& hp = character_->health;
        hp.current = std::max(0, hp.current - damage);
        return {.event = result, .health = hp, .damage = damage};
    }
    if (character_ && verb == "picklock" && exit.type != 2) {
        if (door != Door::locked) {
            return {gate ? Event::gate_pick_failed : Event::unavailable};
        }
        if (!character_->can_pick(exit.second, roll(100))) {
            return {gate ? Event::gate_pick_failed : Event::pick_failed};
        }
        doors_[key] = Door::closed;
        return {gate ? Event::gate_unlocked : Event::unlocked};
    }
    return {Event::unavailable};
}

Reply Explorer::command(std::string_view input) {
    if (character_ && character_->health.current == 0) {
        return {Event::quit};
    }
    if (input.size() > max_command) {
        return {Event::unknown};
    }
    std::string cmd(trim(input));
    for (auto& c : cmd) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    if (cmd.empty()) {
        return describe(room_.image, View::brief);
    }
    const auto token = std::string_view(cmd).substr(0, cmd.find_first_of(" \t"));
    const auto argument = trim(std::string_view(cmd).substr(token.size()));
    const auto verb = command_name(token);
    const bool looking = verb == "look";
    const bool locking = character_ && verb == "lock";
    const bool operating = character_ && (verb == "open" || verb == "close" || locking ||
                                          verb == "picklock" || verb == "bash");
    const bool searching = character_ && verb == "search";
    const bool using_key = character_ && verb == "use";
    const bool directional = looking || operating || searching || using_key;
    if (character_ && verb == "get" && !argument.empty()) {
        return inventory_.take(pack_, room_.image, argument, character_->capacity);
    }
    if (character_ && verb == "drop" && !argument.empty()) {
        return inventory_.drop(pack_, room_.image, argument);
    }
    if (!argument.empty() && !directional && verb != "help") {
        return {Event::unknown};
    }
    if (character_ && (verb == "inventory" || verb == "keys")) {
        return inventory_.list(verb == "keys", character_->capacity);
    }
    if (character_ && verb == "health") {
        return {.event = Event::health, .health = character_->health};
    }
    if (character_ && verb == "status") {
        const auto& c = *character_;
        return {Event::stats, {}, {"Race: " + c.race, "Class: " + c.profession,
                                  "Level: " + std::to_string(c.level),
                                  "Intellect: " + std::to_string(c.intellect),
                                  "Willpower: " + std::to_string(c.willpower),
                                  "Agility: " + std::to_string(c.agility),
                                  "Charm: " + std::to_string(c.charm),
                                  "Perception: " + std::to_string(c.perception),
                                  "Picklocks: " + std::to_string(c.picklocks)}};
    }
    if (verb == "quit" || verb == "x") {
        return {Event::quit};
    }
    if (verb == "brief" || verb == "quiet" || verb == "verbose") {
        brief_ = verb != "verbose";
        return {brief_ ? Event::brief : Event::verbose};
    }
    if (verb == "help") {
        if (!argument.empty()) {
            return help_topic(pack_, std::string(argument));
        }
        auto menu = resource(pack_, "HELP", "HL1B0");
        if (!menu.body.empty()) {
            return menu;
        }
        return {Event::help, {}, pack_.help_topics()};
    }
    if (verb == "map") {
        return resource(pack_, "ANSI", text(archive::Bytes(room_.image).subspan(811, 13)));
    }
    if (verb == "exits") {
        return describe(room_.image, View::exits);
    }
    if (looking && argument.empty()) {
        return describe(room_.image);
    }
    if (searching && argument.empty()) {
        return {Event::unavailable}; // Searching for items is separate from directional searches.
    }
    auto direction = directional ? argument : token;
    std::string_view key_name;
    if (using_key) {
        const auto split = argument.find_last_of(" \t");
        if (split == argument.npos) {
            return {Event::unknown};
        }
        key_name = trim(argument.substr(0, split));
        direction = argument.substr(split + 1);
    }
    for (std::size_t i = 0; i < std::size(directions); ++i) {
        if (!directions[i].matches(direction)) {
            continue;
        }
        const auto exit = room_exit(room_.image, i);
        if (searching) {
            const auto side = std::pair{location_, i};
            const bool found = !discoveries_.contains(side) && searchable(pack_, room_.image, i, exit) &&
                               character_->can_find_exit(roll(100));
            if (found) {
                discoveries_.insert(side);
            }
            return {found ? Event::discovered : Event::search_miss, std::string(directions[i].name)};
        }
        const auto key = character_ ? paired_door(pack_, room_.image, i, exit) : std::nullopt;
        if (using_key) {
            if (!key || exit.type != 2 || state(*key) != Door::locked) {
                return {Event::unavailable};
            }
            auto& door = doors_.try_emplace(*key, Door::locked).first->second;
            if (!inventory_.use_key(key_name, exit.first)) {
                return {Event::unavailable};
            }
            door = Door::closed;
            return {Event::unlocked};
        }
        const bool restricted = character_ && restricted_exit(pack_, room_.image, i, exit);
        if (locking && !key) {
            // Only acknowledge exits the character can already see.
            if (traversable(exit) || restricted || discoveries_.contains({location_, i})) {
                return {Event::no_lock_benefit};
            }
            return {Event::no_exit, std::string(directions[i].name)};
        }
        if (operating) {
            return key ? operate(*key, verb, exit) : Reply{Event::unavailable};
        }
        // A gate obstructs movement, not sight. An ordinary or keyed door blocks both.
        if (key) {
            const auto door = state(*key);
            if (door != Door::open && looking && exit.type != gate_type) {
                return {Event::blocked_door_view};
            }
            if (door != Door::open && !looking) {
                if (exit.type == gate_type) {
                    return {door == Door::locked ? Event::blocked_locked_gate : Event::blocked_closed_gate};
                }
                if (exit.type == 2) {
                    return {Event::blocked_key_door};
                }
                return {door == Door::locked ? Event::blocked_locked_door : Event::blocked_closed_door};
            }
        }
        // Searching reveals a way through, not a view of the destination.
        const bool passage = !looking && discoveries_.contains({location_, i});
        if (!key && !traversable(exit) && !passage && !restricted) {
            return {Event::blocked};
        }
        if (restricted && !looking) {
            if (const auto denial = restriction_denial(*character_, exit)) {
                return {*denial};
            }
        }
        auto destination = room_at(pack_, exit.target);
        const bool over_limit = character_ && over_room_limit(destination.image);
        if (looking) {
            // Directional look reports the room limit but still displays the destination.
            auto view = describe(destination.image);
            view.level_warning = over_limit;
            return view;
        }
        if (over_limit) {
            return {Event::over_room_limit};
        }
        if (character_ && arena(destination.image) && !arena(room_.image) &&
            character_->health.current < character_->health.maximum / 2) {
            return {Event::low_arena_health};
        }
        room_ = std::move(destination);
        location_ = exit.target;
        return describe(room_.image, brief_ ? View::brief : View::full);
    }
    if (locking) {
        return {argument.empty() ? Event::lock_missing_direction : Event::lock_invalid_direction};
    }
    return {Event::unknown};
}

} // namespace nextmud
