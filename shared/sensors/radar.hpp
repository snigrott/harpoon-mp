#pragma once
// Radar: the sets themselves, when they transmit, how far they reach and what they find.
// All radar logic is here and in radar.cpp; the tables are in radar_rules.hpp (GR-008, GR-012, GR-020).

#include "../geo.hpp"
#include "common.hpp"
#include "esm_rules.hpp"
#include "radar_rules.hpp"
#include "visual_rules.hpp"
#include "game_point_defense.hpp"
#include <limits>
#include <map>

struct Entity;

enum class RadarSignature : uint8_t { Large = 0, Medium = 1, Small = 2, VerySmall = 3, Stealthy = 4 };

// GR-024: what a hull of this displacement shows to radar.
// A surfaced submarine looks one size smaller to radar, but never below very small.
inline RadarSignature radar_signature_for_hull(double displacement_t, bool submarine) {
    constexpr RadarSignature by_class[6]{RadarSignature::Large, RadarSignature::Medium, RadarSignature::Small,
        RadarSignature::Small, RadarSignature::VerySmall, RadarSignature::VerySmall};
    if (!submarine) return displacement_t <= 20.0 ? RadarSignature::Stealthy
        : by_class[game_visual::size_class(displacement_t)];
    const auto full_size = by_class[game_visual::size_class(displacement_t)];
    return full_size == RadarSignature::VerySmall ? full_size
        : static_cast<RadarSignature>(static_cast<int>(full_size) + 1);
}

struct RadarSensorRuntime {
    int sensor_id = 0;
    char name[48]{};
    double nominal_range_nm = 0.0; // Display fallback for fire-control / specialist radars.
    bool surface_search = false;
    bool air_search = false;
    bool height_finding = false; // 3D radar: measures the height of air contacts.
    int generation = 3; // Harpoon V clutter-resistance generation.
    bool low_altitude_search = false; // Sees sea-skimmers without extra clutter.
    double air_ceiling_m = std::numeric_limits<double>::infinity(); // 5.2.4: a low-altitude search set sees no higher.
    bool targeting = false;           // Soviet missile targeting complex: uses ducts like a Small ship.
    bool isar = false;                // Twice as likely to pick out a periscope.
    double arc_deg = 360.0;           // Centred on the platform's heading.
    double guiding_until_sec = -1.0;  // A director transmits only while it controls a weapon.
    // Director roles are separate from broad-area search capability.
    bool fire_control_director = false;
    bool navigation = false; // On the bridge: survives a CIC hit.
    std::vector<std::string> fire_control_roles;
    // 6.2.2: what a gun director aims at, for which gun.
    struct GunTarget { uint32_t target_id = 0; int gun = -1; double last_sec = 0.0; };
    std::vector<GunTarget> gun_targets;
    int engagement_channels = 1; // GR-017: targets this director entry can guide on at once.
    std::vector<game_point_defense::Shots> gun_shots; // GR-058: one for each channel.
    double scan_interval_sec = 1.0; // Generic game default when unspecified.
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0; // Due boundary for the current scan; stable under tick jitter.
    bool scan_due = false;
    bool schedule_unavailable = false; // Last prepare saw this sensor unavailable.
    // Per-physical-radar EMCON; otherwise inherit platform default.
    EmconMode operating_mode = EmconMode::Active;
    bool mode_overridden = false;
    std::optional<EmconMode> own_mode_before_alarm; // Set one by one before an attack switched it on.
    double emcon_period_sec = 60.0;
    double emcon_duration_sec = 30.0;
    double emcon_elapsed_sec = 0.0;
    bool active_emitting = false;
    game_esm::Emission emission = game_esm::Emission::Standard;
    // How far the echo of a target of each size carries in clear conditions. Nothing is shown beyond the set's own maximum.
    double surface_detection_nm[5]{};
    double air_detection_nm[5]{}; // Explicit game envelope only; never copied from surface data.
    double surface_maximum_nm = std::numeric_limits<double>::infinity();
    double air_maximum_nm = std::numeric_limits<double>::infinity();
};

