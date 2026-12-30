#pragma once
#include "../game_dogfight.hpp"
#include <vector>

// GR-094: what a pilot does when a hostile aircraft is close. For every aircraft, whoever
// commands it. He goes by what he has seen or been told, never by where the other really is.
namespace doctrine {

struct Opponent {
    uint32_t id = 0;
    double x_nm = 0.0, y_nm = 0.0;
    std::optional<double> heading_deg; // Unknown until it has been watched for a while.
    double speed_kts = 0.0;
    std::optional<double> height_m;
};

struct Pilot {
    double x_nm = 0.0, y_nm = 0.0, heading_deg = 0.0, speed_kts = 0.0;
    double best_kts = 0.0, military_kts = 0.0, top_kts = 0.0; // At this height. best: for a long turn.
    double turn_radius_nm = 0.0;
    bool may_attack = false;       // A fighter with missiles left, and rules that let it fire.
    bool may_break = false;        // Told to evade.
    bool may_leave = false;        // The same, and a fighter that is not on its way home already.
    bool short_of_fuel = false;
    int friends = 0;               // Fighters near by, himself not included.
    game_dogfight::Plan before;
};

game_dogfight::Plan dogfight(const Pilot& pilot, const std::vector<Opponent>& opponents, const game_dogfight::Settings& settings);

} // namespace doctrine
