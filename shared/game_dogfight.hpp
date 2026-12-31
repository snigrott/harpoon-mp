#pragma once
#include "game_air_gun.hpp"
#include "player_folder.hpp"
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// GR-094: what a pilot is doing at close range, and the values that decide it (config/dogfight.json).
namespace game_dogfight {

struct Settings {
    double least_rating = 0.0;                      // Aircraft that turn worse than this do not look for a dogfight,
    double least_with_gun = 0.0;                    // nor worse than this those that have nothing but a gun.
    double fight_nm = 0.0, break_nm = 0.0, nose_deg = 0.0;
    double outnumbered = 0.0;
    double burner_nm = 0.0, clear_nm = 0.0;         // Leaving: on afterburner while they are this close, and until they are this far.
    double out_of_sight_sec = 0.0, vague_nm = 0.0;  // What he knows of the other must be at least this good.
    double obeys_sec = 0.0;                         // After an order from the player.
    // GR-096.
    double eyes_nm = 0.0;                           // One in sight this close is never let out of the eyes,
    double blind_deg = 0.0;                         // unless he is this close to straight behind.
    double missile_trail_nm = 0.0;
    game_air_gun::Skill gun;
    // GR-119: the steepest climb and dive of a fight, how fast he changes from one to the other, and by how much
    // he goes down to win speed or up to lose it.
    double climb_deg = 0.0, dive_deg = 0.0, pull_mps2 = 0.0, dive_m = 0.0, climb_m = 0.0, too_fast_kts = 0.0, lowest_m = 0.0;
    double pulls_deg = 0.0; // The nose of a fighter that pulls points this much above the way it flies.
    // GR-107.
    game_air_gun::Gunners gunners;
    double speed_lost = 0.0, turn_lost = 0.0;       // By an aircraft that is all but lost.
    double goes_home_from = 0.0, repair_hours = 0.0; // Share of its damage points that is gone; time for all of them.
};

inline Settings read(const nlohmann::json& j) {
    const auto of = [](const nlohmann::json& from, const char* key, double least, double most) {
        const double v = from.at(key).get<double>();
        if (!std::isfinite(v) || v < least || v > most) throw std::runtime_error(std::string(key) + " is out of range");
        return v;
    };
    const auto number = [&](const char* key, double least, double most) { return of(j, key, least, most); };
    Settings s;
    s.least_rating = number("least_maneuver_rating", 0.0, 10.0);
    s.least_with_gun = number("least_rating_with_gun_only", 0.0, 10.0);
    s.fight_nm = number("fight_within_nm", 0.0, 50.0);
    s.break_nm = number("break_within_nm", 0.0, 20.0);
    s.nose_deg = number("nose_on_deg", 5.0, 90.0);
    s.outnumbered = number("outnumbered_by", 1.0, 100.0);
    s.burner_nm = number("afterburner_away_within_nm", 0.0, 100.0);
    s.clear_nm = number("clear_at_nm", 0.0, 200.0);
    s.out_of_sight_sec = number("out_of_sight_sec", 1.0, 300.0);
    s.vague_nm = number("vague_beyond_nm", 0.05, 20.0);
    s.obeys_sec = number("obeys_player_sec", 0.0, 3600.0);
    s.eyes_nm = number("keeps_eyes_on_within_nm", 0.0, 10.0);
    s.blind_deg = number("blind_astern_deg", 0.0, 90.0);
    s.missile_trail_nm = number("stays_behind_with_missiles_nm", 0.1, 5.0);
    const auto& up = j.at("up_and_down");
    s.climb_deg = of(up, "climb_deg", 0.0, 80.0); s.dive_deg = of(up, "dive_deg", 0.0, 80.0); s.pull_mps2 = of(up, "pull_mps2", 1.0, 80.0);
    s.dive_m = of(up, "dive_m", 0.0, 10000.0); s.climb_m = of(up, "climb_m", 0.0, 10000.0);
    s.too_fast_kts = of(up, "too_fast_kts", 0.0, 1000.0); s.lowest_m = of(up, "lowest_m", 50.0, 5000.0);
    s.pulls_deg = of(up, "nose_off_path_deg", 0.0, 45.0);
    const auto& gun = j.at("gun");
    s.gun.burst_sec = of(gun, "burst_sec", 0.1, 10.0); s.gun.pause_sec = of(gun, "pause_sec", 0.0, 60.0);
    s.gun.nearest_m = of(gun, "nearest_m", 0.0, 2000.0); s.gun.farthest_m = of(gun, "farthest_m", 100.0, 5000.0);
    s.gun.aim_within_deg = of(gun, "aim_within_deg", 0.1, 45.0); s.gun.steady_sec = of(gun, "steady_sec", 0.0, 30.0);
    s.gun.scatter_mrad = of(gun, "scatter_mrad", 0.5, 100.0); s.gun.turn_surprise = of(gun, "turn_not_foreseen", 0.0, 1.0);
    s.gun.hundred_gram_dp = of(gun, "damage_of_100_g_shell", 0.0, 100.0); s.gun.weight_power = of(gun, "damage_grows_with_weight_power", 0.0, 3.0);
    const auto& gunners = j.at("gunners");
    s.gunners.burst_sec = of(gunners, "burst_sec", 0.1, 10.0); s.gunners.pause_sec = of(gunners, "pause_sec", 0.0, 60.0);
    s.gunners.steady_sec = of(gunners, "steady_sec", 0.0, 30.0); s.gunners.attacks_within_deg = of(gunners, "attacks_within_deg", 1.0, 180.0);
    for (auto [name, gunner] : {std::pair{"hand", &s.gunners.hand}, {"power", &s.gunners.power}, {"radar", &s.gunners.radar}})
        *gunner = {of(gunners.at(name), "farthest_m", 50.0, 5000.0), of(gunners.at(name), "scatter_mrad", 0.5, 100.0)};
    const auto& damaged = j.at("damaged");
    s.speed_lost = of(damaged, "speed_lost", 0.0, 0.9); s.turn_lost = of(damaged, "turn_lost", 0.0, 1.0);
    s.goes_home_from = of(damaged, "goes_home_from", 0.0, 1.0); s.repair_hours = of(damaged, "repair_hours", 0.0, 1000.0);
    return s;
}

inline Settings load(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "dogfight.json");
    const auto own = player_folder::of(root) / "dogfight.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

// While he fights he leaves his ordered course, speed and height. The orders are kept for afterwards.
enum class Move : uint8_t { None, Attack, Break, Leave };
struct Plan {
    Move move = Move::None;
    uint32_t opponent = 0;
    double course_deg = 0.0, speed_kts = 0.0;
    std::optional<double> height_m;
    uint32_t helps = 0; // GR-119: the friend whose attacker this is.
    bool hard = false; // Worth losing speed for.
    bool active() const { return move != Move::None; }
};
struct State {
    Plan plan;
    double next_sec = 0.0, obeys_until_sec = -1.0, told_sec = -1.0e9;
    bool climbs = false;                      // It holds the height of the fight,
    std::optional<double> ordered_height_m;   // and this is what was ordered before.
    // GR-096.
    game_air_gun::Gun gun;
    int rounds = 0;
    double aims_since_sec = -1.0, fires_again_sec = 0.0;
    double turn_deg_per_sec = 0.0;            // How it turns at the moment.
    std::optional<double> height_before_m;    // GR-119: at its last step.
    double climb_mps = 0.0;
    double shell_damage = 0.0;                // Taken from guns.
    double length_m = 0.0, span_m = 0.0, height_m = 0.0;
    // GR-107.
    std::vector<game_air_gun::Mount> mounts;
    bool goes_on_damaged = false;             // Told to go on after the return began.
};

} // namespace game_dogfight
