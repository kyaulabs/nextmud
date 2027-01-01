#include "pack.hpp"
#include "world_fixture.hpp"
#include "archive_bytes.hpp"

#include <zlib.h>

#include <iostream>
#include <stdexcept>

namespace {

using nextmud::Kind;
using nextmud::read_world;
using test_data::Bytes;

nextmud::World example() {
    nextmud::World world;
    auto& image = world.definitions[{Kind::text, 7}].image;
    image.resize(2024);
    image[16] = 7;
    image[24] = 'X';
    image[25] = 'Y';
    return world;
}

void fixed_fields() {
    auto world = read_world(test_data::world_files());
    auto& race = world.definitions.at({Kind::race, 0x8001}).image;
    race[4] = 0xfe; // After the name terminator.
    race[91] = 33;
    race[92] = 0x80;
    race[125] = 99;
    const auto bytes = encode_pack(world);
    using nextmud::archive::u32;
    const auto start = u32(bytes, 64 + 8 * 32 + 8);
    const auto at = start + 16;
    if (u32(bytes, start + 8) != 116 || nextmud::archive::u16(bytes, at) != 0x8001 ||
        u32(bytes, at + 2) != 1 || bytes.at(at + 6) != 'A' || bytes.at(at + 66) != 33 ||
        u32(bytes, at + 67) != 1 || bytes.at(at + 71) != 0x80 || bytes.at(at + 99) != 99) {
        throw std::runtime_error("expected packed race strings between opaque spans");
    }
    race[4] = 7;
    if (bytes != encode_pack(world)) {
        throw std::runtime_error("unexpected non-content bytes in pack");
    }
}

void resources() {
    auto world = read_world(test_data::world_files());
    world.help["ABCD1"] = {0xff, 0, 13};
    const auto bytes = encode_pack(world);
    using nextmud::archive::u32;
    const auto start = u32(bytes, 64 + 4 * 32 + 8);
    const Bytes expected{5, 0, 0, 0, 'A', 'B', 'C', 'D', '1', 3, 0, 0, 0, 0xff, 0, 13};
    if (u32(bytes, start) != 16 || u32(bytes, start + 8) != 32 ||
        !std::ranges::equal(expected, std::span(bytes).subspan(start + 16, 16))) {
        throw std::runtime_error("expected two length-prefixed byte strings in HELP");
    }
}

void rejects(Bytes bytes, std::string_view reason) {
    try {
        const nextmud::Pack pack(std::move(bytes));
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()).find(reason) != std::string_view::npos) {
            return;
        }
        throw;
    }
    throw std::runtime_error("expected rejection: " + std::string(reason));
}

void invalid_header() {
    const auto bytes = encode_pack(example());
    for (auto offset : {0, 8, 12, 16, 23, 28}) {
        auto bad = bytes;
        ++bad.at(offset);
        rejects(std::move(bad), offset == 8 ? "version" : "header");
    }
    for (auto size : {0, 31, 63, 511, 661, 663}) {
        auto bad = bytes;
        bad.resize(size);
        rejects(std::move(bad), "header");
    }
}

void directory_crc(Bytes& bytes) {
    test_data::put32(bytes, 24, static_cast<std::uint32_t>(crc32(0, bytes.data() + 64, 448)));
}

void invalid_directory() {
    const auto bytes = encode_pack(example());
    auto corrupt = bytes;
    corrupt[84] ^= 1u;
    rejects(std::move(corrupt), "directory CRC");
    for (auto offset : {64, 72, 79, 80, 87, 92, 456}) {
        auto bad = bytes;
        ++bad.at(offset);
        directory_crc(bad);
        rejects(std::move(bad), "directory entry");
    }
    auto extra = bytes;
    extra.push_back(0);
    test_data::put32(extra, 16, 663);
    rejects(std::move(extra), "trailing");
    auto damaged = bytes;
    damaged[652] ^= 1u;
    rejects(std::move(damaged), "TEXT: section CRC");
}

