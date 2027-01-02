#pragma once
// GR-113 (Harpoon V chapter 13): mines and minefields. The rules alone, without a simulation. Their numbers are in
// config/mines.json (mine_settings.hpp), what each type of mine is in its record, what happens in shared/sim/mines.cpp.
#include "geo.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace game_mines {

inline constexpr double YARDS_IN_NM = 2025.37;
inline constexpr double TURN_SEC = 180.0;
inline double nm(double yards) { return yards / YARDS_IN_NM; }

// What sets it off, and who can lay it. Several at once are added up.
inline constexpr uint8_t CONTACT = 1, MAGNETIC = 2, ACOUSTIC = 4, PRESSURE = 8;
inline constexpr uint8_t BY_SHIP = 1, BY_SUBMARINE = 2, BY_AIRCRAFT = 4;

struct Type {
    int id = 0; // Its catalogue record.
    std::string name;
    uint8_t fuzes = CONTACT, laid_by = BY_SHIP;
    bool moored = true;           // Hangs on a cable. The others lie on the bottom.
    int generation = 1;
    double max_water_m = 0.0;     // The deepest water it can be laid in.
    double damage_dp = 0.0;
    // GR-129: special kinds.
    bool against_ships = true, against_submarines = true;
    bool antenna = false;         // A wire above a contact mine sets it off as well.
    bool rocket = false;          // Rises at its target.
    double torpedo_reach_nm = 0.0; // Holds a homing torpedo, and hears a target so far away.
    double mobile_nm = 0.0;       // A submarine sends it ahead by itself, so far.
    double mobile_kts = 20.0;
    bool torpedo() const { return torpedo_reach_nm > 0.0; }
    bool rises() const { return rocket || torpedo(); }
    bool contact() const { return fuzes & CONTACT; }
};

struct Stock { int type = 0; int count = 0; };

enum class Layer : uint8_t { Other, Converted, Rails, Minelayer };

struct Settings {
    std::array<double, 7> contact{}, influence{}; // By size, A to G: the chance is this over the distance in yards.
    double acoustic_from_kts = 15.0, pressure_below_kts = 5.0, supertanker_t = 0.0, supertanker = 1.0, scattered = 0.5;
    std::vector<std::pair<double, double>> damage; // Up to this throw, this share.
    double shallow_share = 0.3, antenna_ship = 0.3, antenna_submarine = 0.6, rocket_full = 0.57, rocket_else = 0.6;
    double torpedo_most_yd = 10000.0;
    double least_contact_yd = 50.0, least_influence_yd = 75.0, most_yd = 2000.0, air_least_yd = 100.0, air_most_yd = 600.0, gap_yd = 300.0, least_gap_yd = 200.0, case_depth_m = 5.0;
    double arms_sec = 360.0, arms_deep_sec = 540.0;
    std::array<double, 4> per_turn{}; // By Layer.
    double ship_kts = 20.0, submarine_kts = 5.0, reload_turns = 2.0, highest_m = 300.0, longest_nm = 30.0, margin_nm = 0.15;
    int ship_sea = 4, submarine_sea = 5;
    double widest_yd(const Type& t) const { return t.torpedo() ? torpedo_most_yd : most_yd; }
    double least_yd(const Type& t) const { return t.contact() ? least_contact_yd : least_influence_yd; }
};

// Around the line from one place to the other: so far to each side, and so far beyond the ends.
struct Box { geo::Place from, to; double half = 0.0, end = 0.0; };

// Parallel lines from one end to the other, in a box around the middle one.
struct Field {
    uint32_t id = 0;
    Side side = Side::Neutral;
    Type type;
    geo::Place from, to;
    double spacing_yd = 100.0, gap_yd = 300.0, case_depth_m = 5.0;
    std::vector<int> left;  // Mines in each line that have not gone off.
    int in_line = 0;        // As many as were laid in each.
    bool scattered = false; // Dropped by an aircraft, or sent there one by one.
    bool controlled = false, on = true; // GR-129: by cable from the shore.
    uint32_t station = 0;   // The unit that does it. Without one it is always possible.
    double first_sec = -1.0e9, last_sec = -1.0e9; // When its first and last mines were laid.

