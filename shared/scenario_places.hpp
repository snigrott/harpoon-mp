#pragma once
// GR-007: a scenario file may give a place in miles from the middle of its map ("x_nm", "y_nm") or as "latitude" and
// "longitude". This makes the first into the second, everywhere in it, before anything else reads the file. The game
// and the Scenario Editor know only the second.
#include "geo.hpp"
#include "units.hpp"
#include <cmath>
#include <stdexcept>
#include <string>
#include <tuple>

namespace scenario_places {

inline constexpr double FARTHEST_NM = 10000.0;

inline double tidy(double degrees) { return std::round(degrees * 1e6) / 1e6; } // Some four inches.
template<class Json> void write(Json& object, geo::Place p) {
    double lon = tidy(globe::wrapped(p.lon));
    object["latitude"] = tidy(p.lat); object["longitude"] = lon >= 180.0 ? -180.0 : lon;
}
template<class Json> bool has(const Json& object) {
    return object.is_object() && object.contains("latitude") && object.contains("longitude") && object.at("latitude").is_number() && object.at("longitude").is_number();
}
// Throws std::runtime_error when there is no usable place.
template<class Json> geo::Place read(const Json& object, const std::string& what) {
    if (!has(object)) throw std::runtime_error(what + " needs latitude and longitude, or x_nm and y_nm");
    const geo::Place p{object.at("longitude").template get<double>(), object.at("latitude").template get<double>()};
    if (!geo::valid(p)) throw std::runtime_error(what + " is out of range");
    return p;
}

// One object. What is not a pair of numbers stays, for whoever reads it to complain about.
template<class Json> void to_degrees(Json& object, const geo::Chart& chart, bool rounded) {
    if (!object.is_object()) return;
    const auto pair = [&](const char* x, const char* y) { return object.contains(x) && object.contains(y) && object[x].is_number() && object[y].is_number(); };
    const bool metres = pair("x_m", "y_m");
    if (!metres && !pair("x_nm", "y_nm")) return;
    double x = object[metres ? "x_m" : "x_nm"].template get<double>(), y = object[metres ? "y_m" : "y_nm"].template get<double>();
    if (metres) { x = units::m_to_nm(x); y = units::m_to_nm(y); }
    if (!std::isfinite(x) || !std::isfinite(y) || std::hypot(x, y) > FARTHEST_NM) throw std::runtime_error("a place is out of range: more than 10,000 nm from the middle of the map");
    for (const char* key : {"x_m", "y_m", "x_nm", "y_nm"}) object.erase(key);
    const auto p = chart.place(x, y);
    if (rounded) write(object, p);
    else { object["latitude"] = p.lat; object["longitude"] = p.lon; }
}

// rounded: for a file that will be saved again.
template<class Json> void convert(Json& root, bool rounded) {
    geo::Chart chart;
    const auto number = [](const Json& from, const char* key) { return from.contains(key) && from.at(key).is_number() ? from.at(key).template get<double>() : 0.0; };
    if (root.contains("map") && root["map"].is_object()) { chart.lat = number(root["map"], "center_lat"); chart.lon = number(root["map"], "center_lon"); }
    const auto orders = [&](Json& holder) {
        if (!holder.is_object()) return;
        for (const char* key : {"point", "to"}) if (holder.contains(key)) to_degrees(holder[key], chart, rounded);
    };
    if (root.contains("units") && root["units"].is_array())
        for (auto& unit : root["units"]) {
            if (!unit.is_object()) continue;
            if (unit.contains("position")) to_degrees(unit["position"], chart, rounded);
            if (unit.contains("mine_work") && unit["mine_work"].is_array()) for (auto& job : unit["mine_work"]) // GR-129.
                if (job.is_object()) for (const char* key : {"from", "to"}) if (job.contains(key)) to_degrees(job[key], chart, rounded);
            if (unit.contains("route") && unit["route"].is_array()) for (auto& point : unit["route"]) to_degrees(point, chart, rounded);
        }
    if (root.contains("sides") && root["sides"].is_array())
        for (auto& side : root["sides"]) {
            if (!side.is_object()) continue;
            if (side.contains("doctrine")) orders(side["doctrine"]);
            if (side.contains("minefields") && side["minefields"].is_array()) for (auto& field : side["minefields"])
                if (field.is_object()) for (const char* key : {"from", "to"}) if (field.contains(key)) to_degrees(field[key], chart, rounded);
            if (side.contains("minefields") && side["minefields"].is_array()) for (auto& field : side["minefields"]) // GR-127.
                if (field.is_object() && field.contains("passages") && field["passages"].is_array()) for (auto& passage : field["passages"])
                    if (passage.is_object() && passage.contains("points") && passage["points"].is_array()) for (auto& point : passage["points"]) to_degrees(point, chart, rounded);
            if (side.contains("missions") && side["missions"].is_array()) for (auto& mission : side["missions"]) orders(mission);
        }
    if (!root.contains("environment") || !root["environment"].is_object()) return;
    auto& environment = root["environment"];
    if (!environment.contains("game_sensor_environment") || !environment["game_sensor_environment"].is_object()) return;
    auto& sensors = environment["game_sensor_environment"];
    if (!sensors.contains("terrain_screens") || !sensors["terrain_screens"].is_array()) return;
    for (auto& screen : sensors["terrain_screens"]) {
        if (!screen.is_object()) continue;
        for (const auto& [miles, metres, degrees, east] : {std::tuple{"min_x_nm", "min_x_m", "min_longitude", true}, std::tuple{"max_x_nm", "max_x_m", "max_longitude", true},
                                                           std::tuple{"min_y_nm", "min_y_m", "min_latitude", false}, std::tuple{"max_y_nm", "max_y_m", "max_latitude", false}}) {
            const bool si = screen.contains(metres);
            const char* key = si ? metres : miles;
            if (!screen.contains(key) || !screen[key].is_number()) continue;
            double nm = screen[key].template get<double>();
            if (si) nm = units::m_to_nm(nm);
            screen.erase(key);
            const double value = east ? chart.lon + nm / chart.per_degree() : chart.lat + nm / 60.0; // Not wrapped: the smaller one stays the smaller.
            screen[degrees] = rounded ? tidy(value) : value;
        }
    }
}

} // namespace scenario_places
