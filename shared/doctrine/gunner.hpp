#pragma once
#include "../game_doctrine.hpp"
#include <cstdint>
#include <vector>

// GR-107: whom the gunner in a turret or at a hand-held gun fires at. Nothing here knows the game.
namespace doctrine {

struct InHisArc {          // Somebody to be fought, not a friend or a neutral, whom he sees and can reach.
    uint32_t id = 0;
    double range_m = 0.0;
    double nose_off_deg = 180.0; // How far that one's nose is from pointing at him.
};

// The nearest one. He defends his aircraft whatever his orders are: on Hold he fires only at one who attacks it.
inline uint32_t gunner_fires_at(const std::vector<InHisArc>& others, WeaponControlStatus orders, double attacks_within_deg) {
    const InHisArc* best = nullptr;
    for (const auto& o : others) {
        if (orders == WeaponControlStatus::Hold && o.nose_off_deg > attacks_within_deg) continue;
        if (!best || o.range_m < best->range_m) best = &o;
    }
    return best ? best->id : 0;
}

} // namespace doctrine
