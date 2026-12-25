#pragma once

#include "game_radar_altitude.hpp"
#include "game_visual.hpp"
#include "game_sensor_availability.hpp"
#include "game_sensor_environment.hpp"
#include "game_esm.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

// GR-014 2.3: existing abstract gameplay detection and observation generation.
// The module reads environmental and availability outputs; it does not own
// platform state, sensor cadence, contact history, fusion or presentation.
enum class RadarSignature : uint8_t { Large = 0, Medium = 1, Small = 2, VerySmall = 3, Stealthy = 4 };

// GR-013 Step 2: target acoustic characteristics. Enum values match the
// Harpoon V additive modifier scale; Unknown is an explicit sentinel.
enum class PassiveAcousticNoiseClass : int8_t { ExtremelyQuiet=-6, VeryQuiet=-3, Quiet=0, Noisy=3, Loud=6, Unknown=127 };
enum class ActiveAcousticTargetStrengthClass : int8_t { VerySmall=-1, Small=1, Medium=2, Large=3, Unknown=127 };
enum class AcousticPropulsionType : uint8_t { Unknown=0, Diesel=1, DieselElectric=2, GasTurbine=3, SteamTurbine=4, Nuclear=5, Combined=6, Other=7 };
enum class AcousticDataQuality : uint8_t { Unknown=0, Estimated=1, SourceVerified=2 };

inline int harpoon_v_passive_noise_modifier(PassiveAcousticNoiseClass value) {
    return value == PassiveAcousticNoiseClass::Unknown ? 127 : static_cast<int>(value);
}
inline int harpoon_v_active_target_strength_modifier(ActiveAcousticTargetStrengthClass value) {
    return value == ActiveAcousticTargetStrengthClass::Unknown ? 127 : static_cast<int>(value);
}
inline PassiveAcousticNoiseClass passive_acoustic_noise_class_from_string(const std::string& v) {
    if(v=="extremely_quiet") return PassiveAcousticNoiseClass::ExtremelyQuiet;
    if(v=="very_quiet") return PassiveAcousticNoiseClass::VeryQuiet;
    if(v=="quiet") return PassiveAcousticNoiseClass::Quiet;
    if(v=="noisy") return PassiveAcousticNoiseClass::Noisy;
    if(v=="loud") return PassiveAcousticNoiseClass::Loud;
    if(v=="unknown") return PassiveAcousticNoiseClass::Unknown;
    throw std::runtime_error("invalid acoustic passive_noise_class: "+v);
}
inline ActiveAcousticTargetStrengthClass active_acoustic_target_strength_from_string(const std::string& v) {
    if(v=="very_small") return ActiveAcousticTargetStrengthClass::VerySmall;
    if(v=="small") return ActiveAcousticTargetStrengthClass::Small;
    if(v=="medium") return ActiveAcousticTargetStrengthClass::Medium;
    if(v=="large") return ActiveAcousticTargetStrengthClass::Large;
    if(v=="unknown") return ActiveAcousticTargetStrengthClass::Unknown;
    throw std::runtime_error("invalid acoustic active_target_strength_class: "+v);
}
inline AcousticPropulsionType acoustic_propulsion_type_from_string(const std::string& v) {
    if(v=="diesel") return AcousticPropulsionType::Diesel;
    if(v=="diesel_electric") return AcousticPropulsionType::DieselElectric;
    if(v=="gas_turbine") return AcousticPropulsionType::GasTurbine;
    if(v=="steam_turbine") return AcousticPropulsionType::SteamTurbine;
    if(v=="nuclear") return AcousticPropulsionType::Nuclear;
    if(v=="combined") return AcousticPropulsionType::Combined;
    if(v=="other") return AcousticPropulsionType::Other;
    if(v=="unknown") return AcousticPropulsionType::Unknown;
    throw std::runtime_error("invalid acoustic propulsion_type: "+v);
}
inline AcousticDataQuality acoustic_data_quality_from_string(const std::string& v) {
    if(v=="estimated") return AcousticDataQuality::Estimated;
    if(v=="source_verified") return AcousticDataQuality::SourceVerified;
    if(v=="unknown") return AcousticDataQuality::Unknown;
    throw std::runtime_error("invalid acoustic data_quality: "+v);
}


