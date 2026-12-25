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

// One burst's share of the three-minute figure for the band the target is in.
inline double gun_burst_damage(const std::vector<GunDamageBand>& bands, double range_nm, double reload_sec) {
    if (bands.empty() || !(reload_sec > 0.0)) return 0.0;
    const auto band = std::find_if(bands.begin(), bands.end(),
        [&](const GunDamageBand& b) { return range_nm <= b.to_nm; });
    return (band == bands.end() ? bands.back() : *band).damage_dp * reload_sec / GUN_TURN_SEC;
}

} // namespace game_damage
