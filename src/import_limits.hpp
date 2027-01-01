#pragma once

#include <cstddef>

namespace nextmud {

inline constexpr std::size_t max_file_size = std::size_t{128} * 1024 * 1024;
inline constexpr std::size_t max_pack_size = std::size_t{256} * 1024 * 1024;
inline constexpr unsigned max_entries = 1024;

// One budget per import, shared across every layer, including intermediate files.
class ExpansionBudget {
public:
    [[nodiscard]] bool charge(std::size_t bytes) {
        if (bytes > remaining_) {
            return false;
        }
        remaining_ -= bytes;
        return true;
    }

private:
    std::size_t remaining_ = std::size_t{256} * 1024 * 1024;
};

} // namespace nextmud