// One successful, sensor-specific radar observation. Server-side only; the
// contact protocol continues to publish one fused contact per target.
struct RadarObservation {
    uint32_t observer_id = 0;
    int sensor_id = 0;
    double time_sec = 0.0;
    double observer_x_nm = 0.0;
    double observer_y_nm = 0.0;
    double measured_range_nm = 0.0;
    double measured_bearing_deg = 0.0;
    // Provisional one-sigma measurement errors; replace only with validated data.
    // They match evaluate_radar()'s uniform errors of up to 0.2 nm and 0.2 deg.
    double range_sigma_nm = 0.12;
    double bearing_sigma_deg = 0.12;
    double detection_probability = 0.0;
    double detection_roll = 0.0;
    std::optional<double> measured_height_m; // 3D radars only.
    double height_error_m = 0.0;
};

enum class SonarObservationKind : uint8_t { Presence = 0, Bearing = 1, BearingRange = 2, ActiveEcho = 3, AcousticIntercept = 4 };

// One successful sonar observation, retained as evidence rather than truth.
// A presence-only observation deliberately carries no fabricated bearing or
// position. Acoustic intercepts describe an emission, not an echo from a target.
struct SonarObservation {
    uint32_t observer_id = 0;
    int sensor_id = 0;
    double time_sec = 0.0;
    SonarObservationKind kind = SonarObservationKind::Presence;
    double observer_x_nm = 0.0;
    double observer_y_nm = 0.0;
    double measured_bearing_deg = 0.0;
    double measured_range_nm = 0.0;
    double bearing_sigma_deg = 0.0;
    double range_sigma_nm = 0.0;
    bool sharing_eligible = true;
    double detection_probability = 0.0;
    double detection_roll = 0.0;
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

// Stable per-target/per-platform/per-sensor/per-scan roll. This prevents loop
// ordering or another sensor's presence from changing a sensor's outcome.
inline double game_radar_detection_roll(uint32_t target_id, uint32_t observer_id,
                                        int sensor_id, double time_sec) {
    const uint64_t scan_millis = static_cast<uint64_t>(std::max(0.0, std::floor(time_sec * 1000.0 + 0.5)));
    uint64_t x = (static_cast<uint64_t>(target_id) << 32) ^ observer_id;
    x ^= static_cast<uint64_t>(static_cast<uint32_t>(sensor_id)) * 0x9e3779b97f4a7c15ULL;
    x ^= scan_millis + 0x9e3779b97f4a7c15ULL;
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return static_cast<double>(x >> 11) * (1.0 / 9007199254740992.0);
}

// GR-013 Step 3: provisional game-only passive-sonar modifiers. The catalogue
// maximum is an upper bound; target radiated noise and operating state scale
// the effective search envelope inside it. These values are deliberately not presented
// as calibrated Harpoon V equipment performance.
template<class Target>
inline double game_passive_sonar_target_noise_factor(const Target& target) {
    double factor = 0.0;
    switch (target.passive_acoustic_noise_class) {
        case PassiveAcousticNoiseClass::ExtremelyQuiet: factor = 0.40; break;
        case PassiveAcousticNoiseClass::VeryQuiet: factor = 0.65; break;
        case PassiveAcousticNoiseClass::Quiet: factor = 0.85; break;
        case PassiveAcousticNoiseClass::Noisy: factor = 1.25; break;
        case PassiveAcousticNoiseClass::Loud: factor = 1.60; break;
        case PassiveAcousticNoiseClass::Unknown: return 0.0;
    }
    // Speed is an operating-state contribution, not a static platform signature.
    if (target.speed_kts > 20.0) factor *= 1.50;
    else if (target.speed_kts > 15.0) factor *= 1.30;
    else if (target.speed_kts > 10.0) factor *= 1.15;
    else if (target.speed_kts > 5.0) factor *= 1.05;
    else factor *= 0.90;
    if (target.acoustic_ultra_quiet) factor *= 0.50;
    if (target.acoustic_cavitating) factor *= 1.50;
    return std::clamp(factor, 0.10, 3.0);
}

template<class Target>
inline double game_passive_sonar_detection_probability(
    double range_nm, double nominal_range_nm, const Target& target, double layer_factor = 1.0) {
    if (!std::isfinite(range_nm) || !std::isfinite(nominal_range_nm) ||
        range_nm < 0.0 || nominal_range_nm <= 0.0)
        return 0.0;
    // The source/catalogue maximum is a hard upper bound: a loud target is
    // easier to hear inside it but never extends it.
    if (range_nm > nominal_range_nm) return 0.0;
    const double factor = game_passive_sonar_target_noise_factor(target) * layer_factor;
    if (!std::isfinite(factor) || factor <= 0.0) return 0.0;
    // Noise scales the envelope, not the per-scan chance. Scans repeat every
    // few seconds, so a chance-only modifier would let even a very quiet
    // target be heard at maximum range within a minute or two.
    // Curve: 75% at the effective edge, tending to 100% at zero range.
    return game_radar_detection_probability(range_nm, nominal_range_nm * factor);
}

inline double game_sonar_detection_roll(uint32_t target_id, uint32_t observer_id,
                                        int sensor_id, double time_sec) {
    return game_radar_detection_roll(target_id, observer_id,
        sensor_id ^ static_cast<int>(0x40000000u), time_sec);
}

template<class Target>
inline double game_active_sonar_detection_probability(double range_nm,
    double nominal_range_nm, const Target& target) {
    if (!std::isfinite(range_nm) || !std::isfinite(nominal_range_nm) ||
        range_nm < 0.0 || nominal_range_nm <= 0.0 || range_nm > nominal_range_nm) return 0.0;
    const int modifier = harpoon_v_active_target_strength_modifier(target.active_acoustic_target_strength_class);
    if (modifier == 127) return 0.0;
    // Provisional gameplay factors preserve target-strength class ordering; not a physical sonar equation.
    double factor = 0.0;
    switch (target.active_acoustic_target_strength_class) {
        case ActiveAcousticTargetStrengthClass::VerySmall: factor = 0.55; break;
        case ActiveAcousticTargetStrengthClass::Small: factor = 0.75; break;
        case ActiveAcousticTargetStrengthClass::Medium: factor = 0.90; break;
        case ActiveAcousticTargetStrengthClass::Large: factor = 1.00; break;
        case ActiveAcousticTargetStrengthClass::Unknown: return 0.0;
    }
    const double ratio = std::clamp(range_nm / nominal_range_nm, 0.0, 1.0);
    return std::clamp((1.0 - 0.25 * ratio * ratio) * factor, 0.0, 1.0);
}
inline double game_active_sonar_detection_roll(uint32_t target_id, uint32_t observer_id,
    int sensor_id, double time_sec) {
    return game_sonar_detection_roll(target_id, observer_id,
        sensor_id ^ static_cast<int>(0x20000000u), time_sec);
}


// GR-016: one successful sighting. `recognized` means the observer was close
// enough to make out which platform it is. The name itself is not stored here.
struct VisualObservation {
    uint32_t observer_id = 0;
    int sensor_id = 0;
    double time_sec = 0.0;
    double observer_x_nm = 0.0;
    double observer_y_nm = 0.0;
    double measured_bearing_deg = 0.0;
    double measured_range_nm = 0.0; // Estimated by eye.
    double bearing_sigma_deg = 0.0;
    double range_sigma_nm = 0.0;
    bool airborne = false;
    bool recognized = false;
    double detection_probability = 0.0;
    double detection_roll = 0.0;
};

// A ping travels one way to an intercept receiver but there and back to the
// sonar that sent it, so it is heard well beyond that sonar's own reach.
inline constexpr double GAME_ACOUSTIC_INTERCEPT_ADVANTAGE = 2.0;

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
};

