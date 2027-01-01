#include "btrieve.hpp"
#include "btrieve_fixture.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using test_data::Bytes;
using test_data::put16;
using test_data::put32;
constexpr std::size_t page = 4096;

Bytes items() {
    auto bytes = test_data::v5(1072);
    bytes.resize(4 * page);
    put16(bytes, 0x28, 3);
    bytes[page + 6 + 1072 + 1000] = 42; // Empty first slot, then a used slot with key zero.
    bytes[2 * page + 6] = 7; // Not a data page.
    bytes[3 * page + 5] = 0x80; // Outside the declared physical page count.
    bytes[3 * page + 6] = 9;
    return bytes;
}

void reads_v5() {
    const auto records = nextmud::read_records("WCCITEM2.VIR", items());
    Bytes expected(1072);
    expected[1000] = 42;
    if (records.size() != 1 || records.front().offset != page + 6 + 1072 ||
        records.front().image != expected) {
        throw std::runtime_error("expected just the occupied item after the hole");
    }
}

void rejects(std::string_view name, const Bytes& bytes, std::string_view reason) {
    try {
        static_cast<void>(nextmud::read_records(name, bytes));
    } catch (const std::runtime_error& error) {
        const std::string_view message(error.what());
        if (message.starts_with(name) && message.find(reason) != message.npos) {
            return;
        }
        throw;
    }
    throw std::runtime_error("expected rejection: " + std::string(reason));
}

void reads_updates() {
    auto bytes = items();
    put16(bytes, 0x16, 2020);
    put16(bytes, 0x18, 2020);
    put16(bytes, 0x1c, 2);
    bytes[page + 6] = 1;
    bytes[page + 6 + 2020] = 2;
    bytes[page + 6 + 4039] = 9;
    const auto records = nextmud::read_records("WCCUPDA2.DAT", bytes);
    if (records.size() != 2 || records[1].image.size() != 2020 ||
        records[1].image.front() != 2 || records[1].image.back() != 9) {
        throw std::runtime_error("incorrect update boundaries");
    }
    rejects("WCCITEM2.VIR", bytes, "control");
}

void reads_active_slots() {
    auto bytes = test_data::v6(page, 126);
    const auto data = 4 * page;
    bytes[data + 8] = 7; // Stale bytes in an unused slot.
    const auto slot = data + 6 + 128;
    put16(bytes, slot, 256);
    bytes[slot + 2] = 42;
    bytes[slot + 7] = 13; // Nonzero tail after NUL, needed for update comparison.
    bytes[5 * page + 6] = 1; // Occupied shadow page.
    const auto records = nextmud::read_records("WCCRACE2.VIR", bytes);
    Bytes expected(126);
    expected[0] = 42;
    expected[5] = 13;
    if (records.size() != 1 || records[0].offset != slot || records[0].image != expected) {
        throw std::runtime_error("expected active logical race record after an unused slot");
    }
    std::swap_ranges(bytes.begin(), bytes.begin() + page, bytes.begin() + page);
    const auto swapped = nextmud::read_records("WCCRACE2.VIR", bytes);
    if (swapped.size() != 1 || swapped.front().image != expected) {
        throw std::runtime_error("swapping the control pages changed the result");
    }
}

void generation_ties() {
    for (auto first : {0u, 2u}) {
        auto bytes = test_data::v6(page, 126);
        put32(bytes, first * page + 4, 42);
        put32(bytes, (first + 1) * page + 4, 42);
        bytes[4 * page + 6] = bytes[5 * page + 6] = 1;
        rejects("WCCRACE2.VIR", bytes, "conflicting");
    }
}

