#pragma once
// GR-078: how a contact ages once nobody sees or hears it. One rule for every sensor.
// The server decides when a contact is lost and when it is gone, the map draws it
// accordingly. Times are only here.
#include "game_auto_classification.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace contact_aging {

enum class Kind : uint8_t { Unknown, Ship, Submarine, Aircraft, Missile, Torpedo, Land };

// Seconds, counted from when the sensor should have reported it again.
struct Times {
    double lost_sec;  // From here on it is drawn as lost.
    double gone_sec;  // Then it leaves the picture.
    double coast_sec; // So long its last course is followed. Afterwards it stays, and only the doubt grows.
};

// Estimates. Except for missiles, "gone" is about the time to move ten miles.
inline Times times(Kind kind) {
    constexpr double never = std::numeric_limits<double>::infinity();
    switch (kind) {
        case Kind::Missile: return {5.0, 20.0, 60.0};
        case Kind::Aircraft: return {15.0, 90.0, 120.0};
        case Kind::Torpedo: return {60.0, 180.0, 60.0};
        case Kind::Ship: return {60.0, 1800.0, 60.0};
        case Kind::Submarine: return {60.0, 3600.0, 60.0};
        case Kind::Land: return {never, never, 60.0};
        case Kind::Unknown: break;
    }
    return {15.0, 1800.0, 60.0}; // It may be an aircraft or a ship.
}
inline bool leaves_no_wreck(Kind kind) { return kind == Kind::Missile || kind == Kind::Aircraft || kind == Kind::Torpedo; }
inline bool fast(Kind kind) { return kind == Kind::Missile || kind == Kind::Aircraft; }

inline Kind kind_of(const std::string& type, bool missile, double measured_kts) {
    if (missile || game_auto_classification::is_missile(type)) return Kind::Missile;
    if (type == "air") return Kind::Aircraft;
    if (type == "torpedo") return Kind::Torpedo;
    if (type == "surface") return Kind::Ship;
    if (type == "subsurface" || type == "submarine") return Kind::Submarine;
    if (type == "land") return Kind::Land;
    return measured_kts >= game_auto_classification::FLYING_KTS ? Kind::Aircraft : Kind::Unknown;
}
template<class Contact>
Kind kind_of(const Contact& contact) {
    return kind_of(contact.classified ? contact.contact_type : std::string("unknown"), contact.automatic.missile || contact.missile_motion,
        contact.motion_known ? contact.estimated_speed_kts : 0.0);
}

// How long past due. Sensors look at intervals; between two looks nothing is lost.
template<class Contact>
double overdue_sec(const Contact& contact, double now) {
    return now - contact.last_update_sec - contact.look_interval_sec;
}
template<class Contact>
bool lost(const Contact& contact, double now) { return overdue_sec(contact, now) > times(kind_of(contact)).lost_sec; }
// While a receiver still hears it, it is not gone, however old its position.
template<class Contact>
bool gone(const Contact& contact, double now) {
    return contact.esm_live_bearing_count == 0 && overdue_sec(contact, now) > times(kind_of(contact)).gone_sec;
}
// A missile or an aircraft has left a position that can no longer be carried forward.
template<class Contact>
bool outrun(const Contact& contact, double now) {
    const Kind kind = kind_of(contact);
    return fast(kind) && lost(contact, now) && (!contact.motion_known || now - contact.last_position_sec > times(kind).coast_sec);
}

// ---- What the map shows ----

inline Kind kind_of(const TrackState& track) { return static_cast<Kind>(track.aging); }

// Lost contacts are dimmed, more and more until they go.
inline double opacity(const TrackState& track) {
    if (!track.lost) return 1.0;
    const double gone_sec = times(kind_of(track)).gone_sec;
    return std::isfinite(gone_sec) ? 0.60 - 0.30 * std::clamp(track.solution_age_sec / gone_sec, 0.0, 1.0) : 0.60;
}

// "lost 45 s", "lost 12 min": since the last report.
inline std::string text(const TrackState& track) {
    const long seconds = std::lround(std::max(0.0f, track.solution_age_sec));
    return "lost " + (seconds < 120 ? std::to_string(seconds) + " s" : std::to_string(seconds / 60) + " min");
}

// Speed to reckon with when nobody measured one.
inline double assumed_kts(const TrackState& track) {
    if (track.motion_known) return track.speed_kts;
    return kind_of(track) == Kind::Submarine ? 10.0 : 20.0;
}

} // namespace contact_aging