void text_crc(Bytes& bytes) {
    test_data::put32(bytes, 472, static_cast<std::uint32_t>(crc32(0, bytes.data() + 608, 46)));
    directory_crc(bytes);
}

void invalid_index() {
    const auto bytes = encode_pack(example());
    auto oversized = bytes;
    test_data::put32(oversized, 452, 0xffffffff);
    directory_crc(oversized);
    rejects(std::move(oversized), "TEXT: invalid index");
    for (auto offset : {608, 615, 616, 623}) {
        auto bad = bytes;
        ++bad.at(offset);
        text_crc(bad);
        rejects(std::move(bad), "TEXT: invalid index");
    }
    auto two = example();
    two.definitions[{Kind::text, 8}] = two.definitions.at({Kind::text, 7});
    two.definitions.at({Kind::text, 8}).image[16] = 8;
    auto equal = encode_pack(two);
    test_data::put32(equal, 616, 24);
    test_data::put32(equal, 472, static_cast<std::uint32_t>(crc32(0, equal.data() + 608, 84)));
    directory_crc(equal);
    rejects(std::move(equal), "TEXT: invalid index");
}

void altered_identity() {
    auto bytes = encode_pack(example());
    bytes[63] ^= 0x80u;
    rejects(bytes, "identity");
    bytes[63] ^= 0x80u;
    bytes[653] = 'Z';
    text_crc(bytes);
    rejects(std::move(bytes), "identity");
}

void invalid_record() {
    auto bytes = encode_pack(example());
    bytes[652] = 0;
    text_crc(bytes);
    rejects(bytes, "TEXT: record 0: invalid packed character field");
    bytes[652] = 'X';
    bytes[648] = 1;
    text_crc(bytes);
    rejects(bytes, "TEXT: record 0: trailing definition");
    test_data::put32(bytes, 648, 0xffffffff);
    text_crc(bytes);
    rejects(bytes, "TEXT: record 0:");
    auto world = read_world(test_data::world_files());
    world.definitions.at({Kind::room, 0x80000001, 42}).image[1092] = 'A';
    rejects(encode_pack(world), "ROOM: record 0: invalid packed character field");
}

void broken_references() {
    auto world = read_world(test_data::world_files());
    auto& room = world.definitions.at({Kind::room, 0x80000001, 42}).image;
    const auto original = encode_pack(world);
    test_data::put32(room, 0x338, 42);
    const auto changed = encode_pack(world);
    if (original == changed || nextmud::Pack(original).identity() == nextmud::Pack(changed).identity()) {
        throw std::runtime_error("changed exit must change pack and identity");
    }
    test_data::put16(room, 0x360, 8);
    test_data::put32(room, 0x374, 7);
    rejects(encode_pack(world), "ROOM: record 0: broken exit");
    test_data::put16(room, 0x360, 0);
    test_data::put32(room, 0x440, 8);
    rejects(encode_pack(world), "ROOM: record 0: unresolved reference");
    auto text = example();
    text.definitions.begin()->second.image[0] = 2;
    rejects(encode_pack(text), "TEXT: record 0: missing text part");
}

void key_order() {
    for (auto id : {7, 6}) {
        auto world = example();
        auto& second = world.definitions[{Kind::text, 8}] = world.definitions.at({Kind::text, 7});
        test_data::put32(second.image, 16, id);
        rejects(encode_pack(world), "TEXT: record 1: key order");
    }
    auto world = read_world(test_data::world_files());
    auto& duplicate = world.definitions[{Kind::action, 0, 0, "Z"}] =
        world.definitions.at({Kind::action, 0, 0, "GO"});
    duplicate.image[0] = 'G';
    rejects(encode_pack(world), "ACTN: record 1: key order");
}

