#include "btrieve.hpp"
#include "archive_bytes.hpp"
#include "import_limits.hpp"

#include <algorithm>
#include <bitset>
#include <stdexcept>
#include <string>

namespace nextmud {
namespace {

using archive::Bytes;
using archive::u16;
using archive::u32;

// Counts store the high word first, but each word is little-endian.
std::uint32_t count_at(Bytes bytes, std::size_t offset) {
    return (std::uint32_t{u16(bytes, offset)} << 16u) | u16(bytes, offset + 2);
}

std::uint32_t page_number(Bytes bytes) {
    return (std::uint32_t{bytes[0]} << 16u) | u16(bytes, 2);
}

class Reader {
public:
    Reader(const DatabaseLayout& layout, Bytes bytes)
        : layout_(layout), bytes_(bytes), physical_pages_(bytes.size() / layout.page_size),
          v6_(layout.fixed != layout.stride), variable_(layout.stride == layout.fixed + 6) {}

    std::vector<Record> read() {
        if (bytes_.empty() || bytes_.size() > max_file_size || bytes_.size() % layout_.page_size) {
            fail(0, "invalid database size");
        }
        const auto control_page = v6_ ? active(0) : 0;
        const auto control = page(control_page);
        if ((!v6_ && (u32(control, 0) != 0 || control[7] != 4 || u16(control, 0x22) == 0xffff)) ||
            u16(control, 8) != layout_.page_size || u16(control, 10) != 0 ||
            u32(control, 0x10) != 0xffffffff || u16(control, 0x16) != layout_.fixed ||
            u16(control, 0x18) != layout_.stride || control[0x38] != (variable_ ? 0xff : 0) ||
            u16(control, 0x106) != (variable_ ? 1 : 0)) {
            fail(control_page, "invalid control page");
        }
        const auto pages = count_at(control, 0x26);
        if (pages == 0 || pages > physical_pages_) {
            fail(control_page, "invalid page count");
        }
        if (v6_) {
            map_pages(pages);
            if (mapping_.back() == 0) {
                fail(control_page, "inconsistent logical page count");
            }
        }
        if (variable_) {
            used_.resize(pages);
        }
        const auto expected = count_at(control, 0x1a);
        std::vector<Record> records;
        for (std::size_t i = 1; i < pages; ++i) {
            const auto physical = v6_ ? mapping_[i] : i;
            if (physical != 0) {
                read_page(physical, records);
                if (records.size() > expected) {
                    fail(physical, "exceeded declared record count");
                }
            }
        }
        if (records.size() != expected) {
            fail(control_page, "inconsistent record count");
        }
        return records;
    }

private:
    [[noreturn]] void fail(std::size_t physical, const char* reason) const {
        throw std::runtime_error(std::string(layout_.name) + ": page " + std::to_string(physical) +
                                 ": " + reason);
    }

    Bytes page(std::size_t physical) const {
        if (physical >= physical_pages_) {
            fail(physical, "page outside database");
        }
        return bytes_.subspan(physical * layout_.page_size, layout_.page_size);
    }

    std::size_t active(std::size_t first) const {
        const auto a = page(first);
        const auto b = page(first + 1);
        // FC has ordinal zero. PP ordinals start at one at physical page two.
        const auto signature = first == 0 ? 0x4346 : 0x5050;
        const auto ordinal = first == 0 ? 0 : 1 + (first - 2) / (layout_.page_size / 4);
        if (u16(a, 0) != signature || u16(b, 0) != signature ||
            u16(a, 2) != ordinal || u16(b, 2) != ordinal) {
            fail(first, "invalid page pair");
        }
        if (u32(a, 4) == u32(b, 4) && !std::ranges::equal(a, b)) {
            fail(first, "conflicting copies at the same generation");
        }
        return u32(a, 4) > u32(b, 4) ? first : first + 1;
    }

    void map_pages(std::size_t pages) {
        mapping_.resize(pages);
        std::size_t logical = 1;
        for (std::size_t i = 2; i < physical_pages_; i += layout_.page_size / 4) {
            const auto table = active(i);
            const auto pat = page(table);
            for (std::size_t pos = 8; pos < pat.size(); pos += 4, ++logical) {
                const auto entry = pat.subspan(pos, 4);
                if (entry[1] == 0) {
                    continue;
                }
                const auto physical = page_number(entry);
                const auto type = entry[1];
                if (logical >= pages || physical < 4 || physical >= physical_pages_ ||
                    (type != 'D' && type != 0x80 && !(type == 'V' && variable_))) {
                    fail(table, "unsupported or out-of-range page mapping");
                }
                // Two logical entries cannot share a page: its own identity must match each one.
                const auto mapped = page(physical);
                if (mapped[1] != type || page_number(mapped) != logical ||
                    (type == 'D' && (mapped[5] & 0x80u) == 0)) {
                    fail(table, "invalid page mapping");
                }
                if (type == 'V') {
                    check_fragments(physical);
                }
                mapping_[logical] = physical;
            }
        }
    }

