// GR-109: infrared cameras and search-and-track sets. Part of class Simulation (sim_core.hpp); see detectors.hpp.
#include "../geo.hpp"
#include "../sim_core.hpp"

// Heat shows by night as by day. What stops it is rain, cloud and the horizon. It looks as often as the crew does.
void Simulation::look_for_heat(const Entity& aircraft, const Entity& target, double range_nm, const GameDetectionEnvironment& environment,
                               game_sensor_detection::PairDetections& detected) const {
    if (aircraft.detectors.infrared.empty() || !environment.visual_path || range_nm > environment.visual_horizon_nm || target.is_missile || target.land_base ||
        std::none_of(aircraft.visual_sensors.begin(), aircraft.visual_sensors.end(), [](const auto& eyes) { return eyes.scan_due; })) return;
    const auto& s = detector_settings;
    const bool flying = target.vertical.domain == OperatingDomain::Air;
    if (!flying && target.vertical.domain != OperatingDomain::Surface) return;
    const double off_tail = std::abs(std::remainder(target.heading_deg - heading_to(aircraft, target.lon, target.lat), 360.0));
    const auto& spec = target.flight.spec;
    const double heat = flying ? detectors::aircraft_heat_nm(s, off_tail, !target.flight.fitted() || spec.engine == game_flight::Engine::Jet,
            target.flight.fitted() && target.speed_kts > spec.bands[game_flight::band_index(altitude_of(target))].military + 0.5)
        : detectors::ship_heat_nm(s, target.visual_size(), off_tail);
    const auto rain = s.rain.find(game_sensor_environment.rain);
    const double clear = rain == s.rain.end() ? 1.0 : rain->second;
    for (const auto& sensor : aircraft.detectors.infrared) {
        if (!sensor.camera && (!flying || std::abs(environment.relative_bearing_deg) > s.sector_deg)) continue;
        const double reach = std::min(heat * (sensor.camera ? 1.0 : sensor.range_nm / s.search_range_nm), sensor.range_nm) * clear;
        if (range_nm > reach) continue;
        const double chance = environment.visually_held ? 1.0 : game_visual::detection_chance(range_nm, reach, environment.sight_bonus);
        const double roll = sonar_sensor::turn_roll(target.id, aircraft.id, detectors::INFRARED_ID, sim_time);
        if (roll >= chance) continue;
        VisualObservation seen{};
        seen.observer_id = aircraft.id;
        seen.sensor_id = detectors::INFRARED_ID;
        seen.time_sec = sim_time;
        seen.observer_lon = aircraft.lon; seen.observer_lat = aircraft.lat;
        seen.bearing_sigma_deg = 0.5;
        seen.range_sigma_nm = std::max(0.2, range_nm * s.range_error);
        const auto off = [&](int salt) { return 1.7320508 * (2.0 * game_radar_detection_roll(target.id, aircraft.id, detectors::INFRARED_ID ^ salt, std::floor(sim_time)) - 1.0); };
        seen.measured_bearing_deg = std::fmod(heading_to(aircraft, target.lon, target.lat) + seen.bearing_sigma_deg * off(0x100) + 360.0, 360.0);
        seen.measured_range_nm = std::max(0.0, range_nm + seen.range_sigma_nm * off(0x200));
        seen.airborne = flying;
        seen.recognized = sensor.camera && !flying && range_nm <= s.named_within * reach; // The picture of a ship.
        seen.detection_probability = chance; seen.detection_roll = roll;
        detected.visual.push_back(seen);
        return;
    }
}
