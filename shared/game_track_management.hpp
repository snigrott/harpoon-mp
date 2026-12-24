#pragma once

#include "game_side_knowledge.hpp"
#include "contact_designator.hpp"
#include <cstdio>

// Shared tactical contact state. Keep existing public type/enum names and
// protocol values for the simulation, presentation and regression consumers.
enum class ContactKind : uint8_t { None = 0, EsmLob = 1, PassiveFix = 2, ActiveRadar = 3, SonarBearing = 4, SonarFix = 5, ActiveSonarEcho = 6 };

struct RadarSensorTrack {
    uint32_t observer_id = 0;
    int sensor_id = 0;
    double last_update_sec = -1.0;
    double track_started_sec = -1.0;
    double estimated_x_nm = 0.0;
    double estimated_y_nm = 0.0;
    // Unfiltered position from the most recent observation. Display/fusion
    // uses the smoothed estimate above; motion is differenced from raw
    // measurements so the smoothing lag does not understate target speed.
    double measured_x_nm = 0.0;
    double measured_y_nm = 0.0;
    // Filtered velocity (nm/s), so smoothing does not trail a moving target.
    double velocity_x = 0.0;
    double velocity_y = 0.0;
    bool velocity_known = false;
};

enum class SensorFilterFamily : uint8_t { Esm = 1, PassiveSonar = 2, ActiveSonar = 3 };

struct SensorPolarTrack {
    uint32_t observer_id = 0;
    int sensor_id = 0;
    SensorFilterFamily family = SensorFilterFamily::Esm;
    double last_update_sec = -1.0;
    double filtered_bearing_deg = 0.0;
    double filtered_range_nm = 0.0;
};

struct SideContact {
    uint32_t target_id = 0; // Server-only authoritative Entity.id; never serialized.
    uint64_t public_handle = 0; // Random, side-scoped protocol handle; never derived from target_id.
    // Knowledge is side-owned. Never cache authoritative target affiliation or
    // platform type here; those require independent identification evidence.
    bool classified = false;
    bool platform_identified = false;
    ContactAffiliation affiliation = ContactAffiliation::Unknown;
    bool affiliation_manually_assigned = false;
    uint32_t track_number = 0;
    std::string contact_type = "unknown";
    double radar_track_started_sec = -1.0;
    double radar_valid_until_sec = -1.0;
    double previous_radar_update_sec = -1.0;
    uint32_t previous_radar_observer_id = 0;
    int previous_radar_sensor_id = 0;
    // Latest independent evidence and continuity state for each contributing
    // radar. Both collections are server-side and bounded.
    std::vector<RadarObservation> radar_observations;
    std::vector<RadarSensorTrack> radar_sensor_tracks;
    // Per-receiver/per-array filtered polar measurements. These are side-local
    // histories; a sensor never borrows another sensor's smoothing state.
    std::vector<SensorPolarTrack> polar_sensor_tracks;
    std::vector<SonarObservation> sonar_observations;
    std::vector<SonarObservation> active_sonar_observations;
    double previous_estimated_x_nm = 0.0;
    double previous_estimated_y_nm = 0.0;
    double estimated_heading_deg = 0.0;
    double estimated_speed_kts = 0.0;
    bool motion_known = false;
    ContactKind kind = ContactKind::None;
    FireControlQuality fcs_quality = FireControlQuality::None;
    // Keep radar-only quality separate from temporary supporting ESM evidence.
    FireControlQuality radar_only_quality = FireControlQuality::None;
    double estimated_x_nm = 0.0;
    double estimated_y_nm = 0.0;
    double uncertainty_major_nm = 0.0;
    double uncertainty_minor_nm = 0.0;
    double bearing_deg = 0.0;
    double bearing_origin_x_nm = 0.0;
    double bearing_origin_y_nm = 0.0;
    double bearing2_deg = 0.0;
    double bearing2_origin_x_nm = 0.0;
    double bearing2_origin_y_nm = 0.0;
    uint8_t esm_bearing_count = 0; // Retained bearings for display
    uint8_t esm_live_bearing_count = 0; // Current eligible LOBs
    double esm_lob_max_range_nm = 0.0;
    uint32_t esm_sensor1_id = 0; // Observer platform IDs.
    uint32_t esm_sensor2_id = 0;
    int esm_receiver1_id = 0;
    int esm_receiver2_id = 0;
    bool observed_radar_active = false;
    double created_sec = 0.0;
    double last_evidence_sec = 0.0; // Any current observation, including bearing-only.
    double last_esm_observation_sec = -1.0;
    // Last instant at which two current LOBs produced an accepted geometric fix.
    // A short hold prevents measurement jitter at a geometry boundary from
    // toggling a valid fix on/off every observation phase.
    double last_valid_esm_fix_sec = -1.0;
    double last_update_sec = 0.0; // Selected solution's observation time.
    double last_age_update_sec = 0.0;
    // GR-014 Block 3C: maintained tactical track state. Sensor measurements
    // correct this state; Block 5 publishes it read-only.
    double track_state_sec = -1.0;
};

