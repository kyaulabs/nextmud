#pragma once

#include "explore.hpp"

#include <iosfwd>

namespace nextmud {

[[nodiscard]] std::string render(const Reply& reply, bool color);
void run_console(Explorer& player, std::istream& in, std::ostream& out, bool color);

} // namespace nextmud
