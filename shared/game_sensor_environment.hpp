#pragma once

#include "geo.hpp"
#include "game_horizon.hpp"
#include "sensors/sonar_layers.hpp"
#include "sensors/sonar_rules.hpp"
#include "sensors/radar_rules.hpp"
#include <algorithm>
#include <optional>
#include <limits>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// GR-004: authored game conditions and abstract map screens. These are
// gameplay modifiers, not physical RF, meteorological or terrain data.
// Path-specific envelope factors; a radar factor of zero is a hard obstruction.
struct GameSensorFactors {
    double radar = 1.0;
    double esm = 1.0;
};

struct GameTerrainScreen {
    double min_lon, max_lon, min_lat, max_lat;
    GameSensorFactors factors;
    int land_clutter = 0; // GR-020: value for shipboard surface-search radars.

    // A box of longitude and latitude, and the way from one place to another, in pieces short enough to
    // be straight on it. A boundary touch is inclusive; no elevation data is used.
    bool intersects(geo::Place from, geo::Place to) const {
        const int pieces = std::max(1, static_cast<int>(std::ceil(geo::distance(from, to) / 50.0)));
        const double middle = (min_lon + max_lon) / 2.0;
        const auto near = [&](geo::Place p) { p.lon = geo::onto_side_of({middle, 0.0}, p); return p; };
        geo::Place a = near(from);
        for (int i = 1; i <= pieces; ++i) {
            geo::Place b = near(i == pieces ? to : geo::between(from, to, static_cast<double>(i) / pieces));
            b.lon = geo::onto_side_of(a, b);
            if (crosses(a.lon, a.lat, b.lon, b.lat)) return true;
            a = near(b);
        }
        return false;
    }

private:
    bool crosses(double x0, double y0, double x1, double y1) const {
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
        return clip(x0, x1, min_lon, max_lon) &&
               clip(y0, y1, min_lat, max_lat);
    }
};

// Operating state is independent of contact classification and sensor mode.
enum class OperatingDomain { Air, Surface, Periscope, Submerged };

inline OperatingDomain parse_operating_domain(const std::string& name) {
    if (name == "AIR") return OperatingDomain::Air;
    if (name == "SURFACE") return OperatingDomain::Surface;
    if (name == "PERISCOPE") return OperatingDomain::Periscope;
    if (name == "SUBMERGED") return OperatingDomain::Submerged;
    throw std::runtime_error("unknown operating domain: " + name);
}

struct GameVerticalState {
    OperatingDomain domain = OperatingDomain::Surface;
    // MSL game altitude. Unspecified legacy air entities retain the old
    // uncapped air-search envelope; do not invent altitude for them.
    std::optional<double> altitude_m;
    bool em_mast_deployed = false;
    bool snorkel_deployed = false; // GR-037: air for the diesels; seen like any mast.
    double mast_exposed_sec = 0.0; // How long a mast has been up.
    double depth_m = 0.0; // Submarines only; positive down.
    // GR-018 vertical order and motion; elevation is negative below the sea.
    std::optional<double> ordered_elevation_m;
    double vertical_rate_mps = 0.0; // Positive up.

    bool electromagnetic_exposed() const {
        return domain != OperatingDomain::Submerged &&
            (domain != OperatingDomain::Periscope || em_mast_deployed);
    }
    // Something above the water for a radar to find.
    bool mast_or_hull_exposed() const {
        return electromagnetic_exposed() || (domain == OperatingDomain::Periscope && snorkel_deployed);
    }
};

// Per-platform restrictions precede equipment scheduling. Pair conditions
// are evaluated on demand before pair eligibility, without an O(N²) cache.
struct GamePlatformEnvironment {
    OperatingDomain domain;
    bool electromagnetic_exposed;
};

inline GamePlatformEnvironment evaluate_platform_environment(const GameVerticalState& vertical) {
    return {vertical.domain, vertical.electromagnetic_exposed()};
}

