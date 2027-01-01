#pragma once
// GR-125, GR-126: how the computer attacks bases and what flies with it. Values from config/air_war.json, with what player/air_war.json changes.
#include "player_folder.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace air_war {

// The rule of engagement attack_bases, in the order of its choices.
enum class Bases : uint8_t { Never = 0, FromAfar = 1, WithCare = 2, PressHome = 3 };

inline constexpr std::array<std::pair<const char*, BasePart>, 5> PARTS{{{"runway", BasePart::Runway}, {"shelters", BasePart::Shelters},
    {"buildings", BasePart::Buildings}, {"defences", BasePart::Defences}, {"radar", BasePart::Radar}}};

// Without a file, as in a test of the commander alone, those of config/air_war.json.
struct Settings {
    std::array<int, static_cast<size_t>(BasePart::Count)> enough{0, 6, 8, 12, 6, 2}; // By BasePart.
    std::vector<BasePart> first{BasePart::Radar, BasePart::Shelters, BasePart::Buildings, BasePart::Runway};
    std::vector<BasePart> first_free{BasePart::Runway, BasePart::Shelters, BasePart::Buildings};
    std::vector<BasePart> first_light{BasePart::Shelters, BasePart::Buildings}; // GR-122: what makes no hole in a runway.
    double free_bomb_counts = 0.25; // Most of them miss.
    double afar_nm = 30.0, look_after_sec = 600.0, flying_seen_nm = 25.0, flying_seen_sec = 3600.0, shoots_nm = 40.0, shoots_sec = 14400.0, runway_again_sec = 10800.0;
    int missiles_from_one_ship = 8;
    int raid_aircraft = 4;
    double leave_within_min = 15.0, wait_sec = 900.0, bombing_run_nm = 25.0, free_bombs_from_m = 1500.0, light_weapons_from_m = 1000.0, guided_bombs_from_m = 6000.0, cruise_m = 7000.0, descend_nm = 50.0;
    double shell_every_sec = 30.0, shells_kept = 0.5, detour_nm = 15.0, detour_pressing_nm = 40.0, gun_range = 0.8, off_shore_nm = 2.0, enemy_nm = 40.0;
    // GR-126.
    int strikers_for_each_escort = 2, most_escorts = 2, kept_home = 2;
    double escort_ahead_nm = 8.0, escort_higher_m = 1000.0, escort_turns_nm = 50.0, escort_off_base_nm = 35.0, jammer_behind_nm = 10.0, jammer_off_target_nm = 60.0;
    int fighters_for_two_up = 8;
    double patrol_nm = 40.0, patrol_turns_nm = 80.0, threat_nm = 250.0, threat_sec = 7200.0, scramble_nm = 150.0;
    double meet_share = 0.75, meet_off_nm = 120.0, tanker_wait_sec = 2700.0, patrol_tanker_nm = 60.0, ship_fuel_nm = 20.0;
    bool operator==(const Settings&) const = default;
};

