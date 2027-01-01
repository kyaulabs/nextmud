#include "zip.hpp"
#include "zip_fixture.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

using test_data::Bytes;
using test_data::ZipFile;
using test_data::zip;

ZipFile stored() {
    return {"wccmmud.z", {'a', 'l', 'p', 'h', 'a'}, 5, 0xd0e0396a};
}

void selects_root() {
    const auto input = zip({{"other/WCCMMUD.Z", {}, 0, 0}, stored()});
    nextmud::ExpansionBudget budget;
    const auto files = nextmud::read_zip(input, budget, "WCCMMUD.Z");
    if (files.size() != 1 || files.at("WCCMMUD.Z") != stored().packed) {
        throw std::runtime_error("expected only the stored root member");
    }
}

ZipFile deflated() {
    return {"a.hse", {75, 204, 41, 200, 72, 4, 0}, 5, 0xd0e0396a, 8};
}

void expands_deflate() {
    nextmud::ExpansionBudget budget;
    const auto files = nextmud::read_zip(zip({deflated(), {"b.hse", {3, 0}, 0, 0, 8}}), budget);
    if (files.at("A.HSE") != stored().packed || !files.at("B.HSE").empty()) {
        throw std::runtime_error("unexpected DEFLATE output");
    }
}

void rejects(const Bytes& input, std::string_view reason, const char* only = "") {
    nextmud::ExpansionBudget budget;
    try {
        static_cast<void>(nextmud::read_zip(input, budget, only));
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()).find(reason) != std::string_view::npos) {
            return;
        }
        throw;
    }
    throw std::runtime_error("expected rejection: " + std::string(reason));
}

void verifies_crc() {
    for (auto entry : {stored(), deflated()}) {
        ++entry.crc;
        rejects(zip({entry}), "CRC");
    }
}

void exact_stream_boundaries() {
    auto bad = deflated();
    bad.packed.pop_back();
    rejects(zip({bad}), "DEFLATE");
    bad = deflated();
    bad.packed.push_back(0);
    rejects(zip({bad}), "DEFLATE");
    bad = deflated();
    --bad.size;
    rejects(zip({bad}), "DEFLATE");
    bad.size = 0xffffffff;
    rejects(zip({bad}), "budget");
}

void shared_budget() {
    nextmud::ExpansionBudget budget;
    if (!budget.charge(256u * 1024 * 1024 - 5)) {
        throw std::runtime_error("could not reserve earlier expansion");
    }
    static_cast<void>(nextmud::read_zip(zip({stored()}), budget, "WCCMMUD.Z"));
    try {
        static_cast<void>(nextmud::read_zip(zip({deflated()}), budget));
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()).find("budget") != std::string_view::npos) {
            return;
        }
        throw;
    }
    throw std::runtime_error("expected nested ZIP to exceed the shared budget");
}

void ambiguous_names() {
    const auto stored_file = stored();
    auto alias = stored_file;
    alias.name = "WCCMMUD.Z";
    rejects(zip({stored_file, alias}), "duplicate");
    rejects(zip({stored_file, {"a", {}, 0, 0}, {"A/b", {}, 0, 0}}), "conflict", "WCCMMUD.Z");
    for (const auto name : {"../a", "a//file", "/file", "c:foo", "a\\b"}) {
        rejects(zip({stored_file, {name, {}, 0, 0}}), "unsafe", "WCCMMUD.Z");
    }
}

constexpr std::size_t central = 30 + 9 + 5;

void conflicting_headers() {
    for (const auto offset : {0u, 4u, 6u, 8u, 14u, 18u, 22u, 26u, 30u}) {
        auto bytes = zip({stored()});
        bytes[offset] ^= 1u;
        rejects(bytes, "local header");
    }
}

void unsupported_entries() {
    const auto input = zip({stored()});
    auto link = input;
    test_data::put32(link, central + 38, 0120777u << 16u);
    rejects(link, "unsupported");
    auto encrypted = input;
    encrypted[6] = encrypted[central + 8] = 1;
    rejects(encrypted, "unsupported");
    auto split = input;
    split[split.size() - 18] = 1;
    rejects(split, "central directory");
    auto bad_count = input;
    test_data::put32(bad_count, bad_count.size() - 14, 0);
    rejects(bad_count, "central directory");
    auto zip64 = input;
    test_data::put16(zip64, central + 30, 4);
    zip64.insert(zip64.end() - 22, {1, 0, 0, 0});
    test_data::put32(zip64, zip64.size() - 10, 46 + 9 + 4);
    rejects(zip64, "ZIP64");
}

void overlapping_entries() {
    const auto second = deflated();
    auto bytes = zip({stored(), second});
    // Extend the unselected member into the next local header by one byte.
    const auto directory = central + 30 + second.name.size() + second.packed.size();
    test_data::put32(bytes, 18, 6);
    test_data::put32(bytes, 22, 6);
    test_data::put32(bytes, directory + 20, 6);
    test_data::put32(bytes, directory + 24, 6);
    rejects(bytes, "overlap", "A.HSE");
}

} // namespace

int main() {
    try {
        selects_root();
        expands_deflate();
        verifies_crc();
        exact_stream_boundaries();
        shared_budget();
        ambiguous_names();
        conflicting_headers();
        unsupported_entries();
        overlapping_entries();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
