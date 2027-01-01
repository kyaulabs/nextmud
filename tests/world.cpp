#include "world.hpp"
#include "world_fixture.hpp"

#include <iostream>
#include <stdexcept>

namespace {

using nextmud::Kind;
using nextmud::read_world;
using test_data::update_at;
using test_data::world_files;

void rejects(nextmud::SourceFiles files, std::string_view reason) {
    try {
        static_cast<void>(read_world(std::move(files)));
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()).find(reason) != std::string_view::npos) {
            return;
        }
        throw;
    }
    throw std::runtime_error("expected rejection: " + std::string(reason));
}

void sequences() {
    for (auto number : {0u, 3u, 11u, 0xffffffffu}) {
        auto files = world_files();
        test_data::put32(files.at("WCCUPDA2.DAT"), update_at(2), number);
        rejects(std::move(files), "sequence");
    }
}

void update_headers() {
    auto files = world_files();
    auto& updates = files.at("WCCUPDA2.DAT");
    updates[update_at(10) + 5] = 1;
    for (auto type : {0u, 11u, 255u}) {
        updates[update_at(1) + 4] = static_cast<std::uint8_t>(type);
        // Sequence one appears last on disk but must be processed before sequence ten.
        rejects(files, "unknown update type");
    }
    updates[update_at(1) + 4] = 1;
    rejects(std::move(files), "reserved");
}

void one_update_per_target() {
    auto missing = world_files();
    missing.at("WCCUPDA2.DAT")[update_at(3) + 12] = 41;
    rejects(std::move(missing), "unmatched");

    auto repeated = world_files();
    auto& updates = repeated.at("WCCUPDA2.DAT");
    std::copy_n(updates.data() + update_at(1) + 4, 2016, updates.data() + update_at(2) + 4);
    rejects(std::move(repeated), "repeated target");

    auto omitted = world_files();
    auto& fewer = omitted.at("WCCUPDA2.DAT");
    std::fill_n(fewer.data() + update_at(10), 2020, 0);
    test_data::put16(fewer, 0x1c, 9);
    rejects(std::move(omitted), "WCCACTS2.VIR: slot at byte 16390: missing update");
}

void empty_template() {
    auto files = world_files();
    auto& actions = files.at("WCCACTS2.VIR");
    test_data::put16(actions, 4096 + 0x1c, 0);
    actions[test_data::fixed_slot - 2] = 0;
    auto& updates = files.at("WCCUPDA2.DAT");
    test_data::put16(updates, 0x1c, 9);
    std::fill_n(updates.data() + update_at(10), 2020, 0);
    rejects(std::move(files), "WCCACTS2.VIR: empty database");
}

void folded_collision() {
    auto files = world_files();
    auto& actions = files.at("WCCACTS2.VIR");
    test_data::put16(actions, 4096 + 0x1c, 2);
    constexpr auto second = test_data::fixed_slot + 1012;
    actions[second - 2] = 1;
    actions[second] = 'G';
    actions[second + 1] = 'o';
    actions[second + 3] = 'X';
    rejects(std::move(files), "duplicate definition");
}

void compare_raw_images() {
    for (const auto offset : {4u, 125u, 126u, 2011u}) {
        auto files = world_files();
        files.at("WCCUPDA2.DAT")[update_at(1) + 8 + offset] = 1;
        rejects(std::move(files), "image mismatch");
    }
    auto files = world_files();
    files.at("WCCUPDA2.DAT")[update_at(10) + 8] = 'G';
    rejects(std::move(files), "image mismatch");
}

void short_texts() {
    for (std::size_t length : {1987u, 1988u, 1999u}) {
        auto files = world_files();
        auto& source = files.at("WCCTEXT2.VIR");
        auto& updates = files.at("WCCUPDA2.DAT");
        std::fill_n(source.data() + test_data::body, length, 0x91);
        std::copy_n(source.data() + test_data::body, 1988, updates.data() + update_at(9) + 32);
        const auto world = read_world(files);
        const auto& text = world.definitions.at({Kind::text, 0, 0}).image;
        if (world.short_texts != (length >= 1988 ? 1u : 0u) || text.size() != 2024 ||
            text[24 + length - 1] != 0x91 || text[24 + length] != 0) {
            throw std::runtime_error("incorrect short update handling at the payload boundary");
        }
        updates[update_at(9) + 2019] = 1;
        rejects(std::move(files), "image mismatch");
    }
}

