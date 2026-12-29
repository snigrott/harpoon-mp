#pragma once
#include "../contact_aging.hpp"
#include "../game_doctrine.hpp"
#include "../game_track_management.hpp"
#include <algorithm>
#include <cmath>
#include <string>

// GR-081: the questions that more than one decision asks. Each has its only answer here,
// for a ship by itself and for the commander of a side alike.
namespace doctrine {

using contact_aging::Kind;

// A contact as one unit sees it. What nobody knows about it cannot be asked.
struct Report {
    Kind kind = Kind::Unknown;
    ContactAffiliation affiliation = ContactAffiliation::Unknown;
    bool vampire = false;      // Recognized as a missile on its way to one of ours (GR-028).
    bool lost = false;         // Not current: see below.
    bool plotted = false;      // Otherwise there is only a bearing,
    bool heard = false;        // and this says whether it is the unit's own.
    double range_nm = 0.0;
    bool motion_known = false;
    double speed_kts = 0.0;
    double off_deg = 0.0;      // Its course, away from the line to the unit. 0: it comes straight on.
};

// ---- What is it? ----

// What flies is no ship. With nothing else to go by, its speed says so.
inline bool flies(const TrackState& c) {
    const Kind kind = contact_aging::kind_of(c);
    return contact_aging::fast(kind) || (kind == Kind::Unknown && c.motion_known && c.speed_kts >= game_auto_classification::FLYING_KTS);
}

// ---- Is the report too old? ----
// While a contact is in the picture one can go after it. Nobody fires at a lost one or takes
// alarm at it. What a receiver still hears is not lost, though its position may be seconds old.
inline bool current(const SideContact& c, double now) { return !contact_aging::lost(c, now) || c.esm_live_bearing_count > 0; }
inline bool current(const TrackState& c) { return !c.lost || c.esm_live_bearing_count > 0; }

// ---- Am I under attack? ----

inline constexpr double MISSILE_KTS = 300.0, COMES_ON_DEG = 30.0, GOES_AWAY_DEG = 90.0;

inline bool missile_attack(const Report& r) {
    if (r.lost) return false;
    if (!r.plotted) return r.vampire && r.heard;
    if (r.range_nm > game_doctrine::ATTACK_WARNING_NM) return false;
    return r.vampire || (r.affiliation == ContactAffiliation::Hostile && contact_aging::fast(r.kind) &&
        r.motion_known && r.speed_kts >= MISSILE_KTS && std::abs(r.off_deg) <= COMES_ON_DEG);
}
inline bool torpedo_attack(const Report& r) {
    if (r.kind != Kind::Torpedo || r.lost) return false;
    if (!r.plotted) return r.heard;
    return r.range_nm <= game_doctrine::TORPEDO_WARNING_NM && !(r.motion_known && std::abs(r.off_deg) > GOES_AWAY_DEG);
}

// ---- Is somebody else too close to the target? ----

// Which contacts have to be spared. Friends and neutrals always, the unknown unless on Free.
inline bool to_be_spared(ContactAffiliation affiliation, bool free) {
    return affiliation != ContactAffiliation::Hostile && !(free && affiliation == ContactAffiliation::Unknown);
}
// flight_hours: until the weapon is there. By then the other may have come closer.
inline bool in_the_way(double from_target_nm, double target_uncertainty_nm, bool motion_known, double speed_kts, double flight_hours) {
    const double speed = motion_known ? std::max(speed_kts, 5.0) : 20.0;
    return from_target_nm <= game_doctrine::bystander_distance_nm(target_uncertainty_nm, speed, flight_hours);
}

// ---- The same contact, from a side's track and from the picture ----

inline double course_off(double heading_deg, double from_x, double from_y, double to_x, double to_y) {
    return std::remainder(heading_deg - std::atan2(to_x - from_x, to_y - from_y) * 180.0 / 3.14159265358979323846, 360.0);
}
inline Report report(const SideContact& c, double now, double unit_x, double unit_y, bool heard) {
    Report r;
    r.kind = contact_aging::kind_of(c); r.affiliation = c.affiliation;
    r.vampire = game_auto_classification::is_vampire(c.contact_type);
    r.lost = !current(c, now); r.plotted = is_positional(c.kind); r.heard = heard;
    r.range_nm = std::hypot(c.estimated_x_nm - unit_x, c.estimated_y_nm - unit_y);
    r.motion_known = c.motion_known; r.speed_kts = c.estimated_speed_kts;
    r.off_deg = course_off(c.estimated_heading_deg, c.estimated_x_nm, c.estimated_y_nm, unit_x, unit_y);
    return r;
}
inline Report report(const TrackState& c, const TrackState& unit) {
    Report r;
    r.kind = c.known_torpedo ? Kind::Torpedo : contact_aging::kind_of(c);
    if (r.kind == Kind::Unknown && (c.platform_domain == PlatformDomain::Air || flies(c))) r.kind = Kind::Aircraft;
    r.affiliation = c.affiliation;
    r.vampire = std::string(c.label).rfind("VAMPIRE", 0) == 0;
    r.lost = !current(c); r.plotted = c.solution != ContactSolution::BearingOnly;
    r.heard = !r.plotted && std::hypot(c.bearing_origin_x_nm - unit.x_nm, c.bearing_origin_y_nm - unit.y_nm) <= 1.0; // Another ship's bearing says nothing about this one.
    r.range_nm = std::hypot(c.x_nm - unit.x_nm, c.y_nm - unit.y_nm);
    r.motion_known = c.motion_known; r.speed_kts = c.speed_kts;
    r.off_deg = course_off(c.heading_deg, c.x_nm, c.y_nm, unit.x_nm, unit.y_nm);
    return r;
}

} // namespace doctrine
