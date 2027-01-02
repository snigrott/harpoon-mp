#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

// GR-026: Harpoon V damage points (sections 8.3 and 14.1).
namespace game_damage {

// Published gun damage is for one Tactical Turn of continuous fire.
inline constexpr double GUN_TURN_SEC = 180.0;
// With this much of the hull left or less, weapons are out and a submarine must surface.
inline constexpr double MASSIVE_DAMAGE_REMAINING = 0.25;

struct GunDamageBand { double to_nm = 0.0; double damage_dp = 0.0; };

// Damage points that must be lost to reach a breakpoint, rounded as the published tables are.
inline int breakpoint_dp(int original_dp, double fraction) {
    return static_cast<int>(std::lround(original_dp * fraction));
}

// Share of the original top speed left after losing this many points.
inline double speed_fraction(int original_dp, int lost_dp) {
    if (original_dp <= 0) return 1.0;
    if (lost_dp >= breakpoint_dp(original_dp, 0.90)) return 0.0;
    if (lost_dp >= breakpoint_dp(original_dp, 0.75)) return 0.25;
    if (lost_dp >= breakpoint_dp(original_dp, 0.50)) return 0.50;
    if (lost_dp >= breakpoint_dp(original_dp, 0.25)) return 0.75;
    return 1.0;
}

// A single hit this large, against the original points, may sink the ship outright.
inline constexpr double TORPEDO_KEEL_BREAK = 0.8;
inline constexpr double MISSILE_KEEL_BREAK = 0.4;
inline bool can_break_keel(int original_dp, double hit_dp) {
    return original_dp > 0 && hit_dp >= original_dp * 0.6;
}

inline bool massive_damage(int original_dp, int remaining_dp) {
    return original_dp > 0 && remaining_dp <= original_dp * MASSIVE_DAMAGE_REMAINING;
}

// Real-time bridge casualty adaptation. A degraded bridge acknowledges a new
// heading after a delay; subsequent orders replace the pending course without
// restarting the clock. Navigation safety and a crash stop bypass this queue.
inline constexpr double DEGRADED_HELM_SEC = 120.0;
struct HelmDelay {
    double held_deg = 0.0;
    double ready_sec = -1.0;
    bool initialized = false;
    double course(double current, double requested, double now) {
        if (!initialized) { held_deg = current; initialized = true; }
        if (std::abs(std::remainder(requested - held_deg, 360.0)) < 1.0) {
            ready_sec = -1.0;
            return held_deg;
        }
        if (ready_sec < 0.0) ready_sec = now + DEGRADED_HELM_SEC;
        if (now >= ready_sec) { held_deg = requested; ready_sec = -1.0; }
        return held_deg;
    }
};

inline int damaged_signature_step(bool reduced_signature, int dp, int max_dp) {
    // Preserve catalogue signature; combat damage to a low-observable surface
    // hull is an environmental detection modifier, not a change of platform class.
    return reduced_signature && max_dp > 0 && dp < max_dp ? 1 : 0;
}

// Harpoon-MP campaign repairs: one repair team undertakes one equipment
// job at a time. A new casualty or renewed fire resets the quiet clock.
inline constexpr double REPAIR_INTERVAL_SEC = 2.0 * 3600.0;
inline bool repair_ready(double now, double& next, bool quiet, bool work, double integrity) {
    if (!work || !quiet) { next = -1.0; return false; }
    const double interval = REPAIR_INTERVAL_SEC / std::clamp(integrity, 0.25, 1.0);
    if (next < 0.0) { next = now + interval; return false; }
    if (now < next) return false;
    next = now + interval;
    return true;
}

// Small, open hulls have less reserve buoyancy than compartmented ships.
inline bool small_craft(double tonnes, bool submarine) { return !submarine && tonnes > 0.0 && tonnes <= 100.0; }
inline double small_craft_flood_limit(double tonnes) { return tonnes <= 20.0 ? 8.0 : 14.0; }
inline double afloat_sec(int roll, double flooding_pct) {
    return std::clamp(1200.0 + 180.0 * std::clamp(roll, 1, 6) - 30.0 * flooding_pct, 180.0, 2400.0);
}

// Scenario-authored special effects, independent of the damage tables.
inline double grounded_damage(double points, bool grounded) { return grounded ? points * 0.6 : points; }
inline int fragment_credit(double& credit, double effort) {
    credit += std::max(0.0, effort);
    const int hits = static_cast<int>(std::min(20.0, std::floor(credit)));
    credit = std::max(0.0, credit - hits);
    return hits;
}
// One burst's share of the three-minute figure for the band the target is in.
inline double gun_burst_damage(const std::vector<GunDamageBand>& bands, double range_nm, double reload_sec) {
    if (bands.empty() || !(reload_sec > 0.0)) return 0.0;
    const auto band = std::find_if(bands.begin(), bands.end(),
        [&](const GunDamageBand& b) { return range_nm <= b.to_nm; });
    return (band == bands.end() ? bands.back() : *band).damage_dp * reload_sec / GUN_TURN_SEC;
}

} // namespace game_damage