// GR-014 Block 3C: mutable tactical tracks. Consumes already prepared
// side reports; does not schedule sensors, detect targets or assess knowledge.
namespace game_track_management {

inline constexpr double contact_retention_sec = 180.0;

// First-stage sensor filters: each physical radar, ESM receiver and sonar
// array owns an independent history. The time-based gain adapts to scan
// cadence without treating a long gap as continuity.
inline double sensor_position_gain(double elapsed_sec) {
    constexpr double SENSOR_FILTER_TIME_CONSTANT_SEC = 6.0;
    if (!std::isfinite(elapsed_sec) || elapsed_sec <= 0.0) return 1.0;
    return std::clamp(elapsed_sec /
        (elapsed_sec + SENSOR_FILTER_TIME_CONSTANT_SEC), 0.20, 0.85);
}

inline std::pair<double, double> smooth_sensor_position(
        double previous_x, double previous_y,
        double measured_x, double measured_y, double elapsed_sec) {
    const double gain = sensor_position_gain(elapsed_sec);
    return {
        previous_x + (measured_x - previous_x) * gain,
        previous_y + (measured_y - previous_y) * gain
    };
}

inline std::pair<double, double> smooth_sensor_polar(
        SideContact& contact, SensorFilterFamily family,
        uint32_t observer_id, int sensor_id, double measurement_time_sec,
        double measured_bearing_deg, double measured_range_nm,
        bool range_is_measured = true) {
    auto it = std::find_if(contact.polar_sensor_tracks.begin(),
        contact.polar_sensor_tracks.end(), [&](const SensorPolarTrack& track) {
            return track.family == family && track.observer_id == observer_id &&
                track.sensor_id == sensor_id;
        });
    if (it == contact.polar_sensor_tracks.end()) {
        contact.polar_sensor_tracks.push_back({observer_id, sensor_id, family,
            measurement_time_sec, measured_bearing_deg, measured_range_nm});
        return {measured_bearing_deg, measured_range_nm};
    }
    if (measurement_time_sec > it->last_update_sec + 1e-9) {
        const double gain = sensor_position_gain(
            measurement_time_sec - it->last_update_sec);
        const double bearing_delta = std::remainder(
            measured_bearing_deg - it->filtered_bearing_deg, 360.0);
        it->filtered_bearing_deg = std::fmod(
            it->filtered_bearing_deg + bearing_delta * gain + 360.0, 360.0);
        if (range_is_measured)
            it->filtered_range_nm +=
                (measured_range_nm - it->filtered_range_nm) * gain;
        it->last_update_sec = measurement_time_sec;
    }
    return {it->filtered_bearing_deg, it->filtered_range_nm};
}

// Second-stage side filter: apply every positional sensor family to the same
// maintained side contact. Uncertainty grows during the interval between
// solutions, then a scalar Kalman-style gain weights the new measurement
// against the existing estimate. Bearing-only anchors must initialize rather
// than pull a positional solution toward an arbitrary plot point.
// GR-014 3C: radar corrects strongly (higher minimum gain, and an innovation
// the prior cannot explain widens the prior). Other families keep the low
// minimum gain so triangulation jitter does not drag an established track.
inline constexpr double MIN_POSITION_GAIN = 0.15;
inline constexpr double MIN_RADAR_POSITION_GAIN = 0.35;
inline void correct_position(SideContact& contact, double measured_x,
        double measured_y, double measurement_sigma_nm, double sim_time,
        bool strong = false) {
    const bool initialize = contact.track_state_sec < 0.0 ||
        contact.kind == ContactKind::None ||
        contact.kind == ContactKind::EsmLob ||
        contact.kind == ContactKind::SonarBearing;
    const double measurement_sigma = std::max(0.05,
        std::isfinite(measurement_sigma_nm) ? measurement_sigma_nm : 50.0);
    if (initialize) {
        contact.estimated_x_nm = measured_x;
        contact.estimated_y_nm = measured_y;
        contact.uncertainty_major_nm = measurement_sigma;
        contact.uncertainty_minor_nm = measurement_sigma;
        contact.track_state_sec = sim_time;
        return;
    }

    // age_tracks() already advances uncertainty on every aging pass. Do not
    // add elapsed time again here or uncertainty would grow twice as fast.
    const double prior_sigma = std::max(0.05,
        contact.uncertainty_major_nm);
    double prior_variance = prior_sigma * prior_sigma;
    const double measurement_variance = measurement_sigma * measurement_sigma;
    if (strong) {
        // Newly established motion or a manoeuvre: more than three sigma off
        // means the prior was overconfident, not that the radar is wrong.
        const double innovation = std::hypot(measured_x - contact.estimated_x_nm,
                                             measured_y - contact.estimated_y_nm);
        if (innovation * innovation > 9.0 * (prior_variance + measurement_variance))
            prior_variance = innovation * innovation - measurement_variance;
    }
    const double gain = std::clamp(
        prior_variance / (prior_variance + measurement_variance),
        strong ? MIN_RADAR_POSITION_GAIN : MIN_POSITION_GAIN, 0.80);
    contact.estimated_x_nm += (measured_x - contact.estimated_x_nm) * gain;
    contact.estimated_y_nm += (measured_y - contact.estimated_y_nm) * gain;
    const double posterior_sigma = std::max(0.05,
        // Valid for any gain, including a clamped one: repeated corrections
        // converge to an honest residual instead of shrinking without limit.
        std::sqrt((1.0 - gain) * (1.0 - gain) * prior_variance +
                  gain * gain * measurement_variance));
    contact.uncertainty_major_nm = posterior_sigma;
    contact.uncertainty_minor_nm = posterior_sigma;
    contact.track_state_sec = sim_time;
}


inline void select_sonar_bearing_only(SideContact& c) {
    c.kind = ContactKind::SonarBearing;
    c.motion_known = false;
    c.fcs_quality = FireControlQuality::BearingOnly;
    c.last_update_sec = c.last_evidence_sec;
    // A plot anchor along one LOB is a display aid only, not a range estimate.
    constexpr double SONAR_LOB_PLOT_ANCHOR_NM = 10.0;
    c.estimated_x_nm = c.bearing_origin_x_nm +
        SONAR_LOB_PLOT_ANCHOR_NM * std::sin(c.bearing_deg * game_esm::rad);
    c.estimated_y_nm = c.bearing_origin_y_nm +
        SONAR_LOB_PLOT_ANCHOR_NM * std::cos(c.bearing_deg * game_esm::rad);
    c.uncertainty_major_nm = c.uncertainty_minor_nm = 0.0;
}

inline void select_bearing_only(SideContact& c) {
    c.kind = ContactKind::EsmLob;
    c.motion_known = false;
    c.fcs_quality = FireControlQuality::BearingOnly;
    c.last_update_sec = c.last_esm_observation_sec;
    const double anchor = std::min(30.0, c.esm_lob_max_range_nm);
    c.estimated_x_nm = c.bearing_origin_x_nm + anchor * std::sin(c.bearing_deg * game_esm::rad);
    c.estimated_y_nm = c.bearing_origin_y_nm + anchor * std::cos(c.bearing_deg * game_esm::rad);
    c.uncertainty_major_nm = c.uncertainty_minor_nm = 0;
}

// Dead-reckon established tracks to the current tick before new measurements
// correct them. age_tracks() owns uncertainty growth and withdraws motion_known
// after 60 s without radar, which bounds how long a track can coast.
inline void predict(std::map<uint32_t, SideContact>& contacts, double sim_time) {
    constexpr double DEG2RAD_TRACK = 3.14159265358979323846 / 180.0;
    for (auto& [target_id, contact] : contacts) {
        (void)target_id;
        if (contact.track_state_sec < 0.0) {
            contact.track_state_sec = sim_time;
            continue;
        }
        const double dt = sim_time - contact.track_state_sec;
        if (dt <= 0.0) continue;
        // Between positional measurements, advance only a track whose
        // motion has actually been established from side-owned evidence.
        if (contact.motion_known && contact.kind != ContactKind::EsmLob && contact.kind != ContactKind::SonarBearing) {
            const double distance_nm = contact.estimated_speed_kts * dt / 3600.0;
            const double heading_rad = contact.estimated_heading_deg * DEG2RAD_TRACK;
            contact.estimated_x_nm += std::sin(heading_rad) * distance_nm;
            contact.estimated_y_nm += std::cos(heading_rad) * distance_nm;
        }
        contact.track_state_sec = sim_time;
    }
}

template<class Entity, class Log>
void update_esm_state(Side viewer_side, const char* side_label, SideContact& contact,
                      const Entity& target, uint8_t current_count,
                      const ContactDesignationCatalog& contact_designators, Log& log_side_sensor_event) {
    const uint8_t previous_count = contact.esm_live_bearing_count;
    contact.observed_radar_active = current_count != 0;
    if (previous_count == current_count) return;
    contact.esm_live_bearing_count = current_count;
    // A held radar solution must not retain a temporary quality uplift
    // from a passive fix that is no longer supported. No new radar sample
    // is implied by the loss of passive evidence.
    if (current_count < 2 && contact.kind == ContactKind::ActiveRadar)
        contact.fcs_quality = std::min(contact.fcs_quality, contact.radar_only_quality);
    const std::string designation = contact_designators.format(
        contact.contact_type, contact.track_number);
    char client_msg[384]{}, server_msg[512]{};
    if (current_count == 2) {
        std::snprintf(client_msg, sizeof(client_msg),
                      "ESM [%s]: %s PASSIVE FIX ESTABLISHED (2 current LOBs)",
                      side_label, designation.c_str());
    } else if (current_count == 1 && previous_count == 2) {
        std::snprintf(client_msg, sizeof(client_msg),
                      "ESM [%s]: %s FIX NO LONGER VALID (1 current LOB; retained position aging)",
                      side_label, designation.c_str());
    } else if (current_count == 1) {
        std::snprintf(client_msg, sizeof(client_msg),
                      "ESM [%s]: %s EMITTER DETECTED (1 LOB; no passive range fix)",
                      side_label, designation.c_str());
    } else {
        std::snprintf(client_msg, sizeof(client_msg),
                      "ESM [%s]: %s EMISSION LOST (0 current LOBs; retained track aging)",
                      side_label, designation.c_str());
    }
    std::snprintf(server_msg, sizeof(server_msg), "%s [TRUE: %s]",
                  client_msg, target.name);
    log_side_sensor_event(viewer_side, client_msg, server_msg);
}

// Age existing tracks and retire stale ones before applying measurements.
// Entity metadata is used for legacy diagnostic text and liveness only.
template<class Platforms, class Log>
void age_tracks(Side viewer_side, const char* side_label,
                std::map<uint32_t, SideContact>& contacts, const Platforms& entities,
                double sim_time, double contact_drop_sec,
                const ContactDesignationCatalog& contact_designators, Log& log_side_sensor_event) {
    using Entity = typename Platforms::value_type;
    for (auto it = contacts.begin(); it != contacts.end();) {
        const double age = sim_time - it->second.last_update_sec;
        const double evidence_age = sim_time - it->second.last_evidence_sec;
        if (evidence_age > contact_drop_sec) {
            const Entity* lost_target = nullptr;
            for (const auto& entity : entities)
                if (entity.id == it->first) { lost_target = &entity; break; }
            if (lost_target) {
                const std::string designation = contact_designators.format(
                    it->second.contact_type, it->second.track_number);
                char client_msg[256]{}, server_msg[384]{};
                std::snprintf(client_msg, sizeof(client_msg),
                              "TRACK [%s]: LOST %s (track stale %.0fs)",
                              side_label, designation.c_str(), evidence_age);
                std::snprintf(server_msg, sizeof(server_msg),
                              "TRACK [%s]: LOST %s [ENTITY #%u TRUE: %s] (track stale %.0fs)",
                              side_label, designation.c_str(),
                              it->first, lost_target->name, evidence_age);
                log_side_sensor_event(viewer_side, client_msg, server_msg);
            } else {
                const std::string designation = contact_designators.format(
                    it->second.contact_type, it->second.track_number);
                char client_msg[256]{}, server_msg[384]{};
                std::snprintf(client_msg, sizeof(client_msg),
                              "TRACK [%s]: LOST %s (track stale %.0fs)",
                              side_label, designation.c_str(), evidence_age);
                std::snprintf(server_msg, sizeof(server_msg),
                              "%s [ENTITY #%u]", client_msg, it->first);
                log_side_sensor_event(viewer_side, client_msg, server_msg);
            }
            it = contacts.erase(it);
        } else {
            auto& c = it->second;
            if (c.esm_bearing_count && sim_time - c.last_esm_observation_sec > contact_drop_sec) {
                c.esm_bearing_count = 0;
                c.esm_sensor1_id = c.esm_sensor2_id = 0;
                c.esm_receiver1_id = c.esm_receiver2_id = 0;
                c.bearing_deg = c.bearing_origin_x_nm = c.bearing_origin_y_nm = 0;
                c.bearing2_deg = c.bearing2_origin_x_nm = c.bearing2_origin_y_nm = 0;
                c.esm_lob_max_range_nm = 0;
            }
            if (age > contact_drop_sec && c.esm_bearing_count == 1 && c.kind != ContactKind::EsmLob)
                select_bearing_only(c);
            // Grow uncertainty only by elapsed time since the previous
            // aging pass. evaluate_sensors() may run more than once per
            // tick, so adding the contact's total age here compounds
            // error and makes stale tracks expand far too quickly.
            const double age_dt = std::max(0.0, sim_time - it->second.last_age_update_sec);
            if (age > 0.0 && age_dt > 0.0 && it->second.kind != ContactKind::EsmLob && it->second.kind != ContactKind::SonarBearing) {
                it->second.uncertainty_major_nm += age_dt * 0.002;
                it->second.uncertainty_minor_nm += age_dt * 0.001;
            }
            it->second.last_age_update_sec = sim_time;

            // A stale radar observation remains a positional track but
            // is no longer a fire-control-quality solution. Older
            // positional tracks eventually fall back to bearing-level
            // quality before the normal stale-track timeout.
            if (age > 60.0 && it->second.fcs_quality == FireControlQuality::FireControl)
                it->second.fcs_quality = FireControlQuality::Positional;
            if (age > 120.0 && it->second.fcs_quality == FireControlQuality::Positional)
                it->second.fcs_quality = FireControlQuality::BearingOnly;
            const double radar_age = sim_time - it->second.previous_radar_update_sec;
            if (it->second.previous_radar_update_sec >= 0.0) {
                if (radar_age > 60.0) {
                    it->second.motion_known = false;
                    if (it->second.radar_only_quality == FireControlQuality::FireControl)
                        it->second.radar_only_quality = FireControlQuality::Positional;
                }
                if (radar_age > 120.0 &&
                    it->second.radar_only_quality == FireControlQuality::Positional)
                    it->second.radar_only_quality = FireControlQuality::BearingOnly;
            }
            ++it;
        }
    }

    for (auto& [id, c] : contacts) {
        if (!c.esm_live_bearing_count) continue;
        const auto present = std::find_if(entities.begin(), entities.end(),
            [id](const Entity& e) { return e.id == id; });
        if (present == entities.end() || !present->alive || present->side == viewer_side) {
            c.esm_live_bearing_count = 0;
            c.observed_radar_active = false;
            if (c.kind == ContactKind::ActiveRadar)
                c.fcs_quality = std::min(c.fcs_quality, c.radar_only_quality);
        }
    }
}

// Advance one side's track picture using its own precomputed reports.
// Handle allocation and event delivery remain simulation-owned callbacks.
template<class Platforms, class Log, class Allocate>
void process(Side viewer_side, const char* side_label,
             std::map<uint32_t, SideContact>& contacts,
             const game_side_knowledge::SideReports<typename Platforms::value_type>& reports,
             const Platforms& entities, double sim_time, double contact_drop_sec,
             uint32_t& next_number, const ContactDesignationCatalog& contact_designators,
             Log&& log_side_sensor_event, Allocate&& allocate_public_handle) {
    using Entity = typename Platforms::value_type;
    // Existing hold for temporarily marginal ESM geometry.
    constexpr double ESM_FIX_HOLD_SEC = 6.0;
    age_tracks(viewer_side, side_label, contacts, entities, sim_time, contact_drop_sec,
               contact_designators, log_side_sensor_event);
    predict(contacts, sim_time);
    for (const auto& prepared : reports.targets) {
        const auto& target = *prepared.input->target;
        const auto& fresh = prepared.input->fresh;
        const auto& successful_radar_observations = fresh.radar;
        const auto& successful_sonar_observations = fresh.passive_sonar;
        const auto& successful_active_sonar_observations = fresh.active_sonar;
        const auto prior = contacts.find(target.id);
        bool between_scans = false;
        // Track continuity is a side-owned decision, not a new
        // observation. Check the prior reporting sensor after aging.
        if (prior != contacts.end() &&
            prior->second.radar_valid_until_sec > sim_time + 1e-9) {
            for (const auto& sensor : entities) {
                if (!sensor.alive || sensor.is_missile || sensor.side != viewer_side ||
                    prior->second.previous_radar_observer_id != sensor.id) continue;
                for (const auto& radar : sensor.radars) {
                    if (!radar.scan_due && !radar.schedule_unavailable &&
                        radar.next_scan_sec > sim_time &&
                        prior->second.previous_radar_sensor_id == radar.sensor_id)
                        between_scans = true;
                }
            }
        }

        const bool radar_detected = prepared.primary != nullptr;
        const double radar_range = radar_detected ? prepared.primary->distance_nm : 0.0;
        double measured_radar_range = 0.0;
        const Entity* radar_reporter = radar_detected ? prepared.primary->observer : nullptr;
        const RadarSensorRuntime* reporting_radar = radar_detected ? prepared.primary->radar : nullptr;
        auto fix = prepared.esm;
        // Determine whether the prior fix should be held before creating a
        // new contact. This keeps empty sensor phases from manufacturing tracks.
        const size_t current_fusion_sources = fix.eligible_observation_count;
        const bool hold_prior_fix =
            fix.count < 2 && current_fusion_sources >= 2 &&
            prior != contacts.end() &&
            prior->second.esm_live_bearing_count == 2 &&
            prior->second.last_valid_esm_fix_sec >= 0.0 &&
            sim_time - prior->second.last_valid_esm_fix_sec <= ESM_FIX_HOLD_SEC;
        if (!radar_detected && fix.count == 0 && !hold_prior_fix &&
            successful_sonar_observations.empty() &&
            successful_active_sonar_observations.empty()) {
            if (prior != contacts.end() &&
                prior->second.esm_live_bearing_count != 0)
                update_esm_state(viewer_side, side_label, prior->second, target, 0,
                    contact_designators, log_side_sensor_event);
            continue;
        }

        const bool existed = prior != contacts.end();
        SideContact& contact = existed ? prior->second : contacts[target.id];
        const ContactKind old_kind = contact.kind;

        // Filter each ESM receiver's bearing independently before the
        // geometric solution is consumed by the side-level estimator.
        if (fix.count > 0) {
            std::vector<game_esm::Bearing> filtered_bearings;
            auto filter_esm_bearing = [&](game_esm::Bearing bearing) {
                const double measured_at = bearing.measurement_time_sec >= 0.0
                    ? bearing.measurement_time_sec : bearing.time_sec;
                const auto filtered = smooth_sensor_polar(contact, SensorFilterFamily::Esm,
                    bearing.observer, bearing.receiver_sensor_id, measured_at,
                    bearing.degrees, 0.0, false);
                bearing.degrees = filtered.first;
                filtered_bearings.push_back(bearing);
            };
            filter_esm_bearing(fix.first);
            if (fix.count >= 2) filter_esm_bearing(fix.second);
            const size_t eligible = fix.eligible_observation_count;
            fix = game_esm::select(filtered_bearings, sim_time);
            fix.eligible_observation_count = eligible;
        }
        const auto raw_esm_count = fix.count;
        // A held fix reuses the last accepted geometry/position. Fresh
        // LOBs keep the emitter observed, but rejected noisy geometry
        // is never promoted into a new fix.
        const uint8_t esm_count = hold_prior_fix ? 2 : raw_esm_count;
        const double bx1 = hold_prior_fix ? prior->second.bearing_origin_x_nm : fix.first.x;
        const double by1 = hold_prior_fix ? prior->second.bearing_origin_y_nm : fix.first.y;
        const double br1 = hold_prior_fix ? prior->second.bearing_deg : fix.first.degrees;
        const double bx2 = hold_prior_fix ? prior->second.bearing2_origin_x_nm : fix.second.x;
        const double by2 = hold_prior_fix ? prior->second.bearing2_origin_y_nm : fix.second.y;
        const double br2 = hold_prior_fix ? prior->second.bearing2_deg : fix.second.degrees;
        const double max_esm = hold_prior_fix ? prior->second.esm_lob_max_range_nm
            : std::max(fix.first.nominal, fix.second.nominal);
        const auto esm_sensor1_id = hold_prior_fix ? prior->second.esm_sensor1_id : fix.first.observer;
        const auto esm_sensor2_id = hold_prior_fix ? prior->second.esm_sensor2_id : fix.second.observer;
        const double prior_solution_update_sec = contact.last_update_sec;
        const double prior_age_update_sec = contact.last_age_update_sec;
        contact.target_id=target.id;
        if (!existed) contact.created_sec = sim_time;
        // Retained ESM samples keep a live contact current between
        // receiver scans, but they are not new evidence. Only a fresh
        // radar return or a receiver that actually scanned and
        // observed the emitter may advance evidence timestamps.
        const bool fresh_esm_observation = !fresh.esm.empty();
        // Every fresh measurement family, including an active-only
        // sonar echo, refreshes the evidence clock. Held geometry does not.
        if (fresh.has_fresh_evidence())
            contact.last_evidence_sec = sim_time;
        if (fresh_esm_observation)
            contact.last_esm_observation_sec = sim_time;
        if (raw_esm_count == 2 && fresh_esm_observation)
            contact.last_valid_esm_fix_sec = sim_time;
        if (contact.public_handle == 0)
            contact.public_handle = allocate_public_handle();
        if (contact.track_number == 0) {
            contact.track_number = next_number++;
        }
        // A new detection begins as an unknown contact. Do not copy
        // authoritative Entity domain/type into side-owned knowledge.
        // Sensor/signature classification may promote this later.
        std::string assessed_contact_type = existed ? contact.contact_type : "unknown";
        if (!contact_designators.contains(assessed_contact_type))
            assessed_contact_type = "unknown";
        // Classification stages 1-3 retain this assigned designation.
        // A domain change is allowed only when sensor assessment improves.
        contact.contact_type = assessed_contact_type;
        // Transition events describe new sensor evidence, not a new
        // authoritative entity. Initial ACQUIRED events already cover
        // newly created contacts; later changes get their own message.
        if (existed) update_esm_state(viewer_side, side_label, contact, target, esm_count,
            contact_designators, log_side_sensor_event);
        else contact.esm_live_bearing_count = esm_count;
        const ContactAffiliation prior_affiliation = contact.affiliation;
        contact.last_update_sec=sim_time;
        contact.last_age_update_sec=sim_time;
        if (hold_prior_fix && !radar_detected) {
            // Fresh bearings are evidence, but the held position is not
            // a new solution. Preserve its observation/aging clocks.
            // A fresh radar detection is a new solution and must refresh them.
            contact.last_update_sec = prior_solution_update_sec;
            contact.last_age_update_sec = prior_age_update_sec;
        }

        // ESM observations are retained even when radar also has the
        // target. Radar improves the positional/FCS solution, but it
        // must not erase the independently observed ESM LOB geometry.
        if (esm_count > 0) {
            contact.bearing_deg=br1; contact.bearing_origin_x_nm=bx1;
            contact.bearing_origin_y_nm=by1; contact.esm_bearing_count=esm_count;
            contact.esm_lob_max_range_nm=max_esm;
            contact.esm_sensor1_id=esm_sensor1_id;
            contact.esm_sensor2_id=esm_sensor2_id;
            contact.esm_receiver1_id=hold_prior_fix ? prior->second.esm_receiver1_id : fix.first.receiver_sensor_id;
            contact.esm_receiver2_id=hold_prior_fix ? prior->second.esm_receiver2_id : fix.second.receiver_sensor_id;
            contact.observed_radar_active=true;
            if (esm_count >= 2) {
                contact.bearing2_deg=br2; contact.bearing2_origin_x_nm=bx2;
                contact.bearing2_origin_y_nm=by2;
            } else {
                // The previous second bearing belongs to an older
                // observation set; never publish it as part of this one.
                contact.bearing2_deg = 0.0;
                contact.bearing2_origin_x_nm = 0.0;
                contact.bearing2_origin_y_nm = 0.0;
                contact.esm_sensor2_id = 0;
            }
        }

        // Retain the latest independent observation from every sonar.
        // A sonar LOB is not an ESM LOB and is never written into ESM custody.
        for (const auto& observation : successful_sonar_observations) {
            const std::string designation = contact_designators.format(
                contact.contact_type, contact.track_number);
            char client_msg[256]{}, server_msg[384]{};
            std::snprintf(client_msg, sizeof(client_msg),
                "PASSIVE SONAR [%s]: %s — sensor %d",
                side_label, designation.c_str(), observation.sensor_id);
            std::snprintf(server_msg, sizeof(server_msg),
                "PASSIVE SONAR [%s]: %s — observer #%u sensor %d [ENTITY #%u TRUE: %s]",
                side_label, designation.c_str(), observation.observer_id,
                observation.sensor_id, target.id, target.name);
            log_side_sensor_event(viewer_side, client_msg, server_msg);
        }
        for (const auto& observation : successful_active_sonar_observations) {
            const std::string designation = contact_designators.format(contact.contact_type, contact.track_number);
            char client_msg[256]{}, server_msg[384]{};
            std::snprintf(client_msg, sizeof(client_msg), "ACTIVE SONAR ECHO [%s]: %s — sensor %d",
                side_label, designation.c_str(), observation.sensor_id);
            std::snprintf(server_msg, sizeof(server_msg),
                "ACTIVE SONAR ECHO [%s]: %s — observer #%u sensor %d [ENTITY #%u TRUE: %s]",
                side_label, designation.c_str(), observation.observer_id,
                observation.sensor_id, target.id, target.name);
            log_side_sensor_event(viewer_side, client_msg, server_msg);
        }
        contact.sonar_observations = prepared.sonar.passive;
        contact.active_sonar_observations = prepared.sonar.active;
        auto sonar_fix = prepared.sonar.fix;
        if (sonar_fix.valid) {
            auto filter_sonar_bearing = [&](SonarObservation& observation) {
                const auto filtered = smooth_sensor_polar(contact,
                    SensorFilterFamily::PassiveSonar, observation.observer_id,
                    observation.sensor_id, observation.time_sec,
                    observation.measured_bearing_deg, 0.0, false);
                observation.measured_bearing_deg = filtered.first;
            };
            filter_sonar_bearing(sonar_fix.first);
            filter_sonar_bearing(sonar_fix.second);
            sonar_fix = game_side_knowledge::select_sonar_bearing_fix(
                {sonar_fix.first, sonar_fix.second}, sim_time);
        }
        SonarObservation active_echo_copy{};
        const SonarObservation* active_echo = prepared.sonar.echo;
        if (active_echo) {
            active_echo_copy = *active_echo;
            const auto filtered = smooth_sensor_polar(contact,
                SensorFilterFamily::ActiveSonar, active_echo_copy.observer_id,
                active_echo_copy.sensor_id, active_echo_copy.time_sec,
                active_echo_copy.measured_bearing_deg,
                active_echo_copy.measured_range_nm, true);
            active_echo_copy.measured_bearing_deg = filtered.first;
            active_echo_copy.measured_range_nm = filtered.second;
            active_echo = &active_echo_copy;
        }
        // A retained-bearing intersection is a new measurement only when one
        // of its bearings was taken this tick; never re-apply old geometry.
        const auto measured_now = [sim_time](double measured_at) {
            return std::abs(sim_time - measured_at) <= 1e-9;
        };
        const bool fresh_sonar_fix = sonar_fix.valid &&
            (measured_now(sonar_fix.first.time_sec) ||
             measured_now(sonar_fix.second.time_sec));
        const auto esm_measured_now = [&](const game_esm::Bearing& bearing) {
            return measured_now(bearing.measurement_time_sec >= 0.0
                ? bearing.measurement_time_sec : bearing.time_sec);
        };
        const bool fresh_esm_fix = !hold_prior_fix && esm_count == 2 &&
            (esm_measured_now(fix.first) || esm_measured_now(fix.second));
        // Bearing-only evidence (one ESM or sonar LOB) must not replace a
        // position held from any sensor family. Recent radar also outranks
        // passive fixes and echoes. The kept position ages normally until a
        // new positional observation or the stale timeout.
        const bool holds_position =
            contact.kind == ContactKind::PassiveFix || contact.kind == ContactKind::SonarFix ||
            contact.kind == ContactKind::ActiveRadar ||
            contact.kind == ContactKind::ActiveSonarEcho;
        const bool new_position = esm_count == 2 || fresh_sonar_fix || active_echo;
        const bool preserve_better_fix =
            existed && !radar_detected && holds_position &&
            sim_time - prior_solution_update_sec <= contact_drop_sec &&
            (!new_position ||
             (old_kind == ContactKind::ActiveRadar &&
              (between_scans || sim_time - prior_solution_update_sec <= 60.0)));
        const double active_echo_variance = prepared.sonar.echo_variance;
        std::erase_if(contact.polar_sensor_tracks,
            [&](const SensorPolarTrack& track) {
                return track.last_update_sec >= 0.0 &&
                    sim_time - track.last_update_sec > 60.0;
            });
        if (contact.polar_sensor_tracks.size() > 96) {
            std::sort(contact.polar_sensor_tracks.begin(),
                contact.polar_sensor_tracks.end(),
                [](const SensorPolarTrack& a, const SensorPolarTrack& b) {
                    return a.last_update_sec > b.last_update_sec;
                });
            contact.polar_sensor_tracks.resize(96);
        }

        if (radar_detected && radar_reporter) {
            contact.radar_observations = prepared.retained_radar;
            // Publish one side-private event per successful sensor. The
            // fused contact remains singular; these records explain which
            // physical radars contributed to the observation update.
            for (const auto& observation : successful_radar_observations) {
                const std::string designation = contact_designators.format(
                    contact.contact_type, contact.track_number);
                char client_msg[256]{}, server_msg[384]{};
                std::snprintf(client_msg, sizeof(client_msg),
                    "RADAR OBSERVATION [%s]: %s — sensor %d",
                    side_label, designation.c_str(), observation.sensor_id);
                std::snprintf(server_msg, sizeof(server_msg),
                    "RADAR OBSERVATION [%s]: %s — observer #%u sensor %d [ENTITY #%u TRUE: %s]",
                    side_label, designation.c_str(), observation.observer_id,
                    observation.sensor_id, target.id, target.name);
                log_side_sensor_event(viewer_side, client_msg, server_msg);
            }
            const auto& fused = prepared.radar;
            double total_weight = 0.0;
            double weighted_x = 0.0, weighted_y = 0.0;
            double estimate_x = 0.0, estimate_y = 0.0;
            double primary_x = 0.0, primary_y = 0.0;
            measured_radar_range = fused.primary_range;

            // Maintain a separate continuity history for every radar
            // that produced a successful observation this phase. The
            // selected primary radar drives the published motion
            // estimate, but it must not be the only sensor whose
            // history is retained.
            constexpr double RADAR_TRACK_CONTINUITY_SEC = 60.0;
            // The vector can grow after encountering the primary sample.
            // Save values, never retain a pointer across push_back.
            bool primary_track_found = false;
            double primary_track_started_sec = -1.0;
            bool primary_track_continuous = false;
            bool any_continuous_radar_track = false;
            double primary_previous_update_sec = -1.0;
            double primary_measured_x_nm = 0.0, primary_measured_y_nm = 0.0;
            double primary_previous_measured_x_nm = 0.0;
            double primary_previous_measured_y_nm = 0.0;

            for (const auto& observation : successful_radar_observations) {
                RadarSensorTrack* sensor_track = nullptr;
                for (auto& track : contact.radar_sensor_tracks) {
                    if (track.observer_id == observation.observer_id &&
                        track.sensor_id == observation.sensor_id) {
                        sensor_track = &track;
                        break;
                    }
                }
                if (!sensor_track) {
                    contact.radar_sensor_tracks.push_back(
                        {observation.observer_id, observation.sensor_id,
                         -1.0, -1.0, 0.0, 0.0, 0.0, 0.0});
                    sensor_track = &contact.radar_sensor_tracks.back();
                }

                const bool continuous =
                    sensor_track->last_update_sec >= 0.0 &&
                    sensor_track->last_update_sec < sim_time - 1e-9 &&
                    sensor_track->last_update_sec >=
                        sim_time - RADAR_TRACK_CONTINUITY_SEC;
                if (!continuous) {
                    sensor_track->track_started_sec = sim_time;
                    sensor_track->velocity_known = false;
                }
                // Every successful radar observation contributes its own
                // continuity evidence. The selected primary radar is only
                // the display/motion reference and must not gate track quality.
                any_continuous_radar_track =
                    any_continuous_radar_track || continuous;

                const double bearing_rad =
                    observation.measured_bearing_deg *
                    3.14159265358979323846 / 180.0;
                const double sensor_x =
                    observation.observer_x_nm +
                    observation.measured_range_nm * std::sin(bearing_rad);
                const double sensor_y =
                    observation.observer_y_nm +
                    observation.measured_range_nm * std::cos(bearing_rad);
                double filtered_x = sensor_x, filtered_y = sensor_y;
                if (continuous) {
                    const double elapsed = sim_time - sensor_track->last_update_sec;
                    // Smooth around the predicted position. The first pair
                    // of samples seeds velocity; later ones refine it.
                    if (!sensor_track->velocity_known) {
                        sensor_track->velocity_x =
                            (sensor_x - sensor_track->measured_x_nm) / elapsed;
                        sensor_track->velocity_y =
                            (sensor_y - sensor_track->measured_y_nm) / elapsed;
                        sensor_track->velocity_known = true;
                    }
                    const double predicted_x = sensor_track->estimated_x_nm +
                        sensor_track->velocity_x * elapsed;
                    const double predicted_y = sensor_track->estimated_y_nm +
                        sensor_track->velocity_y * elapsed;
                    const auto filtered = smooth_sensor_position(
                        predicted_x, predicted_y, sensor_x, sensor_y, elapsed);
                    filtered_x = filtered.first;
                    filtered_y = filtered.second;
                    const double alpha = sensor_position_gain(elapsed);
                    const double beta = alpha * alpha / (2.0 - alpha);
                    sensor_track->velocity_x += beta * (sensor_x - predicted_x) / elapsed;
                    sensor_track->velocity_y += beta * (sensor_y - predicted_y) / elapsed;
                }

                if (observation.observer_id == radar_reporter->id &&
                    observation.sensor_id == reporting_radar->sensor_id) {
                    primary_track_found = true;
                    primary_track_started_sec = sensor_track->track_started_sec;
                    primary_track_continuous = continuous;
                    primary_previous_update_sec = sensor_track->last_update_sec;
                    primary_measured_x_nm = sensor_x;
                    primary_measured_y_nm = sensor_y;
                    primary_previous_measured_x_nm = sensor_track->measured_x_nm;
                    primary_previous_measured_y_nm = sensor_track->measured_y_nm;
                    primary_x = filtered_x;
                    primary_y = filtered_y;
                }

                // Rebuild the side fusion from independently filtered sensor
                // positions. Weight each source by its own bearing/range error.
                const double bearing_sigma_rad = observation.bearing_sigma_deg *
                    3.14159265358979323846 / 180.0;
                const double cross_track_sigma =
                    observation.measured_range_nm * bearing_sigma_rad;
                const double variance = std::max(1.0e-6,
                    observation.range_sigma_nm * observation.range_sigma_nm +
                    cross_track_sigma * cross_track_sigma);
                const double weight = 1.0 / variance;
                weighted_x += filtered_x * weight;
                weighted_y += filtered_y * weight;
                total_weight += weight;

                sensor_track->last_update_sec = sim_time;
                sensor_track->estimated_x_nm = filtered_x;
                sensor_track->estimated_y_nm = filtered_y;
                sensor_track->measured_x_nm = sensor_x;
                sensor_track->measured_y_nm = sensor_y;
            }

            if (total_weight <= 0.0) continue;
            estimate_x = weighted_x / total_weight;
            estimate_y = weighted_y / total_weight;

            if (primary_track_found) {
                contact.radar_track_started_sec = primary_track_started_sec;
                if (primary_track_continuous) {
                    const double elapsed =
                        sim_time - primary_previous_update_sec;
                    // Differencing raw measurements avoids the first-stage
                    // smoothing lag; the filtered position is for display and
                    // fusion only.
                    const double mx =
                        primary_measured_x_nm - primary_previous_measured_x_nm;
                    const double my =
                        primary_measured_y_nm - primary_previous_measured_y_nm;
                    const double distance_nm = std::hypot(mx, my);
                    contact.estimated_speed_kts =
                        distance_nm * 3600.0 / elapsed;
                    if (distance_nm > 1.0e-6) {
                        contact.estimated_heading_deg = std::fmod(
                            std::atan2(mx, my) * 180.0 /
                                3.14159265358979323846 + 360.0,
                            360.0);
                    }
                    contact.motion_known = true;
                } else {
                    contact.motion_known = false;
                }
            }

            // Bound per-sensor history. Expired sensors are retained
            // briefly for diagnostics but cannot contribute motion.
            contact.radar_sensor_tracks.erase(std::remove_if(
                contact.radar_sensor_tracks.begin(), contact.radar_sensor_tracks.end(),
                [&](const RadarSensorTrack& track) {
                    return track.last_update_sec >= 0.0 &&
                        sim_time - track.last_update_sec > RADAR_TRACK_CONTINUITY_SEC;
                }), contact.radar_sensor_tracks.end());
            if (contact.radar_sensor_tracks.size() > 32) {
                std::sort(contact.radar_sensor_tracks.begin(), contact.radar_sensor_tracks.end(),
                    [](const RadarSensorTrack& a, const RadarSensorTrack& b) {
                        return a.last_update_sec > b.last_update_sec;
                    });
                contact.radar_sensor_tracks.resize(32);
            }
            contact.previous_radar_observer_id = radar_reporter->id;
            contact.previous_radar_sensor_id = reporting_radar->sensor_id;
            contact.previous_estimated_x_nm = primary_x;
            contact.previous_estimated_y_nm = primary_y;
            contact.previous_radar_update_sec = sim_time;
            contact.radar_valid_until_sec = reporting_radar->next_scan_sec;
            const double fused_sigma = std::sqrt(1.0 / total_weight);
            correct_position(contact, estimate_x, estimate_y, fused_sigma, sim_time, true);
            contact.kind = ContactKind::ActiveRadar;

            // Track age and radar motion are not domain, missile, or affiliation
            // evidence. In particular, do not read target.is_missile,
            // target.target_id or authoritative Entity.side to turn an
            // unknown detection into SKUNK/MISSILE/HOSTILE. Preserve any
            // side-owned classification/operator assessment already made.
            // Issue #7 will supply eligible radar-role/geometry evidence;
            // Issue #8 will supply emitter recognition. Until then a
            // radar-only detection remains CONTACT-nnn [UNKNOWN]. The
            // simulation announces CLASSIFIED when it attaches Block 3B
            // knowledge, which happens after this function.
            if (prior_affiliation != contact.affiliation) {
                const std::string designation =
                    contact_designators.format(contact.contact_type, contact.track_number);
                char client_msg[256]{}, server_msg[384]{};
                std::snprintf(client_msg, sizeof(client_msg),
                              "AFFILIATION [%s]: %s assessed HOSTILE",
                              side_label, designation.c_str());
                std::snprintf(server_msg, sizeof(server_msg),
                              "AFFILIATION [%s]: %s assessed HOSTILE [ENTITY #%u TRUE: %s]",
                              side_label, designation.c_str(), target.id, target.name);
                log_side_sensor_event(viewer_side, client_msg, server_msg);
            }

            // The first radar plot from each sensor is bearing-only. Any
            // contributing radar that has a second continuous observation
            // supports a positional solution immediately. Do not let the
            // selected primary radar suppress continuity from another sensor.
            // A gap beyond the continuity window starts that sensor's track
            // over at bearing-only quality.
            contact.radar_only_quality =
                any_continuous_radar_track
                    ? FireControlQuality::Positional
                    : FireControlQuality::BearingOnly;
            contact.fcs_quality = contact.radar_only_quality;
            if (esm_count >= 2)
                contact.fcs_quality = std::max(contact.fcs_quality, FireControlQuality::Positional);
        } else {
            if (preserve_better_fix) {
                // Keep the persisted estimate/uncertainty/FCS quality.
                // Record the fresh LOB as supporting sensor information
                // without resetting last_update_sec for the positional
                // solution; its age must continue to increase.
                contact.last_update_sec = prior_solution_update_sec;
                contact.last_age_update_sec = prior_age_update_sec;
                if (esm_count == 2)
                    contact.fcs_quality = std::max(contact.radar_only_quality, FireControlQuality::Positional);
            } else if (esm_count == 2) {
                // Held geometry is not a new measurement. Apply it once if it
                // is taking over from another solution, then let it age.
                const bool takeover = contact.kind != ContactKind::PassiveFix;
                if (!hold_prior_fix && !fresh_esm_fix && !takeover) {
                    contact.last_update_sec = prior_solution_update_sec;
                    contact.last_age_update_sec = prior_age_update_sec;
                } else if (!hold_prior_fix) {
                    // ESM triangulation enters the same final side-level
                    // correction stage as radar and sonar positional fixes.
                    correct_position(contact, fix.x, fix.y,
                        std::max(fix.major, fix.minor), sim_time);
                }
                contact.kind=ContactKind::PassiveFix;
                contact.fcs_quality=FireControlQuality::Positional;
            } else if (fresh_sonar_fix) {
                correct_position(contact, sonar_fix.x_nm, sonar_fix.y_nm,
                    std::max(sonar_fix.uncertainty_major_nm,
                             sonar_fix.uncertainty_minor_nm), sim_time);
                contact.motion_known = false;
                contact.kind = ContactKind::SonarFix;
                contact.fcs_quality = FireControlQuality::Positional;
            } else if (active_echo) {
                const double angle = active_echo->measured_bearing_deg * 3.14159265358979323846 / 180.0;
                const double echo_x = active_echo->observer_x_nm + active_echo->measured_range_nm * std::sin(angle);
                const double echo_y = active_echo->observer_y_nm + active_echo->measured_range_nm * std::cos(angle);
                const double sigma = std::sqrt(std::max(1.0e-6, active_echo_variance));
                correct_position(contact, echo_x, echo_y, sigma, sim_time);
                contact.motion_known = false;
                contact.kind = ContactKind::ActiveSonarEcho;
                contact.fcs_quality = FireControlQuality::Positional;
            } else if (esm_count == 1) {
                select_bearing_only(contact);
            } else if (!successful_sonar_observations.empty()) {
                const auto& sonar_observation = successful_sonar_observations.front();
                contact.bearing_deg = sonar_observation.measured_bearing_deg;
                contact.bearing_origin_x_nm = sonar_observation.observer_x_nm;
                contact.bearing_origin_y_nm = sonar_observation.observer_y_nm;
                select_sonar_bearing_only(contact);
            } else {
                select_bearing_only(contact);
            }
        }

        if (!existed) {
            const std::string nato = contact_designators.format(contact.contact_type, contact.track_number);
            const std::string client_target = contact.platform_identified
                ? std::string(target.name) : nato;
            char client_msg[384]{}, server_msg[512]{};

            if (contact.kind == ContactKind::ActiveRadar && radar_reporter && reporting_radar) {
                const char* esm_suffix = esm_count == 2
                    ? " + PASSIVE ESM FIX (2 current LOBs)"
                    : esm_count == 1 ? " + PASSIVE ESM (1 LOB)" : "";
                std::snprintf(client_msg, sizeof(client_msg),
                    "%s / %s: ACQUIRED %s via ACTIVE RADAR%s (Est Dist: %.2f nm)",
                    radar_reporter->name, reporting_radar->name,
                    client_target.c_str(), esm_suffix, measured_radar_range);
                std::snprintf(server_msg, sizeof(server_msg),
                    "%s / %s [SENSOR ID %d]: ACQUIRED #%u %s [TRUE: %s] via ACTIVE RADAR (TRUE Dist: %.2f nm)",
                    radar_reporter->name, reporting_radar->name, reporting_radar->sensor_id,
                    target.id, nato.c_str(), target.name, radar_range);
            } else if (contact.kind == ContactKind::SonarFix && sonar_fix.valid) {
                std::snprintf(client_msg, sizeof(client_msg),
                    "PASSIVE SONAR [%s]: ACQUIRED POSITIONAL FIX (2 observing platforms)", side_label);
                std::snprintf(server_msg, sizeof(server_msg),
                    "PASSIVE SONAR [%s]: POSITIONAL FIX observers #%u and #%u [ENTITY #%u TRUE: %s]",
                    side_label, sonar_fix.first.observer_id, sonar_fix.second.observer_id,
                    target.id, target.name);
            } else if (contact.kind == ContactKind::SonarBearing &&
                       !successful_sonar_observations.empty()) {
                const auto& observation = successful_sonar_observations.front();
                const Entity* sonar_observer = nullptr;
                const char* sonar_name = "Sonar";
                for (const auto& entity : entities) {
                    if (entity.id != observation.observer_id) continue;
                    sonar_observer = &entity;
                    for (const auto& fitted : entity.sonars)
                        if (fitted.sensor_id == observation.sensor_id) sonar_name = fitted.name;
                    break;
                }
                const char* platform_name = sonar_observer ? sonar_observer->name : "UNKNOWN PLATFORM";
                std::snprintf(client_msg, sizeof(client_msg),
                    "%s / %s: ACQUIRED %s via PASSIVE SONAR (LOB %.1f deg)",
                    platform_name, sonar_name, client_target.c_str(),
                    observation.measured_bearing_deg);
                std::snprintf(server_msg, sizeof(server_msg),
                    "%s / %s: ACQUIRED #%u %s [TRUE: %s] via PASSIVE SONAR (LOB %.1f deg)",
                    platform_name, sonar_name, target.id, nato.c_str(), target.name,
                    observation.measured_bearing_deg);
            } else {
                const Entity* esm1 = nullptr;
                const Entity* esm2 = nullptr;
                for (const auto& entity : entities) {
                    if (entity.id == esm_sensor1_id) esm1 = &entity;
                    if (entity.id == esm_sensor2_id) esm2 = &entity;
                }
                const char* p1 = esm1 ? esm1->name : "UNKNOWN PLATFORM";
                auto receiver_name = [](const Entity* platform, int receiver_id) -> const char* {
                    if (platform && receiver_id != 0) {
                        for (const auto& receiver : platform->esm_receivers)
                            if (receiver.sensor_id == receiver_id) return receiver.name;
                    }
                    return platform && platform->esm_sensor_name[0]
                        ? platform->esm_sensor_name : "ESM";
                };
                const char* s1 = receiver_name(esm1, contact.esm_receiver1_id);
                if (contact.kind == ContactKind::PassiveFix && esm2) {
                    const char* p2 = esm2->name;
                    const char* s2 = receiver_name(esm2, contact.esm_receiver2_id);
                    std::snprintf(client_msg, sizeof(client_msg),
                        "%s / %s + %s / %s: ACQUIRED %s via PASSIVE ESM FIX (2 LOBs)",
                        p1, s1, p2, s2, client_target.c_str());
                    std::snprintf(server_msg, sizeof(server_msg),
                        "%s / %s + %s / %s: ACQUIRED #%u %s [TRUE: %s] via PASSIVE ESM FIX (2 LOBs)",
                        p1, s1, p2, s2, target.id, nato.c_str(), target.name);
                } else {
                    std::snprintf(client_msg, sizeof(client_msg),
                        "%s / %s: ACQUIRED %s via PASSIVE ESM (LOB %.1f deg)",
                        p1, s1, client_target.c_str(), br1);
                    std::snprintf(server_msg, sizeof(server_msg),
                        "%s / %s: ACQUIRED #%u %s [TRUE: %s] via PASSIVE ESM (LOB %.1f deg)",
                        p1, s1, target.id, nato.c_str(), target.name, br1);
                }
            }
            log_side_sensor_event(viewer_side, client_msg, server_msg);
        }
    }
}

} // namespace game_track_management