// A due scan's deterministic roll/measurement key uses its scheduled boundary,
// not the later tick timestamp that noticed the scan was due. This keeps scan
// outcomes stable under real-time tick jitter; observation timestamps remain
// the actual processing time.
template<class Sensor>
inline double scheduled_scan_time(const Sensor& sensor, double fallback_sec) {
    return sensor.scheduled_scan_sec >= 0.0
        ? sensor.scheduled_scan_sec : fallback_sec;
}

// These functions consume read-only inputs and the current simulation time.
// Availability is checked before entering each existing detection algorithm.
template<class Observer, class Target>
std::optional<RadarObservation> evaluate_radar(
        const Observer& sensor, const Target& target, const RadarSensorRuntime& radar,
        double d, double sim_time, const GameDetectionEnvironment& environment,
        const game_sensor_availability::Pair& pair_availability) {
    if (!pair_availability.radar_due(radar)) return std::nullopt;
    namespace rules = game_radar_altitude;
    if (std::abs(environment.relative_bearing_deg) > radar.arc_deg / 2.0) return std::nullopt;
    size_t signature = static_cast<size_t>(target.radar_signature);
    if (pair_availability.airborne)
        signature -= std::min(signature, static_cast<size_t>(environment.radar_size_step));
    // Harpoon V 5.2.2: a mast is a stealthy-sized target, lost in a rough sea.
    if (environment.target_domain == OperatingDomain::Periscope) {
        if (environment.sea_state > game_radar_altitude::MAX_MAST_DETECTION_SEA_STATE) return std::nullopt;
        // Raised for a whole Tactical Turn, it is an ordinary contact of that size.
        signature = 4;
    }
    const bool fleeting_mast = environment.target_domain == OperatingDomain::Periscope &&
        target.vertical.mast_exposed_sec < rules::TACTICAL_TURN_SEC;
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
    // Availability selected the role; detection applies the
    // existing game envelope and environmental modifiers.
    double envelope = pair_availability.airborne
        ? (radar.air_search ? radar.air_detection_nm[signature] : 0.0)
        : radar.surface_detection_nm[signature];
    if (pair_availability.airborne) {
        const int sea = !environment.target_very_low ? 0 : rules::sea_clutter(environment.sea_state) *
            (airborne_radar || radar.low_altitude_search ? 1 : 2);
        envelope *= clutter(sea, false, environment.target_low);
        if (environment.target_very_low && radar.surface_search)
            envelope = std::max(envelope, radar.surface_detection_nm[signature] *
                rules::SURFACE_SEARCH_VERY_LOW_SCALE * surface_clutter);
    } else {
        envelope *= surface_clutter;
    }
    envelope = environment.radar_range(envelope * environment.radar_terrain);
    const double horizon = environment.radar_horizon(
        (radar.surface_search || radar.low_altitude_search) &&
        (!pair_availability.airborne || environment.target_very_low));
    const double eligible_range = std::min(envelope, horizon);
    // Power depends on slant range; the horizon is measured along the surface.
    const double slant = rules::slant_range_nm(d, environment.height_difference_m);
    if (eligible_range <= 0.0 || d > horizon + 1e-9 || slant > envelope + 1e-9)
        return std::nullopt;

    // 5.2.1: inside its range a radar always sees a ship. A briefly raised mast
    // is found with a fixed chance per Tactical Turn. Air contacts keep the
    // provisional range curve.
    const double detection_probability = pair_availability.airborne
        ? game_radar_detection_probability(std::min(slant, eligible_range), eligible_range)
        : fleeting_mast ? rules::per_scan_chance(radar.isar ? rules::ISAR_PERISCOPE_TURN_CHANCE
            : rules::PERISCOPE_TURN_CHANCE, radar.scan_interval_sec) : 1.0;
    const double detection_roll = game_radar_detection_roll(
        target.id, sensor.id, radar.sensor_id,
        scheduled_scan_time(radar, sim_time));
    if (detection_roll >= detection_probability) return std::nullopt;

    // Every radar that succeeds contributes its own event.
    // Measurement noise is keyed to this sensor, not to the
    // selected fused-track reporter.
    const double dx = target.x_nm - sensor.x_nm;
    const double dy = target.y_nm - sensor.y_nm;
    const double true_bearing = std::fmod(
        std::atan2(dx, dy) * 180.0 / 3.14159265358979323846 + 360.0,
        360.0);
    // Independent errors for every scan, so repeated looks really do average
    // out, but reproducible for the same target, platform, sensor and scan.
    const auto uniform_error = [&](uint32_t salt, double limit) {
        return limit * (2.0 * game_radar_detection_roll(target.id, sensor.id,
            radar.sensor_id ^ static_cast<int>(salt), scheduled_scan_time(radar, sim_time)) - 1.0);
    };
    const double range_error_nm = uniform_error(0x10000000u, 0.2);
    const double bearing_error_deg = uniform_error(0x08000000u, 0.2);
    RadarObservation observation{};
    observation.observer_id = sensor.id;
    observation.sensor_id = radar.sensor_id;
    observation.time_sec = sim_time;
    observation.observer_x_nm = sensor.x_nm;
    observation.observer_y_nm = sensor.y_nm;
    observation.measured_range_nm = std::max(0.0, d + range_error_nm);
    observation.measured_bearing_deg = std::fmod(
        true_bearing + bearing_error_deg + 360.0, 360.0);
    observation.detection_probability = detection_probability;
    observation.detection_roll = detection_roll;
    if (radar.height_finding && pair_availability.airborne && target.vertical.altitude_m) {
        observation.height_error_m = game_radar_altitude::height_error_limit_m(slant);
        observation.measured_height_m = std::max(0.0, *target.vertical.altitude_m +
            uniform_error(0x04000000u, observation.height_error_m));
    }
    return observation;
}

