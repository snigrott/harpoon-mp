#pragma once
// GR-112: when a game is over and who has won: a time limit, objectives of each side, and points for what the other side
// lost. Knows only what it is told about units, so that it can be tested without a simulation.
#include "naming.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace game_victory {

// PROVISIONAL, ours: in the order of naming::UnitType. A scenario gives a unit its own with "points".
inline constexpr std::array<int, static_cast<size_t>(naming::UnitType::Count)> POINTS{
    1, 4, 4, 6, 6, 5, 4, 2, 1,           // unknown, fighter, attack, bomber, maritime patrol, tanker, transport, helicopter, drone
    100, 60, 40, 25, 15, 10, 30, 10, 10, 50}; // carrier, battleship, cruiser, destroyer, frigate, corvette, submarine, other ship, merchant, base
inline constexpr double DRAW_WITHIN = 0.1; // Of the higher score.
inline constexpr double CLEAR_FROM = 2.0;  // Times the lower one.

enum class Goal : uint8_t { Destroy, Protect, Reach };
struct Objective {
    Side side = Side::Blue;
    Goal goal = Goal::Destroy;
    std::vector<uint32_t> units; // Anybody else's for Destroy, else its own or neutral ones.
    size_t count = 0;            // How many of them it takes.
    int points = 0;
    bool decides = false;        // Whoever has all of these wins at once.
    double lat = 0.0, lon = 0.0, radius_nm = 0.0; // For Reach.
    std::string text;
    double done_sec = -1.0;      // When it was reached. Protect counts only at the end.
};
struct Unit { uint32_t id = 0; Side side = Side::Neutral; std::string name, class_name; naming::UnitType type = naming::UnitType::Unknown; int points = 0; bool alive = true; };
struct Loss { Side side; std::string name, class_name; int points; };
struct Result {
    double at_sec = 0.0;
    std::string reason;
    std::optional<Side> winner; // Empty: a draw.
    bool clear = false;
    std::array<int, 3> points{}; // By Side.
    std::vector<Loss> losses;
    std::vector<std::pair<Objective, bool>> objectives;
};
struct Rules {
    double limit_sec = 0.0; // Zero: none.
    std::vector<Objective> objectives;
    bool any() const { return limit_sec > 0.0 || !objectives.empty(); }
};

inline Objective read_objective(const nlohmann::json& j, Side side) {
    Objective o;
    o.side = side;
    const std::string goal = j.at("type").get<std::string>();
    if (goal == "destroy") o.goal = Goal::Destroy;
    else if (goal == "protect") o.goal = Goal::Protect;
    else if (goal == "reach") o.goal = Goal::Reach;
    else throw std::runtime_error("objective: type must be destroy, protect or reach");
    o.units = j.at("units").get<std::vector<uint32_t>>();
    o.count = j.value("count", o.units.size());
    if (o.units.empty() || o.count == 0 || o.count > o.units.size()) throw std::runtime_error("objective: units and count do not fit");
    o.points = j.value("points", 0);
    o.decides = j.value("decides", false);
    if (o.points < 0 || o.points > 10000) throw std::runtime_error("objective: points must be 0 to 10000");
    if (o.goal == Goal::Reach) {
        const auto& place = j.at("place");
        o.lat = place.at("latitude").get<double>(); o.lon = place.at("longitude").get<double>(); o.radius_nm = place.at("radius_nm").get<double>();
        if (!(std::abs(o.lat) <= 90.0) || !(std::abs(o.lon) <= 180.0) || !(o.radius_nm > 0.0)) throw std::runtime_error("objective: place is not valid");
    }
    o.text = j.value("text", std::string{});
    return o;
}

// In words, for a briefing that does not say it itself.
inline std::string describe(const Objective& o, const std::map<uint32_t, std::string>& names) {
    if (!o.text.empty()) return o.text;
    std::string list;
    for (const uint32_t id : o.units) { const auto name = names.find(id); list += (list.empty() ? "" : ", ") + (name == names.end() ? "unit " + std::to_string(id) : name->second); }
    const std::string which = o.count == o.units.size() ? list : std::to_string(o.count) + " of " + list;
    if (o.goal == Goal::Destroy) return "Destroy " + which;
    if (o.goal == Goal::Protect) return "Do not lose " + which;
    char place[64];
    std::snprintf(place, sizeof(place), " to within %.0f nm of %.1f%c %.1f%c", o.radius_nm, std::abs(o.lat), o.lat < 0 ? 'S' : 'N', std::abs(o.lon), o.lon < 0 ? 'W' : 'E');
    return "Bring " + which + place;
}