void invalid_mappings() {
    auto bytes = test_data::v6(page, 126);
    bytes[4 * page + 6] = 1;
    for (auto type : {'X', 'V'}) {
        auto wrong = bytes;
        wrong[2 * page + 9] = wrong[4 * page + 1] = static_cast<std::uint8_t>(type);
        rejects("WCCRACE2.VIR", wrong, "mapping");
    }
    for (auto physical : {0u, 2u, 6u, 0x10004u}) {
        auto wrong = bytes;
        test_data::page_id<'D'>(wrong, 2 * page + 8, physical);
        rejects("WCCRACE2.VIR", wrong, "mapping");
    }
    auto duplicate = bytes;
    put16(duplicate, page + 0x28, 3);
    test_data::page_id<'D'>(duplicate, 2 * page + 12, 4);
    rejects("WCCRACE2.VIR", duplicate, "mapping");
    auto wrong_id = bytes;
    put16(wrong_id, 4 * page + 2, 2);
    rejects("WCCRACE2.VIR", wrong_id, "mapping");
    put16(bytes, page + 0x28, 3);
    rejects("WCCRACE2.VIR", bytes, "page count");
}

void independent_tables() {
    constexpr std::size_t size = 1536;
    auto bytes = test_data::v6(size, 756);
    bytes.resize(389 * size);
    put16(bytes, size + 0x28, 384);
    for (auto i : {386u, 387u}) {
        put16(bytes, i * size, 0x5050);
        put16(bytes, i * size + 2, 2);
        put32(bytes, i * size + 4, i);
    }
    // Pair one selects its first copy, pair two its second. 382 entries per table.
    test_data::page_id<'D'>(bytes, 387 * size + 8, 388);
    test_data::page_id<'D'>(bytes, 388 * size, 383);
    bytes[388 * size + 5] = 0x80;
    bytes[388 * size + 6] = 1;
    bytes[388 * size + 8] = 9;
    const auto records = nextmud::read_records("WCCKNMS2.VIR", bytes);
    if (records.size() != 1 || records[0].image.at(0) != 9 || records[0].image.size() != 756) {
        throw std::runtime_error("missing record in second PAT");
    }
    put16(bytes, 387 * size + 2, 1);
    rejects("WCCKNMS2.VIR", bytes, "page pair");
}

constexpr std::size_t text_page = 2048;
constexpr std::size_t variable = 5 * text_page;
constexpr std::size_t pointer = 4 * text_page + 8 + 24;

Bytes text() {
    auto bytes = test_data::v6(text_page, 24, true);
    put16(bytes, text_page + 0x28, 3);
    test_data::page_id<'V'>(bytes, 2 * text_page + 12, 5);
    test_data::page_id<'V'>(bytes, variable, 2);
    bytes[4 * text_page + 6] = 1;
    bytes[4 * text_page + 8 + 16] = 42;
    bytes[pointer + 1] = 2;
    put16(bytes, variable + 10, 3);
    const auto end = bytes.size();
    put16(bytes, end - 2, 0x800c);
    put16(bytes, end - 4, 0xffff); // Deleted fragment between the two live entries.
    put16(bytes, end - 6, 1016);
    put16(bytes, end - 8, 2020);
    bytes[variable + 13] = 2;
    bytes[variable + 15] = 2;
    bytes[variable + 16] = 'A';
    bytes[variable + 1019] = 255;
    bytes[variable + 1020] = 'B';
    bytes[variable + 2019] = 0xfa;
    return bytes;
}

void follows_fragments() {
    const auto records = nextmud::read_records("WCCTEXT2.VIR", text());
    Bytes expected(2024);
    expected[16] = 42;
    expected[24] = 'A';
    expected[1024] = 'B';
    expected.back() = 0xfa;
    if (records.size() != 1 || records[0].image != expected) {
        throw std::runtime_error("incorrect variable record or lost tail bytes");
    }
}

void invalid_fragments() {
    constexpr auto name = "WCCTEXT2.VIR";
    auto bytes = text();
    bytes[variable + 15] = 0;
    rejects(name, bytes, "repeated fragment");
    bytes = text();
    bytes[pointer] = 1;
    rejects(name, bytes, "missing variable page");
    bytes = text();
    bytes[pointer + 3] = 3;
    rejects(name, bytes, "fragment");
    bytes = text();
    put16(bytes, text_page + 0x1c, 2);
    bytes[4 * text_page + 6 + 30] = 1;
    bytes[pointer + 30 + 1] = 2;
    rejects(name, bytes, "repeated fragment");
    for (auto start : {0u, 0xffffu, 1013u, 2047u}) {
        bytes = text();
        put16(bytes, bytes.size() - 2, static_cast<std::uint16_t>(start));
        rejects(name, bytes, "fragment");
    }
    bytes = text();
    put16(bytes, bytes.size() - 8, 2021);
    rejects(name, bytes, "fragment");
    bytes = text();
    bytes[variable + 15] = 255;
    rejects(name, bytes, "text length");
    // Both visited fragments fit, but an unused third entry walks backwards into them.
    bytes = text();
    put16(bytes, variable + 10, 4);
    put16(bytes, bytes.size() - 10, 500);
    rejects(name, bytes, "fragment");
}

