#include "world.hpp"
#include "archive_bytes.hpp"
#include "import_limits.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace nextmud {
namespace {

using archive::Bytes;
using archive::u16;
using archive::u32;
constexpr auto kinds = std::size(databases) - 1;

[[noreturn]] void fail(const DatabaseLayout& layout, const Record& record, const std::string& reason) {
    throw std::runtime_error(std::string(layout.name) + ": slot at byte " +
                             std::to_string(record.offset) + ": " + reason);
}

std::string fold(Bytes bytes) {
    return fold_ascii({bytes.begin(), std::ranges::find(bytes, 0)});
}

} // namespace

std::string fold_ascii(std::string value) {
    for (auto& c : value) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }
    return value;
}

DefinitionKey definition_key(Kind kind, Bytes image) {
    switch (kind) {
    case Kind::race:
    case Kind::clas:
    case Kind::spell:
        return {kind, u16(image, 0)};
    case Kind::room:
        return {kind, u32(image, 0), u32(image, 4)};
    case Kind::text:
        return {kind, u32(image, 16), u16(image, 0)};
    case Kind::action:
        return {kind, 0, 0, fold(archive::slice(image, 0, 30))};
    default:
        return {kind, u32(image, 0)};
    }
}

namespace {

// Keep the NT offsets for reference checks, but discard non-content tails only
// after comparing the full raw image. The Btrieve reader checked each terminator.
void clear_tails(const DatabaseLayout& layout, Record& record) {
    for (const auto& field : layout.strings) {
        for (std::size_t i = 0; i < field.count; ++i) {
            auto value = std::span(record.image).subspan(field.offset + i * field.width, field.width);
            std::fill(std::ranges::find(value, 0), value.end(), 0);
        }
    }
}

std::vector<Record> take_records(SourceFiles& files, const DatabaseLayout& layout) {
    auto input = files.extract(layout.name);
    if (input.empty()) {
        throw std::runtime_error(std::string(layout.name) + ": missing database");
    }
    auto records = read_records(layout.name, input.mapped());
    if (records.empty()) {
        throw std::runtime_error(std::string(layout.name) + ": empty database");
    }
    return records;
}

void resolve_definitions(SourceFiles& files, World& world) {
    const auto updates = take_records(files, databases[kinds]);
    // N distinct sequences in [1, N] fill every position. Never size from a sequence value.
    std::vector<const Record*> order(updates.size());
    for (const auto& update : updates) {
        const auto seq = u32(update.image, 0);
        if (seq == 0 || seq > order.size() || order[seq - 1]) {
            fail(databases[kinds], update, "duplicate or out-of-range update sequence");
        }
        order[seq - 1] = &update;
    }
    std::map<DefinitionKey, Record> pending;
    for (std::size_t i = 0; i < kinds; ++i) {
        const auto kind = static_cast<Kind>(i + 1);
        for (auto& record : take_records(files, databases[i])) {
            const auto key = definition_key(kind, record.image);
            if (!pending.try_emplace(key, std::move(record)).second) {
                fail(databases[i], record, "duplicate definition key");
            }
            // One update per definition must fit in a single bounded update file.
            if (pending.size() > max_file_size / databases[kinds].stride) {
                fail(databases[i], record, "too many definitions for the update file");
            }
        }
    }
    for (const auto* update : order) {
        const Bytes image = update->image;
        const auto type = image[4];
        if (type == 0 || type > kinds) {
            fail(databases[kinds], *update, "unknown update type");
        }
        if (image[5] || image[6] || image[7]) {
            fail(databases[kinds], *update, "nonzero reserved update bytes");
        }
        const auto payload = image.subspan(8);
        const auto key = definition_key(static_cast<Kind>(type), payload);
        auto target = pending.extract(key);
        if (target.empty()) {
            fail(databases[kinds], *update, world.definitions.contains(key) ?
                 "repeated target" : "unmatched update key");
        }
        const Bytes source = target.mapped().image;
        const auto length = std::min(source.size(), payload.size());
        if (!std::ranges::equal(source.first(length), payload.first(length)) ||
            std::ranges::any_of(payload.subspan(length), [](auto byte) { return byte != 0; })) {
            fail(databases[kinds], *update, "update image mismatch");
        }
        // A matching update never replaces the full text with its shorter prefix.
        if (key.kind == Kind::text) {
            const auto body = payload.subspan(databases[type - 1].fixed);
            if (std::ranges::find(body, 0) == body.end()) {
                ++world.short_texts;
            }
        }
        clear_tails(databases[type - 1], target.mapped());
        world.definitions.insert(std::move(target));
        ++world.updates;
    }
    if (!pending.empty()) {
        const auto& [key, record] = *pending.begin();
        fail(databases[static_cast<unsigned>(key.kind) - 1], record, "missing update");
    }
}

SourceFiles messages(const SourceFiles& files, const std::string& name) {
    const auto input = files.find(name);
    if (input == files.end()) {
        throw std::runtime_error(name + ": missing message file");
    }
    const Bytes bytes = input->second;
    SourceFiles result;
    std::size_t pos = 0;
    while (pos < bytes.size()) {
        const auto start = pos;
        while (pos < bytes.size() && ((bytes[pos] >= 'A' && bytes[pos] <= 'Z') ||
                                      (bytes[pos] >= '0' && bytes[pos] <= '9'))) {
            ++pos;
        }
        const auto length = pos - start;
        if (length >= 5 && length <= 8 && bytes.size() - pos >= 2 &&
            bytes[pos] == ' ' && bytes[pos + 1] == '{') {
            const auto error = [&](const char* reason) {
                return std::runtime_error(name + ": byte " + std::to_string(start) + ": " + reason);
            };
            // Tiny or empty bodies must not turn a bounded file into millions of map nodes.
            if (result.size() >= 65'536) {
                throw error("message count limit exceeded");
            }
            const auto id = fold(bytes.subspan(start, length));
            pos += 2;
            const auto body = pos;
            unsigned depth = 1;
            while (pos < bytes.size() && depth != 0) {
                if (bytes[pos] == '{') {
                    if (++depth > 2) {
                        throw error("message nesting exceeds two levels");
                    }
                } else if (bytes[pos] == '}') {
                    --depth;
                }
                ++pos;
            }
            if (depth != 0) {
                throw error("unclosed message");
            }
            const auto value = bytes.subspan(body, pos - body - 1);
            if (!result.try_emplace(id, value.begin(), value.end()).second) {
                throw error("duplicate message identifier");
            }
        }
        while (pos < bytes.size()) {
            if (bytes[pos++] == '\n') {
                break;
            }
        }
    }
    if (result.empty()) {
        throw std::runtime_error(name + ": no message bodies");
    }
    return result;
}

} // namespace

