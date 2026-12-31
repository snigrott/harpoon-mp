#pragma once
#include "player_folder.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

// GR-088: the values of config/weapons.json, with what player/weapons.json changes in them.
namespace weapon_settings {

inline constexpr int SMALL_CRAFT_SIZE = 5; // Size F; A is 0.

struct Settings {
    int turning_sea = 10, turning_sea_small = 10, fixed_sea = 10; // 10: no sea stops them.
    double sam_low_m = 0.0, friendly_deg = 0.0, land_nm = 0.0;
    int land_generation = 0;
    double radar_hit = 0.0, radar_silent = 0.0, radar_hears_nm = 0.0; // GR-115.
    bool sea_stops(int sea_state, int size, bool turns) const {
        return sea_state >= (!turns ? fixed_sea : size >= SMALL_CRAFT_SIZE ? turning_sea_small : turning_sea);
    }
};

// Harpoon V does not say which launchers turn. A missile for ships stands in a fixed box or tube unless the launcher
// has the bow or the stern to itself; launchers for aircraft and submarines turn, but for the vertical ones.
inline bool launcher_turns(const std::string& arc, bool against_ships) {
    if (arc.empty() || arc == "ALL" || arc == "BOW") return false;
    return arc == "F" || arc == "A" || arc == "F/A" || !against_ships;
}

inline Settings read(const nlohmann::json& file) {
    const auto number = [&](const char* part, const char* name, double most) {
        if (!file.is_object() || !file.contains(part) || !file.at(part).is_object()) throw std::runtime_error(std::string("needs \"") + part + "\"");
        const auto value = file.at(part).value(name, nlohmann::json());
        if (!value.is_number() || !(value.get<double>() >= 0.0 && value.get<double>() <= most))
            throw std::runtime_error(std::string("\"") + name + "\" needs a number from 0 to " + std::to_string(static_cast<int>(most)));
        return value.get<double>();
    };
    Settings s;
    s.turning_sea = static_cast<int>(number("sea", "turning_launchers", 10));
    s.turning_sea_small = static_cast<int>(number("sea", "turning_launchers_small_craft", 10));
    s.fixed_sea = static_cast<int>(number("sea", "fixed_launchers", 10));
    s.sam_low_m = number("sam", "low_m", 30000);
    s.friendly_deg = number("sam", "friendly_deg", 180);
    s.radar_hit = number("anti_radiation", "hit_percent", 100) / 100.0;
    s.radar_silent = number("anti_radiation", "silent_share_percent", 100) / 100.0;
    s.radar_hears_nm = number("anti_radiation", "hears_nm", 1000);
    s.land_generation = static_cast<int>(number("seeker_near_land", "generation", 4));
    s.land_nm = number("seeker_near_land", "within_nm", 60);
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
    const auto supplied = parse(root / "config" / "weapons.json");
    const auto own = player_folder::of(root) / "weapons.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

} // namespace weapon_settings
