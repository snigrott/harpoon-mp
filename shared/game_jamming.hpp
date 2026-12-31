#pragma once
// GR-123: noise that shortens the range of search radars, lanes of chaff that they do not see through, and chaff that
// distracts missiles. Values from config/jamming.json, with what player/jamming.json changes.
#include "geo.hpp"
#include "player_folder.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace game_jamming {

struct Settings {
    double main_lobe_deg = 4.0, main_lobe_times = 400.0, per_generation = 0.5, computer_nm = 200.0;
    double lane_sec = 1800.0, sinks_mps = 3.0, thick_m = 1500.0, doppler_share = 0.5;
    int doppler_generation = 4;
    double lure_fires_nm = 25.0, lure_sec = 360.0, lure_nm = 10.0, lure_share = 0.5, lure_per_generation = 0.75;
};

// Of a platform. halves_at_nm: see the settings file.
struct RadarJammer { std::string name; double halves_at_nm = 0.0; bool on = false; bool fitted() const { return halves_at_nm > 0.0; } };

// Noise as a multiple of the radar's own, for the third generation. The range falls with its fourth root.
inline double noise(const Settings& s, double halves_at_nm, double away_nm, bool looks_at_it) {
    constexpr double HALVES = 15.0; // (1 + 15) ^ -1/4 = 1/2.
    const double nearer = halves_at_nm / std::max(away_nm, 0.5);
    return HALVES * nearer * nearer * (looks_at_it ? s.main_lobe_times : 1.0);
}
inline double range_left(const Settings& s, double noise, int generation) {
    return noise <= 0.0 ? 1.0 : std::pow(1.0 + noise * std::pow(s.per_generation, std::max(generation, 1) - 3), -0.25);
}

// What an aircraft leaves behind on one straight leg.
struct Lane {
    geo::Place from, to;
    double height_m = 0.0, course_deg = 0.0, laid_sec = 0.0; // laid_sec: its last chaff.
};
struct Dispenser { double full_nm = 0.0, left_nm = 0.0; bool on = false; std::optional<size_t> leg; };

// Whether the line between two places passes through it. Heights are straight lines too.
inline bool between(const Lane& lane, geo::Place a, double a_m, geo::Place b, double b_m, double height_m, double thick_m) {
    const geo::Offset p = geo::offset(a, lane.from), q = geo::offset(a, lane.to), r = geo::offset(a, b);
    const geo::Offset leg = q - p;
    const double cross = r.east * leg.north - r.north * leg.east;
    if (std::abs(cross) < 1e-12) return false;
    const double along = (p.east * leg.north - p.north * leg.east) / cross, on_leg = (p.east * r.north - p.north * r.east) / cross;
    if (along <= 0.0 || along >= 1.0 || on_leg < 0.0 || on_leg > 1.0) return false;
    return std::abs(a_m + (b_m - a_m) * along - height_m) <= thick_m / 2.0;
}

// Chaff away from a ship: a second target for a missile that looks for one.
struct Lure { double lon = 0.0, lat = 0.0, until_sec = 0.0; uint32_t ship_id = 0; };
inline double lure_chance(const Settings& s, int seeker_generation) { return s.lure_share * std::pow(s.lure_per_generation, std::max(seeker_generation, 1) - 1); }

inline Settings read(const nlohmann::json& file) {
    const auto number = [](const nlohmann::json& from, const char* name, double least, double most) {
        const auto value = from.value(name, nlohmann::json());
        if (!value.is_number() || !(value.get<double>() >= least && value.get<double>() <= most)) throw std::runtime_error(std::string("\"") + name + "\" is not a number in its range");
        return value.get<double>();
    };
    Settings s;
    const auto &radar = file.at("radar_noise"), &lane = file.at("chaff_lane"), &lure = file.at("distraction");
    s.main_lobe_deg = number(radar, "main_lobe_deg", 0, 180); s.main_lobe_times = number(radar, "main_lobe_times", 1, 1e6);
    s.per_generation = number(radar, "per_generation", 0.01, 1); s.computer_nm = number(radar, "computer_jams_within_nm", 0, 1000);
    s.lane_sec = 60.0 * number(lane, "minutes", 0, 600); s.sinks_mps = number(lane, "sinks_mps", 0, 100); s.thick_m = number(lane, "thick_m", 10, 20000);
    s.doppler_generation = static_cast<int>(number(lane, "doppler_generation", 1, 20)); s.doppler_share = number(lane, "doppler_share", 0, 1);
    s.lure_fires_nm = number(lure, "fires_within_nm", 0, 200); s.lure_sec = number(lure, "stays_sec", 0, 7200); s.lure_nm = number(lure, "works_within_nm", 0, 100);
    s.lure_share = number(lure, "share", 0, 1); s.lure_per_generation = number(lure, "per_generation", 0.01, 1);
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
    const auto supplied = parse(root / "config" / "jamming.json");
    const auto own = player_folder::of(root) / "jamming.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

} // namespace game_jamming
