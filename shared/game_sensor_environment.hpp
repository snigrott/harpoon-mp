#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// GR-004: authored game conditions and abstract map screens. These are
// gameplay modifiers, not physical RF, meteorological or terrain data.
// The radar factor is interpreted by context: weather uses it as a detection-
// probability multiplier; terrain uses it as a path-specific envelope factor
// (zero means a hard obstruction). ESM factors continue to restrict ESM reach.
struct GameSensorFactors {
    double radar = 1.0;
    double esm = 1.0;
};

struct GameTerrainScreen {
    double min_x_nm, max_x_nm, min_y_nm, max_y_nm;
    GameSensorFactors factors;

    // Intersection in the fictional scenario's flat map coordinates.
    // A boundary touch is inclusive; no geographic/elevation data is used.
    bool intersects(double x0, double y0, double x1, double y1) const {
        double enter = 0.0, leave = 1.0;
        auto clip = [&](double start, double end, double lo, double hi) {
            const double delta = end - start;
            if (delta == 0.0) return start >= lo && start <= hi;
            double a = (lo - start) / delta;
            double b = (hi - start) / delta;
            if (a > b) std::swap(a, b);
            enter = std::max(enter, a);
            leave = std::min(leave, b);
            return enter <= leave;
        };
        return clip(x0, x1, min_x_nm, max_x_nm) &&
               clip(y0, y1, min_y_nm, max_y_nm);
    }
};

struct GameSensorEnvironment {
    std::string rain = "none";
    GameSensorFactors weather{};
    std::vector<GameTerrainScreen> terrain_screens;

    static GameSensorEnvironment parse(const nlohmann::json& config) {
        GameSensorEnvironment result;
        if (config.is_null()) return result;
        if (!config.is_object())
            throw std::runtime_error("game_sensor_environment must be an object");
        result.rain = config.value("rain", std::string("none"));
        if (result.rain == "none") result.weather = {1.0, 1.0};
        else if (result.rain == "light") result.weather = {0.90, 0.95};
        else if (result.rain == "moderate") result.weather = {0.75, 0.85};
        else if (result.rain == "heavy") result.weather = {0.50, 0.70};
        else throw std::runtime_error("unknown game rain category: " + result.rain);
        const auto screens = config.value("terrain_screens", nlohmann::json::array());
        if (!screens.is_array())
            throw std::runtime_error("game terrain_screens must be an array");
        auto read_number = [](const nlohmann::json& item, const char* key) {
            const auto& value = item.at(key);
            if (!value.is_number()) throw std::runtime_error(std::string("invalid game terrain field: ") + key);
            const double number = value.get<double>();
            if (!std::isfinite(number)) throw std::runtime_error(std::string("invalid game terrain field: ") + key);
            return number;
        };
        for (const auto& screen : screens) {
            if (!screen.is_object()) throw std::runtime_error("game terrain screen must be an object");
            GameTerrainScreen entry{
                read_number(screen, "min_x_nm"), read_number(screen, "max_x_nm"),
                read_number(screen, "min_y_nm"), read_number(screen, "max_y_nm"),
                {read_number(screen, "radar_scale"), read_number(screen, "esm_scale")}
            };
            if (entry.min_x_nm >= entry.max_x_nm || entry.min_y_nm >= entry.max_y_nm ||
                entry.factors.radar < 0 || entry.factors.radar > 1 ||
                entry.factors.esm < 0 || entry.factors.esm > 1)
                throw std::runtime_error("invalid game terrain bounds or factor");
            result.terrain_screens.push_back(entry);
        }
        return result;
    }

    GameSensorFactors terrain_factors(double x0, double y0, double x1, double y1,
                                      bool surface_pair) const {
        GameSensorFactors result;
        if (!surface_pair) return result;
        for (const auto& screen : terrain_screens) {
            if (!screen.intersects(x0, y0, x1, y1)) continue;
            // Use the strongest authored restriction, not cumulative stacking.
            result.radar = std::min(result.radar, screen.factors.radar);
            result.esm = std::min(result.esm, screen.factors.esm);
        }
        return result;
    }
};
