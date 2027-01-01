#include "pack.hpp"
#include "archive_bytes.hpp"
#include "import_limits.hpp"

#include <openssl/evp.h>
#include <zlib.h>

#include <array>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace nextmud {
namespace {

using archive::Bytes;
using archive::u32;
using Buffer = std::vector<std::uint8_t>;
constexpr std::string_view magic = "NMUDPACK";
constexpr std::size_t header = 64, entry = 32;

struct Section {
    std::string_view id;
    std::optional<Kind> kind;
    SourceFiles World::*resources = nullptr;
};
constexpr Section sections[]{
    {"ACTN", Kind::action}, {"ANSI", {}, &World::maps}, {"CLAS", Kind::clas},
    {"DESC", {}, &World::descriptions}, {"HELP", {}, &World::help}, {"ITEM", Kind::item},
    {"MESG", Kind::message}, {"MONS", Kind::monster}, {"RACE", Kind::race},
    {"ROOM", Kind::room}, {"SHOP", Kind::shop}, {"SPEL", Kind::spell},
    {"TEXT", Kind::text}, {"UITX", {}, &World::ui},
};
constexpr auto data_start = header + entry * std::size(sections);

std::uint64_t u64(Bytes bytes, std::size_t offset) {
    return u32(bytes, offset) | (std::uint64_t{u32(bytes, offset + 4)} << 32u);
}

template<unsigned width = 4>
void put(Buffer& out, std::size_t at, std::uint64_t value) {
    static_assert(width == 4 || width == 8);
    for (unsigned i = 0; i < width; ++i) {
        out.at(at + i) = static_cast<std::uint8_t>(value >> (8 * i));
    }
}

void append(Buffer& out, Bytes value) {
    out.insert(out.end(), value.begin(), value.end());
}

void string_field(Buffer& out, Bytes value) {
    const auto pos = out.size();
    out.resize(pos + 4);
    put(out, pos, value.size());
    append(out, value);
}

std::uint32_t checksum(Bytes bytes) {
    return static_cast<std::uint32_t>(crc32_z(0, bytes.data(), bytes.size()));
}

class Identity {
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx{EVP_MD_CTX_new(), EVP_MD_CTX_free};
public:
    Identity() {
        if (!ctx || EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr) != 1) {
            throw std::runtime_error("cannot initialize pack SHA-256");
        }
    }
    void add(Bytes bytes) {
        if (EVP_DigestUpdate(ctx.get(), bytes.data(), bytes.size()) != 1) {
            throw std::runtime_error("cannot update pack SHA-256");
        }
    }
    void record(Bytes bytes) {
        std::array<std::uint8_t, 8> length{};
        for (unsigned i = 0; i < 8; ++i) {
            length[i] = static_cast<std::uint8_t>(bytes.size() >> (8 * i));
        }
        add(length);
        add(bytes);
    }
    auto finish() {
        std::array<std::uint8_t, 32> digest{};
        if (EVP_DigestFinal_ex(ctx.get(), digest.data(), nullptr) != 1) {
            throw std::runtime_error("cannot finish pack SHA-256");
        }
        return digest;
    }
};

const DatabaseLayout& layout(Kind kind) {
    const auto index = static_cast<unsigned>(kind) - 1u;
    if (index >= std::size(databases) - 1) {
        throw std::invalid_argument("unknown definition kind");
    }
    return databases[index];
}

std::size_t image_size(Kind kind) {
    return kind == Kind::text ? 2024 : layout(kind).fixed;
}

// Both directions visit the same NT spans. Only TEXT reorders the fixed prefix.
void fields(Kind kind, auto raw, auto string) {
    std::size_t pos = 0;
    if (kind == Kind::text) {
        raw(16, 4);
        raw(0, 16);
        pos = 20;
    }
    for (const auto& field : layout(kind).strings) {
        for (std::size_t i = 0; i < field.count; ++i) {
            const auto offset = field.offset + i * field.width;
            raw(pos, offset - pos);
            string(offset, field);
            pos = offset + field.width;
        }
    }
    raw(pos, image_size(kind) - pos);
}

void encode_definition(Buffer& out, Kind kind, Bytes image) {
    if (image.size() != image_size(kind)) {
        throw std::runtime_error("wrong definition size");
    }
    fields(kind, [&](std::size_t pos, std::size_t size) { append(out, image.subspan(pos, size)); },
           [&](std::size_t pos, const StringField& field) {
               const auto value = image.subspan(pos, field.width);
               const auto end = std::ranges::find(value, 0);
               if (end == value.end()) {
                   throw std::runtime_error("unterminated definition field");
               }
               string_field(out, Bytes(value.begin(), end));
           });
}

