#pragma once

#include "game_collision.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

// GR-072: torpedoes without a seeker (Harpoon V 10.2.1 to 10.2.3). A spread runs down one
// course and attacks every ship it draws level with, close enough to its middle.
namespace game_straight_torpedo {

inline constexpr int MAX_SPREAD = 6;
inline constexpr double HIT_CAP = 0.85;
inline constexpr double GYRO_OFFSET_DEG = 45.0;  // How far it can turn from the direction of its tube.
inline constexpr double TUBE_RELOAD_SEC = 180.0; // For each torpedo, when the record has none.
// PROVISIONAL.
inline constexpr double ARMING_NM = 0.2;         // Harmless until it has run this far.
inline constexpr double AUTOMATIC_RUN_NM = 4.0;  // Fired without an order only at a target it meets this soon.
inline constexpr double AUTOMATIC_TOLERANCE_NM = 0.25;

// How long the target looks to the torpedoes, compared with a medium ship seen from the side.
// size: 0 for class A to 6 for G. A slanting view makes it one step smaller, one from ahead or astern two.
inline double effective_length(int size, game_collision::Aspect aspect) {
    static constexpr double LENGTH[] = {2.0, 1.0, 0.5, 0.27};
    const int slant = aspect == game_collision::Aspect::Broad ? 0 : aspect == game_collision::Aspect::Quarter ? 1 : 2;
    return LENGTH[std::clamp((size <= 1 ? std::max(0, size) : size <= 3 ? 2 : 3) + slant, 0, 3)];
}

// Chance that at least `hits` of `spread` torpedoes hit, after a run in nautical miles. A curve
// fitted to the published tables: each torpedo by itself, and a little less for several at once.
inline double chance_of(int hits, int spread, double run_nm, double length) {
    if (hits < 1 || hits > spread) return 0.0;
    const double run = std::max(run_nm, 0.25), x = 0.21 * length * std::pow(run, -0.95) * std::exp(-0.06 * run);
    const double one = x / std::pow(1.0 + std::pow(x, 4.0), 0.25);
    double at_least = 0.0, ways = 1.0;
    for (int k = 0; k <= spread; ++k) {
        if (k >= hits) at_least += ways * std::pow(one, k) * std::pow(1.0 - one, spread - k);
        ways = ways * (spread - k) / (k + 1);
    }
    return std::min(HIT_CAP, at_least * std::pow(1.0 - 0.4 * (1.0 - one), hits - 1));
}
inline int hits(double roll, int spread, double run_nm, double length) {
    int count = 0;
    while (count < spread && roll < chance_of(count + 1, spread, run_nm, length)) ++count;
    return count;
}
// A ship that lies still counts as one row nearer in the tables.
inline double run_against(double run_nm, double target_kts) {
    return target_kts >= game_collision::STOPPED_KTS ? run_nm : run_nm <= 4.0 ? run_nm * 0.5 : run_nm - 2.0;
}

// The optional danger zone: how far to each side a ship is still attacked. Also a fitted curve.
inline double danger_nm(int spread, double run_nm) {
    return std::max(250.0, 71.0 * run_nm * (spread - 0.25)) / game_collision::YARDS_PER_NM;
}

} // namespace game_straight_torpedo