struct GameDetectionEnvironment {
    OperatingDomain observer_domain;
    OperatingDomain target_domain;
    bool electromagnetic_path;
    double radar_terrain;
    double esm_terrain;
    double horizon_nm;
    double radar_visibility_scale = 1.0;
    double radar_visibility_limit_nm = std::numeric_limits<double>::infinity();
    // Eyesight needs no antenna mast, so it has its own path and horizon.
    bool visual_path = false;
    double visual_horizon_nm = std::numeric_limits<double>::infinity();
    // GR-018 stage 2. Height data is absent for legacy air units without altitude.
    int sea_state = 0;
    bool target_very_low = false;
    double height_difference_m = 0.0;
    double target_altitude_m = 0.0; // Aircraft and missiles only.
    ThermalLayer thermal_layer = ThermalLayer::None; // GR-018 stage 3.
    game_sonar::Conditions sonar;                    // GR-022.
    // GR-020 radar and ESM.
    int rain_clutter = 0;
    double jamming_noise = 0.0; // GR-123: as a third-generation radar would have it.
    double noise_per_generation = 1.0;
    bool chaff_between = false;
    int sees_through_chaff_from = 4; // Radar generation, for what flies.
    double through_chaff_share = 0.5;
    int land_clutter = 0;
    double ducted_horizon_nm = 0.0; // Zero when this observer cannot use a duct.
    double targeting_horizon_nm = 0.0; // The same for a missile targeting complex.
    int radar_size_step = 0;        // Aircraft in company look one or two sizes larger.
    bool target_low = false;
    double relative_bearing_deg = 0.0;
    // GR-021 visual detection. Visibility already includes lighting and motion.
    double visibility_percent = 100.0;
    bool night = false;
    bool visually_held = false;  // This platform saw the target on its last looks.
    bool side_holds = false;     // Somebody of the side had it within a minute.
    double sight_bonus = 0.0;    // Cueing and background, added to the chance.
    int visual_group = 1;        // Formations are seen two or three times as far.
    bool submarine_hull = false; // From the air: hull seen below the surface.

    double radar_range(double envelope) const {
        return std::min(envelope * radar_visibility_scale, radar_visibility_limit_nm);
    }
    // Surface and low-altitude search radars can use a duct; upward beams cannot.
    double radar_horizon(bool can_use_duct, bool targeting = false) const {
        return can_use_duct ? std::max(horizon_nm, targeting ? std::max(ducted_horizon_nm, targeting_horizon_nm) : ducted_horizon_nm)
                            : horizon_nm;
    }
    bool land_between = false;  // GR-120. Then no wave and no sight gets through, whatever else is said here.
    bool target_firing = false; // A launch or gun flash is visible (GR-028).
};

struct GameHorizonPath {
    bool applicable = false;
    bool near_surface_pair = false;
    double limit_nm = std::numeric_limits<double>::infinity();
};

struct GameSensorEnvironment {
    // Original game profile calculation; not physical propagation.
    static GameHorizonPath evaluate_horizon(
            const GameVerticalState& observer, GameHorizonCategory observer_category,
            const GameVerticalState& target, GameHorizonCategory target_category,
            const GameHorizonCatalog& catalog, double scale_nm) {
        GameHorizonPath path;
        if (!observer.electromagnetic_exposed() || !target.mast_or_hull_exposed())
            return path;
        path.applicable = true;
        path.near_surface_pair = observer.domain != OperatingDomain::Air &&
            target.domain != OperatingDomain::Air;
        if (scale_nm == 0.0) return path;
        auto height = [&](const GameVerticalState& state, GameHorizonCategory category)
                -> std::optional<double> {
            switch (state.domain) {
                case OperatingDomain::Air: return state.altitude_m;
                case OperatingDomain::Surface: return catalog.height_m(category);
                case OperatingDomain::Periscope: return catalog.height_m(GameHorizonCategory::VeryLow);
                case OperatingDomain::Submerged: return std::nullopt;
            }
            return std::nullopt;
        };
        const auto a = height(observer, observer_category);
        const auto b = height(target, target_category);
        if (a && b)
            path.limit_nm = scale_nm *
                (std::sqrt(*a / GAME_HORIZON_REFERENCE_HEIGHT_M) +
                 std::sqrt(*b / GAME_HORIZON_REFERENCE_HEIGHT_M));
        return path;
    }

