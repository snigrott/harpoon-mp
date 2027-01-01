#pragma once

#include "game_torpedo_wake.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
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
    std::optional<double> air_rating; // GR-090, GR-127: it hits aircraft and missiles by this rating.
    bool from_surface = false, man_aimed = false; // GR-127: fired by a ship or base; aimed by eye, from the shoulder.
    double bearing_shift_deg = 0.0;               // GR-127: of its target in three minutes, when it was fired.
    double off_nose_deg = 180.0;      // GR-096: how far to the side of its nose an aircraft can fire it.
    int radar_generation = 0;  // Of the fighter's radar when it was fired.
    double hit_probability = 0.0;
    // GR-018: catalogue reach in height and depth; zero means not listed.
    double max_target_altitude_m = 0.0;
    double max_target_depth_m = 0.0;
    double seeker_range_nm = 0.0;
    double next_seeker_scan_sec = 0.0;
    bool wire_guided = false;
    bool wire_trails = false; // GR-087: it homes by itself, but the wire is still whole: after a miss it can be steered again.
    // GR-087: what the launcher did when the wire was laid, and the throw for the present three minutes.
    double wire_course_deg = 0.0, wire_throw = 1.0;
    int wire_depth_level = 0;
    long wire_period = -1;
    int search_layer = 0;        // As ordered, by SearchLayer: 0 leaves it to the torpedo.
    bool dropped = false;        // Into the water, by an aircraft or a rocket: it searches in circles.
    bool wake_homing_only = false;
    bool sea_skimmer_capable = false;
    bool sea_skimmer_partial = false;
    double search_depth_m = 0.0; // Torpedo: zero keeps its launch depth.
    bool decoy_attempted = false;
    double submarine_damage_dp = 0.0, payload_submarine_damage_dp = 0.0; // GR-032: zero means the same as against ships.
    double caliber_mm = 0.0, payload_caliber_mm = 0.0; // Torpedo diameter, for hull penetration.
    double penetration_cm = 0.0; // GR-061. Missiles.
    // Torpedoes, Harpoon V 10.2.4 to 10.2.7.
    bool wake_homing = false;       // Follows wakes of ships; it may also listen for submarines.
    double watched_speed_kts = 0.0;
    int decoy_generation = 0;       // What the target has out against it.
    bool decoy_towed = false;
    int guidance_generation = 3;
    int solution_lost = 0;          // Steps from Good to Fair, Poor and none, by evasion and decoys.
    int reattacks = 0;
    uint32_t lost_target_id = 0;    // Will not find this one again.
    bool infrared = false;       // Finds the target by itself at the end of a command-guided flight.
    bool contact_fuze = false, payload_contact_fuze = false; // Torpedoes.
    // GR-072: no seeker. One object is a whole spread.
    bool straight = false;
    game_torpedo_wake::Wake wake = game_torpedo_wake::Wake::None; // GR-074.
    int spread = 0;
    bool scattered = false;          // Some have hit; the others go on one by one.
    std::vector<uint32_t> passed;    // Ships it has drawn level with.
    // Released by a carrier; ordinary torpedoes ignore these.
    std::string payload_name;
    double payload_speed_kts = 0.0, payload_run_nm = 0.0, payload_damage_dp = 0.0;
    double payload_seeker_range_nm = 0.0;
    int payload_guidance_generation = 3;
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
// GR-048 and GR-064, after Harpoon V 10.2.5 to 10.2.7.
inline constexpr double EVADING_TORPEDO_FACTOR = 0.8, EVADING_WAKE_BONUS = 0.05;
inline constexpr double EVADING_WAKE_KTS = 25.0, EVADING_WAKE_TURN_DEG = 90.0, EVADING_FASTER_KTS = 5.0;
inline constexpr double SHALLOW_WATER_M = 200.0;         // Echoes confuse acoustic seekers.
inline constexpr double WAKE_SPEED_MADE_GOOD = 0.75;      // It zigzags up the wake.
inline constexpr double REATTACK_NM = 0.5, WAKE_REATTACK_NM = 0.25; // How far past the target it runs first.
// Share of the hit chance left with a torpedo decoy out: a curve fitted to the published table, within 0.05.
inline double torpedo_decoy_factor(int decoy_generation, int torpedo_generation) {
    if (decoy_generation <= 0) return 1.0;
    const double d = std::min(decoy_generation, 4), t = std::clamp(torpedo_generation, 1, 4);
    return 1.0 / (1.0 + std::exp(0.36 - 1.0 * t + 0.4918 * d + 0.0852 * d * t));
}
// Chance in ten that a torpedo which missed is again in the right place (6.3.8).
inline int reattack_chance(int solution_lost, bool wake, bool coated_submarine, bool shallow, int generation) {
    if (solution_lost > 2) return 0;
    return 9 - 3 * std::max(0, solution_lost) + (wake ? 1 : (coated_submarine ? -2 : 0) - (shallow ? (generation >= 4 ? 1 : 2) : 0));
}
inline constexpr double EVADING_MIN_KTS = 20.0, EVADING_TURN_DEG = 45.0;
inline constexpr double OWN_RADAR_NM = 10.0;              // PROVISIONAL: from here a missile's own radar finds an aircraft.
inline constexpr double NOT_EVADING_SAM_BONUS = 0.10;     // A SAM's hit chance is for an aircraft that evades.
inline bool evades_torpedo(double speed_kts, double before_kts, double turned_deg, bool changed_depth_level) {
    return (speed_kts >= EVADING_MIN_KTS && speed_kts >= before_kts + EVADING_FASTER_KTS) + (std::abs(turned_deg) >= EVADING_TURN_DEG) + changed_depth_level >= 2;
}
inline bool evades_wake_homer(double speed_kts, double before_kts, double turned_deg) {
    return speed_kts >= EVADING_WAKE_KTS && speed_kts > before_kts && std::abs(turned_deg) >= EVADING_WAKE_TURN_DEG;
}
inline constexpr double TORPEDO_ENABLE_DISTANCE_NM = 0.5;
inline constexpr double TORPEDO_SEARCH_TURN_DEG_PER_SEC = 6.0;
inline constexpr double TORPEDO_BELOW_LAYER_M = 10.0;     // Search depth under the layer.
inline constexpr double TORPEDO_FUZE_NM = 0.05;
inline constexpr double TORPEDO_DROP_ALTITUDE_M = 150.0; // Highest drop from an aircraft.
inline constexpr double WAKE_MIN_TARGET_KTS = 5.0;
inline constexpr double DECOY_RANGE_NM = 1.5;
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
