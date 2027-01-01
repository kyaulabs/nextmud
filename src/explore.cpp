#include "explore.hpp"
#include "archive_bytes.hpp"

#include <algorithm>
#include <map>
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

struct Direction {
    std::string_view name;
    std::string_view abbreviation;
};
constexpr Direction directions[]{
    {"north", "n"}, {"south", "s"}, {"east", "e"}, {"west", "w"},
    {"northeast", "ne"}, {"northwest", "nw"}, {"southeast", "se"}, {"southwest", "sw"},
    {"up", "u"}, {"down", "d"},
};

bool traversable(const Exit& exit) {
    return exit.target.room && (exit.type == 0 || exit.type == 8) && !exit.extra_parameters;
}

// An exploration entry point, not a claim about the original character spawn.
RoomId starting_room(const Pack& pack) {
    const auto count = pack.count("ROOM");
    if (!count) {
        throw std::runtime_error("no rooms in pack");
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto id = pack.room_id(i);
        const auto room = room_at(pack, id);
        for (std::size_t slot = 0; slot < std::size(directions); ++slot) {
            const auto exit = room_exit(room.image, slot);
            if (!traversable(exit) || exit.target == id) {
                continue;
            }
            const auto next = room_at(pack, exit.target);
            for (std::size_t back = 0; back < std::size(directions); ++back) {
                const auto reverse = room_exit(next.image, back);
                if (traversable(reverse) && reverse.target == id) {
                    return id;
                }
            }
        }
    }
    return pack.room_id(0);
}

enum class View { full, brief, exits };

Reply describe(archive::Bytes room, View view = View::full) {
    Reply reply{view == View::exits ? Event::exits : Event::room};
    for (std::size_t i = 0; i < std::size(directions); ++i) {
        if (traversable(room_exit(room, i))) {
            reply.exits.push_back(directions[i].name);
        }
    }
    if (view == View::exits) {
        return reply;
    }
    reply.name = text(room.subspan(261, 53));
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

std::string_view trim(std::string_view input) {
    const auto start = input.find_first_not_of(" \t");
    if (start == input.npos) {
        return {};
    }
    return input.substr(start, input.find_last_not_of(" \t") - start + 1);
}

Reply resource(const Pack& pack, std::string_view section, const std::string& key) {
    if (auto value = pack.resource(section, key, 65'536)) {
        Reply reply{Event::resource};
        reply.body = std::move(*value);
        return reply;
    }
    return {Event::unavailable};
}

// HL1T<suffix> holds space-separated keywords for HL1B<suffix>, not display text.
using Topics = std::map<std::string, std::string>;

Topics help_aliases(const Pack& pack, const std::vector<std::string>& keys) {
    Topics topics;
    std::size_t remaining = 65'536;
    for (const auto& key : keys) {
        if (!key.starts_with("HL1T")) {
            continue;
        }
        const auto body = "HL1B" + key.substr(4);
        if (!std::ranges::binary_search(keys, body)) {
            continue;
        }
        const auto names = pack.resource("HELP", key, 128);
        if (!names || names->size() > remaining) {
            return {}; // A partial index could make an ambiguous keyword look unique.
        }
        remaining -= names->size();
        if (!std::ranges::all_of(*names, [](auto c) { return c >= 32 && c <= 126; })) {
            continue;
        }
        const auto words = fold_ascii({names->begin(), names->end()});
        auto rest = trim(words);
        while (!rest.empty()) {
            const auto word = rest.substr(0, rest.find(' '));
            auto [it, inserted] = topics.try_emplace(std::string(word), body);
            if (!inserted && it->second != body) {
                it->second.clear();
            }
            rest = trim(rest.substr(word.size()));
        }
    }
    return topics;
}

Reply help_topic(const Pack& pack, std::string key) {
    key = fold_ascii(std::move(key));
    const auto keys = pack.help_topics();
    if (std::ranges::binary_search(keys, key)) {
        return resource(pack, "HELP", key);
    }
    const auto topics = help_aliases(pack, keys);
    if (key == "TOPICS") {
        Reply reply{Event::help};
        for (const auto& [word, body] : topics) {
            if (!body.empty() && !std::ranges::binary_search(keys, word)) {
                reply.lines.push_back(word);
            }
        }
        return reply;
    }
    auto match = topics.lower_bound(key);
    if (match == topics.end() || !match->first.starts_with(key) || match->second.empty()) {
        return {Event::unavailable};
    }
    const auto& body = match->second;
    if (match->first != key) {
        for (++match; match != topics.end() && match->first.starts_with(key); ++match) {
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

Reply Explorer::command(std::string_view input) {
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
    if (cmd == "quit") {
        return {Event::quit};
    }
    if (cmd == "brief" || cmd == "verbose") {
        brief_ = cmd == "brief";
        return {brief_ ? Event::brief : Event::verbose};
    }
    if (cmd == "help") {
        auto menu = resource(pack_, "HELP", "HL1B0");
        if (!menu.body.empty()) {
            return menu;
        }
        return {Event::help, {}, pack_.help_topics()};
    }
    if (cmd == "map") {
        return resource(pack_, "ANSI", text(archive::Bytes(room_.image).subspan(811, 13)));
    }
    if (cmd.starts_with("help ") || cmd.starts_with("help\t")) {
        return help_topic(pack_, std::string(trim(std::string_view(cmd).substr(5))));
    }
    if (cmd == "exits") {
        return describe(room_.image, View::exits);
    }
    const auto verb = std::string_view(cmd).substr(0, cmd.find_first_of(" \t"));
    const bool looking = verb == "look" || verb == "l";
    std::string_view direction = cmd;
    if (looking) {
        direction = trim(direction.substr(verb.size()));
        if (direction.empty()) {
            return describe(room_.image);
        }
    }
    for (std::size_t i = 0; i < std::size(directions); ++i) {
        if (direction != directions[i].name && direction != directions[i].abbreviation) {
            continue;
        }
        const auto exit = room_exit(room_.image, i);
        if (!traversable(exit)) {
            return {Event::blocked};
        }
        auto destination = room_at(pack_, exit.target);
        if (looking) {
            return describe(destination.image);
        }
        room_ = std::move(destination);
        location_ = exit.target;
        return describe(room_.image, brief_ ? View::brief : View::full);
    }
    return {Event::unknown};
}

} // namespace nextmud