// GR-018 stage 3: how the thermal layer changes a sonar's reach.
template<class Observer, class Target>
double acoustic_layer_factor(const Observer& sensor, const Target& target, AcousticBand band,
        bool streamed, const GameDetectionEnvironment& environment) {
    namespace layer = game_acoustic_layer;
    return layer::range_factor(layer::modifier(environment.thermal_layer, band,
        layer::array_depth_m(environment.thermal_layer, streamed, sensor.is_submarine, sensor.vertical.depth_m),
        target.vertical.depth_m));
}

template<class Observer, class Target>
std::optional<SonarObservation> evaluate_passive_sonar(
        const Observer& sensor, const Target& target, const SonarSensorRuntime& sonar,
        double d, double sim_time, const GameDetectionEnvironment& environment,
        const game_sensor_availability::Pair& pair_availability) {
    if (!pair_availability.passive_sonar_due(sonar)) return std::nullopt;
    const double probability = game_passive_sonar_detection_probability(
        d, sonar.passive_range_nm, target, acoustic_layer_factor(sensor, target, sonar.band,
            sonar_streamed(sonar.array_type), environment));
    if (probability <= 0.0) return std::nullopt;
    const double scan_time = scheduled_scan_time(sonar, sim_time);
    const double roll = game_sonar_detection_roll(
        target.id, sensor.id, sonar.sensor_id, scan_time);
    if (roll >= probability) return std::nullopt;

    const double true_bearing = std::fmod(
        std::atan2(target.x_nm - sensor.x_nm,
                   target.y_nm - sensor.y_nm) / game_esm::rad + 360.0,
        360.0);
    const uint64_t noise_key =
        (static_cast<uint64_t>(target.id) << 32) ^
        (static_cast<uint64_t>(sensor.id) << 16) ^
        static_cast<uint32_t>(sonar.sensor_id) ^
        static_cast<uint64_t>(std::floor(scan_time * 1000.0 + 0.5));
    const double bearing_error =
        (static_cast<int>(noise_key % 5u) - 2) *
        sonar.bearing_error_deg * 0.5;
    SonarObservation observation{};
    observation.observer_id = sensor.id;
    observation.sensor_id = sonar.sensor_id;
    observation.time_sec = sim_time;
    observation.kind = sonar.can_range_passively
        ? SonarObservationKind::BearingRange
        : SonarObservationKind::Bearing;
    observation.observer_x_nm = sensor.x_nm;
    observation.observer_y_nm = sensor.y_nm;
    observation.measured_bearing_deg = std::fmod(
        true_bearing + bearing_error + 360.0, 360.0);
    observation.bearing_sigma_deg = sonar.bearing_error_deg;
    if (sonar.can_range_passively) {
        const double range_error =
            (static_cast<int>((noise_key / 5u) % 5u) - 2) * 0.1;
        observation.measured_range_nm = std::max(0.0, d + range_error);
        observation.range_sigma_nm = 0.20;
    }
    observation.sharing_eligible = true;
    observation.detection_probability = probability;
    observation.detection_roll = roll;
    return observation;
}