void ReferenceChecker::check(const DefinitionKey& key, const Record& record) const {
    const Bytes image = record.image;
    if (key.kind == Kind::text) {
        if (key.second && !contains({Kind::text, key.first, key.second - 1})) {
            throw std::runtime_error("missing text part " + std::to_string(key.second - 1) +
                                     " for " + std::to_string(key.first));
        }
        const auto target = u32(image, 20);
        if (target && !contains({Kind::text, target})) {
            report.unresolved_links.push_back({key.first, key.second, target});
        }
        return;
    }
    if (key.kind != Kind::room) {
        return;
    }
    const auto filename = fold(image.subspan(811, 13));
    if (!filename.empty() && !has_map(filename)) {
        ++report.missing_maps;
    }
    for (std::size_t i = 0; i < 10; ++i) {
        const auto destination = u32(image, 0x338 + 4 * i);
        if (!destination) {
            continue;
        }
        const auto type = u16(image, 0x360 + 2 * i);
        const auto map = type == 8 ? u32(image, 0x374 + 4 * i) : key.first;
        if (!contains({Kind::room, map, destination})) {
            throw std::runtime_error("broken exit " + std::to_string(i) + " to map " +
                                     std::to_string(map) + ", room " + std::to_string(destination));
        }
        ++report.exits;
    }
    struct Reference {
        Kind kind;
        std::size_t offset;
        std::size_t count;
    };
    constexpr Reference fields[]{
        {Kind::shop, 0x440, 1},    {Kind::monster, 0x468, 1}, {Kind::monster, 0x5c8, 1},
        {Kind::item, 0x470, 17},   {Kind::item, 0x4d8, 15},   {Kind::item, 0x5cc, 10},
        {Kind::text, 0x5b4, 1},    {Kind::spell, 0x600, 1},
    };
    for (const auto& field : fields) {
        for (std::size_t i = 0; i < field.count; ++i) {
            const auto offset = field.offset + 4 * i;
            const auto id = u32(image, offset);
            if (id && !contains({field.kind, id})) {
                throw std::runtime_error("unresolved reference at field " + std::to_string(offset) +
                                         " to ID " + std::to_string(id));
            }
        }
    }
}

World read_world(SourceFiles files) {
    World world;
    resolve_definitions(files, world);
    world.help = messages(files, "WCCMMHLP.MSG");
    world.ui = messages(files, "WCCTEXT.MSG");
    auto map = files.extract("WCCMAP01.ANS");
    if (map.empty()) {
        throw std::runtime_error("WCCMAP01.ANS: missing map");
    }
    world.maps.insert(std::move(map));
    for (const std::string type : description_types) {
        const auto prefix = "WCC" + type + ".ZIP/";
        auto entry = files.lower_bound(prefix);
        if (entry == files.end() || !entry->first.starts_with(prefix)) {
            throw std::runtime_error(prefix + ": missing descriptions");
        }
        while (entry != files.end() && entry->first.starts_with(prefix)) {
            const auto name = entry->first.substr(prefix.size());
            if (name.find('/') != name.npos || !name.ends_with('.' + type) ||
                !world.descriptions.try_emplace(name, std::move(entry->second)).second) {
                throw std::runtime_error(prefix + ": invalid description key");
            }
            ++entry;
        }
    }
    const ReferenceChecker checker{world.references,
        [&](const auto& key) { return world.definitions.contains(key); },
        [&](const auto& name) { return world.maps.contains(name); }};
    for (const auto& [key, record] : world.definitions) {
        try {
            checker.check(key, record);
        } catch (const std::runtime_error& error) {
            fail(databases[static_cast<unsigned>(key.kind) - 1], record, error.what());
        }
    }
    return world;
}

} // namespace nextmud
