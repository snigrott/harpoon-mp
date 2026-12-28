#pragma once
// GR-014 2.3: one look of every sensor of one unit at one target. How each kind of sensor
// detects is in sensors/; this only asks them in turn. It does not own platform state,
// sensor cadence, contact history, fusion or presentation.
#include "game_sensor_availability.hpp"
#include <vector>

namespace game_sensor_detection {

// The index is phase-local provenance for the existing contact processor;
// the observation itself contains only the successful sensor measurement.
struct RadarDetection {
    size_t radar_index;
    RadarObservation observation;
};

struct PairDetections {
    std::vector<RadarDetection> radar;
    std::vector<SonarObservation> passive_sonar;
    std::vector<SonarObservation> active_sonar;
    std::vector<VisualObservation> visual;
    std::vector<game_esm::Bearing> esm;
    // Receivers that scanned a receivable signal but failed the roll. This is
    // not an observation; it only separates a missed scan from a lost signal.
    std::vector<int> esm_missed_receivers;
    bool any() const { return !radar.empty() || !passive_sonar.empty() || !active_sonar.empty() || !visual.empty() || !esm.empty(); }
};

// No state mutation, no selection of a primary report, and no fusion. The
// caller owns subsequent evidence storage and contact management.
template<class Observer, class Target>
PairDetections evaluate_pair(const Observer& sensor, const Target& target,
        double distance_nm, double now_sec, const GameDetectionEnvironment& environment,
        const game_sensor_availability::Pair& pair_availability,
        const game_sensor_availability::Phase& availability) {
    PairDetections result;
    for (size_t i = 0; i < sensor.radars.size(); ++i)
        if (auto hit = radar_sensor::detect(sensor, target, sensor.radars[i], distance_nm,
                now_sec, environment, pair_availability))
            result.radar.push_back({i, *hit});
    for (const auto& sonar : sensor.sonars)
        if (auto hit = sonar_sensor::detect_passive(sensor, target, sonar, distance_nm,
                now_sec, environment, pair_availability, availability.sonar_emissions, availability.masked_sonar))
            result.passive_sonar.push_back(*hit);
    for (const auto& sonar : sensor.sonars)
        if (auto hit = sonar_sensor::detect_active(sensor, target, sonar, distance_nm,
                now_sec, environment, pair_availability))
            result.active_sonar.push_back(*hit);
    for (const auto& receiver : sensor.sonars)
        if (auto hit = sonar_sensor::detect_intercept(sensor, target, receiver,
                availability.sonar_emissions, distance_nm, now_sec, environment, pair_availability))
            result.passive_sonar.push_back(*hit);
    for (const auto& visual : sensor.visual_sensors)
        if (auto hit = visual_sensor::detect(sensor, target, visual, distance_nm, now_sec,
                environment, pair_availability))
            result.visual.push_back(*hit);
    const auto signals = availability.radar_emissions.find(target.id);
    if (pair_availability.esm_path && signals != availability.radar_emissions.end() && distance_nm > 0.0)
        for (const auto& receiver : availability.receivers_for(sensor.id)) {
            bool missed_roll = false;
            if (auto hit = esm_sensor::detect(sensor, target, receiver, signals->second, distance_nm,
                    now_sec, environment, pair_availability, &missed_roll))
                result.esm.push_back(*hit);
            else if (missed_roll)
                result.esm_missed_receivers.push_back(receiver.sensor_id);
        }
    return result;
}

} // namespace game_sensor_detection
