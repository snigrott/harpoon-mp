#include "scenario_units.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

static void check(bool condition, const char* expression, int line) {
    if (!condition) {
        std::cerr << "Unit regression failed at line " << line << ": " << expression << '\n';
        std::abort();
    }
}
#define CHECK(x) check((x), #x, __LINE__)

static bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

int main() {
    static_assert(units::nm_to_m(1.0) == 1852.0);
    static_assert(units::m_to_nm(1852.0) == 1.0);
    static_assert(units::feet_to_m(1.0) == 0.3048);
    CHECK(near(units::mps_to_knots(units::knots_to_mps(20)), 20));
    CHECK(near(units::rad_to_degrees(units::degrees_to_rad(180)), 180));
    CHECK(near(units::kelvin_to_celsius(units::celsius_to_kelvin(15)), 15));
    const auto east = units::advance_planar({10, 20}, units::degrees_to_rad(90), 3.0, 10);
    CHECK(near(east.x_m, 40));
    CHECK(near(east.y_m, 20));
    const auto north = units::advance_planar({10, 20}, 0, 3, 10);
    CHECK(near(north.x_m, 10));
    CHECK(near(north.y_m, 50));

    auto si = nlohmann::json::parse(R"({
        "schema_version":"1.1",
        "map":{"distance_unit":"m"},
        "environment":{"visibility_m":null,"game_surface_horizon_scale_m":1852,
          "game_sensor_environment":{"terrain_screens":[
            {"min_x_m":-1852,"max_x_m":1852,"min_y_m":0,"max_y_m":3704}]}},
        "units":[{"position":{"x_m":1852,"y_m":-3704},"navigation":{"speed_mps":1.0}},
                 {"position":{"latitude":10,"longitude":20}}]
    })");
    auto normalized = si;
    scenario_units::adapt_scenario(normalized);
    CHECK(normalized.at("schema_version") == "1.0");
    CHECK(normalized.at("map").at("distance_unit") == "nm");
    CHECK(normalized.at("units").at(0).at("position").at("x_nm") == 1.0);
    CHECK(normalized.at("units").at(0).at("position").at("y_nm") == -2.0);
    CHECK(near(normalized.at("units").at(0).at("navigation").at("speed_kts").get<double>(), units::mps_to_knots(1)));
    CHECK(normalized.at("units").at(1).at("position") == si.at("units").at(1).at("position"));
    CHECK(normalized.at("environment").at("visibility_nm").is_null());
    CHECK(normalized.at("environment").at("game_surface_horizon_scale_nm") == 1.0);
    CHECK(normalized.at("environment").at("game_sensor_environment").at("terrain_screens").at(0).at("min_x_nm") == -1.0);
    CHECK(si.at("units").at(0).at("position").contains("x_m"));
    const auto once = normalized;
    scenario_units::adapt_scenario(normalized);
    CHECK(once == normalized);
    auto reject = [](nlohmann::json bad) {
        try { scenario_units::adapt_scenario(bad); }
        catch (const std::exception&) { return true; }
        return false;
    };
    auto bad = si;
    bad["units"][0]["position"]["x_nm"] = 1;
    CHECK(reject(bad));
    bad = si; bad["units"][0]["position"].erase("y_m"); CHECK(reject(bad));
    bad = si; bad["units"][0]["position"]["latitude"] = 10; CHECK(reject(bad));
    bad = si; bad["units"][0]["navigation"]["speed_kts"] = 2; CHECK(reject(bad));
    bad = si; bad["units"][0]["navigation"]["speed_mps"] = "bad"; CHECK(reject(bad));
    bad = si; bad["units"][0]["navigation"]["speed_mps"] = std::numeric_limits<double>::infinity(); CHECK(reject(bad));
    bad = si; bad["schema_version"] = "99"; CHECK(reject(bad));
    bad = si; bad["units"][0]["navigation"]["speed_mps"] = -1; CHECK(reject(bad));
    bad = si; bad["units"][0]["position"]["x_m"] = nullptr; CHECK(reject(bad));
    bad = si; bad["units"][1]["position"]["latitude"] = 91; CHECK(reject(bad));
    bad = si; bad["units"][1]["position"].erase("longitude"); CHECK(reject(bad));
    bad = si; bad["units"][0]["unit_id"] = 4; bad["units"][1]["unit_id"] = 4; CHECK(reject(bad));
    bad = si; bad["units"][0]["unit_id"] = 0; CHECK(reject(bad));
    bad = si; bad["map"]["distance_unit"] = "km"; CHECK(reject(bad));
    bad = once; bad["units"][0]["navigation"]["speed_kts"] = "bad"; CHECK(reject(bad));
    bad = once; bad["units"][0]["navigation"]["course_deg"] = 360; CHECK(reject(bad));
}
