#pragma once
#include <algorithm>
#include <cctype>
#include <string>

// GR-005: which MIL-STD-2525D symbol stands for a unit. A code is the standard's own: symbol set (2 digits),
// entity (6, from general to exact) and the modifiers of sectors 1 and 2 (2 each, optional). Records carry
// theirs as "map_symbol"; what a side does not know yet is left out of the code it is told.
namespace game_map_symbol {

inline constexpr const char* COMBATANT = "30120000";
inline constexpr const char* MERCHANT = "30140100";
inline constexpr const char* SUBMARINE = "35110100";
inline constexpr const char* DIESEL_SUBMARINE = "351101000002";
inline constexpr const char* NUCLEAR_SUBMARINE = "351101000006";
inline constexpr const char* POSSIBLE_CONTACT = "35140000"; // Echo tracker classifier / possible contact.
inline constexpr const char* TORPEDO = "35130100";
inline constexpr const char* FIXED_WING = "01110100";
inline constexpr const char* ROTARY_WING = "01110200";
inline constexpr const char* UNMANNED_AIRCRAFT = "01110300";
inline constexpr const char* MISSILE = "02110000";
inline constexpr const char* AIR_BASE = "20121301";

inline bool valid(const std::string& code) {
    return (code.size() == 8 || code.size() == 12) &&
        std::all_of(code.begin(), code.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

// For a record without a symbol of its own: the general one for what it says it is.
inline std::string from_type(std::string type, const std::string& domain, bool merchant) {
    std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (domain == "land") return AIR_BASE;
    if (domain == "subsurface" || domain == "submarine") return SUBMARINE;
    if (domain == "air") return type == "helicopter" ? ROTARY_WING : type == "uav" ? UNMANNED_AIRCRAFT : FIXED_WING;
    return merchant ? MERCHANT : COMBATANT;
}

// Missiles: where it was launched, and what it is meant for. 1 air, 2 surface, 3 under water, 0 not known.
inline std::string missile(int launched_from, int meant_for) {
    return std::string(MISSILE) + "0" + static_cast<char>('0' + launched_from) + "0" + static_cast<char>('0' + meant_for);
}

} // namespace game_map_symbol
