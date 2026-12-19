#pragma once
#include "protocol.hpp"
#include "scenario_units.hpp"
#include "contact_designator.hpp"
#include "game_horizon.hpp"
#include "game_esm.hpp"
#include "game_sensor_environment.hpp"
#include <nlohmann/json.hpp>
#include <vector>
#include <deque>
#include <string>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <random>
#include <algorithm>
#include <cctype>
#include <limits>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <map>
#include <set>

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


enum class ContactKind : uint8_t { None = 0, EsmLob = 1, PassiveFix = 2, ActiveRadar = 3, SonarBearing = 4, SonarFix = 5, ActiveSonarEcho = 6 };
enum class FireControlQuality : uint8_t { None = 0, BearingOnly = 1, Positional = 2, FireControl = 3 };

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
    double range_sigma_nm = 0.20;
    double bearing_sigma_deg = 0.20;
    double detection_probability = 0.0;
    double detection_roll = 0.0;
};

struct RadarSensorTrack {
    uint32_t observer_id = 0;
    int sensor_id = 0;
    double last_update_sec = -1.0;
    double track_started_sec = -1.0;
    double estimated_x_nm = 0.0;
    double estimated_y_nm = 0.0;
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

struct SonarObservation;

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

struct RadarSensorRuntime {
    int sensor_id = 0;
    char name[48]{};
    bool surface_search = false;
    bool air_search = false;
    double scan_interval_sec = 1.0; // Generic game default when unspecified.
    double next_scan_sec = -1.0;
    bool scan_due = false;
    // Per-physical-radar EMCON; otherwise inherit platform default.
    EmconMode operating_mode = EmconMode::Active;
    bool mode_overridden = false;
    double emcon_period_sec = 60.0;
    double emcon_duration_sec = 30.0;
    double emcon_elapsed_sec = 0.0;
    bool active_emitting = false;
    game_esm::Emission emission = game_esm::Emission::Standard;
    double surface_detection_nm[5]{};
    double air_detection_nm[5]{}; // Explicit game envelope only; never copied from surface data.
};

struct ESMReceiverRuntime {
    int sensor_id = 0;
    char name[48]{};
    double nominal_range_nm = 0.0;
    double bearing_error_deg = 1.0;
    double scan_interval_sec = 1.0; // Generic passive observation cadence when unspecified.
    double next_scan_sec = -1.0;
    bool scan_due = false;
    game_esm::Generation generation = game_esm::Generation::Standard;
};

struct ActiveEmitter {
    uint32_t target_id = 0;
    int transmitter_sensor_id = 0;
    game_esm::Emission profile = game_esm::Emission::Standard;
    double detectability_factor = 1.0;
};

struct ActiveSonarEmitter {
    uint32_t emitter_id = 0;
    Side side = Side::Neutral;
    int transmitter_sensor_id = 0;
    double active_range_nm = 0.0;
    bool surface_search = false;
    bool submarine_search = false;
    double emitted_at_sec = 0.0;
};

enum class SonarArrayType : uint8_t { Unknown = 0, Hull = 1, Towed = 2, Flank = 3, VariableDepth = 4, Dipping = 5, Sonobuoy = 6 };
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

struct SonarSensorRuntime {
    int sensor_id = 0;
    char name[48]{};
    bool active_capable = false;
    bool passive_capable = false;
    double scan_interval_sec = 1.0; // Provisional game scheduling default.
    double next_scan_sec = -1.0;
    bool scan_due = false;
    double active_range_nm = 0.0;
    double passive_range_nm = 0.0;
    SonarArrayType array_type = SonarArrayType::Unknown;
    double bearing_error_deg = 1.0; // Provisional until equipment data is validated.
    bool can_range_passively = false;
    bool surface_search = false;
    bool submarine_search = false;
    // Sonar EMCON is independent of radar EMCON and belongs to each physical
    // sonar. Passive-capable arrays continue listening in every mode; this
    // state controls only active transmission and the sensor's scan eligibility.
    EmconMode operating_mode = EmconMode::Passive;
    double emcon_period_sec = 60.0;
    double emcon_duration_sec = 30.0;
    double emcon_elapsed_sec = 0.0;
    bool active_emitting = false;
};

// A platform's private sensor custody for one target. These records are the
// source observations from which the side-level contact picture is fused.
// They deliberately contain no authoritative target state.
struct PlatformContactRecord {
    uint32_t target_id = 0;
    uint32_t observer_id = 0;
    double created_sec = -1.0;
    double last_evidence_sec = 0.0;
    // GR-014: platform-owned knowledge, derived only from this observer's
    // evidence. Never populate these fields directly from Entity truth.
    bool classified = false;
    ContactAffiliation affiliation = ContactAffiliation::Unknown;
    bool platform_identified = false;
    std::string contact_type = "unknown";
    std::vector<RadarObservation> radar_observations;
    std::vector<game_esm::Bearing> esm_observations;
    std::vector<SonarObservation> sonar_observations;
    std::vector<SonarObservation> active_sonar_observations;
};

struct Entity {
    uint32_t id = 0;
    int platform_source_id = 0;
    Side side = Side::Neutral;
    bool is_missile = false;
    bool is_submarine = false; // Internal search-domain eligibility; never copied to contact knowledge.
    std::string contact_type = "surface";
    bool radar_active = false;
    bool alive = true;
    char name[32]{};

    double x_nm = 0.0;
    double y_nm = 0.0;
    double heading_deg = 0.0;
    double speed_kts = 0.0;
    double max_speed_kts = 0.0;
    double base_max_speed_kts = 0.0;
    // Individual radar performance is retained at runtime. radar_range_nm is
    // kept only as a compatibility/display maximum; detection uses radars[].
    double radar_range_nm = 0.0;
    // Compatibility/display maximum; detection uses each physical receiver.
    double esm_range_nm = 0.0;
    double esm_error_deg = 1.0;
    bool esm_share = true;
    game_esm::Generation esm_generation = game_esm::Generation::Standard;
    char esm_sensor_name[48]{};
    std::vector<ESMReceiverRuntime> esm_receivers;
    // GR-013 Step 2 target-side acoustics. Static catalogue properties are
    // separate from dynamic ultra-quiet/cavitation operating-state flags.
    PassiveAcousticNoiseClass passive_acoustic_noise_class = PassiveAcousticNoiseClass::Unknown;
    ActiveAcousticTargetStrengthClass active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Unknown;
    AcousticPropulsionType acoustic_propulsion_type = AcousticPropulsionType::Unknown;
    AcousticDataQuality acoustic_data_quality = AcousticDataQuality::Unknown;
    bool anechoic_coating_known = false;
    bool anechoic_coating = false;
    bool acoustic_ultra_quiet = false;
    bool acoustic_cavitating = false;

    // Compatibility/display maximum; actual detection will use independent sonars[].
    double active_sonar_range_nm = 0.0;
    std::vector<SonarSensorRuntime> sonars;
    RadarSignature radar_signature = RadarSignature::Medium;
    std::vector<RadarSensorRuntime> radars;
    // GR-001: independent game category, never inferred from signature.
    GameHorizonCategory game_horizon_category = GameHorizonCategory::Standard;
    GameVerticalState vertical;

    // Minimal EMCON scheduler for periodic short radar transmissions.
    EmconMode emcon_mode = EmconMode::Passive;
    double emcon_period_sec = 60.0;
    double emcon_duration_sec = 30.0;
    double emcon_elapsed_sec = 0.0;

    // Harpoon Damage Points (DP) & Critical Degradation
    int dp = 0;
    int max_dp = 0;
    bool radar_damaged = false;

    // radar_active is the current emission state, not merely a requested mode.
    // The tick's pre-detection EMCON/damage phase clears it before sensors run.
    bool has_current_radar_emission() const {
        if (!alive || is_missile || radar_damaged || !vertical.electromagnetic_exposed()) return false;
        if (radars.empty()) return radar_active;
        for (const auto& radar : radars) {
            const bool emitting = radar.mode_overridden ? radar.active_emitting : radar_active;
            if (emitting) return true;
        }
        return false;
    }

    // Doctrines (Defensive + Offensive WRA)
    DefenseDoctrine defense{};
    OffenseDoctrine offense{};
    double salvo_cooldown_sec = 0.0; // Prevents rippling entire magazine on consecutive ticks

    // Terminal Defenses (Harpoon V point-defense + chaff)
    int chaff_count = 0;
    double chaff_timer_sec = 0.0; // > 0 means chaff bloom active
    char point_defense_name[48]{};
    double point_defense_aa_strength = 0.0;
    bool point_defense_autonomous = false;
    bool point_defense_ssc = false;
    double point_defense_caliber_mm = 0.0;

    // Naval Gun Battery (short-range surface gunfire)
    char gun_name[32]{};
    double gun_range_nm = 0.0;
    int gun_damage_dp = 0;
    double gun_reload_sec = 0.0;
    double gun_cooldown_sec = 0.0;
    int gun_rounds_per_salvo = 10;
    int gun_ammo = 0;
    int gun_max_ammo = 0;

    // Primary weapon
    char weapon_name[32]{};
    double weapon_range_nm = 0.0;
    double weapon_speed_kts = 0.0;
    int weapon_damage_dp = 0;
    int ammo = 0;
    int max_ammo = 0;

    // Secondary weapon (heavy Russian anti-ship missile for Red)
    char alt_weapon_name[32]{};
    double alt_weapon_range_nm = 0.0;
    double alt_weapon_speed_kts = 0.0;
    int alt_weapon_damage_dp = 0;
    int alt_ammo = 0;
    int alt_max_ammo = 0;

    // Database-declared weapons not yet supported by the surface engagement
    // engine. Keep them visible in the own-ship inventory, but non-fireable.
    std::vector<WeaponState> inventory_only_weapons;

