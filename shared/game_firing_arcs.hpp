#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

// GR-036: where a mount can fire (Harpoon V 2.2.1 and 7.2). Every arc in the
// rules ends on a multiple of 30 degrees, so twelve sectors describe them all.
namespace game_firing_arcs {

// Bit n is the sector from n*30 to (n+1)*30 degrees, clockwise from the bow.
using Sectors = uint16_t;
inline constexpr Sectors ALL = 0x0FFF;
inline constexpr Sectors BOW = 0x1000; // Tubes that point straight ahead.
inline constexpr double SECTOR_DEG = 30.0;

inline constexpr double HOMING_OFFSET_DEG = 90.0;  // 10.2.1: how far a torpedo can turn
inline constexpr double WIRE_OFFSET_DEG = 120.0;   // from the direction of its tube.
inline constexpr double WAYPOINT_TURN_DEG = 90.0;  // 7.4.8: at each waypoint of a missile.
inline constexpr double INSIDE_ARC_DEG = 2.0;      // Past the edge, when advising a turn.

inline Sectors between(int from_deg, int to_deg) { // Clockwise.
    Sectors result = 0;
    for (int deg = from_deg; deg != to_deg; deg = (deg + 30) % 360) result |= static_cast<Sectors>(1u << (deg / 30));
    return result;
}

inline Sectors named(const std::string& name) {
    if (name == "S") return between(30, 150);
    if (name == "P") return between(210, 330);
    if (name == "SS") return between(0, 180);
    if (name == "PS") return between(180, 0);
    if (name == "SW") return between(0, 150);
    if (name == "PW") return between(210, 0);
    if (name == "SQ") return between(90, 180);
    if (name == "PQ") return between(180, 270);
    if (name == "SA") return between(30, 180);
    if (name == "PA") return between(180, 330);
    if (name == "SB") return between(0, 90);
    if (name == "PB") return between(270, 0);
    if (name == "F") return between(210, 150);
    if (name == "A") return between(30, 330);
    if (name == "ALL") return ALL; // Vertical launchers. Not a rulebook name, and neither is BOW.
    if (name == "BOW") return BOW;
    throw std::runtime_error("unknown firing arc: " + name);
}

// "PB/SQ": the mounts are shared out between two arcs. "P&S": each mount covers both.
inline std::vector<Sectors> parse(const std::string& text, int mounts) {
    std::vector<Sectors> groups(1, 0);
    std::string name;
    for (const char c : text + "/") {
        if (c != '/' && c != '&') { name += c; continue; }
        groups.back() |= named(name);
        name.clear();
        if (c == '/') groups.push_back(0);
    }
    groups.pop_back();
    if (mounts < 1 || mounts % static_cast<int>(groups.size()) != 0)
        throw std::runtime_error("firing arc " + text + " does not suit " + std::to_string(mounts) + " mounts");
    std::vector<Sectors> result;
    for (int i = 0; i < mounts; ++i) result.push_back(groups[static_cast<size_t>(i) % groups.size()]);
    return result;
}

// The arc of a weapon that can turn this far after launch.
inline Sectors widened(Sectors arc, double offset_deg) {
    const int steps = static_cast<int>(std::clamp(offset_deg, 0.0, 180.0) / SECTOR_DEG);
    Sectors result = arc & ALL;
    for (int step = 0; step < steps; ++step)
        result |= static_cast<Sectors>(((result << 1 | result >> 11) | (result >> 1 | result << 11)) & ALL);
    if (arc & BOW)
        for (int step = 0; step < steps; ++step) result |= static_cast<Sectors>(1u << step | 1u << (11 - step));
    return result;
}

// Bearings are relative to the bow. An edge belongs to both sides of it.
inline bool covers(Sectors arc, double relative_deg) {
    const auto sector = [&](double deg) {
        const double turned = std::fmod(std::fmod(deg, 360.0) + 360.0, 360.0);
        return (arc >> std::min(11, static_cast<int>(turned / SECTOR_DEG)) & 1u) != 0; };
    return sector(relative_deg - 1e-6) || sector(relative_deg + 1e-6);
}

// The smallest turn that brings a bearing into the arc: positive to starboard,
// zero when it is there already or never can be.
inline double turn_to_bear(Sectors arc, double relative_deg) {
    if (!(arc & ALL) || covers(arc, relative_deg)) return 0.0;
    double best = 360.0;
    for (int edge = 0; edge < 360; edge += 30)
        for (const double inside : {-INSIDE_ARC_DEG, INSIDE_ARC_DEG})
            if (covers(arc, edge + inside)) {
                const double turn = std::remainder(relative_deg - edge - inside, 360.0);
                if (std::abs(turn) < std::abs(best)) best = turn;
            }
    return best;
}

inline std::string turn_text(double turn_deg) {
    return "turn " + std::to_string(static_cast<int>(std::ceil(std::abs(turn_deg)))) + " degrees to " + (turn_deg < 0.0 ? "port" : "starboard");
}

struct Mount {
    Sectors arc = ALL; // Includes any turn after launch.
    int rounds = 0;    // Its share of the ammunition.
    bool wrecked = false;
    Sectors launcher = ALL; // Where it points, without any turn.
    int tubes = 0;            // GR-072: unguided torpedoes; one spread empties them.
    double ready_sec = 0.0;   // When the tubes are loaded again.
};

} // namespace game_firing_arcs