// GR-020: a table says what is seen in clear conditions, so the set's maximum may have cut its large target. Gives back the
// range of the echo itself, which clutter, jamming and weather shorten, and returns the maximum. An echo ten (ship) or four
// (aircraft) times as strong as a medium one carries 1.78 or 1.43 times as far; a table with clearly less was cut.
inline double separate_maximum(double (&ranges)[5], bool air, double maximum_nm) {
    const double whole = air ? 1.43 : 1.78, cut_below = air ? 1.38 : 1.70, small = air ? 0.713 : 0.57;
    if (ranges[1] <= 0.0 || ranges[0] >= cut_below * ranges[1]) return maximum_nm;
    maximum_nm = std::min(maximum_nm, ranges[0]);
    if (ranges[1] >= ranges[0]) ranges[1] = std::max(ranges[1], ranges[2] / small); // Even the medium one was cut.
    ranges[0] = whole * ranges[1];
    return maximum_nm;
}

enum class MissileSeekerActivationPhase : uint8_t {
    Launch, Midcourse, TerminalAcquisition, Never, Unknown
};

// Runtime copy of the weapon catalogue's missile-borne seeker RF behavior.
// Only an active-radar seeker can create an ESM-visible missile emission.
struct MissileSeekerRuntime {
    bool active_radar = false;
    bool passive_radar = false; // GR-115: homes on the radar it was fired at.
    bool home_on_jam = false;
    MissileSeekerActivationPhase activation_phase = MissileSeekerActivationPhase::Unknown;
    double midcourse_activation_distance_nm = 0.0;
    double terminal_activation_range_nm = 0.0;
    // GR-015: reach against a Large target, and the seeker's own scan cadence.
    double detection_range_nm = 0.0;
    int generation = 0;         // Harpoon V seeker generation; zero is unknown.
    int eccm_generation = 0;    // GR-059: resistance to countermeasures, when only that is estimated.
    bool published_reach = false; // Reach by target size comes from the generation.
    double scan_interval_sec = 1.0;
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0;
    bool scan_due = false;
    bool schedule_unavailable = false;
};

// A radar on the air, for whoever listens.
struct ActiveEmitter {
    uint32_t target_id = 0;
    int transmitter_sensor_id = 0;
    game_esm::Emission profile = game_esm::Emission::Standard;
    bool weapon_radar = false; // Seekers and directors controlling a weapon are always heard.
    std::string name;
    bool missile_seeker = false;
    bool radio = false; // GR-124: a report, not a radar.
};

// One successful, sensor-specific radar observation. Server-side only; the
// contact protocol continues to publish one fused contact per target.
struct RadarObservation {
    uint32_t observer_id = 0;
    int sensor_id = 0;
    double time_sec = 0.0;
    double observer_lon = 0.0;
    double observer_lat = 0.0;
    double measured_range_nm = 0.0;
    double measured_bearing_deg = 0.0;
    // Provisional one-sigma measurement errors; replace only with validated data.
    // They match evaluate_radar()'s uniform errors of up to 0.2 nm and 0.2 deg.
    double range_sigma_nm = 0.12;
    double bearing_sigma_deg = 0.12;
    double detection_probability = 0.0;
    double detection_roll = 0.0;
    std::optional<double> measured_height_m; // 3D radars only.
    bool low_altitude_mode = false; // Found by the air mode of a surface-search set (GR-020).
    double height_error_m = 0.0;
};

// Provisional gameplay probability curve: the configured detection envelope
// is the 75% probability boundary; probability rises smoothly toward 100%
// at zero range. This is not a Harpoon V calibrated probability table.
inline double game_radar_detection_probability(double range_nm, double envelope_nm) {
    if (!std::isfinite(range_nm) || !std::isfinite(envelope_nm) ||
        range_nm < 0.0 || envelope_nm <= 0.0 || range_nm > envelope_nm)
        return 0.0;
    const double ratio = std::clamp(range_nm / envelope_nm, 0.0, 1.0);
    return 1.0 - 0.25 * ratio * ratio;
}

