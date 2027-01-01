#include "explore.hpp"
#include "archive_bytes.hpp"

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

Reply describe(archive::Bytes room, bool exits_only = false) {
    Reply reply{exits_only ? Event::exits : Event::room};
    for (std::size_t i = 0; i < std::size(directions); ++i) {
        if (traversable(room_exit(room, i))) {
            reply.exits.push_back(directions[i].name);
        }
    }
    if (exits_only) {
        return reply;
    }
    reply.name = text(room.subspan(261, 53));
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
    if (cmd == "quit") {
        return {Event::quit};
    }
    if (cmd == "look" || cmd == "l") {
        return describe(room_.image);
    }
    if (cmd == "help") {
        return {Event::help, {}, pack_.help_topics()};
    }
    if (cmd == "map" || cmd.starts_with("help ") || cmd.starts_with("help\t")) {
        const auto key = cmd == "map" ? text(archive::Bytes(room_.image).subspan(811, 13)) :
                         std::string(trim(std::string_view(cmd).substr(5)));
        if (auto value = pack_.resource(cmd == "map" ? "ANSI" : "HELP", key, 65'536)) {
            Reply reply{Event::resource};
            reply.body = std::move(*value);
            return reply;
        }
        return {Event::unavailable};
    }
    if (cmd == "exits") {
        return describe(room_.image, true);
    }
    for (std::size_t i = 0; i < std::size(directions); ++i) {
        if (cmd != directions[i].name && cmd != directions[i].abbreviation) {
            continue;
        }
        const auto exit = room_exit(room_.image, i);
        if (!traversable(exit)) {
            return {Event::blocked};
        }
        room_ = room_at(pack_, exit.target);
        location_ = exit.target;
        return describe(room_.image);
    }
    return {Event::unknown};
}

} // namespace nextmud
