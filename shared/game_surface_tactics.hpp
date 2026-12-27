#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// GR-075: how a ship without anti-ship missiles fights another. The captain of either side
// uses it, and nothing in it knows a side, a navy or a scenario. All figures PROVISIONAL.
namespace game_surface_tactics {

enum class Aggressiveness : uint8_t { Cautious = 0, Normal = 1, Press = 2 }; // In the order of the doctrine setting.

inline constexpr double GUN_SHARE_NORMAL = 0.6;  // Part of the longest gun's range at which to fight.
inline constexpr double GUN_SHARE_PRESS = 0.4;
inline constexpr double LIGHT_GUN_NM = 12.0;     // Ships whose guns reach less far live by their torpedoes.
inline constexpr double TORPEDO_NM = 3.0;        // Where their spreads are worth firing.
inline constexpr double TORPEDO_NORMAL_NM = 3.6;
inline constexpr double APPROACH_DEG = 40.0;     // Off the line to the enemy while closing, so that the guns aft bear too.
inline constexpr double FIGHTING_KTS = 25.0;

struct Ship {
    double heading_deg = 0.0;
    double gun_range_nm = 0.0;      // Of its longest gun with ammunition.
    bool torpedoes_ready = false;   // Unguided ones, loaded now.
    double largest_share = 1.0;     // Of a weapon's range that the rules allow.
};
struct Plan { double distance_nm = 0.0; bool torpedo_run = false; };

// Where to fight from. Zero: it has nothing to fight with.
inline Plan plan(const Ship& ship, Aggressiveness how) {
    if (how == Aggressiveness::Cautious) return {};
    const bool press = how == Aggressiveness::Press;
    if (ship.torpedoes_ready && ship.gun_range_nm < LIGHT_GUN_NM) return {press ? TORPEDO_NM : TORPEDO_NORMAL_NM, true};
    return {ship.gun_range_nm * std::min(press ? GUN_SHARE_PRESS : GUN_SHARE_NORMAL, ship.largest_share), false};
}

inline double wrap(double course) { course = std::fmod(course, 360.0); return course < 0.0 ? course + 360.0 : course; }

// The course for it. The ship stays on the side of the enemy's bearing it is already on, so it
// does not swing its guns from one side to the other. ahead_deg: where to meet the enemy.
inline double course(const Ship& ship, const Plan& plan, double bearing_deg, double ahead_deg, double range_nm) {
    const double side = std::remainder(ship.heading_deg - bearing_deg, 360.0) >= 0.0 ? 1.0 : -1.0;
    if (range_nm > plan.distance_nm * 1.1) {
        // Out of its own range, or on a torpedo run, it goes straight in.
        if (plan.torpedo_run || range_nm > ship.gun_range_nm * ship.largest_share) return wrap(ahead_deg);
        return wrap(ahead_deg + side * APPROACH_DEG);
    }
    return wrap(bearing_deg + side * (range_nm < plan.distance_nm * 0.7 ? 115.0 : 90.0)); // Broadside; opens a little when too close.
}

// A ship that is hit goes on fighting, down to its "withdraw below"; a cautious one runs at once.
inline bool runs_when_hit(Aggressiveness how) { return how == Aggressiveness::Cautious; }
// Missiles still in the air: only a ship that presses the attack ignores them.
inline bool runs_from_missiles(Aggressiveness how) { return how != Aggressiveness::Press; }

} // namespace game_surface_tactics
