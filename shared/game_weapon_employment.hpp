#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// GR-017: surface-to-air missiles, torpedoes and anti-submarine weapons.
// What a weapon does is decided by its catalogue category, role, domains and
// payload, never by platform or weapon name.

enum class Munition : uint8_t {
    AntiShip,   // GR-015 seeker or legacy direct homing.
    Sam,        // Homes on an air target; may need a director until intercept.
    Torpedo,    // Runs to a datum, then searches with its own acoustic seeker.
    AswCarrier, // Flies to a datum and releases a torpedo payload.
    AswRocket   // Unguided salvo that detonates around a datum.
};

// Everything a weapon in flight needs beyond the common missile state.
struct TorpedoSetting {
    double kts = 0.0, range_nm = 0.0;
    int noise = 3; // Harpoon V 4.4.5.1.3, as in PassiveAcousticNoiseClass: noisy unless the record says otherwise.
    bool operator==(const TorpedoSetting&) const = default;
};
struct MunitionProfile {
    TorpedoSetting slow, medium, fast; // GR-040: all zero for a torpedo with one speed, medium for one with two.
    // GR-048: what the target was doing when the torpedo was fired, or when it found another one.
    uint32_t watched_id = 0;
    double watched_heading_deg = 0.0;
    int watched_depth_level = 0;
    Munition kind = Munition::AntiShip;
    uint32_t intended_target_id = 0; // The contact fired at; used for guidance links and salvo limits.
    std::vector<std::string> target_domains;
    std::vector<std::string> director_roles; // Non-empty: director support needed until intercept.
    bool own_radar = false;    // Ends its flight on a radar of its own.
    double hit_probability = 0.0;
    // GR-018: catalogue reach in height and depth; zero means not listed.
    double max_target_altitude_m = 0.0;
    double max_target_depth_m = 0.0;
    double seeker_range_nm = 0.0;
    double next_seeker_scan_sec = 0.0;
    bool wire_guided = false;
    bool wake_homing_only = false;
    bool sea_skimmer_capable = false;
    bool sea_skimmer_partial = false;
    double search_depth_m = 0.0; // Torpedo: zero keeps its launch depth.
    bool decoy_attempted = false;
    double submarine_damage_dp = 0.0, payload_submarine_damage_dp = 0.0; // GR-032: zero means the same as against ships.
    double caliber_mm = 0.0, payload_caliber_mm = 0.0; // Torpedo diameter, for hull penetration.
    double penetration_cm = 0.0; // GR-061. Missiles.
    bool infrared = false;       // Finds the target by itself at the end of a command-guided flight.
    bool contact_fuze = false, payload_contact_fuze = false; // Torpedoes.
    // Released by a carrier; ordinary torpedoes ignore these.
    std::string payload_name;
    double payload_speed_kts = 0.0, payload_run_nm = 0.0, payload_damage_dp = 0.0;
    double payload_seeker_range_nm = 0.0;
    double payload_hit_probability = 0.0, payload_max_target_depth_m = 0.0;
    std::vector<std::string> payload_target_domains;
};

namespace game_weapon_employment {

// Provisional game values, not equipment or Harpoon V table data.
inline constexpr double SAM_HIT_PROBABILITY = 0.70;
// GR-025: the published 2 and 4 point penalties, at 5% for each half point.
inline constexpr double SAM_PARTIAL_SKIMMER_PENALTY = 0.20;
inline constexpr double SAM_NO_SKIMMER_PENALTY = 0.40;
inline constexpr double SAM_LOW_TARGET_M = 30.0;
inline constexpr double SAM_FAST_TARGET_FACTOR = 0.80;  // Above SAM_FAST_TARGET_KTS.
inline constexpr double SAM_FAST_TARGET_KTS = 1000.0;
inline constexpr double SAM_LAUNCH_INTERVAL_SEC = 5.0;  // When the record has no reload_sec.
inline constexpr int SAM_MAX_IN_FLIGHT_PER_TARGET = 2;
inline constexpr double SAM_TRACK_MAX_AGE_SEC = 10.0;
inline constexpr double TORPEDO_HIT_PROBABILITY = 0.80;
inline constexpr double TORPEDO_SEEKER_RANGE_NM = 1.0;  // When the record has no acoustic_seeker_range_nm.
inline constexpr double TORPEDO_SEEKER_HALF_ANGLE_DEG = 60.0;
inline constexpr double TORPEDO_ACQUISITION_PROBABILITY = 0.50; // Per one-second scan.
inline constexpr double TORPEDO_FAST_MARGIN = 0.9; // GR-040: share of the fast range used without being told.
// GR-048, after Harpoon V 6.5.2.3 and 6.3.3.2.1. The factors are the game's own.
inline constexpr double EVADING_TORPEDO_FACTOR = 0.6;
inline constexpr double EVADING_MIN_KTS = 20.0, EVADING_TURN_DEG = 45.0;
inline constexpr double OWN_RADAR_NM = 10.0;              // PROVISIONAL: from here a missile's own radar finds an aircraft.
inline constexpr double NOT_EVADING_SAM_BONUS = 0.10;     // A SAM's hit chance is for an aircraft that evades.
inline bool evades_torpedo(double speed_kts, double turned_deg, bool changed_depth_level) {
    return (speed_kts >= EVADING_MIN_KTS) + (std::abs(turned_deg) >= EVADING_TURN_DEG) + changed_depth_level >= 2;
}
inline constexpr double TORPEDO_ENABLE_DISTANCE_NM = 0.5;
inline constexpr double TORPEDO_SEARCH_TURN_DEG_PER_SEC = 6.0;
inline constexpr double TORPEDO_BELOW_LAYER_M = 10.0;     // Search depth under the layer.
inline constexpr double TORPEDO_FUZE_NM = 0.05;
inline constexpr double TORPEDO_DROP_ALTITUDE_M = 150.0; // Highest drop from an aircraft.
inline constexpr double WAKE_MIN_TARGET_KTS = 5.0;
inline constexpr double DECOY_RANGE_NM = 1.5;
inline constexpr double DECOY_PROBABILITY = 0.35;
inline constexpr double ROCKET_PATTERN_RADIUS_NM = 0.25;
inline constexpr double ROCKET_CENTRE_HIT_PROBABILITY = 0.50;

inline bool lists(const std::vector<std::string>& values, const char* value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

inline double sam_hit_probability(double base, double target_altitude_m, double target_speed_kts,
                                  bool sea_skimmer_capable, bool sea_skimmer_partial = false) {
    double p = base;
    if (target_altitude_m < SAM_LOW_TARGET_M && !sea_skimmer_capable)
        p -= sea_skimmer_partial ? SAM_PARTIAL_SKIMMER_PENALTY : SAM_NO_SKIMMER_PENALTY;
    if (target_speed_kts > SAM_FAST_TARGET_KTS) p *= SAM_FAST_TARGET_FACTOR;
    return std::clamp(p, 0.05, 0.95);
}

// Full chance at the centre of the pattern, falling to zero at its edge.
inline double rocket_hit_probability(double miss_nm) {
    if (!std::isfinite(miss_nm) || miss_nm < 0.0 || miss_nm >= ROCKET_PATTERN_RADIUS_NM) return 0.0;
    return ROCKET_CENTRE_HIT_PROBABILITY * (1.0 - miss_nm / ROCKET_PATTERN_RADIUS_NM);
}

} // namespace game_weapon_employment