    size_t lines() const { return left.size(); }
    int mines_left() const { int n = 0; for (const int line : left) n += line; return n; }
    int mines_laid() const { return in_line * static_cast<int>(left.size()); }
    double length_nm() const { return geo::distance(from, to); }
    double depth_nm() const { return nm((static_cast<double>(lines()) + 1.0) * gap_yd); }
    double stretch_nm() const { return depth_nm() / static_cast<double>(std::max<size_t>(1, lines())); } // Between two attacks.
    double end_nm() const { return nm(spacing_yd) / 2.0; } // The outermost mines reach as far beyond the ends.
    Box box() const { return {from, to, depth_nm() / 2.0, end_nm()}; }
    double depth_of(double water_m) const { return type.moored ? case_depth_m : water_m; } // Of the mine itself.
};

inline int in_line(double length_nm, double spacing_yd) { return static_cast<int>(std::floor(length_nm * YARDS_IN_NM / spacing_yd + 1.0e-3)) + 1; }

// The part of a way that lies in the field: 0 is its beginning, 1 its end.
struct Part { double enters = 0.0, leaves = 1.0; };
inline std::optional<Part> crossing(const Box& f, geo::Place from, geo::Place to, double margin_nm = 0.0) {
    const double length = geo::distance(f.from, f.to), course = length > 0.0 ? geo::bearing(f.from, f.to) : 0.0;
    const double half = f.half + margin_nm, end = f.end + margin_nm;
    if (std::min(geo::distance(from, f.from), geo::distance(to, f.from)) > length + half + end + geo::distance(from, to)) return std::nullopt;
    const auto a = geo::seen_from(f.from, course, from), b = geo::seen_from(f.from, course, to);
    Part part;
    const auto clip = [&](double at, double by, double least, double most) {
        if (std::abs(by) < 1.0e-12) return at >= least && at <= most;
        const double one = (least - at) / by, two = (most - at) / by;
        part.enters = std::max(part.enters, std::min(one, two));
        part.leaves = std::min(part.leaves, std::max(one, two));
        return part.enters < part.leaves;
    };
    if (!clip(a.ahead, b.ahead - a.ahead, -end, length + end) || !clip(a.right, b.right - a.right, -half, half)) return std::nullopt;
    return part;
}
inline std::optional<Part> crossing(const Field& f, geo::Place from, geo::Place to, double margin_nm = 0.0) { return crossing(f.box(), from, to, margin_nm); }
inline bool inside(const Box& f, geo::Place at, double margin_nm = 0.0) {
    const double length = geo::distance(f.from, f.to), half = f.half + margin_nm, end = f.end + margin_nm;
    if (geo::distance(at, f.from) > length + half + end) return false;
    const auto seen = geo::seen_from(f.from, length > 0.0 ? geo::bearing(f.from, f.to) : 0.0, at);
    return seen.ahead >= -end && seen.ahead <= length + end && std::abs(seen.right) <= half;
}
inline bool inside(const Field& f, geo::Place at, double margin_nm = 0.0) { return inside(f.box(), at, margin_nm); }
// The first course of the shortest way round it to a place and how long that is, or nothing if the way there is free.
// open(from, to): that no land lies between. With land on all ways round, the way is NO_WAY_NM long.
inline constexpr double NO_WAY_NM = 1.0e9;
struct Way { double course = 0.0, nm = 0.0; };
template<class Open> std::optional<Way> way_round(const Box& f, geo::Place here, geo::Place there, double margin_nm, Open&& open) {
    if (!crossing(f, here, there, margin_nm)) return std::nullopt;
    const double course = geo::distance(f.from, f.to) > 0.0 ? geo::bearing(f.from, f.to) : 0.0, wide = 1.5 * margin_nm; // The corners it steers for lie a little further out.
    std::array<geo::Place, 4> corners; // One after the other round the box.
    for (size_t i = 0; i < 4; ++i) {
        const bool far_end = i == 1 || i == 2;
        const auto end = far_end ? geo::ahead(f.to, course, f.end + wide) : geo::ahead(f.from, course, -(f.end + wide));
        corners[i] = geo::ahead(end, course + (i < 2 ? -90.0 : 90.0), f.half + wide);
    }
    const bool within = inside(f, there, margin_nm);
    double shortest = NO_WAY_NM, first = 0.0;
    for (const bool only_in_sight : {true, false}) {
        for (size_t i = 0; i < 4; ++i) {
            if ((only_in_sight && crossing(f, here, corners[i], margin_nm)) || !open(here, corners[i])) continue;
            double onward = geo::distance(corners[i], there);
            if (crossing(f, corners[i], there, margin_nm) || !open(corners[i], there)) { // By one of its neighbours too.
                const auto by = [&](size_t next) { return open(corners[i], corners[next]) && open(corners[next], there) && (within || !crossing(f, corners[next], there)) ? geo::distance(corners[i], corners[next]) + geo::distance(corners[next], there) : NO_WAY_NM; };
                onward = std::min(by((i + 1) % 4), by((i + 3) % 4));
            }
            if (const double way = geo::distance(here, corners[i]) + onward; way < shortest) { shortest = way; first = geo::bearing(here, corners[i]); }
        }
        if (shortest < NO_WAY_NM) break;
    }
    return Way{first, shortest};
}
inline std::optional<Way> way_round(const Box& f, geo::Place here, geo::Place there, double margin_nm) { return way_round(f, here, there, margin_nm, [](geo::Place, geo::Place) { return true; }); }
// Which line lies nearest to the middle of the stretch that has just been sailed.
inline size_t line_at(const Field& f, geo::Place middle) {
    const double length = f.length_nm(), right = geo::seen_from(f.from, length > 0.0 ? geo::bearing(f.from, f.to) : 0.0, middle).right;
    const double share = (right + f.depth_nm() / 2.0) / f.depth_nm();
    return static_cast<size_t>(std::clamp(std::floor(share * static_cast<double>(f.lines())), 0.0, static_cast<double>(f.lines()) - 1.0));
}
// Mines are laid one after another, and each needs its time.
inline bool armed(const Settings& s, const Field& f, geo::Place at, double water_m, double now_sec) {
    const double length = f.length_nm();
    const double share = length > 0.0 ? std::clamp(geo::distance(f.from, at) / length, 0.0, 1.0) : 1.0;
    return now_sec >= f.first_sec + share * (f.last_sec - f.first_sec) + (f.depth_of(water_m) > 50.0 ? s.arms_deep_sec : s.arms_sec);
}