void resource_keys() {
    auto world = example();
    for (const auto* key : {"short", "ABC", "HELLO-W", "aBCDE", "A12345678"}) {
        world.help = {{key, {}}};
        rejects(encode_pack(world), "HELP: record 0");
    }
    world.help.clear();
    world.maps = {{"../MAP.ANS", {}}};
    rejects(encode_pack(world), "ANSI: record 0");
    world.maps.clear();
    world.descriptions = {{"BAD.ZIP", {}}};
    rejects(encode_pack(world), "DESC: record 0");
}

void resource_lookup() {
    auto world = read_world(test_data::world_files());
    world.help["ABCD10"] = {};
    const nextmud::Pack pack(encode_pack(world));
    if (pack.resource("HELP", "abcd1") != world.help.at("ABCD1") ||
        pack.resource("HELP", "ABCD10") != Bytes{} || pack.resource("HELP", "ABCD") ||
        pack.resource("UITX", "ABCD1") != world.ui.at("ABCD1") ||
        pack.resource("ANSI", "wccmap01.ans") != world.maps.at("WCCMAP01.ANS") ||
        pack.resource("DESC", "test.sto") != world.descriptions.at("TEST.STO")) {
        throw std::runtime_error("resource lookup changed keys, tables or byte values");
    }
}

void lookup() {
    auto world = read_world(test_data::world_files());
    auto& text = world.definitions.at({Kind::text, 0}).image;
    text[15] = 255;
    text[20] = 41;
    text[2022] = 1; // After the body terminator.
    const auto room = world.definitions.at({Kind::room, 0x80000001, 42});
    for (auto map : {0xffffffffu, 256u, 1u}) {
        auto& other = world.definitions[{Kind::room, map, 42}] = room;
        test_data::put32(other.image, 0, map);
        other.image[314 + 71 * 6] = 0x80;
    }
    const nextmud::Pack pack(encode_pack(world));
    text[2022] = 0;
    for (const auto& [key, record] : world.definitions) {
        const auto found = pack.find(key);
        if (!found || found->image != record.image) {
            throw std::runtime_error("indexed definition differs after packing");
        }
    }
    const auto& links = pack.references().unresolved_links;
    if (links.size() != 1 || links[0].target != 41 || links[0].number != 0) {
        throw std::runtime_error("expected text-link warning from packed bytes");
    }
    if (!pack.find({Kind::action, 0, 0, "go"}) || pack.find({Kind::room, 2, 42}) ||
        pack.find({Kind::room, 256, 43}) || pack.find({Kind::text, 0, 1})) {
        throw std::runtime_error("expected exact folded or composite lookup");
    }
}

void reads_index() {
    const nextmud::Pack pack(encode_pack(example()));
    if (pack.count("TEXT") != 1 || pack.count("ROOM") != 0 ||
        pack.identity() != "2d3c33fe48ea4f5536425696499df88268b96c97ffcd27f91136cae773d83541") {
        throw std::runtime_error("expected v1 pack counts and content identity");
    }
}

void framing() {
    const auto bytes = encode_pack(example());
    constexpr std::uint8_t digest[]{
        0x2d,0x3c,0x33,0xfe,0x48,0xea,0x4f,0x55,0x36,0x42,0x56,0x96,0x49,0x9d,0xf8,0x82,
        0x68,0xb9,0x6c,0x97,0xff,0xcd,0x27,0xf9,0x11,0x36,0xca,0xe7,0x73,0xd8,0x35,0x41};
    using nextmud::archive::u32;
    if (bytes.size() != 662 || u32(bytes, 24) != 0xbe62ef9f || u32(bytes, 472) != 0x96b88423 ||
        !std::ranges::equal(digest, std::span(bytes).subspan(32, 32)) ||
        u32(bytes, 608) != 16 || u32(bytes, 616) != 46) {
        throw std::runtime_error("pack differs from the v1 framing vector");
    }
}

} // namespace

int main() {
    try {
        framing();
        fixed_fields();
        resources();
        reads_index();
        invalid_header();
        invalid_directory();
        invalid_index();
        altered_identity();
        lookup();
        invalid_record();
        resource_lookup();
        resource_keys();
        key_order();
        broken_references();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
