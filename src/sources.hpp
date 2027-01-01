#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace nextmud {

inline constexpr const char* description_types[]{"BAN", "EMB", "HSE", "STA", "STO"};

using SourceFiles = std::map<std::string, std::vector<std::uint8_t>>;

// Return only stock import inputs. Resource keys include the nested ZIP name.
// Throws on malformed or incomplete archives. Does not decode database records.
[[nodiscard]] SourceFiles read_sources(const std::filesystem::path& source);

} // namespace nextmud
