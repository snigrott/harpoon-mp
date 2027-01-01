#pragma once
// GR-108, GR-109, GR-121: magnetic detectors, infrared sensors and the cameras of ships, and the values that say how far they reach
// (config/detectors.json). What they find is in magnetic.cpp and infrared.cpp.
#include "../player_folder.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

namespace detectors {

// Numbers that no sensor of the database has, for the evidence of a platform.
inline constexpr int MAGNETIC_ID = 1900000001, INFRARED_ID = 1900000002;

struct Infrared {
    std::string name;
    double range_nm = 0.0;
    bool camera = true;       // All round, and shows a picture. Otherwise a search-and-track set in a fighter's nose.
    bool scanner = false;     // GR-121: turns on a ship's mast and warns of whatever is warm, missiles too. Shows no picture.
    bool needs_a_cue = false; // GR-121: a ship's camera is narrow, and is turned to what the side has found already.
};
// What an aircraft carries, from "sensor_fit" in its record, or a ship among its sensors.
struct Fit {
    std::string magnetic; // Empty: none.
    std::vector<Infrared> infrared;
};

struct Settings {
    double reach_m = 0.0, hull_t = 0.0, sure_within = 0.0, position_error_nm = 0.0;
    std::array<double, 7> ship_side_nm{};
    double ship_end_on = 0.0, behind_nm = 0.0, ahead = 0.0, afterburner = 0.0, propeller = 0.0, search_range_nm = 0.0, sector_deg = 0.0;
    std::map<std::string, double> rain;
    double range_error = 0.0, named_within = 0.0;
    // GR-121, of ships.
    double scanner_range_nm = 0.0, missile_nm = 0.0, supersonic = 0.0, scanner_aircraft = 0.0, scanner_range_error = 0.0;
    double camera_magnifies = 0.0, camera_daylight_pct = 0.0, camera_low_light_pct = 0.0, camera_names_within = 0.0;
};

inline Fit read_fit(const nlohmann::json& record) {
    Fit fit;
    if (const auto list = record.find("sensor_fit"); list != record.end())
        for (const auto& item : *list) {
            const std::string type = item.value("type", std::string{}), model = item.value("model", std::string{});
            if (type == "magnetic anomaly detector") fit.magnetic = model;
            else if (type.starts_with("infrared") && (type.find("camera") != std::string::npos || type.find("track") != std::string::npos)) {
                const double range = item.contains("range_nm") && item.at("range_nm").is_number() ? item.at("range_nm").get<double>() : 0.0;
                if (range > 0.0) fit.infrared.push_back({model, range, type != "infrared search and track"});
            }
        }
    return fit;
}

inline Settings read(const nlohmann::json& j) {
    const auto of = [](const nlohmann::json& from, const char* key, double least, double most) {
        const double v = from.at(key).get<double>();
        if (!std::isfinite(v) || v < least || v > most) throw std::runtime_error(std::string(key) + " is out of range");
        return v;
    };
    Settings s;
    const auto& m = j.at("magnetic");
    s.reach_m = of(m, "reach_m", 0.0, 5000.0); s.hull_t = of(m, "of_a_hull_of_t", 1.0, 1.0e5);
    s.sure_within = of(m, "sure_within", 0.0, 1.0); s.position_error_nm = of(m, "position_error_nm", 0.01, 5.0);
    const auto& i = j.at("infrared");
    const auto& sizes = i.at("ship_from_the_side_nm");
    if (!sizes.is_array() || sizes.size() != s.ship_side_nm.size()) throw std::runtime_error("ship_from_the_side_nm needs seven numbers, for sizes A to G");
    for (size_t n = 0; n < s.ship_side_nm.size(); ++n) s.ship_side_nm[n] = sizes.at(n).get<double>();
    s.ship_end_on = of(i, "ship_end_on", 0.0, 1.0);
    s.behind_nm = of(i, "aircraft_from_behind_nm", 0.0, 200.0); s.ahead = of(i, "aircraft_from_ahead", 0.0, 1.0);
    s.afterburner = of(i, "afterburner", 1.0, 5.0); s.propeller = of(i, "propeller_or_rotor", 0.0, 1.0);
    s.search_range_nm = of(i, "for_a_search_range_of_nm", 1.0, 500.0); s.sector_deg = of(i, "search_and_track_deg", 1.0, 180.0);
    for (const char* rain : {"none", "light", "moderate", "heavy", "torrential"}) s.rain[rain] = of(i.at("rain"), rain, 0.0, 1.0);
    s.range_error = of(i, "range_error", 0.0, 1.0); s.named_within = of(i, "ship_named_within", 0.0, 1.0);
    const auto& scanner = j.at("ship_scanner");
    s.scanner_range_nm = of(scanner, "for_a_range_of_nm", 1.0, 100.0); s.missile_nm = of(scanner, "missile_nm", 0.0, 100.0);
    s.supersonic = of(scanner, "supersonic_missile", 1.0, 10.0); s.scanner_aircraft = of(scanner, "aircraft", 0.0, 10.0);
    s.scanner_range_error = of(scanner, "range_error", 0.0, 1.0);
    const auto& camera = j.at("ship_camera");
    s.camera_magnifies = of(camera, "sees_farther", 1.0, 10.0); s.camera_names_within = of(camera, "names_within", 0.0, 1.0);
    s.camera_daylight_pct = of(camera, "daylight_needs_visibility_pct", 0.0, 100.0); s.camera_low_light_pct = of(camera, "low_light_needs_visibility_pct", 0.0, 100.0);
    return s;
}

// GR-121: a scanner has the category "infrared", a camera says so in "camera".
inline void fit_ship(Fit& fit, const nlohmann::json& sensor) {
    const auto attributes = sensor.value("game_attributes", nlohmann::json::object());
    const bool scanner = sensor.value("category", std::string{}) == "infrared";
    if (!scanner && attributes.value("camera", std::string{}) != "infrared") return;
    const double range = attributes.at("max_range_nm").get<double>();
    if (!std::isfinite(range) || range <= 0.0) throw std::runtime_error("infrared sensor " + std::to_string(sensor.at("sensor_id").get<int>()) + " needs a range");
    // Cameras first: they tell more.
    fit.infrared.insert(scanner ? fit.infrared.end() : fit.infrared.begin(), {sensor.value("name", std::string("Infrared")), range, !scanner, scanner, !scanner});
}

inline Settings load(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "detectors.json");
    const auto own = player_folder::of(root) / "detectors.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

// ---- GR-108: steel bends the magnetic field of the Earth, less with the cube of the distance ----

inline double magnetic_reach_m(const Settings& s, double displacement_t) { return s.reach_m * std::cbrt(std::max(displacement_t, 1.0) / s.hull_t); }
inline double magnetic_chance(const Settings& s, double slant_m, double reach_m) {
    if (slant_m > reach_m) return 0.0;
    const double sure = s.sure_within * reach_m;
    return slant_m <= sure ? 1.0 : 1.0 - 0.9 * (slant_m - sure) / std::max(reach_m - sure, 1.0);
}

// ---- GR-109: heat ----

// size: 0 to 6 for A to G. off_end_deg: 0 seen from right ahead or astern, 90 from the side.
inline double ship_heat_nm(const Settings& s, int size, double off_end_deg) {
    const double across = std::abs(std::sin(off_end_deg * 3.14159265358979323846 / 180.0));
    return s.ship_side_nm[static_cast<size_t>(std::clamp(size, 0, 6))] * (s.ship_end_on + (1.0 - s.ship_end_on) * across);
}
// off_tail_deg: 0 seen from right behind, into the exhaust.
inline double aircraft_heat_nm(const Settings& s, double off_tail_deg, bool jet, bool afterburner) {
    const double behind = 0.5 + 0.5 * std::cos(off_tail_deg * 3.14159265358979323846 / 180.0);
    return s.behind_nm * (s.ahead + (1.0 - s.ahead) * behind) * (jet ? 1.0 : s.propeller) * (afterburner ? s.afterburner : 1.0);
}

// GR-121. What a scanner of scanner_range_nm finds. Friction warms what flies faster than sound.
inline double missile_heat_nm(const Settings& s, double speed_kts) {
    constexpr double SOUND_KTS = 661.5;
    return s.missile_nm * (speed_kts > SOUND_KTS ? s.supersonic : 1.0);
}

} // namespace detectors
