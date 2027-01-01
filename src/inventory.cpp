#include "inventory.hpp"
#include "explore.hpp"

#include <algorithm>
#include <stdexcept>

namespace nextmud {
namespace {

using archive::Bytes;
using archive::u16;
using archive::u32;
constexpr std::size_t floor_slots = 17;

bool ability(Bytes image, std::uint16_t id) {
    for (std::size_t i = 0; i < 20; ++i) {
        if (u16(image, 758 + 2 * i) == id) {
            return true;
        }
    }
    return false;
}

std::string item_name(Bytes image) {
    const auto field = image.subspan(173, 30);
    std::string name(field.begin(), std::ranges::find(field, 0));
    if (name.starts_with(' ') || name.ends_with(' ') ||
        !std::ranges::all_of(name, [](unsigned char c) { return c >= 32 && c <= 126; })) {
        return {};
    }
    return name;
}

} // namespace

Inventory::Items& Inventory::floor(const Pack& pack, Bytes room) {
    const RoomId here{u32(room, 0), u32(room, 4)};
    if (auto it = floors_.find(here); it != floors_.end()) {
        return it->second;
    }
    Items items;
    auto add = [&](std::uint32_t id, std::size_t slot) {
        if (!id || items.size() == floor_slots) {
            return;
        }
        const auto record = pack.find({Kind::item, id});
        if (!record) {
            throw std::runtime_error("missing room item");
        }
        const Bytes image = record->image;
        int charges = -2;
        int extra = 0;
        if (slot < floor_slots) {
            charges = static_cast<std::int16_t>(u16(room, 0x4b4 + 2 * slot));
            extra = static_cast<std::int16_t>(u16(room, 0x574 + 2 * slot));
        } else if (u16(image, 6) || (!u16(image, 926) && !ability(image, 138))) {
            return;
        }
        if (charges == -2) {
            charges = static_cast<std::int16_t>(u16(image, 798));
        }
        const bool portable = u16(image, 926) == 1 && !u16(image, 6) && charges >= -1 && extra >= 0 &&
                              !ability(image, 82) && !ability(image, 83);
        items.push_back({id, item_name(image), u16(image, 754), charges, u16(image, 756) == 7,
                         portable, 1 + std::max(0, extra)});
    };
    for (std::size_t i = 0; i < floor_slots; ++i) {
        add(u32(room, 0x470 + 4 * i), i);
    }
    // A placement is a seed, not another copy of an existing or hidden item.
    for (std::size_t i = 0; i < 10; ++i) {
        const auto id = u32(room, 0x5cc + 4 * i);
        if (!id || std::ranges::find(items, id, &Item::id) != items.end()) {
            continue;
        }
        bool hidden = false;
        for (std::size_t j = 0; j < 15; ++j) {
            hidden |= u32(room, 0x4d8 + 4 * j) == id;
        }
        if (!hidden) {
            add(id, floor_slots);
        }
    }
    return floors_.emplace(here, std::move(items)).first->second;
}

std::vector<std::string> Inventory::visible(const Pack& pack, Bytes room) {
    std::vector<std::string> names;
    for (const auto& item : floor(pack, room)) {
        if (!item.name.empty()) {
            names.push_back(item.copies > 1 ? std::to_string(item.copies) + " " + item.name : item.name);
        }
    }
    return names;
}

Inventory::Items::iterator Inventory::match(Items& items, std::string_view query) {
    if (query.empty()) {
        return items.end();
    }
    const auto wanted = fold_ascii(std::string(query));
    auto match = items.end();
    bool exact = false;
    bool ambiguous = false;
    for (auto it = items.begin(); it != items.end(); ++it) {
        const auto name = fold_ascii(it->name);
        if (!name.starts_with(wanted) || (exact && name != wanted)) {
            continue;
        }
        if (match == items.end() || (!exact && name == wanted)) {
            match = it;
            exact = name == wanted;
            ambiguous = false;
        } else if (it->id != match->id) {
            ambiguous = true;
        }
    }
    return ambiguous ? items.end() : match;
}

bool Inventory::conflicts(const Items& items, const Item& incoming) {
    const auto name = fold_ascii(incoming.name);
    return std::ranges::any_of(items, [&](const Item& item) {
        return item.id != incoming.id && fold_ascii(item.name) == name;
    });
}

int Inventory::weight() const {
    int total = 0;
    for (const auto& item : carried_) {
        total += item.weight;
    }
    return total;
}

Reply Inventory::list(bool keys_only, int capacity) const {
    std::string items;
    std::string keys;
    for (const auto& item : carried_) {
        auto& line = item.key ? keys : items;
        if (!line.empty()) {
            line += ", ";
        }
        line += item.name;
        if (item.charges >= 0) {
            line += " (" + std::to_string(item.charges) + (item.charges == 1 ? " charge)" : " charges)");
        }
    }
    Reply reply{Event::inventory};
    if (!keys_only) {
        reply.lines.push_back(items.empty() ? "Inventory: empty" : "Inventory: " + items);
    }
    reply.lines.push_back(keys.empty() ? "Keys: none" : "Keys: " + keys);
    if (!keys_only) {
        reply.lines.push_back("Weight: " + std::to_string(weight()) + "/" + std::to_string(capacity));
    }
    return reply;
}

Reply Inventory::take(const Pack& pack, Bytes room, std::string_view query, int capacity) {
    auto& items = floor(pack, room);
    const auto found = match(items, query);
    if (found == items.end() || !found->portable || conflicts(carried_, *found)) {
        return {Event::unavailable};
    }
    if (found->weight > capacity - weight() ||
        std::ranges::count(carried_, found->key, &Item::key) >= (found->key ? 50 : 100)) {
        return {Event::full};
    }
    Reply reply{Event::taken, found->name};
    carried_.push_back(*found);
    carried_.back().copies = 1;
    --found->copies;
    if (found->copies == 0) {
        items.erase(found);
    }
    return reply;
}

Reply Inventory::drop(const Pack& pack, Bytes room, std::string_view query) {
    const auto found = match(carried_, query);
    if (found == carried_.end()) {
        return {Event::unavailable};
    }
    auto& items = floor(pack, room);
    if (conflicts(items, *found)) {
        return {Event::unavailable};
    }
    const auto stack = std::ranges::find_if(items, [&](const Item& item) {
        return item.id == found->id && item.charges == -1 && found->charges == -1 &&
               item.portable && item.copies < 32'768;
    });
    Reply reply{Event::dropped, found->name};
    if (stack != items.end()) {
        ++stack->copies;
    } else if (items.size() < floor_slots) {
        items.push_back(*found);
    } else {
        return {Event::floor_full};
    }
    carried_.erase(found);
    return reply;
}

bool Inventory::simple_key(const Pack& pack, std::uint32_t id) {
    const auto record = pack.find({Kind::item, id});
    if (!record) {
        return false;
    }
    const Bytes image = record->image;
    // Reject limited items, special depletion rules and extra use requirements.
    if (u16(image, 756) != 7 || u16(image, 6) || u16(image, 926) != 1 || image[1066] ||
        std::ranges::any_of(image.subspan(804, 122), [](auto byte) { return byte != 0; })) {
        return false;
    }
    for (std::size_t i = 0; i < 20; ++i) {
        const auto code = u16(image, 758 + 2 * i);
        if (code && code != 119) {
            return false;
        }
    }
    return true;
}

bool Inventory::use_key(std::string_view query, std::uint32_t required) {
    const auto named = match(carried_, query);
    if (named == carried_.end() || !named->key || named->id != required) {
        return false;
    }
    const auto usable = std::ranges::find_if(carried_, [required](const Item& item) {
        return item.id == required && item.charges != 0;
    });
    if (usable == carried_.end()) {
        return false;
    }
    if (usable->charges > 0) {
        --usable->charges;
        if (usable->charges == 0) {
            carried_.erase(usable);
        }
    }
    return true;
}

} // namespace nextmud