Bytes take(Bytes& bytes, std::size_t size) {
    const auto value = archive::slice(bytes, 0, size);
    bytes = bytes.subspan(size);
    return value;
}

Bytes read_string(Bytes& bytes) {
    const auto size = u32(take(bytes, 4), 0);
    return take(bytes, size);
}

std::string_view resource_key(Bytes bytes) {
    const auto key = read_string(bytes);
    return {reinterpret_cast<const char*>(key.data()), key.size()};
}

void check_resource(const Section& section, Bytes row) {
    const auto name = resource_key(row);
    read_string(row);
    const auto value = read_string(row);
    if (!row.empty() || value.size() > max_file_size) {
        throw std::runtime_error("invalid resource size");
    }
    if (section.id == "HELP" || section.id == "UITX") {
        constexpr std::string_view allowed = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
        if (name.size() < 5 || name.size() > 8 || name.find_first_not_of(allowed) != name.npos) {
            throw std::runtime_error("invalid message key");
        }
        return;
    }
    const auto dot = name.rfind('.');
    if (archive::component(name) != name || dot == name.npos) {
        throw std::runtime_error("invalid resource name");
    }
    const auto type = name.substr(dot + 1);
    if (section.id == "ANSI" ? type != "ANS" :
        std::ranges::find(description_types, type) == std::end(description_types)) {
        throw std::runtime_error("invalid resource name");
    }
}

DefinitionKey packed_key(Kind kind, Bytes bytes) {
    if (kind == Kind::text) {
        return {kind, u32(bytes, 0), archive::u16(bytes, 4)};
    }
    if (kind == Kind::action) {
        const auto name = read_string(bytes);
        return {kind, 0, 0, fold_ascii({name.begin(), name.end()})};
    }
    return definition_key(kind, bytes);
}

Record decode_definition(Kind kind, Bytes bytes, std::size_t offset) {
    Record result{offset, Buffer(image_size(kind))};
    fields(kind, [&](std::size_t pos, std::size_t size) {
               std::ranges::copy(take(bytes, size), result.image.data() + pos);
           }, [&](std::size_t pos, const StringField& field) {
               const auto value = read_string(bytes);
               if (value.size() >= field.width || std::ranges::find(value, 0) != value.end() ||
                   (field.must_be_empty && !value.empty())) {
                   throw std::runtime_error("invalid packed character field at " + std::to_string(pos));
               }
               std::ranges::copy(value, result.image.data() + pos);
           });
    if (!bytes.empty()) {
        throw std::runtime_error("trailing definition bytes");
    }
    return result;
}

std::size_t directory_offset(const Section* section) {
    if (section == std::end(sections)) {
        throw std::invalid_argument("unknown pack section");
    }
    return header + entry * static_cast<std::size_t>(section - sections);
}

struct Index {
    Bytes data;
    std::size_t count;

    Bytes row(std::size_t i) const {
        const auto begin = u64(data, i * 8);
        return data.subspan(begin, u64(data, (i + 1) * 8) - begin);
    }

    Bytes find(const auto& key, auto project) const {
        std::size_t lo = 0, hi = count;
        while (lo < hi) {
            const auto mid = lo + (hi - lo) / 2;
            const auto bytes = row(mid);
            const auto order = project(bytes) <=> key;
            if (order == 0) {
                return bytes;
            }
            if (order < 0) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        return {};
    }
};

Index index_of(Bytes file, const Section* section) {
    const auto dir = directory_offset(section);
    return {file.subspan(u64(file, dir + 8), u64(file, dir + 16)), u32(file, dir + 4)};
}

Bytes lookup(Bytes file, const DefinitionKey& key) {
    const auto section = std::ranges::find(sections, key.kind, &Section::kind);
    if (section == std::end(sections) || section->resources) {
        throw std::invalid_argument("unknown definition kind");
    }
    return index_of(file, section).find(key, [&](Bytes data) { return packed_key(key.kind, data); });
}

void validate_references(Bytes file, ReferenceReport& report) {
    const auto maps = index_of(file, std::ranges::find(sections, "ANSI", &Section::id));
    const ReferenceChecker checker{report,
        [&](const auto& key) { return !lookup(file, key).empty(); },
        [&](const auto& name) { return !maps.find(name, resource_key).empty(); }};
    for (auto kind : {Kind::room, Kind::text}) {
        const auto section = std::ranges::find(sections, kind, &Section::kind);
        const auto index = index_of(file, section);
        for (std::size_t i = 0; i < index.count; ++i) {
            const auto row = index.row(i);
            try {
                checker.check(packed_key(kind, row), decode_definition(kind, row,
                              static_cast<std::size_t>(row.data() - file.data())));
            } catch (const std::runtime_error& error) {
                throw std::runtime_error(std::string(section->id) + ": record " + std::to_string(i) +
                                         ": " + error.what());
            }
        }
    }
}

} // namespace

