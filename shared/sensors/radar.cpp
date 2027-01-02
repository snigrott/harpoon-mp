// Radar, the part that needs the game: conditions, ducts, EMCON orders, range rings and loading.
// See radar.hpp.
#include "sim_core.hpp"

// GR-020: clutter, ducting and what the scenario allows.
void Simulation::radar_conditions(const Entity& observer, const Entity& target, const GameHorizonPath& horizon,
        GameDetectionEnvironment& result) const {
    result.radar_visibility_scale = game_radar_visibility_scale;
    result.radar_visibility_limit_nm = game_radar_visibility_limit_nm;
    result.rain_clutter = game_radar_altitude::rain_clutter(game_sensor_environment.rain);
    result.target_low = target.vertical.domain == OperatingDomain::Air && target.vertical.altitude_m &&
        *target.vertical.altitude_m <= game_radar_altitude::LOW_ALTITUDE_M;
    result.land_clutter = game_sensor_environment.land_clutter(geo::place(observer), geo::place(target), std::max(distance(observer, target), horizon.limit_nm));
    namespace duct = game_radar_altitude;
    const auto very_low = [](const Entity& unit) {
        return unit.vertical.domain == OperatingDomain::Air && unit.vertical.altitude_m &&
            *unit.vertical.altitude_m <= game_vertical_motion::VERY_LOW_ALTITUDE_M;
    };
    const auto antenna_m = [&](const Entity& unit) {
        if (unit.vertical.domain == OperatingDomain::Air) return duct::VERY_LOW_DUCT_M;
        if (unit.vertical.domain != OperatingDomain::Surface) return 1.0;
        return unit.displacement_t > 0.0 && !unit.is_submarine ? duct::duct_antenna_m(unit.size_letter())
                                                              : game_horizon_catalog.height_m(unit.game_horizon_category);
    };
    if (game_sensor_environment.duct != duct::RadarDuct::None && horizon.applicable &&
        (observer.vertical.domain != OperatingDomain::Air || very_low(observer)) &&
        (target.vertical.domain != OperatingDomain::Air || result.target_very_low)) {
        const auto reach = [&](double observer_m) {
            return duct::ducted_line_of_sight_nm(game_sensor_environment.duct, observer_m, antenna_m(target)); };
        const bool deep = game_sensor_environment.duct == duct::RadarDuct::Surface;
        // Sea-skimming aircraft are inside any duct that Small ships can use. The Jumpstart's example gives them the range of a Small ship.
        const double height = very_low(observer) ? duct::SMALL_DUCT_M : antenna_m(observer);
        if (deep || height <= game_sensor_environment.duct_max_antenna_m) result.ducted_horizon_nm = reach(height);
        // The rules let a Medium ship's targeting complex use an evaporative duct as a Small ship.
        if (!deep && observer.vertical.domain == OperatingDomain::Surface && observer.size_letter() == 'B' &&
            duct::SMALL_DUCT_M <= game_sensor_environment.duct_max_antenna_m)
            result.targeting_horizon_nm = reach(duct::SMALL_DUCT_M);
    }
}

// 5.2.9.5: wind, ice and cloud keep a duct from forming. Unlisted wind follows the sea.
void Simulation::mind_duct_weather() {
    using Duct = game_radar_altitude::RadarDuct;
    auto& duct = game_sensor_environment.duct;
    if (duct == Duct::None) return;
    const double wind = wind_from_deg ? wind_kts : duct == Duct::Evaporative ? game_air_operations::usual_wind_kts(sea_state) : 0.0;
    double cloud = 0.0;
    for (const auto& layer : sighting.clouds) cloud = std::max(cloud, layer.cover);
    const char* why = duct == Duct::Evaporative
        ? (wind > 30.0 ? "wind over 30 kt" : sonar_conditions.ice != game_sonar::Ice::None ? "sea ice" : cloud > 0.5 ? "heavy cloud" : nullptr)
        : (wind > 5.0 ? "wind over 5 kt" : cloud > 0.25 ? "cloud" : nullptr);
    if (!why) return;
    log_event("ENVIRONMENT: no radar duct can form: %s", why);
    duct = Duct::None;
}

