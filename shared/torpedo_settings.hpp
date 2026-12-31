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

// GR-087: the values of config/torpedoes.json, with what player/torpedoes.json changes in them, and what they mean.
namespace torpedo_settings {

struct Wire {
    double at_launch = 0.0, after_miss = 1.0, period_sec = 180.0, turn_deg = 45.0, helicopter_kts = 50.0;
    std::array<double, 3> up_to_kts{};
    std::array<double, 4> speed{}, speed_and_turn{};
    // Chance in each period that the wire breaks.
    double breaks(double speed_kts, bool turned_or_dived) const {
        size_t row = 0;
        while (row < up_to_kts.size() && speed_kts > up_to_kts[row]) ++row;
        return (turned_or_dived ? speed_and_turn : speed)[row];
    }
};
struct Seeker {
    std::array<double, 4> passive_share{}, shallow_share{};
    double coated_share = 1.0;
    static size_t at(int generation) { return static_cast<size_t>(std::clamp(generation, 1, 4) - 1); }
    double passive_nm(double range_nm, int generation) const { return range_nm * passive_share[at(generation)]; }
    // noise: 0 is quiet, 3 noisy, -3 very quiet and so on. Each step doubles or halves the range at which it is heard.
    double reach_nm(double range_nm, int generation, double noise, bool coated, bool shallow) const {
        const double pinging = range_nm * (coated ? coated_share : 1.0) * (shallow ? shallow_share[at(generation)] : 1.0);
        return std::max(pinging, passive_nm(range_nm, generation) * std::clamp(std::exp2(noise / 3.0), 0.25, 2.0));
    }
};
struct Search {
    double circle_nm = 0.5, apart_deg = 15.0, interference_times = 2.0;
    double turn_deg_per_sec(double speed_kts) const { return 360.0 * speed_kts / 3600.0 / (circle_nm * 3.14159265358979323846); }
    // One circle below the layer, the next one above it.
    bool above_layer(double run_nm) const { return static_cast<long>(run_nm / (circle_nm * 3.14159265358979323846)) % 2 == 1; }
};
struct Settings { Wire wire; Seeker seeker; Search search; };

inline Settings read(const nlohmann::json& file) {
    const auto number = [](const nlohmann::json& value, const std::string& name, double least, double most) {
        if (!value.is_number() || !(value.get<double>() >= least && value.get<double>() <= most))
            throw std::runtime_error("\"" + name + "\" needs a number from " + std::to_string(static_cast<int>(least)) + " to " + std::to_string(static_cast<int>(most)));
        return value.get<double>();
    };
    const auto part = [&](const char* name) -> const nlohmann::json& {
        if (!file.is_object() || !file.contains(name) || !file.at(name).is_object()) throw std::runtime_error(std::string("needs \"") + name + "\"");
        return file.at(name);
    };
    const auto one = [&](const nlohmann::json& from, const char* name, double least, double most) { return number(from.value(name, nlohmann::json()), name, least, most); };
    const auto list = [&](const nlohmann::json& from, const char* name, auto& into, double most, double divide) {
        const auto values = from.value(name, nlohmann::json());
        if (!values.is_array() || values.size() != into.size()) throw std::runtime_error(std::string("\"") + name + "\" needs " + std::to_string(into.size()) + " numbers");
        for (size_t i = 0; i < into.size(); ++i) into[i] = number(values[i], name, 0.0, most) / divide;
    };
    Settings s;
    const auto& wire = part("wire");
    s.wire.at_launch = one(wire, "breaks_at_launch_percent", 0, 100) / 100.0;
    s.wire.after_miss = one(wire, "breaks_after_miss_percent", 0, 100) / 100.0;
    s.wire.period_sec = one(wire, "period_sec", 1, 3600);
    s.wire.turn_deg = one(wire, "turn_deg", 0, 180);
    s.wire.helicopter_kts = one(wire, "helicopter_kts", 0, 1000);
    list(wire, "up_to_kts", s.wire.up_to_kts, 1000, 1);
    if (!std::is_sorted(s.wire.up_to_kts.begin(), s.wire.up_to_kts.end())) throw std::runtime_error("\"up_to_kts\" starts with the slowest");
    list(wire, "speed_percent", s.wire.speed, 100, 100);
    list(wire, "speed_and_turn_percent", s.wire.speed_and_turn, 100, 100);
    const auto& seeker = part("seeker");
    list(seeker, "passive_share", s.seeker.passive_share, 1, 1);
    list(seeker, "shallow_share", s.seeker.shallow_share, 1, 1);
    s.seeker.coated_share = one(seeker, "coated_share", 0, 1);
    const auto& search = part("search");
    s.search.circle_nm = number(search.value("circle_nm", nlohmann::json()), "circle_nm", 0, 10);
    if (s.search.circle_nm < 0.05) throw std::runtime_error("\"circle_nm\" needs at least 0.05");
    s.search.apart_deg = one(search, "apart_deg", 0, 180);
    s.search.interference_times = one(search, "interference_times", 0, 10);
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
    const auto supplied = parse(root / "config" / "torpedoes.json");
    const auto own = player_folder::of(root) / "torpedoes.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

} // namespace torpedo_settings
