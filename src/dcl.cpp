#include "installshield.hpp"
#include "import_limits.hpp"

#include <array>
#include <cstddef>
#include <stdexcept>

namespace nextmud {
namespace {

using Bytes = std::span<const std::uint8_t>;

// DCL sends bits low-first. Read at most eight bits and never prefetch a byte
// past the one containing the end code, even for adjacent archive members.
class DclStream {
public:
    DclStream(Bytes bytes, std::size_t offset) : remaining_(bytes), position_(offset) {}

    [[noreturn]] void fail(const char* reason) const {
        throw std::runtime_error("WCCMMUD.Z: DCL at byte " + std::to_string(position_) + ": " + reason);
    }

    void require_end() const {
        if (!remaining_.empty()) {
            fail("trailing bytes after end code");
        }
    }

    unsigned read(unsigned width) {
        if (available_ < width) {
            if (remaining_.empty()) {
                fail("truncated stream");
            }
            buffer_ |= unsigned{remaining_.front()} << available_;
            remaining_ = remaining_.subspan(1);
            ++position_;
            available_ += 8;
        }
        const auto value = buffer_ & ((1u << width) - 1u);
        buffer_ >>= width;
        available_ -= width;
        return value;
    }

    // The fixed codebooks assign consecutive symbols by increasing width,
    // starting at the all-ones code. Counts are indexed by width minus one.
    unsigned symbol(const std::array<unsigned, 8>& counts) {
        unsigned code = 0;
        unsigned first = 0;
        for (const auto count : counts) {
            code = 2 * code + (1u - read(1));
            if (code < count) {
                return first + code;
            }
            first += count;
            code -= count;
        }
        fail("invalid code");
    }

    unsigned length() {
        const auto index = symbol({0, 1, 3, 3, 4, 3, 2, 0});
        constexpr std::array<unsigned, 8> short_lengths{3, 2, 4, 5, 6, 7, 8, 9};
        if (index < short_lengths.size()) {
            return short_lengths[index];
        }
        // Only symbols 8 through 15 have extra bits (one through eight).
        const auto extra = index - 7;
        if (extra > 8) {
            fail("invalid length code");
        }
        return 8 + (1u << extra) + read(extra);
    }

private:
    Bytes remaining_;
    std::size_t position_;
    unsigned buffer_ = 0;
    unsigned available_ = 0;
};

} // namespace

std::vector<std::uint8_t> read_installshield_member(Bytes archive, ArchiveMember member,
                                                   ExpansionBudget& budget) {
    if (archive.size() > max_file_size || member.unpacked_size > max_file_size) {
        throw std::runtime_error("WCCMMUD.Z: DCL member exceeds file limit");
    }
    if (member.offset > archive.size() || member.packed_size > archive.size() - member.offset) {
        throw std::runtime_error("WCCMMUD.Z: DCL range outside archive");
    }
    DclStream stream(archive.subspan(member.offset, member.packed_size), member.offset);
    if (stream.read(8) != 0 || stream.read(8) != 6) {
        stream.fail("unsupported literal mode or dictionary");
    }

    if (!budget.charge(member.unpacked_size)) {
        stream.fail("expansion budget exceeded");
    }
    std::vector<std::uint8_t> output;
    output.reserve(member.unpacked_size);
    for (;;) {
        if (stream.read(1) == 0) {
            if (output.size() == member.unpacked_size) {
                stream.fail("literal exceeds declared size");
            }
            output.push_back(static_cast<std::uint8_t>(stream.read(8)));
            continue;
        }
        const auto length = stream.length();
        if (length == 519) {
            break;
        }
        if (length > member.unpacked_size - output.size()) {
            stream.fail("copy exceeds declared size");
        }
        const auto high = stream.symbol({0, 1, 0, 2, 4, 15, 26, 16});
        const auto bits = length == 2 ? 2u : 6u;
        const auto distance = 1 + (high << bits) + stream.read(bits);
        if (distance > output.size()) {
            stream.fail("copy before start of output");
        }
        // Copies may overlap: bytes just written become part of the history.
        for (unsigned i = 0; i < length; ++i) {
            output.push_back(output[output.size() - distance]);
        }
    }
    stream.require_end();
    if (output.size() != member.unpacked_size) {
        stream.fail("ended before declared size");
    }
    return output;
}

} // namespace nextmud