void normalize_after_match() {
    auto files = world_files();
    auto& room = files.at("WCCMP002.VIR");
    auto& updates = files.at("WCCUPDA2.DAT");
    for (const auto pos : {261u, 262u, 264u, 313u, 314u, 1093u, 1122u}) {
        room[test_data::fixed_slot + pos] = updates[update_at(3) + 8 + pos] = ' ';
    }
    const auto world = read_world(std::move(files));
    const auto& image = world.definitions.at({Kind::room, 0x80000001, 42}).image;
    if (image[262] != ' ' || image[264] || image[313] || image[314] != ' ' || image[1093] ||
        image[1122] != ' ') {
        throw std::runtime_error("strip only bytes after NUL in each bounded field");
    }
}

void messages() {
    auto files = world_files();
    const std::string help = "metadata\r\nABC1 {skip}\nABCD1 {h}\r\n01234567 {x\r\ny} suffix";
    files["WCCMMHLP.MSG"] = {help.begin(), help.end()};
    files["WCCMMUD.MSG"] = files.at("WCCMMHLP.MSG");
    const auto world = read_world(std::move(files));
    using test_data::Bytes;
    if (world.help.size() != 2 || world.ui.size() != 1 || world.help.at("ABCD1") != Bytes{'h'} ||
        world.help.at("01234567") != Bytes{'x', '\r', '\n', 'y'} ||
        world.ui.at("ABCD1") != Bytes{'u', '{', 'i', '}', 0x80}) {
        throw std::runtime_error("expected separate balanced message bodies without metadata");
    }
}

void malformed_messages() {
    for (std::string input : {"ABCDE {unclosed", "ABCDE {{{x}}}", "ABCDE {}\nABCDE {}", "metadata"}) {
        auto files = world_files();
        files["WCCTEXT.MSG"] = {input.begin(), input.end()};
        rejects(std::move(files), "WCCTEXT.MSG:");
    }
}

void bounded_messages() {
    auto files = world_files();
    std::string input;
    for (unsigned i = 10000; i <= 75536; ++i) {
        input += std::to_string(i) + " {}\n";
    }
    files["WCCMMHLP.MSG"] = {input.begin(), input.end()};
    rejects(std::move(files), "message count limit");
}

void resources() {
    auto files = world_files();
    files["HSE_FILES.ZIP/TEST.HSE"] = {1};
    files["TEST.HSE"] = {2};
    const auto world = read_world(std::move(files));
    using test_data::Bytes;
    if (world.maps.size() != 1 || world.maps.at("WCCMAP01.ANS") != Bytes{0x1b, 0xff, '\r', '\n'} ||
        world.descriptions.size() != 5 || world.descriptions.at("TEST.HSE") != Bytes{'l', 'a', 's', 't'}) {
        throw std::runtime_error("expected unchanged embedded resources only");
    }
}

void sync_room(nextmud::SourceFiles& files) {
    const auto& rooms = files.at("WCCMP002.VIR");
    auto& updates = files.at("WCCUPDA2.DAT");
    std::copy_n(rooms.data() + test_data::fixed_slot, 1544, updates.data() + update_at(3) + 8);
}

void exits() {
    auto files = world_files();
    auto& rooms = files.at("WCCMP002.VIR");
    constexpr auto first = test_data::fixed_slot;
    constexpr auto second = first + 1546;
    test_data::put16(rooms, 4096 + 0x1c, 2);
    rooms[second - 2] = 1;
    test_data::put32(rooms, second, 7);
    test_data::put32(rooms, second + 4, 42);
    auto& updates = files.at("WCCUPDA2.DAT");
    constexpr std::size_t extra = 6 * 4096 + 6;
    updates.resize(std::size_t{7} * 4096);
    test_data::put16(updates, 0x1c, 11);
    test_data::put16(updates, 0x28, 7);
    updates[extra - 1] = 0x80;
    test_data::put32(updates, extra, 11);
    updates[extra + 4] = 3;
    std::copy_n(rooms.data() + second, 1544, updates.data() + extra + 8);
    // Two rooms share number 42. Only the last exit changes map.
    test_data::put32(rooms, first + 0x338, 42);
    test_data::put32(rooms, first + 0x374, 999);
    test_data::put32(rooms, first + 0x338 + 36, 42);
    test_data::put16(rooms, first + 0x360 + 18, 8);
    test_data::put32(rooms, first + 0x374 + 36, 7);
    sync_room(files);
    const auto world = read_world(files);
    if (world.references.exits != 2 || !world.definitions.contains({Kind::room, 7, 42})) {
        throw std::runtime_error("expected both local and cross-map exits");
    }
    test_data::put32(rooms, first + 0x374 + 36, 9);
    sync_room(files);
    rejects(std::move(files), "exit 9");
}

