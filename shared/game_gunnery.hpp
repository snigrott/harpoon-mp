#pragma once

#include "game_collision.hpp"
#include "game_damage.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

// GR-069: surface gunnery by Harpoon V 6.2.2, 6.2.3, 7.3, 8.3 and 14.1.6.
namespace game_gunnery {

enum class Band { Short, Medium, Long, Extreme };
inline constexpr const char* BAND_NAMES[]{"short", "medium", "long", "extreme"};
inline size_t index(Band band) { return static_cast<size_t>(band); }
inline bool plunging(Band band) { return band >= Band::Long; }

// A gun with four published bands uses them. Others are divided by share of range.
inline Band band(const std::vector<game_damage::GunDamageBand>& bands, double max_range_nm, double range_nm) {
    constexpr std::array<double, 3> SHARES{0.3, 0.6, 0.8};
    size_t i = 0;
    while (i < 3 && range_nm > (bands.size() == 4 ? bands[i].to_nm : max_range_nm * SHARES[i])) ++i;
    return static_cast<Band>(i);
}
inline double short_range_nm(const std::vector<game_damage::GunDamageBand>& bands, double max_range_nm) {
    return bands.size() == 4 ? bands.front().to_nm : max_range_nm * 0.3;
}
// For the penetration of high-explosive shells, which is worked out from the share of the range.
inline double typical_share(Band band) { return std::array<double, 4>{0.2, 0.5, 0.7, 0.9}[index(band)]; }

// Combat system generation 1: standard 4; 2 and 3: standard 5; later: standard 6.
inline constexpr int DEFAULT_STANDARD = 5;
inline double base_chance(int standard, Band band) {
    constexpr double TABLE[3][4]{{0.60, 0.40, 0.15, 0.05}, {0.70, 0.50, 0.20, 0.10}, {0.75, 0.55, 0.25, 0.15}};
    return TABLE[std::clamp(standard, 4, 6) - 4][index(band)];
}
inline constexpr double MAX_CHANCE = 0.90;
inline double chance(int standard, Band band, int steps) {
    return std::clamp(base_chance(standard, band) + steps * (plunging(band) ? 0.03 : 0.05), 0.0, MAX_CHANCE);
}

inline int barrel_steps(int barrels) { return std::clamp((barrels - 1) / 2, 0, 4); }
inline int damage_multiplier(int barrels, Band band) {
    constexpr int TABLE[6][4]{{1, 1, 1, 1}, {2, 2, 1, 1}, {3, 3, 2, 1}, {4, 3, 2, 1}, {5, 4, 3, 2}, {6, 4, 3, 2}};
    return TABLE[std::clamp((barrels - 1) / 2, 0, 5)][index(band)];
}

// How the guns are aimed.
enum class Aim { None, Radar, Optical, ElectroOptic, Local, DeadReckoning };
inline constexpr const char* AIM_NAMES[]{"none", "radar", "optical", "electro-optical", "local control", "dead reckoning"};
inline bool by_eye(Aim aim) { return aim >= Aim::Optical; }
inline int aim_steps(Aim aim) { return aim == Aim::Local ? -3 : aim == Aim::DeadReckoning ? -4 : 0; }

inline int visibility_steps(Aim aim, double percent, bool burning) {
    if (aim == Aim::Radar || aim == Aim::ElectroOptic || aim == Aim::DeadReckoning) return 0;
    const int dark = percent <= 20.0 ? -4 : percent <= 40.0 ? -2 : 0;
    return dark && burning ? -1 : dark; // A fire lights up its ship.
}

inline constexpr int CANNOT_FIRE = -100;
// size: 0 for A to 6 for G.
inline int sea_steps(int sea_state, int size) {
    if (sea_state > 6) return CANNOT_FIRE;
    const int over = sea_state - (size <= 1 ? 4 : size <= 3 ? 3 : 2);
    return over <= 0 ? 0 : over > 3 ? CANNOT_FIRE : -2 * over;
}
inline int speed_steps(double kts) { return kts >= 40.0 ? -3 : kts >= 30.0 ? -2 : kts < 0.5 ? 2 : kts <= 10.0 ? 1 : 0; }
inline int aspect_steps(int size, game_collision::Aspect aspect) {
    return (size <= 0 ? 0 : size == 1 ? -1 : size <= 3 ? -2 : -4) + static_cast<int>(aspect);
}

// Ships whose splashes look alike spoil each other's aim: under 150 mm, to 278 mm, and larger.
inline int splash_size(double caliber_mm) { return caliber_mm <= 150.0 ? 0 : caliber_mm < 279.0 ? 1 : 2; }
struct Splash { uint32_t shooter = 0; int size = 0; double time_sec = -1.0e9; };

inline constexpr double LINE_OF_FIRE_DEG = 5.0;      // To each side.
inline constexpr double DANGER_SPACE_SHARE = 0.10;   // Of the range, short and over.
inline constexpr int POINT_BLANK_STEPS = 4;
inline constexpr double POINT_BLANK_VISIBILITY = 30.0;
inline constexpr double LARGE_GUN_MM = 150.0;        // Loads armor-piercing for an unknown ship.
inline constexpr double MAIN_GUN_MM = 57.0;          // Smaller ones are kept for aircraft while a larger one can fire.

// Shells made to go through armor. Bands match the gun's own.
struct Penetrating {
    std::string type;
    std::array<double, 4> damage_dp{}, belt_cm{}, deck_cm{};
    bool fitted() const { return !type.empty(); }
};
inline Penetrating read_penetrating(const nlohmann::json& attributes) {
    Penetrating shell;
    const auto entry = attributes.find("armor_piercing");
    if (entry == attributes.end() || entry->is_null()) return shell;
    const auto four = [&](const char* key) {
        const auto values = entry->at(key).get<std::vector<double>>();
        if (values.size() != 4 || std::any_of(values.begin(), values.end(), [](double v) { return !std::isfinite(v) || v < 0.0; }))
            throw std::runtime_error(std::string("invalid armor_piercing: ") + key);
        return std::array<double, 4>{values[0], values[1], values[2], values[3]};
    };
    shell.damage_dp = four("damage_dp"); shell.belt_cm = four("belt_cm"); shell.deck_cm = four("deck_cm");
    shell.type = entry->at("type").get<std::string>();
    return shell;
}

} // namespace game_gunnery