inline size_t alive(const Objective& o, const std::vector<Unit>& units) {
    return static_cast<size_t>(std::count_if(units.begin(), units.end(), [&](const Unit& u) { return u.alive && std::find(o.units.begin(), o.units.end(), u.id) != o.units.end(); }));
}
inline bool fights(const Unit& u) { return u.type != naming::UnitType::Base && u.type != naming::UnitType::Merchant; }

// there: how many units of a Reach objective are at its place now. Nothing while the game goes on.
inline std::optional<Result> judge(Rules& rules, const std::vector<Unit>& units, double now, const std::vector<size_t>& there) {
    for (size_t i = 0; i < rules.objectives.size(); ++i) {
        auto& o = rules.objectives[i];
        if (o.done_sec >= 0.0 || o.goal == Goal::Protect) continue;
        if (o.goal == Goal::Destroy ? o.units.size() - alive(o, units) >= o.count : there[i] >= o.count) o.done_sec = now;
    }
    const bool over_time = rules.limit_sec > 0.0 && now >= rules.limit_sec;
    const auto done = [&](const Objective& o) { return o.goal == Goal::Protect ? alive(o, units) >= o.count : o.done_sec >= 0.0; };
    std::set<Side> decided, gone;
    for (const Side side : {Side::Blue, Side::Red}) {
        bool any = false, all = true;
        for (const auto& o : rules.objectives) if (o.side == side && o.decides) { any = true; all = all && done(o) && (o.goal != Goal::Protect || over_time); }
        if (any && all) decided.insert(side);
        const auto had = [&](bool living) { return std::any_of(units.begin(), units.end(), [&](const Unit& u) { return u.side == side && fights(u) && (!living || u.alive); }); };
        if (had(false) && !had(true)) gone.insert(side);
    }
    if (!over_time && decided.empty() && gone.empty()) return std::nullopt;

    Result r;
    r.at_sec = now;
    for (const auto& u : units) {
        if (u.alive) continue;
        r.losses.push_back({u.side, u.name, u.class_name, u.points});
        if (u.side != Side::Neutral) r.points[static_cast<size_t>(u.side == Side::Blue ? Side::Red : Side::Blue)] += u.points;
    }
    std::stable_sort(r.losses.begin(), r.losses.end(), [](const Loss& a, const Loss& b) { return a.points > b.points; });
    for (const auto& o : rules.objectives) {
        const bool met = done(o);
        if (met) r.points[static_cast<size_t>(o.side)] += o.points;
        r.objectives.emplace_back(o, met);
    }
    const auto name = [](Side side) { return std::string(player_side_name(side)); };
    if (decided.size() == 1) {
        r.winner = *decided.begin();
        r.clear = true;
        r.reason = name(*r.winner) + " has done what it had to do";
        return r;
    }
    const int blue = r.points[static_cast<size_t>(Side::Blue)], red = r.points[static_cast<size_t>(Side::Red)];
    const int high = std::max(blue, red), low = std::min(blue, red);
    if (high - low > high * DRAW_WITHIN) { r.winner = blue > red ? Side::Blue : Side::Red; r.clear = high >= low * CLEAR_FROM; }
    r.reason = decided.size() == 2 ? "both sides have done what they had to do" : gone.size() == 2 ? "neither side has any ships, submarines or aircraft left"
        : gone.size() == 1 ? name(*gone.begin()) + " has no ships, submarines or aircraft left" : "the time is up";
    return r;
}

inline std::string headline(const Result& r) {
    return !r.winner ? std::string("A draw") : std::string(player_side_name(*r.winner)) + (r.clear ? " wins clearly" : " wins narrowly");
}

// For every player: the game is over, so that nothing is secret any more.
inline nlohmann::json to_json(const Result& r, const std::map<uint32_t, std::string>& names) {
    nlohmann::json losses = nlohmann::json::array(), objectives = nlohmann::json::array();
    for (const auto& l : r.losses) losses.push_back({{"side", player_side_name(l.side)}, {"name", l.name}, {"class", l.class_name}, {"points", l.points}});
    for (const auto& [o, met] : r.objectives) objectives.push_back({{"side", player_side_name(o.side)}, {"text", describe(o, names)}, {"points", o.points}, {"met", met}});
    return {{"headline", headline(r)}, {"reason", r.reason}, {"at_sec", r.at_sec}, {"winner", r.winner ? player_side_name(*r.winner) : ""},
            {"blue", r.points[static_cast<size_t>(Side::Blue)]}, {"red", r.points[static_cast<size_t>(Side::Red)]}, {"losses", std::move(losses)}, {"objectives", std::move(objectives)}};
}

} // namespace game_victory