inline Settings read(const nlohmann::json& file) {
    const auto number = [](const nlohmann::json& from, const char* name, double least, double most) {
        const auto value = from.value(name, nlohmann::json());
        if (!value.is_number() || !(value.get<double>() >= least && value.get<double>() <= most)) throw std::runtime_error(std::string("\"") + name + "\" is not a number in its range");
        return value.get<double>();
    };
    const auto part = [](const std::string& name) {
        for (const auto& [key, value] : PARTS) if (name == key) return value;
        throw std::runtime_error("a base has no part \"" + name + "\"");
    };
    Settings s;
    const auto& bases = file.at("bases");
    for (const auto& [key, value] : PARTS) s.enough[static_cast<size_t>(value)] = static_cast<int>(number(bases.at("enough"), key, 0, 1000));
    for (const auto& [name, list] : {std::pair{"first", &s.first}, std::pair{"first_with_free_bombs", &s.first_free}, std::pair{"first_with_light_weapons", &s.first_light}}) {
        list->clear();
        for (const auto& key : bases.at(name)) list->push_back(part(key.get<std::string>()));
        if (list->empty()) throw std::runtime_error(std::string("\"") + name + "\" names no part");
    }
    s.free_bomb_counts = number(bases, "free_bomb_counts_percent", 1, 100) / 100.0;
    s.afar_nm = number(bases, "afar_nm", 0, 10000);
    s.missiles_from_one_ship = static_cast<int>(number(bases, "missiles_from_one_ship", 1, 100));
    s.look_after_sec = number(bases, "look_after_min", 0, 100000) * 60.0;
    s.flying_seen_nm = number(bases, "flying_seen_nm", 0, 1000);
    s.flying_seen_sec = number(bases, "flying_seen_min", 0, 100000) * 60.0;
    s.shoots_nm = number(bases, "shoots_nm", 0, 1000);
    s.shoots_sec = number(bases, "shoots_min", 0, 100000) * 60.0;
    s.runway_again_sec = number(bases, "runway_again_min", 0, 100000) * 60.0;
    const auto& raids = file.at("raids");
    s.raid_aircraft = static_cast<int>(number(raids, "aircraft", 1, 100));
    s.leave_within_min = number(raids, "leave_within_min", 0, 1000);
    s.wait_sec = number(raids, "wait_min", 0, 1000) * 60.0;
    s.bombing_run_nm = number(raids, "bombing_run_nm", 5, 1000);
    s.free_bombs_from_m = number(raids, "free_bombs_from_m", 100, 20000);
    s.light_weapons_from_m = number(raids, "light_weapons_from_m", 100, 20000);
    s.guided_bombs_from_m = number(raids, "guided_bombs_from_m", 100, 20000);
    s.cruise_m = number(raids, "cruise_m", 100, 20000);
    s.descend_nm = number(raids, "descend_nm", 5, 1000);
    const auto& shelling = file.at("shelling");
    s.shell_every_sec = number(shelling, "every_sec", 1, 100000);
    s.shells_kept = number(shelling, "shells_kept_percent", 0, 100) / 100.0;
    s.detour_nm = number(shelling, "detour_nm", 0, 1000);
    s.detour_pressing_nm = number(shelling, "detour_pressing_nm", 0, 1000);
    s.gun_range = number(shelling, "range_percent", 10, 100) / 100.0;
    s.off_shore_nm = number(shelling, "off_shore_nm", 0, 100);
    s.enemy_nm = number(shelling, "enemy_nm", 0, 1000);
    const auto& escorts = file.at("escorts");
    s.strikers_for_each_escort = static_cast<int>(number(escorts, "strikers_for_each", 1, 100));
    s.most_escorts = static_cast<int>(number(escorts, "most", 0, 100));
    s.kept_home = static_cast<int>(number(escorts, "fighters_kept_home", 0, 100));
    s.escort_ahead_nm = number(escorts, "ahead_nm", 0, 100);
    s.escort_higher_m = number(escorts, "higher_m", 0, 10000);
    s.escort_turns_nm = number(escorts, "turn_to_nm", 0, 500);
    s.escort_off_base_nm = number(escorts, "stay_off_base_nm", 0, 500);
    s.jammer_behind_nm = number(escorts, "jammer_behind_nm", 0, 200);
    s.jammer_off_target_nm = number(escorts, "jammer_off_target_nm", 0, 500);
    const auto& patrols = file.at("patrols");
    s.fighters_for_two_up = static_cast<int>(number(patrols, "fighters_for_two_up", 1, 1000));
    s.patrol_nm = number(patrols, "place_nm", 1, 200);
    s.patrol_turns_nm = number(patrols, "turn_to_nm", 0, 500);
    s.threat_nm = number(patrols, "threat_nm", 0, 5000);
    s.threat_sec = number(patrols, "threat_min", 0, 100000) * 60.0;
    s.scramble_nm = number(patrols, "unknown_within_nm", 0, 5000);
    const auto& fuel = file.at("fuel");
    s.meet_share = number(fuel, "meet_after_percent_of_radius", 10, 100) / 100.0;
    s.meet_off_nm = number(fuel, "meet_off_target_nm", 0, 1000);
    s.tanker_wait_sec = number(fuel, "wait_at_tanker_min", 1, 1000) * 60.0;
    s.patrol_tanker_nm = number(fuel, "patrol_to_tanker_nm", 0, 1000);
    s.ship_fuel_nm = number(fuel, "helicopter_to_ship_nm", 0, 1000);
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
    const auto supplied = parse(root / "config" / "air_war.json");
    const auto own = player_folder::of(root) / "air_war.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

} // namespace air_war
