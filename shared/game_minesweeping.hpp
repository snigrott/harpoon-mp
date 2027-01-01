#pragma once
// GR-127 (Harpoon V 13.4, 13.8): what a side knows of mines, safe lanes through them, sweeping and hunting. The rules
// alone; their numbers are in config/mines.json, what happens is in shared/sim/minesweeping.cpp.
#include "game_mines.hpp"
#include <map>

namespace game_mines {

// What a unit can do against mines. Sweeps may be towed together.
inline constexpr uint8_t WIRE = 1, MAGNETIC_SWEEP = 2, ACOUSTIC_SWEEP = 4, HUNT = 8;
inline constexpr uint8_t INFLUENCE_SWEEPS = MAGNETIC_SWEEP | ACOUSTIC_SWEEP;
inline constexpr int MAX_PASSES = 16, MAX_SWEEP_GENERATION = 3;

struct Gear { double width_yd = 200.0, most_kts = 10.0, stream_sec = 1800.0; };
struct SweepRules {
    std::array<Gear, 4> gear{};            // Wire, magnetic, acoustic, hunting.
    std::array<std::vector<double>, MAX_SWEEP_GENERATION> moored, influence; // By generation: what is left of the chance after one pass, two, and so on.
    double stream_kts = 5.0;               // No faster while gear goes out or comes in.
    double wire_turn_sec = 1440.0;         // To shorten the wire before a turn and let it out again.
    double helicopter_kts = 20.0, helicopter_pass = 0.5, helicopter_stream_sec = 600.0;
    double least_hunt_sec = 1800.0, most_hunt_sec = 10800.0; // For one mine.
    double passage_yd = 500.0, mark_nm = 1.0, run_up_nm = 0.5, fight_sec = 1800.0;
};
inline const Gear& gear_of(const SweepRules& s, uint8_t bit) { return s.gear[bit == WIRE ? 0 : bit == MAGNETIC_SWEEP ? 1 : bit == ACOUSTIC_SWEEP ? 2 : 3]; }
// Of everything in the water at once: the narrowest, the slowest, the longest.
inline Gear together(const SweepRules& s, uint8_t mask) {
    Gear all{1.0e9, 1.0e9, 0.0};
    for (const uint8_t bit : {WIRE, MAGNETIC_SWEEP, ACOUSTIC_SWEEP, HUNT}) if (mask & bit) {
        const auto& g = gear_of(s, bit);
        all = {std::min(all.width_yd, g.width_yd), std::min(all.most_kts, g.most_kts), std::max(all.stream_sec, g.stream_sec)};
    }
    return all;
}
// Whether a unit with this fit can tow this. Hunting goes alone, wire and influence sweeps do not mix.
inline bool can_tow(uint8_t fit, bool both, uint8_t mask) {
    if (!mask || (mask & ~fit)) return false;
    return mask == WIRE || mask == HUNT || mask == MAGNETIC_SWEEP || mask == ACOUSTIC_SWEEP || (mask == INFLUENCE_SWEEPS && both);
}
inline std::string gear_text(uint8_t mask) {
    return mask == WIRE ? "wire sweep" : mask == MAGNETIC_SWEEP ? "magnetic sweep" : mask == ACOUSTIC_SWEEP ? "acoustic sweep" : mask == HUNT ? "minehunting" : "magnetic and acoustic sweeps";
}

// A wire cuts the cable of any moored mine. An influence sweep has to have what every fuze waits for; nothing does for
// pressure, for more than two fuzes or for the newest mines.
inline bool sweeps(uint8_t mask, const Type& t) {
    if (t.moored && (mask & WIRE)) return true;
    if (t.contact() || (t.fuzes & PRESSURE) || t.generation > MAX_SWEEP_GENERATION) return false;
    uint8_t needed = 0;
    if (t.fuzes & MAGNETIC) needed |= MAGNETIC_SWEEP;
    if (t.fuzes & ACOUSTIC) needed |= ACOUSTIC_SWEEP;
    return needed && (mask & needed) == needed;
}

// A strip of sea from place to place, in which passes are counted.
struct Lane {
    uint32_t id = 0;
    Side side = Side::Neutral;
    std::vector<geo::Place> points;
    double width_nm = 0.0;
    bool open = false;              // Its side takes it for safe.
    bool no_mines = false;          // A passage that was left when the field was laid.
    std::array<double, 16> passes{}; // By the gear towed.
    std::map<std::pair<uint32_t, size_t>, int> hunted; // By field and line.
    double length_nm() const { double nm = 0.0; for (size_t i = 1; i < points.size(); ++i) nm += geo::distance(points[i - 1], points[i]); return nm; }
    double total_passes() const { double n = 0.0; for (const double p : passes) n += p; return n; }
};

// Where somebody has met mines, or a player thinks that there are some.
struct Area {
    uint32_t id = 0, only_unit = 0; // Not reported yet: only this one knows.
    Side side = Side::Neutral;
    geo::Place from, to;
    double width_nm = 1.0;
    bool by_hand = false;
    Box box() const { return {from, to, width_nm / 2.0, 0.0}; }
};

inline double table_at(const std::vector<double>& left, double passes) {
    const auto n = static_cast<size_t>(std::floor(passes + 1.0e-6));
    return n == 0 || left.empty() ? 1.0 : left[std::min(n, left.size()) - 1];
}
// The share of the chance of a hit that is left in the lane.
inline double swept_share(const SweepRules& s, const Lane& lane, const Type& t) {
    if (lane.no_mines) return 0.0;
    double wire = 0.0, influence = 0.0;
    for (size_t mask = 1; mask < lane.passes.size(); ++mask) {
        if (t.moored && (mask & WIRE)) wire += lane.passes[mask];
        else if (sweeps(static_cast<uint8_t>(mask), t)) influence += lane.passes[mask];
    }
    const auto row = static_cast<size_t>(std::clamp(t.generation, 1, MAX_SWEEP_GENERATION) - 1);
    return std::min(table_at(s.moored[row], wire), table_at(s.influence[row], influence));
}
// How many mines of one line lie in a strip of this width.
inline int mines_across(const Field& f, double width_nm) { return std::max(1, static_cast<int>(std::lround(width_nm / nm(f.spacing_yd)))); }
inline double hunted_share(const Lane& lane, const Field& f, size_t line) {
    const auto found = lane.hunted.find({f.id, line});
    return found == lane.hunted.end() ? 1.0 : std::max(0.0, 1.0 - static_cast<double>(found->second) / mines_across(f, lane.width_nm));
}

// The part of the lane this place is beside or in, and where: along it from the part's beginning, and to the right.
// reach_nm: how far beyond the two ends still counts.
struct OnLane { size_t part = 0; double along = 0.0, right = 0.0; };
inline std::optional<OnLane> on_lane(const Lane& lane, geo::Place at, double reach_nm = 0.0) {
    std::optional<OnLane> best;
    for (size_t i = 0; i + 1 < lane.points.size(); ++i) {
        const double length = geo::distance(lane.points[i], lane.points[i + 1]);
        if (length <= 0.0) continue;
        const auto seen = geo::seen_from(lane.points[i], geo::bearing(lane.points[i], lane.points[i + 1]), at);
        // At a bend the parts reach into each other.
        const double before = i == 0 ? reach_nm : lane.width_nm / 2.0, after = i + 2 == lane.points.size() ? reach_nm : lane.width_nm / 2.0;
        if (seen.ahead < -before || seen.ahead > length + after) continue;
        // Outside the ends it opens like a funnel: a ship needs room to turn into it.
        const double outside = reach_nm > 0.0 ? std::max({0.0, i == 0 ? -seen.ahead : 0.0, i + 2 == lane.points.size() ? seen.ahead - length : 0.0}) : 0.0;
        if (std::abs(seen.right) > lane.width_nm / 2.0 + 0.5 * outside) continue;
        if (!best || std::abs(seen.right) < std::abs(best->right)) best = OnLane{i, seen.ahead, seen.right};
    }
    return best;
}
inline bool inside(const Lane& lane, geo::Place at) { return on_lane(lane, at).has_value(); }

inline constexpr double LINE_UP_NM = 1.0, CORRIDOR_NM = 1.5, AIM_AHEAD_NM = 0.4;
// How to get somewhere through the lane: the course now, how far it is, and whether the unit is lined up already.
struct Through { double course = 0.0, nm = 0.0; bool lined_up = false; };
inline Through through(const Lane& lane, bool backward, geo::Place here, geo::Place there) {
    auto points = lane.points;
    auto at = on_lane(lane, here, CORRIDOR_NM);
    if (backward) {
        std::reverse(points.begin(), points.end());
        if (at) {
            const size_t part = points.size() - 2 - at->part;
            at = OnLane{part, geo::distance(points[part], points[part + 1]) - at->along, -at->right};
        }
    }
    Through t;
    if (!at) {
        const auto start = geo::ahead(points.front(), geo::bearing(points[1], points[0]), LINE_UP_NM);
        t.course = geo::bearing(here, start);
        t.nm = geo::distance(here, start) + LINE_UP_NM + lane.length_nm() + geo::distance(points.back(), there);
        return t;
    }
    // Already out at the far end: no way through from here in this direction.
    if (at->part + 2 == points.size() && at->along >= geo::distance(points[at->part], points.back())) { t.nm = 1.0e9; return t; }
    t.lined_up = true;
    // For a point a little ahead on the middle line.
    double along = at->along, left = AIM_AHEAD_NM;
    size_t part = at->part;
    while (part + 2 < points.size() && along + left > geo::distance(points[part], points[part + 1])) {
        left -= std::max(0.0, geo::distance(points[part], points[part + 1]) - along);
        along = 0.0; ++part;
    }
    t.course = geo::bearing(here, geo::ahead(points[part], geo::bearing(points[part], points[part + 1]), along + left));
    t.nm = std::max(0.0, geo::distance(points[at->part], points[at->part + 1]) - at->along) + geo::distance(points.back(), there);
    for (size_t i = at->part + 1; i + 1 < points.size(); ++i) t.nm += geo::distance(points[i], points[i + 1]);
    return t;
}

// What a unit is doing about mines.
enum class SweepPhase : uint8_t { None, Going, Streaming, Running, Turning, Neutralizing, Recovering, Towing };
struct Sweeping {
    SweepPhase phase = SweepPhase::None;
    uint8_t gear = 0;
    geo::Place from, to;         // Of the present run, or of the first one.
    geo::Place first, last;      // Where this run begins and ends: a little outside.
    uint32_t lane = 0;
    int passes = 0, done = 0;
    double until_sec = -1.0;     // Gear out or in, a turn made, or a mine dealt with.
    struct Find { uint32_t field = 0; size_t line = 0; int mines = 0; };
    std::vector<Find> finds;     // Still to be dealt with.
    bool gear_out() const { return gear && gear != HUNT && (phase == SweepPhase::Running || phase == SweepPhase::Turning || phase == SweepPhase::Towing); }
};

} // namespace game_mines
