#pragma once
#include <algorithm>
#include <cmath>

// GR-045: keeps a unit at a distance from others, on the side of them where it is.
namespace game_follow {

inline constexpr double MIN_NM = 0.5, MAX_NM = 50.0;
// Time in which a unit tries to make up what it is out of place. Provisional.
inline constexpr double SHIP_CLOSING_SEC = 240.0, AIRCRAFT_CLOSING_SEC = 60.0;
inline constexpr double SUBMARINE_CLOSING_KTS = 5.0; // More would be heard.

struct Motion { double x_nm = 0.0, y_nm = 0.0, east_kts = 0.0, north_kts = 0.0, course_deg = 0.0; };
struct Helm { double course_deg = 0.0, speed_kts = 0.0; };

inline Helm helm_for(double east, double north, double heading_deg, double max_kts) {
    const double speed = std::hypot(east, north);
    if (speed < 1.0) return {heading_deg, 0.0};
    // Whole degrees and half knots, so that small errors do not keep the helm busy.
    return {std::fmod(std::round(std::atan2(east, north) * 180.0 / 3.14159265358979323846) + 360.0, 360.0), std::min(std::round(speed * 2.0) / 2.0, max_kts)};
}

// GR-089: the place at a distance and bearing from the leader. Relative bearings turn with it.
inline Motion station(const Motion& leader, double distance_nm, double bearing_deg, bool relative) {
    const double bearing = (bearing_deg + (relative ? leader.course_deg : 0.0)) * 3.14159265358979323846 / 180.0;
    Motion place = leader;
    place.x_nm += std::sin(bearing) * distance_nm;
    place.y_nm += std::cos(bearing) * distance_nm;
    return place;
}

// Makes for a moving place and then keeps its course and speed.
inline Helm steer_to(double x_nm, double y_nm, double heading_deg, const Motion& place, double closing_sec,
                     double max_kts, double max_closing_kts = 1.0e9) {
    const double off_x = place.x_nm - x_nm, off_y = place.y_nm - y_nm, off = std::hypot(off_x, off_y);
    const double closing = std::min(off * 3600.0 / closing_sec, max_closing_kts);
    double east = place.east_kts, north = place.north_kts;
    if (off > 1.0e-6) { east += off_x / off * closing; north += off_y / off * closing; }
    return helm_for(east, north, heading_deg, max_kts);
}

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
    return helm_for(east, north, heading_deg, max_kts);
}

// GR-089. What the guide allows its escorts. Provisional.
inline constexpr double LEFT_BEHIND_KTS = 5.0; // Nobody waits for a ship that makes less.
inline constexpr double IN_STATION_NM = 0.25, WAIT_FULLY_NM = 1.0, WAIT_SHARE = 0.2;

// How fast the guide may go for one escort: as fast as it can go, and up to a fifth less while it
// has to catch up. One ahead of its place only has to slow down.
inline double guide_limit_kts(double escort_kts, double x_nm, double y_nm, const Motion& place) {
    const double off_x = place.x_nm - x_nm, off_y = place.y_nm - y_nm, off = std::hypot(off_x, off_y);
    const double course = place.course_deg * 3.14159265358979323846 / 180.0;
    const bool ahead = off_x * std::sin(course) + off_y * std::cos(course) < -0.7 * off;
    const double late = ahead ? 0.0 : std::clamp((off - IN_STATION_NM) / (WAIT_FULLY_NM - IN_STATION_NM), 0.0, 1.0);
    return std::max(LEFT_BEHIND_KTS, std::round(escort_kts * (1.0 - WAIT_SHARE * late) * 2.0) / 2.0);
}

// The same place counted from another guide: both places are given from the old one, whose course was
// `course_deg`.
struct Place { double nm = 0.0, deg = 0.0; bool relative = false; };
inline Place recount(const Place& escort, const Place& guide, double course_deg) {
    constexpr double DEG = 3.14159265358979323846 / 180.0;
    const auto bearing = [&](const Place& p) { return (p.deg + (p.relative ? course_deg : 0.0)) * DEG; };
    const double x = std::sin(bearing(escort)) * escort.nm - std::sin(bearing(guide)) * guide.nm;
    const double y = std::cos(bearing(escort)) * escort.nm - std::cos(bearing(guide)) * guide.nm;
    const double deg = std::hypot(x, y) > 1.0e-6 ? std::atan2(x, y) / DEG - (escort.relative ? course_deg : 0.0) : escort.deg;
    return {std::clamp(std::hypot(x, y), MIN_NM, MAX_NM), std::fmod(std::round(std::fmod(deg, 360.0)) + 720.0, 360.0), escort.relative};
}

} // namespace game_follow