    // Missile flight attributes
    int missile_damage_dp = 0;
    double fuel_remaining_nm = 0.0;
    uint32_t target_id = 0;
    double next_point_defense_sec = 0.0;

 
};

// GR-013 Step 3: provisional game-only passive-sonar modifiers. The catalogue
// maximum is an upper bound; target radiated noise and operating state alter
// the effective search envelope. These values are deliberately not presented
// as calibrated Harpoon V equipment performance.
inline double game_passive_sonar_target_noise_factor(const Entity& target) {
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

inline double game_passive_sonar_detection_probability(
    double range_nm, double nominal_range_nm, const Entity& target) {
    if (!std::isfinite(range_nm) || !std::isfinite(nominal_range_nm) ||
        range_nm < 0.0 || nominal_range_nm <= 0.0)
        return 0.0;
    // The source/catalogue maximum is a hard upper bound. Target noise and
    // operating state change the chance of hearing a target inside that bound;
    // they never extend the sensor beyond its declared maximum range.
    if (range_nm > nominal_range_nm) return 0.0;
    const double factor = game_passive_sonar_target_noise_factor(target);
    if (!std::isfinite(factor) || factor <= 0.0) return 0.0;
    const double ratio = std::clamp(range_nm / nominal_range_nm, 0.0, 1.0);
    // Provisional base curve: 75% at the sensor's maximum, tending to 100%
    // at zero range; acoustic detectability is then applied independently.
    return std::clamp((1.0 - 0.25 * ratio * ratio) * factor, 0.0, 1.0);
}

inline double game_sonar_detection_roll(uint32_t target_id, uint32_t observer_id,
                                        int sensor_id, double time_sec) {
    return game_radar_detection_roll(target_id, observer_id,
        sensor_id ^ static_cast<int>(0x40000000u), time_sec);
}

inline double game_active_sonar_detection_probability(double range_nm,
    double nominal_range_nm, const Entity& target) {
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

enum class TickPhase : uint8_t {
    Clock, Orders, PlatformMovement, PlannedActions, DetectionAndContacts,
    ReactionActions, WeaponResolution
};

class Simulation {
public:
    // The most recent completed tick's phase order, for regression diagnostics.
    std::vector<TickPhase> last_tick_phases;
    std::vector<ActiveSonarEmitter> active_sonar_emissions;

    double sim_time = 0.0;
    // Optional scenario game modifiers. No real-world propagation inference.
    double game_radar_visibility_scale = 1.0;
    double game_radar_visibility_limit_nm = std::numeric_limits<double>::infinity();
    // Zero disables the optional surface-only gameplay horizon.
    double game_surface_horizon_scale_nm = 0.0;
    GameHorizonCatalog game_horizon_catalog;
    GameSensorEnvironment game_sensor_environment;
    std::deque<Entity> entities; // Appending preserves references to existing entities.
    std::vector<std::string> event_log;
    std::string last_event_line;
    std::string blue_client_event_line;
    std::string red_client_event_line;
    std::string neutral_client_event_line;
    struct SideEvent {
        uint64_t sequence = 0;
        std::string text;
    };
    std::map<Side, std::deque<SideEvent>> client_event_history;
    std::map<Side, uint64_t> next_client_event_sequence;
    static constexpr size_t CLIENT_EVENT_HISTORY_LIMIT = 256;

    const std::deque<SideEvent>& events_for_side(Side side) const {
        const auto it = client_event_history.find(side);
        if (it != client_event_history.end()) return it->second;
        static const std::deque<SideEvent> empty;
        return empty;
    }

    void queue_side_event(Side side, const std::string& text) {
        auto& backlog = client_event_history[side];
        backlog.push_back({++next_client_event_sequence[side], text});
        while (backlog.size() > CLIENT_EVENT_HISTORY_LIMIT) backlog.pop_front();
    }

    uint32_t next_id = 1;
    uint32_t next_blue_contact_number = 1;
    uint32_t next_red_contact_number = 1;
    uint32_t next_neutral_contact_number = 1;
    ContactDesignationCatalog contact_designators;
    std::map<uint32_t, SideContact> blue_contacts;
    std::map<uint32_t, SideContact> red_contacts;
    std::map<uint32_t, SideContact> neutral_contacts;
    // Side -> observing platform -> target. Each platform owns its own sensor
    // log; SideContact remains the fused side-level picture published to clients.
    std::map<Side, std::map<uint32_t, std::map<uint32_t, PlatformContactRecord>>> platform_contacts;

    std::string load_error;

    Simulation() {
        std::string ignored_error;
#ifdef HARPOON_SOURCE_DIR
        contact_designators.load(
            std::filesystem::path(HARPOON_SOURCE_DIR) / "config" / "contact_designators.json",
            ignored_error);
#else
        contact_designators.load("config/contact_designators.json", ignored_error);
#endif
    }

    void log_event(const char* fmt, ...) {
        char msg[256];
        va_list args;
        va_start(args, fmt);
        std::vsnprintf(msg, sizeof(msg), fmt, args);
        va_end(args);

        char full[300];
        std::snprintf(full, sizeof(full), "[T+%06.1fs] %s", sim_time, msg);
        event_log.emplace_back(full);
        last_event_line = full;

        // Only side-owned, non-target-disclosing system messages may be
        // forwarded verbatim. Enemy launches, impacts, seeker identities and
        // authoritative target names stay on the server. Explicitly authored
        // side-safe events carry those observations separately.
        const std::string body(msg);
        const bool safe_own_event =
            body.rfind("DEFENSE DOCTRINE:", 0) == 0 ||
            body.rfind("OFFENSE WRA:", 0) == 0 ||
            body.rfind("EMCON:", 0) == 0 ||
            body.rfind("SYSTEMS:", 0) == 0 ||
            body.rfind("COUNTERMEASURES:", 0) == 0 ||
            body.rfind("GUNFIRE REJECTED:", 0) == 0 ||
            body.rfind("WEAPON RELEASE REJECTED:", 0) == 0 ||
            body.rfind("LAUNCH REJECTED:", 0) == 0;
        if (safe_own_event) {
            for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
                const std::string tag = std::string("[") + side_str(side) + "]";
                if (body.find(tag) != std::string::npos) {
                    // Rejection diagnostics may mention an authoritative
                    // "target #<entity-id>". Replace it with the viewer's
                    // side-local designation before forwarding.
                    std::string client_line(full);
                    const std::string marker = "target #";
                    const auto at = client_line.find(marker);
                    if (at != std::string::npos) {
                        const size_t first = at + marker.size();
                        size_t end = first;
                        while (end < client_line.size() &&
                               client_line[end] >= '0' && client_line[end] <= '9')
                            ++end;
                        if (end > first) {
                            uint32_t entity_id = 0;
                            try { entity_id = static_cast<uint32_t>(
                                std::stoul(client_line.substr(first, end - first)));
                            } catch (...) { entity_id = 0; }
                            const SideContact* observed = contact_for(side, entity_id);
                            const std::string replacement = observed
                                ? contact_designators.format(observed->contact_type,
                                                             observed->track_number)
                                : "unavailable contact";
                            client_line.replace(at, end - at, replacement);
                        }
                    }
                    queue_side_event(side, client_line);
                }
            }
        }
    }

    void log_side_sensor_event(Side viewer_side,
                               const std::string& client_message,
                               const std::string& server_message) {
        char client_full[384]{};
        char server_full[512]{};
        std::snprintf(client_full, sizeof(client_full), "[T+%06.1fs] %s",
                      sim_time, client_message.c_str());
        std::snprintf(server_full, sizeof(server_full), "[T+%06.1fs] %s",
                      sim_time, server_message.c_str());
        event_log.emplace_back(server_full);
        last_event_line = server_full;
        if (viewer_side == Side::Blue) blue_client_event_line = client_full;
        else if (viewer_side == Side::Red) red_client_event_line = client_full;
        else neutral_client_event_line = client_full;
        queue_side_event(viewer_side, client_full);
    }

    void apply_hull_damage(Entity& tgt, int dmg_dp, const char* source_name) {
        tgt.dp -= dmg_dp;
        // Own ship's measured damage is known to its side. The attacker
        // identity is not: use a generic weapons-impact description.
        char own_hit[384]{};
        std::snprintf(own_hit, sizeof(own_hit),
                      "[T+%06.1fs] IMPACT: [%s] %s took %d DP (Remaining DP: %d/%d)%s",
                      sim_time, side_str(tgt.side), tgt.name, dmg_dp,
                      std::max(0, tgt.dp), tgt.max_dp,
                      tgt.dp <= 0 ? " — SHIP SUNK!" : "");
        queue_side_event(tgt.side, own_hit);
        if (tgt.dp <= 0) {
            tgt.dp = 0;
            tgt.alive = false;
            log_event("IMPACT: %s hit #%u %s for %d DP — SHIP SUNK!",
                      source_name, tgt.id, tgt.name, dmg_dp);
            return;
        }

        double hp_ratio = static_cast<double>(tgt.dp) / tgt.max_dp;
        tgt.max_speed_kts = std::max(8.0, std::round(tgt.base_max_speed_kts * hp_ratio));
        if (tgt.speed_kts > tgt.max_speed_kts) {
            tgt.speed_kts = tgt.max_speed_kts;
        }
        if (hp_ratio <= 0.5 && !tgt.radar_damaged) {
            tgt.radar_damaged = true;
            tgt.radar_active = false;
            log_event("CRITICAL HIT: [%s] %s search radar knocked out! Max speed reduced to %.0f kts.",
                      side_str(tgt.side), tgt.name, tgt.max_speed_kts);
        }
        log_event("IMPACT: %s hit #%u %s for %d DP (Remaining DP: %d/%d, Max SPD: %.0f kts)",
                  source_name, tgt.id, tgt.name, dmg_dp, tgt.dp, tgt.max_dp, tgt.max_speed_kts);
    }

    // Load scenario-owned state from JSON. Ship definitions are resolved from
    // database/ships by ship_id; runtime data is JSON-only.
    bool load_scenario(const char* scenario_json_path, const std::filesystem::path& data_project_root = {}) {
        load_error.clear(); pending_orders.clear(); last_tick_phases.clear(); entities.clear(); blue_contacts.clear(); red_contacts.clear(); neutral_contacts.clear(); platform_contacts.clear(); next_id = 1;
        next_blue_contact_number = 1; next_red_contact_number = 1; next_neutral_contact_number = 1; sim_time = 0.0;
        event_log.clear(); last_event_line.clear();
        blue_client_event_line.clear(); red_client_event_line.clear(); neutral_client_event_line.clear();
        client_event_history.clear(); next_client_event_sequence.clear(); issued_contact_handles.clear();
        game_radar_visibility_scale = 1.0;
        game_radar_visibility_limit_nm = std::numeric_limits<double>::infinity();
        game_surface_horizon_scale_nm = 0.0;
        game_sensor_environment = {};
        try {
            const std::filesystem::path scenario_path(scenario_json_path);
            std::ifstream input(scenario_path);
            if (!input) throw std::runtime_error("cannot open scenario JSON: " + scenario_path.string());
            nlohmann::json root; input >> root;
            if (!root.is_object()) throw std::runtime_error("scenario JSON root must be an object");
            scenario_units::adapt_scenario(root);
            if (!root.contains("units") || !root["units"].is_array() || root["units"].empty())
                throw std::runtime_error("scenario JSON must contain a non-empty units array");
            const auto environment = root.value("environment", nlohmann::json::object());
            if (environment.contains("game_sensor_environment"))
                game_sensor_environment = GameSensorEnvironment::parse(
                    environment.at("game_sensor_environment"));
            if (environment.contains("game_radar_visibility_scale") && !environment["game_radar_visibility_scale"].is_null())
                game_radar_visibility_scale = environment["game_radar_visibility_scale"].get<double>();
            if (environment.contains("game_radar_visibility_limit_nm") && !environment["game_radar_visibility_limit_nm"].is_null())
                game_radar_visibility_limit_nm = environment["game_radar_visibility_limit_nm"].get<double>();
            if (environment.contains("game_surface_horizon_scale_nm") &&
                !environment["game_surface_horizon_scale_nm"].is_null())
                game_surface_horizon_scale_nm = environment.at("game_surface_horizon_scale_nm").get<double>();
            if (!std::isfinite(game_surface_horizon_scale_nm) || game_surface_horizon_scale_nm < 0.0)
                throw std::runtime_error("invalid game surface horizon scale");
            if (!std::isfinite(game_radar_visibility_scale) || game_radar_visibility_scale < 0.0 ||
                game_radar_visibility_scale > 1.0 || std::isnan(game_radar_visibility_limit_nm) ||
                game_radar_visibility_limit_nm < 0.0)
                throw std::runtime_error("invalid scenario radar visibility modifier");
            const std::string schema_version = root.value("schema_version", std::string{});
            // 1.1 extends the JSON-owned sensor/EMCON data used by the current
            // 2.4 scenario while retaining the 1.0 unit layout accepted here.
            if (schema_version != "1.0" && schema_version != "1.1")
                throw std::runtime_error("unsupported scenario JSON schema version: " + schema_version);
            std::string scenario_name = "unnamed";
            if (root.contains("scenario") && root["scenario"].is_object())
                scenario_name = root["scenario"].value("title", root["scenario"].value("id", scenario_name));
            const auto map = root.value("map", nlohmann::json::object());
            const double center_lat = map.value("center_lat", 0.0), center_lon = map.value("center_lon", 0.0);
            const double lon_nm_per_deg = 60.0 * std::cos(center_lat * 3.14159265358979323846 / 180.0);
            const auto project_root = data_project_root.empty() ? scenario_path.parent_path().parent_path() : data_project_root;
            std::string designator_error;
            if (!contact_designators.load(project_root / "config" / "contact_designators.json", designator_error))
                throw std::runtime_error("contact designator catalog: " + designator_error);
            const auto data_root = project_root / "database";
            game_horizon_catalog.load(data_root / "game_horizon_classes.json");
            const auto ships_dir = data_root / "ships";
            const auto sensors_dir = data_root / "sensors";
            const auto weapons_dir = data_root / "weapons";
            std::map<int, nlohmann::json> ships, sensors, weapons;
            auto load_catalog = [](const std::filesystem::path& dir, const char* id_key, std::map<int, nlohmann::json>& out) {
                if (!std::filesystem::is_directory(dir)) throw std::runtime_error("JSON catalog directory not found: " + dir.string());
                for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                    if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
                    std::ifstream input(entry.path()); nlohmann::json record; input >> record;
                    if (!record.is_object() || !record.contains(id_key) || !record[id_key].is_number_integer())
                        throw std::runtime_error("catalog JSON missing integer " + std::string(id_key) + ": " + entry.path().string());
                    const int id = record[id_key].get<int>();
                    if (!out.emplace(id, std::move(record)).second)
                        throw std::runtime_error("duplicate catalog ID " + std::to_string(id) + " in " + dir.string());
                }
            };
            load_catalog(ships_dir, "ship_id", ships);
            load_catalog(sensors_dir, "sensor_id", sensors);
            load_catalog(weapons_dir, "weapon_id", weapons);
            std::set<uint32_t> reserved_ids;
            for (const auto& unit : root["units"])
                if (unit.contains("unit_id")) reserved_ids.insert(unit.at("unit_id").get<uint32_t>());
            for (const auto& unit : root["units"]) {
                if (!unit.is_object()) throw std::runtime_error("scenario unit must be an object");
                const auto& ship_key = unit.at("ship_id");
                if (!ship_key.is_number_integer() || ship_key.get<double>() < 1 ||
                    ship_key.get<double>() > std::numeric_limits<int>::max())
                    throw std::runtime_error("ship_id must be a positive integer");
                const int ship_id = ship_key.get<int>();
                const auto ship_it = ships.find(ship_id);
                if (ship_it == ships.end()) throw std::runtime_error("scenario references missing ship_id " + std::to_string(ship_id));
                const auto& ship = ship_it->second;
                Entity ent{};
                if (unit.contains("unit_id")) ent.id = unit.at("unit_id").get<uint32_t>();
                else {
                    while (next_id < std::numeric_limits<uint32_t>::max() && reserved_ids.count(next_id)) ++next_id;
                    if (next_id == std::numeric_limits<uint32_t>::max())
                        throw std::runtime_error("scenario unit ID space exhausted");
                    ent.id = next_id++;
                    reserved_ids.insert(ent.id);
                }
                ent.platform_source_id = ship_id;
                const std::string ship_type_for_domain = ship.value("ship_type", std::string{});
                std::string normalized_ship_type = ship_type_for_domain;
                std::transform(normalized_ship_type.begin(), normalized_ship_type.end(),
                    normalized_ship_type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                ent.is_submarine = normalized_ship_type.find("submarine") != std::string::npos;
                ent.contact_type = ship.value("contact_type",
                    ship.value("platform_domain", ship.value("domain", std::string("surface"))));
                if (!contact_designators.contains(ent.contact_type))
                    throw std::runtime_error("ship " + std::to_string(ship_id) +
                        " uses unknown contact_type/domain '" + ent.contact_type + "'");
                if (ent.contact_type == "submarine") ent.is_submarine = true;
                const std::string side = unit.value("side", std::string("NEUTRAL"));
                if (side == "BLUE") ent.side = Side::Blue; else if (side == "RED") ent.side = Side::Red;
                else if (side == "NEUTRAL") ent.side = Side::Neutral; else throw std::runtime_error("invalid scenario side: " + side);
                const std::string name = unit.value("name", ship.value("name", std::string("Unit")));
                std::snprintf(ent.name, sizeof(ent.name), "%s", name.c_str());
                const auto position = unit.value("position", nlohmann::json::object());
                if (position.contains("x_nm") && position.contains("y_nm")) { ent.x_nm = position.at("x_nm").get<double>(); ent.y_nm = position.at("y_nm").get<double>(); }
                else { const double lat = position.at("latitude").get<double>(), lon = position.at("longitude").get<double>(); ent.y_nm = (lat-center_lat)*60.0; ent.x_nm = (lon-center_lon)*lon_nm_per_deg; }
                const auto nav = unit.value("navigation", nlohmann::json::object()); ent.heading_deg = nav.value("heading_deg", nav.value("course_deg",0.0)); ent.speed_kts = nav.value("speed_kts",0.0);
                const auto attrs = ship.value("game_attributes", nlohmann::json::object());
                ent.esm_share = unit.value("esm_share", true);
                // Initial vertical state is authoritative simulation state, not
                // a contact classification or an electromagnetic height category.
                ent.vertical.domain = ent.is_submarine ? OperatingDomain::Submerged :
                    (ent.contact_type == "air" ? OperatingDomain::Air : OperatingDomain::Surface);
                if (unit.contains("operating_domain"))
                    ent.vertical.domain = parse_operating_domain(unit.at("operating_domain").get<std::string>());
                if ((ent.vertical.domain == OperatingDomain::Periscope ||
                     ent.vertical.domain == OperatingDomain::Submerged) && !ent.is_submarine)
                    throw std::runtime_error("underwater operating domain requires a submarine");
                if (ent.is_submarine && ent.vertical.domain == OperatingDomain::Air)
                    throw std::runtime_error("submarine cannot use AIR operating domain");
                if (unit.contains("altitude_m")) {
                    scenario_units::validate_number(unit, "altitude_m", 0.0,
                        std::numeric_limits<double>::infinity());
                    if (ent.vertical.domain != OperatingDomain::Air)
                        throw std::runtime_error("altitude_m requires AIR operating domain");
                    ent.vertical.altitude_m = unit.at("altitude_m").get<double>();
                }
                ent.vertical.em_mast_deployed = unit.value("em_mast_deployed", false);
                if (ent.vertical.em_mast_deployed && ent.vertical.domain != OperatingDomain::Periscope)
                    throw std::runtime_error("em_mast_deployed requires PERISCOPE operating domain");
                if (unit.contains("game_horizon_elevation"))
                    throw std::runtime_error("game_horizon_elevation retired; use game_horizon_category");
                if (ent.vertical.domain == OperatingDomain::Surface) {
                    // The same catalog applies to every surfaced platform.
                    ent.game_horizon_category = resolve_game_horizon_category(attrs, unit);
                } else if (unit.contains("game_horizon_category")) {
                    // Validate explicit legacy data, but it does not set the
                    // operating height for AIR, PERISCOPE or SUBMERGED.
                    (void)parse_game_horizon_category(unit.at("game_horizon_category").get<std::string>());
                }
                if (attrs.contains("max_speed_kts") && !attrs["max_speed_kts"].is_null()) ent.base_max_speed_kts = attrs["max_speed_kts"].get<double>();
                if (attrs.contains("damage_points") && !attrs["damage_points"].is_null()) ent.max_dp = attrs["damage_points"].get<int>();
                ent.max_speed_kts=ent.base_max_speed_kts; ent.dp=ent.max_dp;
                ent.radar_signature = radar_signature_from_string(
                    attrs.value("radar_signature", std::string("medium")));

                // Missing acoustic data remains Unknown. Dynamic cavitation
                // and ultra-quiet state are never inferred from catalogue data.
                const auto acoustic = attrs.value("acoustic_model", nlohmann::json::object());
                if (!acoustic.is_object())
                    throw std::runtime_error("ship " + std::to_string(ship_id) + " acoustic_model must be an object");
                if (acoustic.contains("passive_noise_class"))
                    ent.passive_acoustic_noise_class = passive_acoustic_noise_class_from_string(acoustic.at("passive_noise_class").get<std::string>());
                if (acoustic.contains("active_target_strength_class"))
                    ent.active_acoustic_target_strength_class = active_acoustic_target_strength_from_string(acoustic.at("active_target_strength_class").get<std::string>());
                if (acoustic.contains("propulsion_type"))
                    ent.acoustic_propulsion_type = acoustic_propulsion_type_from_string(acoustic.at("propulsion_type").get<std::string>());
                if (acoustic.contains("data_quality"))
                    ent.acoustic_data_quality = acoustic_data_quality_from_string(acoustic.at("data_quality").get<std::string>());
                if (acoustic.contains("anechoic_coating") && !acoustic.at("anechoic_coating").is_null()) {
                    if (!acoustic.at("anechoic_coating").is_boolean())
                        throw std::runtime_error("ship " + std::to_string(ship_id) + " acoustic_model.anechoic_coating must be boolean or null");
                    ent.anechoic_coating_known = true;
                    ent.anechoic_coating = acoustic.at("anechoic_coating").get<bool>();
                }

                // Optional catalog numbers may explicitly be null when source data is unknown.
                // Preserve the source record and use the same runtime fallback as an absent field.
                auto optional_number = [](const nlohmann::json& obj, const char* key, auto fallback) {
                    const auto it = obj.find(key);
                    if (it == obj.end() || it->is_null()) return fallback;
                    if (!it->is_number())
                        throw std::runtime_error(std::string("invalid numeric catalog field: ") + key);
                    return it->template get<decltype(fallback)>();
                };
                // Minimal Harpoon V runtime fit: derive usable search/ESM ranges and
                // surface-combat weapons from the ship's referenced JSON records.
                for (const auto& ref : ship.value("sensors", nlohmann::json::array())) {
                    const int sensor_id = ref.at("sensor_id").get<int>();
                    const auto it = sensors.find(sensor_id);
                    if (it == sensors.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " references missing sensor_id " + std::to_string(sensor_id));
                    const auto& sensor = it->second;
                    const auto ga = sensor.value("game_attributes", nlohmann::json::object());
                    const double range = optional_number(ga, "max_range_nm", 0.0);
                    const std::string category = sensor.value("category", std::string{});
                    if (category == "radar" && ga.value("active", false)) {
                        const auto source = sensor.value("source_parameters", nlohmann::json::object());
                        const auto capabilities = source.value("capabilities", nlohmann::json::array());
                        auto has = [&](const char* value) {
                            return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
                        };
                        RadarSensorRuntime runtime{};
                        runtime.sensor_id = sensor_id;
                        runtime.surface_search = has("surface_search") || has("navigation");
                        runtime.air_search = has("air_search");
                        runtime.emission = game_esm::emission(ga.value("esm_emission",
                            std::string(has("navigation") ? "navigation" : "standard")));
                        const auto interval = source.find("scan_interval_sec");
                        if (interval != source.end() && !interval->is_null())
                            runtime.scan_interval_sec = interval->get<double>();
                        if (!std::isfinite(runtime.scan_interval_sec) || runtime.scan_interval_sec <= 0.0)
                            throw std::runtime_error("invalid radar scan interval for sensor " + std::to_string(sensor_id));
                        const std::string sensor_name = sensor.value("name", std::string("Radar"));
                        std::snprintf(runtime.name, sizeof(runtime.name), "%s", sensor_name.c_str());
                        const auto derived = sensor.value("derived_attributes", nlohmann::json::object());
                        const auto table = derived.value("surface_detection_range_nm", nlohmann::json::object());
                        auto read_envelope = [&](const nlohmann::json& envelope, double (&ranges)[5]) {
                            const char* names[] = {"large", "medium", "small", "very_small", "stealthy"};
                            for (size_t k = 0; k < 5; ++k) {
                                ranges[k] = envelope.at(names[k]).get<double>();
                                if (!std::isfinite(ranges[k]) || ranges[k] < 0.0)
                                    throw std::runtime_error("invalid game radar envelope for sensor " + std::to_string(sensor_id));
                            }
                        };
                        if (runtime.surface_search && derived.value("status", std::string{}) == "calculated" && !table.empty()) {
                            // Preserve the existing provisional gameplay envelope; do not recalibrate source data.
                            read_envelope(table, runtime.surface_detection_nm);
                        } else if (runtime.surface_search &&
                                   sensor.value("source", nlohmann::json::object()).value("system", std::string{}) == "Harpoon-MP") {
                            // Explicitly fictional test fixture: use its declared game range without deriving equipment performance.
                            if (!std::isfinite(range) || range < 0.0) throw std::runtime_error("invalid fixture radar range");
                            for (double& value : runtime.surface_detection_nm) value = range;
                        }
                        // Air and surface detection envelopes are both calculated
                        // performance data. Keep them together under derived_attributes;
                        // game_attributes contains operational settings only.
                        if (runtime.air_search &&
                            derived.value("status", std::string{}) == "calculated" &&
                            derived.contains("air_detection_range_nm") &&
                            derived["air_detection_range_nm"].is_object())
                            read_envelope(derived["air_detection_range_nm"], runtime.air_detection_nm);
                        if (runtime.surface_search)
                            ent.radar_range_nm = std::max(ent.radar_range_nm, runtime.surface_detection_nm[0]);
                        ent.radars.push_back(runtime);
                    }
                    if (category == "esm" && ga.value("passive", false)) {
                        ESMReceiverRuntime receiver{};
                        receiver.sensor_id = sensor_id;
                        receiver.generation = game_esm::generation(
                            ga.value("esm_generation", std::string("standard")));
                        receiver.bearing_error_deg = optional_number(ga, "bearing_error_deg", 1.0);
                        receiver.nominal_range_nm = range;
                        const auto source = sensor.value("source_parameters", nlohmann::json::object());
                        receiver.scan_interval_sec = optional_number(source, "scan_interval_sec", 1.0);
                        if (!std::isfinite(receiver.bearing_error_deg) ||
                            receiver.bearing_error_deg <= 0 || receiver.bearing_error_deg >= 90 ||
                            !std::isfinite(range) || range < 0 ||
                            !std::isfinite(receiver.scan_interval_sec) ||
                            receiver.scan_interval_sec <= 0.0)
                            throw std::runtime_error("invalid ESM range, bearing_error_deg, or scan interval for sensor " + std::to_string(sensor_id));
                        const std::string esm_name = sensor.value("name", std::string("ESM"));
                        std::snprintf(receiver.name, sizeof(receiver.name), "%s", esm_name.c_str());
                        ent.esm_receivers.push_back(receiver);
                        // Retain the maximum only for legacy status/display fields.
                        if (range >= ent.esm_range_nm) {
                            ent.esm_error_deg = receiver.bearing_error_deg;
                            ent.esm_generation = receiver.generation;
                            ent.esm_range_nm = range;
                            std::snprintf(ent.esm_sensor_name, sizeof(ent.esm_sensor_name), "%s", esm_name.c_str());
                        }
                    }
                    if (category == "sonar") {
                        SonarSensorRuntime runtime{};
                        runtime.sensor_id = sensor_id;
                        runtime.active_capable = ga.value("active", false);
                        runtime.passive_capable = ga.value("passive", false);
                        runtime.active_range_nm = runtime.active_capable ? range : 0.0;
                        runtime.passive_range_nm = runtime.passive_capable ? range : 0.0;
                        const auto source = sensor.value("source_parameters", nlohmann::json::object());
                        const double interval = optional_number(source, "scan_interval_sec", 1.0);
                        if (!std::isfinite(interval) || interval <= 0.0 ||
                            !std::isfinite(range) || range < 0.0)
                            throw std::runtime_error("invalid sonar range or scan interval for sensor " + std::to_string(sensor_id));
                        runtime.scan_interval_sec = interval;
                        runtime.bearing_error_deg = optional_number(ga, "bearing_error_deg", 1.0);
                        if (!std::isfinite(runtime.bearing_error_deg) ||
                            runtime.bearing_error_deg <= 0.0 || runtime.bearing_error_deg >= 90.0)
                            throw std::runtime_error("invalid sonar bearing_error_deg for sensor " + std::to_string(sensor_id));
                        const auto capabilities = source.value("capabilities", nlohmann::json::array());
                        auto has_capability = [&](const char* value) {
                            return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
                        };
                        runtime.surface_search = has_capability("surface_search");
                        runtime.submarine_search = has_capability("submarine_search");
                        if (has_capability("hull_mounted")) runtime.array_type = SonarArrayType::Hull;
                        else if (has_capability("towed_array")) runtime.array_type = SonarArrayType::Towed;
                        else if (has_capability("flank_array")) runtime.array_type = SonarArrayType::Flank;
                        else if (has_capability("variable_depth")) runtime.array_type = SonarArrayType::VariableDepth;
                        else if (has_capability("dipping")) runtime.array_type = SonarArrayType::Dipping;
                        else if (has_capability("sonobuoy")) runtime.array_type = SonarArrayType::Sonobuoy;
                        runtime.can_range_passively = ga.value("passive_ranging", false);
                        const std::string sonar_name = sensor.value("name", std::string("Sonar"));
                        std::snprintf(runtime.name, sizeof(runtime.name), "%s", sonar_name.c_str());
                        ent.sonars.push_back(runtime);
                        if (runtime.active_capable)
                            ent.active_sonar_range_nm = std::max(ent.active_sonar_range_nm, runtime.active_range_nm);
                    }
                }
                int missile_slot = 0;
                for (const auto& ref : ship.value("weapons", nlohmann::json::array())) {
                    const int weapon_id = ref.at("weapon_id").get<int>();
                    const auto it = weapons.find(weapon_id);
                    if (it == weapons.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " references missing weapon_id " + std::to_string(weapon_id));
                    const auto& weapon = it->second;
                    const auto ga = weapon.value("game_attributes", nlohmann::json::object());
                    const std::string category = weapon.value("category", std::string{});
                    const int quantity = optional_number(ref, "quantity", 0);
                    const auto domains = ga.value("target_domains", nlohmann::json::array());
                    const bool surface_capable = std::find(domains.begin(), domains.end(), "surface") != domains.end();
                    const std::string wname = weapon.value("name", std::string{});
                    const bool air_capable = std::find(domains.begin(), domains.end(), "air") != domains.end();
                    if (category == "gun" && air_capable) {
                        const double aa = optional_number(ga, "harpoon_aa_strength", 0.0);
                        if (aa > ent.point_defense_aa_strength) {
                            std::snprintf(ent.point_defense_name, sizeof(ent.point_defense_name), "%s", wname.c_str());
                            ent.point_defense_aa_strength = aa;
                            ent.point_defense_autonomous = ga.value("autonomous_ciws", false);
                            ent.point_defense_ssc = ga.value("sea_skimmer_capable", false);
                            ent.point_defense_caliber_mm = optional_number(ga, "caliber_mm", 0.0);
                        }
                    }
                    if (category == "countermeasure" && ga.value("countermeasure_type", std::string{}) == "chaff") {
                        ent.chaff_count += quantity;
                    } else if (category == "gun" && surface_capable && optional_number(ga, "max_range_nm", 0.0) > ent.gun_range_nm) {
                        std::snprintf(ent.gun_name, sizeof(ent.gun_name), "%s", wname.c_str());
                        ent.gun_range_nm = optional_number(ga, "max_range_nm", 0.0);
                        ent.gun_damage_dp = static_cast<int>(std::lround(optional_number(ga, "damage_dp", 0.0)));
                        ent.gun_reload_sec = optional_number(ga, "reload_sec", 0.0);
                        ent.gun_rounds_per_salvo = std::max(1, optional_number(ga, "rounds_per_salvo", 10));
                        ent.gun_ammo = ent.gun_max_ammo = quantity;
                    } else if ((category == "missile" || category == "asw_weapon") &&
                               surface_capable &&
                               (ga.value("role", std::string{}) == "anti_ship" ||
                                ga.value("role", std::string{}) == "dual_role") &&
                               missile_slot < 2) {
                        char* dst_name = missile_slot == 0 ? ent.weapon_name : ent.alt_weapon_name;
                        std::snprintf(dst_name, 32, "%s", wname.c_str());
                        if (missile_slot == 0) {
                            ent.weapon_range_nm=optional_number(ga, "max_range_nm", 0.0); ent.weapon_speed_kts=optional_number(ga, "speed_kts", 0.0);
                            ent.weapon_damage_dp=static_cast<int>(std::lround(optional_number(ga, "damage_dp", 0.0))); ent.ammo=ent.max_ammo=quantity;
                        } else {
                            ent.alt_weapon_range_nm=optional_number(ga, "max_range_nm", 0.0); ent.alt_weapon_speed_kts=optional_number(ga, "speed_kts", 0.0);
                            ent.alt_weapon_damage_dp=static_cast<int>(std::lround(optional_number(ga, "damage_dp", 0.0))); ent.alt_ammo=ent.alt_max_ammo=quantity;
                        }
                        ++missile_slot;
                    } else if (category == "missile" && !wname.empty() &&
                               ent.inventory_only_weapons.size() + 3 < MAX_TRACK_WEAPONS) {
                        // Standard surface-to-air missiles (and other missile
                        // roles without an implemented engagement model) are
                        // still physically aboard. Do not silently drop them
                        // from the client inventory or map them onto anti-ship
                        // firing slots. weapon_type=3 means inventory-only.
                        WeaponState info{};
                        info.weapon_id = static_cast<uint8_t>(3 + ent.inventory_only_weapons.size());
                        info.weapon_type = 3;
                        info.ammo = static_cast<uint8_t>(std::clamp(quantity, 0, 255));
                        info.max_ammo = static_cast<uint16_t>(std::clamp(quantity, 0, 65535));
                        info.ready = 0;
                        info.range_nm = static_cast<float>(optional_number(ga, "max_range_nm", 0.0));
                        std::snprintf(info.name, sizeof(info.name), "%s", wname.c_str());
                        ent.inventory_only_weapons.push_back(info);
                    }
                }
                const auto emcon = unit.value("emcon", nlohmann::json::object());
                const std::string radar = emcon.value("radar", std::string("passive"));
                const auto radar_overrides = emcon.value("radars", nlohmann::json::object());
                if (!radar_overrides.is_object())
                    throw std::runtime_error("emcon.radars must be an object keyed by physical sensor ID for unit " + name);
                const std::string sonar_mode = emcon.value("sonar", std::string("passive"));
                const double sonar_period = emcon.value("sonar_period_sec", 60.0);
                const double sonar_on = emcon.value("sonar_on_sec", 30.0);
                if (sonar_mode != "active" && sonar_mode != "passive" &&
                    sonar_mode != "intermittent")
                    throw std::runtime_error("invalid sonar EMCON mode for unit " + name + ": " + sonar_mode);
                if (!std::isfinite(sonar_period) || !std::isfinite(sonar_on) ||
                    sonar_period <= 0.0 || sonar_on <= 0.0 || sonar_on > sonar_period)
                    throw std::runtime_error("invalid intermittent sonar timing for unit " + name);
                const auto sonar_overrides = emcon.value("sonars", nlohmann::json::object());
                if (!sonar_overrides.is_object())
                    throw std::runtime_error("emcon.sonars must be an object keyed by physical sensor ID for unit " + name);
                auto parse_sonar_mode = [&](const std::string& mode) {
                    if (mode == "active") return EmconMode::Active;
                    if (mode == "passive") return EmconMode::Passive;
                    if (mode == "intermittent") return EmconMode::Intermittent;
                    throw std::runtime_error("invalid sonar EMCON mode for unit " + name + ": " + mode);
                };
                std::set<std::string> matched_sonar_overrides;
                for (auto& sonar : ent.sonars) {
                    const std::string sensor_key = std::to_string(sonar.sensor_id);
                    const std::string selected_mode = sonar_overrides.value(
                        sensor_key, sonar_mode);
                    if (sonar_overrides.contains(sensor_key))
                        matched_sonar_overrides.insert(sensor_key);
                    const EmconMode sonar_operating_mode = parse_sonar_mode(selected_mode);
                    sonar.operating_mode = sonar_operating_mode;
                    sonar.emcon_period_sec = sonar_period;
                    sonar.emcon_duration_sec = sonar_on;
                    sonar.emcon_elapsed_sec = 0.0;
                    sonar.active_emitting = sonar.active_capable &&
                        (sonar_operating_mode == EmconMode::Active ||
                         (sonar_operating_mode == EmconMode::Intermittent &&
                          sonar_on == sonar_period));
                }
                if (matched_sonar_overrides.size() != sonar_overrides.size())
                    throw std::runtime_error("emcon.sonars references an unknown physical sonar ID for unit " + name);
                ent.emcon_period_sec=emcon.value("radar_period_sec", 60.0);
                ent.emcon_duration_sec=emcon.value("radar_on_sec", 30.0);
                if (!std::isfinite(ent.emcon_period_sec) || !std::isfinite(ent.emcon_duration_sec) ||
                    ent.emcon_period_sec <= 0.0 || ent.emcon_duration_sec <= 0.0 ||
                    ent.emcon_duration_sec > ent.emcon_period_sec)
                    throw std::runtime_error("invalid intermittent radar timing for unit "+name);
                auto parse_radar_mode = [&](const std::string& mode) {
                    if (mode == "active" || mode == "continuous") return EmconMode::Active;
                    if (mode == "passive" || mode == "off" || mode == "silent") return EmconMode::Passive;
                    if (mode == "intermittent") return EmconMode::Intermittent;
                    throw std::runtime_error("invalid radar EMCON mode for unit " + name + ": " + mode);
                };
                ent.emcon_mode = parse_radar_mode(radar);
                ent.radar_active = ent.emcon_mode == EmconMode::Active ||
                    (ent.emcon_mode == EmconMode::Intermittent &&
                     ent.emcon_duration_sec == ent.emcon_period_sec);
                std::set<std::string> matched_radar_overrides;
                for (auto& fitted_radar : ent.radars) {
                    const std::string sensor_key = std::to_string(fitted_radar.sensor_id);
                    fitted_radar.operating_mode = ent.emcon_mode;
                    fitted_radar.mode_overridden = radar_overrides.contains(sensor_key);
                    if (fitted_radar.mode_overridden) {
                        matched_radar_overrides.insert(sensor_key);
                        fitted_radar.operating_mode = parse_radar_mode(
                            radar_overrides.at(sensor_key).get<std::string>());
                    }
                    fitted_radar.emcon_period_sec = ent.emcon_period_sec;
                    fitted_radar.emcon_duration_sec = ent.emcon_duration_sec;
                    fitted_radar.emcon_elapsed_sec = 0.0;
                    fitted_radar.active_emitting = fitted_radar.mode_overridden
                        ? (fitted_radar.operating_mode == EmconMode::Active ||
                           (fitted_radar.operating_mode == EmconMode::Intermittent &&
                            fitted_radar.emcon_duration_sec == fitted_radar.emcon_period_sec))
                        : ent.radar_active;
                }
                if (matched_radar_overrides.size() != radar_overrides.size())
                    throw std::runtime_error("emcon.radars references an unknown physical radar ID for unit " + name);
                if (!std::isfinite(ent.x_nm)||!std::isfinite(ent.y_nm)||!std::isfinite(ent.heading_deg)||!std::isfinite(ent.speed_kts)||ent.heading_deg<0.0||ent.heading_deg>=360.0||ent.speed_kts<0.0) throw std::runtime_error("scenario unit has invalid position or navigation state: "+name);
                ent.offense.wcs=WeaponControlStatus::Hold; entities.push_back(ent);
                log_event("SCENARIO: [%s] %s at (%.2f, %.2f) HDG %.1f SPD %.1f kts",side_str(ent.side),ent.name,ent.x_nm,ent.y_nm,ent.heading_deg,ent.speed_kts);
            }
            if (!reserved_ids.empty()) next_id = std::max(next_id, *reserved_ids.rbegin() + 1);
            log_event("ENVIRONMENT: scenario-wide game rain=%s | Radar detection factor=%.0f%% ESM reach factor=%.0f%% | terrain screens=%zu",
                      game_sensor_environment.rain.c_str(),
                      100.0 * game_sensor_environment.weather.radar,
                      100.0 * game_sensor_environment.weather.esm,
                      game_sensor_environment.terrain_screens.size());
            log_event("JSON: loaded scenario '%s' with %zu ship instance(s)",scenario_name.c_str(),entities.size()); return true;
        } catch (const std::exception& error) { load_error=error.what(); entities.clear(); return false; }
    }

    bool try_deploy_chaff(Entity& ship, bool respect_reserve, bool auto_triggered) {
        if (respect_reserve && ship.chaff_count <= static_cast<int>(ship.defense.chaff_reserve)) {
            return false;
        }
        if (ship.chaff_count > 0 && ship.chaff_timer_sec <= 0.0) {
            ship.chaff_count--;
            ship.chaff_timer_sec = 25.0;
            log_event("COUNTERMEASURES%s: [%s] %s deployed CHAFF SALVO (%d remaining)",
                      auto_triggered ? " [AUTO]" : "",
                      side_str(ship.side), ship.name, ship.chaff_count);
            return true;
        }
        return false;
    }

    void fire_gun_salvo(Entity& ship, Entity& enemy, double d, bool auto_triggered) {
        ship.gun_ammo = std::max(0, ship.gun_ammo - ship.gun_rounds_per_salvo);
        ship.gun_cooldown_sec = ship.gun_reload_sec;

        double range_factor = 1.0 - (d / (ship.gun_range_nm * 1.25));
        double hit_prob = std::clamp(0.35 + range_factor * 0.50, 0.25, 0.85);
        static thread_local std::mt19937 gun_rng{std::random_device{}()};
        std::uniform_real_distribution<double> roll(0.0, 1.0);

        if (roll(gun_rng) <= hit_prob) {
            log_event("GUNFIRE HIT%s: [%s] %s scored direct hits on %s at %.1f nm (Ammo: %d)",
                      auto_triggered ? " [AUTO]" : "",
                      side_str(ship.side), ship.gun_name, enemy.name, d, ship.gun_ammo);
            apply_hull_damage(enemy, ship.gun_damage_dp, ship.gun_name);
        } else {
            log_event("GUNFIRE MISS%s: [%s] %s bracketed %s at %.1f nm (Ammo: %d)",
                      auto_triggered ? " [AUTO]" : "",
                      side_str(ship.side), ship.gun_name, enemy.name, d, ship.gun_ammo);
        }
    }

    bool launch_single_missile(Entity& ship, Entity& enemy, bool use_alt, bool auto_triggered) {
        int& ammo_ref = use_alt ? ship.alt_ammo : ship.ammo;
        const char* w_name = use_alt ? ship.alt_weapon_name : ship.weapon_name;
        double w_range = use_alt ? ship.alt_weapon_range_nm : ship.weapon_range_nm;
        double w_speed = use_alt ? ship.alt_weapon_speed_kts : ship.weapon_speed_kts;
        int w_dmg = use_alt ? ship.alt_weapon_damage_dp : ship.weapon_damage_dp;

        if (ammo_ref <= 0) return false;
        double d = contact_range_nm(ship.side, ship, enemy);
        // A surface strike requires a side-owned positional solution.
        // This can come from any friendly radar or from a multi-receiver
        // passive ESM fix; a single LOB is never sufficient.
        if (side_fcs_quality(ship.side, enemy) < FireControlQuality::Positional || d > w_range + 0.01) return false;

        ammo_ref--;
        Entity m{};
        m.id = next_id++;
        m.side = ship.side;
        m.is_missile = true;
        m.vertical.domain = OperatingDomain::Air;
        m.contact_type = "unknown_missile";
        // A missile seeker is not the launching platform's search radar.
        // Until seeker activation/emitter characteristics are modeled from the
        // weapon database, missiles remain RF-silent to ESM.
        m.radar_active = false;
        m.radar_signature = RadarSignature::VerySmall;
        std::snprintf(m.name, sizeof(m.name), "%s", w_name);
        m.x_nm = ship.x_nm;
        m.y_nm = ship.y_nm;
        m.speed_kts = w_speed;
        m.missile_damage_dp = w_dmg;
        m.fuel_remaining_nm = w_range * 1.15;
        m.target_id = enemy.id;
        entities.push_back(m);
        log_event("LAUNCH%s: [%s] %s fired #%u %s at #%u %s (Range: %.1f nm, Ammo left: %d)",
                  auto_triggered ? " [AUTO]" : "",
                  side_str(ship.side), ship.name, m.id, m.name, enemy.id, enemy.name, d, ammo_ref);
        // The launcher knows its own weapon and measured solution, but not
        // necessarily the enemy's authoritative identity.
        const SideContact* observed_target = contact_for(ship.side, enemy.id);
        const std::string target_designation = observed_target
            ? contact_designators.format(observed_target->contact_type, observed_target->track_number)
            : "CONTACT-UNKNOWN";
        char safe_launch[384]{};
        std::snprintf(safe_launch, sizeof(safe_launch),
                      "[T+%06.1fs] LAUNCH%s: [%s] %s fired %s at %s (Est Range: %.1f nm, Ammo left: %d)",
                      sim_time, auto_triggered ? " [AUTO]" : "",
                      side_str(ship.side), ship.name, m.name,
                      target_designation.c_str(), d, ammo_ref);
        queue_side_event(ship.side, safe_launch);
        return true;
    }

    void evaluate_defense_doctrine(Entity& ship) {
        if (!ship.alive || ship.is_missile) return;
        if (ship.defense.posture == DoctrinePosture::Hold) return;

        if (ship.defense.auto_chaff && ship.chaff_timer_sec <= 0.0) {
            const double chaff_trigger_nm =
                (ship.defense.posture == DoctrinePosture::Free) ? 4.0 : 3.0;

            for (const auto& m : entities) {
                if (!m.alive || !m.is_missile || m.target_id != ship.id) continue;
                if (distance(ship, m) <= chaff_trigger_nm) {
                    if (try_deploy_chaff(ship, true, true)) {
                        break;
                    }
                }
            }
        }
    }

    void evaluate_offense_doctrine(Entity& ship) {
        if (!ship.alive || ship.is_missile ||
            ship.offense.wcs == WeaponControlStatus::Hold) return;

        struct Candidate {
            Entity* target;
            double range;
            bool under_attack;
        };
        std::vector<Candidate> candidates;

        for (auto& target : entities) {
            if (!target.alive || target.is_missile || target.side == ship.side ||
                target.side == Side::Neutral) continue;

            const double d = contact_range_nm(ship.side, ship, target);
            // Weapon release requires a side-owned positional solution.
            // A single passive LOB is not enough; two separated ESM receivers
            // may provide a passive fix without the firing ship radiating.
            if (side_fcs_quality(ship.side, target) < FireControlQuality::Positional) continue;

            bool threatening = false;
            for (const auto& missile : entities) {
                if (missile.alive && missile.is_missile &&
                    missile.side == target.side && missile.target_id == ship.id) {
                    threatening = true;
                    break;
                }
            }
            candidates.push_back({&target, d, threatening});
        }

        // Automatic prioritization: deal with the platform currently attacking us first,
        // then the closest valid hostile.
        std::sort(candidates.begin(), candidates.end(),
            [](const Candidate& a, const Candidate& b) {
                if (a.under_attack != b.under_attack) return a.under_attack > b.under_attack;
                return a.range < b.range;
            });

        if (candidates.empty()) return;

        if (ship.offense.auto_guns && ship.gun_cooldown_sec <= 0.0 &&
            ship.gun_ammo > 0) {
            for (const auto& candidate : candidates) {
                if (candidate.range <= ship.gun_range_nm) {
                    fire_gun_salvo(ship, *candidate.target, candidate.range, true);
                    break;
                }
            }
        }

        if (ship.salvo_cooldown_sec > 0.0) return;
        const double range_pct =
            std::clamp(static_cast<int>(ship.offense.max_range_pct), 20, 100) / 100.0;
        const int reserve = static_cast<int>(ship.offense.missile_reserve);
        const int salvo_size =
            std::clamp(static_cast<int>(ship.offense.missile_salvo_size), 1, 4);

        // Each target is evaluated against the weapon systems loaded for the ship.
        for (const auto& candidate : candidates) {
            Entity& target = *candidate.target;
            int fired = 0;

            auto employ_missile = [&](bool alternate, double weapon_range) {
                int& ammunition = alternate ? ship.alt_ammo : ship.ammo;
                const double release_range = weapon_range * range_pct;
                const int available = std::max(0, ammunition - reserve);
                const int rounds = std::min(salvo_size, available);
                if (candidate.range > release_range + 0.01 || rounds <= 0) return;
                for (int n = 0; n < rounds; ++n) {
                    if (launch_single_missile(ship, target, alternate, true)) ++fired;
                }
            };

            if (ship.weapon_name[0] != '\0')
                employ_missile(false, ship.weapon_range_nm);
            if (ship.alt_weapon_name[0] != '\0')
                employ_missile(true, ship.alt_weapon_range_nm);

            if (fired > 0) {
                ship.salvo_cooldown_sec = 20.0;
                break; // Allocate this salvo to one target; reassess next cycle.
            }
        }
    }

    // Network receipt only stages a copy. State is changed at the next valid tick.
    static constexpr size_t MAX_PENDING_ORDERS = 512;
    size_t pending_order_count() const { return pending_orders.size(); }
    bool queue_command(Side side, const CommandPacket& cmd) {
        if (pending_orders.size() >= MAX_PENDING_ORDERS) return false;
        pending_orders.push_back({side, cmd});
        return true;
    }

private:
    struct PendingOrder { Side side; CommandPacket command; };
    std::deque<PendingOrder> pending_orders;

    Entity* apply_order_state(Side side, const CommandPacket& cmd) {
        if (side != Side::Blue && side != Side::Red && side != Side::Neutral) return nullptr;
        if (cmd.type != PacketType::CommandOrder || cmd.protocol_version != NETWORK_PROTOCOL_VERSION ||
            !std::isfinite(cmd.target_heading_deg) ||
            !std::isfinite(cmd.target_speed_kts) || cmd.target_heading_deg < 0 ||
            cmd.target_heading_deg >= 360 || cmd.target_speed_kts < 0 ||
            static_cast<unsigned>(cmd.radar_order) > 3 ||
            static_cast<unsigned>(cmd.sensor_family) > static_cast<unsigned>(SensorFamily::ESM) ||
            cmd.set_sensor_emcon > 1 || static_cast<unsigned>(cmd.sensor_emcon) > 2 ||
            (cmd.set_sensor_emcon && (cmd.sensor_family == SensorFamily::None || cmd.sensor_family == SensorFamily::ESM || cmd.sensor_id == 0)) ||
            cmd.fire_missile > 1 || cmd.weapon_slot >= MAX_TRACK_WEAPONS ||
            cmd.deploy_chaff > 1 || cmd.fire_gun > 1 || cmd.set_contact_affiliation > 1 ||
            static_cast<unsigned>(cmd.contact_affiliation) > 3 ||
            static_cast<unsigned>(cmd.defense.posture) > 2 ||
            static_cast<unsigned>(cmd.offense.wcs) > 2 ||
            cmd.defense.auto_chaff > 1 || cmd.defense.auto_ciws > 1 || cmd.offense.auto_guns > 1 ||
            cmd.defense.chaff_reserve > 5 || cmd.offense.missile_reserve > 3 ||
            cmd.offense.missile_salvo_size < 1 || cmd.offense.missile_salvo_size > 4 ||
            cmd.offense.max_range_pct < 25 || cmd.offense.max_range_pct > 100) return nullptr;
        Entity* ship = cmd.controlled_id ? find_by_id(cmd.controlled_id) : find_ship(side);
        if (!ship || !ship->alive || ship->is_missile || ship->side != side) return nullptr;

        // Manual affiliation is an operator/side assessment only. It changes
        // neither Entity.side nor classification/PID/FCS quality.
        if (cmd.set_contact_affiliation) {
            SideContact* observed = contact_for_handle(side, cmd.target_contact_handle);
            Entity* observed_target = observed ? find_by_id(observed->target_id) : nullptr;
            if (observed && observed_target && observed_target->alive &&
                observed_target->side != side) {
                observed->affiliation = cmd.contact_affiliation;
                observed->affiliation_manually_assigned =
                    cmd.contact_affiliation != ContactAffiliation::Unknown;
            }
            return nullptr;
        }

        if (cmd.set_sensor_emcon && cmd.sensor_family != SensorFamily::None) {
            bool found = false;
            if (cmd.sensor_family == SensorFamily::Radar) {
                for (auto& sensor : ship->radars) if (sensor.sensor_id == cmd.sensor_id) {
                    sensor.mode_overridden = true; sensor.operating_mode = cmd.sensor_emcon; sensor.emcon_elapsed_sec = 0.0;
                    sensor.active_emitting = cmd.sensor_emcon == EmconMode::Active || (cmd.sensor_emcon == EmconMode::Intermittent && sensor.emcon_duration_sec == sensor.emcon_period_sec);
                    found = true; break;
                }
            } else if (cmd.sensor_family == SensorFamily::Sonar) {
                for (auto& sensor : ship->sonars) if (sensor.sensor_id == cmd.sensor_id) {
                    sensor.operating_mode = cmd.sensor_emcon; sensor.emcon_elapsed_sec = 0.0;
                    sensor.active_emitting = sensor.active_capable && cmd.sensor_emcon == EmconMode::Active; found = true; break;
                }
            }
            if (!found) return nullptr;
            log_event("EMCON: [%s] %s sensor #%u set to %s", side_str(side), ship->name, cmd.sensor_id, emcon_mode_name(cmd.sensor_emcon));
        }

        if (ship->defense.posture != cmd.defense.posture ||
            ship->defense.auto_chaff != cmd.defense.auto_chaff ||
            ship->defense.auto_ciws != cmd.defense.auto_ciws ||
            ship->defense.chaff_reserve != cmd.defense.chaff_reserve) {
            ship->defense = cmd.defense;
            log_event("DEFENSE DOCTRINE: [%s] %s Posture=%s AutoChaff=%s AutoCIWS=%s Reserve=%u",
                      side_str(side), ship->name,
                      posture_str(ship->defense.posture),
                      ship->defense.auto_chaff ? "ON" : "OFF",
                      ship->defense.auto_ciws ? "ON" : "OFF",
                      ship->defense.chaff_reserve);
        }

        if (ship->offense.wcs != cmd.offense.wcs ||
            ship->offense.missile_salvo_size != cmd.offense.missile_salvo_size ||
            ship->offense.max_range_pct != cmd.offense.max_range_pct ||
            ship->offense.missile_reserve != cmd.offense.missile_reserve ||
            ship->offense.auto_guns != cmd.offense.auto_guns) {
            ship->offense = cmd.offense;
            log_event("OFFENSE WRA: [%s] %s WCS=%s Salvo=%u Range=%u%% Reserve=%u AutoGuns=%s",
                      side_str(side), ship->name,
                      wcs_str(ship->offense.wcs),
                      ship->offense.missile_salvo_size,
                      ship->offense.max_range_pct,
                      ship->offense.missile_reserve,
                      ship->offense.auto_guns ? "ON" : "OFF");
        }

        if (cmd.radar_order != RadarModeOrder::Preserve) {
            const auto mode = static_cast<EmconMode>(static_cast<uint8_t>(cmd.radar_order) - 1);
            if (mode != ship->emcon_mode) {
                ship->emcon_mode = mode;
                if (mode == EmconMode::Intermittent) ship->emcon_elapsed_sec = 0.0;
                log_event("EMCON: [%s] %s radar mode set to %s",
                          side_str(side), ship->name, emcon_mode_name(mode));
            }
            if (mode != EmconMode::Intermittent) {
                ship->radar_active = mode == EmconMode::Active && !ship->radar_damaged;
            }
            if (ship->radar_damaged) {
                ship->radar_active = false;
                if (mode != EmconMode::Passive)
                    log_event("SYSTEMS: [%s] %s search radar inoperable due to battle damage!",
                              side_str(side), ship->name);
            }
        }

        ship->heading_deg = cmd.target_heading_deg;
        ship->speed_kts = std::fmin(std::fmax(0.0, cmd.target_speed_kts), ship->max_speed_kts);

        return ship;
    }

    // Manual actions use the already-persisted contact picture, before this
    // tick's detection pass. The issuing platform is revalidated here.
    void apply_planned_actions(Side side, const CommandPacket& cmd) {
        Entity* ship = find_by_id(cmd.controlled_id);
        if (!ship || !ship->alive || ship->is_missile || ship->side != side) return;

        if (cmd.deploy_chaff) {
            if (!try_deploy_chaff(*ship, false, false) && ship->chaff_count <= 0) {
                log_event("COUNTERMEASURES: [%s] %s out of chaff!",
                          side_str(side), ship->name);
            }
        }

        if (cmd.fire_gun) {
            if (ship->gun_cooldown_sec > 0.0) {
                log_event("GUNFIRE REJECTED: [%s] %s reloading (%.0fs left)",
                          side_str(side), ship->gun_name, std::ceil(ship->gun_cooldown_sec));
            } else if (ship->gun_ammo <= 0) {
                log_event("GUNFIRE REJECTED: [%s] %s out of shells!",
                          side_str(side), ship->gun_name);
            } else {
                Entity* enemy = resolve_contact_target(side, cmd.target_contact_handle);
                if (!enemy) {
                    log_event("GUNFIRE REJECTED: [%s] unavailable contact", side_str(side));
                } else {
                    const FireControlQuality quality = side_fcs_quality(side, *enemy);
                    const double d = contact_range_nm(side, *ship, *enemy);
                    if (quality < FireControlQuality::Positional) {
                        log_contact_solution_rejection("GUNFIRE REJECTED", side, enemy->id);
                    } else if (d > ship->gun_range_nm) {
                        log_event("GUNFIRE REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                                  side_str(side), ship->gun_name, d, ship->gun_range_nm);
                    } else {
                        fire_gun_salvo(*ship, *enemy, d, false);
                    }
                }
            }
        }

        if (cmd.fire_missile) {
            Entity* target = resolve_contact_target(side, cmd.target_contact_handle);
            if (!target) {
                log_event("WEAPON RELEASE REJECTED: [%s] unavailable contact", side_str(side));
            } else {
                const double d = contact_range_nm(side, *ship, *target);
                const FireControlQuality fcs_quality = side_fcs_quality(side, *target);
                if (fcs_quality < FireControlQuality::Positional) {
                    log_contact_solution_rejection("WEAPON RELEASE REJECTED", side, target->id);
                } else if (cmd.weapon_slot == 0) {
                    if (ship->ammo <= 0)
                        log_event("LAUNCH REJECTED: [%s] %s out of ammunition", side_str(side), ship->weapon_name);
                    else if (d > ship->weapon_range_nm)
                        log_event("LAUNCH REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                                  side_str(side), ship->weapon_name, d, ship->weapon_range_nm);
                    else
                        launch_single_missile(*ship, *target, false, false);
                } else if (cmd.weapon_slot == 1) {
                    if (ship->alt_weapon_name[0] == '\0' || ship->alt_ammo <= 0)
                        log_event("LAUNCH REJECTED: [%s] Secondary weapon unavailable or out of ammunition", side_str(side));
                    else if (d > ship->alt_weapon_range_nm)
                        log_event("LAUNCH REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                                  side_str(side), ship->alt_weapon_name, d, ship->alt_weapon_range_nm);
                    else
                        launch_single_missile(*ship, *target, true, false);
                } else if (cmd.weapon_slot == 2) {
                    if (ship->gun_ammo <= 0 || ship->gun_cooldown_sec > 0.0)
                        log_event("GUNFIRE REJECTED: [%s] %s unavailable or reloading", side_str(side), ship->gun_name);
                    else if (d > ship->gun_range_nm)
                        log_event("GUNFIRE REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                                  side_str(side), ship->gun_name, d, ship->gun_range_nm);
                    else
                        fire_gun_salvo(*ship, *target, d, false);
                } else {
                    log_event("WEAPON RELEASE REJECTED: [%s] Unsupported platform weapon index %u",
                              side_str(side), cmd.weapon_slot);
                }
            }
        }
    }

public:
    void tick(double dt_sec) {
        if (!std::isfinite(dt_sec) || dt_sec <= 0.0) return;
        last_tick_phases.clear();
        last_tick_phases.push_back(TickPhase::Clock);
        sim_time += dt_sec;

        // Drain a stable FIFO batch; later arrivals belong to a later tick.
        last_tick_phases.push_back(TickPhase::Orders);
        std::deque<PendingOrder> orders;
        orders.swap(pending_orders);
        std::vector<PendingOrder> planned;
        for (auto& order : orders) {
            Entity* ship = apply_order_state(order.side, order.command);
            if (ship && (order.command.fire_missile || order.command.fire_gun ||
                         order.command.deploy_chaff)) {
                order.command.controlled_id = ship->id;
                planned.push_back(order);
            }
        }

        last_tick_phases.push_back(TickPhase::PlatformMovement);
        // Intermittent EMCON transmissions occur during the final seconds
        // of each cycle, only while the commanded mode remains intermittent.
        for (auto& ship : entities) {
            if (!ship.alive || ship.is_missile) continue;
            for (auto& sonar : ship.sonars) {
                if (!sonar.active_capable ||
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
            if (ship.radar_damaged) {
                ship.radar_active = false;
                for (auto& radar : ship.radars) radar.active_emitting = false;
                continue;
            }
            if (ship.emcon_mode == EmconMode::Intermittent &&
                ship.emcon_period_sec > 0.0 && ship.emcon_duration_sec > 0.0) {
                ship.emcon_elapsed_sec += dt_sec;
                const double phase = std::fmod(ship.emcon_elapsed_sec, ship.emcon_period_sec);
                ship.radar_active = phase >=
                    std::max(0.0, ship.emcon_period_sec - ship.emcon_duration_sec);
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
                    const double phase = std::fmod(radar.emcon_elapsed_sec, radar.emcon_period_sec);
                    radar.active_emitting = phase >=
                        std::max(0.0, radar.emcon_period_sec - radar.emcon_duration_sec);
                } else {
                    radar.active_emitting = false;
                }
            }
        }

        constexpr double DEG2RAD = 3.14159265358979323846 / 180.0;
        constexpr double RAD2DEG = 180.0 / 3.14159265358979323846;

        for (auto& e : entities) {
            if (!e.alive || e.is_missile) continue;
            if (e.chaff_timer_sec > 0.0) {
                e.chaff_timer_sec = std::max(0.0, e.chaff_timer_sec - dt_sec);
                if (e.chaff_timer_sec == 0.0) {
                    log_event("COUNTERMEASURES: [%s] %s chaff bloom dissipated",
                              side_str(e.side), e.name);
                }
            }
            if (e.gun_cooldown_sec > 0.0) {
                e.gun_cooldown_sec = std::max(0.0, e.gun_cooldown_sec - dt_sec);
            }
            if (e.salvo_cooldown_sec > 0.0) {
                e.salvo_cooldown_sec = std::max(0.0, e.salvo_cooldown_sec - dt_sec);
            }
        }

        // Move all existing platforms before taking observations at sim_time.
        for (auto& e : entities) {
            if (!e.alive || e.is_missile) continue;
            // Transitional boundary: ordinary platform movement executes in SI
            // while the existing flat-map state and packet fields remain legacy.
            const auto next = units::advance_planar(
                {units::nm_to_m(e.x_nm), units::nm_to_m(e.y_nm)},
                units::degrees_to_rad(e.heading_deg),
                units::knots_to_mps(e.speed_kts), dt_sec);
            e.x_nm = units::m_to_nm(next.x_m);
            e.y_nm = units::m_to_nm(next.y_m);
        }

        last_tick_phases.push_back(TickPhase::PlannedActions);
        for (const auto& order : planned)
            apply_planned_actions(order.side, order.command);

        // GR-014: complete sensor observations, platform knowledge, and side
        // knowledge before any reaction or combat processing.
        last_tick_phases.push_back(TickPhase::DetectionAndContacts);
        evaluate_sensors();

        last_tick_phases.push_back(TickPhase::ReactionActions);
        const auto initial_count = entities.size();
        for (size_t i = 0; i < initial_count; ++i) {
            auto& e = entities[i];
            if (e.alive && !e.is_missile) {
                evaluate_defense_doctrine(e);
                evaluate_offense_doctrine(e);
            }
        }

        last_tick_phases.push_back(TickPhase::WeaponResolution);
        static thread_local std::mt19937 rng{std::random_device{}()};
        std::uniform_real_distribution<double> roll(0.0, 1.0);
        for (auto& e : entities) {
            if (!e.alive || !e.is_missile) continue;

            if (e.is_missile) {
                Entity* tgt = find_by_id(e.target_id);
                if (!tgt || !tgt->alive) {
                    log_event("MISSILE SELF-DESTRUCT: %s lost target", e.name);
                    e.alive = false;
                    continue;
                }

                double dx = tgt->x_nm - e.x_nm;
                double dy = tgt->y_nm - e.y_nm;
                double dist = std::hypot(dx, dy);

                if (dist <= 2.5 && tgt->chaff_timer_sec > 0.0) {
                    if (roll(rng) < 0.25) {
                        log_event("SOFT-KILL: [%s] %s chaff seduced #%u %s at %.2f nm!",
                                  side_str(tgt->side), tgt->name, e.id, e.name, dist);
                        e.alive = false;
                        continue;
                    }
                }

                // Harpoon V 8.1.3/8.1.4: resolve AA gun/CIWS fire when the
                // missile enters the 0-4 nmi Point Defense band. Autonomous
                // CIWS gets two attacks; conventional AA guns get one.
                if (dist <= 4.0 && sim_time + 1e-9 >= e.next_point_defense_sec &&
                    tgt->defense.auto_ciws &&
                    tgt->defense.posture != DoctrinePosture::Hold &&
                    tgt->point_defense_aa_strength > 0.0) {
                    // Harpoon V missile movement is resolved in 30-second
                    // increments. A missile still inside the band after another
                    // increment may be engaged again.
                    e.next_point_defense_sec = sim_time + 30.0;
                    double modified = tgt->point_defense_aa_strength;
                    // Current missiles are VSmall, VLow and non-maneuvering.
                    modified -= 1.0;
                    if (e.speed_kts <= 250.0) modified += 2.0;
                    else if (e.speed_kts <= 500.0) modified += 1.0;
                    else if (e.speed_kts <= 750.0) modified += 0.0;
                    else if (e.speed_kts <= 1525.0) modified -= 1.0;
                    else if (e.speed_kts <= 2300.0) modified -= 2.0;
                    else if (e.speed_kts <= 3075.0) modified -= 4.0;
                    else modified -= 6.0;
                    if (!tgt->point_defense_ssc) modified -= 3.0;
                    if (tgt->point_defense_caliber_mm > 0.0 &&
                        tgt->point_defense_caliber_mm < 65.0) modified += 1.0;

                    const double ph = harpoon_aa_hit_probability(modified);
                    const int attacks = tgt->point_defense_autonomous ? 2 : 1;
                    bool killed = false;
                    for (int attack = 1; attack <= attacks && !killed; ++attack) {
                        const double die = roll(rng);
                        log_event("POINT DEFENSE: [%s] %s vs #%u %s | AA %.1f | Ph %.0f%% | attack %d/%d",
                                  side_str(tgt->side), tgt->point_defense_name, e.id, e.name,
                                  modified, ph * 100.0, attack, attacks);
                        if (die < ph) killed = true;
                    }
                    if (killed) {
                        log_event("POINT DEFENSE KILL: [%s] %s destroyed #%u %s at %.2f nm",
                                  side_str(tgt->side), tgt->point_defense_name, e.id, e.name, dist);
                        e.alive = false;
                        continue;
                    }
                }

                if (dist < 0.25) {
                    // Own missile telemetry can confirm impact, but does not
                    // reveal the enemy's true name or internal damage state.
                    const SideContact* target_contact = contact_for(e.side, tgt->id);
                    const std::string designation = target_contact
                        ? contact_designators.format(target_contact->contact_type,
                                                     target_contact->track_number)
                        : "CONTACT-UNKNOWN";
                    char impact_report[384]{};
                    std::snprintf(impact_report, sizeof(impact_report),
                                  "[T+%06.1fs] WEAPON IMPACT: [%s] Missile struck %s (damage unconfirmed)",
                                  sim_time, side_str(e.side), designation.c_str());
                    queue_side_event(e.side, impact_report);
                    e.alive = false;
                    apply_hull_damage(*tgt, e.missile_damage_dp, e.name);
                    continue;
                }

                e.heading_deg = std::fmod(std::atan2(dx, dy) * RAD2DEG + 360.0, 360.0);
            }

            double dist_nm = e.speed_kts * (dt_sec / 3600.0);
            e.x_nm += std::sin(e.heading_deg * DEG2RAD) * dist_nm;
            e.y_nm += std::cos(e.heading_deg * DEG2RAD) * dist_nm;

            if (e.is_missile) {
                e.fuel_remaining_nm -= dist_nm;
                if (e.fuel_remaining_nm <= 0.0) {
                    log_event("MISSILE SPLASH: #%u %s ran out of fuel", e.id, e.name);
                    e.alive = false;
                }
            }
        }

        // Publication remains in the server loop after tick returns. Timers
        // are aged once in the platform phase; newly initiated effects are
        // not aged before their own application. Individual activity timing
        // and mechanics remain with their existing roadmap issues.
    }

    void print_debug_telemetry() const {
        std::printf("\n--- ENGINE TELEMETRY [T+%.1fs] ---\n", sim_time);
         for (const auto& e : entities) {
            if (!e.alive) continue;
            std::printf("  #%u [%-4s] %-26s Pos:(%6.2f,%6.2f) HDG:%03.0f SPD:%5.1f DP:%d/%d Radar:%s Def:%s WRA:%s\n",
                        e.id, side_str(e.side), e.name, e.x_nm, e.y_nm,
                        e.heading_deg, e.speed_kts, e.dp, e.max_dp,
                        e.has_current_radar_emission() ? "ON " : "OFF",
                        posture_str(e.defense.posture),
                        wcs_str(e.offense.wcs));
        }
        std::fflush(stdout);
    }

    SnapshotPacket build_snapshot(Side viewer_side) const {
        SnapshotPacket snap{};
        snap.sim_time_sec = sim_time;

        const std::string& client_event =
            viewer_side == Side::Blue ? blue_client_event_line :
            viewer_side == Side::Red ? red_client_event_line : neutral_client_event_line;
        if (!client_event.empty()) {
            std::snprintf(snap.recent_event, sizeof(snap.recent_event), "%s", client_event.c_str());
        }

        for (bool own_pass : {true, false})
        for (const auto& e : entities) {
            if (!e.alive || (e.side == viewer_side) != own_pass) continue;

            bool friendly = (e.side == viewer_side);
            bool detected = friendly;
            bool classified = friendly;
            bool bearing_only = false;
            double bearing_deg = 0.0;
            double bearing_origin_x = 0.0;
            double bearing_origin_y = 0.0;
            double bearing2_deg = 0.0;
            double bearing2_origin_x = 0.0;
            double bearing2_origin_y = 0.0;
            uint8_t esm_bearing_count = 0;
            double esm_lob_max_range = 0.0;

            const SideContact* persisted_contact = nullptr;
            if (!friendly) {
                persisted_contact = contact_for(viewer_side, e.id);
                detected = persisted_contact != nullptr;
                if (persisted_contact) {
                    classified = persisted_contact->classified;
                    bearing_only = persisted_contact->kind == ContactKind::EsmLob || persisted_contact->kind == ContactKind::SonarBearing;
                    bearing_deg = persisted_contact->bearing_deg;
                    bearing_origin_x = persisted_contact->bearing_origin_x_nm;
                    bearing_origin_y = persisted_contact->bearing_origin_y_nm;
                    bearing2_deg = persisted_contact->bearing2_deg;
                    bearing2_origin_x = persisted_contact->bearing2_origin_x_nm;
                    bearing2_origin_y = persisted_contact->bearing2_origin_y_nm;
                    esm_bearing_count = persisted_contact->esm_bearing_count;
                    esm_lob_max_range = persisted_contact->esm_lob_max_range_nm;
                }
            }

            if (detected) {
                ++snap.total_visible_tracks;
                if (snap.track_count >= MAX_SNAPSHOT_TRACKS) continue;
                if (snap.track_count >= snap.tracks.size()) snap.tracks.emplace_back();
                TrackState& t = snap.tracks[snap.track_count++];
                t.id = friendly ? static_cast<uint64_t>(e.id) : persisted_contact->public_handle;
                // Hostile-side affiliation and platform type are not known
                // merely because a sensor has detected an object.
                t.side = friendly ? e.side : Side::Neutral;
                t.affiliation = friendly ? ContactAffiliation::Friendly :
                    (persisted_contact ? persisted_contact->affiliation : ContactAffiliation::Unknown);
                t.is_missile = friendly ? (e.is_missile ? 1 : 0) : 0;
                t.radar_active = friendly ? (e.has_current_radar_emission() ? 1 : 0)
                                          : (persisted_contact && persisted_contact->observed_radar_active ? 1 : 0);
                t.radar_damaged = friendly && e.radar_damaged ? 1 : 0;
                t.radar_emcon = EmconMode::Passive; // No commanded mode for foreign contacts.
                t.classified = classified ? 1 : 0;
                t.platform_identified = friendly || (persisted_contact && persisted_contact->platform_identified) ? 1 : 0;
                t.motion_known = friendly ? 1 :
                    (persisted_contact && persisted_contact->motion_known ? 1 : 0);
                t.solution = friendly ? ContactSolution::Exact :
                    (persisted_contact && (persisted_contact->kind == ContactKind::EsmLob || persisted_contact->kind == ContactKind::SonarBearing) ? ContactSolution::BearingOnly :
                     persisted_contact && (persisted_contact->kind == ContactKind::PassiveFix || persisted_contact->kind == ContactKind::SonarFix) ? ContactSolution::PassiveFix :
                     persisted_contact && persisted_contact->kind == ContactKind::ActiveSonarEcho ? ContactSolution::ActiveSonarEcho :
                     ContactSolution::RadarTrack);
                t.solution_age_sec = persisted_contact
                    ? static_cast<float>(std::max(0.0, sim_time - persisted_contact->last_update_sec))
                    : 0.0f;
                t.bearing_deg = static_cast<float>(bearing_deg);
                t.bearing_origin_x_nm = static_cast<float>(bearing_origin_x);
                t.bearing_origin_y_nm = static_cast<float>(bearing_origin_y);
                t.esm_bearing_count = esm_bearing_count;
                t.esm_live_bearing_count = persisted_contact
                    ? persisted_contact->esm_live_bearing_count : 0;
                t.esm_lob_max_range_nm = static_cast<float>(esm_lob_max_range);
                t.esm_bearing2_deg = static_cast<float>(bearing2_deg);
                t.esm_bearing2_origin_x_nm = static_cast<float>(bearing2_origin_x);
                t.esm_bearing2_origin_y_nm = static_cast<float>(bearing2_origin_y);
                if (bearing_only) {
                    // A LOB has a plot anchor only. Never reconstruct a fix from history.
                    t.x_nm = static_cast<float>(persisted_contact->estimated_x_nm);
                    t.y_nm = static_cast<float>(persisted_contact->estimated_y_nm);
                    t.uncertainty_major_nm = t.uncertainty_minor_nm = 0;
                } else if (!friendly && persisted_contact) {
                    t.x_nm = static_cast<float>(persisted_contact->estimated_x_nm);
                    t.y_nm = static_cast<float>(persisted_contact->estimated_y_nm);
                    t.uncertainty_major_nm = static_cast<float>(persisted_contact->uncertainty_major_nm);
                    t.uncertainty_minor_nm = static_cast<float>(persisted_contact->uncertainty_minor_nm);
                } else {
                    t.x_nm = static_cast<float>(e.x_nm);
                    t.y_nm = static_cast<float>(e.y_nm);
                }
                t.heading_deg = static_cast<float>(friendly ? e.heading_deg :
                    (persisted_contact && persisted_contact->motion_known
                        ? persisted_contact->estimated_heading_deg : 0.0));
                t.speed_kts = static_cast<float>(friendly ? e.speed_kts :
                    (persisted_contact && persisted_contact->motion_known
                        ? persisted_contact->estimated_speed_kts : 0.0));
                t.dp = static_cast<int16_t>(friendly ? e.dp : 0);
                t.max_dp = static_cast<int16_t>(friendly ? e.max_dp : 0);
                t.chaff_count = static_cast<uint8_t>(friendly ? e.chaff_count : 0);
                t.chaff_active = (friendly && e.chaff_timer_sec > 0.0) ? 1 : 0;
                t.gun_cooldown_sec = static_cast<uint8_t>(friendly ? std::ceil(e.gun_cooldown_sec) : 0);
                t.gun_range_nm = static_cast<float>(friendly ? e.gun_range_nm : 0.0);
                t.missile_ammo = static_cast<uint8_t>(friendly ? e.ammo : 0);
                t.alt_missile_ammo = static_cast<uint8_t>(friendly ? e.alt_ammo : 0);
                t.gun_ammo = static_cast<uint16_t>(friendly ? e.gun_ammo : 0);
                t.salvo_cooldown_sec = static_cast<uint8_t>(friendly ? std::ceil(e.salvo_cooldown_sec) : 0);
                t.weapon_range_nm = static_cast<float>(friendly ? e.weapon_range_nm : 0.0);
                if (friendly) {
                    auto add_sensor_state = [&](int id, SensorFamily family, EmconMode mode, bool emitting, bool controllable, const char* name) {
                        if (id <= 0 || t.sensor_count >= MAX_TRACK_SENSORS) return;
                        SensorState& state = t.sensors[t.sensor_count++]; state.sensor_id = static_cast<uint16_t>(id);
                        state.family = family; state.mode = mode; state.emitting = emitting ? 1 : 0; state.controllable = controllable ? 1 : 0;
                        std::snprintf(state.name, sizeof(state.name), "%s", name ? name : "Sensor");
                    };
                    for (const auto& radar : e.radars) add_sensor_state(radar.sensor_id, SensorFamily::Radar,
                        radar.mode_overridden ? radar.operating_mode : e.emcon_mode,
                        radar.mode_overridden ? radar.active_emitting : e.radar_active, !e.radar_damaged, radar.name);
                    for (const auto& sonar : e.sonars) add_sensor_state(sonar.sensor_id, SensorFamily::Sonar,
                        sonar.operating_mode, sonar.active_emitting, sonar.active_capable, sonar.name);
                    for (const auto& receiver : e.esm_receivers) add_sensor_state(receiver.sensor_id, SensorFamily::ESM,
                        EmconMode::Passive, false, false, receiver.name);
                    for (size_t sig = 0; sig < 5; ++sig) {
                        double best = 0.0;
                        for (const auto& radar : e.radars)
                            if (radar.surface_search)
                                best = std::max(best, game_radar_range(radar.surface_detection_nm[sig]));
                        t.surface_radar_range_nm[sig] = static_cast<float>(best);
                    }
                    t.active_sonar_range_nm = static_cast<float>(e.active_sonar_range_nm);
                    t.esm_range_nm = static_cast<float>(game_esm_range(e.esm_range_nm));
                    t.radar_emcon = e.emcon_mode;
                }
                if (friendly) {
                    std::snprintf(t.weapon_name, sizeof(t.weapon_name), "%s", e.weapon_name);
                    std::snprintf(t.alt_weapon_name, sizeof(t.alt_weapon_name), "%s", e.alt_weapon_name);
                    auto add_weapon = [&](uint8_t id, uint8_t type, const char* name, int ammo,
                                          int max_ammo, double range, double speed, int damage,
                                          double cooldown) {
                        if (!name || name[0] == '\0' || t.weapon_count >= MAX_TRACK_WEAPONS) return;
                        WeaponState& w = t.weapons[t.weapon_count++];
                        w.weapon_id = id;
                        w.weapon_type = type;
                        w.ammo = static_cast<uint8_t>(std::clamp(ammo, 0, 255));
                        w.ready = (ammo > 0 && cooldown <= 0.0) ? 1 : 0;
                        w.max_ammo = static_cast<uint16_t>(std::clamp(max_ammo, 0, 65535));
                        w.cooldown_sec = static_cast<uint8_t>(std::clamp(static_cast<int>(std::ceil(cooldown)), 0, 255));
                        w.range_nm = static_cast<float>(range);
                        w.speed_kts = static_cast<float>(speed);
                        w.damage_dp = static_cast<int16_t>(damage);
                        std::snprintf(w.name, sizeof(w.name), "%s", name);
                    };
                    add_weapon(0, 1, e.weapon_name, e.ammo, e.max_ammo, e.weapon_range_nm,
                               e.weapon_speed_kts, e.weapon_damage_dp, 0.0);
                    add_weapon(1, 1, e.alt_weapon_name, e.alt_ammo, e.alt_max_ammo, e.alt_weapon_range_nm,
                               e.alt_weapon_speed_kts, e.alt_weapon_damage_dp, 0.0);
                    add_weapon(2, 2, e.gun_name, e.gun_ammo, e.gun_max_ammo,
                               e.gun_range_nm, 0.0, e.gun_damage_dp, e.gun_cooldown_sec);
                    for (const auto& inventory : e.inventory_only_weapons) {
                        if (t.weapon_count >= MAX_TRACK_WEAPONS) break;
                        t.weapons[t.weapon_count++] = inventory;
                    }
                }
                t.defense = friendly ? e.defense : DefenseDoctrine{};
                t.offense = friendly ? e.offense : OffenseDoctrine{};
                const std::string display_name = friendly || t.platform_identified
                    ? std::string(e.name)
                    : contact_designators.format(
                        persisted_contact ? persisted_contact->contact_type : std::string("unknown"),
                        persisted_contact ? persisted_contact->track_number : 0);
                std::snprintf(t.label, sizeof(t.label), "%s", display_name.c_str());
            }
        }
        return snap;
    }

private:
    // Retain issued handles after contact expiry so a stale client reference
    // can never be reassigned to a different contact during this simulation.
    std::set<uint64_t> issued_contact_handles;

    void update_esm_state(Side viewer_side, SideContact& contact,
                          const Entity& target, uint8_t current_count) {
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
                          side_str(viewer_side), designation.c_str());
        } else if (current_count == 1 && previous_count == 2) {
            std::snprintf(client_msg, sizeof(client_msg),
                          "ESM [%s]: %s FIX NO LONGER VALID (1 current LOB; retained position aging)",
                          side_str(viewer_side), designation.c_str());
        } else if (current_count == 1) {
            std::snprintf(client_msg, sizeof(client_msg),
                          "ESM [%s]: %s EMITTER DETECTED (1 LOB; no passive range fix)",
                          side_str(viewer_side), designation.c_str());
        } else {
            std::snprintf(client_msg, sizeof(client_msg),
                          "ESM [%s]: %s EMISSION LOST (0 current LOBs; retained track aging)",
                          side_str(viewer_side), designation.c_str());
        }
        std::snprintf(server_msg, sizeof(server_msg), "%s [TRUE: %s]",
                      client_msg, target.name);
        log_side_sensor_event(viewer_side, client_msg, server_msg);
    }

    // Nominal/eligibility range: scenario visibility and authored terrain
    // restrictions apply here. Weather is deliberately excluded; rain degrades
    // the probability of a successful return without silently moving the range
    // boundary. ESM retains its separate weather-adjusted reach.
    double game_radar_range(double envelope) const {
        return std::min(envelope * game_radar_visibility_scale,
                        game_radar_visibility_limit_nm);
    }

    double game_esm_range(double envelope) const {
        return envelope * game_sensor_environment.weather.esm;
    }

    // Mark a scan once per physical sensor per observation phase, not once
    // per target or viewer. Missed boundaries coalesce to the current phase;
    // no fabricated historical observations are generated.
    void schedule_radar_scans() {
        for (auto& observer : entities) {
            for (auto& radar : observer.radars) {
                radar.scan_due = false;
                const bool transmitting = radar.mode_overridden ? radar.active_emitting : observer.radar_active;
                if (!observer.alive || observer.is_missile || !observer.vertical.electromagnetic_exposed() || !transmitting ||
                    observer.radar_damaged || !(radar.scan_interval_sec > 0.0) ||
                    !std::isfinite(radar.scan_interval_sec)) {
                    radar.next_scan_sec = -1.0;
                    continue;
                }
                if (radar.next_scan_sec < 0.0) radar.next_scan_sec = sim_time;
                if (sim_time + 1e-9 < radar.next_scan_sec) continue;
                radar.scan_due = true;
                const double skipped = std::max(0.0, sim_time - radar.next_scan_sec);
                radar.next_scan_sec += (std::floor(skipped / radar.scan_interval_sec) + 1.0) * radar.scan_interval_sec;
                // Protect against floating-point near-boundary and overflow.
                if (radar.next_scan_sec <= sim_time + 1e-9)
                    radar.next_scan_sec = sim_time + radar.scan_interval_sec;
            }
        }
    }

    // Passive receivers and sonars own cadence independently of the
    // simulation tick. Missed boundaries coalesce into one current observation
    // phase; we never fabricate historical sensor observations.
    void schedule_esm_scans() {
        for (auto& observer : entities) {
            for (auto& receiver : observer.esm_receivers) {
                receiver.scan_due = false;
                if (!observer.alive || observer.is_missile || !observer.vertical.electromagnetic_exposed() ||
                    !(receiver.scan_interval_sec > 0.0) ||
                    !std::isfinite(receiver.scan_interval_sec)) {
                    receiver.next_scan_sec = -1.0;
                    continue;
                }
                if (receiver.next_scan_sec < 0.0) receiver.next_scan_sec = sim_time;
                if (sim_time + 1e-9 < receiver.next_scan_sec) continue;
                receiver.scan_due = true;
                const double skipped = std::max(0.0, sim_time - receiver.next_scan_sec);
                receiver.next_scan_sec +=
                    (std::floor(skipped / receiver.scan_interval_sec) + 1.0) *
                    receiver.scan_interval_sec;
                if (receiver.next_scan_sec <= sim_time + 1e-9)
                    receiver.next_scan_sec = sim_time + receiver.scan_interval_sec;
            }
        }
    }

    void schedule_sonar_scans() {
        for (auto& observer : entities) {
            for (auto& sonar : observer.sonars) {
                sonar.scan_due = false;
                const bool can_listen = sonar.passive_capable;
                const bool can_active_scan = sonar.active_capable && sonar.active_emitting;
                if (!observer.alive || observer.is_missile ||
                    (!can_listen && !can_active_scan) ||
                    !(sonar.scan_interval_sec > 0.0) ||
                    !std::isfinite(sonar.scan_interval_sec)) {
                    sonar.next_scan_sec = -1.0;
                    continue;
                }
                if (sonar.next_scan_sec < 0.0) sonar.next_scan_sec = sim_time;
                if (sim_time + 1e-9 < sonar.next_scan_sec) continue;
                sonar.scan_due = true;
                const double skipped = std::max(0.0, sim_time - sonar.next_scan_sec);
                sonar.next_scan_sec +=
                    (std::floor(skipped / sonar.scan_interval_sec) + 1.0) *
                    sonar.scan_interval_sec;
                if (sonar.next_scan_sec <= sim_time + 1e-9)
                    sonar.next_scan_sec = sim_time + sonar.scan_interval_sec;
            }
        }
    }

public:
    // Pure SONAR geometry result/helper is public so deterministic geometry
    // regression tests can validate it without reaching through simulation state.
    struct SonarBearingFix {
        bool valid = false;
        double x_nm = 0.0, y_nm = 0.0;
        double uncertainty_major_nm = 0.0, uncertainty_minor_nm = 0.0;
        SonarObservation first{}, second{};
    };

    // One bearing per observing platform: multiple arrays on a single ship
    // are evidence, but cannot manufacture a second geometric baseline.
    static SonarBearingFix select_sonar_bearing_fix(
        const std::vector<SonarObservation>& source, double now_sec) {
        constexpr double MAX_AGE_SEC = 30.0, MAX_SKEW_SEC = 15.0;
        constexpr double MIN_CROSSING_DEG = 15.0;
        constexpr double RAD = 3.14159265358979323846 / 180.0;
        std::vector<SonarObservation> candidates;
        for (const auto& o : source) {
            if ((o.kind != SonarObservationKind::Bearing &&
                 o.kind != SonarObservationKind::BearingRange) ||
                !o.sharing_eligible || !o.observer_id ||
                !std::isfinite(o.time_sec) || now_sec - o.time_sec < -1e-9 ||
                now_sec - o.time_sec > MAX_AGE_SEC ||
                !std::isfinite(o.measured_bearing_deg)) continue;
            candidates.push_back(o);
        }
        std::sort(candidates.begin(), candidates.end(),
            [](const SonarObservation& a, const SonarObservation& b) {
                if (a.observer_id != b.observer_id) return a.observer_id < b.observer_id;
                if (a.time_sec != b.time_sec) return a.time_sec > b.time_sec;
                return a.bearing_sigma_deg < b.bearing_sigma_deg;
            });
        std::vector<SonarObservation> independent;
        for (const auto& o : candidates)
            if (independent.empty() || independent.back().observer_id != o.observer_id)
                independent.push_back(o);

        SonarBearingFix best{};
        double best_geometry = -1.0;
        for (size_t i = 0; i < independent.size(); ++i) {
            for (size_t j = i + 1; j < independent.size(); ++j) {
                const auto& a = independent[i]; const auto& b = independent[j];
                if (std::abs(a.time_sec - b.time_sec) > MAX_SKEW_SEC) continue;
                const double aa = a.measured_bearing_deg * RAD;
                const double ba = b.measured_bearing_deg * RAD;
                const double adx = std::sin(aa), ady = std::cos(aa);
                const double bdx = std::sin(ba), bdy = std::cos(ba);
                const double cross = adx * bdy - ady * bdx;
                const double acute = std::asin(std::min(1.0, std::abs(cross))) / RAD;
                if (acute < MIN_CROSSING_DEG) continue;
                const double qx = b.observer_x_nm - a.observer_x_nm;
                const double qy = b.observer_y_nm - a.observer_y_nm;
                if (std::abs(cross) < 1e-9) continue;
                const double ta = (qx * bdy - qy * bdx) / cross;
                const double tb = (qx * ady - qy * adx) / cross;
                if (!(ta > 0.0) || !(tb > 0.0) ||
                    !std::isfinite(ta) || !std::isfinite(tb)) continue;
                const double geometry = std::abs(cross);
                if (geometry <= best_geometry) continue;
                best_geometry = geometry;
                best.valid = true;
                best.x_nm = a.observer_x_nm + ta * adx;
                best.y_nm = a.observer_y_nm + ta * ady;
                const double sa = std::max(0.1, a.bearing_sigma_deg) * RAD;
                const double sb = std::max(0.1, b.bearing_sigma_deg) * RAD;
                const double sigma = std::max(0.15,
                    (ta * sa + tb * sb) / std::max(geometry, 0.1));
                best.uncertainty_major_nm = std::min(50.0, sigma);
                best.uncertainty_minor_nm = std::min(50.0, sigma * 0.5);
                best.first = a; best.second = b;
            }
        }
        return best;
    }

private:
    static void select_sonar_bearing_only(SideContact& c) {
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

    static void select_bearing_only(SideContact& c) {
        c.kind = ContactKind::EsmLob;
        c.motion_known = false;
        c.fcs_quality = FireControlQuality::BearingOnly;
        c.last_update_sec = c.last_esm_observation_sec;
        const double anchor = std::min(30.0, c.esm_lob_max_range_nm);
        c.estimated_x_nm = c.bearing_origin_x_nm + anchor * std::sin(c.bearing_deg * game_esm::rad);
        c.estimated_y_nm = c.bearing_origin_y_nm + anchor * std::cos(c.bearing_deg * game_esm::rad);
        c.uncertainty_major_nm = c.uncertainty_minor_nm = 0;
    }

    // GR-014: interpret each observer's organic knowledge before side fusion.
    // Detailed promotion rules remain deliberately separate from this refactor.
    void assess_platform_classification(PlatformContactRecord& contact) {
        if (!contact_designators.contains(contact.contact_type))
            contact.contact_type = "unknown";
        contact.classified = contact.contact_type != "unknown";
    }
    void assess_platform_affiliation(PlatformContactRecord& contact) {
        (void)contact; // Future evidence/IFF/operator rules enter here.
    }
    void assess_platform_pid(PlatformContactRecord& contact) {
        if (!contact.classified) contact.platform_identified = false;
    }
    void process_platform_contact_knowledge() {
        for (auto& [side, observers] : platform_contacts) {
            (void)side;
            for (auto& [observer_id, targets] : observers) {
                (void)observer_id;
                for (auto& [target_id, contact] : targets) {
                    (void)target_id;
                    assess_platform_classification(contact);
                    assess_platform_affiliation(contact);
                    assess_platform_pid(contact);
                }
            }
        }
    }
    void assess_side_classification(Side viewer_side) {
        auto& contacts = viewer_side == Side::Blue ? blue_contacts :
            viewer_side == Side::Red ? red_contacts : neutral_contacts;
        const auto logs = platform_contacts.find(viewer_side);
        if (logs == platform_contacts.end()) return;
        for (auto& [target_id, side_contact] : contacts) {
            for (const auto& [observer_id, targets] : logs->second) {
                (void)observer_id;
                const auto local = targets.find(target_id);
                if (local == targets.end() || !local->second.classified) continue;
                side_contact.classified = true;
                side_contact.contact_type = local->second.contact_type;
                break;
            }
        }
    }
    void assess_side_affiliation(Side viewer_side) {
        (void)viewer_side; // Preserve current manual side assessment.
    }
    void assess_side_pid(Side viewer_side) {
        auto& contacts = viewer_side == Side::Blue ? blue_contacts :
            viewer_side == Side::Red ? red_contacts : neutral_contacts;
        const auto logs = platform_contacts.find(viewer_side);
        if (logs == platform_contacts.end()) return;
        for (auto& [target_id, side_contact] : contacts) {
            for (const auto& [observer_id, targets] : logs->second) {
                (void)observer_id;
                const auto local = targets.find(target_id);
                if (local != targets.end() && local->second.platform_identified) {
                    side_contact.platform_identified = true;
                    break;
                }
            }
        }
    }
    void process_side_contact_knowledge() {
        for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            assess_side_classification(side);
            assess_side_affiliation(side);
            assess_side_pid(side);
        }
    }

    void maintain_side_tracks() {
        constexpr double DEG2RAD_TRACK = 3.14159265358979323846 / 180.0;
        for (auto* contacts : {&blue_contacts, &red_contacts, &neutral_contacts}) {
            for (auto& [target_id, contact] : *contacts) {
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
                    contact.uncertainty_major_nm += dt * 0.002;
                    contact.uncertainty_minor_nm += dt * 0.001;
                }
                contact.track_state_sec = sim_time;
            }
        }
    }

    // GR-014 2.1: phase-local environmental inputs, independent of sensor rolls.
    struct DetectionEnvironment {
        OperatingDomain observer_domain;
        OperatingDomain target_domain;
        bool electromagnetic_path;
        double radar_terrain;
        double esm_terrain;
        double radar_weather;
        double horizon_nm;
    };

    DetectionEnvironment evaluate_detection_environment(
            const Entity& observer, const Entity& target) const {
        const auto horizon = GameSensorEnvironment::evaluate_horizon(
            observer.vertical, observer.game_horizon_category,
            target.vertical, target.game_horizon_category,
            game_horizon_catalog, game_surface_horizon_scale_nm);
        const auto terrain = game_sensor_environment.terrain_factors(
            observer.x_nm, observer.y_nm, target.x_nm, target.y_nm, horizon.near_surface_pair);
        return {observer.vertical.domain, target.vertical.domain, horizon.applicable,
            terrain.radar, terrain.esm,
            std::clamp(game_sensor_environment.weather.radar, 0.0, 1.0),
            horizon.limit_nm};
    }

    void evaluate_sensors() {
        schedule_radar_scans();
        schedule_esm_scans();
        schedule_sonar_scans();
        constexpr double CONTACT_DROP_SEC = 180.0;
        // GR-011: debounce marginal cross-fix geometry. This does not create a
        // new position; it only holds the last accepted fix while two fresh
        // LOBs continue to be observed. Persistent bad geometry still demotes.
        constexpr double ESM_FIX_HOLD_SEC = 6.0;
        for (Side viewer_side : {Side::Blue, Side::Red, Side::Neutral}) {
            auto& contacts = viewer_side == Side::Blue ? blue_contacts :
                viewer_side == Side::Red ? red_contacts : neutral_contacts;
            for (auto it = contacts.begin(); it != contacts.end();) {
                const double age = sim_time - it->second.last_update_sec;
                const double evidence_age = sim_time - it->second.last_evidence_sec;
                if (evidence_age > CONTACT_DROP_SEC) {
                    const Entity* lost_target = nullptr;
                    for (const auto& entity : entities)
                        if (entity.id == it->first) { lost_target = &entity; break; }
                    if (lost_target) {
                        const std::string designation = contact_designators.format(
                            it->second.contact_type, it->second.track_number);
                        char client_msg[256]{}, server_msg[384]{};
                        std::snprintf(client_msg, sizeof(client_msg),
                                      "TRACK [%s]: LOST %s (track stale %.0fs)",
                                      side_str(viewer_side), designation.c_str(), evidence_age);
                        std::snprintf(server_msg, sizeof(server_msg),
                                      "TRACK [%s]: LOST %s [ENTITY #%u TRUE: %s] (track stale %.0fs)",
                                      side_str(viewer_side), designation.c_str(),
                                      it->first, lost_target->name, evidence_age);
                        log_side_sensor_event(viewer_side, client_msg, server_msg);
                    } else {
                        const std::string designation = contact_designators.format(
                            it->second.contact_type, it->second.track_number);
                        char client_msg[256]{}, server_msg[384]{};
                        std::snprintf(client_msg, sizeof(client_msg),
                                      "TRACK [%s]: LOST %s (track stale %.0fs)",
                                      side_str(viewer_side), designation.c_str(), evidence_age);
                        std::snprintf(server_msg, sizeof(server_msg),
                                      "%s [ENTITY #%u]", client_msg, it->first);
                        log_side_sensor_event(viewer_side, client_msg, server_msg);
                    }
                    it = contacts.erase(it);
                } else {
                    auto& c = it->second;
                    if (c.esm_bearing_count && sim_time - c.last_esm_observation_sec > CONTACT_DROP_SEC) {
                        c.esm_bearing_count = 0;
                        c.esm_sensor1_id = c.esm_sensor2_id = 0;
                        c.esm_receiver1_id = c.esm_receiver2_id = 0;
                        c.bearing_deg = c.bearing_origin_x_nm = c.bearing_origin_y_nm = 0;
                        c.bearing2_deg = c.bearing2_origin_x_nm = c.bearing2_origin_y_nm = 0;
                        c.esm_lob_max_range_nm = 0;
                    }
                    if (age > CONTACT_DROP_SEC && c.esm_bearing_count == 1 && c.kind != ContactKind::EsmLob)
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
            // Expire only the individual platform's own stale custody. The
            // fused side contact has its own lifecycle below and remains valid
            // while any platform continues to provide fresh evidence.
            auto side_logs = platform_contacts.find(viewer_side);
            if (side_logs != platform_contacts.end()) {
                for (auto platform = side_logs->second.begin(); platform != side_logs->second.end();) {
                    for (auto local = platform->second.begin(); local != platform->second.end();) {
                        if (sim_time - local->second.last_evidence_sec > CONTACT_DROP_SEC)
                            local = platform->second.erase(local);
                        else
                            ++local;
                    }
                    if (platform->second.empty()) platform = side_logs->second.erase(platform);
                    else ++platform;
                }
            }
            // Snapshot the actual transmitting radar emitters for this detection
            // phase. ESM receivers consume this phase-local signal list rather
            // than treating every scenario entity as a possible emitter.
            std::map<uint32_t, std::vector<ActiveEmitter>> active_emissions;
            active_sonar_emissions.clear();
            for (const auto& emitter : entities) {
                // Acoustic emissions do not depend on radar, mast exposure or
                // the electromagnetic horizon.
                if (!emitter.alive || emitter.is_missile) continue;
                for (const auto& sonar : emitter.sonars) {
                    if (sonar.active_capable && sonar.active_emitting && sonar.active_range_nm > 0.0)
                        active_sonar_emissions.push_back({emitter.id, emitter.side, sonar.sensor_id,
                            sonar.active_range_nm, sonar.surface_search, sonar.submarine_search, sim_time});
                }
                if (!emitter.has_current_radar_emission()) continue;
                if (emitter.radars.empty() && emitter.platform_source_id == 0) {
                    active_emissions[emitter.id].push_back({emitter.id, 0,
                        game_esm::Emission::Standard,
                        game_esm::emission_factor(game_esm::Emission::Standard)});
                    continue;
                }
                for (const auto& transmitter : emitter.radars) {
                    const bool transmitting = transmitter.mode_overridden
                        ? transmitter.active_emitting : emitter.radar_active;
                    if (!transmitting) continue;
                    const double factor = game_esm::emission_factor(transmitter.emission);
                    if (factor <= 0.0) continue;
                    active_emissions[emitter.id].push_back({emitter.id,
                        transmitter.sensor_id, transmitter.emission, factor});
                }
            }

            for (const auto& target : entities) {
                if (!target.alive || target.side == viewer_side) continue;
                bool radar_detected = false;
                double radar_range = 0.0;
                double best_radar_probability = -1.0;
                double measured_radar_range = 0.0;
                const Entity* radar_reporter = nullptr;
                const RadarSensorRuntime* reporting_radar = nullptr;
                std::vector<RadarObservation> successful_radar_observations;
                std::vector<SonarObservation> successful_sonar_observations;
                std::vector<SonarObservation> successful_active_sonar_observations;
                std::vector<game_esm::Bearing> observations;
                const auto prior = contacts.find(target.id);
                bool between_scans = false;

                for (const auto& sensor : entities) {
                    if (!sensor.alive || sensor.is_missile || sensor.side != viewer_side) continue;
                    const double d = distance(sensor, target);
                    const size_t signature = static_cast<size_t>(target.radar_signature);
                    const auto environment = evaluate_detection_environment(sensor, target);
                    for (const auto& radar : sensor.radars) {
                        if (!radar.scan_due) {
                            if (prior != contacts.end() && radar.next_scan_sec > sim_time &&
                                prior->second.radar_valid_until_sec > sim_time + 1e-9 &&
                                prior->second.previous_radar_observer_id == sensor.id &&
                                prior->second.previous_radar_sensor_id == radar.sensor_id)
                                between_scans = true;
                            continue;
                        }
                        if (!environment.electromagnetic_path) continue;
                        const bool airborne = environment.target_domain == OperatingDomain::Air;
                        // Domain eligibility is internal game truth, never classification evidence.
                        double envelope = 0.0;
                        if (airborne && radar.air_search)
                            envelope = radar.air_detection_nm[signature];
                        else if (!airborne && radar.surface_search)
                            envelope = radar.surface_detection_nm[signature];
                        // Terrain is an eligibility condition, not a weather
                        // probability modifier. A zero factor is a hard block
                        // (for example, an island); partial factors reduce the
                        // path's effective envelope.
                        if (environment.radar_terrain <= 0.0) continue;
                        envelope = game_radar_range(envelope * environment.radar_terrain);
                        const double eligible_range = std::min(envelope, environment.horizon_nm);
                        if (eligible_range <= 0.0 || d > eligible_range + 1e-9) continue;

                        // Weather is evaluated only after geometric/range
                        // eligibility. It degrades the chance of a return but
                        // does not make an otherwise in-envelope target vanish
                        // from the nominal detection envelope.
                        const double weather_detection_factor =
                            environment.radar_weather;
                        const double detection_probability = std::clamp(
                            game_radar_detection_probability(d, eligible_range) *
                                weather_detection_factor,
                            0.0, 1.0);
                        const double detection_roll = game_radar_detection_roll(
                            target.id, sensor.id, radar.sensor_id, sim_time);
                        if (detection_roll >= detection_probability) continue;

                        // Every radar that succeeds contributes its own event.
                        // Measurement noise is keyed to this sensor, not to the
                        // selected fused-track reporter.
                        const double dx = target.x_nm - sensor.x_nm;
                        const double dy = target.y_nm - sensor.y_nm;
                        const double true_bearing = std::fmod(
                            std::atan2(dx, dy) * 180.0 / 3.14159265358979323846 + 360.0,
                            360.0);
                        const uint32_t noise_key = target.id * 31u +
                            static_cast<uint32_t>(radar.sensor_id) * 17u + sensor.id * 13u;
                        const double range_error_nm =
                            (static_cast<int>(noise_key % 5u) - 2) * 0.1;
                        const double bearing_error_deg =
                            (static_cast<int>((noise_key / 5u) % 5u) - 2) * 0.1;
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
                        successful_radar_observations.push_back(observation);

                        // Select the strongest successful observation as the
                        // current primary solution. Other successes remain
                        // independently recorded and do not create duplicate tracks.
                        if (!reporting_radar || detection_probability > best_radar_probability ||
                            (detection_probability == best_radar_probability &&
                             std::tie(sensor.id, radar.sensor_id) <
                             std::tie(radar_reporter->id, reporting_radar->sensor_id))) {
                            radar_detected = true;
                            radar_range = d;
                            radar_reporter = &sensor;
                            reporting_radar = &radar;
                            best_radar_probability = detection_probability;
                        }
                    }
                    // Passive sonar evaluates each physical array independently.
                    // Only target-noise evidence is consumed here; active echoes
                    // and AIR intercepts are separate later work packages.
                    for (const auto& sonar : sensor.sonars) {
                        if (!sonar.scan_due || !sonar.passive_capable) continue;
                        const bool domain_eligible = target.is_submarine
                            ? sonar.submarine_search : sonar.surface_search;
                        if (!domain_eligible) continue;
                        const double probability = game_passive_sonar_detection_probability(
                            d, sonar.passive_range_nm, target);
                        if (probability <= 0.0) continue;
                        const double roll = game_sonar_detection_roll(
                            target.id, sensor.id, sonar.sensor_id, sim_time);
                        if (roll >= probability) continue;

                        const double true_bearing = std::fmod(
                            std::atan2(target.x_nm - sensor.x_nm,
                                       target.y_nm - sensor.y_nm) / game_esm::rad + 360.0,
                            360.0);
                        const uint64_t noise_key =
                            (static_cast<uint64_t>(target.id) << 32) ^
                            (static_cast<uint64_t>(sensor.id) << 16) ^
                            static_cast<uint32_t>(sonar.sensor_id) ^
                            static_cast<uint64_t>(std::floor(sim_time * 1000.0 + 0.5));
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
                        successful_sonar_observations.push_back(observation);
                    }

                    // Active echo evaluation is distinct from passive listening.
                    for (const auto& sonar : sensor.sonars) {
                        if (!sonar.scan_due || !sonar.active_capable || !sonar.active_emitting) continue;
                        const bool eligible = target.is_submarine ? sonar.submarine_search : sonar.surface_search;
                        if (!eligible) continue;
                        const double probability = game_active_sonar_detection_probability(d, sonar.active_range_nm, target);
                        if (probability <= 0.0) continue;
                        const double roll = game_active_sonar_detection_roll(target.id, sensor.id, sonar.sensor_id, sim_time);
                        if (roll >= probability) continue;
                        const double true_bearing = std::fmod(
                            std::atan2(target.x_nm - sensor.x_nm, target.y_nm - sensor.y_nm) /
                                game_esm::rad + 360.0, 360.0);
                        const uint64_t key = (static_cast<uint64_t>(target.id) << 32) ^
                            (static_cast<uint64_t>(sensor.id) << 16) ^ static_cast<uint32_t>(sonar.sensor_id) ^
                            static_cast<uint64_t>(std::floor(sim_time * 1000.0 + 0.5)) ^ 0xA5A5A5A55A5A5A5Aull;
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
                        successful_active_sonar_observations.push_back(observation);
                    }

                    // ESM consumes only this phase's actual transmitting-emitter
                    // list. Each physical receiver independently evaluates each
                    // active signal; the receiver's own radar mode is irrelevant.
                    const auto signals = active_emissions.find(target.id);
                    if (!environment.electromagnetic_path || signals == active_emissions.end() || d <= 0) continue;
                    // Compatibility for older in-memory test fixtures and
                    // synthetic entities that predate per-receiver catalog data.
                    std::vector<ESMReceiverRuntime> legacy_receiver;
                    const std::vector<ESMReceiverRuntime>* receiver_list = &sensor.esm_receivers;
                    if (receiver_list->empty() && sensor.esm_range_nm > 0.0) {
                        ESMReceiverRuntime fallback{};
                        fallback.nominal_range_nm = sensor.esm_range_nm;
                        fallback.bearing_error_deg = sensor.esm_error_deg;
                        fallback.generation = sensor.esm_generation;
                        fallback.scan_due = true; // Legacy fixtures observe every phase.
                        std::snprintf(fallback.name, sizeof(fallback.name), "%s",
                            sensor.esm_sensor_name[0] ? sensor.esm_sensor_name : "ESM");
                        legacy_receiver.push_back(fallback);
                        receiver_list = &legacy_receiver;
                    }
                    for (const auto& receiver : *receiver_list) {
                        if (!receiver.scan_due) continue;
                        const double nominal_esm = game_esm_range(receiver.nominal_range_nm);
                        if (nominal_esm <= 0.0) continue;
                        const double esm_horizon = environment.horizon_nm *
                            game_esm::horizon_factor(receiver.generation);
                        const double cap = std::min(receiver.nominal_range_nm, esm_horizon);
                        double eligible_esm = 0.0;
                        // Multiple transmitters on one platform are distinct
                        // signals, but this receiver contributes one bearing
                        // measurement for that platform/phase. Use the strongest
                        // currently eligible signal without duplicating geometry.
                        for (const auto& signal : signals->second)
                            eligible_esm = std::max(eligible_esm,
                                game_esm_range(cap) * environment.esm_terrain * signal.detectability_factor);
                        if (d > eligible_esm) continue;
                        const double angle = std::atan2(target.x_nm - sensor.x_nm,
                            target.y_nm - sensor.y_nm) / game_esm::rad;
                        const uint32_t measurement_key = sensor.id * 65537u ^
                            static_cast<uint32_t>(receiver.sensor_id);
                        observations.push_back({sensor.id, sensor.x_nm, sensor.y_nm,
                            game_esm::measure(angle, receiver.bearing_error_deg,
                                measurement_key, sim_time),
                            receiver.bearing_error_deg, nominal_esm, eligible_esm,
                            sensor.esm_share && receiver.generation != game_esm::Generation::Basic,
                            sim_time, receiver.sensor_id});
                    }
                }

                // Persist every successful observation in the detecting
                // platform's own custody log before fusing the current phase.
                // A platform that did not detect this target receives no update
                // merely because another friendly platform did.
                auto& platform_logs = platform_contacts[viewer_side];
                for (const auto& observation : successful_radar_observations) {
                    auto& local = platform_logs[observation.observer_id][target.id];
                    local.target_id = target.id;
                    local.observer_id = observation.observer_id;
                    if (local.created_sec < 0.0) local.created_sec = sim_time;
                    local.last_evidence_sec = sim_time;
                    local.radar_observations.erase(std::remove_if(
                        local.radar_observations.begin(), local.radar_observations.end(),
                        [&](const RadarObservation& old) {
                            return old.sensor_id == observation.sensor_id;
                        }), local.radar_observations.end());
                    local.radar_observations.push_back(observation);
                    if (local.radar_observations.size() > 32) {
                        std::sort(local.radar_observations.begin(), local.radar_observations.end(),
                            [](const RadarObservation& a, const RadarObservation& b) {
                                return a.time_sec > b.time_sec;
                            });
                        local.radar_observations.resize(32);
                    }
                }
                for (const auto& observation : successful_sonar_observations) {
                    auto& local = platform_logs[observation.observer_id][target.id];
                    local.target_id = target.id;
                    local.observer_id = observation.observer_id;
                    if (local.created_sec < 0.0) local.created_sec = sim_time;
                    local.last_evidence_sec = sim_time;
                    local.sonar_observations.erase(std::remove_if(
                        local.sonar_observations.begin(), local.sonar_observations.end(),
                        [&](const SonarObservation& old) {
                            return old.sensor_id == observation.sensor_id;
                        }), local.sonar_observations.end());
                    local.sonar_observations.push_back(observation);
                    if (local.sonar_observations.size() > 32) {
                        std::sort(local.sonar_observations.begin(), local.sonar_observations.end(),
                            [](const SonarObservation& a, const SonarObservation& b) {
                                return a.time_sec > b.time_sec;
                            });
                        local.sonar_observations.resize(32);
                    }
                }
                for (const auto& observation : successful_active_sonar_observations) {
                    auto& local = platform_logs[observation.observer_id][target.id];
                    local.target_id = target.id; local.observer_id = observation.observer_id;
                    if (local.created_sec < 0.0) local.created_sec = sim_time;
                    local.last_evidence_sec = sim_time;
                    local.active_sonar_observations.erase(std::remove_if(local.active_sonar_observations.begin(),
                        local.active_sonar_observations.end(), [&](const SonarObservation& old) {
                            return old.sensor_id == observation.sensor_id;
                        }), local.active_sonar_observations.end());
                    local.active_sonar_observations.push_back(observation);
                    if (local.active_sonar_observations.size() > 32) {
                        std::sort(local.active_sonar_observations.begin(), local.active_sonar_observations.end(),
                            [](const SonarObservation& a, const SonarObservation& b) { return a.time_sec > b.time_sec; });
                        local.active_sonar_observations.resize(32);
                    }
                }
                for (const auto& observation : observations) {
                    auto& local = platform_logs[observation.observer][target.id];
                    local.target_id = target.id;
                    local.observer_id = observation.observer;
                    if (local.created_sec == 0.0) local.created_sec = sim_time;
                    local.last_evidence_sec = sim_time;
                    local.esm_observations.erase(std::remove_if(
                        local.esm_observations.begin(), local.esm_observations.end(),
                        [&](const game_esm::Bearing& old) {
                            return old.receiver_sensor_id == observation.receiver_sensor_id;
                        }), local.esm_observations.end());
                    local.esm_observations.push_back(observation);
                    if (local.esm_observations.size() > 32) {
                        std::sort(local.esm_observations.begin(), local.esm_observations.end(),
                            [](const game_esm::Bearing& a, const game_esm::Bearing& b) {
                                return a.time_sec > b.time_sec;
                            });
                        local.esm_observations.resize(32);
                    }
                }

                // A scheduled receiver owns the validity boundary for its
                // retained sample. If it scanned this phase and did not produce
                // a new observation for this target, invalidate that receiver's
                // old platform-local sample now. Otherwise the stale sample can
                // be reused on the following non-scan tick and resurrect a lost
                // emitter.
                for (auto& [observer_id, targets] : platform_logs) {
                    auto local_it = targets.find(target.id);
                    if (local_it == targets.end()) continue;
                    const auto observer_it = std::find_if(entities.begin(), entities.end(),
                        [observer_id](const Entity& e) { return e.id == observer_id; });
                    if (observer_it == entities.end()) continue;
                    auto& local_esm = local_it->second.esm_observations;
                    local_esm.erase(std::remove_if(local_esm.begin(), local_esm.end(),
                        [&](const game_esm::Bearing& old) {
                            const auto receiver_it = std::find_if(
                                observer_it->esm_receivers.begin(), observer_it->esm_receivers.end(),
                                [&](const ESMReceiverRuntime& receiver) {
                                    return receiver.sensor_id == old.receiver_sensor_id;
                                });
                            if (receiver_it == observer_it->esm_receivers.end() ||
                                !receiver_it->scan_due)
                                return false;
                            return !std::any_of(observations.begin(), observations.end(),
                                [&](const game_esm::Bearing& current) {
                                    return current.observer == observer_id &&
                                        current.receiver_sensor_id == old.receiver_sensor_id &&
                                        std::abs(current.time_sec - sim_time) <= 1e-9;
                                });
                        }), local_esm.end());
                }

                // A receiver that is between scheduled scans contributes its
                // most recent still-valid observation. "Not scheduled now" is
                // not evidence that the emitter stopped transmitting.
                // Keep each sample through that receiver's next scheduled scan;
                // a due scan that fails to observe the emitter naturally
                // replaces/invalidates it below instead of creating tick-rate
                // FIX/LOST flapping.
                if (auto side_logs_it = platform_contacts.find(viewer_side);
                    side_logs_it != platform_contacts.end()) {
                    for (const auto& [observer_id, targets] : side_logs_it->second) {
                        const auto local_it = targets.find(target.id);
                        if (local_it == targets.end()) continue;
                        const auto observer_it = std::find_if(entities.begin(), entities.end(),
                            [observer_id](const Entity& e) { return e.id == observer_id; });
                        if (observer_it == entities.end() || !observer_it->alive) continue;
                        for (const auto& old : local_it->second.esm_observations) {
                            const auto receiver_it = std::find_if(
                                observer_it->esm_receivers.begin(), observer_it->esm_receivers.end(),
                                [&](const ESMReceiverRuntime& receiver) {
                                    return receiver.sensor_id == old.receiver_sensor_id;
                                });
                            if (receiver_it == observer_it->esm_receivers.end() ||
                                receiver_it->scan_due || receiver_it->next_scan_sec < 0.0 ||
                                sim_time > receiver_it->next_scan_sec + 1e-9)
                                continue;
                            const bool already_current = std::any_of(
                                observations.begin(), observations.end(),
                                [&](const game_esm::Bearing& current) {
                                    return current.observer == old.observer &&
                                        current.receiver_sensor_id == old.receiver_sensor_id;
                                });
                            if (already_current) continue;
                            auto retained = old;
                            retained.time_sec = sim_time; // current for fusion only; geometry remains sampled.
                            observations.push_back(retained);
                        }
                    }
                }

                const auto fix = game_esm::select(observations, sim_time);
                const auto raw_esm_count = fix.count;
                // Fusion considers the complete current observation set. The
                // v6 wire/display format publishes only the selected best pair.
                const size_t current_fusion_sources = fix.eligible_observation_count;
                const bool hold_prior_fix =
                    raw_esm_count < 2 && current_fusion_sources >= 2 &&
                    prior != contacts.end() &&
                    prior->second.esm_live_bearing_count == 2 &&
                    prior->second.last_valid_esm_fix_sec >= 0.0 &&
                    sim_time - prior->second.last_valid_esm_fix_sec <= ESM_FIX_HOLD_SEC;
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
                if (!radar_detected && esm_count == 0 && successful_sonar_observations.empty() &&
                    successful_active_sonar_observations.empty()) {
                    const auto existing = contacts.find(target.id);
                    if (existing != contacts.end() &&
                        existing->second.esm_live_bearing_count != 0)
                        update_esm_state(viewer_side, existing->second, target, 0);
                    continue;
                }
                const bool existed = contacts.find(target.id) != contacts.end();
                SideContact& contact = contacts[target.id];
                const ContactKind old_kind = contact.kind;

                // Track fusion must not replace a better persisted positional
                // solution with a poorer instantaneous observation. If a
                // passive fix temporarily falls back to one ESM receiver,
                // retain the fix and let normal track aging/degradation handle
                // its quality until a new fix/radar update or stale timeout.
                const bool preserve_better_fix =
                    existed && !radar_detected &&
                    (esm_count == 1 || (between_scans && old_kind == ContactKind::ActiveRadar) ||
                     (old_kind == ContactKind::ActiveRadar &&
                      sim_time - contact.last_update_sec <= 60.0)) &&
                    sim_time - contact.last_update_sec <= CONTACT_DROP_SEC &&
                    (contact.kind == ContactKind::PassiveFix || contact.kind == ContactKind::SonarFix ||
                     contact.kind == ContactKind::ActiveRadar);
                const double prior_solution_update_sec = contact.last_update_sec;
                const double prior_age_update_sec = contact.last_age_update_sec;
                contact.target_id=target.id;
                if (!existed) contact.created_sec = sim_time;
                // Retained ESM samples keep a live contact current between
                // receiver scans, but they are not new evidence. Only a fresh
                // radar return or a receiver that actually scanned and
                // observed the emitter may advance evidence timestamps.
                const bool fresh_esm_observation = std::any_of(
                    observations.begin(), observations.end(),
                    [&](const game_esm::Bearing& observation) {
                        if (std::abs(observation.time_sec - sim_time) > 1e-9) return false;
                        const auto observer_it = std::find_if(entities.begin(), entities.end(),
                            [&](const Entity& observer) { return observer.id == observation.observer; });
                        if (observer_it == entities.end()) return false;
                        // Legacy synthetic fixtures have no physical receiver
                        // catalog and intentionally observe every phase.
                        if (observer_it->esm_receivers.empty())
                            return observer_it->esm_range_nm > 0.0;
                        return std::any_of(observer_it->esm_receivers.begin(),
                            observer_it->esm_receivers.end(),
                            [&](const ESMReceiverRuntime& receiver) {
                                return receiver.sensor_id == observation.receiver_sensor_id &&
                                    receiver.scan_due;
                            });
                    });
                const bool fresh_sonar_observation = !successful_sonar_observations.empty();
                if (radar_detected || fresh_esm_observation || fresh_sonar_observation)
                    contact.last_evidence_sec = sim_time;
                if (fresh_esm_observation)
                    contact.last_esm_observation_sec = sim_time;
                if (raw_esm_count == 2 && fresh_esm_observation)
                    contact.last_valid_esm_fix_sec = sim_time;
                if (contact.public_handle == 0)
                    contact.public_handle = allocate_public_handle();
                if (contact.track_number == 0) {
                    uint32_t& next_number = viewer_side == Side::Blue
                        ? next_blue_contact_number
                        : viewer_side == Side::Red ? next_red_contact_number
                                                   : next_neutral_contact_number;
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
                if (existed) update_esm_state(viewer_side, contact, target, esm_count);
                else contact.esm_live_bearing_count = esm_count;
                const bool was_classified = contact.classified;
                const ContactAffiliation prior_affiliation = contact.affiliation;
                contact.last_update_sec=sim_time;
                contact.last_age_update_sec=sim_time;
                if (hold_prior_fix) {
                    // Fresh bearings are evidence, but the held position is not
                    // a new solution. Preserve its observation/aging clocks.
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
                    contact.sonar_observations.erase(std::remove_if(
                        contact.sonar_observations.begin(), contact.sonar_observations.end(),
                        [&](const SonarObservation& old) {
                            return old.observer_id == observation.observer_id &&
                                   old.sensor_id == observation.sensor_id;
                        }), contact.sonar_observations.end());
                    contact.sonar_observations.push_back(observation);
                    const std::string designation = contact_designators.format(
                        contact.contact_type, contact.track_number);
                    char client_msg[256]{}, server_msg[384]{};
                    std::snprintf(client_msg, sizeof(client_msg),
                        "PASSIVE SONAR [%s]: %s — sensor %d",
                        side_str(viewer_side), designation.c_str(), observation.sensor_id);
                    std::snprintf(server_msg, sizeof(server_msg),
                        "PASSIVE SONAR [%s]: %s — observer #%u sensor %d [ENTITY #%u TRUE: %s]",
                        side_str(viewer_side), designation.c_str(), observation.observer_id,
                        observation.sensor_id, target.id, target.name);
                    log_side_sensor_event(viewer_side, client_msg, server_msg);
                }
                for (const auto& observation : successful_active_sonar_observations) {
                    contact.active_sonar_observations.erase(std::remove_if(contact.active_sonar_observations.begin(),
                        contact.active_sonar_observations.end(), [&](const SonarObservation& old) {
                            return old.observer_id == observation.observer_id && old.sensor_id == observation.sensor_id;
                        }), contact.active_sonar_observations.end());
                    contact.active_sonar_observations.push_back(observation);
                    const std::string designation = contact_designators.format(contact.contact_type, contact.track_number);
                    char client_msg[256]{}, server_msg[384]{};
                    std::snprintf(client_msg, sizeof(client_msg), "ACTIVE SONAR ECHO [%s]: %s — sensor %d",
                        side_str(viewer_side), designation.c_str(), observation.sensor_id);
                    std::snprintf(server_msg, sizeof(server_msg),
                        "ACTIVE SONAR ECHO [%s]: %s — observer #%u sensor %d [ENTITY #%u TRUE: %s]",
                        side_str(viewer_side), designation.c_str(), observation.observer_id,
                        observation.sensor_id, target.id, target.name);
                    log_side_sensor_event(viewer_side, client_msg, server_msg);
                }
                contact.active_sonar_observations.erase(std::remove_if(contact.active_sonar_observations.begin(),
                    contact.active_sonar_observations.end(), [&](const SonarObservation& old) {
                        return sim_time - old.time_sec > 30.0;
                    }), contact.active_sonar_observations.end());
                if (contact.active_sonar_observations.size() > 64) {
                    std::sort(contact.active_sonar_observations.begin(), contact.active_sonar_observations.end(),
                        [](const SonarObservation& a, const SonarObservation& b) { return a.time_sec > b.time_sec; });
                    contact.active_sonar_observations.resize(64);
                }
                constexpr double SONAR_OBSERVATION_RETENTION_SEC = 30.0;
                contact.sonar_observations.erase(std::remove_if(
                    contact.sonar_observations.begin(), contact.sonar_observations.end(),
                    [&](const SonarObservation& old) { return sim_time - old.time_sec > SONAR_OBSERVATION_RETENTION_SEC; }),
                    contact.sonar_observations.end());
                const SonarBearingFix sonar_fix = select_sonar_bearing_fix(contact.sonar_observations, sim_time);
                const SonarObservation* active_echo = nullptr;
                double active_echo_variance = std::numeric_limits<double>::infinity();
                for (const auto& observation : successful_active_sonar_observations) {
                    const double sigma = observation.bearing_sigma_deg * 3.14159265358979323846 / 180.0;
                    const double cross = observation.measured_range_nm * sigma;
                    const double variance = observation.range_sigma_nm * observation.range_sigma_nm + cross * cross;
                    if (std::isfinite(variance) && variance < active_echo_variance) {
                        active_echo = &observation; active_echo_variance = variance;
                    }
                }
                constexpr size_t MAX_SONAR_OBSERVATIONS = 64;
                if (contact.sonar_observations.size() > MAX_SONAR_OBSERVATIONS) {
                    std::sort(contact.sonar_observations.begin(), contact.sonar_observations.end(),
                        [](const SonarObservation& a, const SonarObservation& b) {
                            return a.time_sec > b.time_sec;
                        });
                    contact.sonar_observations.resize(MAX_SONAR_OBSERVATIONS);
                }

                if (radar_detected && radar_reporter) {
                    // Retain the latest successful observation from every radar
                    // independently. Replace only that sensor's prior sample;
                    // keep the record set bounded for long-running sessions.
                    for (const auto& observation : successful_radar_observations) {
                        auto& retained = contact.radar_observations;
                        retained.erase(std::remove_if(retained.begin(), retained.end(),
                            [&](const RadarObservation& old) {
                                return old.observer_id == observation.observer_id &&
                                       old.sensor_id == observation.sensor_id;
                            }), retained.end());
                        retained.push_back(observation);
                    }
                    // Publish one side-private event per successful sensor. The
                    // fused contact remains singular; these records explain which
                    // physical radars contributed to the observation update.
                    for (const auto& observation : successful_radar_observations) {
                        const std::string designation = contact_designators.format(
                            contact.contact_type, contact.track_number);
                        char client_msg[256]{}, server_msg[384]{};
                        std::snprintf(client_msg, sizeof(client_msg),
                            "RADAR OBSERVATION [%s]: %s — sensor %d",
                            side_str(viewer_side), designation.c_str(), observation.sensor_id);
                        std::snprintf(server_msg, sizeof(server_msg),
                            "RADAR OBSERVATION [%s]: %s — observer #%u sensor %d [ENTITY #%u TRUE: %s]",
                            side_str(viewer_side), designation.c_str(), observation.observer_id,
                            observation.sensor_id, target.id, target.name);
                        log_side_sensor_event(viewer_side, client_msg, server_msg);
                    }
                    constexpr size_t MAX_RADAR_OBSERVATION_SENSORS = 32;
                    if (contact.radar_observations.size() > MAX_RADAR_OBSERVATION_SENSORS) {
                        std::sort(contact.radar_observations.begin(), contact.radar_observations.end(),
                            [](const RadarObservation& a, const RadarObservation& b) {
                                return a.time_sec > b.time_sec;
                            });
                        contact.radar_observations.resize(MAX_RADAR_OBSERVATION_SENSORS);
                    }

                    // Convert every successful, co-timed radar measurement to
                    // the common game coordinate frame and fuse by inverse
                    // measurement variance. Range/bearing noise is independent
                    // per sensor; platform navigation error/correlation is not
                    // yet modeled, so this is a provisional scalar-weighted
                    // Cartesian fusion rather than a full covariance filter.
                    double weighted_x = 0.0, weighted_y = 0.0, total_weight = 0.0;
                    double primary_x = 0.0, primary_y = 0.0;
                    double primary_range = 0.0;
                    for (const auto& observation : successful_radar_observations) {
                        const double angle = observation.measured_bearing_deg *
                            3.14159265358979323846 / 180.0;
                        const double estimate_x = observation.observer_x_nm +
                            observation.measured_range_nm * std::sin(angle);
                        const double estimate_y = observation.observer_y_nm +
                            observation.measured_range_nm * std::cos(angle);
                        const double bearing_sigma_rad = observation.bearing_sigma_deg *
                            3.14159265358979323846 / 180.0;
                        const double cross_track_sigma =
                            observation.measured_range_nm * bearing_sigma_rad;
                        const double variance = std::max(1.0e-6,
                            observation.range_sigma_nm * observation.range_sigma_nm +
                            cross_track_sigma * cross_track_sigma);
                        const double weight = 1.0 / variance;
                        weighted_x += estimate_x * weight;
                        weighted_y += estimate_y * weight;
                        total_weight += weight;
                        if (observation.observer_id == radar_reporter->id &&
                            observation.sensor_id == reporting_radar->sensor_id) {
                            primary_x = estimate_x;
                            primary_y = estimate_y;
                            primary_range = observation.measured_range_nm;
                        }
                    }
                    if (total_weight <= 0.0) continue;
                    const double estimate_x = weighted_x / total_weight;
                    const double estimate_y = weighted_y / total_weight;
                    measured_radar_range = primary_range;

                    // Maintain a separate continuity history for every radar
                    // that produced a successful observation this phase. The
                    // selected primary radar drives the published motion
                    // estimate, but it must not be the only sensor whose
                    // history is retained.
                    constexpr double RADAR_TRACK_CONTINUITY_SEC = 60.0;
                    RadarSensorTrack* primary_track = nullptr;
                    bool primary_track_continuous = false;
                    double primary_previous_update_sec = -1.0;
                    double primary_previous_x_nm = 0.0;
                    double primary_previous_y_nm = 0.0;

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
                                 -1.0, -1.0, 0.0, 0.0});
                            sensor_track = &contact.radar_sensor_tracks.back();
                        }

                        const bool continuous =
                            sensor_track->last_update_sec >= 0.0 &&
                            sensor_track->last_update_sec < sim_time - 1e-9 &&
                            sensor_track->last_update_sec >=
                                sim_time - RADAR_TRACK_CONTINUITY_SEC;
                        if (!continuous)
                            sensor_track->track_started_sec = sim_time;

                        const double bearing_rad =
                            observation.measured_bearing_deg *
                            3.14159265358979323846 / 180.0;
                        const double sensor_x =
                            observation.observer_x_nm +
                            observation.measured_range_nm * std::sin(bearing_rad);
                        const double sensor_y =
                            observation.observer_y_nm +
                            observation.measured_range_nm * std::cos(bearing_rad);

                        if (observation.observer_id == radar_reporter->id &&
                            observation.sensor_id == reporting_radar->sensor_id) {
                            primary_track = sensor_track;
                            primary_track_continuous = continuous;
                            primary_previous_update_sec = sensor_track->last_update_sec;
                            primary_previous_x_nm = sensor_track->estimated_x_nm;
                            primary_previous_y_nm = sensor_track->estimated_y_nm;
                        }

                        sensor_track->last_update_sec = sim_time;
                        sensor_track->estimated_x_nm = sensor_x;
                        sensor_track->estimated_y_nm = sensor_y;
                    }

                    if (primary_track) {
                        contact.radar_track_started_sec = primary_track->track_started_sec;
                        if (primary_track_continuous) {
                            const double elapsed =
                                sim_time - primary_previous_update_sec;
                            const double mx = primary_x - primary_previous_x_nm;
                            const double my = primary_y - primary_previous_y_nm;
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
                    contact.estimated_x_nm = estimate_x;
                    contact.estimated_y_nm = estimate_y;
                    contact.track_state_sec = sim_time;
                    contact.kind = ContactKind::ActiveRadar;
                    const double fused_sigma = std::sqrt(1.0 / total_weight);
                    contact.uncertainty_major_nm = std::max(0.05, fused_sigma);
                    contact.uncertainty_minor_nm = std::max(0.05, fused_sigma);

                    // Track age and radar motion are not domain, missile, or affiliation
                    // evidence. In particular, do not read target.is_missile,
                    // target.target_id or authoritative Entity.side to turn an
                    // unknown detection into SKUNK/MISSILE/HOSTILE. Preserve any
                    // side-owned classification/operator assessment already made.
                    // Issue #7 will supply eligible radar-role/geometry evidence;
                    // Issue #8 will supply emitter recognition. Until then a
                    // radar-only detection remains CONTACT-nnn [UNKNOWN].
                    if (!was_classified && contact.classified) {
                        const std::string designation =
                            contact_designators.format(contact.contact_type, contact.track_number);
                        char client_msg[256]{}, server_msg[384]{};
                        std::snprintf(client_msg, sizeof(client_msg),
                                      "CLASSIFIED [%s]: %s", side_str(viewer_side), designation.c_str());
                        std::snprintf(server_msg, sizeof(server_msg),
                                      "CLASSIFIED [%s]: %s [ENTITY #%u TRUE: %s]",
                                      side_str(viewer_side), designation.c_str(), target.id, target.name);
                        log_side_sensor_event(viewer_side, client_msg, server_msg);
                    }
                    if (prior_affiliation != contact.affiliation) {
                        const std::string designation =
                            contact_designators.format(contact.contact_type, contact.track_number);
                        char client_msg[256]{}, server_msg[384]{};
                        std::snprintf(client_msg, sizeof(client_msg),
                                      "AFFILIATION [%s]: %s assessed HOSTILE",
                                      side_str(viewer_side), designation.c_str());
                        std::snprintf(server_msg, sizeof(server_msg),
                                      "AFFILIATION [%s]: %s assessed HOSTILE [ENTITY #%u TRUE: %s]",
                                      side_str(viewer_side), designation.c_str(), target.id, target.name);
                        log_side_sensor_event(viewer_side, client_msg, server_msg);
                    }

                    // Provisional progression is expressed in elapsed tactical
                    // time so it can be replaced by the exact Harpoon V turn
                    // schedule without changing the contact data model.
                    const double track_age = sim_time - contact.radar_track_started_sec;
                    // Keep the existing provisional game progression; do not
                    // substitute continuous frame time for a new observation.
                    contact.radar_only_quality = track_age >= 360.0
                        ? FireControlQuality::FireControl
                        : track_age >= 180.0 ? FireControlQuality::Positional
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
                        if (!hold_prior_fix) {
                            if (!existed || old_kind == ContactKind::EsmLob ||
                                contact.track_state_sec < 0.0) {
                                // First positional solution initializes the track.
                                contact.estimated_x_nm = fix.x;
                                contact.estimated_y_nm = fix.y;
                            } else {
                                // A passive triangulation is a noisy measurement,
                                // not the plot coordinate. Correct the maintained
                                // track conservatively instead of teleporting it.
                                constexpr double ESM_POSITION_GAIN = 0.25;
                                contact.estimated_x_nm +=
                                    (fix.x - contact.estimated_x_nm) * ESM_POSITION_GAIN;
                                contact.estimated_y_nm +=
                                    (fix.y - contact.estimated_y_nm) * ESM_POSITION_GAIN;
                            }
                            contact.uncertainty_major_nm = fix.major;
                            contact.uncertainty_minor_nm = fix.minor;
                            contact.track_state_sec = sim_time;
                        }
                        contact.kind=ContactKind::PassiveFix;
                        contact.fcs_quality=FireControlQuality::Positional;
                    } else if (sonar_fix.valid) {
                        if (!existed || old_kind == ContactKind::SonarBearing || old_kind == ContactKind::EsmLob || contact.track_state_sec < 0.0) {
                            contact.estimated_x_nm = sonar_fix.x_nm;
                            contact.estimated_y_nm = sonar_fix.y_nm;
                        } else {
                            constexpr double SONAR_POSITION_GAIN = 0.25;
                            contact.estimated_x_nm += (sonar_fix.x_nm - contact.estimated_x_nm) * SONAR_POSITION_GAIN;
                            contact.estimated_y_nm += (sonar_fix.y_nm - contact.estimated_y_nm) * SONAR_POSITION_GAIN;
                        }
                        contact.uncertainty_major_nm = sonar_fix.uncertainty_major_nm;
                        contact.uncertainty_minor_nm = sonar_fix.uncertainty_minor_nm;
                        contact.track_state_sec = sim_time;
                        contact.motion_known = false;
                        contact.kind = ContactKind::SonarFix;
                        contact.fcs_quality = FireControlQuality::Positional;
                    } else if (active_echo) {
                        const double angle = active_echo->measured_bearing_deg * 3.14159265358979323846 / 180.0;
                        const double echo_x = active_echo->observer_x_nm + active_echo->measured_range_nm * std::sin(angle);
                        const double echo_y = active_echo->observer_y_nm + active_echo->measured_range_nm * std::cos(angle);
                        if (!existed || old_kind == ContactKind::SonarBearing || old_kind == ContactKind::EsmLob ||
                            old_kind == ContactKind::ActiveSonarEcho || contact.track_state_sec < 0.0) {
                            contact.estimated_x_nm = echo_x; contact.estimated_y_nm = echo_y;
                        } else {
                            constexpr double ACTIVE_ECHO_GAIN = 0.25;
                            contact.estimated_x_nm += (echo_x - contact.estimated_x_nm) * ACTIVE_ECHO_GAIN;
                            contact.estimated_y_nm += (echo_y - contact.estimated_y_nm) * ACTIVE_ECHO_GAIN;
                        }
                        const double sigma = std::sqrt(std::max(1.0e-6, active_echo_variance));
                        contact.uncertainty_major_nm = sigma; contact.uncertainty_minor_nm = sigma;
                        contact.track_state_sec = sim_time; contact.motion_known = false;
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
                            "PASSIVE SONAR [%s]: ACQUIRED POSITIONAL FIX (2 observing platforms)", side_str(viewer_side));
                        std::snprintf(server_msg, sizeof(server_msg),
                            "PASSIVE SONAR [%s]: POSITIONAL FIX observers #%u and #%u [ENTITY #%u TRUE: %s]",
                            side_str(viewer_side), sonar_fix.first.observer_id, sonar_fix.second.observer_id,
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
    
        // GR-014: every due observation for this phase now exists. Process
        // organic platform knowledge first, then reassess the shared side
        // picture. Reaction/combat code runs only after this completes.
        process_platform_contact_knowledge();
        process_side_contact_knowledge();
}

    static const char* posture_str(DoctrinePosture p) {
        if (p == DoctrinePosture::Hold)      return "HOLD";
        if (p == DoctrinePosture::Defensive) return "DEFENSIVE";
        return "FREE";
    }
    static const char* wcs_str(WeaponControlStatus w) {
        if (w == WeaponControlStatus::Hold)  return "HOLD";
        if (w == WeaponControlStatus::Tight) return "TIGHT";
        return "FREE";
    }
    static const char* side_str(Side s) {
        if (s == Side::Blue) return "BLUE";
        if (s == Side::Red)  return "RED";
        return "NEUT";
    }
    static RadarSignature radar_signature_from_string(const std::string& value) {
        if (value == "large") return RadarSignature::Large;
        if (value == "medium") return RadarSignature::Medium;
        if (value == "small") return RadarSignature::Small;
        if (value == "very_small") return RadarSignature::VerySmall;
        if (value == "stealthy") return RadarSignature::Stealthy;
        throw std::runtime_error("invalid Harpoon radar signature category: " + value);
    }
    static double harpoon_aa_hit_probability(double strength) {
        // Harpoon V AA Gun Hit Chance table, strengths 0.1 through 10.6.
        static constexpr double ph[] = {
            .06,.09,.12,.14,.16,.17,.19,.21,.22,.23,.25,.26,.27,.28,.29,.31,.32,.33,.34,.35,
            .36,.37,.38,.39,.39,.40,.41,.42,.43,.44,.45,.45,.46,.47,.48,.49,.49,.50,.51,.52,
            .52,.53,.54,.54,.55,.56,.57,.57,.58,.59,.59,.60,.61,.61,.62,.62,.63,.64,.64,.65,
            .66,.66,.67,.67,.68,.69,.69,.70,.70,.71,.72,.72,.73,.73,.74,.74,.75,.76,.76,.77,
            .77,.78,.78,.79,.79,.80,.80,.81,.81,.82,.82,.83,.83,.84,.84,.85,.86,.86,.87,.87,
            .88,.88,.88,.89,.89,.90
        };
        if (strength <= 0.0) return 0.02; // Golden BB
        const int tenth = std::clamp(static_cast<int>(std::lround(strength * 10.0)), 1, 106);
        return ph[tenth - 1];
    }

    SideContact* contact_for_handle(Side viewer_side, uint64_t public_handle) {
        if (public_handle == 0) return nullptr;
        auto& contacts = viewer_side == Side::Blue ? blue_contacts :
            viewer_side == Side::Red ? red_contacts : neutral_contacts;
        for (auto& [entity_id, contact] : contacts) {
            (void)entity_id;
            if (contact.public_handle == public_handle) return &contact;
        }
        return nullptr;
    }

    Entity* resolve_contact_target(Side viewer_side, uint64_t public_handle) {
        SideContact* contact = contact_for_handle(viewer_side, public_handle);
        if (!contact) return nullptr;
        Entity* target = find_by_id(contact->target_id);
        if (!target || !target->alive || target->is_missile || target->side == viewer_side)
            return nullptr;
        return target;
    }

    uint64_t allocate_public_handle() {
        // 64-bit random handles are independent of entity IDs and contact
        // sequence numbers. The high word must be nonzero, so no 32-bit
        // authoritative Entity.id can ever alias a public handle.
        std::random_device entropy;
        for (;;) {
            const uint64_t handle =
                (static_cast<uint64_t>(entropy()) << 32) |
                static_cast<uint64_t>(entropy());
            if ((handle >> 32) == 0 || issued_contact_handles.count(handle))
                continue;
            issued_contact_handles.insert(handle);
            return handle;
        }
    }

    const SideContact* contact_for(Side viewer_side, uint32_t target_id) const {
        const auto& contacts = viewer_side == Side::Blue ? blue_contacts :
            viewer_side == Side::Red ? red_contacts : neutral_contacts;
        const auto it = contacts.find(target_id);
        return it == contacts.end() ? nullptr : &it->second;
    }

    // Diagnostic output uses only observing-side contact knowledge. Never
    // include authoritative target position or hidden platform identity.
    void log_contact_solution_rejection(const char* action, Side viewer_side,
                                        uint32_t target_id) {
        const SideContact* contact = contact_for(viewer_side, target_id);
        if (!contact) {
            log_event("%s: [%s] No positional track on target #%u | Solution=NONE FCS=NONE ESM_LOBs=0 SolutionAge=UNKNOWN",
                      action, side_str(viewer_side), target_id);
            return;
        }
        const char* solution = contact->kind == ContactKind::ActiveRadar ? "RADAR" :
                               (contact->kind == ContactKind::PassiveFix || contact->kind == ContactKind::SonarFix) ? "PASSIVE_FIX" :
                               contact->kind == ContactKind::EsmLob ? "ESM_LOB" : "NONE";
        const char* quality = contact->fcs_quality == FireControlQuality::FireControl ? "FIRE_CONTROL" :
                              contact->fcs_quality == FireControlQuality::Positional ? "POSITIONAL" :
                              contact->fcs_quality == FireControlQuality::BearingOnly ? "BEARING_ONLY" : "NONE";
        log_event("%s: [%s] No positional track on target #%u | Solution=%s FCS=%s ESM_LOBs=%u SolutionAge=%.1fs EvidenceAge=%.1fs TrackAge=%.1fs",
                  action, side_str(viewer_side), target_id, solution, quality,
                  static_cast<unsigned>(contact->esm_live_bearing_count),
                  std::max(0.0, sim_time - contact->last_update_sec),
                  std::max(0.0, sim_time - contact->last_evidence_sec),
                  std::max(0.0, sim_time - contact->created_sec));
    }

    FireControlQuality side_fcs_quality(Side viewer_side, const Entity& target) const {
        const SideContact* contact = contact_for(viewer_side, target.id);
        return contact ? contact->fcs_quality : FireControlQuality::None;
    }

    double contact_range_nm(Side viewer_side, const Entity& observer, const Entity& target) const {
        const SideContact* contact = contact_for(viewer_side, target.id);
        if (!contact) return std::numeric_limits<double>::infinity();
        return std::hypot(contact->estimated_x_nm - observer.x_nm,
                          contact->estimated_y_nm - observer.y_nm);
    }

    static double distance(const Entity& a, const Entity& b) {
        return std::hypot(a.x_nm - b.x_nm, a.y_nm - b.y_nm);
    }
    Entity* find_by_id(uint32_t id) {
        for (auto& e : entities) if (e.id == id) return &e;
        return nullptr;
    }
    Entity* find_ship(Side s) {
        for (auto& e : entities) if (!e.is_missile && e.side == s) return &e;
        return nullptr;
    }
    const Entity* find_ship(Side s) const {
        for (const auto& e : entities) if (!e.is_missile && e.side == s) return &e;
        return nullptr;
    }
    Entity* find_enemy_ship(Side s) {
        for (auto& e : entities) if (!e.is_missile && e.side != s && e.alive) return &e;
        return nullptr;
    }
};