template<class Observer, class Target>
std::optional<SonarObservation> evaluate_active_sonar(
        const Observer& sensor, const Target& target, const SonarSensorRuntime& sonar,
        double d, double sim_time, const GameDetectionEnvironment& environment,
        const game_sensor_availability::Pair& pair_availability) {
    if (!pair_availability.active_sonar_due(sonar)) return std::nullopt;
    const double probability = game_active_sonar_detection_probability(d,
        // The catalogue maximum stays an upper bound, as for passive search.
        sonar.active_range_nm * std::min(1.0, acoustic_layer_factor(sensor, target, sonar.band,
            sonar_streamed(sonar.array_type), environment)), target);
    if (probability <= 0.0) return std::nullopt;
    const double scan_time = sonar.active_scheduled_scan_sec >= 0.0
        ? sonar.active_scheduled_scan_sec : sim_time;
    const double roll = game_active_sonar_detection_roll(target.id, sensor.id, sonar.sensor_id, scan_time);
    if (roll >= probability) return std::nullopt;
    const double true_bearing = std::fmod(
        std::atan2(target.x_nm - sensor.x_nm, target.y_nm - sensor.y_nm) /
            game_esm::rad + 360.0, 360.0);
    const uint64_t key = (static_cast<uint64_t>(target.id) << 32) ^
        (static_cast<uint64_t>(sensor.id) << 16) ^ static_cast<uint32_t>(sonar.sensor_id) ^
        static_cast<uint64_t>(std::floor(scan_time * 1000.0 + 0.5)) ^ 0xA5A5A5A55A5A5A5Aull;
    SonarObservation observation{};
    observation.observer_id = sensor.id; observation.sensor_id = sonar.sensor_id;
    observation.time_sec = sim_time; observation.kind = SonarObservationKind::ActiveEcho;
    observation.observer_x_nm = sensor.x_nm; observation.observer_y_nm = sensor.y_nm;
    observation.measured_bearing_deg = std::fmod(true_bearing +
        (static_cast<int>(key % 5u) - 2) * sonar.bearing_error_deg * 0.5 + 360.0, 360.0);
    observation.bearing_sigma_deg = sonar.bearing_error_deg;
    observation.range_sigma_nm = std::max(0.25, d * 0.01);
    observation.measured_range_nm = std::max(0.0, d +
        (static_cast<int>((key / 5u) % 5u) - 2) * observation.range_sigma_nm * 0.5);
    observation.sharing_eligible = true;
    observation.detection_probability = probability; observation.detection_roll = roll;
    return observation;
}

