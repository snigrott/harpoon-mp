#pragma once
#include <algorithm>
#include <cmath>

// GR-045: keeps a unit at a distance from others, on the side of them where it is.
namespace game_follow {

inline constexpr double MIN_NM = 0.5, MAX_NM = 50.0;
// Time in which a unit tries to make up what it is out of place. Provisional.
inline constexpr double SHIP_CLOSING_SEC = 240.0, AIRCRAFT_CLOSING_SEC = 60.0;
inline constexpr double SUBMARINE_CLOSING_KTS = 5.0; // More would be heard.

struct Motion { double x_nm = 0.0, y_nm = 0.0, east_kts = 0.0, north_kts = 0.0; };
struct Helm { double course_deg = 0.0, speed_kts = 0.0; };

// `leader` is the middle of those followed, with their average motion.
inline Helm steer(double x_nm, double y_nm, double heading_deg, const Motion& leader, double distance_nm,
                  double closing_sec, double max_kts, double max_closing_kts = 1.0e9) {
    constexpr double DEG = 3.14159265358979323846 / 180.0;
    double away_x = x_nm - leader.x_nm, away_y = y_nm - leader.y_nm;
    const double range = std::hypot(away_x, away_y);
    if (range > 1.0e-6) { away_x /= range; away_y /= range; }
    else { away_x = -std::sin(heading_deg * DEG); away_y = -std::cos(heading_deg * DEG); }
    const double closing = std::clamp((distance_nm - range) * 3600.0 / closing_sec, -max_closing_kts, max_closing_kts);
    const double east = leader.east_kts + away_x * closing, north = leader.north_kts + away_y * closing;
    const double speed = std::hypot(east, north);
    if (speed < 1.0) return {heading_deg, 0.0};
    // Whole degrees and half knots, so that small errors do not keep the helm busy.
    return {std::fmod(std::round(std::atan2(east, north) / DEG) + 360.0, 360.0), std::min(std::round(speed * 2.0) / 2.0, max_kts)};
}

} // namespace game_follow
