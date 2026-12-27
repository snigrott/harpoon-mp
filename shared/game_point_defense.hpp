#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

// GR-058: guns against missiles close in (Harpoon V 8.1.3-8.1.5).
namespace game_point_defense {

inline constexpr double BAND_NM = 4.0;
inline constexpr double WINDOW_SEC = 30.0;  // One increment of missile movement.
inline constexpr double NEXT_SHOT_SEC = 3.0; // PROVISIONAL: an autonomous gun turns to its second target.
inline constexpr double LIGHT_GUN_MM = 65.0;
inline constexpr double HEAVY_FIRE_SEC = 10.0; // PROVISIONAL: how long a larger gun fires at one missile.

enum class Maneuver { Unknown, None, Weaving };

struct Target {
    double speed_kts = 0.0;
    double altitude_m = 0.0;
    int signature = 3;     // 0 Large to 4 Stealthy.
    Maneuver maneuver = Maneuver::Unknown;
    bool popped_up = false;
};

inline double modifier(const Target& target, bool sea_skimmer_capable, double very_low_m) {
    constexpr double by_signature[]{1.0, 0.0, 0.0, -1.0, -2.0};
    const double v = target.speed_kts;
    double result = by_signature[std::clamp(target.signature, 0, 4)];
    result += v <= 250.0 ? 2.0 : v <= 500.0 ? 1.0 : v <= 750.0 ? 0.0 : v <= 1525.0 ? -1.0 : v <= 2300.0 ? -2.0 : v <= 3075.0 ? -4.0 : -6.0;
    // A missile that pops up crosses the gunner's line of sight.
    result += target.popped_up ? -4.0 : target.maneuver == Maneuver::Weaving ? -1.0 : target.maneuver == Maneuver::None ? 2.0 : 0.0;
    if (!sea_skimmer_capable && target.altitude_m <= very_low_m) result -= 3.0;
    return result;
}

// Antiair Gun Hit Chance table, strengths 0.1 to 10.6. Nothing left, no chance.
inline double hit_chance(double strength) {
    static constexpr double table[] = {
        .06,.09,.12,.14,.16,.17,.19,.21,.22,.23,.25,.26,.27,.28,.29,.31,.32,.33,.34,.35,
        .36,.37,.38,.39,.39,.40,.41,.42,.43,.44,.45,.45,.46,.47,.48,.49,.49,.50,.51,.52,
        .52,.53,.54,.54,.55,.56,.57,.57,.58,.59,.59,.60,.61,.61,.62,.62,.63,.64,.64,.65,
        .66,.66,.67,.67,.68,.69,.69,.70,.70,.71,.72,.72,.73,.73,.74,.74,.75,.76,.76,.77,
        .77,.78,.78,.79,.79,.80,.80,.81,.81,.82,.82,.83,.83,.84,.84,.85,.86,.86,.87,.87,
        .88,.88,.88,.89,.89,.90
    };
    const long tenth = std::lround(strength * 10.0);
    return tenth <= 0 ? 0.0 : table[std::min(tenth, 106L) - 1];
}

// Percent chance that fragments of a missile destroyed this close hit its target.
// caliber_mm is zero for a surface-to-air missile.
inline int debris_pct(double caliber_mm, double missile_kts) {
    constexpr int table[4][3]{{10, 50, 90}, {0, 40, 70}, {0, 10, 20}, {0, 10, 30}};
    const int row = caliber_mm <= 0.0 ? 3 : caliber_mm <= 30.0 ? 0 : caliber_mm <= LIGHT_GUN_MM ? 1 : 2;
    return table[row][missile_kts <= 750.0 ? 0 : missile_kts <= 1525.0 ? 1 : 2];
}

// When one gun or director last fired. It has a limited number of shots in any 30 seconds.
struct Shots {
    double last_sec = -1.0e9, before_sec = -1.0e9;
    bool ready(double now_sec, bool autonomous) const {
        return autonomous ? now_sec + 1e-9 >= last_sec + NEXT_SHOT_SEC && now_sec + 1e-9 >= before_sec + WINDOW_SEC
                          : now_sec + 1e-9 >= last_sec + WINDOW_SEC;
    }
    void fire(double now_sec) { before_sec = last_sec; last_sec = now_sec; }
};

// Rounds fired at one missile.
inline int rounds(double caliber_mm, int per_salvo, double reload_sec) {
    if (caliber_mm <= LIGHT_GUN_MM || reload_sec <= 0.0) return per_salvo;
    return per_salvo * std::max(1, static_cast<int>(std::ceil(HEAVY_FIRE_SEC / reload_sec)));
}

} // namespace game_point_defense
