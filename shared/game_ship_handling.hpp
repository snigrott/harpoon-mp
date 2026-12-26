#pragma once

#include "units.hpp"
#include <algorithm>
#include <array>
#include <cmath>

// GR-033: how ships and submarines gather way, slow down and turn. The rulebook
// gives steps for a three-minute turn (3.1.1-3.1.6); here they are rates, so the
// same change takes the same time but happens smoothly.
// Size classes count from 0 (A) to 5 (F and G), as in game_visual::size_class().
namespace game_ship_handling {

inline constexpr double TURN_SEC = 180.0;            // One Tactical Turn.
inline constexpr double YARD_M = 0.9144;
inline constexpr double ASTERN_SPEED = 0.5;          // Of top speed ahead, surface ships only.
inline constexpr double CRASH_STOP_BRAKING = 2.0;
inline constexpr double COASTING_BRAKING = 0.5;
inline constexpr double QUIET_ACCELERATION = 0.5;    // A submarine that must not be heard.
inline constexpr double EVASIVE_MIN_KTS = 20.0;
inline constexpr double EVASIVE_ADVANCE = 0.75;      // Distance made good while weaving.
inline constexpr double HEAVE_TO_KTS = 4.0;          // Bare steerageway, 3-5 knots.
inline constexpr double DISABLED_STEERING = 1.0 / 3.0; // 15 degrees where 45 were possible.
inline constexpr double HARD_RUDDER_JAM_CHANCE = 0.05;
inline constexpr double CRASH_STOP_DAMAGE_CHANCE = 0.05;
inline constexpr double UNJAM_CHANCE = 0.25;         // Each three minutes, for a jam caused by the helm.
inline constexpr double TOWED_LOSS_CHANCE = 0.5;     // Each three minutes going astern.
inline constexpr double TOWED_FOULS_CHANCE = 0.1;
inline constexpr double TURN_STEP_DEG = 45.0;        // Turned in each advance.
inline constexpr double WATERJET_STEP_DEG = 60.0;

struct Hull {
    int size = 2;
    bool merchant = false, controllable_pitch = false;
    double top_speed_kts = 0.0; // Undamaged.
    bool waterjet = false;
};

struct SpeedChange { double low = 0.0, high = 0.0, braking = 0.0; }; // Knots in three minutes.

inline SpeedChange speed_change(const Hull& hull) {
    const bool fast = hull.top_speed_kts >= 25.0;
    if (hull.merchant) {
        constexpr SpeedChange merchant[]{{4, 3, 8}, {6, 3, 10}, {8, 4, 12}, {12, 6, 15}};
        return merchant[hull.size <= 1 ? hull.size : hull.size <= 4 ? 2 : 3];
    }
    if (hull.size == 0) return fast ? SpeedChange{6, 3, 9} : SpeedChange{4, 2, 6};
    const bool quick = hull.controllable_pitch || hull.waterjet;
    if (hull.size == 1) return quick ? SpeedChange{15, 8, 18} : SpeedChange{10, 5, 12};
    if (hull.size <= 4) return quick ? SpeedChange{18, 9, 18} : SpeedChange{12, 6, 15};
    return fast || hull.waterjet ? SpeedChange{25, 12, 30} : SpeedChange{15, 8, 18};
}

struct Turning { double advance_yd = 0.0, speed_loss_kts = 0.0; }; // For each 45 degrees; 60 with waterjets.

inline Turning turning(Hull hull, bool submerged, bool hard) {
    if (hull.waterjet) hull.size = std::min(5, hull.size + 1); // Turns as one class smaller.
    if (submerged) return hard ? Turning{200, 2} : Turning{300, 1};
    if (hull.merchant) {
        constexpr Turning standard[]{{400, 4}, {300, 3}, {200, 2}, {100, 1}};
        constexpr Turning tight[]{{300, 5}, {200, 4}, {100, 3}, {50, 2}};
        const int row = hull.size == 0 ? 0 : hull.size <= 2 ? 1 : hull.size <= 4 ? 2 : 3;
        return hard ? tight[row] : standard[row];
    }
    constexpr Turning standard[]{{400, 2}, {300, 2}, {300, 1}, {200, 1}, {200, 1}, {100, 1}};
    constexpr Turning tight[]{{300, 3}, {200, 3}, {200, 2}, {100, 2}, {100, 2}, {50, 2}};
    Turning result = hard ? tight[hull.size] : standard[hull.size];
    if (hull.size == 5 && hull.top_speed_kts >= 25.0) result.speed_loss_kts *= 0.5;
    return result;
}

// Fastest speed the sea allows, from the undamaged top speed (3.1.5). A surfaced
// submarine counts one class larger. Nothing slows a submerged one.
inline double sea_limit_kts(const Hull& hull, bool submarine, bool submerged, int sea_state) {
    if (submerged) return hull.top_speed_kts;
    constexpr double fraction[7][5]{ // Sea state 3 to 9; classes A, B, C, D-E, F-G. Zero: heave to.
        {1, 1, 1, 1, 0.75}, {1, 1, 1, 0.75, 0.5}, {1, 1, 0.75, 0.5, 0.25}, {0.75, 0.75, 0.5, 0.5, 0},
        {0.5, 0.5, 0.5, 0.25, 0}, {0.25, 0.25, 0.25, 0, 0}, {0, 0, 0, 0, 0}};
    if (sea_state < 3) return hull.top_speed_kts;
    const int size = std::max(0, hull.size - (submarine ? 1 : 0));
    const double share = fraction[std::min(sea_state, 9) - 3][size <= 2 ? size : size <= 4 ? 3 : 4];
    return share > 0.0 ? hull.top_speed_kts * share : std::min(hull.top_speed_kts, HEAVE_TO_KTS);
}

// A ship that keeps going faster than the sea allows pounds (3.1.5). The rulebook
// names the damage but gives no chances, so these are provisional.
enum class Pounding { SonarDome, Steering, HullPlates };
inline constexpr double HEAVE_TO_MAX_KTS = 5.0;      // Faster than this, a ship that must heave to is lost.
inline bool must_heave_to(double top_speed_kts, double limit_kts) { return limit_kts <= HEAVE_TO_KTS && top_speed_kts > HEAVE_TO_KTS; }
// The chance of damage in three minutes: the part of top speed by which it is too fast.
inline double pounding_chance(double speed_kts, double limit_kts, double top_speed_kts) {
    return top_speed_kts > 0.0 ? std::clamp((speed_kts - limit_kts) / top_speed_kts, 0.0, 1.0) : 0.0;
}
inline Pounding pounding_damage(int d6) { return d6 <= 2 ? Pounding::SonarDome : d6 <= 4 ? Pounding::Steering : Pounding::HullPlates; }

struct Helm {
    double course_deg = 0.0;      // Ordered. Ignored while the rudder is jammed.
    double speed_kts = 0.0;       // Ordered; negative is astern.
    double limit_kts = 0.0;       // What damage and sea allow.
    bool hard = false, crash_stop = false, coasting = false, quiet = false, submerged = false;
    bool jammed = false, steering_disabled = false;
};

struct Motion {
    double heading_deg = 0.0;
    double speed_kts = 0.0;       // Negative is astern.
    int rudder = 0;               // -1 port, 0 amidships, 1 starboard.
};

inline double turn_between(double from_deg, double to_deg) { return std::remainder(to_deg - from_deg, 360.0); }

inline void advance(Motion& motion, const Hull& hull, const Helm& helm, double dt_sec) {
    if (dt_sec <= 0.0) return;
    // Turning: 45 degrees takes one advance, so the ship sails an arc.
    const double left = turn_between(motion.heading_deg, helm.course_deg);
    if (!helm.jammed) motion.rudder = std::abs(left) < 1e-6 ? 0 : left < 0.0 ? -1 : 1;
    double turned = 0.0;
    if (motion.rudder != 0) {
        const Turning rate = turning(hull, helm.submerged, helm.hard);
        const double step_deg = hull.waterjet && !helm.submerged ? WATERJET_STEP_DEG : TURN_STEP_DEG;
        double possible = step_deg * units::knots_to_mps(std::abs(motion.speed_kts)) * dt_sec / (rate.advance_yd * YARD_M);
        if (helm.steering_disabled) possible *= DISABLED_STEERING;
        turned = helm.jammed ? possible : std::min(possible, std::abs(left));
        if (!helm.jammed && turned == std::abs(left)) {
            motion.heading_deg = helm.course_deg;
            motion.rudder = 0;
        } else {
            motion.heading_deg = std::fmod(motion.heading_deg + motion.rudder * turned + 360.0, 360.0);
        }
        // The table's loss applies at top speed. Drag falls with speed, so a ship
        // that keeps circling settles near half of it instead of stopping.
        const double share = hull.top_speed_kts > 0.0 ? std::min(1.0, std::abs(motion.speed_kts) / hull.top_speed_kts) : 0.0;
        const double loss = rate.speed_loss_kts * turned / step_deg * share;
        motion.speed_kts -= std::copysign(std::min(loss, std::abs(motion.speed_kts)), motion.speed_kts);
    }

    const double wanted = helm.coasting || helm.crash_stop ? 0.0
        : std::clamp(helm.speed_kts, -helm.limit_kts, helm.limit_kts);
    const SpeedChange table = speed_change(hull);
    const double now = motion.speed_kts;
    if (now == wanted) return;
    const bool braking = now != 0.0 && (wanted * now <= 0.0 || std::abs(wanted) < std::abs(now));
    double rate = 0.0;
    if (braking) {
        rate = table.braking * (helm.crash_stop ? CRASH_STOP_BRAKING : helm.coasting ? COASTING_BRAKING : 1.0);
    } else {
        rate = std::abs(now) < 0.75 * hull.top_speed_kts ? table.low : table.high;
        if (wanted < 0.0) rate *= 0.5;
        if (turned > 0.0) rate *= 0.5;
    }
    if (helm.quiet) rate *= QUIET_ACCELERATION;
    const double step = rate / TURN_SEC * dt_sec;
    // Passing through zero ends the braking; the engines then start the other way.
    const double goal = braking && wanted * now < 0.0 ? 0.0 : wanted;
    motion.speed_kts = now + std::clamp(goal - now, -step, step);
}

inline bool can_evade(int size) { return size >= 1; } // Class A is too clumsy.

// Gunnery modifiers for evasive steering (8.3), in steps of the hit chance.
inline int evasive_target_steps(int size) { return size <= 1 ? 2 : size <= 3 ? 4 : 6; }
inline constexpr int EVASIVE_SHOOTER_STEPS = 3;
inline constexpr double LIGHT_GUN_MM = 65.0; // Light guns ignore evasive steering both ways.

} // namespace game_ship_handling