Buffer encode_pack(const World& world) {
    Buffer out(data_start);
    std::ranges::copy(magic, out.begin());
    put(out, 8, 1);
    put(out, 12, std::size(sections));
    Identity identity;
    std::size_t dir = header;
    for (const auto& section : sections) {
        auto first = world.definitions.end();
        auto last = first;
        std::size_t count = 0;
        const auto kind = section.kind;
        if (kind) {
            first = world.definitions.lower_bound({*kind});
            last = first;
            while (last != world.definitions.end() && last->first.kind == kind) {
                ++last;
                ++count;
            }
        } else {
            count = (world.*section.resources).size();
        }
        const auto start = out.size();
        std::ranges::copy(section.id, out.data() + dir);
        put(out, dir + 4, count);
        identity.add(Bytes(out).subspan(dir, 8));
        out.resize(start + (count + 1) * 8);
        auto index = start;
        auto emit = [&](auto encode) {
            const auto pos = out.size();
            put<8>(out, index, pos - start);
            index += 8;
            encode();
            identity.record(Bytes(out).subspan(pos));
        };
        if (kind) {
            for (auto it = first; it != last; ++it) {
                emit([&, type = *kind] { encode_definition(out, type, it->second.image); });
            }
        } else {
            for (const auto& [key, value] : world.*section.resources) {
                emit([&] {
                    string_field(out, {reinterpret_cast<const std::uint8_t*>(key.data()), key.size()});
                    string_field(out, value);
                });
            }
        }
        put<8>(out, index, out.size() - start);
        put<8>(out, dir + 8, start);
        put<8>(out, dir + 16, out.size() - start);
        put(out, dir + 24, checksum(Bytes(out).subspan(start)));
        dir += entry;
    }
    put<8>(out, 16, out.size());
    put(out, 24, checksum(Bytes(out).subspan(header, data_start - header)));
    std::ranges::copy(identity.finish(), out.data() + 32);
    return out;
}

Pack::Pack(Buffer bytes) : bytes_(std::move(bytes)) {
    const Bytes file = bytes_;
    if (file.size() < data_start || file.size() > max_pack_size ||
        !std::ranges::equal(magic, file.first(8)) || u32(file, 12) != std::size(sections) ||
        u64(file, 16) != file.size() || u32(file, 28) != 0) {
        throw std::runtime_error("invalid pack header or size");
    }
    if (u32(file, 8) != 1) {
        throw std::runtime_error("unsupported pack version");
    }
    if (u32(file, 24) != checksum(file.subspan(header, data_start - header))) {
        throw std::runtime_error("pack directory CRC mismatch");
    }
    std::size_t dir = header;
    std::size_t expected = data_start;
    for (const auto& section : sections) {
        const auto length = u64(file, dir + 16);
        if (!std::ranges::equal(section.id, file.subspan(dir, 4)) || u32(file, dir + 28) != 0 ||
            u64(file, dir + 8) != expected || length > file.size() - expected) {
            throw std::runtime_error("invalid directory entry for " + std::string(section.id));
        }
        expected += length;
        dir += entry;
    }
    if (expected != file.size()) {
        throw std::runtime_error("trailing pack bytes");
    }
    Identity digest;
    dir = header;
    for (const auto& section : sections) {
        digest.add(file.subspan(dir, 8));
        const auto data = file.subspan(u64(file, dir + 8), u64(file, dir + 16));
        if (checksum(data) != u32(file, dir + 24)) {
            throw std::runtime_error(std::string(section.id) + ": section CRC mismatch");
        }
        const std::size_t count = u32(file, dir + 4);
        if (count > 65'536 || data.size() < (count + 1) * 8 ||
            u64(data, 0) != (count + 1) * 8 || u64(data, count * 8) != data.size()) {
            throw std::runtime_error(std::string(section.id) + ": invalid index size or sentinel");
        }
        Bytes previous;
        for (std::size_t i = 0; i < count; ++i) {
            const auto begin = u64(data, i * 8);
            const auto end = u64(data, (i + 1) * 8);
            if (end <= begin || end > data.size()) {
                throw std::runtime_error(std::string(section.id) + ": invalid index at " + std::to_string(i));
            }
            const auto row = data.subspan(begin, end - begin);
            try {
                if (const auto kind = section.kind) {
                    decode_definition(*kind, row, u64(file, dir + 8) + begin);
                    if (i && packed_key(*kind, previous) >= packed_key(*kind, row)) {
                        throw std::runtime_error("key order violation or duplicate");
                    }
                } else {
                    check_resource(section, row);
                    if (i && resource_key(previous) >= resource_key(row)) {
                        throw std::runtime_error("key order violation or duplicate");
                    }
                }
                previous = row;
            } catch (const std::runtime_error& error) {
                throw std::runtime_error(std::string(section.id) + ": record " + std::to_string(i) +
                                         ": " + error.what());
            }
            digest.record(row);
        }
        dir += entry;
    }
    if (!std::ranges::equal(digest.finish(), file.subspan(32, 32))) {
        throw std::runtime_error("pack content identity mismatch");
    }
    // Never follow a reference into an unchecked section or unordered index.
    validate_references(file, references_);
}