namespace radar_sensor {

// ---- When it transmits and scans ----

template<class Platform>
bool operational(const Platform& platform, bool electromagnetic_exposed) {
    return platform.alive && !platform.is_missile &&
        !platform.radar_damaged && electromagnetic_exposed;
}

template<class Platform>
bool transmitting(const Platform& platform, const RadarSensorRuntime& radar) {
    return radar.mode_overridden ? radar.active_emitting : platform.radar_active;
}

template<class Platform>
bool has_current_radar_emission(const Platform& platform) {
    if (!operational(platform, platform.vertical.electromagnetic_exposed()))
        return false;
    if (platform.radars.empty()) return platform.radar_active;
    for (const auto& radar : platform.radars)
        if (transmitting(platform, radar)) return true;
    return false;
}

// Whether a cycle that ends with its transmission is transmitting now.
inline bool in_window(double elapsed_sec, double period_sec, double duration_sec) {
    return std::fmod(elapsed_sec, period_sec) >= std::max(0.0, period_sec - duration_sec);
}

// GR-008: once a tick. The unit's own mode first, then the radars set one by one.
template<class Platform>
void run_emcon(Platform& ship, double dt_sec) {
    if (ship.radar_damaged) {
        ship.radar_active = false;
        for (auto& radar : ship.radars) radar.active_emitting = false;
        return;
    }
    if (ship.emcon_mode == EmconMode::Intermittent &&
        ship.emcon_period_sec > 0.0 && ship.emcon_duration_sec > 0.0) {
        ship.emcon_elapsed_sec += dt_sec;
        ship.radar_active = in_window(ship.emcon_elapsed_sec, ship.emcon_period_sec, ship.emcon_duration_sec);
    } else {
        ship.radar_active = ship.emcon_mode == EmconMode::Active;
    }
    for (auto& radar : ship.radars) {
        if (!radar.mode_overridden) {
            radar.active_emitting = ship.radar_active;
        } else if (radar.operating_mode == EmconMode::Passive) {
            radar.active_emitting = false;
        } else if (radar.operating_mode == EmconMode::Active) {
            radar.active_emitting = true;
        } else if (radar.emcon_period_sec > 0.0 && radar.emcon_duration_sec > 0.0) {
            radar.emcon_elapsed_sec += dt_sec;
            radar.active_emitting = in_window(radar.emcon_elapsed_sec, radar.emcon_period_sec, radar.emcon_duration_sec);
        } else {
            radar.active_emitting = false;
        }
    }
}

// An order for the whole unit. Radars set one by one keep that, unless it is for every one.
void order_emcon(Entity& ship, EmconMode mode, bool every_one);
// An order for one radar.
void order_emcon(const Entity& ship, RadarSensorRuntime& radar, EmconMode mode);

using Emissions = std::map<uint32_t, std::vector<ActiveEmitter>>;

// A missile seeker is a separate RF source, not a platform search
// radar. Its lifecycle is controlled by the weapon metadata and missile
// flight state; never infer an emission from the launcher's radar.
template<class Platform>
void prepare_seeker(const Platform& missile, bool electromagnetic_exposed, Emissions& emissions) {
    if (missile.alive && missile.missile_seeker_emitting && electromagnetic_exposed)
        emissions[missile.id].push_back({missile.id, 0,
            game_esm::Emission::Standard, true, "Missile seeker", true});
}

// Which radars scan now, and which are on the air.
template<class Platform>
void prepare(Platform& platform, bool electromagnetic_exposed, double now_sec, Emissions& emissions) {
    const bool ready = operational(platform, electromagnetic_exposed);
    for (auto& radar : platform.radars) {
        const bool emitting = ready && transmitting(platform, radar);
        sensor_common::schedule_scan(radar, emitting, now_sec);
        // Emission is independent of the receiver's scan cadence.
        const bool director = radar.fire_control_director && !radar.surface_search && !radar.air_search;
        const bool guiding = radar.guiding_until_sec >= now_sec;
        if (emitting && (!director || guiding))
            emissions[platform.id].push_back({platform.id,
                radar.sensor_id, radar.emission, radar.fire_control_director && guiding, radar.name});
    }
    // Legacy in-memory game fixtures retain their synthetic emitter.
    if (ready && platform.radars.empty() && platform.platform_source_id == 0 &&
        platform.radar_active)
        emissions[platform.id].push_back({platform.id, 0,
            game_esm::Emission::Standard, false, {}});
    // GR-043. Heard like a radar, but as noise.
    if constexpr (requires { platform.link_jammer; })
        if (platform.alive && !platform.damage.power_out && electromagnetic_exposed &&
            platform.link_jammer.fitted && platform.link_jammer.on)
            emissions[platform.id].push_back({platform.id, 0,
                game_esm::Emission::Standard, false, "Noise jammer"});
    if constexpr (requires { platform.radar_jammer; }) // GR-123.
        if (platform.alive && platform.radar_jammer.fitted() && platform.radar_jammer.on && !platform.damage.power_out && electromagnetic_exposed)
            emissions[platform.id].push_back({platform.id, 0,
                game_esm::Emission::Standard, false, "Noise jammer"});
    if constexpr (requires { platform.radio_until_sec; }) // GR-124.
        if (platform.alive && platform.radio_until_sec >= now_sec && !platform.damage.power_out && electromagnetic_exposed)
            emissions[platform.id].push_back({platform.id, 0,
                game_esm::Emission::Standard, false, "Radio", false, true});
    // GR-085: a ship's own jammer, while it works against a missile.
    if constexpr (requires { platform.jamming; })
        if (platform.alive && platform.jamming && !platform.damage.power_out && electromagnetic_exposed)
            emissions[platform.id].push_back({platform.id, 0,
                game_esm::Emission::Standard, false, "Deception jammer"});
}

inline bool due(const sensor_common::Pair& pair, const RadarSensorRuntime& radar) {
    return radar.scan_due && pair.radar_path &&
        (pair.airborne ? radar.air_search || (pair.very_low_target && radar.surface_search)
                       : radar.surface_search);
}

// ---- How far it reaches, and what it finds ----

// How far a radar reaches in the given conditions. Detection and the range
// rings (GR-023) both use this, so they cannot disagree.
struct Reach {
    double envelope_nm = 0.0; // Slant range allowed by power, clutter and weather, and by the set's maximum.
    double horizon_nm = 0.0;  // Along the surface.
    double ground_nm(double height_difference_m) const {
        const double height_nm = height_difference_m / 1852.0;
        const double ground = envelope_nm > std::abs(height_nm)
            ? std::sqrt(envelope_nm * envelope_nm - height_nm * height_nm) : 0.0;
        return std::max(0.0, std::min(ground, horizon_nm));
    }
};

inline Reach reach_in(const RadarSensorRuntime& radar, size_t signature, bool airborne_target,
        const GameDetectionEnvironment& environment) {
    namespace rules = game_radar_altitude;
    Reach reach;
    const bool airborne_radar = environment.observer_domain == OperatingDomain::Air;
    // Clutter on the surface-search column, or 3 more over land for other radars.
    const bool surface_column = radar.surface_search && !airborne_radar;
    const auto clutter = [&](int sea, bool on_surface_column, bool land) {
        return rules::clutter_factor(sea, environment.rain_clutter,
            !land || environment.land_clutter == 0 ? 0 : environment.land_clutter + (on_surface_column ? 0 : 3),
            radar.generation);
    };
    const double surface_clutter = clutter(surface_column
        ? rules::surface_search_sea_clutter(environment.sea_state)
        : rules::sea_clutter(environment.sea_state), surface_column, true);
    // What weakens the echo comes first. Then the set's maximum cuts off what is left, and the horizon after that.
    double noise = 1.0;
    if (environment.jamming_noise > 0.0) // GR-123.
        noise = std::pow(1.0 + environment.jamming_noise * std::pow(environment.noise_per_generation, std::max(radar.generation, 1) - 3), -0.25);
    if (environment.chaff_between) noise *= airborne_target && radar.generation >= environment.sees_through_chaff_from ? environment.through_chaff_share : 0.0;
    const auto shown = [&](double echo_nm, double maximum_nm) {
        return std::min(environment.radar_range(echo_nm * noise * environment.radar_terrain), maximum_nm);
    };
    const double echo = airborne_target
        ? (radar.air_search && environment.target_altitude_m <= radar.air_ceiling_m ? radar.air_detection_nm[signature] : 0.0)
        : radar.surface_detection_nm[signature];
    if (airborne_target) {
        const int sea = !environment.target_very_low ? 0 : rules::sea_clutter(environment.sea_state) *
            (airborne_radar || radar.low_altitude_search ? 1 : 2);
        reach.envelope_nm = shown(echo * clutter(sea, false, environment.target_low), radar.air_maximum_nm);
        if (environment.target_very_low && radar.surface_search)
            reach.envelope_nm = std::max(reach.envelope_nm, shown(radar.surface_detection_nm[signature] *
                rules::SURFACE_SEARCH_VERY_LOW_SCALE * surface_clutter, radar.surface_maximum_nm));
    } else {
        reach.envelope_nm = shown(echo * surface_clutter, radar.surface_maximum_nm);
    }
    reach.horizon_nm = environment.radar_horizon(
        (radar.surface_search || radar.low_altitude_search) &&
        (!airborne_target || environment.target_very_low), radar.targeting);
    return reach;
}

template<class Observer, class Target>
std::optional<RadarObservation> detect(
        const Observer& sensor, const Target& target, const RadarSensorRuntime& radar,
        double d, double sim_time, const GameDetectionEnvironment& environment,
        const sensor_common::Pair& pair) {
    if (!due(pair, radar)) return std::nullopt;
    namespace rules = game_radar_altitude;
    if (std::abs(environment.relative_bearing_deg) > radar.arc_deg / 2.0) return std::nullopt;
    size_t signature = static_cast<size_t>(target.radar_signature);
    if (pair.airborne || environment.target_domain == OperatingDomain::Surface)
        signature -= std::min(signature, static_cast<size_t>(environment.radar_size_step));
    // Harpoon V 5.2.2: a mast is a stealthy-sized target, lost in a rough sea.
    if (environment.target_domain == OperatingDomain::Periscope) {
        if (environment.sea_state > game_radar_altitude::MAX_MAST_DETECTION_SEA_STATE) return std::nullopt;
        // Raised for a whole Tactical Turn, it is an ordinary contact of that size.
        signature = target.vertical.em_mast_deployed && target.vertical.snorkel_deployed ? 3 : 4; // Two masts look larger.
    }
    const bool fleeting_mast = environment.target_domain == OperatingDomain::Periscope &&
        target.vertical.mast_exposed_sec < rules::TACTICAL_TURN_SEC;
    const auto reach = reach_in(radar, signature, pair.airborne, environment);
    const double envelope = reach.envelope_nm, horizon = reach.horizon_nm;
    const double eligible_range = std::min(envelope, horizon);
    // Power depends on slant range; the horizon is measured along the surface.
    const double slant = rules::slant_range_nm(d, environment.height_difference_m);
    if (eligible_range <= 0.0 || d > horizon + 1e-9 || slant > envelope + 1e-9)
        return std::nullopt;

    // 5.2.1: inside its range a radar always sees a ship. A briefly raised mast
    // is found with a fixed chance per Tactical Turn. Air contacts keep the
    // provisional range curve.
    const double detection_probability = pair.airborne
        ? game_radar_detection_probability(std::min(slant, eligible_range), eligible_range)
        : fleeting_mast ? rules::per_scan_chance(radar.isar ? rules::ISAR_PERISCOPE_TURN_CHANCE
            : rules::PERISCOPE_TURN_CHANCE, radar.scan_interval_sec) : 1.0;
    const double detection_roll = game_radar_detection_roll(
        target.id, sensor.id, radar.sensor_id,
        sensor_common::scheduled_scan_time(radar, sim_time));
    if (detection_roll >= detection_probability) return std::nullopt;

    // Every radar that succeeds contributes its own event.
    // Measurement noise is keyed to this sensor, not to the
    // selected fused-track reporter.
    const double true_bearing = geo::bearing(sensor, target);
    // Independent errors for every scan, so repeated looks really do average
    // out, but reproducible for the same target, platform, sensor and scan.
    const auto uniform_error = [&](uint32_t salt, double limit) {
        return limit * (2.0 * game_radar_detection_roll(target.id, sensor.id,
            radar.sensor_id ^ static_cast<int>(salt), sensor_common::scheduled_scan_time(radar, sim_time)) - 1.0);
    };
    const double range_error_nm = uniform_error(0x10000000u, 0.2);
    const double bearing_error_deg = uniform_error(0x08000000u, 0.2);
    RadarObservation observation{};
    observation.observer_id = sensor.id;
    observation.sensor_id = radar.sensor_id;
    observation.low_altitude_mode = pair.airborne && radar.air_search && std::isfinite(radar.air_ceiling_m);
    observation.time_sec = sim_time;
    observation.observer_lon = sensor.lon;
    observation.observer_lat = sensor.lat;
    observation.measured_range_nm = std::max(0.0, d + range_error_nm);
    observation.measured_bearing_deg = std::fmod(
        true_bearing + bearing_error_deg + 360.0, 360.0);
    observation.detection_probability = detection_probability;
    observation.detection_roll = detection_roll;
    if (radar.height_finding && pair.airborne && target.vertical.altitude_m) {
        observation.height_error_m = game_radar_altitude::height_error_limit_m(slant);
        observation.measured_height_m = std::max(0.0, *target.vertical.altitude_m +
            uniform_error(0x04000000u, observation.height_error_m));
    }
    return observation;
}

// ---- From the database and the scenario ----

// Fits a radar of the sensor database to a unit.
void fit(Entity& unit, int ship_id, const nlohmann::json& fitted, const nlohmann::json& sensor);
// The EMCON a scenario starts a unit with.
void start_emcon(Entity& unit, const nlohmann::json& emcon, const std::string& name);

} // namespace radar_sensor