double Simulation::radar_ring_nm(const Entity& e, const RadarSensorRuntime& radar, size_t signature, bool aircraft) const {
    Entity target{};
    target.side = e.side; target.lon = e.lon; target.lat = e.lat;
    if (aircraft) {
        target.vertical.domain = OperatingDomain::Air;
        target.vertical.altitude_m = RING_AIRCRAFT_ALTITUDE_M;
    }
    const auto environment = ring_environment(e, target);
    if (!environment.electromagnetic_path) return 0.0; // Submerged.
    return radar_sensor::reach_in(radar, signature, aircraft, environment)
        .ground_nm(environment.height_difference_m);
}

Simulation::RingRange Simulation::radar_ring(const Entity& e, const RadarSensorRuntime& radar) const {
    constexpr size_t medium = static_cast<size_t>(RadarSignature::Medium);
    if (radar.surface_search && radar.surface_detection_nm[medium] > 0.0)
        return {radar_ring_nm(e, radar, medium, false), std::min(radar.surface_detection_nm[medium], radar.surface_maximum_nm), RangeBasis::Ship};
    if (radar.air_search && radar.air_detection_nm[medium] > 0.0)
        return {radar_ring_nm(e, radar, medium, true), std::min(radar.air_detection_nm[medium], radar.air_maximum_nm), RangeBasis::Aircraft};
    // Directors: the weapon checks use this range unchanged.
    return {e.vertical.electromagnetic_exposed() ? radar.nominal_range_nm : 0.0, radar.nominal_range_nm, RangeBasis::None};
}

