// GR-108: magnetic anomaly detectors. Part of class Simulation (sim_core.hpp); see detectors.hpp.
#include "../geo.hpp"
#include "../sim_core.hpp"

// An aircraft that flies low over a submarine notices its steel. It tells where, and nothing else about it.
void Simulation::feel_for_steel(const Entity& aircraft, const Entity& target, double range_nm, game_sensor_detection::PairDetections& detected) {
    if (aircraft.detectors.magnetic.empty() || !target.is_submarine || aircraft.vertical.domain != OperatingDomain::Air || !aircraft.vertical.altitude_m) return;
    const double reach = detectors::magnetic_reach_m(detector_settings, target.displacement_t);
    const double slant = std::hypot(range_nm * 1852.0, *aircraft.vertical.altitude_m + target.vertical.depth_m);
    if (slant > reach) return;
    // One throw for each pass: the same for three minutes.
    const double roll = sonar_sensor::turn_roll(target.id, aircraft.id, detectors::MAGNETIC_ID, sim_time);
    const double chance = detectors::magnetic_chance(detector_settings, slant, reach);
    if (roll >= chance) return;
    const double error = detector_settings.position_error_nm;
    SonarObservation found{};
    found.observer_id = aircraft.id;
    found.sensor_id = detectors::MAGNETIC_ID;
    found.time_sec = sim_time;
    found.kind = SonarObservationKind::ActiveEcho;
    found.observer_lon = aircraft.lon; found.observer_lat = aircraft.lat;
    found.measured_bearing_deg = heading_to(aircraft, target.lon, target.lat);
    found.measured_range_nm = range_nm;
    found.bearing_sigma_deg = std::min(45.0, std::atan2(error, std::max(range_nm, 0.01)) / game_esm::rad);
    found.range_sigma_nm = error;
    found.detection_probability = chance; found.detection_roll = roll;
    found.classification_level = 1; found.nature = game_sonar::Nature::Submarine; // Wrecks are not in the game.
    found.magnetic = true;
    detected.active_sonar.push_back(found);
    auto& told = magnetic_told[{aircraft.id, target.id}];
    if (told <= 0.0 || sim_time - told > game_radar_altitude::TACTICAL_TURN_SEC)
        queue_side_event(aircraft.side, std::string("MAD: ") + aircraft.name + " has a magnetic contact below");
    told = sim_time;
}