void room_references() {
    auto files = world_files();
    auto& rooms = files.at("WCCMP002.VIR");
    constexpr auto slot = test_data::fixed_slot;
    for (auto offset : {0x440u, 0x468u, 0x5c8u, 0x4b0u, 0x510u, 0x5f0u}) {
        test_data::put32(rooms, slot + offset, 0x80000001);
    }
    test_data::put32(rooms, slot + 0x600, 0x8001);
    test_data::put32(rooms, slot + 0x5b4, 7);
    test_data::put32(files.at("WCCTEXT2.VIR"), test_data::text_slot + 16, 7);
    test_data::put32(files.at("WCCUPDA2.DAT"), update_at(9) + 24, 7);
    sync_room(files);
    static_cast<void>(read_world(files));
    for (auto offset : {0x440u, 0x468u, 0x5c8u, 0x4b0u, 0x510u, 0x5f0u, 0x5b4u, 0x600u}) {
        auto bad = files;
        test_data::put32(bad.at("WCCMP002.VIR"), slot + offset, 0x10008001);
        sync_room(bad);
        rejects(std::move(bad), "unresolved reference at field " + std::to_string(offset));
    }
}

void missing_text_part() {
    auto files = world_files();
    test_data::put16(files.at("WCCTEXT2.VIR"), test_data::text_slot, 1);
    test_data::put16(files.at("WCCUPDA2.DAT"), update_at(9) + 8, 1);
    rejects(std::move(files), "missing text part");
}

void text_links() {
    auto files = world_files();
    test_data::put32(files.at("WCCTEXT2.VIR"), test_data::text_slot + 20, 77);
    test_data::put32(files.at("WCCUPDA2.DAT"), update_at(9) + 28, 77);
    const auto world = read_world(files);
    const auto& links = world.references.unresolved_links;
    if (links.size() != 1 || links[0].number != 0 || links[0].part != 0 || links[0].target != 77 ||
        world.definitions.at({Kind::text, 0}).image[20] != 77) {
        throw std::runtime_error("expected warning by source key without removing the text link");
    }
    test_data::put32(files.at("WCCTEXT2.VIR"), test_data::text_slot + 16, 77);
    test_data::put32(files.at("WCCUPDA2.DAT"), update_at(9) + 24, 77);
    if (!read_world(files).references.unresolved_links.empty() ||
        !read_world(world_files()).references.unresolved_links.empty()) {
        throw std::runtime_error("do not follow links or treat zero as a reference");
    }
}

void room_maps() {
    auto files = world_files();
    auto& rooms = files.at("WCCMP002.VIR");
    constexpr auto map = test_data::fixed_slot + 811;
    std::copy_n("wccmap01.ans", 12, rooms.data() + map);
    sync_room(files);
    if (read_world(files).references.missing_maps != 0) {
        throw std::runtime_error("expected ASCII-folded map lookup");
    }
    rooms[map + 7] = '2';
    sync_room(files);
    const auto world = read_world(std::move(files));
    if (world.references.missing_maps != 1 || world.maps.size() != 1 ||
        world.definitions.at({Kind::room, 0x80000001, 42}).image[818] != '2') {
        throw std::runtime_error("preserve and report a missing map without substitution");
    }
}

void resolves_keys() {
    const auto world = read_world(world_files());
    const auto& records = world.definitions;
    if (records.size() != 10 || world.updates != 10 ||
        !records.contains({Kind::room, 0x80000001, 42}) || !records.contains({Kind::text, 0, 0}) ||
        records.at({Kind::action, 0, 0, "GO"}).image.front() != 'g') {
        throw std::runtime_error("expected ten resolved definitions with their original keys");
    }
    for (auto kind : {Kind::race, Kind::clas, Kind::spell}) {
        if (!records.contains({kind, 0x8001})) {
            throw std::runtime_error("expected unsigned 16-bit key");
        }
    }
    for (auto kind : {Kind::shop, Kind::item, Kind::monster, Kind::message}) {
        if (!records.contains({kind, 0x80000001})) {
            throw std::runtime_error("expected unsigned 32-bit key");
        }
    }
}

} // namespace

int main() {
    try {
        resolves_keys();
        sequences();
        update_headers();
        one_update_per_target();
        empty_template();
        folded_collision();
        compare_raw_images();
        short_texts();
        normalize_after_match();
        messages();
        malformed_messages();
        bounded_messages();
        resources();
        exits();
        room_references();
        missing_text_part();
        text_links();
        room_maps();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
