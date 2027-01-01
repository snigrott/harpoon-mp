#pragma once
#include "player_folder.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// GR-090, GR-127: whether a missile hits an aircraft or a missile, fired by an aircraft or from the surface. The values are in config/air_combat.json,
// with what player/air_combat.json changes in them.
namespace game_air_combat {

// What an aircraft has against missiles, by generation. Zero: nothing.
struct Countermeasures { int radar_jammer = 0, infrared_jammer = 0, decoys = 0; };

inline Countermeasures read_countermeasures(const nlohmann::json& attributes) {
    Countermeasures c;
    const auto found = attributes.find("missile_countermeasures");
    if (found == attributes.end()) return c;
    for (auto [key, into] : {std::pair{"radar_jammer", &c.radar_jammer}, std::pair{"infrared_jammer", &c.infrared_jammer}, std::pair{"decoys", &c.decoys}}) {
        *into = found->value(key, 0);
        if (*into < 0 || *into > 4) throw std::runtime_error(std::string("missile_countermeasures: ") + key + " must be a generation from 0 to 4");
    }
    return c;
}

struct Shot {
    double rating = 0.0;          // Of the missile.
    int seeker_generation = 3;
    bool infrared = false;
    int radar_generation = 0;     // Of the fighter that fired. Zero: it has none.
    int low_capability = 2;       // 0 hits sea-skimmers, 1 partly, 2 not.
    // GR-127: from a ship or a base.
    bool from_surface = false;
    int combat_generation = 0;    // Of its combat system. Zero: aimed by a man.
    bool automatic = false;       // That combat system fires by itself.
    double range_nm = 0.0;        // Where it meets the target.
    double bearing_shift_deg = 0.0; // Of the target in three minutes, when it was fired.
};
struct Target {
    bool missile = false;
    bool evades = false;
    bool turns = false;           // Hard, for another reason (GR-096).
    double maneuver = 0.0;        // Rating of an aircraft.
    double speed_kts = 0.0;
    int size = 0;                 // 0 large to 4 stealthy.
    bool low = false, weaves = false;
    Countermeasures countermeasures;
};

struct Settings {
    double at_zero = 0.0, per_point = 0.0, low_from = 0.0, low_per_point = 0.0, least = 0.0, most = 0.0;
    std::array<double, 6> radar_aircraft{}, radar_missiles{}, combat_system{};
    double automatic = 0.0;
    std::vector<std::pair<double, double>> speed, range, crossing; // Up to so much, and what that adds.
    static double step(const std::vector<std::pair<double, double>>& steps, double value) {
        for (const auto& [up_to, adds] : steps) if (value <= up_to) return adds;
        return steps.empty() ? 0.0 : steps.back().second;
    }
    std::array<double, 5> size{};
    double turning_from_g = 0.0, turning_share = 0.0;
    double missile_maneuver = 0.0, worth_firing = 0.0, ship_worth_firing = 0.0, fastest_kts = 0.0;
    std::array<double, 3> low{};
    std::array<double, 4> jammer{}, decoys{};
    double seeker_step = 0.0;

