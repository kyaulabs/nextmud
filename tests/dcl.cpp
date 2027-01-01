#include "installshield.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Bytes = std::vector<std::uint8_t>;

Bytes decode(const Bytes& packed, std::uint32_t size) {
    nextmud::ExpansionBudget budget;
    const nextmud::ArchiveMember member{0, static_cast<std::uint32_t>(packed.size()), size};
    return nextmud::read_installshield_member(packed, member, budget);
}

// A, B, copy six from distance two, copy two from distance one, end.
Bytes alternating() {
    return {0x00, 0x06, 0x82, 0x08, 0xd5, 0x83, 0x9d, 0x80, 0x7f};
}

void overlapping_copies() {
    const auto result = decode(alternating(), 10);
    if (std::string(result.begin(), result.end()) != "ABABABABBB") {
        throw std::runtime_error("wrong overlapping copy or two-byte distance");
    }
}

void rejects(const Bytes& bytes, std::uint32_t size, std::string_view reason) {
    try {
        decode(bytes, size);
    } catch (const std::runtime_error& error) {
        const std::string_view message = error.what();
        if (message.starts_with("WCCMMUD.Z: DCL") && message.find(reason) != message.npos) {
            return;
        }
        throw;
    }
    throw std::runtime_error("expected rejection: " + std::string(reason));
}

void requires_exact_size() {
    for (const auto size : {1u, 9u, 11u}) {
        rejects(alternating(), size, "declared size");
    }
}

void requires_exact_member_boundary() {
    auto bytes = alternating();
    while (!bytes.empty()) {
        bytes.pop_back();
        rejects(bytes, 10, "truncated");
    }
    bytes = alternating();
    bytes.push_back(0);
    rejects(bytes, 10, "trailing");
}

void longest_copy() {
    // One literal, then a 518-byte run at distance one.
    const Bytes run{0x00, 0x06, 0x82, 0x02, 0xfc, 0x07, 0x02, 0xfe, 0x01};
    if (decode(run, 519) != Bytes(519, 'A')) {
        throw std::runtime_error("wrong maximum DCL copy length");
    }
}

void cumulative_expansion() {
    nextmud::ExpansionBudget budget;
    constexpr nextmud::ArchiveMember member{0, 9, 10};
    const auto bytes = alternating();
    if (!budget.charge(256u * 1024 * 1024 - 10) ||
        nextmud::read_installshield_member(bytes, member, budget).size() != 10) {
        throw std::runtime_error("expected exact expansion limit to succeed");
    }
    try {
        static_cast<void>(nextmud::read_installshield_member(bytes, member, budget));
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()).find("budget") != std::string_view::npos) {
            return;
        }
        throw;
    }
    throw std::runtime_error("expected second member to exceed shared budget");
}

} // namespace

int main() {
    try {
        overlapping_copies();
        longest_copy();
        rejects({0x00, 0x06, 0xf5, 0x20, 0xe0, 0x1f}, 6, "before start");
        rejects({1, 6}, 0, "unsupported");
        rejects({0, 5}, 0, "unsupported");
        requires_exact_size();
        rejects(alternating(), 128u * 1024 * 1024 + 1, "limit");
        requires_exact_member_boundary();
        cumulative_expansion();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
