#pragma once

#include "geo.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// GR-047: a path plotted for a weapon before launch, or for a torpedo on its wire.
// Shared by the server, which decides, and the client, which shows it beforehand.
namespace game_weapon_path {

// A wire lets a torpedo be steered at will; this is only what an order can hold.
inline constexpr uint8_t WIRE_POINTS = 4;
inline constexpr double SHARPEST_TURN_DEG = 90.0; // Harpoon V 7.4.8, for a missile at each point.

inline bool given(const WeaponPath& p) { return p.count > 0 || p.seeker_at != SEEKER_AUTOMATIC; }
inline bool valid(const WeaponPath& p) {
    if (p.count > MAX_WEAPON_POINTS || p.popup > 1 || static_cast<unsigned>(p.search_layer) > 2 || !std::isfinite(p.seeker_nm) || p.seeker_nm < 0.0f ||
        (p.seeker_at != SEEKER_AT_DISTANCE && p.seeker_at > p.count)) return false;
    for (size_t i = 0; i < p.count; ++i)
        if (!std::isfinite(p.x_nm[i]) || !std::isfinite(p.y_nm[i]) || std::hypot(p.x_nm[i], p.y_nm[i]) > 10000.0) return false;
    return true;
}

struct Shape { double length_nm = 0.0, sharpest_deg = 0.0; };
// From the launcher over every point to the target.
inline Shape measure(const WeaponPath& p, double from_x, double from_y, double to_x, double to_y) {
    Shape shape;
    double x = from_x, y = from_y, course = 0.0;
    bool under_way = false;
    for (size_t i = 0; i <= p.count && i <= MAX_WEAPON_POINTS; ++i) {
        const double next_x = i < p.count ? p.x_nm[i] : to_x, next_y = i < p.count ? p.y_nm[i] : to_y;
        const double leg = geo::distance(geo::Place{x, y}, geo::Place{next_x, next_y});
        if (leg < 0.01) continue;
        const double heading = geo::bearing(geo::Place{x, y}, geo::Place{next_x, next_y});
        if (under_way) shape.sharpest_deg = std::max(shape.sharpest_deg, std::abs(std::remainder(heading - course, 360.0)));
        shape.length_nm += leg;
        course = heading; under_way = true;
        x = next_x; y = next_y;
    }
    return shape;
}
// Why a weapon cannot follow it; empty when it can. A sharpest turn of zero is no limit.
inline std::string problem(const WeaponPath& p, const Shape& shape, int points, double range_nm, double sharpest_deg) {
    char text[96]{};
    if (points <= 0) return "cannot follow a plotted path";
    if (p.count > points) std::snprintf(text, sizeof(text), "follows at most %d waypoints", points);
    else if (range_nm > 0.0 && shape.length_nm > range_nm + 0.01) std::snprintf(text, sizeof(text), "cannot fly a path of %.1f nm, its range is %.1f nm", shape.length_nm, range_nm);
    else if (sharpest_deg > 0.0 && shape.sharpest_deg > sharpest_deg + 0.5) std::snprintf(text, sizeof(text), "cannot turn %.0f degrees at a waypoint, only %.0f", shape.sharpest_deg, sharpest_deg);
    return text;
}

} // namespace game_weapon_path
