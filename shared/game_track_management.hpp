#pragma once

#include "geo.hpp"
#include "game_hailing.hpp"
#include "contact_aging.hpp"
#include "game_uncertainty.hpp"
#include <functional>
#include "game_auto_classification.hpp"
#include "game_side_knowledge.hpp"
#include "contact_designator.hpp"
#include <cstdio>
#include <limits>
#include <optional>

// Shared tactical contact state. Keep existing public type/enum names and
// protocol values for the simulation, presentation and regression consumers.
enum class ContactKind : uint8_t { None = 0, EsmLob = 1, PassiveFix = 2, ActiveRadar = 3, SonarBearing = 4, SonarFix = 5, ActiveSonarEcho = 6, VisualSighting = 7 };

// Solutions that hold a position, as opposed to a line of bearing.
inline bool is_positional(ContactKind kind) {
    return kind == ContactKind::PassiveFix || kind == ContactKind::ActiveRadar ||
        kind == ContactKind::SonarFix || kind == ContactKind::ActiveSonarEcho ||
        kind == ContactKind::VisualSighting;
}
// A line of bearing from any sensor other than ESM. Its geometry is stored
// apart from the ESM bearings, which carry their own receiver provenance.
inline bool is_non_esm_bearing(ContactKind kind) {
    return kind == ContactKind::SonarBearing;
}

