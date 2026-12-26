#pragma once

#include "game_flight.hpp"
#include <cmath>
#include <nlohmann/json.hpp>
#include <string>

// GR-051: how fast a missile turns, by the same rule as aircraft (GR-049), and
// pop-up attacks (Harpoon V 7.4.8). Its waypoints are in game_weapon_path.hpp.
namespace game_missile_flight {

// PROVISIONAL.
inline constexpr double LOAD_FACTOR = 8.0;
inline constexpr double TURN_DEG_PER_SEC = 20.0;   // Missiles may turn faster than aircraft.
inline constexpr double POPUP_NM = 4.0;            // Where the climb begins: the edge of close defence.
inline constexpr double POPUP_DIVE_NM = 1.0;
inline constexpr double POPUP_ALTITUDE_M = 300.0;

enum class PopUp : uint8_t { None, Selectable, Always };

inline PopUp pop_up(const nlohmann::json& attributes) {
    const std::string word = attributes.value("popup", std::string{});
    return word == "always" ? PopUp::Always : word == "selectable" ? PopUp::Selectable : PopUp::None;
}
inline double turn_rate(double speed_kts) {
    const double v = units::knots_to_mps(std::max(1.0, speed_kts));
    return std::min(TURN_DEG_PER_SEC, game_flight::GRAVITY * std::sqrt(LOAD_FACTOR * LOAD_FACTOR - 1.0) / v * 180.0 / 3.14159265358979323846);
}

} // namespace game_missile_flight