    void read_page(std::size_t physical, std::vector<Record>& records) {
        const auto data = page(physical);
        if (v6_ ? data[1] != 'D' : (data[5] & 0x80u) == 0) {
            return;
        }
        for (std::size_t pos = 6; pos + layout_.stride <= data.size(); pos += layout_.stride) {
            const auto slot = data.subspan(pos, layout_.stride);
            if (v6_ ? u16(slot, 0) == 0 : std::ranges::all_of(slot, [](auto b) { return b == 0; })) {
                continue;
            }
            const auto image = slot.subspan(v6_ ? 2 : 0, layout_.fixed);
            records.push_back({physical * layout_.page_size + pos, {image.begin(), image.end()}});
            if (variable_) {
                append_text(records.back().image, slot.last(4), physical);
            }
            check_fields(records.back());
        }
    }

    // The directory grows backwards. Deleted entries do not delimit fragments.
    static std::size_t fragment_offset(Bytes data, std::size_t index) {
        const auto raw = u16(data, data.size() - 2 * (index + 1));
        return raw == 0xffff ? 0xffff : raw & 0x7fffu;
    }

    void check_fragments(std::size_t physical) const {
        const auto data = page(physical);
        const std::size_t count = u16(data, 10);
        if (count > 255) {
            fail(physical, "invalid fragment count");
        }
        const auto directory = data.size() - 2 * (count + 1u);
        std::size_t minimum = 12;
        for (std::size_t i = 0; i <= count; ++i) {
            const auto offset = fragment_offset(data, i);
            if (offset == 0xffff && i < count) {
                continue;
            }
            // Include the final end offset. Every live fragment holds a four-byte pointer.
            if (offset < minimum || offset > directory) {
                fail(physical, "invalid fragment range");
            }
            minimum = offset + 4;
        }
    }

    void append_text(std::vector<std::uint8_t>& image, Bytes pointer, std::size_t source) {
        constexpr std::size_t body_size = 2000;
        while (pointer[3] != 255) {
            const auto logical = (std::uint32_t{pointer[0]} << 16u) | u16(pointer, 1);
            const auto index = pointer[3];
            if (logical >= mapping_.size() || mapping_[logical] == 0 || page(mapping_[logical])[1] != 'V') {
                fail(source, "missing variable page");
            }
            source = mapping_[logical];
            const auto data = page(source);
            const auto count = u16(data, 10);
            if (index >= count || used_[logical].test(index) || fragment_offset(data, index) == 0xffff) {
                fail(source, "invalid or repeated fragment");
            }
            used_[logical].set(index);
            const auto begin = fragment_offset(data, index);
            std::size_t next = index + 1u;
            while (next < count && fragment_offset(data, next) == 0xffff) {
                ++next;
            }
            const auto end = fragment_offset(data, next);
            if (end - begin - 4 > layout_.fixed + body_size - image.size()) {
                fail(source, "invalid fragment range");
            }
            pointer = data.subspan(begin, 4);
            const auto part = data.subspan(begin + 4, end - begin - 4);
            image.insert(image.end(), part.begin(), part.end());
        }
        if (image.size() != layout_.fixed + body_size) {
            fail(source, "invalid text length");
        }
    }

    void check_fields(const Record& record) const {
        const Bytes image = record.image;
        for (const auto& field : layout_.strings) {
            for (std::size_t i = 0; i < field.count; ++i) {
                const auto start = field.offset + i * field.width;
                const auto value = image.subspan(start, field.width);
                const auto end = std::ranges::find(value, 0);
                if (end == value.end() || (field.must_be_empty && end != value.begin())) {
                    const auto reason = end == value.end() ? "unterminated field" : "nonempty room owner";
                    throw std::runtime_error(std::string(layout_.name) + ": slot at byte " +
                                             std::to_string(record.offset) + ": " + reason + " at " +
                                             std::to_string(start));
                }
            }
        }
    }

    const DatabaseLayout& layout_;
    Bytes bytes_;
    std::size_t physical_pages_;
    bool v6_;
    bool variable_;
    std::vector<std::size_t> mapping_;
    std::vector<std::bitset<255>> used_;
};

} // namespace

std::vector<Record> read_records(std::string_view name, Bytes bytes) {
    const auto layout = std::ranges::find(databases, name, &DatabaseLayout::name);
    if (layout == std::end(databases)) {
        throw std::runtime_error("unsupported database");
    }
    return Reader(*layout, bytes).read();
}

} // namespace nextmud
