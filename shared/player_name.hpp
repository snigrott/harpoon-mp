#pragma once

#include "protocol.hpp"
#include <algorithm>
#include <functional>
#include <string>
#include <string_view>

// GR-067: what players are called. A name is only a label: it gives no rights and proves nothing.
namespace player_name {

inline constexpr size_t MAX_BYTES = 24;

// Text by a player, without what could hide or turn round what follows, and without the
// characters in "not_these". Letters of all languages stay.
inline std::string clean(std::string_view wanted, std::string_view not_these, size_t max_bytes) {
    std::string name;
    for (size_t i = 0; i < wanted.size();) {
        const auto lead = static_cast<unsigned char>(wanted[i]);
        const size_t length = lead < 0x80 ? 1 : lead >= 0xC2 && lead < 0xE0 ? 2 : lead >= 0xE0 && lead < 0xF0 ? 3 : lead >= 0xF0 && lead < 0xF5 ? 4 : 0;
        bool good = length && i + length <= wanted.size();
        for (size_t k = 1; good && k < length; ++k) good = (static_cast<unsigned char>(wanted[i + k]) & 0xC0) == 0x80;
        if (!good) { ++i; continue; }
        const std::string_view letter = wanted.substr(i, length);
        i += length;
        const auto next = length > 1 ? static_cast<unsigned char>(letter[1]) : 0;
        if (length == 1 && (lead < 0x20 || lead == 0x7F || not_these.find(letter[0]) != std::string_view::npos)) continue;
        if (length == 2 && lead == 0xC2 && next < 0xA0) continue;               // More control characters.
        if (length == 3 && lead == 0xE2 && (next == 0x80 || next == 0x81)) continue; // Invisible ones, and those that turn the text round.
        if (length == 3 && lead == 0xED && next >= 0xA0) continue;              // Not characters at all.
        if (length == 3 && lead == 0xEF && next == 0xBB) continue;
        if (letter == " " && (name.empty() || name.back() == ' ')) continue;
        if (name.size() + length > max_bytes) break;
        name += letter;
    }
    while (!name.empty() && name.back() == ' ') name.pop_back();
    return name;
}

// Names are shown in messages, logs and windows, so anything that could pass for part of
// those is left out.
inline std::string tidy(std::string_view wanted) { return clean(wanted, "[]<>&:\"\\", MAX_BYTES); }

inline std::string lower(std::string name) {
    for (char& c : name) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return name;
}

// taken: whether another connected player has this name already, ignoring capitals.
inline std::string assign(std::string_view wanted, const std::function<bool(const std::string&)>& taken) {
    const std::string name = tidy(wanted);
    if (!name.empty() && !taken(name)) return name;
    for (int n = name.empty() ? 1 : 2;; ++n) {
        const std::string candidate = name.empty() ? "Player " + std::to_string(n) : name + " (" + std::to_string(n) + ")";
        if (!taken(candidate)) return candidate;
    }
}

} // namespace player_name
