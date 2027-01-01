#include "installshield.hpp"
#include "installshield_fixture.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using test_data::Bytes;
using test_data::put16;
using test_data::put32;

// Minimal v5-style control and data pages. Both members have the same size.
constexpr std::size_t page_size = 4096;
constexpr std::size_t database_size = 2 * page_size;
constexpr std::size_t packed_size = 2 + database_size * 9 / 8 + 2;
constexpr std::size_t root = 255;
constexpr std::size_t empty = root + packed_size;
constexpr std::size_t directories = empty + packed_size;
constexpr std::size_t files = directories + 11 + 19;
constexpr std::size_t entry_size = 43 + 12;

Bytes database_image(bool populated) {
    Bytes database(database_size);
    put16(database, 8, page_size);
    put16(database, 0x16, 1072);
    put16(database, 0x18, 1072);
    put16(database, 0x1c, populated ? 1 : 0);
    put16(database, 0x28, 2);
    database[page_size + 5] = 0x80;
    if (populated) {
        put32(database, page_size + 6, 42);
    }

    return database;
}

Bytes fixture() {
    return test_data::installshield({{"wccitem2.vir", database_image(true)},
                                     {"WCCITEM2.VIR", database_image(false), true}});
}

void distinguishes_templates() {
    auto bytes = fixture();
    for (int order = 0; order < 2; ++order) {
        const auto index = nextmud::index_installshield(bytes);
        const auto& item = index.at("WCCITEM2.VIR");
        if (index.size() != 2 || item.offset != root || item.packed_size != packed_size ||
            item.unpacked_size != database_size || index.at("GCVIRDAT/WCCITEM2.VIR").offset != empty) {
            throw std::runtime_error("expected distinct root and template streams in either order");
        }
        std::rotate(bytes.begin() + files, bytes.begin() + files + entry_size, bytes.end());
    }
}

void reads_database() {
    const auto bytes = fixture();
    const auto index = nextmud::index_installshield(bytes);
    nextmud::ExpansionBudget budget;
    const auto item = nextmud::read_installshield_member(bytes, index.at("WCCITEM2.VIR"), budget);
    const auto blank = nextmud::read_installshield_member(bytes, index.at("GCVIRDAT/WCCITEM2.VIR"), budget);
    if (item.size() != database_size || item.at(0x1c) != 1 || item.at(page_size + 6) != 42 ||
        blank.size() != database_size || blank.at(0x1c) != 0 || blank.at(page_size + 6) != 0) {
        throw std::runtime_error("expected a populated root database and a blank template");
    }
}

void expect_rejection(const Bytes& bytes, std::string_view reason) {
    try {
        static_cast<void>(nextmud::index_installshield(bytes));
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()).find(reason) != std::string_view::npos) {
            return;
        }
        throw;
    }
    throw std::runtime_error("accepted archive with " + std::string(reason));
}

void duplicate_path() {
    auto bytes = fixture();
    put16(bytes, directories, 2);
    put16(bytes, directories + 11, 0);
    put16(bytes, files + entry_size + 1, 0);
    expect_rejection(bytes, "duplicate path");
}

void duplicate_directory() {
    auto bytes = fixture();
    put16(bytes, directories + 13, 11);
    put16(bytes, directories + 15, 0);
    put32(bytes, 45, 22);
    bytes[files + entry_size + 30] = 'X';
    expect_rejection(bytes, "duplicate path");
}

void invalid_header() {
    for (const auto field : {0u, 12u, 18u, 49u}) {
        auto bytes = fixture();
        put16(bytes, field, 1025);
        expect_rejection(bytes, "header");
    }
    auto bytes = fixture();
    while (!bytes.empty()) {
        bytes.pop_back();
        expect_rejection(bytes, "header");
    }
}

void unsafe_component() {
    for (const auto byte : {'/', '\\', ':', '\0', '\n'}) {
        for (const auto offset : {directories + 17, files + 30}) {
            auto bytes = fixture();
            bytes[offset] = static_cast<std::uint8_t>(byte);
            expect_rejection(bytes, "unsafe");
        }
    }
}

void invalid_ranges() {
    for (const auto at : {files + 11, files + 7, files + 3, std::size_t{41}, std::size_t{55}}) {
        auto bytes = fixture();
        put32(bytes, at, 0xffffffff);
        expect_rejection(bytes, "range");
    }
}

void overlapping_stream() {
    for (const auto offset : {empty - 1, directories, files, std::size_t{0}}) {
        auto bytes = fixture();
        put32(bytes, files + 7, 9);
        put32(bytes, files + 11, static_cast<std::uint32_t>(offset));
        expect_rejection(bytes, "overlap");
    }
}

void inconsistent_tables() {
    for (const auto offset : {std::size_t{12}, std::size_t{49}, directories, directories + 2,
                              files + 1, files + 23, files + 29}) {
        auto bytes = fixture();
        --bytes[offset];
        expect_rejection(bytes, "table");
    }
}

} // namespace

int main() {
    try {
        distinguishes_templates();
        reads_database();
        duplicate_path();
        duplicate_directory();
        invalid_header();
        unsafe_component();
        invalid_ranges();
        overlapping_stream();
        inconsistent_tables();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
