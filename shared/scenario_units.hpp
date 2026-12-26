#pragma once

#include "units.hpp"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <cmath>
#include <cstdint>
#include <limits>
#include <set>

namespace scenario_units {
using Json = nlohmann::json;

// Transitional adapter: accept explicitly named maritime or SI inputs, use the unchanged 2.3 runtime
// contract until the whole runtime distance-state migration is verified.
inline void validate_number(const Json& obj, const char* key,
                            double lower, double upper, bool nullable = false,
                            bool upper_exclusive = false) {
    if (!obj.contains(key)) return;
    const auto& value = obj.at(key);
    if (nullable && value.is_null()) return;
    if (!value.is_number())
        throw std::runtime_error(std::string("invalid numeric field: ") + key);
    const double number = value.get<double>();
    if (!std::isfinite(number) || number < lower ||
        (upper_exclusive ? number >= upper : number > upper))
        throw std::runtime_error(std::string("out-of-range numeric field: ") + key);
}

inline void adapt_scalar(Json& obj, const char* si, const char* legacy,
                         double (*to_legacy)(double), bool nullable = false,
                         double lower = -std::numeric_limits<double>::infinity()) {
    if (!obj.is_object()) throw std::runtime_error("unit-bearing JSON must be an object");
    if (obj.contains(si) && obj.contains(legacy))
        throw std::runtime_error(std::string("conflicting unit fields: ") + si + " and " + legacy);
    const double infinity = std::numeric_limits<double>::infinity();
    validate_number(obj, si, lower, infinity, nullable);
    validate_number(obj, legacy, lower, infinity, nullable);
    if (!obj.contains(si)) return;
    const auto& value = obj.at(si);
    if (value.is_null()) obj[legacy] = nullptr;
    else {
        const double converted = to_legacy(value.get<double>());
        if (!std::isfinite(converted))
            throw std::runtime_error(std::string("non-finite converted field: ") + si);
        obj[legacy] = converted;
    }
    obj.erase(si);
}

inline void adapt_scenario(Json& root) {
    if (!root.is_object()) throw std::runtime_error("scenario root must be an object");
    const std::string schema = root.value("schema_version", std::string{});
    if (schema != "1.0" && schema != "1.1")
        throw std::runtime_error("unsupported scenario JSON schema version: " + schema);
    if (root.contains("environment")) {
        auto& env = root.at("environment");
        adapt_scalar(env, "visibility_m", "visibility_nm", units::m_to_nm, true, 0.0);
        adapt_scalar(env, "game_surface_horizon_scale_m", "game_surface_horizon_scale_nm", units::m_to_nm, true, 0.0);
        adapt_scalar(env, "game_radar_visibility_limit_m", "game_radar_visibility_limit_nm", units::m_to_nm, true, 0.0);
        validate_number(env, "game_radar_visibility_scale", 0, 1, true);
        if (env.contains("game_sensor_environment") && env.at("game_sensor_environment").is_object()) {
            auto& sensor = env.at("game_sensor_environment");
            if (sensor.contains("terrain_screens") && sensor.at("terrain_screens").is_array()) {
                for (auto& screen : sensor.at("terrain_screens")) {
                    adapt_scalar(screen, "min_x_m", "min_x_nm", units::m_to_nm);
                    adapt_scalar(screen, "max_x_m", "max_x_nm", units::m_to_nm);
                    adapt_scalar(screen, "min_y_m", "min_y_nm", units::m_to_nm);
                    adapt_scalar(screen, "max_y_m", "max_y_nm", units::m_to_nm);
                }
            }
        }
    }
    if (root.contains("map")) {
        auto& map = root.at("map");
        if (!map.is_object()) throw std::runtime_error("map must be an object");
        validate_number(map, "center_lat", -90, 90);
        validate_number(map, "center_lon", -180, 180, false, true);
        if (map.contains("distance_unit") && map.at("distance_unit") != "nm" && map.at("distance_unit") != "m")
            throw std::runtime_error("map.distance_unit must be nm or m");
        if (map.contains("coordinate_system") && map.at("coordinate_system") != "WGS84")
            throw std::runtime_error("map.coordinate_system must be WGS84");
    }
    if (!root.contains("units") || !root.at("units").is_array() || root.at("units").empty())
        throw std::runtime_error("scenario must contain non-empty units array");
    std::set<uint32_t> ids;
    for (auto& unit : root.at("units")) {
        if (!unit.is_object()) throw std::runtime_error("scenario unit must be an object");
        if (unit.contains("unit_id")) {
            const auto& id = unit.at("unit_id");
            if (!id.is_number_integer() || id.get<double>() < 1 ||
                id.get<double>() >= std::numeric_limits<uint32_t>::max())
                throw std::runtime_error("unit_id must be a positive integer below UINT32_MAX");
            if (!ids.insert(id.get<uint32_t>()).second)
                throw std::runtime_error("duplicate unit_id");
        }
        if (unit.contains("position")) {
            auto& pos = unit.at("position");
            if (!pos.is_object()) throw std::runtime_error("position must be an object");
            const bool local_si = pos.contains("x_m") || pos.contains("y_m");
            const bool local_legacy = pos.contains("x_nm") || pos.contains("y_nm");
            const bool geographic = pos.contains("latitude") || pos.contains("longitude");
            if ((local_si && local_legacy) || ((local_si || local_legacy) && geographic))
                throw std::runtime_error("mixed coordinate representations");
            if (local_si && (!pos.contains("x_m") || !pos.contains("y_m")))
                throw std::runtime_error("SI position requires x_m and y_m");
            if (local_legacy && (!pos.contains("x_nm") || !pos.contains("y_nm")))
                throw std::runtime_error("legacy position requires x_nm and y_nm");
            if (geographic && (!pos.contains("latitude") || !pos.contains("longitude")))
                throw std::runtime_error("geographic position requires latitude and longitude");
            if (!local_si && !local_legacy && !geographic)
                throw std::runtime_error("position must specify one coordinate pair");
            validate_number(pos, "latitude", -90, 90);
            validate_number(pos, "longitude", -180, 180, false, true);
            adapt_scalar(pos, "x_m", "x_nm", units::m_to_nm);
            adapt_scalar(pos, "y_m", "y_nm", units::m_to_nm);
        } // The loader knows where a base is, and that an aircraft on deck is where its ship is.
        if (unit.contains("navigation")) {
            auto& nav = unit.at("navigation");
            adapt_scalar(nav, "speed_mps", "speed_kts", units::mps_to_knots, false, 0.0);
            validate_number(nav, "heading_deg", 0, 360, false, true);
            validate_number(nav, "course_deg", 0, 360, false, true);
        }
    }
    // The in-memory transitional copy has the old contract. Source JSON
    // remains unchanged. Geographic positions remain geographic.
    if (root.contains("map") && root.at("map").is_object() &&
        root.at("map").value("distance_unit", std::string{}) == "m")
        root["map"]["distance_unit"] = "nm";
    root["schema_version"] = "1.0";
}
} // namespace scenario_units
