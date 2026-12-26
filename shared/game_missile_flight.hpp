#pragma once

#include "game_flight.hpp"
#include "protocol.hpp"
#include <cmath>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

// GR-051: course changes and a pop-up attack planned before a missile is fired
// (Harpoon V 7.4.8). Missiles turn by the same rule as aircraft (GR-049).
namespace game_missile_flight {

inline constexpr double MAX_COURSE_CHANGE_DEG = 90.0;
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
inline int waypoints(const nlohmann::json& attributes) {
    return std::min<int>(attributes.value("waypoints", 0), static_cast<int>(MAX_MISSILE_POINTS));
}

using Points = std::vector<std::pair<double, double>>;

inline double length_nm(double x, double y, const Points& legs, double aim_x, double aim_y) {
    double sum = 0.0;
    for (const auto& [px, py] : legs) { sum += std::hypot(px - x, py - y); x = px; y = py; }
    return sum + std::hypot(aim_x - x, aim_y - y);
}

// Empty when the missile can fly it.
inline std::string problem(double x, double y, const Points& legs, double aim_x, double aim_y, int most, double range_nm) {
    if (legs.empty()) return {};
    if (most <= 0) return "cannot be given waypoints";
    if (static_cast<int>(legs.size()) > most) return "takes at most " + std::to_string(most) + " waypoints";
    if (length_nm(x, y, legs, aim_x, aim_y) > range_nm + 0.01) return "cannot fly that far with these waypoints";
    double course = 0.0;
    Points all = legs;
    all.emplace_back(aim_x, aim_y);
    for (size_t i = 0; i < all.size(); ++i) {
        const double dx = all[i].first - x, dy = all[i].second - y;
        if (std::hypot(dx, dy) < 0.5) return "has waypoints less than 0.5 nm apart";
        const double next = std::atan2(dx, dy) * 180.0 / 3.14159265358979323846;
        if (i && std::abs(std::remainder(next - course, 360.0)) > MAX_COURSE_CHANGE_DEG + 0.01) return "cannot turn more than 90 degrees at a waypoint";
        course = next; x = all[i].first; y = all[i].second;
    }
    return {};
}

inline double turn_rate(double speed_kts) {
    const double v = units::knots_to_mps(std::max(1.0, speed_kts));
    return std::min(TURN_DEG_PER_SEC, game_flight::GRAVITY * std::sqrt(LOAD_FACTOR * LOAD_FACTOR - 1.0) / v * 180.0 / 3.14159265358979323846);
}

} // namespace game_missile_flight
