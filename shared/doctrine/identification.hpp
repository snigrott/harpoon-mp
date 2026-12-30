#pragma once
#include "../protocol.hpp"
#include "../game_hailing.hpp"

// GR-103: does a unit let its transponder tell others who it is, and with the truth?
// Decided here for ships and aircraft alike. What is sent and who receives it is in sensors/transponder.cpp.
namespace doctrine {

// In the order of the choices of "transponder" (game_doctrine.hpp).
enum class Transponder : uint8_t { On = 0, OffInFight = 1, Off = 2 };

struct Sender {
    bool neutral = false;        // Has nothing to hide, and always sends.
    bool knows_of_fight = false; // Somebody has fired, and it has heard of it.
    bool hides = false;          // GR-097: its orders are to pass for a merchant.
    Transponder orders = Transponder::OffInFight;
    game_hailing::Answer answers = game_hailing::Answer::Truth; // What it would say by voice.
};

// The same story as by voice, and like there no lies once the shooting has started. A ship that is to pass
// for a merchant would give itself away with the truth.
inline game_hailing::Answer sends(const Sender& unit) {
    using game_hailing::Answer;
    if (unit.neutral) return Answer::Truth;
    if (unit.orders == Transponder::Off || (unit.orders == Transponder::OffInFight && unit.knows_of_fight)) return Answer::Silence;
    if (unit.answers == Answer::Lie) return unit.knows_of_fight ? Answer::Silence : Answer::Lie;
    return unit.hides ? Answer::Silence : Answer::Truth;
}

} // namespace doctrine