// Continuity of one physical radar on this contact. Position and motion are
// estimated once, for the whole side, by the track filter below.
struct RadarSensorTrack {
    uint32_t observer_id = 0;
    int sensor_id = 0;
    double last_update_sec = -1.0;
    double track_started_sec = -1.0;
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
    // Latest height measured by a 3D radar; never taken from the target itself.
    double height_m = 0.0;
    double height_time_sec = -1.0;
    std::vector<RadarSensorTrack> radar_sensor_tracks;
    // Per-receiver/per-array filtered polar measurements. These are side-local
    // histories; a sensor never borrows another sensor's smoothing state.
    std::vector<SensorPolarTrack> polar_sensor_tracks;
    std::vector<SonarObservation> sonar_observations;
    std::vector<SonarObservation> active_sonar_observations;
    // Side track filter: position, velocity (nm/s) and their covariance. The covariance of
    // the position is the ellipse below (GR-083). velocity_var is the largest variance of
    // the velocity; negative means that no positional measurement has started the filter.
    double velocity_x = 0.0;
    double velocity_y = 0.0;
    double velocity_var = -1.0;
    game_uncertainty::Matrix velocity_cov, position_velocity_cov; // Valid while filtered_velocity_var is velocity_var.
    double filtered_velocity_var = -2.0;
    // GR-083: what the filter itself knows, and what comes on top until the target has been tracked
    // long enough. The ellipse below is both together.
    game_uncertainty::Matrix position_cov;
    game_uncertainty::Ellipse published{-1.0, -1.0, 0.0}, unsettled;
    double sure_position_sec = -1.0e9; // GR-083: when its position was last good enough to aim by, other than by bearings crossed by voice.
    double unsettled_share = 0.0, settle_sec = 0.0; // The share falls from 1 to 0 in settle_sec, and rises again without news.
    double last_position_sec = -1.0;
    bool missile_motion = false; // The filter expects a missile's speed, not a ship's.
    // Error that repeated passive fixes of a missile have in common. It is part
    // of the uncertainty, but says nothing about how the missile moves.
    double passive_bias_nm = 0.0;
    // Precision and time of the measurement that set `kind`.
    double solution_sigma_nm = 0.0;
    double solution_measured_sec = -1.0;
    // Published only once the filter has resolved the velocity.
    double estimated_heading_deg = 0.0;
    double estimated_speed_kts = 0.0;
    bool motion_known = false;
    ContactKind kind = ContactKind::None;
    FireControlQuality fcs_quality = FireControlQuality::None;
    // Keep radar-only quality separate from temporary supporting ESM evidence.
    FireControlQuality radar_only_quality = FireControlQuality::None;
    double estimated_lon = 0.0;
    double estimated_lat = 0.0;
    double uncertainty_major_nm = 0.0;
    double uncertainty_minor_nm = 0.0;
    double uncertainty_axis_deg = 0.0; // Of the major axis, a true bearing.
    double bearing_deg = 0.0;
    double bearing_origin_lon = 0.0;
    double bearing_origin_lat = 0.0;
    double bearing2_deg = 0.0;
    double bearing2_origin_lon = 0.0;
    double bearing2_origin_lat = 0.0;
    // Latest line of bearing from a sensor other than ESM.
    double lob_bearing_deg = 0.0;
    double lob_origin_lon = 0.0;
    double lob_origin_lat = 0.0;
    uint8_t esm_bearing_count = 0; // Retained bearings for display
    uint8_t esm_live_bearing_count = 0; // Current eligible LOBs
    double esm_lob_max_range_nm = 0.0;
    uint32_t esm_sensor1_id = 0; // Observer platform IDs.
    uint32_t esm_sensor2_id = 0;
    double esm_bearing_error_deg = 0.0, esm_bearing2_error_deg = 0.0; // Half-widths.
    std::array<char, 48> emitter{}; // Radar or sonar last named by an intercept.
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
    bool ended = false; // GR-079: this side knows that it is destroyed.
    double look_interval_sec = 0.0; // GR-078: until the sensor that made it looks again.
    // GR-014 Block 3C: maintained tactical track state. Sensor measurements
    // correct this state; Block 5 publishes it read-only.
    double track_state_sec = -1.0;
    game_auto_classification::Memory automatic; // GR-028
    game_hailing::Claim claim, signal; // GR-102 and GR-103: who it says it is, by voice and by transponder.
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

// Side track filter: a constant-velocity Kalman filter shared by every
// positional sensor family. It estimates motion from successive positions, so
// slow, noisy or passive sources neither trail a moving target nor claim more
// accuracy than they have. Provisional game values, not equipment data.
inline constexpr double KTS_TO_NM_PER_SEC = 1.0 / 3600.0;
inline constexpr double UNKNOWN_SPEED_SIGMA_KTS = 20.0; // Per axis, before motion is measured.
inline constexpr double UNKNOWN_MISSILE_SPEED_SIGMA_KTS = 600.0; // The same for a contact known to be a missile.
inline constexpr double MANOEUVRE_NOISE = 3.0e-8;       // nm^2/s^3; about 5 kt drift a minute.
inline constexpr double MAX_COAST_SEC = 60.0;           // A better family that has been silent so long gives way to another.
inline constexpr double MOTION_KNOWN_SIGMA_KTS = 10.0;  // Or a quarter of the estimated speed.
inline constexpr double ESM_BIAS_CORRELATION_SEC = 600.0; // A third of the bearing error drift period.
inline constexpr double PASSIVE_SCATTER = 0.25;         // Share of a passive fix's error that is new each time.
inline constexpr double SURE_FOR_SEC = 60.0;
inline constexpr double SURPRISE = 16.0; // Squared standard deviations: noise alone goes beyond once in 3000 looks.
inline constexpr double MIN_POSITION_SIGMA_NM = 0.05;
inline constexpr double MAX_POSITION_SIGMA_NM = 50.0;

using game_uncertainty::Ellipse;
using game_uncertainty::Matrix;

// The filter's own. Where somebody else has set the ellipse, that counts.
inline Matrix position_covariance(const SideContact& c) {
    const bool ours = c.published.major_nm == c.uncertainty_major_nm && c.published.minor_nm == c.uncertainty_minor_nm;
    return ours ? c.position_cov : game_uncertainty::covariance({c.uncertainty_major_nm, c.uncertainty_minor_nm, c.uncertainty_axis_deg});
}
inline double bounded_sigma(double nm) { return std::clamp(std::isfinite(nm) ? nm : MAX_POSITION_SIGMA_NM, MIN_POSITION_SIGMA_NM, MAX_POSITION_SIGMA_NM); }
inline void set_position_covariance(SideContact& contact, const Matrix& m) {
    // The lower bound is only for show: in the filter it would add an error with every look.
    const Ellipse own = game_uncertainty::ellipse(m);
    const auto kept = [](double nm) { return std::clamp(nm, 1.0e-3, MAX_POSITION_SIGMA_NM); };
    contact.position_cov = game_uncertainty::covariance({kept(own.major_nm), kept(own.minor_nm), own.axis_deg});
    const Ellipse e = game_uncertainty::ellipse(contact.position_cov + game_uncertainty::covariance(contact.unsettled.times(contact.unsettled_share)));
    contact.published = {bounded_sigma(e.major_nm), bounded_sigma(e.minor_nm), e.axis_deg};
    contact.uncertainty_major_nm = contact.published.major_nm;
    contact.uncertainty_minor_nm = contact.published.minor_nm;
    contact.uncertainty_axis_deg = contact.published.axis_deg;
}

// GR-083: how long a target has to be tracked, and how far off its first plots may be.
struct Settling { double seconds = 0.0; Ellipse start; };
inline void settle(SideContact& contact, const Settling& by, bool held, double elapsed_sec) {
    if (!held) contact.unsettled_share = 1.0;
    else if (by.seconds > 0.0) contact.unsettled_share = std::max(0.0, contact.unsettled_share - std::max(0.0, elapsed_sec) / by.seconds);
    if (by.seconds <= 0.0) contact.unsettled_share = 0.0; // Near enough to be good at once.
    contact.settle_sec = by.seconds;
    contact.unsettled = by.start;
}
inline void set_velocity_covariance(SideContact& contact, const Matrix& m) {
    const Ellipse e = game_uncertainty::ellipse(m);
    contact.velocity_cov = m;
    contact.velocity_var = contact.filtered_velocity_var = e.major_nm * e.major_nm;
}
// Somebody else set the variance: it is the same in every direction.
inline void adopt_velocity(SideContact& contact) {
    if (contact.filtered_velocity_var == contact.velocity_var) return;
    set_velocity_covariance(contact, Matrix::circle(contact.velocity_var));
    contact.position_velocity_cov = {};
}

inline double unknown_velocity_var(bool missile) {
    const double sigma = (missile ? UNKNOWN_MISSILE_SPEED_SIGMA_KTS : UNKNOWN_SPEED_SIGMA_KTS) * KTS_TO_NM_PER_SEC;
    return sigma * sigma;
}

// Forget motion but keep the position: the target may now be doing anything
// up to its last measured speed.
inline void forget_motion(SideContact& contact) {
    set_velocity_covariance(contact, Matrix::circle(std::max(unknown_velocity_var(contact.missile_motion),
        contact.velocity_x * contact.velocity_x + contact.velocity_y * contact.velocity_y)));
    contact.velocity_x = contact.velocity_y = 0.0;
    contact.position_velocity_cov = {};
    contact.motion_known = false;
}

// The side has just learned what the contact is. Until its motion is measured,
// a missile may be far faster than the filter assumed.
inline void expect_motion(SideContact& contact, bool missile) {
    const bool learned = missile && !contact.missile_motion;
    contact.missile_motion = missile;
    if (learned && !contact.motion_known && contact.velocity_var >= 0.0) forget_motion(contact);
}

inline void correct_position(SideContact& contact, double measured_x,
        double measured_y, const Ellipse& measurement, double sim_time) {
    const Matrix measured = game_uncertainty::covariance({bounded_sigma(measurement.major_nm), bounded_sigma(measurement.minor_nm), measurement.axis_deg});
    const double elapsed = sim_time - contact.last_position_sec;
    // Bearing-only plot anchors are not positions and must never pull a fix.
    const bool initialize = contact.track_state_sec < 0.0 || !is_positional(contact.kind);
    contact.track_state_sec = sim_time;
    contact.last_position_sec = sim_time;
    if (initialize) {
        contact.estimated_lon = measured_x;
        contact.estimated_lat = measured_y;
        contact.velocity_x = contact.velocity_y = 0.0;
        forget_motion(contact);
        set_position_covariance(contact, measured);
        return;
    }
    if (contact.velocity_var < 0.0) contact.velocity_var = unknown_velocity_var(contact.missile_motion);
    adopt_velocity(contact);
    Matrix position = position_covariance(contact);
    const auto [dx, dy] = geo::offset(geo::estimated(contact), geo::Place{measured_x, measured_y});
    const Matrix expected = (position + measured).inverse();
    if (dx * (expected.xx * dx + expected.xy * dy) + dy * (expected.yx * dx + expected.yy * dy) > SURPRISE) {
        // A fast target or a manoeuvre: the prediction was overconfident, so
        // let this measurement set both the position and the velocity.
        const double span = std::max(3.0, elapsed), away = dx * dx + dy * dy;
        position = Matrix::circle(away);
        contact.position_velocity_cov = Matrix::circle(away / span);
        set_velocity_covariance(contact, Matrix::circle(std::max(contact.velocity_var, 1.5 * away / (span * span))));
    }
    const Matrix weight = (position + measured).inverse(), cov = contact.position_velocity_cov;
    const Matrix position_gain = position * weight, velocity_gain = cov.transposed() * weight;
    geo::put_estimated(contact, geo::moved(geo::estimated(contact), {position_gain.xx * dx + position_gain.xy * dy, position_gain.yx * dx + position_gain.yy * dy}));
    contact.velocity_x += velocity_gain.xx * dx + velocity_gain.xy * dy;
    contact.velocity_y += velocity_gain.yx * dx + velocity_gain.yy * dy;
    contact.position_velocity_cov = cov - position_gain * cov;
    set_velocity_covariance(contact, contact.velocity_cov - velocity_gain * cov);
    set_position_covariance(contact, position - position_gain * position);

    const double speed = std::hypot(contact.velocity_x, contact.velocity_y) / KTS_TO_NM_PER_SEC;
    const double speed_sigma = std::sqrt(std::max(0.0, contact.velocity_var)) / KTS_TO_NM_PER_SEC;
    if (speed_sigma <= std::max(MOTION_KNOWN_SIGMA_KTS, 0.25 * speed)) contact.motion_known = true;
    contact.estimated_speed_kts = speed;
    if (speed > 1.0e-6)
        contact.estimated_heading_deg = std::fmod(std::atan2(contact.velocity_x,
            contact.velocity_y) / game_esm::rad + 360.0, 360.0);
}

// Correct the track and decide which sensor family describes it. Every
// measurement improves the position, but a less precise family only takes over
// the description once the better one has been silent for MAX_COAST_SEC, so a
// ping every 15 s among passive fixes does not make the display alternate.
inline void apply_measurement(SideContact& contact, ContactKind kind, double lon, double lat,
        const Ellipse& measured, double sim_time, const Settling& settling = {}) {
    const double sigma_nm = measured.major_nm;
    const bool keep_kind = is_positional(contact.kind) && contact.kind != kind &&
        contact.kind != ContactKind::ActiveRadar && kind != ContactKind::ActiveRadar &&
        contact.solution_measured_sec >= 0.0 && sigma_nm > contact.solution_sigma_nm &&
        sim_time - contact.solution_measured_sec <= MAX_COAST_SEC;
    if (!keep_kind) settle(contact, contact.missile_motion ? Settling{} : settling, is_positional(contact.kind) && contact.last_position_sec >= 0.0,
        sim_time - contact.last_position_sec);
    if (kind == ContactKind::PassiveFix && contact.missile_motion && !keep_kind) {
        // A missile outruns the slow direction-finding bias, so its fixes are not
        // discounted: that would leave the plot behind. What they have in common
        // is kept in the uncertainty, and only their scatter enters the filter.
        const double scatter = sigma_nm * PASSIVE_SCATTER;
        if (is_positional(contact.kind))
            set_position_covariance(contact, position_covariance(contact) - Matrix::circle(contact.passive_bias_nm * contact.passive_bias_nm));
        correct_position(contact, lon, lat, scatter, sim_time);
        set_position_covariance(contact, position_covariance(contact) + Matrix::circle(sigma_nm * sigma_nm));
        contact.passive_bias_nm = sigma_nm;
    } else {
        // Direction-finding error is a slow bias (GR-020): looks taken close
        // together repeat the same error, so they add little accuracy.
        const double elapsed = std::max(0.1, sim_time - contact.last_position_sec);
        const double alike = kind == ContactKind::PassiveFix ? ESM_BIAS_CORRELATION_SEC : 0.0;
        const double repeated = is_positional(contact.kind) &&
            contact.last_position_sec >= 0.0 ? std::sqrt(std::max(1.0, alike / elapsed)) : 1.0;
        correct_position(contact, lon, lat, measured.times(repeated), sim_time);
        contact.passive_bias_nm = 0.0;
    }
    if (keep_kind) return;
    contact.kind = kind;
    contact.solution_sigma_nm = sigma_nm;
    contact.solution_measured_sec = sim_time;
}

inline void select_non_esm_bearing(SideContact& c, ContactKind kind,
        double bearing_deg, double origin_lon, double origin_lat) {
    c.kind = kind;
    c.lob_bearing_deg = bearing_deg;
    c.lob_origin_lon = origin_lon;
    c.lob_origin_lat = origin_lat;
    c.motion_known = false;
    c.fcs_quality = FireControlQuality::BearingOnly;
    c.last_update_sec = c.last_evidence_sec;
    // A plot anchor along one LOB is a display aid only, not a range estimate.
    constexpr double LOB_PLOT_ANCHOR_NM = 10.0;
    geo::put_estimated(c, geo::ahead(geo::Place{origin_lon, origin_lat}, bearing_deg, LOB_PLOT_ANCHOR_NM));
    c.uncertainty_major_nm = c.uncertainty_minor_nm = 0.0;
}

inline void select_bearing_only(SideContact& c) {
    c.kind = ContactKind::EsmLob;
    c.motion_known = false;
    c.fcs_quality = FireControlQuality::BearingOnly;
    c.last_update_sec = c.last_esm_observation_sec;
    const double anchor = std::min(30.0, c.esm_lob_max_range_nm);
    geo::put_estimated(c, geo::ahead(geo::bearing_origin(c), c.bearing_deg, anchor));
    c.uncertainty_major_nm = c.uncertainty_minor_nm = 0;
}

// Advance positional tracks to the current tick before new measurements correct
// them, growing uncertainty by the uncertainty in their motion. A track without
// a positional measurement for its coasting time (GR-078) stops moving but keeps growing.
inline void predict(std::map<uint32_t, SideContact>& contacts, double sim_time) {
    for (auto& [target_id, contact] : contacts) {
        (void)target_id;
        const double dt = contact.track_state_sec < 0.0 ? 0.0 : sim_time - contact.track_state_sec;
        if (contact.track_state_sec >= 0.0 && dt <= 0.0) continue;
        const double previous_age = contact.track_state_sec - contact.last_position_sec;
        contact.track_state_sec = sim_time;
        if (dt == 0.0 || !is_positional(contact.kind) || contact.last_position_sec < 0.0) continue;
        if (contact.velocity_var < 0.0) contact.velocity_var = unknown_velocity_var(contact.missile_motion);
        adopt_velocity(contact);
        const double coast_sec = contact_aging::times(contact_aging::kind_of(contact)).coast_sec;
        if (previous_age <= coast_sec && sim_time - contact.last_position_sec > coast_sec)
            forget_motion(contact);
        if (contact.settle_sec > 0.0 && sim_time - contact.last_position_sec > coast_sec) // What was gained is lost again.
            contact.unsettled_share = std::min(1.0, contact.unsettled_share + dt / contact.settle_sec);
        geo::put_estimated(contact, geo::moved(geo::estimated(contact), {contact.velocity_x * dt, contact.velocity_y * dt}));
        const Matrix& cov = contact.position_velocity_cov;
        set_position_covariance(contact, position_covariance(contact) + (cov + cov.transposed()) * dt +
            contact.velocity_cov * (dt * dt) + Matrix::circle(MANOEUVRE_NOISE * dt * dt * dt / 3.0));
        contact.position_velocity_cov = cov + contact.velocity_cov * dt + Matrix::circle(MANOEUVRE_NOISE * dt * dt / 2.0);
        set_velocity_covariance(contact, contact.velocity_cov + Matrix::circle(MANOEUVRE_NOISE * dt));
    }
}

template<class Entity, class Log>
void update_esm_state(Side viewer_side, const char* side_label, SideContact& contact,
                      const Entity& target, uint8_t current_count,
                      const ContactDesignationCatalog& contact_designators, Log& log_side_sensor_event) {
    const uint8_t previous_count = contact.esm_live_bearing_count;
    contact.observed_radar_active = current_count != 0 && std::string_view(contact.emitter.data()) != "Radio"; // GR-124.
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
                c.bearing_deg = c.bearing_origin_lon = c.bearing_origin_lat = 0;
                c.bearing2_deg = c.bearing2_origin_lon = c.bearing2_origin_lat = 0;
                c.esm_lob_max_range_nm = 0;
                c.emitter = {};
            }
            // A bearing that is still heard replaces a position too old to be true.
            // Missiles and aircraft outrun theirs soon (GR-078), be it one bearing that is
            // still heard or two that no longer give a position.
            const bool outrun = c.esm_live_bearing_count >= 1 && is_positional(c.kind) && contact_aging::outrun(c, sim_time);
            if ((outrun || (age > contact_drop_sec && c.esm_bearing_count == 1)) && c.kind != ContactKind::EsmLob)
                select_bearing_only(c);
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
             Log&& log_side_sensor_event, Allocate&& allocate_public_handle,
             // How a position measured by this kind of sensor at this range settles (GR-083).
             const std::function<Settling(ContactKind, double range_nm, double axis_deg, uint32_t observer, uint32_t second)>& settles = {},
             // Whether two units exchange their bearings fast enough to aim by where they cross (GR-083).
             const std::function<bool(uint32_t observer, uint32_t second)>& linked = {}) {
    const auto settling = [&](ContactKind kind, double range_nm, double axis_deg, uint32_t a, uint32_t b) { return settles ? settles(kind, range_nm, axis_deg, a, b) : Settling{}; };
    using Entity = typename Platforms::value_type;
    // Bearings told by voice show where to look, not where to shoot. What was sure stays so for a minute.
    // As its side calls it: "SKUNK-001", and "Petrov (SKUNK-001)" once it is identified.
    const auto named = [&](const SideContact& contact, const auto& target) {
        const std::string number = contact_designators.format(contact.contact_type, contact.track_number);
        return contact.platform_identified ? std::string(target.name) + " (" + number + ")" : number;
    };
    const auto crossed = [&](SideContact& contact, uint32_t a, uint32_t b) {
        if (!linked || linked(a, b)) contact.sure_position_sec = sim_time;
        return sim_time - contact.sure_position_sec <= SURE_FOR_SEC ? FireControlQuality::Positional : FireControlQuality::BearingOnly;
    };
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
            successful_active_sonar_observations.empty() && fresh.visual.empty()) {
            if (prior != contacts.end() &&
                prior->second.esm_live_bearing_count != 0)
                update_esm_state(viewer_side, side_label, prior->second, target, 0,
                    contact_designators, log_side_sensor_event);
            continue;
        }

        const bool existed = prior != contacts.end();
        SideContact& contact = existed ? prior->second : contacts[target.id];
        const ContactKind old_kind = contact.kind;
        expect_motion(contact, contact.automatic.missile || std::any_of(fresh.esm.begin(), fresh.esm.end(),
            [](const game_esm::Bearing& bearing) { return bearing.missile_seeker; }));

        // Smooth each ESM receiver's bearing for display and fix stability. The
        // track filter uses the unsmoothed geometry: smoothing both would lag.
        const auto esm_position = fix;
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
        const double bx1 = hold_prior_fix ? prior->second.bearing_origin_lon : fix.first.x;
        const double by1 = hold_prior_fix ? prior->second.bearing_origin_lat : fix.first.y;
        const double br1 = hold_prior_fix ? prior->second.bearing_deg : fix.first.degrees;
        const double bx2 = hold_prior_fix ? prior->second.bearing2_origin_lon : fix.second.x;
        const double by2 = hold_prior_fix ? prior->second.bearing2_origin_lat : fix.second.y;
        const double br2 = hold_prior_fix ? prior->second.bearing2_deg : fix.second.degrees;
        const double max_esm = hold_prior_fix ? prior->second.esm_lob_max_range_nm
            : std::max(fix.first.nominal, fix.second.nominal);
        const auto esm_sensor1_id = hold_prior_fix ? prior->second.esm_sensor1_id : fix.first.observer;
        const auto esm_sensor2_id = hold_prior_fix ? prior->second.esm_sensor2_id : fix.second.observer;
        const double prior_solution_update_sec = contact.last_update_sec;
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
        if (hold_prior_fix && !radar_detected) {
            // Fresh bearings are evidence, but the held position is not
            // a new solution. Preserve its observation/aging clocks.
            // A fresh radar detection is a new solution and must refresh them.
            contact.last_update_sec = prior_solution_update_sec;
        }

        // ESM observations are retained even when radar also has the
        // target. Radar improves the positional/FCS solution, but it
        // must not erase the independently observed ESM LOB geometry.
        if (esm_count > 0) {
            contact.bearing_deg=br1; contact.bearing_origin_lon=bx1;
            contact.bearing_origin_lat=by1; contact.esm_bearing_count=esm_count;
            contact.esm_lob_max_range_nm=max_esm;
            if (!hold_prior_fix) {
                contact.esm_bearing_error_deg = fix.first.error;
                contact.esm_bearing2_error_deg = esm_count >= 2 ? fix.second.error : 0.0;
            }
            contact.esm_sensor1_id=esm_sensor1_id;
            contact.esm_sensor2_id=esm_sensor2_id;
            contact.esm_receiver1_id=hold_prior_fix ? prior->second.esm_receiver1_id : fix.first.receiver_sensor_id;
            contact.esm_receiver2_id=hold_prior_fix ? prior->second.esm_receiver2_id : fix.second.receiver_sensor_id;
            contact.observed_radar_active = !fix.first.radio || (esm_count >= 2 && !fix.second.radio); // GR-124.
            for (const auto* source : {&fix.first, &fix.second})
                if (source->emitter[0] && (!source->radio || !contact.emitter[0])) { contact.emitter = source->emitter; break; }
            if (esm_count >= 2) {
                contact.bearing2_deg=br2; contact.bearing2_origin_lon=bx2;
                contact.bearing2_origin_lat=by2;
            } else {
                // The previous second bearing belongs to an older
                // observation set; never publish it as part of this one.
                contact.bearing2_deg = 0.0;
                contact.bearing2_origin_lon = 0.0;
                contact.bearing2_origin_lat = 0.0;
                contact.esm_sensor2_id = 0;
            }
        }

        // Retain the latest independent observation from every sonar.
        // A sonar LOB is not an ESM LOB and is never written into ESM custody.
        for (const auto& observation : successful_sonar_observations) {
            const std::string designation = named(contact, target);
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
            const std::string designation = named(contact, target);
            char client_msg[256]{}, server_msg[384]{};
            std::snprintf(client_msg, sizeof(client_msg), observation.magnetic ? "MAGNETIC CONTACT [%s]: %s" : "ACTIVE SONAR ECHO [%s]: %s — sensor %d",
                side_label, designation.c_str(), observation.sensor_id);
            std::snprintf(server_msg, sizeof(server_msg),
                observation.magnetic ? "MAGNETIC CONTACT [%s]: %s — observer #%u sensor %d [ENTITY #%u TRUE: %s]" :
                    "ACTIVE SONAR ECHO [%s]: %s — observer #%u sensor %d [ENTITY #%u TRUE: %s]",
                side_label, designation.c_str(), observation.observer_id,
                observation.sensor_id, target.id, target.name);
            log_side_sensor_event(viewer_side, client_msg, server_msg);
        }
        contact.sonar_observations = prepared.sonar.passive;
        contact.active_sonar_observations = prepared.sonar.active;
        const auto& sonar_fix = prepared.sonar.fix;
        const SonarObservation* active_echo = prepared.sonar.echo;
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
        const bool fresh_esm_fix = !hold_prior_fix && esm_count == 2 && esm_position.count == 2 &&
            (esm_measured_now(esm_position.first) || esm_measured_now(esm_position.second));
        // Several families can measure a position in one tick. Use the most
        // precise; held geometry never competes with a fresh measurement.
        struct PositionMeasurement { double lon, lat; Ellipse error; ContactKind kind; Settling settling{}; };
        std::optional<PositionMeasurement> best_measurement;
        const auto offer = [&](const PositionMeasurement& candidate) {
            if (!best_measurement || candidate.error.major_nm < best_measurement->error.major_nm)
                best_measurement = candidate;
        };
        if (fresh_esm_fix)
            offer({esm_position.x, esm_position.y,
                Ellipse{esm_position.major, esm_position.minor, game_uncertainty::between(esm_position.first.degrees, esm_position.second.degrees)}, ContactKind::PassiveFix,
                settling(ContactKind::PassiveFix, std::max(geo::distance(esm_position.first, esm_position),
                    geo::distance(esm_position.second, esm_position)),
                    game_uncertainty::between(esm_position.first.degrees, esm_position.second.degrees), esm_position.first.observer, esm_position.second.observer)});
        if (fresh_sonar_fix) {
            // Intercept bearings carry a slow bias like ESM bearings do, so
            // repeated fixes from them add little accuracy.
            const bool biased = sonar_fix.first.kind == SonarObservationKind::AcousticIntercept ||
                sonar_fix.second.kind == SonarObservationKind::AcousticIntercept;
            const double repeated = biased && existed && is_positional(contact.kind) && contact.last_position_sec >= 0.0
                ? std::sqrt(std::max(1.0, ESM_BIAS_CORRELATION_SEC / std::max(0.1, sim_time - contact.last_position_sec))) : 1.0;
            offer({sonar_fix.lon, sonar_fix.lat, Ellipse{sonar_fix.uncertainty_major_nm, sonar_fix.uncertainty_minor_nm,
                game_uncertainty::between(sonar_fix.first.measured_bearing_deg, sonar_fix.second.measured_bearing_deg)}.times(repeated), ContactKind::SonarFix});
        }
        if (active_echo) {
            const auto [x, y] = geo::ahead(geo::observer(*active_echo), active_echo->measured_bearing_deg, active_echo->measured_range_nm);
            offer({x, y,
                game_uncertainty::polar(active_echo->measured_range_nm, active_echo->measured_bearing_deg, active_echo->range_sigma_nm, active_echo->bearing_sigma_deg),
                ContactKind::ActiveSonarEcho});
        }
        if (const auto* sighting = prepared.visual) {
            const auto [x, y] = geo::ahead(geo::observer(*sighting), sighting->measured_bearing_deg, sighting->measured_range_nm);
            offer({x, y,
                game_uncertainty::polar(sighting->measured_range_nm, sighting->measured_bearing_deg, sighting->range_sigma_nm, sighting->bearing_sigma_deg), ContactKind::VisualSighting});
        }
        if (esm_count == 0) // ESM names the radar; otherwise an intercept names the sonar.
            for (const auto& heard : fresh.passive_sonar)
                if (heard.emitter[0]) { contact.emitter = heard.emitter; break; }
        // Bearing-only evidence (one ESM or sonar LOB) must not replace a
        // position held from any sensor family. Recent radar also outranks
        // passive fixes and echoes. The kept position ages normally until a
        // new positional observation or the stale timeout.
        const bool holds_position = is_positional(contact.kind);
        const bool new_position = esm_count == 2 || best_measurement;
        // GR-094: an aircraft turns away from where the radar left it. Whoever sees it knows better.
        const bool seen_flying = prepared.visual && prepared.visual->airborne && best_measurement && best_measurement->kind == ContactKind::VisualSighting;
        const bool preserve_better_fix =
            existed && !radar_detected && holds_position &&
            sim_time - prior_solution_update_sec <= contact_drop_sec &&
            (!new_position ||
             (old_kind == ContactKind::ActiveRadar &&
              (between_scans || (!seen_flying && sim_time - prior_solution_update_sec <= 60.0))));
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
            const RadarObservation* best_height = nullptr;
            for (const auto& observation : successful_radar_observations)
                if (observation.measured_height_m &&
                    (!best_height || observation.height_error_m < best_height->height_error_m))
                    best_height = &observation;
            if (best_height) {
                contact.height_m = *best_height->measured_height_m;
                contact.height_time_sec = best_height->time_sec;
            }
            // Publish one side-private event per successful sensor. The
            // fused contact remains singular; these records explain which
            // physical radars contributed to the observation update.
            for (const auto& observation : successful_radar_observations) {
                const std::string designation = named(contact, target);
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
            measured_radar_range = fused.primary_range;

            // Maintain a separate continuity history for every radar
            // that produced a successful observation this phase.
            constexpr double RADAR_TRACK_CONTINUITY_SEC = 60.0;
            bool any_continuous_radar_track = false;
            for (const auto& observation : successful_radar_observations) {
                auto sensor_track = std::find_if(contact.radar_sensor_tracks.begin(),
                    contact.radar_sensor_tracks.end(), [&](const RadarSensorTrack& track) {
                        return track.observer_id == observation.observer_id &&
                            track.sensor_id == observation.sensor_id;
                    });
                if (sensor_track == contact.radar_sensor_tracks.end())
                    sensor_track = contact.radar_sensor_tracks.insert(sensor_track,
                        {observation.observer_id, observation.sensor_id, -1.0, -1.0});
                const bool continuous =
                    sensor_track->last_update_sec >= 0.0 &&
                    sensor_track->last_update_sec < sim_time - 1e-9 &&
                    sensor_track->last_update_sec >= sim_time - RADAR_TRACK_CONTINUITY_SEC;
                if (!continuous) sensor_track->track_started_sec = sim_time;
                any_continuous_radar_track |= continuous;
                sensor_track->last_update_sec = sim_time;
                if (observation.observer_id == radar_reporter->id &&
                    observation.sensor_id == reporting_radar->sensor_id)
                    contact.radar_track_started_sec = sensor_track->track_started_sec;
            }
            if (fused.total_weight <= 0.0) continue;

            // Bound per-sensor history.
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
            contact.previous_radar_update_sec = sim_time;
            contact.radar_valid_until_sec = reporting_radar->next_scan_sec;
            apply_measurement(contact, ContactKind::ActiveRadar, fused.x, fused.y,
                fused.error, sim_time, settling(ContactKind::ActiveRadar, fused.primary_range, fused.error.axis_deg, radar_reporter->id, radar_reporter->id));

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
                contact.fcs_quality = std::max(contact.fcs_quality, crossed(contact, esm_sensor1_id, esm_sensor2_id));
        } else {
            if (preserve_better_fix) {
                // Keep the persisted estimate/uncertainty/FCS quality.
                // Record the fresh LOB as supporting sensor information
                // without resetting last_update_sec for the positional
                // solution; its age must continue to increase.
                contact.last_update_sec = prior_solution_update_sec;
                if (esm_count == 2)
                    contact.fcs_quality = std::max(contact.radar_only_quality, crossed(contact, esm_sensor1_id, esm_sensor2_id));
            } else if (best_measurement) {
                apply_measurement(contact, best_measurement->kind, best_measurement->lon,
                    best_measurement->lat, best_measurement->error, sim_time, best_measurement->settling);
                contact.fcs_quality = best_measurement->kind == ContactKind::PassiveFix ? crossed(contact, esm_sensor1_id, esm_sensor2_id)
                    : best_measurement->kind == ContactKind::SonarFix ? crossed(contact, sonar_fix.first.observer_id, sonar_fix.second.observer_id)
                    : FireControlQuality::Positional;
                if (contact.fcs_quality == FireControlQuality::Positional && best_measurement->kind != ContactKind::PassiveFix && best_measurement->kind != ContactKind::SonarFix)
                    contact.sure_position_sec = sim_time;
                contact.last_update_sec = sim_time;
            } else if (esm_count == 2 && (is_positional(contact.kind) || !contact_aging::fast(contact_aging::kind_of(contact)))) {
                // Held geometry is not a new measurement. Apply it once if it
                // takes over from radar or a bearing, then let it age. It never
                // displaces a position that another passive or sonar source measured, and
                // a missile or an aircraft has long left it (GR-078).
                const bool measured_position = is_positional(contact.kind) &&
                    contact.kind != ContactKind::ActiveRadar;
                if (!hold_prior_fix && !measured_position && esm_position.count == 2 &&
                    !contact_aging::fast(contact_aging::kind_of(contact)))
                    apply_measurement(contact, ContactKind::PassiveFix, esm_position.x,
                        esm_position.y, Ellipse{esm_position.major, esm_position.minor,
                            game_uncertainty::between(esm_position.first.degrees, esm_position.second.degrees)}, sim_time);
                else
                    contact.last_update_sec = prior_solution_update_sec;
                contact.fcs_quality = crossed(contact, esm_sensor1_id, esm_sensor2_id);
            } else if (esm_count == 1) {
                select_bearing_only(contact);
            } else if (!successful_sonar_observations.empty()) {
                // The most accurate bearing of the phase, not the first array fitted.
                const auto& sonar_observation = *std::min_element(
                    successful_sonar_observations.begin(), successful_sonar_observations.end(),
                    [](const SonarObservation& a, const SonarObservation& b) {
                        return a.bearing_sigma_deg < b.bearing_sigma_deg;
                    });
                select_non_esm_bearing(contact, ContactKind::SonarBearing,
                    sonar_observation.measured_bearing_deg,
                    sonar_observation.observer_lon, sonar_observation.observer_lat);
            } else {
                select_bearing_only(contact);
            }
        }

        // GR-078: when the sensors that saw it now look again. The first to do so counts.
        if (contact.last_update_sec == sim_time) {
            double interval = std::numeric_limits<double>::infinity();
            // An intermittent radar or sonar is silent for a part of each period.
            const auto silence_sec = [](const auto& fitted) {
                if constexpr (requires { fitted.operating_mode; fitted.emcon_period_sec; })
                    if (fitted.operating_mode == EmconMode::Intermittent)
                        return std::max(0.0, fitted.emcon_period_sec - fitted.emcon_duration_sec);
                return 0.0;
            };
            const auto looks_again = [&](uint32_t observer_id, int sensor_id, const auto& fitted_of) {
                for (const auto& entity : entities)
                    if (entity.id == observer_id)
                        for (const auto& fitted : fitted_of(entity))
                            if (fitted.sensor_id == sensor_id)
                                interval = std::min(interval, fitted.scan_interval_sec + silence_sec(fitted));
            };
            const auto radars = [](const Entity& e) -> const auto& { return e.radars; };
            const auto sonars = [](const Entity& e) -> const auto& { return e.sonars; };
            const auto eyes = [](const Entity& e) -> const auto& { return e.visual_sensors; };
            const auto receivers = [](const Entity& e) -> const auto& { return e.esm_receivers; };
            for (const auto& seen : fresh.radar) looks_again(seen.observer_id, seen.sensor_id, radars);
            if (!radar_detected) { // Beside radar the others may give no position, or a poor one.
                for (const auto& heard : fresh.passive_sonar) looks_again(heard.observer_id, heard.sensor_id, sonars);
                for (const auto& echo : fresh.active_sonar) looks_again(echo.observer_id, echo.sensor_id, sonars);
                for (const auto& seen : fresh.visual) looks_again(seen.observer_id, seen.sensor_id, eyes);
                for (const auto& heard : fresh.esm) looks_again(heard.observer, heard.receiver_sensor_id, receivers);
            }
            if (std::isfinite(interval)) contact.look_interval_sec = interval;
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
                    "SONAR FIX [%s]: ACQUIRED %s via PASSIVE SONAR FIX (2 bearings)", side_label, client_target.c_str());
                std::snprintf(server_msg, sizeof(server_msg),
                    "PASSIVE SONAR [%s]: POSITIONAL FIX observers #%u and #%u [ENTITY #%u TRUE: %s]",
                    side_label, sonar_fix.first.observer_id, sonar_fix.second.observer_id,
                    target.id, target.name);
            } else if (contact.kind == ContactKind::ActiveSonarEcho && active_echo) {
                // Magnetic and active sonar positions share a track kind, but
                // neither is an ESM bearing. Use the actual reporting evidence.
                const char* platform_name = "Own sensor";
                const char* sensor_name = active_echo->magnetic ? "Magnetic detector" :
                    active_echo->buoy ? "Active sonobuoy" : "Sonar";
                for (const auto& entity : entities) {
                    if (entity.id != active_echo->observer_id || entity.side != viewer_side) continue;
                    platform_name = entity.name;
                    if (!active_echo->magnetic && !active_echo->buoy)
                        for (const auto& fitted : entity.sonars)
                            if (fitted.sensor_id == active_echo->sensor_id && fitted.name[0]) sensor_name = fitted.name;
                    break;
                }
                const char* method = active_echo->magnetic ? "MAGNETIC DETECTION" : "ACTIVE SONAR";
                std::snprintf(client_msg, sizeof(client_msg),
                    "%s / %s: ACQUIRED %s via %s",
                    platform_name, sensor_name, client_target.c_str(), method);
                std::snprintf(server_msg, sizeof(server_msg),
                    "%s / %s [SENSOR ID %d]: ACQUIRED #%u %s [TRUE: %s] via %s",
                    platform_name, sensor_name, active_echo->sensor_id, target.id,
                    nato.c_str(), target.name, method);
            } else if (contact.kind == ContactKind::VisualSighting && prepared.visual) {
                const auto& sighting = *prepared.visual;
                const char* platform_name = "UNKNOWN PLATFORM";
                const char* sensor_name = sighting.sensor_id == detectors::INFRARED_ID ? "Infrared" : "Lookout";
                for (const auto& entity : entities) {
                    if (entity.id != sighting.observer_id) continue;
                    platform_name = entity.name;
                    for (const auto& fitted : entity.visual_sensors)
                        if (fitted.sensor_id == sighting.sensor_id) sensor_name = fitted.name;
                    break;
                }
                std::snprintf(client_msg, sizeof(client_msg),
                    "%s / %s: SIGHTED %s (bearing %.0f deg, about %.0f nm)",
                    platform_name, sensor_name, client_target.c_str(),
                    sighting.measured_bearing_deg, sighting.measured_range_nm);
                std::snprintf(server_msg, sizeof(server_msg),
                    "%s / %s: SIGHTED #%u %s [TRUE: %s] (bearing %.0f deg, about %.0f nm)",
                    platform_name, sensor_name, target.id, nato.c_str(), target.name,
                    sighting.measured_bearing_deg, sighting.measured_range_nm);
            } else if (contact.kind == ContactKind::SonarBearing &&
                       !successful_sonar_observations.empty()) {
                const auto& observation = *std::min_element(
                    successful_sonar_observations.begin(), successful_sonar_observations.end(),
                    [](const SonarObservation& a, const SonarObservation& b) {
                        return a.bearing_sigma_deg < b.bearing_sigma_deg;
                    });
                const char* method = observation.kind == SonarObservationKind::AcousticIntercept
                    ? "ACOUSTIC INTERCEPT" : "PASSIVE SONAR";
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
                    "%s / %s: ACQUIRED %s via %s (LOB %.1f deg)",
                    platform_name, sonar_name, client_target.c_str(), method,
                    observation.measured_bearing_deg);
                std::snprintf(server_msg, sizeof(server_msg),
                    "%s / %s: ACQUIRED #%u %s [TRUE: %s] via %s (LOB %.1f deg)",
                    platform_name, sonar_name, target.id, nato.c_str(), target.name, method,
                    observation.measured_bearing_deg);
            } else if ((contact.kind == ContactKind::EsmLob || contact.kind == ContactKind::PassiveFix) && esm_count > 0) {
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
            } else {
                // Never manufacture a bearing or name a sensor without evidence.
                std::snprintf(client_msg, sizeof(client_msg), "ACQUIRED [%s]: %s", side_label, client_target.c_str());
                std::snprintf(server_msg, sizeof(server_msg), "ACQUIRED [%s]: #%u %s [TRUE: %s]",
                    side_label, target.id, nato.c_str(), target.name);
            }
            log_side_sensor_event(viewer_side, client_msg, server_msg);
        }
    }
}

} // namespace game_track_management
