// Eyes, the part that needs the game: light and weather, torpedo tracks and loading. See visual.hpp.
#include "../geo.hpp"
#include "sim_core.hpp"

// GR-021: light, weather, motion, background, clouds and cueing.
void Simulation::sight_conditions(const Entity& observer, const Entity& target, bool land_clear, GameDetectionEnvironment& result) const {
    // Sight needs no antenna mast: a raised periscope is enough.
    auto observer_eye = observer.vertical, target_shape = target.vertical;
    observer_eye.em_mast_deployed = observer_eye.domain == OperatingDomain::Periscope;
    target_shape.em_mast_deployed = target_shape.domain == OperatingDomain::Periscope;
    const auto seen = GameSensorEnvironment::evaluate_horizon(
        observer_eye, observer.game_horizon_category,
        target_shape, target.game_horizon_category,
        game_horizon_catalog, game_surface_horizon_scale_nm);
    result.visual_path = seen.applicable && land_clear;
    result.visual_horizon_nm = seen.limit_nm;
    if (!result.visual_path || observer.visual_sensors.empty()) return;
    namespace sight = game_visual;
    const bool from_air = observer.vertical.domain == OperatingDomain::Air;
    const bool to_air = target.vertical.domain == OperatingDomain::Air;
    if (to_air && behind_his_back(observer, target)) { result.visual_path = false; return; } // GR-096.
    const bool at_periscope_depth = target.vertical.domain == OperatingDomain::Periscope;
    result.target_firing = target.visual_flash_until_sec >= sim_time;
    result.night = sighting.is_night(sim_time, map_center_lat, map_center_lon);
    double visibility = sighting.visibility(result.night, game_sensor_environment.rain, sim_time);
    const double height_o = observer.vertical.altitude_m.value_or(0.0);
    const double height_t = target.vertical.altitude_m.value_or(0.0);
    if (!sighting.clouds.empty() && (from_air || to_air)) {
        const double chance = sighting.gap_chance(height_o, height_t, units::nm_to_m(distance(observer, target)));
        // A gap serves both ways, so the throw belongs to the pair.
        const auto pair = std::minmax(observer.id, target.id);
        if (game_radar_detection_roll(pair.first, pair.second, 0x34000000,
                std::floor(sim_time / game_radar_altitude::TACTICAL_TURN_SEC)) >= chance) {
            result.visual_path = false;
            return;
        }
    }
    double steps = 0.0;
    if (!to_air && !at_periscope_depth && target.speed_kts <= 5.0) steps -= 1.0;
    if (!to_air && !from_air && !at_periscope_depth && result.night && target.speed_kts >= 20.0) steps += 1.0;
    if (from_air && !to_air && height_o <= game_radar_altitude::LOW_ALTITUDE_M) steps -= 2.0; // Haze.
    if (from_air && at_periscope_depth) {
        result.submarine_hull = target.speed_kts >= 8.0;
        if (!result.submarine_hull && !result.night && visibility >= 70.0) {
            result.submarine_hull = true;
            steps -= 2.0;
        }
    }
    visibility = sight::shift_visibility(visibility, steps);
    if (result.night && target.visual_flash_until_sec >= sim_time)
        visibility = sight::shift_visibility(visibility, target.visual_flash_steps, 70.0);
    result.visibility_percent = visibility;

    const auto* known = contact_for(observer.side, target.id);
    result.side_holds = known && sim_time - known->last_evidence_sec <= 60.0;
    if (result.side_holds) result.sight_bonus += 0.20; // Cued.
    if (from_air && observer.maritime_patrol) result.sight_bonus += 0.20;
    if (!to_air && !at_periscope_depth) {
        const bool small = target.visual_size() >= 4;
        if (target.speed_kts <= 10.0 && std::any_of(game_sensor_environment.terrain_screens.begin(),
                game_sensor_environment.terrain_screens.end(), [&](const GameTerrainScreen& land) {
                    return land.land_clutter > 0 && geo::distance(target, geo::Place{
                        std::clamp(target.lon, land.min_lon, land.max_lon), std::clamp(target.lat, land.min_lat, land.max_lat)}) <= 3.0;
                }))
            result.sight_bonus -= (small ? 0.20 : 0.10) + (result.night ? 0.10 : 0.0);
        const double aspect = std::abs(std::sin((geo::bearing(target, observer) - target.heading_deg) * game_esm::rad));
        if (target.visual_size() == 5 && aspect < 0.342) result.sight_bonus -= 0.10; // Within 20 degrees of the bow or stern.
    }
    if (const auto side = platform_contacts.find(observer.side); side != platform_contacts.end())
        if (const auto log = side->second.find(observer.id); log != side->second.end())
            if (const auto record = log->second.find(target.id); record != log->second.end())
                for (const auto& seen : record->second.visual_observations)
                    result.visually_held |= sim_time - seen.time_sec <= 25.0;
}

