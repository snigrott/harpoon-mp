#pragma once
// Sonar: passive, active and intercept. What a unit sounds like, when an array listens or
// pings, how far it reaches and what it finds. All sonar logic is here and in sonar.cpp; the
// tables are in sonar_rules.hpp and sonar_layers.hpp (GR-013, GR-022).

#include "common.hpp"
#include "esm_rules.hpp"
#include "sonar_layers.hpp"
#include "sonar_rules.hpp"
#include "visual_rules.hpp"
#include "game_unmanned.hpp"
#include "game_weapon_employment.hpp"
#include <array>
#include <cstdio>
#include <set>
#include <tuple>

struct Entity;

// GR-013 Step 2: target acoustic characteristics. Enum values match the
// Harpoon V additive modifier scale; Unknown is an explicit sentinel.
enum class PassiveAcousticNoiseClass : int8_t { ExtremelyQuiet=-6, VeryQuiet=-3, Quiet=0, Noisy=3, Loud=6, Unknown=127 };
enum class ActiveAcousticTargetStrengthClass : int8_t { VerySmall=-1, Small=1, Medium=2, Large=3, Unknown=127 };
enum class AcousticPropulsionType : uint8_t { Unknown=0, Diesel=1, DieselElectric=2, GasTurbine=3, SteamTurbine=4, Nuclear=5, Combined=6, Other=7 };
enum class AcousticDataQuality : uint8_t { Unknown=0, Estimated=1, SourceVerified=2 };

// GR-024: what a hull of this displacement shows to active sonar.
inline ActiveAcousticTargetStrengthClass echo_strength_for_hull(double displacement_t) {
    constexpr ActiveAcousticTargetStrengthClass by_class[6]{ActiveAcousticTargetStrengthClass::Large,
        ActiveAcousticTargetStrengthClass::Medium, ActiveAcousticTargetStrengthClass::Small,
        ActiveAcousticTargetStrengthClass::Small, ActiveAcousticTargetStrengthClass::VerySmall,
        ActiveAcousticTargetStrengthClass::VerySmall};
    return by_class[game_visual::size_class(displacement_t)];
}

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

struct ActiveSonarEmitter {
    uint32_t emitter_id = 0;
    Side side = Side::Neutral;
    int transmitter_sensor_id = 0;
    double active_range_nm = 0.0;
    bool surface_search = false;
    bool submarine_search = false;
    double emitted_at_sec = 0.0;
    AcousticBand band = AcousticBand::LMF;
    bool streamed = false;
    std::string name;
};

enum class SonarArrayType : uint8_t { Unknown = 0, Hull = 1, Towed = 2, Flank = 3, VariableDepth = 4, Dipping = 5, Sonobuoy = 6 };
inline bool sonar_streamed(SonarArrayType type) {
    return type == SonarArrayType::Towed || type == SonarArrayType::VariableDepth ||
        type == SonarArrayType::Dipping;
}
struct SonarBand {
    AcousticBand band = AcousticBand::LMF;
    double half_range_nm = 0.0;
};
struct SonarSensorRuntime {
    int sensor_id = 0;
    char name[48]{};
    bool active_capable = false;
    bool mode_overridden = false; // Set for this sonar alone; keeps its mode when the ship's orders change.
    bool passive_capable = false;
    double scan_interval_sec = 1.0; // Provisional game scheduling default.
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0;
    bool scan_due = false;
    bool schedule_unavailable = false;
    // GR-022: range in miles for a 50% chance before modifiers.
    double active_range_nm = 0.0;
    double passive_range_nm = 0.0;        // Best of the passive bands.
    std::vector<SonarBand> passive_bands; // Empty: `band` at passive_range_nm.
    int generation = 5;                   // Harpoon V sonar or intercept receiver generation.
    game_sonar::Mounting mounting = game_sonar::Mounting::AllRound;
    bool high_speed_array = false;
    bool array_ready = true;              // False while an array cannot be in the water.
    SonarArrayType array_type = SonarArrayType::Unknown;
    AcousticBand band = AcousticBand::LMF; // Transmitting band.
    double bearing_error_deg = 1.0; // Provisional until equipment data is validated.
    bool can_range_passively = false;
    bool surface_search = false;
    bool submarine_search = false;
    // Hears other platforms' active sonar; independent of the search roles.
    bool acoustic_intercept = false;
    // Sonar EMCON is independent of radar EMCON and belongs to each physical
    // sonar. Passive-capable arrays continue listening in every mode; this
    // state controls only active transmission and the sensor's scan eligibility.
    EmconMode operating_mode = EmconMode::Passive;
    double emcon_period_sec = 60.0;
    double emcon_duration_sec = 30.0;
    double emcon_elapsed_sec = 0.0;
    bool active_emitting = false;
    // Ping cadence is tracked separately from passive listening: a short
    // intermittent window may never coincide with the passive scan grid.
    bool active_scan_due = false;
    bool active_window_open = false;
    double last_active_scan_sec = -1.0;
    double active_scheduled_scan_sec = -1.0;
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
    double observer_lon = 0.0;
    double observer_lat = 0.0;
    double measured_bearing_deg = 0.0;
    double measured_range_nm = 0.0;
    double bearing_sigma_deg = 0.0;
    double range_sigma_nm = 0.0;
    bool sharing_eligible = true;
    double detection_probability = 0.0;
    double detection_roll = 0.0;
    // GR-022: what the operator worked out from the sound. Nothing here is
    // filled in beyond the level reached.
    int classification_level = 0; // 1 nature, 2 propulsion, 3 class.
    game_sonar::Nature nature = game_sonar::Nature::Unknown;
    AcousticPropulsionType propulsion = AcousticPropulsionType::Unknown;
    uint32_t buoy = 0;     // GR-110: the sonobuoy that heard it, for observer_id.
    bool magnetic = false; // GR-108: no echo, but a position like one.
    std::array<char, 48> emitter{}; // Intercepts: the sonar or its band.
};