template<class Observer, class Target>
double true_bearing_deg(const Observer& sensor, const Target& target) {
    return std::fmod(std::atan2(target.x_nm - sensor.x_nm, target.y_nm - sensor.y_nm) /
        game_esm::rad + 360.0, 360.0);
}

// GR-013: passive bearing on another platform's active sonar transmission.
// It gives no range, domain or identity.
template<class Observer, class Target>
std::optional<SonarObservation> evaluate_acoustic_intercept(
        const Observer& sensor, const Target& target, const SonarSensorRuntime& receiver,
        const std::vector<ActiveSonarEmitter>& emissions, double d, double sim_time,
        const GameDetectionEnvironment& environment,
        const game_sensor_availability::Pair& pair_availability) {
    if (!pair_availability.acoustic_intercept_due(receiver)) return std::nullopt;
    double reach = 0.0;
    for (const auto& emission : emissions)
        if (emission.emitter_id == target.id)
            reach = std::max(reach, emission.active_range_nm * GAME_ACOUSTIC_INTERCEPT_ADVANTAGE *
                acoustic_layer_factor(target, sensor, emission.band, emission.streamed, environment));
    const double probability = game_radar_detection_probability(
        d, std::min(reach, receiver.passive_range_nm));
    if (probability <= 0.0) return std::nullopt;
    const double scan_time = scheduled_scan_time(receiver, sim_time);
    const auto draw = [&](uint32_t salt) {
        return game_radar_detection_roll(target.id, sensor.id,
            receiver.sensor_id ^ static_cast<int>(salt), scan_time);
    };
    const double roll = draw(0x50000000u);
    if (roll >= probability) return std::nullopt;
    SonarObservation observation{};
    observation.observer_id = sensor.id;
    observation.sensor_id = receiver.sensor_id;
    observation.time_sec = sim_time;
    observation.kind = SonarObservationKind::AcousticIntercept;
    observation.observer_x_nm = sensor.x_nm;
    observation.observer_y_nm = sensor.y_nm;
    observation.measured_bearing_deg = std::fmod(true_bearing_deg(sensor, target) +
        receiver.bearing_error_deg * (2.0 * draw(0x48000000u) - 1.0) + 360.0, 360.0);
    observation.bearing_sigma_deg = receiver.bearing_error_deg;
    observation.sharing_eligible = true;
    observation.detection_probability = probability;
    observation.detection_roll = roll;
    return observation;
}

