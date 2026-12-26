#pragma once

#include <algorithm>
#include <cmath>

// GR-035: collisions between ships that pass too close (Harpoon V 3.3).
namespace game_collision {

inline constexpr double YARDS_PER_NM = 2025.3718;
inline constexpr int COLLISION_TOTAL = 16; // 2D10 and modifiers.
inline constexpr double BOW_DAMAGE_SPEED = 0.75;

// Size classes count from 0 (A) to 5 (F and G).
inline double distance_nm(int size_a, int size_b) {
    return (size_a >= 5 || size_b >= 5 ? 100.0 : 250.0) / YARDS_PER_NM;
}

struct Vessel {
    int size = 2;
    double speed_kts = 0.0;
    double course_deg = 0.0;
    double bearing_deg = 0.0; // To the other vessel.
    double hull_dp = 0.0;     // Original damage points.
    bool merchant = false, bridge_out = false, rudder_out = false;
};

// Ships in company have little time to react when one of them suddenly slows or loses its rudder.
inline constexpr double CASUALTY_SEC = 180.0;
inline bool in_company(double course_a, double speed_a, double course_b, double speed_b) {
    return std::abs(std::remainder(course_a - course_b, 360.0)) <= 15.0 && std::abs(speed_a - speed_b) <= 3.0;
}

inline int modifiers(const Vessel& a, const Vessel& b, double visibility_pct, bool casualty_in_formation = false) {
    int total = (visibility_pct < 20.0 ? 2 : 0) + (casualty_in_formation ? 2 : 0);
    for (const Vessel* v : {&a, &b})
        total += (v->bridge_out ? 2 : 0) + (v->rudder_out ? 2 : 0) + (v->size >= 3 ? -1 : v->size == 0 ? 1 : 0) + (v->speed_kts > 20.0 ? 1 : 0);
    return total;
}

// GR-039: one vessel means to hit the other (Harpoon V 3.3.1). The rammer
// cannot try at all without a working bridge.
inline constexpr double STOPPED_KTS = 0.5;
inline constexpr double BREAK_FREE_SEC = 180.0; // Backing down this long pulls joined ships apart.

inline int ram_modifiers(const Vessel& rammer, const Vessel& target, bool target_submerged) {
    int total = 2 + (target_submerged ? 1 : 0) - (rammer.rudder_out ? 6 : 0);
    if (target.speed_kts < STOPPED_KTS) return total + 4;
    total += (target.bridge_out ? 2 : 0) + (target.rudder_out ? 2 : 0);
    if (rammer.speed_kts <= 0.0) return total - 4;
    // The rulebook's steps: the next higher listed ratio applies.
    const double ratio = target.speed_kts / rammer.speed_kts;
    return total + (ratio <= 0.10 ? 4 : std::max(-4, 4 - static_cast<int>(std::ceil(ratio * 4.0 - 1e-9))));
}

enum class Aspect { Narrow, Quarter, Broad };
inline double off_bow(const Vessel& v) { return std::abs(std::remainder(v.bearing_deg - v.course_deg, 360.0)); }
inline Aspect aspect(const Vessel& v) {
    const double off = off_bow(v), side = std::min(off, 180.0 - off);
    return side <= 20.0 ? Aspect::Narrow : side < 60.0 ? Aspect::Quarter : Aspect::Broad;
}

struct Result {
    double damage_a = 0.0, damage_b = 0.0;       // Suffered by each.
    double speed_a = 1.0, speed_b = 1.0;         // Share of speed kept.
    bool bow_a = false, bow_b = false;           // Struck with the bow, which stays damaged.
    bool locked = false;                         // Both come to a stop together.
};

// percent_a and percent_b: 3D10 rolled for what each inflicts.
inline Result resolve(const Vessel& a, const Vessel& b, int percent_a, int percent_b) {
    Result result;
    const Aspect side_a = aspect(a), side_b = aspect(b);
    result.bow_a = side_a == Aspect::Narrow && off_bow(a) <= 90.0 && side_b == Aspect::Broad;
    result.bow_b = side_b == Aspect::Narrow && off_bow(b) <= 90.0 && side_a == Aspect::Broad;
    const bool quarter = !result.bow_a && !result.bow_b && (side_a == Aspect::Quarter || side_b == Aspect::Quarter);
    const bool meeting = std::abs(std::remainder(a.course_deg - b.course_deg, 360.0)) > 90.0;
    double relative = meeting ? a.speed_kts + b.speed_kts : std::abs(a.speed_kts - b.speed_kts);
    if (quarter) relative *= 0.75;
    if (result.bow_a) relative = a.speed_kts;
    if (result.bow_b) relative = b.speed_kts;
    const double extra = std::floor(relative / 5.0);
    const auto inflicts = [&](const Vessel& v, int percent) {
        return v.hull_dp * (v.merchant ? 2.0 : 1.0) * (percent + extra) / 100.0; };
    result.damage_b = inflicts(a, percent_a);
    result.damage_a = inflicts(b, percent_b);
    if (result.bow_a || result.bow_b) {
        (result.bow_a ? result.damage_a : result.damage_b) *= 0.5;
        result.locked = true;
    } else if (quarter) {
        const auto kept = [](int own, int other) {
            const int larger = own - other; // Positive when the other vessel is larger.
            return 1.0 - std::clamp(0.25 + (larger > 0 ? 0.25 * larger : -0.25 * (-larger / 2)), 0.0, 1.0); };
        result.speed_a = kept(a.size, b.size);
        result.speed_b = kept(b.size, a.size);
    } else {
        result.damage_a *= 0.5;
        result.damage_b *= 0.5;
    }
    return result;
}

} // namespace game_collision
