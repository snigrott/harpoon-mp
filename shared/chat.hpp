#pragma once

#include "player_name.hpp"
#include <optional>

// GR-101. What players write goes the way of all messages to a side, so it is in the log,
// in saved games and there for who comes back.
namespace chat {

inline constexpr size_t MAX_BYTES = 280;
inline constexpr const char* TO_SIDE = "CHAT ";
inline constexpr const char* TO_ALL = "CHAT to all ";

inline std::string tidy(std::string_view text) { return player_name::clean(text, "", MAX_BYTES); }

inline std::string message(const std::string& from, Side side, bool to_all, const std::string& text) {
    return to_all ? TO_ALL + from + ", " + player_side_name(side) + ": " + text : TO_SIDE + from + ": " + text;
}

struct Line { std::string from, text; bool to_all = false; };
// The time in front does not count. A name has no colon, so the first one ends it.
inline std::optional<Line> read(std::string_view event) {
    if (event.starts_with("[T+")) { const auto end = event.find("] "); if (end != event.npos) event.remove_prefix(end + 2); }
    const bool all = event.starts_with(TO_ALL);
    if (!all && !event.starts_with(TO_SIDE)) return std::nullopt;
    event.remove_prefix(std::string_view(all ? TO_ALL : TO_SIDE).size());
    const auto colon = event.find(": ");
    if (colon == event.npos) return std::nullopt;
    return Line{std::string(event.substr(0, colon)), std::string(event.substr(colon + 2)), all};
}

} // namespace chat
