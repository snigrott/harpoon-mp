#pragma once

#include "geo.hpp"
#include "game_sensor_availability.hpp"
#include "game_sensor_detection.hpp"
#include "game_sensor_evidence.hpp"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <optional>
#include <utility>
#include <limits>
#include <vector>

// GR-015: launch solution, midcourse flight and active-radar seeker search.
// Everything here works from the launch solution or from the missile's own
// seeker returns. Authoritative target state is only ever read by the shared
// radar detection function, exactly as it is for a platform radar.

enum class MissileGuidance : uint8_t {
    Direct,    // No modelled seeker: legacy homing on the assigned target.
    Midcourse, // Inertial flight; seeker silent.
    Search,    // Seeker radiating, no lock.
    Terminal   // Seeker holds a lock and steers on its returns.
};

struct MissileLaunchSolution {
    bool bearing_only = false;
    double origin_lon = 0.0, origin_lat = 0.0;
    double aim_lon = 0.0, aim_lat = 0.0; // Positional launches only.
    double bearing_deg = 0.0;
    double sigma_nm = 0.0;                 // Positional uncertainty.
    double bearing_sigma_deg = 0.0;        // Bearing-only uncertainty.
    double launched_sec = 0.0;
    bool aim_reached = false;
    // GR-047. Points still ahead, and when the player wants it to search.
    std::vector<std::pair<double, double>> path;
    bool seeker_ordered = false;
    double seeker_nm = 0.0; // Way left when it starts.
    int seeker_point = 0;   // Or this many points from here; zero for none.
};

