#pragma once

#include "units.hpp"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace scenario_units {
using Json = nlohmann::json;

// Transitional adapter: author new files in SI, use the unchanged 2.3 runtime
// contract until the whole runtime distance-state migration is verified.
inline void adapt_scalar(Json& obj, const char* si, const char* legacy,
                         double (*to_legacy)(double)) {
    if (!obj.is_object()) throw std::runtime_error("unit-bearing JSON must be an object");
    if (!obj.contains(si)) return;
    if (obj.contains(legacy))
        throw std::runtime_error(std::string("conflicting unit fields: ") + si + " and " + legacy);
    const auto& value = obj.at(si);
    if (value.is_null()) obj[legacy] = nullptr;
    else {
        if (!value.is_number()) throw std::runtime_error(std::string("invalid numeric field: ") + si);
        const double number = value.get<double>();
        const double converted = to_legacy(number);
        if (!std::isfinite(number) || !std::isfinite(converted))
            throw std::runtime_error(std::string("non-finite unit field: ") + si);
        obj[legacy] = converted;
    }
    obj.erase(si);
}

inline void adapt_scenario(Json& root) {
    const std::string schema = root.value("schema_version", std::string{});
    if (schema != "1.0" && schema != "1.1")
        throw std::runtime_error("unsupported scenario JSON schema version: " + schema);
    if (root.contains("environment")) {
        auto& env = root.at("environment");
        adapt_scalar(env, "visibility_m", "visibility_nm", units::m_to_nm);
        adapt_scalar(env, "game_surface_horizon_scale_m", "game_surface_horizon_scale_nm", units::m_to_nm);
        adapt_scalar(env, "game_radar_visibility_limit_m", "game_radar_visibility_limit_nm", units::m_to_nm);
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
    if (!root.contains("units") || !root.at("units").is_array()) return;
    for (auto& unit : root.at("units")) {
        if (!unit.is_object()) throw std::runtime_error("scenario unit must be an object");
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
            adapt_scalar(pos, "x_m", "x_nm", units::m_to_nm);
            adapt_scalar(pos, "y_m", "y_nm", units::m_to_nm);
        }
        if (unit.contains("navigation")) {
            auto& nav = unit.at("navigation");
            adapt_scalar(nav, "speed_mps", "speed_kts", units::mps_to_knots);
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