std::optional<Record> Pack::find(DefinitionKey key) const {
    key.name = fold_ascii(std::move(key.name));
    const auto row = lookup(bytes_, key);
    if (row.empty()) {
        return std::nullopt;
    }
    return decode_definition(key.kind, row, static_cast<std::size_t>(row.data() - bytes_.data()));
}

Record Pack::character_definition(Kind kind, std::string_view name) const {
    if ((kind != Kind::race && kind != Kind::clas) || name.empty() || name.size() >= 30 ||
        !std::ranges::all_of(name, [](char c) { return c >= ' ' && c <= '~'; })) {
        throw std::invalid_argument("invalid race or class name");
    }
    const auto wanted = fold_ascii(std::string(name));
    const auto index = index_of(bytes_, std::ranges::find(sections, kind, &Section::kind));
    std::optional<Record> match;
    for (std::size_t i = 0; i < index.count; ++i) {
        const auto row = index.row(i);
        auto fields = row.subspan(2); // Both records start with a u16 ID and a packed name.
        const auto value = read_string(fields);
        if (fold_ascii({value.begin(), value.end()}) == wanted) {
            if (match) {
                throw std::runtime_error("ambiguous race or class name");
            }
            match = decode_definition(kind, row, static_cast<std::size_t>(row.data() - bytes_.data()));
        }
    }
    if (!match) {
        throw std::runtime_error(kind == Kind::race ? "unknown race" : "unknown class");
    }
    return std::move(*match);
}

std::optional<Buffer> Pack::resource(std::string_view section, std::string key, std::size_t limit) const {
    const auto it = std::ranges::find(sections, section, &Section::id);
    if (it == std::end(sections) || !it->resources) {
        throw std::invalid_argument("unknown resource section");
    }
    auto row = index_of(bytes_, it).find(fold_ascii(std::move(key)), resource_key);
    if (row.empty()) {
        return std::nullopt;
    }
    read_string(row);
    const auto value = read_string(row);
    if (value.size() > limit) {
        return std::nullopt;
    }
    return Buffer(value.begin(), value.end());
}

RoomId Pack::room_id(std::size_t index) const {
    const auto rooms = index_of(bytes_, std::ranges::find(sections, Kind::room, &Section::kind));
    if (index >= rooms.count) {
        throw std::out_of_range("room index outside pack");
    }
    const auto key = packed_key(Kind::room, rooms.row(index));
    return {key.first, key.second};
}

std::vector<std::string> Pack::help_topics() const {
    const auto index = index_of(bytes_, std::ranges::find(sections, "HELP", &Section::id));
    std::vector<std::string> topics;
    topics.reserve(index.count);
    for (std::size_t i = 0; i < index.count; ++i) {
        topics.emplace_back(resource_key(index.row(i)));
    }
    return topics;
}

std::string Pack::identity() const {
    constexpr std::string_view hex = "0123456789abcdef";
    std::string result;
    for (auto byte : archive::slice(bytes_, 32, 32)) {
        result += hex[byte >> 4u];
        result += hex[byte & 15u];
    }
    return result;
}

std::size_t Pack::count(std::string_view section) const {
    return index_of(bytes_, std::ranges::find(sections, section, &Section::id)).count;
}

} // namespace nextmud