namespace game_missile_guidance {

// Provisional game values, not equipment data.
inline constexpr double SEEKER_HALF_ANGLE_DEG = 45.0;
inline constexpr double SEEKER_SCAN_INTERVAL_SEC = 1.0;
inline constexpr int MAX_MISSED_TRACK_SCANS = 3;
inline constexpr double MIN_ACQUISITION_GATE_NM = 3.0;
inline constexpr double ASSUMED_TARGET_SPEED_KTS = 35.0;
inline constexpr double MAX_BEARING_AGE_SEC = 30.0;
inline constexpr int SEEKER_SENSOR_ID = 0x5EEC;
// Same large-to-stealthy scaling as the catalogue's calculated radar envelopes.
inline constexpr double SIGNATURE_SCALE[5] = {1.0, 0.5625, 0.316, 0.178, 0.1};

// "Antiship Missile Seeker Acquisition Ranges", active radar, by generation and
// target signature from large to stealthy.
inline constexpr double SEEKER_REACH_NM[4][5] = {
    {8, 8, 6, 5, 3}, {15, 15, 12, 10, 5}, {25, 25, 20, 15, 8}, {35, 35, 28, 20, 10}};
inline constexpr int DEFAULT_SEEKER_GENERATION = 3; // Provisional, for clutter only.

inline double seeker_reach_nm(const MissileSeekerRuntime& seeker, size_t signature) {
    return seeker.published_reach && seeker.generation >= 1 && seeker.generation <= 4
        ? SEEKER_REACH_NM[seeker.generation - 1][signature]
        : seeker.detection_range_nm * SIGNATURE_SCALE[signature];
}
// GR-025: a seeker resists clutter like a radar two generations older.
inline int seeker_clutter_generation(const MissileSeekerRuntime& seeker) {
    return std::max(1, (seeker.generation > 0 ? seeker.generation : DEFAULT_SEEKER_GENERATION) - 2);
}

inline MissileSeekerRuntime seeker_from_catalogue(const nlohmann::json& attributes,
                                                  double weapon_range_nm) {
    MissileSeekerRuntime profile{};
    const auto seeker = attributes.value("seeker_emission", nlohmann::json::object());
    if (const auto types = seeker.value("seeker_types", nlohmann::json::array()); types.is_array())
        profile.passive_radar = std::find(types.begin(), types.end(), "passive_anti_radiation") != types.end();
    profile.home_on_jam = attributes.value("home_on_jam", false);
    const auto activation = seeker.value("rf_emission_activation_phase", std::string("unknown"));
    profile.active_radar = seeker.value("rf_emission_mode", std::string("unknown")) == "active_radar";
    profile.activation_phase =
        activation == "launch" ? MissileSeekerActivationPhase::Launch :
        activation == "midcourse" ? MissileSeekerActivationPhase::Midcourse :
        activation == "terminal_acquisition" ? MissileSeekerActivationPhase::TerminalAcquisition :
        activation == "never" ? MissileSeekerActivationPhase::Never :
                                MissileSeekerActivationPhase::Unknown;
    // The catalogue gives an activation phase, not a distance. Game convention:
    // terminal activation in the final quarter of weapon range (2 nm minimum).
    profile.terminal_activation_range_nm = std::max(2.0, weapon_range_nm * 0.25);
    if (seeker.contains("activation_range_nm")) { // GR-032: known from public sources.
        const double range = seeker.at("activation_range_nm").get<double>();
        if (!std::isfinite(range) || range <= 0.0)
            throw std::runtime_error("invalid seeker_emission.activation_range_nm");
        profile.terminal_activation_range_nm = range;
    }
    profile.midcourse_activation_distance_nm = weapon_range_nm * 0.5;
    // A seeker is switched on where it can start to see: unless authored, its
    // reach against a Large target equals the terminal activation range.
    profile.detection_range_nm = profile.terminal_activation_range_nm;
    if (seeker.contains("seeker_range_nm") && !seeker.at("seeker_range_nm").is_null()) {
        const double range = seeker.at("seeker_range_nm").get<double>();
        if (!std::isfinite(range) || range <= 0.0)
            throw std::runtime_error("invalid seeker_emission.seeker_range_nm");
        profile.detection_range_nm = range;
    }
    if (seeker.contains("seeker_generation") && !seeker.at("seeker_generation").is_null()) {
        profile.generation = seeker.at("seeker_generation").get<int>();
        if (profile.generation < 1 || profile.generation > 4)
            throw std::runtime_error("invalid seeker_emission.seeker_generation");
        if (!seeker.contains("seeker_range_nm") || seeker.at("seeker_range_nm").is_null()) {
            profile.published_reach = true;
            profile.detection_range_nm = seeker_reach_nm(profile, 0);
        }
    }
    profile.eccm_generation = seeker.value("eccm_generation", 0);
    if (profile.eccm_generation < 0 || profile.eccm_generation > 4)
        throw std::runtime_error("invalid seeker_emission.eccm_generation");
    profile.scan_interval_sec = SEEKER_SCAN_INTERVAL_SEC;
    return profile;
}

// Only an active-radar seeker with a known activation phase can find a target.
inline bool has_modelled_seeker(const MissileSeekerRuntime& seeker) {
    return seeker.active_radar &&
        (seeker.activation_phase == MissileSeekerActivationPhase::Launch ||
         seeker.activation_phase == MissileSeekerActivationPhase::Midcourse ||
         seeker.activation_phase == MissileSeekerActivationPhase::TerminalAcquisition);
}

inline bool supports_bearing_only_launch(const nlohmann::json& attributes, double weapon_range_nm) {
    const auto fire_control = attributes.value("fire_control", nlohmann::json::object());
    const auto flag = [&](const char* key) {
        return fire_control.contains(key) && fire_control.at(key).is_boolean() &&
            fire_control.at(key).get<bool>();
    };
    return flag("bearing_only_launch") && !flag("director_required") &&
        (has_modelled_seeker(seeker_from_catalogue(attributes, weapon_range_nm)) || seeker_from_catalogue(attributes, weapon_range_nm).passive_radar);
}

struct OwnBearing {
    double degrees = 0.0, sigma_deg = 0.0, time_sec = -1.0;
};

// The firing platform needs its own line of bearing: another ship's bearing
// starts somewhere else and says nothing about direction from here.
inline std::optional<OwnBearing> own_bearing(const PlatformContactRecord& custody, double now_sec) {
    OwnBearing best;
    const auto consider = [&](double degrees, double sigma, double measured_at, double valid_sec) {
        if (!std::isfinite(degrees) || !std::isfinite(measured_at) || now_sec - measured_at < -1e-9 ||
            now_sec - measured_at > std::max(MAX_BEARING_AGE_SEC, valid_sec)) return;
        if (measured_at > best.time_sec ||
            (measured_at == best.time_sec && sigma < best.sigma_deg))
            best = {degrees, sigma, measured_at};
    };
    for (const auto& b : custody.esm_observations)
        consider(b.degrees, b.error, b.measurement_time_sec >= 0.0 ? b.measurement_time_sec : b.time_sec,
            b.valid_sec);
    for (const auto& s : custody.sonar_observations)
        if (s.kind != SonarObservationKind::Presence)
            consider(s.measured_bearing_deg, s.bearing_sigma_deg, s.time_sec, 0.0);
    for (const auto& r : custody.radar_observations)
        consider(r.measured_bearing_deg, r.bearing_sigma_deg, r.time_sec, 0.0);
    if (best.time_sec < 0.0) return std::nullopt;
    return best;
}

// Lead the target using only the side's own track motion.
// GR-015: missiles that their launcher steers.
inline constexpr double COMMAND_TRACK_SEC = 30.0;  // PROVISIONAL: how old the track may be.
inline constexpr double INFRARED_RANGE_NM = 2.0;   // PROVISIONAL: reach of an infrared seeker,
inline constexpr double INFRARED_HALF_ANGLE_DEG = 45.0; // and what it sees ahead.

inline std::pair<double, double> predicted_aim_point(double ship_x, double ship_y,
        double track_x, double track_y, bool motion_known, double heading_deg,
        double speed_kts, double missile_kts, double flown_before_nm = 0.0) {
    const geo::Place ship{ship_x, ship_y}, track{track_x, track_y};
    geo::Place aim = track;
    if (!motion_known || missile_kts <= 0.0 || speed_kts >= missile_kts) return {aim.lon, aim.lat};
    // A weapon hardly faster than its target needs many steps; fewer would aim short.
    double nm = 0.0;
    for (int i = 0; i < 100; ++i) {
        const double next = speed_kts * (flown_before_nm + geo::distance(ship, aim)) / missile_kts, more = std::abs(next - nm);
        aim = geo::ahead(track, heading_deg, nm = next);
        if (more < 1e-6) break;
    }
    return {aim.lon, aim.lat};
}

// Seconds until a weapon steering for a moving target meets it; negative if it
// never does. x and y are the target's position relative to the weapon.
inline double intercept_seconds(double east_nm, double north_nm, double target_heading_deg, double target_kts, double weapon_kts) {
    const double vx = std::sin(target_heading_deg * game_esm::rad) * target_kts;
    const double vy = std::cos(target_heading_deg * game_esm::rad) * target_kts;
    const double a = weapon_kts * weapon_kts - target_kts * target_kts, b = east_nm * vx + north_nm * vy;
    const double c = east_nm * east_nm + north_nm * north_nm;
    if (weapon_kts <= 0.0) return -1.0;
    if (std::abs(a) < 1e-9) return b < 0.0 ? -c / (2.0 * b) * 3600.0 : -1.0;
    const double root = b * b + a * c;
    if (root < 0.0) return -1.0;
    const double hours = (b + std::sqrt(root)) / a;
    return hours >= 0.0 ? hours * 3600.0 : -1.0;
}

// Way left to the aim point, over the points of its path.
inline double remaining_nm(const MissileLaunchSolution& launch, double lon, double lat) {
    double way = 0.0;
    for (const auto& [x, y] : launch.path) { way += geo::distance(geo::Place{lon, lat}, geo::Place{x, y}); lon = x; lat = y; }
    return way + (launch.aim_reached ? 0.0 : geo::distance(geo::Place{lon, lat}, geo::aim(launch)));
}

// GR-047: the course to the next point of a path, taking off those it has reached.
// Nothing once it is on the last leg.
inline std::optional<double> follow_path(MissileLaunchSolution& launch, double lon, double lat, double step_nm) {
    while (!launch.path.empty()) {
        const auto leg = geo::offset(geo::Place{lon, lat}, geo::Place{launch.path.front().first, launch.path.front().second});
        if (leg.nm() > std::max(0.02, step_nm)) return leg.course();
        launch.path.erase(launch.path.begin());
        if (launch.seeker_point > 0 && --launch.seeker_point == 0) launch.seeker_nm = std::numeric_limits<double>::infinity();
    }
    return std::nullopt;
}

// Distance the activation rule is measured on: to the aim point, or for a
// bearing-only launch (range unknown) switch on once the missile is past the
// weapon's minimum range and search the whole line from there.
inline double activation_distance(const MissileLaunchSolution& launch, double lon, double lat,
        double travelled_nm, double enable_distance_nm) {
    if (launch.bearing_only)
        return travelled_nm + 1e-9 >= enable_distance_nm ? 0.0
            : std::numeric_limits<double>::infinity();
    return remaining_nm(launch, lon, lat);
}

// Offset of a measured return from the launch solution, or nothing when it is
// outside the search gate. The gate covers launch uncertainty (3 sigma) plus
// the distance a target could have moved since launch.
inline std::optional<double> gate_offset(const MissileLaunchSolution& launch,
        double lon, double lat, double now_sec) {
    const double drift = ASSUMED_TARGET_SPEED_KTS * std::max(0.0, now_sec - launch.launched_sec) / 3600.0;
    if (!launch.bearing_only) {
        const double offset = geo::distance(geo::aim(launch), geo::Place{lon, lat});
        if (offset > std::max(MIN_ACQUISITION_GATE_NM, 3.0 * launch.sigma_nm) + drift) return std::nullopt;
        return offset;
    }
    const auto seen = geo::seen_from(geo::origin(launch), launch.bearing_deg, geo::Place{lon, lat});
    const double along = seen.ahead, across = std::abs(seen.right);
    const double spread = std::max(0.0, along) *
        std::tan(std::min(60.0, 3.0 * launch.bearing_sigma_deg) * game_esm::rad);
    if (along < 0.0 || across > std::max(MIN_ACQUISITION_GATE_NM, spread) + drift) return std::nullopt;
    return across;
}

// One seeker look at one ship, through the ordinary radar detection path:
// signature envelope, scenario visibility, game horizon and clutter.
template<class Missile, class Target>
std::optional<RadarObservation> seeker_look(const Missile& missile, const Target& target,
        const GameDetectionEnvironment& environment, double now_sec) {
    if (target.vertical.domain != OperatingDomain::Surface && !target.hovers()) return std::nullopt;
    const auto there = geo::offset(missile, target);
    const double range = there.nm();
    if (range > 1e-6 && std::abs(std::remainder(there.course() - missile.heading_deg, 360.0)) > SEEKER_HALF_ANGLE_DEG)
        return std::nullopt;
    RadarSensorRuntime seeker{};
    seeker.sensor_id = SEEKER_SENSOR_ID;
    seeker.surface_search = true;
    seeker.scan_due = true;
    seeker.scheduled_scan_sec = missile.missile_seeker.scheduled_scan_sec;
    for (size_t i = 0; i < 5; ++i)
        seeker.surface_detection_nm[i] = seeker_reach_nm(missile.missile_seeker, i);
    seeker.generation = seeker_clutter_generation(missile.missile_seeker);
    auto seen = environment;
    seen.target_domain = OperatingDomain::Surface; // A hovering helicopter looks like a small ship to it (GR-053).
    return radar_sensor::detect(missile, target, seeker, range, now_sec, seen,
        game_sensor_availability::evaluate_pair(seen, false));
}

} // namespace game_missile_guidance