// GR-016: sighting by a lookout or a fitted optic.
template<class Observer, class Target>
std::optional<VisualObservation> evaluate_visual(
        const Observer& sensor, const Target& target, const VisualSensorRuntime& visual,
        double d, double sim_time, const GameDetectionEnvironment& environment,
        const game_sensor_availability::Pair& pair_availability) {
    if (!visual.scan_due || !pair_availability.visual_path) return std::nullopt;
    namespace sight = game_visual;
    const bool from_air = environment.observer_domain == OperatingDomain::Air;
    const int eye = environment.observer_domain == OperatingDomain::Periscope ? sight::PERISCOPE : sensor.visual_size();
    const double visibility = environment.visibility_percent, kyd = d / sight::NM_PER_KYD;
    const auto sighting_range = [&](int size) {
        return from_air ? sight::air_to_surface_kyd(size, visibility)
            : sight::surface_to_surface_kyd(eye, size, visibility);
    };
    const bool mast_only = environment.target_domain == OperatingDomain::Periscope && !environment.submarine_hull;
    double reach = pair_availability.airborne
        ? sight::to_aircraft_kyd(target.radar_signature <= RadarSignature::Medium, visibility) * environment.visual_group
        : sighting_range(mast_only ? sight::PERISCOPE : target.visual_size());
    if (visual.max_range_nm > 0.0) reach = std::min(reach, visual.max_range_nm / sight::NM_PER_KYD);
    if (kyd > reach || d > environment.visual_horizon_nm) return std::nullopt;
    // One throw decides each Tactical Turn for the whole platform, so a closing
    // target is seen when it comes inside the range that throw allows. Contact,
    // once made, is kept until the target leaves sighting range.
    const double probability = environment.visually_held || kyd < 0.3 ? 1.0
        : mast_only ? std::clamp(sight::periscope_chance(environment.sea_state, target.speed_kts >= 5.0,
              target.vertical.mast_exposed_sec >= game_radar_altitude::TACTICAL_TURN_SEC) + environment.sight_bonus, 0.0, 1.0)
        : sight::detection_chance(kyd, reach, environment.sight_bonus);
    if (mast_only && environment.sea_state > 6) return std::nullopt;
    const double scan_time = scheduled_scan_time(visual, sim_time);
    const auto draw = [&](uint32_t salt) {
        return game_radar_detection_roll(target.id, sensor.id,
            visual.sensor_id ^ static_cast<int>(salt), scan_time);
    };
    const auto turn_draw = [&](int salt) {
        constexpr double turn = game_radar_altitude::TACTICAL_TURN_SEC;
        const double offset = turn * game_radar_detection_roll(target.id, sensor.id, salt, -1.0);
        return game_radar_detection_roll(target.id, sensor.id, salt, 2.0e6 + std::floor((scan_time + offset) / turn));
    };
    const double roll = turn_draw(0x30000000);
    if (roll >= probability) return std::nullopt;
    VisualObservation observation{};
    observation.observer_id = sensor.id;
    observation.sensor_id = visual.sensor_id;
    observation.time_sec = sim_time;
    observation.observer_x_nm = sensor.x_nm;
    observation.observer_y_nm = sensor.y_nm;
    observation.bearing_sigma_deg = 1.0;
    observation.range_sigma_nm = std::max(0.2, d * 0.15);
    // Uniform errors with the stated one-sigma value.
    constexpr double UNIFORM_LIMIT = 1.7320508075688772;
    observation.measured_bearing_deg = std::fmod(true_bearing_deg(sensor, target) +
        observation.bearing_sigma_deg * UNIFORM_LIMIT * (2.0 * draw(0x31000000u) - 1.0) + 360.0, 360.0);
    observation.measured_range_nm = std::max(0.0, d +
        observation.range_sigma_nm * UNIFORM_LIMIT * (2.0 * draw(0x32000000u) - 1.0));
    observation.airborne = pair_availability.airborne;
    // A missile in flight or a bare mast offers nothing to identify it by. At
    // night a class needs illumination or night vision. The table is for ships;
    // aircraft are named once inside the range where sighting is certain.
    observation.recognized = !target.is_missile && !mast_only && (!environment.night || visual.night_vision) &&
        (pair_availability.airborne ? kyd <= sight::chance_ranges_kyd(reach)[0]
            : sight::class_identified(turn_draw(0x33000000), kyd, reach,
                from_air || kyd <= sight::horizon_kyd(eye), visibility, visual.night_vision));
    observation.detection_probability = probability;
    observation.detection_roll = roll;
    return observation;
}

