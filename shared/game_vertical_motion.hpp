#pragma once

#include "game_sensor_environment.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

// GR-018: climb, dive and level-off for aircraft and submarines. Elevation is
// metres relative to mean sea level: altitude is positive, depth is negative.
// Nothing here depends on a named platform; limits come from the catalogue.
namespace game_vertical_motion {

inline constexpr double SURFACED_DEPTH_M = 3.0;      // Shallower than this is surfaced.
inline constexpr double PERISCOPE_DEPTH_M = 18.0;    // Ordered by the "periscope" preset.
inline constexpr double PERISCOPE_LIMIT_M = 25.0;    // Harpoon V 3.2.1 periscope/snorkel band.
inline constexpr double MAX_MAST_SPEED_KTS = 15.0;   // Harpoon V 3.2.1.
inline constexpr double VERY_LOW_ALTITUDE_M = 30.0;  // Harpoon V 4.5: sea-skimming flight.
inline constexpr double MAX_MISSILE_LAUNCH_DEPTH_M = 50.0; // Shallow band, Harpoon V 3.2.1.
// Harpoon V 10.3: a submerged boat fires missiles only between these speeds.
inline constexpr double MIN_MISSILE_LAUNCH_KTS = 3.0, MAX_MISSILE_LAUNCH_KTS = 10.0;
inline constexpr bool missile_launch_speed(double kts) { return kts > MIN_MISSILE_LAUNCH_KTS - 0.1 && kts < MAX_MISSILE_LAUNCH_KTS + 0.1; } // An ordered 3 or 10 counts.
// Harpoon V 3.2.1: flooding or blowing the tanks takes one Tactical Turn each way.
inline constexpr double TANKS_SEC = 180.0;
inline constexpr double CRASH_DIVE_DEPTH_M = 51.0;   // Intermediate I, reached in one turn (3.2.3).
inline constexpr double DEFAULT_SUBMERGED_DEPTH_M = 60.0;
inline constexpr double DEFAULT_MAX_DEPTH_M = 300.0; // Used when the catalogue has none.
inline constexpr double DEFAULT_CEILING_M = 3000.0;
inline constexpr double DEFAULT_CLIMB_MPS = 7.0;
inline constexpr double MIN_FLIGHT_ALTITUDE_M = 15.0; // Landing is not modelled.

struct Limits {
    bool controllable = false;
    double min_elevation_m = 0.0;
    double max_elevation_m = 0.0;
    double climb_mps = 0.0;
    double descent_mps = 0.0;
    double acceleration_mps2 = 0.0;
};

inline Limits submarine_limits(double max_depth_m) {
    // The rates here are caps; forward speed sets the usual limit below.
    return {true, -max_depth_m, 0.0, 4.5, 4.5, 0.1};
}
inline Limits aircraft_limits(double ceiling_m, double climb_mps) {
    return {true, MIN_FLIGHT_ALTITUDE_M, ceiling_m, climb_mps, climb_mps * 1.5, 2.0};
}

// GR-035: the deepest a submarine can go where the water is this deep. It needs
// 36 m to dive at all, a very small one 18 m (3.2.1). The room left under the
// keel, two fifths of that, is provisional. Zero depth of water means unknown.
inline double deepest_above_bottom(double water_depth_m, bool very_small) {
    if (water_depth_m <= 0.0) return std::numeric_limits<double>::infinity();
    const double needed = very_small ? 18.0 : 36.0;
    return water_depth_m < needed ? 0.0 : water_depth_m - needed * 0.4;
}

// An emergency blow lifts the boat as if it were one speed step (10 kt) faster.
// From 31 kt drag allows no more (3.2.1).
inline double blow_speed_kts(double speed_kts) { return speed_kts >= 31.0 ? speed_kts : std::min(31.0, speed_kts + 10.0); }

inline OperatingDomain domain_at_depth(double depth_m) {
    return depth_m < SURFACED_DEPTH_M ? OperatingDomain::Surface :
        depth_m <= PERISCOPE_LIMIT_M ? OperatingDomain::Periscope : OperatingDomain::Submerged;
}

inline double elevation_m(const GameVerticalState& state) {
    return state.domain == OperatingDomain::Air ? state.altitude_m.value_or(0.0) : -state.depth_m;
}

// A submarine planes up or down at about 12 degrees, so its vertical speed
// follows from forward speed. This matches the Harpoon V 3.2.1 depth-change
// table at 5-30 knots. Ballast alone still moves it slowly.
inline double max_vertical_speed(const GameVerticalState& state, const Limits& limits,
                                 double speed_mps, bool up) {
    const double cap = up ? limits.climb_mps : limits.descent_mps;
    if (state.domain == OperatingDomain::Air) return cap;
    constexpr double SIN_MAX_PITCH = 0.20791169081775934;
    constexpr double BALLAST_MPS = 0.3;
    return std::min(cap, std::max(BALLAST_MPS, speed_mps * SIN_MAX_PITCH));
}

// Constant-acceleration approach to the ordered elevation, braking in time to
// level off on it. Does nothing until an order has been given.
inline void advance(GameVerticalState& state, const Limits& limits, double speed_mps, double dt_sec,
                    bool hurry = false) {
    if (!limits.controllable || !state.ordered_elevation_m || dt_sec <= 0.0) return;
    const double target = std::clamp(*state.ordered_elevation_m,
        limits.min_elevation_m, limits.max_elevation_m);
    const double current = elevation_m(state);
    const double error = target - current;
    const double braking = std::sqrt(2.0 * 0.8 * limits.acceleration_mps2 * std::abs(error));
    double fastest = max_vertical_speed(state, limits, speed_mps, error > 0.0);
    // GR-037: a boat stays awash while its tanks flood, and comes up slowly from
    // periscope depth. An emergency blow or a crash dive does not wait.
    if (state.domain != OperatingDomain::Air && !hurry) {
        if (error < 0.0 && state.depth_m < SURFACED_DEPTH_M) fastest = SURFACED_DEPTH_M / TANKS_SEC;
        else if (error > 0.0 && target > -SURFACED_DEPTH_M && state.depth_m <= PERISCOPE_LIMIT_M)
            fastest = std::min(fastest, PERISCOPE_DEPTH_M / TANKS_SEC);
    }
    const double wanted = std::copysign(std::min(braking, fastest), error);
    const double change = limits.acceleration_mps2 * dt_sec;
    state.vertical_rate_mps += std::clamp(wanted - state.vertical_rate_mps, -change, change);
    double next = current + state.vertical_rate_mps * dt_sec;
    if (error == 0.0 || (next - target) * error >= 0.0) {
        next = target;
        state.vertical_rate_mps = 0.0;
    }
    // Where the sea gets shallower a boat can be below its limit; it rises, and does not jump.
    next = std::clamp(next, std::min(current, limits.min_elevation_m), limits.max_elevation_m);
    if (state.domain == OperatingDomain::Air) {
        state.altitude_m = next;
        return;
    }
    state.depth_m = std::max(0.0, -next);
    state.domain = domain_at_depth(state.depth_m);
    if (state.domain != OperatingDomain::Periscope) state.em_mast_deployed = state.snorkel_deployed = false;
}

inline constexpr double TORPEDO_RUN_DEPTH_M = 20.0; // Provisional.

// A torpedo changes depth at up to 30 degrees to reach its target.
inline void advance_torpedo(GameVerticalState& state, double wanted_depth_m, double speed_mps, double dt_sec) {
    const double step = std::max(0.0, speed_mps * 0.5 * dt_sec);
    state.depth_m += std::clamp(std::max(0.0, wanted_depth_m) - state.depth_m, -step, step);
}

// Missiles climb at up to 30 degrees and dive at up to 45, steeper only when
// that is needed to reach the target. seconds_to_impact < 0 means no target.
inline void advance_missile(GameVerticalState& state, double speed_mps, double dt_sec,
                            double seconds_to_impact) {
    if (!state.ordered_elevation_m || !state.altitude_m || dt_sec <= 0.0) return;
    const double error = *state.ordered_elevation_m - *state.altitude_m;
    double rate = speed_mps * (error > 0.0 ? 0.5 : 0.70710678118654752);
    if (seconds_to_impact >= 0.0)
        rate = std::max(rate, std::abs(error) / std::max(seconds_to_impact, dt_sec));
    const double step = std::clamp(error, -rate * dt_sec, rate * dt_sec);
    state.vertical_rate_mps = step / dt_sec;
    state.altitude_m = *state.altitude_m + step;
}

} // namespace game_vertical_motion