    std::string rain = "none";
    std::vector<GameTerrainScreen> terrain_screens;
    game_radar_altitude::RadarDuct duct = game_radar_altitude::RadarDuct::None;
    double duct_max_antenna_m = 0.0; // Tallest antenna inside an evaporative duct.

    static GameSensorEnvironment parse(const nlohmann::json& config) {
        GameSensorEnvironment result;
        if (config.is_null()) return result;
        if (!config.is_object())
            throw std::runtime_error("game_sensor_environment must be an object");
        result.rain = config.value("rain", std::string("none"));
        if (result.rain != "none" && result.rain != "light" && result.rain != "moderate" &&
            result.rain != "heavy" && result.rain != "torrential")
            throw std::runtime_error("unknown game rain category: " + result.rain);
        const std::string duct_name = config.value("radar_duct", std::string("none"));
        if (duct_name == "evaporative" || duct_name == "surface") {
            if (result.rain != "none") throw std::runtime_error("no radar_duct can form in rain");
            result.duct = duct_name == "surface" ? game_radar_altitude::RadarDuct::Surface
                                                 : game_radar_altitude::RadarDuct::Evaporative;
            const std::string size = config.value("radar_duct_size", std::string("small"));
            if (size == "periscope") result.duct_max_antenna_m = 5.0;
            else if (size == "very_small") result.duct_max_antenna_m = 15.0;
            else if (size == "small") result.duct_max_antenna_m = 27.0;
            else if (size == "medium") result.duct_max_antenna_m = 34.0;
            else if (size == "large") result.duct_max_antenna_m = 1000.0;
            else throw std::runtime_error("unknown radar_duct_size: " + size);
        } else if (duct_name != "none") throw std::runtime_error("unknown radar_duct: " + duct_name);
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
                read_number(screen, "min_longitude"), read_number(screen, "max_longitude"),
                read_number(screen, "min_latitude"), read_number(screen, "max_latitude"),
                {read_number(screen, "radar_scale"), read_number(screen, "esm_scale")}
            };
            if (screen.contains("land_clutter"))
                entry.land_clutter = game_radar_altitude::land_clutter(screen.at("land_clutter").get<std::string>());
            if (entry.min_lon >= entry.max_lon || entry.min_lat >= entry.max_lat ||
                entry.factors.radar < 0 || entry.factors.radar > 1 ||
                entry.factors.esm < 0 || entry.factors.esm > 1)
                throw std::runtime_error("invalid game terrain bounds or factor");
            result.terrain_screens.push_back(entry);
        }
        return result;
    }

    // 5.2.9.3: land within 5 degrees of the target's bearing, in front of or
    // behind it, out to the given reach.
    int land_clutter(geo::Place from, geo::Place to, double reach_nm) const {
        int result = 0;
        const double bearing = terrain_screens.empty() ? 0.0 : geo::bearing(from, to);
        for (const auto& screen : terrain_screens)
            if (screen.land_clutter > result)
                for (const double offset : {-5.0, 0.0, 5.0})
                    if (screen.intersects(from, geo::ahead(from, bearing + offset, reach_nm)))
                        result = screen.land_clutter;
        return result;
    }

    GameSensorFactors terrain_factors(geo::Place from, geo::Place to, bool surface_pair) const {
        GameSensorFactors result;
        if (!surface_pair) return result;
        for (const auto& screen : terrain_screens) {
            if (!screen.intersects(from, to)) continue;
            // Use the strongest authored restriction, not cumulative stacking.
            result.radar = std::min(result.radar, screen.factors.radar);
            result.esm = std::min(result.esm, screen.factors.esm);
        }
        return result;
    }
};
