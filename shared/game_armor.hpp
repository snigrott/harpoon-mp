#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

// GR-061: Harpoon V 14.1.6 and 14.1.7. Thicknesses are in centimetres of armor.
namespace game_armor {

struct Protection {
    double belt_cm = 0.0, deck_cm = 0.0;
    double component_cm = 0.0;           // Critical hit protection: armor over some parts only.
    std::vector<std::string> covers;     // engineering, sensors, cic.
    std::vector<int> covered_weapons;
    double torpedo_dp = 0.0;             // Torpedo protection of each side.
    std::array<double, 2> torpedo_left{}; // Starboard, port.
    bool any() const { return belt_cm > 0.0 || deck_cm > 0.0; }
    double struck_cm(bool deck) const { return deck ? deck_cm : belt_cm; }
    bool covers_part(const char* part) const { return std::find(covers.begin(), covers.end(), part) != covers.end(); }
    bool covers_weapon(int id) const { return std::find(covered_weapons.begin(), covered_weapons.end(), id) != covered_weapons.end(); }
};

inline Protection read(const nlohmann::json& attributes) {
    Protection result;
    const auto armor = attributes.find("armor");
    if (armor == attributes.end() || armor->is_null()) return result;
    const auto value = [&](const char* key) {
        const double number = armor->value(key, 0.0);
        if (!std::isfinite(number) || number < 0.0) throw std::runtime_error(std::string("invalid armor: ") + key);
        return number;
    };
    result.belt_cm = value("belt_cm"); result.deck_cm = value("deck_cm");
    result.component_cm = value("component_cm"); result.torpedo_dp = value("torpedo_protection_dp");
    result.torpedo_left = {result.torpedo_dp, result.torpedo_dp};
    result.covers = armor->value("covers", std::vector<std::string>{});
    for (const auto& part : result.covers)
        if (part != "engineering" && part != "sensors" && part != "cic") throw std::runtime_error("armor covers an unknown part: " + part);
    result.covered_weapons = armor->value("covered_weapons", std::vector<int>{});
    return result;
}

// A rating of zero is no armor at all: everything goes through it.
inline bool goes_through(double penetration_cm, double armor_cm) { return armor_cm <= 0.0 || penetration_cm > armor_cm; }

// PROVISIONAL, from the warhead's damage points: anti-ship warheads are built to
// enter a hull, those meant for aircraft break into fragments.
inline double missile_cm(double damage_dp, bool against_aircraft) { return std::round(damage_dp * (against_aircraft ? 0.15 : 0.22)); }

// PROVISIONAL: high-explosive shells, by calibre and by the part of the range used.
struct Shell { double belt_cm, deck_cm; };
inline constexpr double MEDIUM_FROM = 0.3, LONG_FROM = 0.6, EXTREME_FROM = 0.8;
inline Shell shell(double caliber_mm, double share_of_range) {
    const double full = caliber_mm / 10.0 * 0.17;
    return share_of_range <= MEDIUM_FROM ? Shell{std::round(full), 0.0} : share_of_range <= LONG_FROM ? Shell{std::round(full * 0.65), 0.0}
        : share_of_range <= EXTREME_FROM ? Shell{std::round(full * 0.5), std::round(full * 0.2)} : Shell{std::round(full * 0.37), std::round(full * 0.5)};
}
// Chance, in percent, that a shell comes down on the deck.
inline int deck_pct(double share_of_range) { return share_of_range <= LONG_FROM ? 0 : share_of_range <= EXTREME_FROM ? 60 : 70; }
inline constexpr double DECK_SHELL_MM = 120.0; // Such shells can wreck a flight deck by themselves.

// A contact torpedo that struck the side. It absorbs up to a third of its rating from each hit.
struct Absorbed { double damage = 0.0; double flooding = 1.0; };
inline Absorbed absorb(double rating, double& left, double damage) {
    if (rating <= 0.0) return {};
    Absorbed result;
    result.flooding = damage > 2.0 * rating ? 1.0 : damage > left ? 0.5 : 0.0;
    result.damage = std::min({damage, left, rating / 3.0});
    left -= result.damage;
    return result;
}

} // namespace game_armor
