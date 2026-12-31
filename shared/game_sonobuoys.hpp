#pragma once
// GR-110: sonobuoys. What an aircraft carries is in its record ("sonobuoys"), how they are used in config/sonobuoys.json.
// What a buoy hears is in shared/sensors/sonobuoys.cpp, when a computer pilot drops one in shared/doctrine/.
#include "player_folder.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

namespace game_sonobuoys {

struct Type {
    std::string name;
    BuoyKind kind = BuoyKind::Passive;
    int count = 0;
    double half_range_nm = 0.0; // For a 50% chance, as for every sonar (GR-022).
    bool directional = false;   // Tells a direction. The others only that something is near.
    double hours = 0.0;
    int generation = 3;
};
struct Rack {
    std::vector<Type> types;
    bool fitted() const { return !types.empty(); }
    int left(BuoyKind kind) const { int n = 0; for (const auto& t : types) if (t.kind == kind) n += t.count; return n; }
};
struct Buoy {
    uint32_t id = 0;
    Side side = Side::Neutral;
    double lon = 0.0, lat = 0.0, depth_m = 0.0;
    Type type;
    double works_from_sec = 0.0, until_sec = 0.0, next_scan_sec = 0.0;
    uint32_t heard_by = 0;      // The aircraft that receives its radio. Zero: nobody.
    double contact_sec = -1.0;  // When it last heard something.
    bool due = false;
};

struct Settings {
    double radio_nm = 0.0, highest_m = 0.0, between_sec = 0.0, works_after_sec = 0.0, listens_sec = 0.0, pings_sec = 0.0;
    double depth_m = 0.0, shallow_m = 0.0, bearing_error_deg = 0.0, place_error_nm = 0.0, alarm_sec = 0.0;
};
// Of a computer pilot.
struct Habits { double search_apart_nm = 4.0, kept = 0.5, contact_nm = 6.0, contact_apart_nm = 1.5, active_nm = 1.5; };

inline Rack read_rack(const nlohmann::json& game_attributes) {
    Rack rack;
    if (const auto list = game_attributes.find("sonobuoys"); list != game_attributes.end())
        for (const auto& j : *list) {
            Type t;
            t.name = j.at("name").get<std::string>();
            t.kind = j.at("kind").get<std::string>() == "active" ? BuoyKind::Active : BuoyKind::Passive;
            t.count = j.at("count").get<int>(); t.half_range_nm = j.at("range_nm").get<double>();
            t.directional = j.value("directional", false); t.hours = j.at("hours").get<double>(); t.generation = j.at("generation").get<int>();
            if (t.count < 0 || !(t.half_range_nm > 0.0) || !(t.hours > 0.0) || t.generation < 1 || t.generation > 6) throw std::runtime_error("invalid sonobuoy " + t.name);
            rack.types.push_back(t);
        }
    return rack;
}

inline double number(const nlohmann::json& from, const char* key, double least, double most) {
    const double v = from.at(key).get<double>();
    if (!std::isfinite(v) || v < least || v > most) throw std::runtime_error(std::string(key) + " is out of range");
    return v;
}
inline Settings read(const nlohmann::json& j) {
    Settings s;
    s.radio_nm = number(j, "radio_nm", 0.0, 200.0); s.highest_m = number(j, "highest_drop_m", 0.0, 20000.0); s.between_sec = number(j, "seconds_between_drops", 0.0, 600.0);
    s.works_after_sec = number(j, "works_after_sec", 0.0, 3600.0); s.listens_sec = number(j, "listens_every_sec", 1.0, 600.0); s.pings_sec = number(j, "pings_every_sec", 1.0, 600.0);
    s.depth_m = number(j, "depth_m", 1.0, 1000.0); s.shallow_m = number(j, "shallow_depth_m", 1.0, 1000.0);
    s.bearing_error_deg = number(j, "bearing_error_deg", 0.1, 45.0); s.place_error_nm = number(j, "place_error_nm", 0.0, 5.0);
    s.alarm_sec = number(j, "submarine_alarmed_sec", 0.0, 7200.0);
    return s;
}
inline Habits read_habits(const nlohmann::json& all) {
    const auto& j = all.at("computer");
    return {number(j, "search_apart_nm", 0.1, 50.0), number(j, "kept_for_a_contact", 0.0, 1.0), number(j, "contact_within_nm", 0.0, 50.0), number(j, "contact_apart_nm", 0.1, 20.0), number(j, "active_within_nm", 0.0, 20.0)};
}
inline nlohmann::json load(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "sonobuoys.json");
    const auto own = player_folder::of(root) / "sonobuoys.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); read(both); read_habits(both); return both; }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return supplied;
}

} // namespace game_sonobuoys
