#pragma once
#include "../game_hailing.hpp"
#include "../game_auto_classification.hpp"
#include "assess.hpp"

// GR-102: what a unit does that is asked by radio who it is, and what its answer is worth.
namespace doctrine {

struct Asked {
    bool civilian = false;
    bool knows_of_fight = false; // Somebody has fired between its side and the one that asks, and it has heard of it.
    game_hailing::Answer orders = game_hailing::Answer::Truth; // Its rules of engagement.
    double roll = 0.0;           // From 0 to 1.
    bool below = false;          // A submarine that is not on the surface: a word would betray it.
    bool hides = false;          // GR-097: a ship whose orders are to pass for a merchant.
};

// Before the first shot as ordered. Afterwards nobody lies, and hardly anybody says anything.
inline game_hailing::Answer answers(const Asked& unit, double answers_in_a_fight) {
    using game_hailing::Answer;
    if (unit.below) return Answer::Silence;
    if (unit.civilian) return Answer::Truth;
    if (!unit.knows_of_fight) return unit.hides && unit.orders == Answer::Truth ? Answer::Silence : unit.orders;
    return unit.orders != Answer::Silence && unit.roll < answers_in_a_fight ? Answer::Truth : Answer::Silence;
}

// Is it likely that this is the civil aircraft it says it is? Only by what has been seen of it.
inline constexpr double AIRLINER_KTS = 560.0, AIRLINER_LOW_M = 3000.0;
inline bool sounds_true(const SideContact& c, bool height_known) {
    return (c.claim.civil || c.signal.civil) && c.motion_known && c.estimated_speed_kts >= game_auto_classification::FLYING_KTS && c.estimated_speed_kts <= AIRLINER_KTS &&
        (!height_known || c.height_m >= AIRLINER_LOW_M);
}

} // namespace doctrine
