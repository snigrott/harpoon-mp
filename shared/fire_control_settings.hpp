#pragma once
#include "player_folder.hpp"
#include <nlohmann/json.hpp>
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string>

// GR-083: the values of config/fire_control.json, with what player/fire_control.json changes in them.
namespace fire_control_settings {

inline constexpr int NEWEST_GENERATION = 6;

struct Settling {
    double start_share = 0.0, free_nm = 0.0, sec_per_nm = 0.0;
    std::array<double, NEWEST_GENERATION> by_generation{1.0, 1.0, 1.0, 1.0, 1.0, 1.0};
    // How long a target at this range has to be tracked, by the generation of the combat system.
    double seconds(double range_nm, int generation) const {
        return sec_per_nm * std::max(0.0, range_nm - free_nm) * by_generation[static_cast<size_t>(std::clamp(generation, 1, NEWEST_GENERATION) - 1)];
    }
};
struct Settings {
    Settling active, passive;
    std::array<double, NEWEST_GENERATION> sonar_contacts{64, 64, 64, 64, 64, 64}, wire_torpedoes{4, 4, 4, 4, 4, 4};
    static size_t at(int generation) { return static_cast<size_t>(std::clamp(generation, 1, NEWEST_GENERATION) - 1); }
    int sonar_contacts_of(int generation) const { return static_cast<int>(sonar_contacts[at(generation)]); }
    int wire_torpedoes_of(int generation) const { return static_cast<int>(wire_torpedoes[at(generation)]); }
};

inline Settings read(const nlohmann::json& file) {
    const auto part = [&](const char* key) {
        if (!file.is_object() || !file.contains(key) || !file.at(key).is_object()) throw std::runtime_error(std::string("needs \"") + key + "\"");
        const auto& from = file.at(key);
        const auto number = [&](const nlohmann::json& value, const char* name) {
            if (!value.is_number() || !std::isfinite(value.get<double>()) || value.get<double>() < 0.0) throw std::runtime_error(std::string("\"") + name + "\" needs numbers of zero or more");
            return value.get<double>();
        };
        Settling s;
        s.free_nm = number(from.value("free_nm", nlohmann::json()), "free_nm");
        s.sec_per_nm = number(from.value("sec_per_nm", nlohmann::json()), "sec_per_nm");
        s.start_share = number(from.value("start_percent", nlohmann::json()), "start_percent") / 100.0;
        const auto list = from.value("by_generation", nlohmann::json());
        if (!list.is_array() || list.size() != s.by_generation.size()) throw std::runtime_error("\"by_generation\" needs six numbers");
        for (size_t i = 0; i < list.size(); ++i) s.by_generation[i] = number(list[i], "by_generation");
        return s;
    };
    Settings settings{part("active"), part("passive")};
    for (auto [key, into] : {std::pair{"sonar_contacts", &settings.sonar_contacts}, std::pair{"wire_torpedoes", &settings.wire_torpedoes}}) {
        const auto list = file.value(key, nlohmann::json());
        if (!list.is_array() || list.size() != into->size()) throw std::runtime_error(std::string("\"") + key + "\" needs six numbers");
        for (size_t i = 0; i < list.size(); ++i) {
            if (!list[i].is_number_integer() || list[i].get<int>() < 0) throw std::runtime_error(std::string("\"") + key + "\" needs whole numbers of zero or more");
            (*into)[i] = list[i].get<double>();
        }
    }
    return settings;
}

// A player's file that cannot be used is left out, and problem says why.
inline Settings load(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "fire_control.json");
    const auto own = player_folder::of(root) / "fire_control.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

} // namespace fire_control_settings
