#pragma once
#include "game_strategy.hpp"
#include <cstdint>
#include <map>
class Simulation;
struct Entity;

// GR-097: the masters of civilian ships that nobody commands. A merchant without a route looks for
// the shipping lane it is on and follows it; a fishing boat works a ground away from the lanes.
// They only know the chart, not who else is at sea. The same ship always decides the same.
class CivilSkippers {
public:
    static constexpr double THINK_SEC = 30.0;
    static constexpr double JOIN_NM = 15.0;     // A lane farther away is not the one it is sailing.
    static constexpr double JOIN_DEG = 60.0;    // Nor is one that leads elsewhere.
    static constexpr double LOOK_AGAIN_SEC = 1800.0;
    static constexpr double CLEAR_OF_LANE_NM = 8.0;
    static constexpr double FISHING_DEPTH_M = 600.0;
    void update(Simulation& sim);

private:
    struct Boat { Strategy ground; unsigned leg = 0, last = 0, moves = 0; bool any = false; double again_sec = 0.0; };
    std::map<uint32_t, Boat> boats_;
    std::map<uint32_t, double> look_again_;
    double next_think_sec_ = 0.0;
    void merchant(Simulation& sim, const Entity& ship);
    void fishing_boat(Simulation& sim, const Entity& boat);
};
