#pragma once
#include "player_folder.hpp"
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>

// GR-094: what a pilot is doing at close range, and the values that decide it (config/dogfight.json).
namespace game_dogfight {

struct Settings {
    double least_rating = 0.0;                      // Aircraft that turn worse than this do not look for a dogfight.
    double fight_nm = 0.0, break_nm = 0.0, nose_deg = 0.0;
    double outnumbered = 0.0;
    double burner_nm = 0.0, clear_nm = 0.0;         // Leaving: on afterburner while they are this close, and until they are this far.
    double out_of_sight_sec = 0.0, vague_nm = 0.0;  // What he knows of the other must be at least this good.
    double obeys_sec = 0.0;                         // After an order from the player.
};

inline Settings read(const nlohmann::json& j) {
    const auto number = [&](const char* key, double least, double most) {
        const double v = j.at(key).get<double>();
        if (!std::isfinite(v) || v < least || v > most) throw std::runtime_error(std::string(key) + " is out of range");
        return v;
    };
    Settings s;
    s.least_rating = number("least_maneuver_rating", 0.0, 10.0);
    s.fight_nm = number("fight_within_nm", 0.0, 50.0);
    s.break_nm = number("break_within_nm", 0.0, 20.0);
    s.nose_deg = number("nose_on_deg", 5.0, 90.0);
    s.outnumbered = number("outnumbered_by", 1.0, 100.0);
    s.burner_nm = number("afterburner_away_within_nm", 0.0, 100.0);
    s.clear_nm = number("clear_at_nm", 0.0, 200.0);
    s.out_of_sight_sec = number("out_of_sight_sec", 1.0, 300.0);
    s.vague_nm = number("vague_beyond_nm", 0.05, 20.0);
    s.obeys_sec = number("obeys_player_sec", 0.0, 3600.0);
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
    bool hard = false; // Worth losing speed for.
    bool active() const { return move != Move::None; }
};
struct State {
    Plan plan;
    double next_sec = 0.0, obeys_until_sec = -1.0, told_sec = -1.0e9;
    bool climbs = false;                      // It holds the height of the fight,
    std::optional<double> ordered_height_m;   // and this is what was ordered before.
};

} // namespace game_dogfight
