#pragma once

#include <limits>
#include "sensors/esm_rules.hpp"
#include "sensors/sonar_rules.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// GR-028: recognizes missiles and hostile acts from what a side has observed.
// It sees tracks, recorded sensor evidence and the side's own units, and never
// the target itself. Every decision carries its reason. Provisional game values.
namespace game_auto_classification {

inline constexpr double FLYING_KTS = 100.0;       // No ship is this fast.
inline constexpr double NOT_A_MISSILE_KTS = 200.0;
inline constexpr double FASTER_THAN_ROTORS_KTS = 200.0; // No helicopter here is this fast.
inline constexpr double LOW_HEIGHT_M = 100.0, HIGH_HEIGHT_M = 3000.0;
inline constexpr double EVIDENCE_AGE_SEC = 30.0;
inline constexpr double CLOSING_HOLD_SEC = 5.0;   // A collision course has to last.
inline constexpr double CLOSING_HORIZON_SEC = 900.0;
inline constexpr double MISS_DISTANCE_NM = 2.0, MAX_MISS_DISTANCE_NM = 5.0;
inline constexpr double ORIGIN_NM = 3.0, MAX_ORIGIN_NM = 5.0;
inline constexpr double UNSEEN_FLIGHT_SEC = 20.0; // Flight before the first plot.
inline constexpr double SHOOTER_PLOT_AGE_SEC = 60.0;
inline constexpr double STEADY_BEARING_SEC = 15.0, STEADY_BEARING_DEG = 2.0;
inline constexpr double INTERCEPT_SEC = 60.0, INTERCEPT_NM = 0.5; // A SAM meeting our own missile.
inline constexpr double FIRING_AGE_SEC = 45.0;
inline constexpr double BACK_BEARING_DEG = 5.0;
inline constexpr int MISSILE_SCORE = 4;
inline constexpr double TRACE_NM = 100.0;         // How far back a missile's course is followed to a ship.
inline constexpr double TRACE_COURSE_DEG = 2.0;   // It must be known this well,
inline constexpr double TRACE_MISS_NM = 4.0;      // and lead this close.

inline bool is_missile(const std::string& type) {
    return type == "unknown_missile" || type == "hostile_anti_ship_missile";
}
inline bool is_vampire(const std::string& type) { return type == "hostile_anti_ship_missile"; }
// The domain a weapon must be rated for.
inline std::string domain_of(const std::string& type) { return is_missile(type) ? "air" : type; }

// Kept with the side's track.
struct Memory {
    bool missile = false, vampire = false;
    bool like_airliner = false;    // GR-099: flies high along an air route, or up from or down to an airport.
    double airliner_checked_sec = -1.0e9;
    bool shooter_wanted = false;   // Waits until the missile's course is known.
    bool trace_wanted = false;     // No ship was near its first plot: waits until its course is exact.
    double civil_radar_sec = -1.0; // Last heard with a navigation radar,
    bool other_radar = false;      // and whether ever with another one.
    bool identity_assessed = false; // Label from relations between sides, given once.
    bool hostile_assessed = false; // Once only, so a player's later choice stands.
    bool attacked_us = false;      // Marked hostile for what it did, not for whose it is.
    bool known_unarmed = false;    // Identified as a class that carries no weapons.
    // GR-005: what kind of unit it must be, before anybody has identified it. Kept once known.
    enum class Sound : uint8_t { None, Submarine, Diesel, Nuclear };
    Sound sound = Sound::None;
    bool fixed_wing = false;
    double closing_since_sec = -1.0;
    double origin_x_nm = 0.0, origin_y_nm = 0.0, origin_sigma_nm = 0.0, origin_sec = -1.0;
    double firing_seen_sec = -1.0;
    uint32_t seeker_observer = 0;
    double seeker_bearing_deg = 0.0, seeker_since_sec = -1.0;
    std::string reason;
};

struct OwnUnit {
    double x_nm = 0.0, y_nm = 0.0, vx_nm_sec = 0.0, vy_nm_sec = 0.0;
    double shelled_sec = -1.0; // Last time gunfire landed on or near it.
};

struct HostileAct { uint32_t target_id = 0; std::string reason; };

// 300 and 700 kt suggest a missile, 1,000 kt settles it.
inline int speed_score(double knots) { return knots >= 1000.0 ? 4 : knots >= 700.0 ? 3 : knots >= 300.0 ? 2 : 0; }

template<class Contact>
double speed_sigma_kts(const Contact& c) { return std::sqrt(std::max(0.0, c.velocity_var)) * 3600.0; }

template<class Contact>
bool meets_own_missile(const Contact& c, const OwnUnit& missile) {
    const double x = c.estimated_x_nm - missile.x_nm, y = c.estimated_y_nm - missile.y_nm;
    const double vx = c.velocity_x - missile.vx_nm_sec, vy = c.velocity_y - missile.vy_nm_sec;
    const double v2 = vx * vx + vy * vy;
    if (v2 <= 0.0) return false;
    const double t = -(x * vx + y * vy) / v2;
    return t > 0.0 && t <= INTERCEPT_SEC && std::hypot(x + vx * t, y + vy * t) <= INTERCEPT_NM + c.uncertainty_major_nm +
        t * std::sqrt(std::max(0.0, c.velocity_var));
}

template<class Contact>
bool on_collision_course(const Contact& c, const OwnUnit& unit) {
    const double x = c.estimated_x_nm - unit.x_nm, y = c.estimated_y_nm - unit.y_nm;
    const double vx = c.velocity_x - unit.vx_nm_sec, vy = c.velocity_y - unit.vy_nm_sec;
    const double v2 = vx * vx + vy * vy;
    if (v2 <= 0.0) return false;
    const double t = -(x * vx + y * vy) / v2;
    if (t <= 0.0 || t > CLOSING_HORIZON_SEC) return false;
    const double allowed = std::min(MAX_MISS_DISTANCE_NM,
        MISS_DISTANCE_NM + c.uncertainty_major_nm + t * std::sqrt(std::max(0.0, c.velocity_var)));
    return std::hypot(x + vx * t, y + vy * t) <= allowed;
}

// How far a contact lies from the stretch a missile flew before it was plotted.
// It was already flying when first detected, so whoever fired it is at least
// that far back.
template<class Contact>
double distance_to_launch_nm(const Contact& missile, const Contact& other) {
    const double bx = -missile.velocity_x * UNSEEN_FLIGHT_SEC, by = -missile.velocity_y * UNSEEN_FLIGHT_SEC;
    const double x = other.estimated_x_nm - missile.automatic.origin_x_nm;
    const double y = other.estimated_y_nm - missile.automatic.origin_y_nm;
    const double length2 = bx * bx + by * by;
    const double behind = length2 > 0.0 ? (x * bx + y * by) / std::sqrt(length2) : 0.0;
    const double flown = std::hypot(missile.velocity_x, missile.velocity_y) *
        std::max(0.0, missile.automatic.origin_sec - missile.created_sec);
    if (behind < flown - (missile.automatic.origin_sigma_nm + other.uncertainty_major_nm)) return std::numeric_limits<double>::infinity();
    const double along = length2 > 0.0 ? std::clamp((x * bx + y * by) / length2, 0.0, 1.0) : 0.0;
    return std::hypot(x - along * bx, y - along * by);
}

// Does the missile's course, followed back, lead to this ship? How well the course is known decides how close.
template<class Contact>
bool course_leads_back_to(const Contact& missile, const Contact& ship) {
    const double speed = std::hypot(missile.velocity_x, missile.velocity_y);
    if (speed <= 0.0) return false;
    const double x = ship.estimated_x_nm - missile.estimated_x_nm, y = ship.estimated_y_nm - missile.estimated_y_nm;
    const double behind = -(x * missile.velocity_x + y * missile.velocity_y) / speed;
    const double beside = std::abs(x * missile.velocity_y - y * missile.velocity_x) / speed;
    const double flown = std::hypot(missile.estimated_x_nm - missile.automatic.origin_x_nm, missile.estimated_y_nm - missile.automatic.origin_y_nm);
    return behind <= TRACE_NM && behind >= flown - missile.automatic.origin_sigma_nm - ship.uncertainty_major_nm &&
        beside <= std::min(TRACE_MISS_NM, 1.0 + behind * std::tan(TRACE_COURSE_DEG * game_esm::rad) + ship.uncertainty_major_nm);
}

template<class Contact>
bool on_back_bearing(const Contact& missile, const Contact& other) {
    const double x = other.estimated_x_nm - missile.automatic.origin_x_nm;
    const double y = other.estimated_y_nm - missile.automatic.origin_y_nm;
    const double back = std::atan2(-missile.velocity_x, -missile.velocity_y);
    return std::abs(std::remainder(std::atan2(x, y) - back, 2.0 * 3.14159265358979323846)) / game_esm::rad <= BACK_BEARING_DEG;
}

// Runs after the sensor-based classification, which it only refines.
template<class Contacts, class Logs>
std::vector<HostileAct> assess(Contacts& contacts, const Logs& logs, const std::vector<OwnUnit>& units,
                               const std::vector<OwnUnit>& own_missiles, double now) {
    std::vector<HostileAct> acts;
    std::vector<uint32_t> new_vampires;
    const auto hostile = [&](uint32_t id, const std::string& reason) {
        auto& c = contacts.at(id);
        if (c.automatic.hostile_assessed || c.affiliation_manually_assigned) return;
        // A ship known to have no weapons cannot have fired, and we trust our own.
        if (c.automatic.known_unarmed || c.affiliation == ContactAffiliation::Friendly) return;
        c.automatic.hostile_assessed = true;
        if (c.affiliation == ContactAffiliation::Hostile) return;
        c.automatic.attacked_us = true;
        c.affiliation = ContactAffiliation::Hostile;
        acts.push_back({id, reason});
    };

    for (auto& [id, c] : contacts) {
        Memory& memory = c.automatic;
        bool seeker = false;
        const game_esm::Bearing* line = nullptr; // One observer keeps the watch on the bearing.
        for (const auto& [observer, targets] : logs) {
            (void)observer;
            const auto held = targets.find(id);
            if (held == targets.end()) continue;
            for (const auto& bearing : held->second.esm_observations) {
                const double heard = bearing.measurement_time_sec >= 0.0 ? bearing.measurement_time_sec : bearing.time_sec;
                if (bearing.emitter[0] && !bearing.missile_seeker) {
                    if (bearing.navigation_radar) memory.civil_radar_sec = std::max(memory.civil_radar_sec, heard);
                    else memory.other_radar = true;
                }
                if (!bearing.missile_seeker || now - heard > EVIDENCE_AGE_SEC) continue;
                seeker = true;
                if (!line || (bearing.observer == memory.seeker_observer && line->observer != memory.seeker_observer)) line = &bearing;
            }
            if (const auto& heard = held->second.best_sonar_classification;
                heard.classification_level > 0 && heard.nature == game_sonar::Nature::Submarine) {
                using Plant = decltype(heard.propulsion);
                const auto plant = heard.classification_level < 2 ? Memory::Sound::Submarine
                    : heard.propulsion == Plant::Nuclear ? Memory::Sound::Nuclear
                    : heard.propulsion == Plant::Diesel || heard.propulsion == Plant::DieselElectric ? Memory::Sound::Diesel
                    : Memory::Sound::Submarine;
                memory.sound = std::max(memory.sound, plant);
            }
            for (const auto& sight : held->second.visual_observations)
                if (sight.firing) memory.firing_seen_sec = std::max(memory.firing_seen_sec, sight.time_sec);
        }
        const bool plotted = c.last_position_sec >= 0.0 && now - c.last_position_sec <= EVIDENCE_AGE_SEC;
        if (plotted && memory.origin_sec < 0.0) {
            memory.origin_x_nm = c.estimated_x_nm; memory.origin_y_nm = c.estimated_y_nm;
            memory.origin_sigma_nm = c.uncertainty_major_nm; memory.origin_sec = now;
        }
        if (c.contact_type == "subsurface" || c.contact_type == "torpedo") continue;

        const bool moving = plotted && c.motion_known;
        const double slowest = c.estimated_speed_kts - speed_sigma_kts(c);
        const bool flying = moving && c.estimated_speed_kts - 2.0 * speed_sigma_kts(c) > FLYING_KTS;
        const bool closing = flying && std::any_of(units.begin(), units.end(),
                [&](const OwnUnit& unit) { return on_collision_course(c, unit); }) &&
            std::none_of(own_missiles.begin(), own_missiles.end(), [&](const OwnUnit& own) { return meets_own_missile(c, own); });
        if (!closing) memory.closing_since_sec = -1.0;
        else if (memory.closing_since_sec < 0.0) memory.closing_since_sec = now;
        bool steady = closing && now - memory.closing_since_sec >= CLOSING_HOLD_SEC;
        // A missile whose bearing does not change is coming here. A radar's course is
        // better evidence; one worked out from passive fixes is not.
        if (!line) memory.seeker_since_sec = -1.0;
        else if (memory.seeker_since_sec < 0.0 || memory.seeker_observer != line->observer ||
                 std::abs(std::remainder(line->degrees - memory.seeker_bearing_deg, 360.0)) > std::max(STEADY_BEARING_DEG, line->error)) {
            memory.seeker_observer = line->observer;
            memory.seeker_bearing_deg = line->degrees;
            memory.seeker_since_sec = now;
        }
        const bool steady_bearing = (!moving || c.passive_bias_nm > 0.0) && memory.seeker_since_sec >= 0.0 && now - memory.seeker_since_sec >= STEADY_BEARING_SEC;

        if (seeker && !memory.missile) {
            memory.missile = true;
            memory.reason = "missile seeker heard";
        }
        if (flying && !memory.missile) {
            const bool height = c.height_time_sec >= 0.0 && now - c.height_time_sec <= EVIDENCE_AGE_SEC;
            const bool low = height && c.height_m <= LOW_HEIGHT_M;
            const int speed = speed_score(slowest);
            int score = speed + (steady ? 2 : 0) + (low ? 2 : 0);
            // An airliner overhead is on a collision course too, but far too high.
            if (((height && c.height_m > HIGH_HEIGHT_M) || (memory.like_airliner && !low)) && speed < 3) score -= 2;
            if (speed > 0 && score >= MISSILE_SCORE) {
                memory.missile = true;
                memory.reason = std::to_string(static_cast<int>(std::lround(c.estimated_speed_kts / 10.0)) * 10) + " kt" +
                    (low ? ", very low" : "") + (steady ? ", closing" : "");
            }
        }
        // Too slow after all, unless its seeker is on the air.
        if (memory.missile && !seeker && moving &&
            c.estimated_speed_kts + speed_sigma_kts(c) < NOT_A_MISSILE_KTS) {
            memory.missile = memory.vampire = false;
            memory.reason.clear();
        }
        steady |= steady_bearing;
        if (memory.missile && steady && !memory.vampire) {
            if (steady_bearing) memory.reason += ", steady bearing";
            memory.vampire = true;
            new_vampires.push_back(id);
        }
        if (memory.missile) {
            c.classified = true;
            c.contact_type = memory.vampire ? "hostile_anti_ship_missile" : "unknown_missile";
        } else if (flying) {
            c.classified = true;
            c.contact_type = "air"; // A surface-search radar cannot tell; the speed can.
        }
        // One on a collision course may still turn out to be a missile.
        if (flying && !closing && !memory.missile && c.estimated_speed_kts - 2.0 * speed_sigma_kts(c) > FASTER_THAN_ROTORS_KTS) memory.fixed_wing = true;
    }

    // Who fired? Only a single match counts: a wrong guess could be a merchant.
    const auto only = [&](uint32_t self, auto&& matches) {
        uint32_t found = 0;
        int count = 0;
        for (const auto& [id, c] : contacts) {
            if (id == self || c.automatic.missile || c.contact_type == "torpedo" || c.last_position_sec < 0.0 ||
                now - c.last_position_sec > SHOOTER_PLOT_AGE_SEC) continue;
            if (matches(c)) { found = id; ++count; }
        }
        return count == 1 ? found : 0u;
    };
    for (const uint32_t id : new_vampires) {
        hostile(id, contacts.at(id).automatic.reason);
        contacts.at(id).automatic.shooter_wanted = true;
    }
    for (auto& [id, missile] : contacts) {
        if (!missile.automatic.shooter_wanted || !missile.motion_known) continue;
        missile.automatic.shooter_wanted = false;
        // Its first plot says where it came from only if it was plotted at once.
        if (missile.automatic.origin_sec < 0.0 || missile.automatic.origin_sec - missile.created_sec > UNSEEN_FLIGHT_SEC) {
            missile.automatic.trace_wanted = missile.automatic.origin_sec >= 0.0;
            continue;
        }
        uint32_t shooter = only(id, [&](const auto& c) {
            return distance_to_launch_nm(missile, c) <= std::min(MAX_ORIGIN_NM,
                ORIGIN_NM + missile.automatic.origin_sigma_nm + c.uncertainty_major_nm);
        });
        if (!shooter) shooter = only(id, [&](const auto& c) {
            return c.automatic.firing_seen_sec >= 0.0 && c.automatic.firing_seen_sec <= missile.automatic.origin_sec &&
                now - c.automatic.firing_seen_sec <= CLOSING_HORIZON_SEC && on_back_bearing(missile, c);
        });
        if (shooter) hostile(shooter, "missile came from it");
        else missile.automatic.trace_wanted = true;
    }
    // A sea-skimmer is first seen when it comes over the horizon, long after it was fired.
    // Its course still leads back to the ship. Merchants keep a navigation radar on, so one
    // heard with nothing else is not taken for the shooter.
    for (auto& [id, missile] : contacts) {
        if (!missile.automatic.trace_wanted || !missile.motion_known || missile.passive_bias_nm > 0.0 ||
            now - missile.last_position_sec > CLOSING_HOLD_SEC ||
            speed_sigma_kts(missile) > missile.estimated_speed_kts * std::tan(TRACE_COURSE_DEG * game_esm::rad)) continue;
        missile.automatic.trace_wanted = false;
        const auto may_have_fired = [](const auto& c) {
            return c.contact_type == "surface" && c.affiliation != ContactAffiliation::Friendly && !c.automatic.known_unarmed &&
                (c.automatic.other_radar || c.automatic.civil_radar_sec < 0.0);
        };
        // It did not come over the horizon but appeared next to a ship, and has turned since. Its course now says nothing.
        if (std::any_of(contacts.begin(), contacts.end(), [&](const auto& entry) {
                const auto& c = entry.second;
                return entry.first != id && c.last_position_sec >= 0.0 && now - c.last_position_sec <= SHOOTER_PLOT_AGE_SEC && may_have_fired(c) &&
                    std::hypot(c.estimated_x_nm - missile.automatic.origin_x_nm, c.estimated_y_nm - missile.automatic.origin_y_nm) <=
                        std::min(MAX_ORIGIN_NM, ORIGIN_NM + missile.automatic.origin_sigma_nm + c.uncertainty_major_nm); })) continue;
        const uint32_t shooter = only(id, [&](const auto& c) { return may_have_fired(c) && course_leads_back_to(missile, c); });
        if (shooter) hostile(shooter, "missile's course leads back to it");
    }
    double shelled = -1.0;
    for (const auto& unit : units) shelled = std::max(shelled, unit.shelled_sec);
    if (shelled >= 0.0 && now - shelled <= FIRING_AGE_SEC)
        if (const uint32_t shooter = only(0, [&](const auto& c) {
                return c.automatic.firing_seen_sec >= 0.0 &&
                    std::abs(c.automatic.firing_seen_sec - shelled) <= FIRING_AGE_SEC; }))
            hostile(shooter, "seen firing while we are under fire");
    return acts;
}

} // namespace game_auto_classification