template<class Observer, class Target>
std::optional<game_esm::Bearing> evaluate_esm(
        const Observer& sensor, const Target& target, const ESMReceiverRuntime& receiver,
        const std::vector<ActiveEmitter>& signals, double d, double sim_time,
        const GameDetectionEnvironment& environment,
        const game_sensor_availability::Pair& pair_availability,
        bool* missed_roll = nullptr) {
    if (missed_roll) *missed_roll = false;
    if (!pair_availability.esm_path || !receiver.scan_due || signals.empty() || d <= 0)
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
            environment.radar_horizon(true) * std::max(0.0, game_esm::horizon_factor(receiver.generation) +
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
    const double scan_time = scheduled_scan_time(receiver, sim_time);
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
    if (!receiver.warning_only || receiver.generation >= game_esm::Generation::Standard)
        std::snprintf(bearing.emitter.data(), bearing.emitter.size(), "%s", heard->name.c_str());
    bearing.detection_probability = detection_probability;
    bearing.detection_roll = detection_roll;
    return bearing;
}

// No state mutation, no selection of a primary report, and no fusion. The
// caller owns subsequent evidence storage and contact management.
template<class Observer, class Target>
PairDetections evaluate_pair(const Observer& sensor, const Target& target,
        double distance_nm, double now_sec, const GameDetectionEnvironment& environment,
        const game_sensor_availability::Pair& pair_availability,
        const game_sensor_availability::Phase& availability) {
    PairDetections result;
    for (size_t i = 0; i < sensor.radars.size(); ++i)
        if (auto hit = evaluate_radar(sensor, target, sensor.radars[i], distance_nm,
                now_sec, environment, pair_availability))
            result.radar.push_back({i, *hit});
    for (const auto& sonar : sensor.sonars)
        if (auto hit = evaluate_passive_sonar(sensor, target, sonar, distance_nm,
                now_sec, environment, pair_availability))
            result.passive_sonar.push_back(*hit);
    for (const auto& sonar : sensor.sonars)
        if (auto hit = evaluate_active_sonar(sensor, target, sonar, distance_nm,
                now_sec, environment, pair_availability))
            result.active_sonar.push_back(*hit);
    for (const auto& receiver : sensor.sonars)
        if (auto hit = evaluate_acoustic_intercept(sensor, target, receiver,
                availability.sonar_emissions, distance_nm, now_sec, environment, pair_availability))
            result.passive_sonar.push_back(*hit);
    for (const auto& visual : sensor.visual_sensors)
        if (auto hit = evaluate_visual(sensor, target, visual, distance_nm, now_sec,
                environment, pair_availability))
            result.visual.push_back(*hit);
    const auto signals = availability.radar_emissions.find(target.id);
    if (pair_availability.esm_path && signals != availability.radar_emissions.end() && distance_nm > 0.0)
        for (const auto& receiver : availability.receivers_for(sensor.id)) {
            bool missed_roll = false;
            if (auto hit = evaluate_esm(sensor, target, receiver, signals->second, distance_nm,
                    now_sec, environment, pair_availability, &missed_roll))
                result.esm.push_back(*hit);
            else if (missed_roll)
                result.esm_missed_receivers.push_back(receiver.sensor_id);
        }
    return result;
}

} // namespace game_sensor_detection
