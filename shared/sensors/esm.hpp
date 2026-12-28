#pragma once
// ESM: receivers that hear other units' radars and take a bearing.
// All ESM logic is here and in esm.cpp; the tables are in esm_rules.hpp (GR-011, GR-020).

#include "radar.hpp"
#include <cstdio>

struct Entity;

struct ESMReceiverRuntime {
    int sensor_id = 0;
    char name[48]{};
    double nominal_range_nm = 0.0;
    double bearing_error_deg = 1.0;
    double scan_interval_sec = 1.0; // Generic passive observation cadence when unspecified.
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0;
    bool scan_due = false;
    bool schedule_unavailable = false;
    game_esm::Generation generation = game_esm::Generation::Standard;
    bool targeting = false;    // Listening side of a missile targeting complex.
    bool warning_only = false; // Radar warning receiver: hears weapon radars, not search radars.
    // False for HF/DF-only sets: they cover communication bands, which are not
    // modelled, and must never hear a radar.
    bool radar_band = true;
};

namespace esm_sensor {

// Which receivers listen now. Due receivers are copied once per phase; their authoritative
// cadence remains on the physical runtime, for evidence retention between scans.
template<class Platform>
void prepare(Platform& platform, bool electromagnetic, double now_sec,
             std::map<uint32_t, std::vector<ESMReceiverRuntime>>& due_receivers) {
    for (auto& receiver : platform.esm_receivers) {
        sensor_common::schedule_scan(receiver, electromagnetic, now_sec);
        if (receiver.scan_due && receiver.radar_band)
            due_receivers[platform.id].push_back(receiver);
    }
    // Same compatibility receiver as the previous detection loop.
    if (electromagnetic && platform.esm_receivers.empty() && platform.esm_range_nm > 0.0) {
        ESMReceiverRuntime fallback{};
        fallback.nominal_range_nm = platform.esm_range_nm;
        fallback.bearing_error_deg = platform.esm_error_deg;
        fallback.generation = platform.esm_generation;
        fallback.scan_due = true;
        std::snprintf(fallback.name, sizeof(fallback.name), "%s",
            platform.esm_sensor_name[0] ? platform.esm_sensor_name : "ESM");
        due_receivers[platform.id].push_back(fallback);
    }
}

template<class Observer, class Target>
std::optional<game_esm::Bearing> detect(
        const Observer& sensor, const Target& target, const ESMReceiverRuntime& receiver,
        const std::vector<ActiveEmitter>& signals, double d, double sim_time,
        const GameDetectionEnvironment& environment,
        const sensor_common::Pair& pair,
        bool* missed_roll = nullptr) {
    if (missed_roll) *missed_roll = false;
    if (!pair.esm_path || !receiver.scan_due || signals.empty() || d <= 0)
        return std::nullopt;
    const double nominal_esm = receiver.nominal_range_nm;
    if (nominal_esm <= 0.0) return std::nullopt;
    // Several transmitters on one platform still give one bearing. Report the
    // radar heard: a weapon radar first, otherwise the one that carries farthest.
    const ActiveEmitter* heard = nullptr;
    double eligible_esm = 0.0;
    for (const auto& signal : signals) {
        if (receiver.warning_only && !signal.weapon_radar) continue;
        const double reach = environment.esm_terrain * std::min(nominal_esm,
            environment.radar_horizon(true, receiver.targeting) * std::max(0.0, game_esm::horizon_factor(receiver.generation) +
                game_esm::emission_modifier(signal.profile)));
        if (d > reach) continue;
        const bool better = !heard || (signal.weapon_radar && !heard->weapon_radar) ||
            (signal.weapon_radar == heard->weapon_radar && reach > eligible_esm);
        if (better) { heard = &signal; eligible_esm = reach; }
    }
    if (!heard) return std::nullopt;

    // One roll for each Tactical Turn, with a turn boundary of its own for each
    // pair, so a missed emitter stays missed for that turn.
    const double detection_probability = heard->weapon_radar ? 1.0 : game_esm::SEARCH_RADAR_TURN_CHANCE;
    const double scan_time = sensor_common::scheduled_scan_time(receiver, sim_time);
    const int esm_roll_sensor = receiver.sensor_id ^ static_cast<int>(0x40000000u);
    constexpr double turn = game_radar_altitude::TACTICAL_TURN_SEC;
    const double offset = turn * game_radar_detection_roll(target.id, sensor.id, esm_roll_sensor, -1.0);
    const double detection_roll = game_radar_detection_roll(target.id, sensor.id,
        esm_roll_sensor, 1.0e6 + std::floor((scan_time + offset) / turn));
    if (detection_roll >= detection_probability) {
        if (missed_roll) *missed_roll = true;
        return std::nullopt;
    }

    const double angle = std::atan2(target.x_nm - sensor.x_nm,
        target.y_nm - sensor.y_nm) / game_esm::rad;
    const uint32_t measurement_key = sensor.id * 65537u ^
        static_cast<uint32_t>(receiver.sensor_id);
    game_esm::Bearing bearing{};
    bearing.observer = sensor.id;
    bearing.x = sensor.x_nm;
    bearing.y = sensor.y_nm;
    bearing.degrees = game_esm::measure(angle, receiver.bearing_error_deg,
        measurement_key, scan_time);
    bearing.error = receiver.bearing_error_deg;
    bearing.nominal = nominal_esm;
    bearing.limit = eligible_esm;
    bearing.share = sensor.esm_share &&
        receiver.generation != game_esm::Generation::Basic;
    bearing.time_sec = sim_time;
    bearing.measurement_time_sec = sim_time;
    bearing.receiver_sensor_id = receiver.sensor_id;
    bearing.valid_sec = game_esm::sample_valid_sec(receiver.scan_interval_sec);
    // First-generation warning receivers cannot tell the type of radar.
    if (!receiver.warning_only || receiver.generation >= game_esm::Generation::Standard) {
        std::snprintf(bearing.emitter.data(), bearing.emitter.size(), "%s", heard->name.c_str());
        bearing.missile_seeker = heard->missile_seeker;
        bearing.navigation_radar = heard->profile == game_esm::Emission::Navigation;
    }
    bearing.detection_probability = detection_probability;
    bearing.detection_roll = detection_roll;
    return bearing;
}

// Fits an ESM receiver of the sensor database to a unit.
void fit(Entity& unit, const nlohmann::json& sensor);

} // namespace esm_sensor