inline double game_sonar_detection_roll(uint32_t target_id, uint32_t observer_id,
                                        int sensor_id, double time_sec) {
    return game_radar_detection_roll(target_id, observer_id,
        sensor_id ^ static_cast<int>(0x40000000u), time_sec);
}

namespace sonar_sensor {

// ---- When it listens and pings ----

inline bool transmitting(const SonarSensorRuntime& sonar) {
    return sonar.active_capable && sonar.active_emitting;
}

// An active array pings when its transmission window opens and then at its
// configured interval while transmitting. It never pings sooner than one
// interval after its previous ping, so toggling EMCON gains no extra scans.
inline void schedule_active_scan(SonarSensorRuntime& sonar, bool emitting, double now_sec) {
    sonar.active_scan_due = false;
    sonar.active_scheduled_scan_sec = -1.0;
    const double interval = sonar.scan_interval_sec;
    if (!(interval > 0.0) || !std::isfinite(interval)) {
        sonar.last_active_scan_sec = -1.0;
        return;
    }
    if (!emitting) {
        sonar.active_window_open = false;
        return;
    }
    const bool opened = !sonar.active_window_open;
    sonar.active_window_open = true;
    const double last = sonar.last_active_scan_sec;
    if (last >= 0.0 && now_sec + 1e-9 < last + interval) return;
    // Within one window use the exact boundary, stable under tick jitter.
    const double scheduled = last < 0.0 || opened ? now_sec
        : last + std::floor((now_sec - last + 1e-9) / interval) * interval;
    sonar.active_scan_due = true;
    sonar.active_scheduled_scan_sec = scheduled;
    sonar.last_active_scan_sec = scheduled;
}

// Once a tick: the pinging of intermittent arrays (GR-008).
template<class Platform>
void run_emcon(Platform& ship, double dt_sec) {
    for (auto& sonar : ship.sonars) {
        if (!sonar.active_capable || ship.damage.power_out ||
            sonar.operating_mode == EmconMode::Passive) {
            sonar.active_emitting = false;
            continue;
        }
        if (sonar.operating_mode == EmconMode::Active) {
            sonar.active_emitting = true;
            continue;
        }
        if (sonar.emcon_period_sec <= 0.0 ||
            sonar.emcon_duration_sec <= 0.0) {
            sonar.active_emitting = false;
            continue;
        }
        sonar.emcon_elapsed_sec += dt_sec;
        const double sonar_phase = std::fmod(
            sonar.emcon_elapsed_sec, sonar.emcon_period_sec);
        sonar.active_emitting = sonar_phase >=
            std::max(0.0, sonar.emcon_period_sec - sonar.emcon_duration_sec);
    }
}

// An order for the whole unit. Arrays set one by one keep that, unless it is for every one.
void order_emcon(Entity& ship, EmconMode mode, bool every_one);
// An order for one array.
void order_emcon(const Entity& ship, SonarSensorRuntime& sonar, EmconMode mode);

// A homing torpedo pings, which warns intercept receivers.
template<class Platform>
void prepare_seeker(const Platform& torpedo, double now_sec, std::vector<ActiveSonarEmitter>& emissions) {
    if (torpedo.alive && torpedo.pinging_torpedo())
        emissions.push_back({torpedo.id, torpedo.side, 0,
            torpedo.munition.seeker_range_nm, true, true, now_sec, AcousticBand::HF, false,
            "Torpedo seeker"});
}

// Which arrays listen and ping now, and what others can hear of it.
template<class Platform>
void prepare(Platform& platform, bool operational, double now_sec, std::vector<ActiveSonarEmitter>& emissions) {
    // GR-043. The call to an underwater vehicle sounds like a small active sonar.
    if constexpr (requires { platform.acoustic_signal_until_sec; })
        if (operational && now_sec < platform.acoustic_signal_until_sec)
            emissions.push_back({platform.id, platform.side, 0,
                game_unmanned::CALL_SIGNAL_NM, true, true, now_sec, AcousticBand::LMF, false, "Acoustic signal"});
    const bool powered = !platform.damage.power_out; // GR-027
    for (auto& sonar : platform.sonars) {
        const bool emitting = operational && powered && sonar.array_ready && transmitting(sonar);
        sensor_common::schedule_scan(sonar, operational && powered && sonar.array_ready && (sonar.passive_capable || emitting), now_sec);
        schedule_active_scan(sonar, emitting, now_sec);
        // Acoustics never require radar, electromagnetic exposure or a mast.
        if (emitting && sonar.active_range_nm > 0.0)
            emissions.push_back({platform.id, platform.side, sonar.sensor_id,
                sonar.active_range_nm, sonar.surface_search, sonar.submarine_search, now_sec,
                sonar.band, sonar_streamed(sonar.array_type), sonar.name});
    }
}

// Existing sonar search-role convention; this is eligibility only.
inline bool searches_for(const sensor_common::Pair& pair, const SonarSensorRuntime& sonar) {
    if (!pair.acoustic_target) return false;
    return pair.submarine_target ? sonar.submarine_search : sonar.surface_search;
}
inline bool passive_due(const sensor_common::Pair& pair, const SonarSensorRuntime& sonar) {
    // Up to generation 4 a sonar either pings or listens.
    return sonar.scan_due && sonar.passive_capable &&
        (searches_for(pair, sonar) || (pair.audible_aircraft && (sonar.surface_search || sonar.submarine_search))) &&
        (sonar.generation >= 5 || !transmitting(sonar));
}
inline bool intercept_due(const sensor_common::Pair& pair, const SonarSensorRuntime& sonar) {
    return sonar.scan_due && sonar.passive_capable && sonar.acoustic_intercept && pair.acoustic_target;
}
inline bool active_due(const sensor_common::Pair& pair, const SonarSensorRuntime& sonar) {
    return sonar.active_scan_due && transmitting(sonar) && searches_for(pair, sonar);
}

// Observer, sonar and target: a stronger contact on nearly the same bearing
// drowns this one out (GR-022).
using Masked = std::set<std::tuple<uint32_t, int, uint32_t>>;

// ---- How far it reaches, and what it finds ----

inline int noise_rank(PassiveAcousticNoiseClass noise) {
    return noise == PassiveAcousticNoiseClass::Unknown ? -1 : static_cast<int>(noise) / 3 + 2;
}

template<class Observer>
double searcher_speed(const Observer& sensor, const SonarSensorRuntime& sonar) {
    if (sonar.array_type == SonarArrayType::Dipping) return 0.0;
    return sonar.high_speed_array
        ? std::max(0.0, sensor.speed_kts - game_sonar::HIGH_SPEED_ARRAY_KTS) : sensor.speed_kts;
}

// Layer modifier between an array and a contact's depth.
template<class Observer>
int layer_modifier(const Observer& sensor, double contact_depth_m, AcousticBand band,
        bool streamed, const GameDetectionEnvironment& environment) {
    namespace layer = game_acoustic_layer;
    return layer::modifier(environment.thermal_layer, band,
        layer::array_depth_m(environment.thermal_layer, streamed, sensor.is_submarine, sensor.vertical.depth_m),
        contact_depth_m);
}

inline constexpr double SILENT_KTS = 3.0;

// Noise of the contact itself, before speed. Empty when nothing is known.
template<class Target>
std::optional<int> noise_of(const Target& target, double now_sec) {
    std::optional<int> noise;
    if (target.passive_acoustic_noise_class != PassiveAcousticNoiseClass::Unknown)
        noise = static_cast<int>(target.passive_acoustic_noise_class);
    const bool conventional = target.acoustic_propulsion_type == AcousticPropulsionType::Diesel ||
        target.acoustic_propulsion_type == AcousticPropulsionType::DieselElectric;
    // 5.4.6.2: a submarine at 3 knots or less runs silent by itself, unless its diesels are on.
    if (noise && target.is_submarine && target.speed_kts <= SILENT_KTS && target.vertical.domain != OperatingDomain::Surface &&
        !target.vertical.snorkel_deployed) *noise -= conventional ? 2 : 1;
    if (target.launch_noise_until_sec >= now_sec)
        noise = std::max(noise.value_or(target.launch_noise), target.launch_noise);
    if (!noise) return noise;
    if (target.acoustic_cavitating) *noise += 4;
    if (target.is_submarine) {
        if (conventional && (target.vertical.domain == OperatingDomain::Surface || target.vertical.snorkel_deployed))
            *noise += 3; // Its diesels are running.
    }
    return noise;
}

// Chances for one array this turn, before the alerted-operator bonus.
struct PassiveLook {
    double direct = 0.0;
    double zone = 0.0;
    double narrowband_direct = 0.0; // VLF and LF only: they can identify a contact.
    double narrowband_zone = 0.0;
    double half_range_nm = 0.0; // Direct path, best band: range for a 50% chance.
};

template<class Observer, class Target>
PassiveLook passive_look(const Observer& sensor, const Target& target, const SonarSensorRuntime& sonar,
        double range_nm, double now_sec, const GameDetectionEnvironment& environment,
        const std::vector<ActiveSonarEmitter>& emissions) {
    namespace rules = game_sonar;
    PassiveLook look;
    if (environment.sonar.land_between) return look;
    const double own_speed = searcher_speed(sensor, sonar);
    if (rules::blind(own_speed) || rules::in_baffles(sonar.mounting, environment.relative_bearing_deg)) return look;
    const bool aircraft = environment.target_domain == OperatingDomain::Air;
    if (aircraft && own_speed > 8.0) return look;
    const auto own_noise = aircraft
        ? std::optional<int>(static_cast<int>(PassiveAcousticNoiseClass::VeryQuiet)) : noise_of(target, now_sec);
    const auto listen = [&](AcousticBand band, double half_range_nm) {
        if (aircraft && band > AcousticBand::LF) return;
        std::optional<int> noise = own_noise;
        if (!aircraft)
            for (const auto& ping : emissions) // Heard in its own band and the next lower one.
                if (ping.emitter_id == target.id && (ping.band == band ||
                        static_cast<int>(ping.band) == static_cast<int>(band) + 1))
                    noise = std::max(noise.value_or(rules::PINGING_NOISE), rules::PINGING_NOISE);
        if (!noise) return;
        const int common = *noise + rules::passive_environment_modifier(environment.sea_state, environment.sonar, band) +
            rules::shallow_modifier(environment.sonar, band) +
            (aircraft ? 0 : rules::passive_speed_modifier(target.speed_kts, own_speed));
        const int layer = layer_modifier(sensor, aircraft ? 0.0 : target.vertical.depth_m, band,
            sonar_streamed(sonar.array_type), environment);
        const double reach_nm = half_range_nm * game_acoustic_layer::range_factor(common + layer);
        look.half_range_nm = std::max(look.half_range_nm, reach_nm);
        const double direct = rules::chance_at(range_nm, reach_nm);
        double zone_chance = 0.0;
        if (!aircraft && rules::zones_possible(environment.sonar, band, sonar.generation)) {
            const int zone = rules::zone_at(range_nm, environment.sonar.zone_spacing_nm);
            if (zone > 0 && zone <= rules::passive_zones(noise_rank(target.passive_acoustic_noise_class),
                    band, target.speed_kts, own_speed))
                zone_chance = rules::long_path_chance(common + rules::generation_modifier(sonar.generation), zone);
        }
        look.direct = std::max(look.direct, direct);
        look.zone = std::max(look.zone, zone_chance);
        if (band <= AcousticBand::LF) {
            look.narrowband_direct = std::max(look.narrowband_direct, direct);
            look.narrowband_zone = std::max(look.narrowband_zone, zone_chance);
        }
    };
    if (sonar.passive_bands.empty()) listen(sonar.band, sonar.passive_range_nm);
    for (const auto& band : sonar.passive_bands) listen(band.band, band.half_range_nm);
    return look;
}

// One roll for each Tactical Turn, held for the turn. Every observer and
// target pair has turn boundaries of its own, shared by all its sonars.
inline double turn_of(uint32_t target_id, uint32_t observer_id, double time_sec) {
    constexpr double turn = game_radar_altitude::TACTICAL_TURN_SEC;
    return std::floor((time_sec + turn * game_radar_detection_roll(target_id, observer_id, 0x53000000, 0.0)) / turn);
}
inline double turn_roll(uint32_t target_id, uint32_t observer_id, int sensor_id, double time_sec) {
    return game_sonar_detection_roll(target_id, observer_id, sensor_id,
        1.0e6 + turn_of(target_id, observer_id, time_sec));
}
inline double alerted_chance(double chance, bool alerted) {
    return chance > 0.0 ? std::min(game_sonar::MAX_CHANCE, chance + (alerted ? game_sonar::ALERTED_BONUS : 0.0)) : 0.0;
}

template<class Target>
game_sonar::Nature acoustic_nature(const Target& target) {
    return target.munition.kind == Munition::Torpedo ? game_sonar::Nature::Torpedo
        : target.is_submarine ? game_sonar::Nature::Submarine : game_sonar::Nature::Ship;
}

// 5.4.6.6: worked out from the turn after the first passive detection on.
template<class Target>
void classify_by_sound(SonarObservation& observation, const Target& target, double chance,
        double narrowband_chance, double roll) {
    namespace rules = game_sonar;
    const auto nature = acoustic_nature(target);
    int level = 0;
    if (nature == rules::Nature::Torpedo) {
        // Every band knows a torpedo; its machinery makes it easier still.
        const double bonus = narrowband_chance > 0.0 ? 0.30
            : target.pinging_torpedo() ? 0.20 : 0.10;
        level = rules::classification_level(chance + rules::CLASSIFICATION_BONUS + bonus, roll);
    } else {
        if (narrowband_chance > 0.0)
            level = rules::classification_level(narrowband_chance + rules::CLASSIFICATION_BONUS, roll);
        // Higher bands tell only a ship from a submarine.
        if (rules::classification_level(chance + rules::CLASSIFICATION_BONUS, roll) > 0) level = std::max(level, 1);
    }
    observation.classification_level = level;
    if (level >= 1) observation.nature = nature;
    if (level >= 2) observation.propulsion = target.acoustic_propulsion_type;
}

template<class Observer, class Target>
std::optional<SonarObservation> detect_passive(
        const Observer& sensor, const Target& target, const SonarSensorRuntime& sonar,
        double d, double sim_time, const GameDetectionEnvironment& environment,
        const sensor_common::Pair& pair,
        const std::vector<ActiveSonarEmitter>& emissions, const Masked& masked) {
    if (!passive_due(pair, sonar)) return std::nullopt;
    auto look = passive_look(sensor, target, sonar, d, sim_time, environment, emissions);
    if (masked.count({sensor.id, sonar.sensor_id, target.id}))
        look.direct = look.narrowband_direct = 0.0; // Long paths are never masked.
    const bool alerted = environment.sonar.alerted;
    const double probability = alerted_chance(std::max(look.direct, look.zone), alerted);
    const double scan_time = sensor_common::scheduled_scan_time(sonar, sim_time);
    const double roll = turn_roll(target.id, sensor.id, sonar.sensor_id, scan_time);
    if (roll >= probability) return std::nullopt;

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
    observation.observer_lon = sensor.lon;
    observation.observer_lat = sensor.lat;
    observation.measured_bearing_deg = std::fmod(
        sensor_common::true_bearing_deg(sensor, target) + bearing_error + 360.0, 360.0);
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
    if (environment.sonar.contact_held && environment.target_domain != OperatingDomain::Air)
        classify_by_sound(observation, target, probability,
            alerted_chance(std::max(look.narrowband_direct, look.narrowband_zone), alerted),
            turn_roll(target.id, sensor.id, sonar.sensor_id ^ 0x08000000, scan_time));
    return observation;
}

// Sum of the active modifiers shared by every propagation path.
template<class Observer, class Target>
int active_modifiers(const Observer& sensor, const Target& target, double searcher_kts,
        const GameDetectionEnvironment& environment) {
    namespace rules = game_sonar;
    // Only an intercepting listener can have no known strength; medium then.
    const auto strength = target.active_acoustic_target_strength_class;
    return harpoon_v_active_target_strength_modifier(strength == ActiveAcousticTargetStrengthClass::Unknown
            ? ActiveAcousticTargetStrengthClass::Medium : strength) -
        (target.anechoic_coating_known && target.anechoic_coating ? 1 : 0) +
        rules::aspect_modifier(sensor_common::true_bearing_deg(target, sensor) - target.heading_deg) +
        rules::active_speed_modifier(target.speed_kts, searcher_kts) +
        rules::active_environment_modifier(environment.sea_state, environment.sonar);
}

template<class Observer, class Target>
double active_half_range_nm(const Observer& sensor, const Target& target, double base_nm, AcousticBand band,
        bool streamed, double searcher_kts, const GameDetectionEnvironment& environment) {
    return base_nm * game_acoustic_layer::range_factor(active_modifiers(sensor, target, searcher_kts, environment) +
        game_sonar::shallow_modifier(environment.sonar, band) +
        layer_modifier(sensor, target.vertical.depth_m, band, streamed, environment));
}

template<class Observer, class Target>
double active_chance(const Observer& sensor, const Target& target, const SonarSensorRuntime& sonar,
        double range_nm, const GameDetectionEnvironment& environment) {
    namespace rules = game_sonar;
    const double own_speed = searcher_speed(sensor, sonar);
    if (environment.sonar.land_between ||
        target.active_acoustic_target_strength_class == ActiveAcousticTargetStrengthClass::Unknown ||
        target.munition.kind == Munition::Torpedo || // Search sonars are not rated for torpedoes.
        rules::blind(own_speed) || rules::in_baffles(sonar.mounting, environment.relative_bearing_deg)) return 0.0;
    double chance = rules::chance_at(range_nm, active_half_range_nm(sensor, target, sonar.active_range_nm,
        sonar.band, sonar_streamed(sonar.array_type), own_speed, environment));
    const int total = active_modifiers(sensor, target, own_speed, environment) +
        rules::generation_modifier(sonar.generation);
    if (rules::zones_possible(environment.sonar, sonar.band, sonar.generation)) {
        const int zone = rules::zone_at(range_nm, environment.sonar.zone_spacing_nm);
        if (zone > 0 && zone <= rules::active_zones(sonar.generation, own_speed))
            chance = std::max(chance, rules::long_path_chance(total, zone));
    }
    if (rules::bottom_bounce_reaches(environment.sonar, sonar.band, sonar.generation, range_nm))
        chance = std::max(chance, rules::long_path_chance(total));
    return chance;
}

template<class Observer, class Target>
std::optional<SonarObservation> detect_active(
        const Observer& sensor, const Target& target, const SonarSensorRuntime& sonar,
        double d, double sim_time, const GameDetectionEnvironment& environment,
        const sensor_common::Pair& pair) {
    if (!active_due(pair, sonar)) return std::nullopt;
    const double probability = alerted_chance(active_chance(sensor, target, sonar, d, environment),
        environment.sonar.alerted);
    const double scan_time = sonar.active_scheduled_scan_sec >= 0.0
        ? sonar.active_scheduled_scan_sec : sim_time;
    const double roll = turn_roll(target.id, sensor.id, sonar.sensor_id ^ 0x20000000, scan_time);
    if (roll >= probability) return std::nullopt;
    const uint64_t key = (static_cast<uint64_t>(target.id) << 32) ^
        (static_cast<uint64_t>(sensor.id) << 16) ^ static_cast<uint32_t>(sonar.sensor_id) ^
        static_cast<uint64_t>(std::floor(scan_time * 1000.0 + 0.5)) ^ 0xA5A5A5A55A5A5A5Aull;
    SonarObservation observation{};
    observation.observer_id = sensor.id; observation.sensor_id = sonar.sensor_id;
    observation.time_sec = sim_time; observation.kind = SonarObservationKind::ActiveEcho;
    observation.observer_lon = sensor.lon; observation.observer_lat = sensor.lat;
    observation.measured_bearing_deg = std::fmod(sensor_common::true_bearing_deg(sensor, target) +
        (static_cast<int>(key % 5u) - 2) * sonar.bearing_error_deg * 0.5 + 360.0, 360.0);
    observation.bearing_sigma_deg = sonar.bearing_error_deg;
    observation.range_sigma_nm = std::max(0.25, d * 0.01);
    observation.measured_range_nm = std::max(0.0, d +
        (static_cast<int>((key / 5u) % 5u) - 2) * observation.range_sigma_nm * 0.5);
    observation.sharing_eligible = true;
    observation.detection_probability = probability; observation.detection_roll = roll;
    return observation;
}

// 5.4.5: a bearing on another platform's active sonar. The ping travels one
// way, so it is heard at a multiple of the range where it would find this
// listener. Within that range it is always heard.
template<class Observer, class Target>
std::optional<SonarObservation> detect_intercept(
        const Observer& sensor, const Target& target, const SonarSensorRuntime& receiver,
        const std::vector<ActiveSonarEmitter>& emissions, double d, double sim_time,
        const GameDetectionEnvironment& environment,
        const sensor_common::Pair& pair) {
    if (!intercept_due(pair, receiver) || environment.sonar.land_between) return std::nullopt;
    const ActiveSonarEmitter* heard = nullptr;
    double reach = 0.0;
    for (const auto& ping : emissions) {
        if (ping.emitter_id != target.id) continue;
        const double range = active_half_range_nm(target, sensor, ping.active_range_nm, ping.band, ping.streamed,
            target.is_missile ? 0.0 : target.speed_kts, environment) *
            game_sonar::intercept_factor(receiver.generation, ping.band);
        if (d <= range && range > reach) { reach = range; heard = &ping; }
    }
    if (!heard) return std::nullopt;
    const double scan_time = sensor_common::scheduled_scan_time(receiver, sim_time);
    SonarObservation observation{};
    observation.observer_id = sensor.id;
    observation.sensor_id = receiver.sensor_id;
    observation.time_sec = sim_time;
    observation.kind = SonarObservationKind::AcousticIntercept;
    observation.observer_lon = sensor.lon;
    observation.observer_lat = sensor.lat;
    // The error drifts slowly, as for ESM, so waiting does not average it away.
    observation.measured_bearing_deg = game_esm::measure(sensor_common::true_bearing_deg(sensor, target),
        receiver.bearing_error_deg, sensor.id * 65537u ^ static_cast<uint32_t>(receiver.sensor_id), scan_time);
    observation.bearing_sigma_deg = receiver.bearing_error_deg;
    observation.sharing_eligible = true;
    observation.detection_probability = 1.0;
    if (target.munition.kind == Munition::Torpedo) { // A pinging seeker gives itself away.
        observation.classification_level = 1;
        observation.nature = game_sonar::Nature::Torpedo;
    }
    if (receiver.generation >= 3 && !heard->name.empty())
        std::snprintf(observation.emitter.data(), observation.emitter.size(), "%s", heard->name.c_str());
    else
        std::snprintf(observation.emitter.data(), observation.emitter.size(), "%s sonar",
            game_sonar::band_name(heard->band));
    return observation;
}

// ---- From the database and the scenario ----

// Fits a sonar of the sensor database to a unit.
void fit(Entity& unit, const nlohmann::json& sensor);
// The EMCON a scenario starts a unit with.
void start_emcon(Entity& unit, const nlohmann::json& emcon, const std::string& name);

} // namespace sonar_sensor