namespace radar_sensor {

void order_emcon(Entity& ship, EmconMode mode, bool every_one) {
    ship.radar_alarm = false;
    const bool changed = mode != ship.emcon_mode;
    ship.emcon_mode = mode;
    if (changed && mode == EmconMode::Intermittent) ship.emcon_elapsed_sec = 0.0;
    for (auto& radar : ship.radars) {
        if (radar.mode_overridden && !every_one) continue;
        radar.mode_overridden = false;
        radar.operating_mode = mode;
        radar.active_emitting = !ship.radar_damaged &&
            (mode == EmconMode::Active ||
             (mode == EmconMode::Intermittent && ship.emcon_duration_sec >= ship.emcon_period_sec));
    }
    if (mode != EmconMode::Intermittent) ship.radar_active = mode == EmconMode::Active && !ship.radar_damaged;
    else if (changed) ship.radar_active = false;
    if (ship.radar_damaged) ship.radar_active = false;
}

void order_emcon(const Entity& ship, RadarSensorRuntime& radar, EmconMode mode) {
    // Re-selecting the effective mode never restarts an intermittent
    // cycle; a new override continues the platform's cycle (GR-008).
    const EmconMode previous = radar.mode_overridden ? radar.operating_mode : ship.emcon_mode;
    if (!radar.mode_overridden) radar.emcon_elapsed_sec = ship.emcon_elapsed_sec;
    // Back at what the whole unit does, it follows the unit again.
    radar.mode_overridden = mode != ship.emcon_mode || mode == EmconMode::Intermittent;
    radar.operating_mode = mode;
    if (previous == mode) return;
    radar.emcon_elapsed_sec = 0.0;
    radar.active_emitting = mode == EmconMode::Active || (mode == EmconMode::Intermittent && radar.emcon_duration_sec == radar.emcon_period_sec);
}

void fit(Entity& ent, int ship_id, const nlohmann::json& ref, const nlohmann::json& sensor) {
    const auto ga = sensor.value("game_attributes", nlohmann::json::object());
    const int sensor_id = sensor.at("sensor_id").get<int>();
    const double range = optional_number(ga, "max_range_nm", 0.0);
    const auto source = sensor.value("source_parameters", nlohmann::json::object());
    const auto capabilities = source.value("capabilities", nlohmann::json::array());
    auto has = [&](const char* value) {
        return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
    };
    RadarSensorRuntime runtime{};
    runtime.sensor_id = sensor_id;
    runtime.nominal_range_nm = range;
    runtime.surface_search = has("surface_search") || has("navigation");
    runtime.air_search = has("air_search");
    runtime.height_finding = has("3d") || has("altitude_information") || has("height_finding");
    if (source.contains("generation") && source["generation"].is_string())
        runtime.generation = game_radar_altitude::generation_from_text(
            source["generation"].get<std::string>());
    runtime.generation = optional_number(ga, "radar_generation", runtime.generation);
    if (runtime.generation < 1 || runtime.generation > 6)
        throw std::runtime_error("invalid radar_generation for sensor " + std::to_string(sensor_id));
    runtime.fire_control_director = has("fire_control") && has("weapon_director");
    runtime.navigation = has("navigation");
    runtime.low_altitude_search = has("low_altitude_search");
    runtime.targeting = has("targeting_complex");
    runtime.isar = has("isar");
    runtime.arc_deg = optional_number(ga, "arc_deg", 360.0);
    if (!std::isfinite(runtime.arc_deg) || runtime.arc_deg <= 0.0 || runtime.arc_deg > 360.0)
        throw std::runtime_error("invalid arc_deg for sensor " + std::to_string(sensor_id));
    auto add_role = [&](const char* role) {
        if (std::find(runtime.fire_control_roles.begin(),
                runtime.fire_control_roles.end(), role) == runtime.fire_control_roles.end())
            runtime.fire_control_roles.emplace_back(role);
    };
    const char* explicit_roles[] = {
        "surface_tracking", "air_tracking", "radar_illumination",
        "command_guidance", "gun", "asw_fire_control", "torpedo_control"
    };
    for (const char* role : explicit_roles)
        if (has(role)) add_role(role);
    if (has("surface_to_surface")) add_role("surface_tracking");
    if (has("surface_to_air")) add_role("air_tracking");
    if (has("gun_fire_control")) add_role("gun");
    runtime.emission = game_esm::emission(ga.value("esm_emission",
        std::string(has("navigation") ? "navigation"
            : runtime.air_search && range >= game_esm::LONG_RANGE_AIR_SEARCH_NM
                ? "long_range_air_search" : "standard")));
    const auto interval = source.find("scan_interval_sec");
    if (interval != source.end() && !interval->is_null())
        runtime.scan_interval_sec = interval->get<double>();
    if (!std::isfinite(runtime.scan_interval_sec) || runtime.scan_interval_sec <= 0.0)
        throw std::runtime_error("invalid radar scan interval for sensor " + std::to_string(sensor_id));
    const std::string sensor_name = sensor.value("name", std::string("Radar"));
    std::snprintf(runtime.name, sizeof(runtime.name), "%s", sensor_name.c_str());
    const auto derived = sensor.value("derived_attributes", nlohmann::json::object());
    const auto status = derived.value("status", std::string{});
    const bool rated = status == "calculated" || status == "published";
    const auto table = derived.value("surface_detection_range_nm", nlohmann::json::object());
    auto read_envelope = [&](const nlohmann::json& envelope, double (&ranges)[5]) {
        const char* names[] = {"large", "medium", "small", "very_small", "stealthy"};
        for (size_t k = 0; k < 5; ++k) {
            ranges[k] = envelope.at(names[k]).get<double>();
            if (!std::isfinite(ranges[k]) || ranges[k] < 0.0)
                throw std::runtime_error("invalid game radar envelope for sensor " + std::to_string(sensor_id));
        }
    };
    const auto maximum_of = [&](const char* field) {
        const auto found = derived.find(field);
        const double nm = found != derived.end() && found->is_number() ? found->get<double>() : 0.0;
        return nm > 0.0 ? nm : std::numeric_limits<double>::infinity();
    };
    if (runtime.surface_search && rated && !table.empty()) {
        // Preserve the existing provisional gameplay envelope; do not recalibrate source data.
        read_envelope(table, runtime.surface_detection_nm);
        runtime.surface_maximum_nm = separate_maximum(runtime.surface_detection_nm, false, maximum_of("surface_maximum_nm"));
    } else if (runtime.surface_search) {
        std::fprintf(stderr, "SENSOR DATA WARNING: ship %d (%s) carries %s without a surface detection envelope; it cannot find ships\n",
            ship_id, ent.name, runtime.name);
    }
    // Air and surface detection envelopes are both calculated
    // performance data. Keep them together under derived_attributes;
    // game_attributes contains operational settings only.
    if (runtime.air_search && rated &&
        derived.contains("air_detection_range_nm") &&
        derived["air_detection_range_nm"].is_object()) {
        read_envelope(derived["air_detection_range_nm"], runtime.air_detection_nm);
        runtime.air_maximum_nm = separate_maximum(runtime.air_detection_nm, true, maximum_of("air_maximum_nm"));
    } else if (rated && derived.contains("low_altitude_detection_range_nm") && !runtime.air_search) {
        // 5.2.4: finds low and medium flyers, and sea-skimmers without extra clutter.
        read_envelope(derived["low_altitude_detection_range_nm"], runtime.air_detection_nm);
        runtime.air_maximum_nm = separate_maximum(runtime.air_detection_nm, true, std::numeric_limits<double>::infinity());
        runtime.air_search = runtime.low_altitude_search = true;
        runtime.air_ceiling_m = game_flight::MEDIUM_M;
    } else if (runtime.air_search)
        std::fprintf(stderr, "SENSOR DATA WARNING: ship %d (%s) carries %s without an air detection envelope; it cannot find aircraft\n",
            ship_id, ent.name, runtime.name);
    if (runtime.surface_search)
        ent.radar_range_nm = std::max(ent.radar_range_nm, std::min(runtime.surface_detection_nm[0], runtime.surface_maximum_nm));
    // GR-017: one platform entry may stand for several identical
    // directors, each able to guide on several targets at once.
    const int channels = optional_number(ga, "engagement_channels", 1);
    if (channels < 1) throw std::runtime_error("invalid engagement_channels for sensor " + std::to_string(sensor_id));
    runtime.engagement_channels = channels * std::max(1, optional_number(ref, "quantity", 1));
    ent.radars.push_back(runtime);
}

void start_emcon(Entity& ent, const nlohmann::json& emcon, const std::string& name) {
    const std::string radar = emcon.value("radar", std::string("passive"));
    const auto radar_overrides = emcon.value("radars", nlohmann::json::object());
    if (!radar_overrides.is_object())
        throw std::runtime_error("emcon.radars must be an object keyed by physical sensor ID for unit " + name);
    ent.emcon_period_sec=emcon.value("radar_period_sec", 60.0);
    ent.emcon_duration_sec=emcon.value("radar_on_sec", 30.0);
    if (!std::isfinite(ent.emcon_period_sec) || !std::isfinite(ent.emcon_duration_sec) ||
        ent.emcon_period_sec <= 0.0 || ent.emcon_duration_sec <= 0.0 ||
        ent.emcon_duration_sec > ent.emcon_period_sec)
        throw std::runtime_error("invalid intermittent radar timing for unit "+name);
    auto parse_radar_mode = [&](const std::string& mode) {
        if (mode == "active" || mode == "continuous") return EmconMode::Active;
        if (mode == "passive" || mode == "off" || mode == "silent") return EmconMode::Passive;
        if (mode == "intermittent") return EmconMode::Intermittent;
        throw std::runtime_error("invalid radar EMCON mode for unit " + name + ": " + mode);
    };
    ent.emcon_mode = parse_radar_mode(radar);
    ent.radar_active = ent.emcon_mode == EmconMode::Active ||
        (ent.emcon_mode == EmconMode::Intermittent &&
         ent.emcon_duration_sec == ent.emcon_period_sec);
    std::set<std::string> matched_radar_overrides;
    for (auto& fitted_radar : ent.radars) {
        const std::string sensor_key = std::to_string(fitted_radar.sensor_id);
        fitted_radar.operating_mode = ent.emcon_mode;
        fitted_radar.mode_overridden = radar_overrides.contains(sensor_key);
        if (fitted_radar.mode_overridden) {
            matched_radar_overrides.insert(sensor_key);
            fitted_radar.operating_mode = parse_radar_mode(
                radar_overrides.at(sensor_key).get<std::string>());
        }
        fitted_radar.emcon_period_sec = ent.emcon_period_sec;
        fitted_radar.emcon_duration_sec = ent.emcon_duration_sec;
        fitted_radar.emcon_elapsed_sec = 0.0;
        fitted_radar.active_emitting = fitted_radar.mode_overridden
            ? (fitted_radar.operating_mode == EmconMode::Active ||
               (fitted_radar.operating_mode == EmconMode::Intermittent &&
                fitted_radar.emcon_duration_sec == fitted_radar.emcon_period_sec))
            : ent.radar_active;
    }
    if (matched_radar_overrides.size() != radar_overrides.size())
        throw std::runtime_error("emcon.radars references an unknown physical radar ID for unit " + name);
    ent.radar_followed = ent.emcon_mode;
}

} // namespace radar_sensor
