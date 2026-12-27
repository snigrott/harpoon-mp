#pragma once

#include <algorithm>
#include <cmath>

// GR-059: does a radar-guided missile hit the ship it has locked (Harpoon V 8.4.1)?
// The formula is this project's own, fitted to the rulebook's results.
namespace game_countermeasures {

inline constexpr int DEFAULT_GENERATION = 2; // PROVISIONAL: a ship with decoys and no other data.
inline constexpr int DEFAULT_SEEKER = 3;

// signature: 0 Large to 4 Stealthy. Generations: 1 to 4.
inline double hit_chance(int signature, int seeker, int ship, bool jammer, bool decoys) {
    constexpr double base[]{0.65, 0.75, 0.80, 0.85};
    constexpr double size[]{0.528, 0.972, 1.858, 2.879, 4.137};     // Small ships hide better behind decoys.
    constexpr double strength[]{0.302, 0.482, 0.638, 1.258};
    constexpr double resistance[]{1.0, 0.92, 0.74, 0.51};           // Better seekers are fooled less.
    const int s = std::clamp(seeker, 1, 4) - 1, e = std::clamp(ship, 1, 4) - 1;
    // A seeker newer than the jammer homes on it instead, decoys or not.
    const bool homes_on_jammer = jammer && e < s;
    if (homes_on_jammer || (!jammer && !decoys)) return base[s];
    const double loss = 0.563 * (1.0 - std::exp(-std::pow(size[std::clamp(signature, 0, 4)] * strength[e], 1.085))) * resistance[s];
    const double decoyed = std::max(0.0, base[s] - loss), jammed = std::max(0.0, base[s] - 0.7 * loss);
    return !jammer ? decoyed : !decoys ? jammed : decoyed * jammed / base[s];
}

} // namespace game_countermeasures
