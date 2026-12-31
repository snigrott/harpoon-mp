#pragma once

#include "geo.hpp"
#include "game_flight.hpp"
#include "game_missile_guidance.hpp"
#include <algorithm>
#include <cmath>

// GR-054: how far a missile fired at an aircraft or another missile flies, and
// from how far away it may be fired. Both depend on what the launching side
// knows, so the client can work them out as well.
namespace game_missile_reach {

inline constexpr double SLOW_LAUNCH_KTS = 330.0, FAST_LAUNCH_KTS = 860.0;       // Harpoon V 9.5.2.
inline constexpr double CLOSING_KTS = 501.0, FAST_CLOSING_KTS = 2001.0;         // 4.10.2 and the SAM range check.
inline constexpr double AIR_CONE_DEG = 45.0, SHIP_CONE_DEG = 20.0;

struct Shooter { double x_nm = 0.0, y_nm = 0.0, speed_kts = 0.0, altitude_m = 0.0; bool airborne = false; };
struct Target { double x_nm = 0.0, y_nm = 0.0, heading_deg = 0.0, speed_kts = 0.0; bool motion_known = false; };

// How far it flies, as a share of the listed range. Ships and land bases always get all of it.
inline double run_factor(const Shooter& from) {
    if (!from.airborne) return 1.0;
    double factor = from.altitude_m <= game_flight::LOW_M ? 0.5 : 1.0;
    if (from.speed_kts < SLOW_LAUNCH_KTS) factor *= 0.5;
    else if (from.speed_kts > FAST_LAUNCH_KTS && from.altitude_m > game_flight::MEDIUM_M) factor *= 1.5;
    return factor;
}

// The farthest at which it may be fired at this target, when it flies run_nm. A target that comes
// closer may be fired at sooner, but only if the missile meets it before the end of its run.
inline double launch_limit_nm(const Shooter& from, const Target& target, double run_nm, double missile_kts) {
    if (!target.motion_known || target.speed_kts <= 0.0 || run_nm <= 0.0 || missile_kts <= 0.0) return run_nm;
    const auto there = geo::offset(from, target);
    const double range = there.nm();
    if (range < 1e-6) return run_nm;
    const double off_deg = std::abs(std::remainder(target.heading_deg - geo::bearing(target, from), 360.0)); // Zero: straight at us.
    if (from.airborne && off_deg >= 180.0 - AIR_CONE_DEG) return run_nm * 0.5;
    if (off_deg > (from.airborne ? AIR_CONE_DEG : SHIP_CONE_DEG)) return run_nm;
    const double closing = target.speed_kts + (from.airborne ? from.speed_kts : 0.0);
    const double factor = closing >= FAST_CLOSING_KTS ? 2.0 : closing >= CLOSING_KTS ? 1.5 : 1.0;
    const double seconds = game_missile_guidance::intercept_seconds(there.east, there.north, target.heading_deg, target.speed_kts, missile_kts);
    if (seconds <= 0.0) return run_nm;
    return std::clamp(run_nm * range / (missile_kts * seconds / 3600.0), run_nm, run_nm * factor);
}

} // namespace game_missile_reach
