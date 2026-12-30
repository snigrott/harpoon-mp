#pragma once
#include "player_folder.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string>

// GR-105: what civil crews make of a fight. The values are in config/civilians.json; the decision is in
// doctrine/civilians.hpp, what happens in sim/civil_flights.cpp.
namespace game_civilians {

struct Settings {
    double aircraft_see_nm = 0.0, aircraft_keep_off_nm = 0.0, aircraft_look_ahead_nm = 0.0, ships_see_nm = 0.0;
    double warned_after_sec = 0.0; // From the first civil crew that sees it to everybody who listens.
    double quiet_after_sec = 0.0;
    double same_fight_nm = 0.0;
};

inline Settings read(const nlohmann::json& file) {
    const auto number = [](const nlohmann::json& from, const char* what, double least, double most) {
        const double v = from.at(what).get<double>();
        if (!std::isfinite(v) || v < least || v > most) throw std::runtime_error(std::string(what) + " is out of range");
        return v;
    };
    Settings s;
    s.aircraft_see_nm = number(file.at("aircraft"), "sees_nm", 0.0, 200.0);
    s.aircraft_keep_off_nm = number(file.at("aircraft"), "keeps_off_nm", 1.0, 300.0);
    s.aircraft_look_ahead_nm = number(file.at("aircraft"), "looks_ahead_nm", s.aircraft_keep_off_nm, 3000.0);
    s.ships_see_nm = number(file.at("ships"), "sees_nm", 0.0, 200.0);
    s.warned_after_sec = number(file, "warned_after_sec", 0.0, 3600.0);
    s.quiet_after_sec = number(file, "quiet_after_min", 1.0, 1440.0) * 60.0;
    s.same_fight_nm = number(file, "same_fight_nm", 1.0, 100.0);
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
    const auto supplied = parse(root / "config" / "civilians.json");
    const auto own = player_folder::of(root) / "civilians.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

} // namespace game_civilians
