#pragma once
// GR-113: reads config/mines.json, what a player changes of it, and the records of mines.
#include "game_mines.hpp"
#include "player_folder.hpp"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace mine_settings {

inline double number(const nlohmann::json& from, const char* key, double least, double most) {
    const double v = from.at(key).get<double>();
    if (!std::isfinite(v) || v < least || v > most) throw std::runtime_error(std::string(key) + " is out of range");
    return v;
}
inline game_mines::Settings read(const nlohmann::json& j) {
    game_mines::Settings s;
    const auto row = [&](const char* key, std::array<double, 7>& out) {
        const auto& list = j.at("hit_yards").at(key);
        if (!list.is_array() || list.size() != out.size()) throw std::runtime_error(std::string("hit_yards.") + key + " needs seven numbers, for sizes A to G");
        for (size_t i = 0; i < out.size(); ++i) {
            out[i] = list[i].get<double>();
            if (!std::isfinite(out[i]) || out[i] < 0.0 || out[i] > 2000.0) throw std::runtime_error(std::string("hit_yards.") + key + " is out of range");
        }
    };
    row("contact", s.contact); row("influence", s.influence);
    s.acoustic_from_kts = number(j, "acoustic_from_kts", 0.0, 60.0); s.pressure_below_kts = number(j, "pressure_below_kts", 0.0, 60.0);
    s.supertanker_t = number(j, "supertanker_t", 0.0, 1.0e7); s.supertanker = number(j, "supertanker_factor", 1.0, 5.0); s.scattered = number(j, "scattered_factor", 0.0, 1.0);
    double before = 0.0;
    for (const auto& step : j.at("damage_shares")) {
        const double to = number(step, "to", 0.0, 1.0);
        if (to <= before) throw std::runtime_error("damage_shares: \"to\" must grow");
        s.damage.emplace_back(before = to, number(step, "share", 0.0, 1.0));
    }
    if (before != 1.0) throw std::runtime_error("damage_shares must end at 1.0");
    s.shallow_share = number(j, "shallow_share", 0.0, 1.0);
    s.least_contact_yd = number(j.at("least_spacing_yd"), "contact", 1.0, 2000.0); s.least_influence_yd = number(j.at("least_spacing_yd"), "influence", 1.0, 2000.0);
    s.most_yd = number(j, "most_spacing_yd", 100.0, 10000.0);
    const auto& air = j.at("aircraft_spacing_yd");
    if (!air.is_array() || air.size() != 2) throw std::runtime_error("aircraft_spacing_yd needs two numbers");
    s.air_least_yd = air[0].get<double>(); s.air_most_yd = air[1].get<double>();
    if (!(s.air_least_yd > 0.0 && s.air_least_yd <= s.air_most_yd && s.air_most_yd <= 10000.0)) throw std::runtime_error("aircraft_spacing_yd is out of range");
    s.least_gap_yd = number(j, "least_line_gap_yd", 1.0, 5000.0); s.gap_yd = number(j, "line_gap_yd", s.least_gap_yd, 5000.0);
    s.case_depth_m = number(j, "case_depth_m", 0.0, 1000.0);
    s.arms_sec = number(j, "arms_after_sec", 0.0, 86400.0); s.arms_deep_sec = number(j, "arms_after_deep_sec", 0.0, 86400.0);
    const auto& laying = j.at("laying");
    const auto& rates = laying.at("mines_in_three_minutes");
    for (const auto& [key, layer] : {std::pair{"minelayer", game_mines::Layer::Minelayer}, std::pair{"rails", game_mines::Layer::Rails},
                                     std::pair{"converted", game_mines::Layer::Converted}, std::pair{"other", game_mines::Layer::Other}})
        s.per_turn[static_cast<size_t>(layer)] = number(rates, key, 0.1, 1000.0);
    s.ship_kts = number(laying, "ship_most_kts", 1.0, 60.0); s.submarine_kts = number(laying, "submarine_most_kts", 1.0, 60.0);
    s.reload_turns = number(laying, "submarine_reload_turns", 0.0, 20.0);
    s.ship_sea = static_cast<int>(number(laying, "ship_most_sea", 0.0, 9.0)); s.submarine_sea = static_cast<int>(number(laying, "submarine_most_sea", 0.0, 9.0));
    s.highest_m = number(laying, "aircraft_highest_m", 0.0, 20000.0); s.longest_nm = number(laying, "longest_line_nm", 0.1, 200.0);
    s.margin_nm = number(j, "own_field_margin_nm", 0.0, 5.0);
    return s;
}
inline game_mines::Settings load(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "mines.json");
    const auto own = player_folder::of(root) / "mines.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

// A record of category "mine".
inline game_mines::Type read_type(const nlohmann::json& record) {
    game_mines::Type t;
    t.id = record.at("weapon_id").get<int>();
    t.name = record.at("name").get<std::string>();
    try {
        const auto& game = record.at("game_attributes");
        const auto& mine = game.at("mine");
        const auto bits = [](const nlohmann::json& list, std::initializer_list<std::pair<const char*, uint8_t>> words) {
            uint8_t all = 0;
            for (const auto& entry : list) {
                const auto word = entry.get<std::string>();
                const auto found = std::find_if(words.begin(), words.end(), [&](const auto& w) { return word == w.first; });
                if (found == words.end()) throw std::runtime_error("unknown word " + word);
                all = static_cast<uint8_t>(all | found->second);
            }
            if (!all) throw std::runtime_error("an empty list");
            return all;
        };
        t.fuzes = bits(mine.at("fuzes"), {{"contact", game_mines::CONTACT}, {"magnetic", game_mines::MAGNETIC}, {"acoustic", game_mines::ACOUSTIC}, {"pressure", game_mines::PRESSURE}});
        t.laid_by = bits(mine.at("laid_by"), {{"ship", game_mines::BY_SHIP}, {"submarine", game_mines::BY_SUBMARINE}, {"aircraft", game_mines::BY_AIRCRAFT}});
        t.moored = mine.at("moored").get<bool>();
        t.generation = static_cast<int>(number(mine, "generation", 1.0, 4.0));
        t.max_water_m = number(mine, "max_water_m", 1.0, 11000.0);
        t.damage_dp = number(game, "damage_dp", 0.1, 10000.0);
        if (t.contact() && (t.fuzes != game_mines::CONTACT || !t.moored)) throw std::runtime_error("a contact mine is moored and has no other fuze");
    } catch (const std::exception& e) { throw std::runtime_error("mine " + t.name + ": " + e.what()); }
    return t;
}
inline game_mines::Layer layer_named(const std::string& word) {
    using game_mines::Layer;
    if (word == "minelayer") return Layer::Minelayer;
    if (word == "rails") return Layer::Rails;
    if (word == "converted") return Layer::Converted;
    if (word == "other") return Layer::Other;
    throw std::runtime_error("unknown kind of minelayer: " + word);
}

} // namespace mine_settings