// Harpoon V's bands of depth: periscope, shallow, intermediate, and so on.
inline int level(double depth_m) { return depth_m <= 25.0 ? 0 : depth_m <= 50.0 ? 1 : depth_m <= 100.0 ? 2 : 3 + static_cast<int>((depth_m - 100.0) / 100.0); }

struct Victim {
    char size = 'C';
    bool warship = true;    // Degaussed.
    bool submerged = false;
    double depth_m = 0.0, speed_kts = 0.0, displacement_t = 0.0;
};

// Whether it works in this water. Zero: nobody knows how deep it is.
inline bool works(const Type& t, double case_depth_m, double water_m) {
    return water_m <= 0.0 || (water_m <= t.max_water_m && (!t.moored || water_m >= case_depth_m));
}
inline bool in_danger(const Field& f, double water_m, const Victim& v) {
    if (!works(f.type, f.case_depth_m, water_m) || !(v.submerged ? f.type.against_submarines : f.type.against_ships)) return false;
    if (f.type.rises()) return true; // At any depth.
    const int mine = level(f.depth_of(water_m));
    if (f.type.antenna) { // It reaches the surface from no deeper than the shallow band.
        const int boat = v.submerged ? level(v.depth_m) : 0;
        return boat == mine || (boat < mine && (boat > 0 || mine == 1));
    }
    // An influence mine at shallow depth also reaches a boat at periscope depth.
    if (v.submerged) return mine == level(v.depth_m) || (mine == 1 && level(v.depth_m) == 0 && !f.type.contact());
    return mine == 0 || (mine == 1 && !f.type.contact() && v.size <= 'C');
}
// Of one attack by a full line.
inline double chance(const Settings& s, const Type& t, double spacing_yd, const Victim& v) {
    if (t.torpedo()) return std::min(1.0, 2.0 * t.torpedo_reach_nm / nm(spacing_yd)); // That one of them hears it. Then the torpedo has to hit.
    int size = std::clamp(v.size - 'A', 0, 6);
    if ((t.fuzes & PRESSURE) && v.speed_kts < s.pressure_below_kts && size < 5) ++size;
    if ((t.fuzes & MAGNETIC) && v.warship) ++size;
    if ((t.fuzes & ACOUSTIC) && v.speed_kts >= s.acoustic_from_kts) --size;
    const auto& row = t.contact() ? s.contact : s.influence;
    const double factor = s.supertanker_t > 0.0 && v.displacement_t >= s.supertanker_t ? s.supertanker : 1.0;
    return std::min(1.0, row[static_cast<size_t>(std::clamp(size, 0, 6))] * factor / spacing_yd);
}
// It was the wire that was touched, and the mine is some way below.
inline bool on_antenna(const Settings&, const Field& f, double water_m, const Victim& v) {
    return f.type.antenna && (v.submerged ? level(v.depth_m) : 0) < level(f.depth_of(water_m));
}
// Share of the full damage. The throw is from 0 up to 1.
inline double damage_share(const Settings& s, const Field& f, double water_m, const Victim& v, double dice) {
    if (f.type.contact()) return on_antenna(s, f, water_m, v) ? v.submerged ? s.antenna_submarine : s.antenna_ship : 1.0;
    if (f.type.rocket) return dice < s.rocket_full ? 1.0 : s.rocket_else;
    if ((v.submerged ? level(v.depth_m) : 0) < level(f.depth_of(water_m))) return s.shallow_share;
    for (const auto& [to, share] : s.damage) if (dice < to) return share;
    return s.damage.empty() ? 1.0 : s.damage.back().second;
}

