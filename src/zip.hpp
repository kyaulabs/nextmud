#pragma once

#include "import_limits.hpp"
#include "sources.hpp"

#include <span>
#include <string_view>

namespace nextmud {

// Validate the ZIP directory, then expand only the requested folded path,
// or all files for a nested resource ZIP. Never write members to disk.
[[nodiscard]] SourceFiles read_zip(std::span<const std::uint8_t> bytes, ExpansionBudget& budget,
                                   std::string_view only = {});

} // namespace nextmud