    double countermeasures(const Countermeasures& c, bool infrared, int seeker_generation) const {
        const auto worth = [&](const std::array<double, 4>& by_generation, int generation) {
            return generation <= 0 ? 0.0 : std::max(0.0, by_generation[static_cast<size_t>(std::min(generation, 4) - 1)] - seeker_step * seeker_generation);
        };
        return worth(jammer, infrared ? c.infrared_jammer : c.radar_jammer) + worth(decoys, c.decoys);
    }
    double sum(const Shot& shot, const Target& target) const {
        const auto& radar = target.missile ? radar_missiles : radar_aircraft;
        // A heat seeker does not see a shape made to deceive radar: to it a stealthy target is only a very small one.
        const int seen = std::clamp(target.size, 0, shot.infrared ? 3 : 4);
        double result = shot.rating + size[static_cast<size_t>(seen)] + step(speed, target.speed_kts);
        if (!shot.from_surface) result += radar[static_cast<size_t>(std::clamp(shot.radar_generation, 1, 6) - 1)];
        else {
            if (shot.combat_generation > 0) result += combat_system[static_cast<size_t>(std::min(shot.combat_generation, 6) - 1)] + (shot.automatic ? automatic : 0.0);
            result += step(range, shot.range_nm) + step(crossing, std::abs(shot.bearing_shift_deg));
        }
        if (target.low) result += low[static_cast<size_t>(std::clamp(shot.low_capability, 0, 2))];
        if (target.missile) return result + (target.weaves ? missile_maneuver : 0.0);
        return result - (target.evades ? target.maneuver : target.turns ? target.maneuver * turning_share : 0.0) -
            countermeasures(target.countermeasures, shot.infrared, shot.seeker_generation) * (target.evades ? 1.0 : 0.5);
    }
    double chance(double points) const {
        const double p = points >= low_from ? at_zero + per_point * points
            : at_zero + per_point * low_from + low_per_point * (points - low_from);
        return std::clamp(p, least, most);
    }
    double chance(const Shot& shot, const Target& target) const { return chance(sum(shot, target)); }
};

inline Settings read(const nlohmann::json& file) {
    if (!file.is_object()) throw std::runtime_error("needs an object");
    const auto number = [](const nlohmann::json& value, const std::string& name) {
        if (!value.is_number() || !std::isfinite(value.get<double>()) || std::abs(value.get<double>()) > 1.0e6) throw std::runtime_error("\"" + name + "\" needs numbers");
        return value.get<double>();
    };
    const auto part = [&](const char* name) -> const nlohmann::json& {
        if (!file.contains(name) || !file.at(name).is_object()) throw std::runtime_error(std::string("needs \"") + name + "\"");
        return file.at(name);
    };
    const auto one = [&](const nlohmann::json& from, const char* name) { return number(from.value(name, nlohmann::json()), name); };
    const auto list = [&](const nlohmann::json& from, const char* name, auto& into) {
        const auto values = from.value(name, nlohmann::json());
        if (!values.is_array() || values.size() != into.size()) throw std::runtime_error(std::string("\"") + name + "\" needs " + std::to_string(into.size()) + " numbers");
        for (size_t i = 0; i < into.size(); ++i) into[i] = number(values[i], name);
    };
    Settings s;
    const auto& chance = part("chance");
    s.at_zero = one(chance, "at_zero_percent") / 100.0; s.per_point = one(chance, "per_point_percent") / 100.0;
    s.low_from = one(chance, "low_from"); s.low_per_point = one(chance, "low_per_point_percent") / 100.0;
    s.least = one(chance, "least_percent") / 100.0; s.most = one(chance, "most_percent") / 100.0;
    if (s.least < 0.0 || s.most > 1.0 || s.least > s.most) throw std::runtime_error("\"least_percent\" and \"most_percent\" go from 0 to 100");
    list(file, "radar_against_aircraft", s.radar_aircraft); list(file, "radar_against_missiles", s.radar_missiles);
    const auto steps = [&](const nlohmann::json& from, const char* name, auto& into) {
        const auto rows = from.value(name, nlohmann::json());
        if (!rows.is_array() || rows.empty()) throw std::runtime_error(std::string("needs \"") + name + "\"");
        for (const auto& row : rows) {
            if (!row.is_array() || row.size() != 2) throw std::runtime_error(std::string("\"") + name + "\" is a list of pairs: [up to, points]");
            into.emplace_back(number(row[0], name), number(row[1], name));
            if (into.size() > 1 && into.back().first <= into[into.size() - 2].first) throw std::runtime_error(std::string("\"") + name + "\" starts with the smallest");
        }
    };
    steps(file, "target_speed", s.speed);
    const auto& surface = part("from_ships");
    list(surface, "combat_system", s.combat_system); s.automatic = one(surface, "automatic");
    s.ship_worth_firing = one(surface, "worth_firing_percent") / 100.0;
    steps(surface, "range_nm", s.range); steps(surface, "bearing_shift_deg", s.crossing);
    list(file, "target_size", s.size); list(file, "low_target", s.low);
    s.missile_maneuver = one(file, "missile_maneuver");
    s.turning_from_g = one(file, "turning_from_g"); s.turning_share = one(file, "turning_share");
    s.fastest_kts = one(file, "fastest_missile_to_shoot_at_kts");
    s.worth_firing = one(file, "worth_firing_at_missile_percent") / 100.0;
    const auto& cm = part("countermeasures");
    list(cm, "jammer", s.jammer); list(cm, "decoys", s.decoys);
    s.seeker_step = one(cm, "seeker_step");
    return s;
}

// A player's file that cannot be used is left out, and problem says why.
inline Settings load(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "air_combat.json");
    const auto own = player_folder::of(root) / "air_combat.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

} // namespace game_air_combat