// 14.1.7: what the belt takes from a contact mine that goes off against the side.
inline double through_belt(double belt_cm) { return belt_cm <= 5.0 ? 1.0 : belt_cm <= 10.0 ? 0.9 : belt_cm <= 20.0 ? 0.75 : belt_cm <= 30.0 ? 0.6 : 0.5; }
// 13.6: chance in percent that the pressure hull of a submarine is opened. rocket_pct: that of an ahead-thrown weapon.
inline int hull_penetration_pct(const Type& t, char size, double share, int rocket_pct, bool antenna = false) {
    if (t.contact() && !antenna) return std::min(100, 2 * rocket_pct);
    return share < 0.3 ? 0 : size <= 'B' ? 50 : 80; // Minor damage opens none.
}

// The fastest at which a ship or boat can keep this distance between its mines.
inline double laying_kts(const Settings& s, Layer layer, bool submarine, size_t tubes, double spacing_yd) {
    const double per_turn = submarine ? static_cast<double>(tubes) / (1.0 + s.reload_turns) : s.per_turn[static_cast<size_t>(layer)];
    return std::min(submarine ? s.submarine_kts : s.ship_kts, nm(per_turn * spacing_yd) * 3600.0 / TURN_SEC);
}

inline std::string fuze_text(uint8_t fuzes) {
    std::string text;
    for (const auto& [bit, word] : {std::pair{CONTACT, "contact"}, std::pair{MAGNETIC, "magnetic"}, std::pair{ACOUSTIC, "acoustic"}, std::pair{PRESSURE, "pressure"}})
        if (fuzes & bit) text += (text.empty() ? "" : " and ") + std::string(word);
    return text;
}

// A unit under orders to lay a line. It sails there and along it as a route.
struct Laying {
    int type = 0;     // Zero: none.
    geo::Place from, to;
    double spacing_yd = 0.0, most_kts = 0.0;
    int laid = 0;
    uint32_t field = 0; // The one it is laying now.
    bool told_why = false;
    double next_sec = 0.0; // Mobile mines: when the tubes are ready.
};

// GR-129: work on mines that the scenario gives a unit, done one after another.
struct Job {
    int lay = 0;            // The type to lay, or zero:
    uint8_t sweep = 0, passes = 4; // what to sweep with.
    bool computer_only = false;    // A player decides that himself.
    geo::Place from, to;
    double spacing_yd = 100.0;
};

} // namespace game_mines
