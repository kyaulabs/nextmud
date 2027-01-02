#include "console.hpp"

#include <algorithm>
#include <charconv>
#include <iconv.h>
#include <iomanip>
#include <istream>
#include <ostream>
#include <sstream>
#include <stdexcept>

namespace nextmud {
namespace {

// Linux glibc provides iconv. CP437 maps to at most three UTF-8 bytes per input byte.
std::string utf8(std::string bytes) {
    if (bytes.empty()) {
        return {};
    }
    std::string output(bytes.size() * 3, '\0');
    auto* in = bytes.data();
    auto* out = output.data();
    auto left = bytes.size();
    auto space = output.size();
    const auto conversion = iconv_open("UTF-8", "CP437");
    if (conversion == reinterpret_cast<iconv_t>(-1)) {
        throw std::runtime_error("CP437 conversion unavailable");
    }
    const auto result = iconv(conversion, &in, &left, &out, &space);
    iconv_close(conversion);
    if (result != 0 || left) {
        throw std::runtime_error("cannot convert CP437 to UTF-8");
    }
    output.resize(output.size() - space);
    return output;
}

bool style(std::string_view params) {
    if (params.size() > 24) {
        return false;
    }
    while (!params.empty()) {
        const auto part = params.substr(0, params.find(';'));
        unsigned code{};
        const auto result = std::from_chars(part.data(), part.data() + part.size(), code);
        if (result.ec != std::errc{} || result.ptr != part.data() + part.size() ||
            !(code == 0 || code == 1 || code == 22 || (code >= 30 && code <= 37) ||
              (code >= 40 && code <= 47))) {
            return false;
        }
        if (part.size() == params.size()) {
            return true;
        }
        params.remove_prefix(part.size() + 1);
    }
    return true; // An empty SGR parameter resets attributes.
}

std::string display(std::string_view input, bool color) {
    std::string out;
    bool styled = false;
    for (std::size_t i = 0; i < input.size(); ++i) {
        const auto byte = static_cast<unsigned char>(input[i]);
        if (byte == 27 && i + 1 < input.size()) {
            const auto start = i;
            const auto command = input[++i];
            if (command == '[') {
                const auto params = ++i;
                while (i < input.size() && input[i] >= ' ' && input[i] <= '?') {
                    ++i;
                }
                if (i < input.size() && input[i] == 'm' && color && style(input.substr(params, i - params))) {
                    out += input.substr(start, i - start + 1);
                    styled = true;
                }
            } else if (command == ']') {
                for (++i; i < input.size() && input[i] != '\a'; ++i) {
                    if (input[i] == 27 && i + 1 < input.size() && input[i + 1] == '\\') {
                        ++i;
                        break;
                    }
                }
            }
        } else if (byte == '\r') {
            if (i + 1 < input.size() && input[i + 1] == '\n') {
                ++i;
            }
            out += '\n';
        } else if (byte == '\n' || byte == '\t' || (byte >= 32 && byte != 127)) {
            out += input[i];
        }
    }
    if (styled) {
        out.insert(out.size() - (out.ends_with('\n') ? 1 : 0), "\x1b[0m");
    }
    if (!out.ends_with('\n')) {
        out += '\n';
    }
    return utf8(std::move(out));
}

struct LoadStyle {
    std::string_view name;
    std::string_view color;
};

LoadStyle load_style(std::int64_t percent) {
    if (percent >= 67) {
        return {"Heavy", "\x1b[0;31m"};
    }
    if (percent >= 34) {
        return {"Medium", "\x1b[0;33m"};
    }
    if (percent >= 17) {
        return {"Light", "\x1b[0;32m"};
    }
    return {"None", "\x1b[0;37m"};
}

std::string carried_list(const Reply& reply, bool keys) {
    // Transfers reject conflicting names. Count copies, never charges, in pickup order.
    struct Group { std::string_view name; int count; };
    std::vector<Group> groups;
    for (const auto& item : reply.carried) {
        if (item.key != keys) {
            continue;
        }
        const auto found = std::ranges::find(groups, item.name, &Group::name);
        if (found == groups.end()) {
            groups.push_back({item.name, 1});
        } else {
            ++found->count;
        }
    }
    if (groups.empty()) {
        return keys ? "You have no keys." : "You are carrying Nothing!";
    }
    std::string result = keys ? "You have the following keys:  " : "You are carrying ";
    for (std::size_t i = 0; i < groups.size(); ++i) {
        const auto& group = groups[i];
        if (i) {
            result += ", ";
        }
        if (group.count > 1) {
            result += std::to_string(group.count) + " ";
        }
        result += group.name;
        if (keys && group.count > 1) {
            result += 's';
        }
    }
    if (keys) {
        result += '.';
    }
    // Names are bounded printable ASCII. Keep the last terminal column free.
    constexpr std::size_t width = 79;
    std::size_t start = 0;
    while (result.size() - start > width) {
        const auto space = result.rfind(' ', start + width);
        if (space == std::string::npos || space < start) {
            break;
        }
        result[space] = '\n';
        start = space + 1;
    }
    return result;
}

} // namespace

std::string render(const Reply& reply, bool color) {
    std::string out;
    const auto line = [&](std::string_view foreground, std::string_view text) {
        if (text.ends_with('\n')) {
            text.remove_suffix(1);
        }
        if (color) {
            out += foreground;
        }
        out += text;
        if (color) {
            out += "\x1b[0m";
        }
        out += '\n';
    };
    const auto bash = [&](std::string_view message) {
        out = message;
        if (reply.damage) {
            // The NT injury message says door even when bashing a gate.
            out += "You take " + std::to_string(reply.damage) + " damage for bashing the door!\n";
            if (reply.ends_session()) {
                out += "Session ended at zero health.\n";
            }
        }
        return out;
    };
    constexpr std::string_view room_limit = "You have progressed too far for this room.";
    switch (reply.event) {
    case Event::room:
        if (reply.level_warning) {
            line("\x1b[1;31m", room_limit);
        }
        // Strip pack controls before applying the console's own foregrounds.
        line("\x1b[1;36m", reply.name.empty() ? "(Unnamed room)" : display(reply.name, false));
        for (const auto& description : reply.lines) {
            line("\x1b[0;37m", display(description, false));
        }
        if (!reply.items.empty()) {
            std::string items = "You notice ";
            for (std::size_t i = 0; i < reply.items.size(); ++i) {
                if (i) {
                    items += ", ";
                }
                items += reply.items[i];
            }
            line("\x1b[0;36m", display(items + " here.", false));
        }
        [[fallthrough]];
    case Event::exits: {
        std::string exits = "Obvious exits:";
        if (reply.exits.empty()) {
            exits += " NONE!!!";
        }
        for (std::size_t i = 0; i < reply.exits.size(); ++i) {
            exits += i == 0 ? " " : ", ";
            exits += reply.exits[i];
        }
        line("\x1b[0;32m", exits);
        return out;
    }
    case Event::keys:
    case Event::inventory: {
        if (reply.event == Event::inventory) {
            line("\x1b[0;37m", display(carried_list(reply, false), false));
        }
        line("\x1b[0;37m", display(carried_list(reply, true), false));
        if (reply.event == Event::keys) {
            return out;
        }
        // Character capacity is 1..65535. Never round up across a load boundary.
        const auto percent = reply.capacity > 0 ? 100LL * reply.weight / reply.capacity : 0;
        const auto level = load_style(percent);
        const auto value = color ? "\x1b[0;36m" : "";
        line("\x1b[0;32m", std::string("Wealth: ") + value + "0 copper farthings");
        std::string load = std::string("Encumbrance: ") + value + std::to_string(reply.weight) + "/" +
                           std::to_string(reply.capacity) + " - ";
        if (color) {
            load += level.color;
        }
        load += level.name;
        line("\x1b[0;32m", load + " [" + std::to_string(percent) + "%]");
        return out;
    }
    case Event::door_bashed: return bash("You bashed the door open.\n");
    case Event::gate_bashed: return bash("You bashed the gate open.\n");
    case Event::bash_failed: return bash("Your attempts to bash through fail!\n");
    case Event::bash_open_door: return bash("The door is already open.\n");
    case Event::bash_open_gate: return bash("The gate is already open.\n");
    case Event::health: {
        const auto [current, maximum] = reply.health;
        const auto percent = maximum > 0 ? 100LL * current / maximum : 0;
        std::ostringstream text;
        text << "Health: " << std::setw(5) << current << '/' << std::left << std::setw(5) << maximum
             << " [" << percent << "%]";
        line("\x1b[0;37m", text.str());
        return out;
    }
    case Event::stats:
        for (const auto& entry : reply.lines) {
            out += display(entry, false);
        }
        return out;
    case Event::taken: return display("You took " + reply.name + ".", false);
    case Event::dropped: return display("You dropped " + reply.name + ".", false);
    case Event::full: return "You cannot carry that much.\n";
    case Event::floor_full: return "There is no room here.\n";
    case Event::brief: return "Brief mode enabled.\n";
    case Event::verbose: return "Verbose mode enabled.\n";
    case Event::help:
        out = "Commands: look [direction] (l), exits, map, help [topic], quit.\n"
              "Room views: brief or verbose on arrival. Enter refreshes the short view.\n"
              "Movement: n s e w ne nw se sw u d, or a full direction.\n";
        for (std::size_t i = 0; i < reply.lines.size(); ++i) {
            if (i == 0) {
                out += "Topics:";
            }
            out += i % 8 == 0 ? '\n' : ' ';
            out += reply.lines[i]; // Validated resource IDs.
        }
        return reply.lines.empty() ? out : out + '\n';
    case Event::topics: {
        out = "Available help topics:\n";
        std::size_t column = 0;
        for (std::size_t i = 0; i < reply.lines.size(); ++i) {
            const auto& heading = reply.lines[i]; // Printable ASCII, one column per byte.
            if (column && column + 2 + heading.size() > 78) {
                out += '\n';
                column = 0;
            }
            if (column) {
                out += ' ';
                ++column;
            }
            out += heading;
            out += i + 1 == reply.lines.size() ? '.' : ',';
            column += heading.size() + 1;
        }
        return out + '\n';
    }
    case Event::resource:
        return display(std::string(reply.body.begin(), reply.body.end()), color);
    case Event::search_miss:
    case Event::discovered:
        out = reply.event == Event::discovered ? "You discover an exit " : "You find nothing ";
        if (reply.name == "up" || reply.name == "down") {
            return out + (reply.name == "up" ? "above you.\n" : "below you.\n");
        }
        return display(out + "to the " + reply.name + ".", false);
    case Event::lock_missing_direction:
    case Event::lock_invalid_direction:
        line("\x1b[1;31m", reply.event == Event::lock_missing_direction
                                ? "Syntax: LOCK {Direction}" : "Syntax: LOCK {direction}");
        return out;
    case Event::no_exit:
        if (reply.name == "up" || reply.name == "down") {
            line("\x1b[1;31m", "There are no exits " + reply.name + "wards!");
        } else {
            line("\x1b[1;31m", display("There are no exits to the " + reply.name + "!", false));
        }
        return out;
    case Event::no_lock_benefit: return "There is no benefit to locking in that direction.\n";
    case Event::relocked: return "The door is now locked.\n";
    case Event::close_before_lock: return "You must close the door before you may lock it.\n";
    case Event::gate_relocked: return "The gate is now locked.\n";
    case Event::gate_close_before_lock: return "You must close the gate before you may lock it.\n";
    case Event::locked: return "The door is locked.\n";
    case Event::unlocked: return "You unlock the door.\n";
    case Event::opened: return "You open the door.\n";
    case Event::closed: return "You close the door.\n";
    case Event::pick_failed: return "You fail to pick the lock.\n";
    case Event::gate_already_open: return "The gate was already open.\n";
    case Event::gate_not_open:
        line("\x1b[1;31m", "That gate is not open. Closing it will do nothing!");
        return out;
    case Event::gate_opened: return "The gate is now open.\n";
    case Event::gate_closed: return "The gate is now closed.\n";
    case Event::gate_locked: return "The gate is locked.\n";
    case Event::gate_unlocked: return "You successfully unlocked the gate.\n";
    case Event::gate_pick_failed: return "Your skill fails you this time.\n";
    case Event::blocked_closed_gate:
    case Event::blocked_locked_gate:
        // The NT messages differ only in the capitalization of Closed.
        line("\x1b[1;31m", reply.event == Event::blocked_locked_gate ? "The gate is closed!" : "The gate is Closed!");
        return out;
    case Event::blocked_closed_door:
    case Event::blocked_locked_door:
        line("\x1b[1;31m", reply.event == Event::blocked_locked_door ? "The door is closed!" : "The door is Closed!");
        return out;
    case Event::blocked_key_door:
        line("\x1b[1;31m", "There is a closed door in that direction!");
        return out;
    case Event::blocked_door_view: return "The door is closed in that direction!\n";
    case Event::over_room_limit:
    case Event::low_arena_health:
        line("\x1b[1;31m", reply.event == Event::over_room_limit ? room_limit :
                          "You are not healthy enough to enter that room.");
        line("\x1b[1;31m", "You are not permitted in that room!");
        return out;
    case Event::level_too_low:
        line("\x1b[1;31m", "You have not progressed far enough to go through this exit!");
        return out;
    case Event::level_too_high:
        line("\x1b[1;31m", "You have progressed too far to go through this exit!");
        return out;
    case Event::restricted:
        line("\x1b[1;31m", "You may not go through this exit!");
        return out;
    case Event::blocked:
        line("\x1b[1;31m", "You cannot go that way.");
        return out;
    case Event::unavailable: return "Not available.\n";
    case Event::quit: return "Goodbye.\n";
    case Event::unknown: return "Unknown command. Type help.\n";
    }
    throw std::logic_error("invalid exploration event");
}

void run_console(Explorer& player, std::istream& in, std::ostream& out, bool color) {
    auto reply = player.command("look");
    out << render(reply, color);
    std::string line;
    while (!reply.ends_session() && (out << "> " << std::flush)) {
        line.clear();
        char c{};
        while (in.get(c) && c != '\n') {
            // Allow a trailing CR and retain one overflow byte while draining the line.
            if (line.size() < max_command + 2) {
                line += c;
            }
        }
        if (!in && (line.empty() || !in.eof())) {
            break;
        }
        if (line.ends_with('\r')) {
            line.pop_back();
        }
        if (line.size() > max_command) {
            out << "Command too long.\n";
            continue;
        }
        reply = player.command(line);
        out << render(reply, color);
    }
    if (in.bad() || !out) {
        throw std::runtime_error("console I/O failed");
    }
}

} // namespace nextmud