// GR-074: ships that see a torpedo coming.
void Simulation::look_for_wake(const Entity& spread) {
    namespace wake = game_torpedo_wake;
    if (spread.munition.wake == wake::Wake::None) return;
    const double visibility = sighting.visibility(sighting.is_night(sim_time, map_center_lat, map_center_lon), game_sensor_environment.rain, sim_time);
    const double farthest = wake::range_nm(spread.munition.wake, visibility, sea_state);
    for (auto& ship : entities) {
        if (!ship.alive || ship.is_missile || ship.land_base || ship.side == spread.side || ship.unmanned.fitted ||
            ship.vertical.domain != OperatingDomain::Surface) continue;
        const double away = distance(spread, ship);
        if (away > farthest || geo::along_track(spread, spread.heading_deg, ship) < 0.0) continue; // Too far, or it has passed.
        if (away > wake::noticed_at_nm(farthest, weapon_roll(spread, ship.id, 40))) continue;
        const double error = (2.0 * weapon_roll(spread, ship.id, 41) - 1.0) * wake::BEARING_ERROR_DEG;
        const bool first = ship.wake_until_sec < sim_time;
        // Of several at once, the nearest counts.
        if (!first && ship.wake_spread_id != spread.id && ship.wake_range_nm < away) continue;
        ship.wake_spread_id = spread.id; ship.wake_range_nm = away;
        ship.wake_until_sec = sim_time + wake::WARNED_SEC;
        ship.wake_bearing_deg = std::fmod(heading_to(ship, spread.lon, spread.lat) + error + 360.0, 360.0);
        ship.wake_track_deg = std::fmod(spread.heading_deg + error + 360.0, 360.0);
        if (first) {
            char text[160]{};
            std::snprintf(text, sizeof(text), "TORPEDO WAKE: [%s] %s sights torpedo tracks, bearing %03.0f", side_str(ship.side), ship.name, std::fmod(std::round(ship.wake_bearing_deg), 360.0));
            side_weapon_event(ship.side, text);
            log_event("%s (#%u, %.2f nm)", text, spread.id, away);
        }
    }
}

// Somebody of the side has the ship in sight, or had it within the last scans.
bool Simulation::in_sight(Side side, uint32_t target_id) const {
    constexpr double SEEN_SEC = 30.0;
    const auto observers = platform_contacts.find(side);
    return observers != platform_contacts.end() && std::any_of(observers->second.begin(), observers->second.end(), [&](const auto& observer) {
        const auto record = observer.second.find(target_id);
        return record != observer.second.end() && std::any_of(record->second.visual_observations.begin(), record->second.visual_observations.end(),
            [&](const auto& sighting) { return sim_time - sighting.time_sec <= SEEN_SEC; }); });
}

namespace visual_sensor {

void post_lookout(Entity& ent) {
    VisualSensorRuntime lookout{};
    std::snprintf(lookout.name, sizeof(lookout.name), "Lookout");
    ent.visual_sensors.push_back(lookout);
}

void fit(Entity& ent, const nlohmann::json& sensor, const detectors::Settings& settings) {
    const auto ga = sensor.value("game_attributes", nlohmann::json::object());
    const int sensor_id = sensor.at("sensor_id").get<int>();
    const double range = optional_number(ga, "max_range_nm", 0.0);
    // GR-121: the television cameras of ships.
    if (const std::string camera = ga.value("camera", std::string{}); camera == "daylight" || camera == "low_light") {
        if (!std::isfinite(range) || range <= 0.0) throw std::runtime_error("camera " + std::to_string(sensor_id) + " needs a range");
        VisualSensorRuntime tv{};
        tv.sensor_id = sensor_id;
        tv.lookout = false;
        tv.needs_a_cue = true;
        tv.night_vision = camera == "low_light";
        tv.max_range_nm = range;
        tv.magnifies = settings.camera_magnifies;
        tv.names_within = settings.camera_names_within;
        tv.needs_visibility_pct = tv.night_vision ? settings.camera_low_light_pct : settings.camera_daylight_pct;
        std::snprintf(tv.name, sizeof(tv.name), "%s", sensor.value("name", std::string("Camera")).c_str());
        ent.visual_sensors.push_back(tv);
        return;
    }
    // Only general visual search.
    const auto source = sensor.value("source_parameters", nlohmann::json::object());
    const auto capabilities = source.value("capabilities", nlohmann::json::array());
    if (std::find(capabilities.begin(), capabilities.end(), "visual_search") != capabilities.end()) {
        VisualSensorRuntime optic{};
        optic.sensor_id = sensor_id;
        optic.lookout = false;
        optic.night_vision = std::any_of(capabilities.begin(), capabilities.end(),
            [](const nlohmann::json& value) { return value == "lltv" || value == "llltv"; });
        optic.max_range_nm = range;
        optic.scan_interval_sec = optional_number(source, "scan_interval_sec", 10.0);
        if (!std::isfinite(range) || range < 0.0 ||
            !std::isfinite(optic.scan_interval_sec) || optic.scan_interval_sec <= 0.0)
            throw std::runtime_error("invalid optic range or scan interval for sensor " + std::to_string(sensor_id));
        std::snprintf(optic.name, sizeof(optic.name), "%s",
            sensor.value("name", std::string("Optic")).c_str());
        ent.visual_sensors.push_back(optic);
    }
}

} // namespace visual_sensor