void fixed_layouts() {
    struct Case {
        const char* name;
        std::uint16_t fixed;
    };
    for (const auto& entry : {Case{"WCCCLAS2.VIR", 156}, Case{"WCCMP002.VIR", 1544},
                              Case{"WCCSHOP2.VIR", 504}, Case{"WCCSPEL2.VIR", 260},
                              Case{"WCCMSG2.VIR", 256}, Case{"WCCACTS2.VIR", 1010}}) {
        auto bytes = test_data::v6(page, entry.fixed);
        bytes[4 * page + 6] = 1;
        bytes[4 * page + 8] = 7;
        bytes[4 * page + 8 + entry.fixed - 1] = 27;
        const auto records = nextmud::read_records(entry.name, bytes);
        if (records.size() != 1 || records[0].image.size() != entry.fixed ||
            records[0].image.front() != 7 || records[0].image.back() != 27) {
            throw std::runtime_error(std::string(entry.name) + ": incorrect NT image");
        }
    }
}

void bounded_fields() {
    auto room = test_data::v6(page, 1544);
    room[4 * page + 6] = 1;
    const auto line = room.begin() + 4 * page + 8 + 314 + 5L * 71;
    std::fill_n(line, 71, 'x');
    rejects("WCCMP002.VIR", room, "unterminated");
    line[70] = 0;
    if (nextmud::read_records("WCCMP002.VIR", room).size() != 1) {
        throw std::runtime_error("expected terminator in the last field byte to be accepted");
    }
    room[4 * page + 8 + 1092] = 'x';
    rejects("WCCMP002.VIR", room, "nonempty");
    auto item = items();
    std::fill_n(item.begin() + page + 6 + 1072 + 203 + 8L * 61, 61, 'x');
    rejects("WCCITEM2.VIR", item, "unterminated");
    auto body = text();
    std::fill_n(body.begin() + variable + 16, 1000, 'x');
    std::fill_n(body.begin() + variable + 1020, 1000, 'y');
    rejects("WCCTEXT2.VIR", body, "unterminated");
}

void checks_count() {
    for (const auto offset : {0x1au, 0x1cu}) {
        auto bytes = items();
        put16(bytes, offset, 2);
        rejects("WCCITEM2.VIR", bytes, "record count");
    }
    auto extra = items();
    extra[page + 6 + std::size_t{2} * 1072] = 1;
    rejects("WCCITEM2.VIR", extra, "record count");
}

void invalid_control() {
    for (const auto offset : {0u, 7u, 8u, 10u, 0x10u, 0x16u, 0x18u, 0x22u, 0x38u, 0x106u}) {
        auto bytes = items();
        put16(bytes, offset, 0xffff);
        if (offset == 0x10) {
            put32(bytes, offset, 0);
        }
        rejects("WCCITEM2.VIR", bytes, "control");
    }
    auto bytes = items();
    put16(bytes, 0x26, 1);
    rejects("WCCITEM2.VIR", bytes, "page count");
    bytes.pop_back();
    rejects("WCCITEM2.VIR", bytes, "size");
    rejects("WCCITEM2.VIR", {}, "size");
    auto races = test_data::v6(page, 126);
    put16(races, page + 0x16, 123);
    rejects("WCCRACE2.VIR", races, "page 1: invalid control");
}

} // namespace

int main() {
    try {
        reads_v5();
        reads_updates();
        reads_active_slots();
        generation_ties();
        invalid_mappings();
        independent_tables();
        fixed_layouts();
        bounded_fields();
        follows_fragments();
        invalid_fragments();
        checks_count();
        invalid_control();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
