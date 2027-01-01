#pragma once

#include "pack.hpp"
#include "room.hpp"

namespace nextmud {

enum class Event { room, exits, brief, verbose, blocked, help, topics, resource, unavailable, quit, unknown };

struct Reply {
    Event event;
    std::string name{};
    std::vector<std::string> lines{};
    std::vector<std::string_view> exits{};
    std::vector<std::uint8_t> body{};
};

inline constexpr std::size_t max_command = 256;

// One transient session. The verified pack must outlive the session.
class Explorer {
public:
    explicit Explorer(const Pack& pack);
    Explorer(Pack&&) = delete;
    Explorer(const Pack& pack, RoomId start);
    Explorer(Pack&&, RoomId) = delete;
    [[nodiscard]] RoomId location() const { return location_; }
    [[nodiscard]] Reply command(std::string_view input);
private:
    const Pack& pack_;
    RoomId location_;
    Record room_;
    bool brief_{};
};

} // namespace nextmud
