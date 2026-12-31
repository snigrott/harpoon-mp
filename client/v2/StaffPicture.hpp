#pragma once
// Pure client-side logic behind the staff messages, unit list, course plotting
// and range/bearing tools. No Qt, so it is tested without a display. It uses
// only the side-owned snapshot and event text the player already receives.
#include "geo.hpp"
#include "protocol.hpp"
#include "game_route.hpp"
#include "game_ship_handling.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace staff {

enum class AlertKind : uint8_t { NewContact, IncomingMissile, OwnDamage, WeaponResult, OrderRejected, Notice };

struct Alert {
    AlertKind kind = AlertKind::NewContact;
    uint64_t track_id = 0; // Track to show; zero when there is none.
    std::string text;
    std::string key = {}; // Messages with the same key share one card.
};

inline std::string track_name(const TrackState& track) {
    const auto* end = std::find(track.label, track.label + sizeof(track.label), '\0');
    return std::string(track.label, end);
}

// The server deliberately never flags a foreign track as a missile. The side's
// own assessment is its designator (config/contact_designators.json).
inline bool is_missile_contact(const TrackState& track) {
    const std::string name = track_name(track);
    return track.solution != ContactSolution::Exact &&
        (track.is_missile || name.rfind("VAMPIRE", 0) == 0 || name.rfind("MISSILE", 0) == 0);
}

// 1:40, or 0:07.
inline std::string clock_text(double seconds) {
    const int whole = static_cast<int>(std::lround(std::max(0.0, seconds)));
    const int rest = whole % 60;
    return std::to_string(whole / 60) + (rest < 10 ? ":0" : ":") + std::to_string(rest);
}

inline const TrackState* track_with_id(const SnapshotPacket& snapshot, uint64_t id) {
    for (size_t i = 0; id && i < snapshot.track_count; ++i)
        if (snapshot.tracks[i].id == id) return &snapshot.tracks[i];
    return nullptr;
}

// Weapons in flight at a contact, or coming at an own unit; the first to arrive
// leads and unknown times come last.
inline std::vector<const TrackState*> weapons_at(const SnapshotPacket& snapshot, uint64_t id) {
    std::vector<const TrackState*> found;
    for (size_t i = 0; id && i < snapshot.track_count; ++i) {
        const auto& track = snapshot.tracks[i];
        const bool weapon = track.solution == ContactSolution::Exact ? track.is_missile != 0
            : track.inbound == InboundThreat::Inbound;
        if (weapon && track.weapon_target_id == id) found.push_back(&track);
    }
    std::stable_sort(found.begin(), found.end(), [](const auto* a, const auto* b) {
        const float left = a->missile_estimated_impact_sec, right = b->missile_estimated_impact_sec;
        return left >= 0.0f && (right < 0.0f || left < right);
    });
    return found;
}

// One message for each threatened unit, however many weapons are coming.
inline std::vector<Alert> inbound_threats(const SnapshotPacket& snapshot) {
    std::map<uint64_t, std::vector<const TrackState*>> by_unit;
    for (size_t i = 0; i < snapshot.track_count; ++i) {
        const auto& track = snapshot.tracks[i];
        const uint64_t unit = track.weapon_target_id;
        if (track.solution != ContactSolution::Exact && track.inbound != InboundThreat::None) by_unit[unit].push_back(&track);
    }
    std::vector<Alert> threats;
    for (const auto& [unit, tracks] : by_unit) {
        const auto* own = track_with_id(snapshot, unit);
        const std::string name = own ? track_name(*own) : "our forces";
        const TrackState* first = nullptr;
        size_t coming = 0;
        for (const auto* track : tracks) {
            if (track->inbound != InboundThreat::Inbound) continue;
            ++coming;
            const float seconds = track->missile_estimated_impact_sec;
            if (!first || (seconds >= 0.0f && (first->missile_estimated_impact_sec < 0.0f ||
                    seconds < first->missile_estimated_impact_sec))) first = track;
        }
        std::string text;
        if (first) {
            const float seconds = first->missile_estimated_impact_sec;
            text = (coming > 1 ? std::to_string(coming) + " weapons" : track_name(*first)) + " inbound to " + name +
                (seconds < 0.0f ? std::string(", time to impact unknown")
                    : (coming > 1 ? ", first impact in about " : ", impact in about ") + clock_text(seconds));
        } else {
            first = tracks.front();
            text = (tracks.size() > 1 ? std::to_string(tracks.size()) + " missiles" : track_name(*first)) +
                " within weapon range of " + name;
        }
        threats.push_back({AlertKind::IncomingMissile, first->id, text, "inbound:" + std::to_string(unit)});
    }
    return threats;
}

// Reports changes between snapshots. Comparing the picture itself, instead of
// parsing sensor messages, gives one alert per contact however many sensors
// report it.
class PictureWatch {
public:
    void reset() { *this = PictureWatch{}; }

    std::vector<Alert> update(const SnapshotPacket& snapshot) {
        std::vector<Alert> alerts;
        std::vector<const TrackState*> fresh;
        std::map<uint64_t, OwnUnit> own;
        std::set<std::string> threatened; // Units with a new threat.
        for (size_t i = 0; i < snapshot.track_count; ++i) {
            const auto& track = snapshot.tracks[i];
            const uint64_t id = track.id; // Wire structs are packed: copy before binding a reference.
            if (track.solution == ContactSolution::Exact) {
                if (track.is_missile) continue;
                const auto previous = own_.find(id);
                // Fire and flooding wear a ship down a point at a time; the
                // damage-control messages cover that.
                const bool wearing = (track.fire_pct || track.flood_pct) && previous != own_.end() &&
                    previous->second.dp - track.dp == 1;
                if (previous != own_.end() && track.dp < previous->second.dp && !wearing)
                    alerts.push_back({AlertKind::OwnDamage, track.id, track_name(track) + " hit: hull " +
                        std::to_string(track.dp) + " of " + std::to_string(track.max_dp)});
                own[id] = {track.dp, track_name(track)};
                continue;
            }
            if (track.inbound != InboundThreat::None) {
                // News again when a missile in range turns out to be coming in.
                auto& known = inbound_[id];
                if (known != InboundThreat::Inbound && known != track.inbound) {
                    known = track.inbound;
                    const uint64_t unit = track.weapon_target_id;
                    threatened.insert("inbound:" + std::to_string(unit));
                }
                missiles_.insert(id);
                contacts_.insert(id);
            } else if (is_missile_contact(track)) {
                if (missiles_.insert(id).second && started_)
                    alerts.push_back({AlertKind::IncomingMissile, track.id, "Missile detected: " + track_name(track)});
            } else if (contacts_.insert(id).second && started_ && track.platform_domain != PlatformDomain::Land) {
                fresh.push_back(&track);
            }
        }
        // Told even at join time: this cannot wait.
        for (auto& threat : inbound_threats(snapshot))
            if (threatened.count(threat.key)) alerts.push_back(std::move(threat));
        // A truncated snapshot can omit a unit that is still alive.
        if (!snapshot.truncated())
            for (const auto& [id, unit] : own_)
                if (!own.count(id) && std::none_of(snapshot.aircraft.begin(), snapshot.aircraft.end(), [id = id](const AircraftAboard& a) { return a.id == id; })) // Those have landed.
                    alerts.push_back({AlertKind::OwnDamage, 0, unit.name + " is no longer reporting"});
        if (snapshot.truncated())
            for (const auto& entry : own_) own.insert(entry);
        own_ = std::move(own);

        if (fresh.size() == 1) {
            alerts.push_back({AlertKind::NewContact, fresh.front()->id, "New contact: " + track_name(*fresh.front())});
        } else if (!fresh.empty()) {
            std::string names;
            for (size_t i = 0; i < fresh.size() && i < 3; ++i)
                names += (i ? ", " : "") + track_name(*fresh[i]);
            if (fresh.size() > 3) names += " and " + std::to_string(fresh.size() - 3) + " more";
            alerts.push_back({AlertKind::NewContact, fresh.front()->id,
                std::to_string(fresh.size()) + " new contacts: " + names});
        }
        started_ = true; // The picture at join time is not news.
        return alerts;
    }

private:
    struct OwnUnit { int dp = 0; std::string name; };
    std::set<uint64_t> contacts_, missiles_;
    std::map<uint64_t, InboundThreat> inbound_;
    std::map<uint64_t, OwnUnit> own_;
    bool started_ = false;
};

// Refused orders and weapon impacts exist only as event text. Anything not
// recognized stays in the event log, so new server wording is harmless.
inline std::optional<Alert> alert_from_event(const std::string& event) {
    std::string body = event;
    if (body.rfind("[T+", 0) == 0) {
        const auto end = body.find("] ");
        if (end != std::string::npos) body.erase(0, end + 2);
    }
    const auto colon = body.find(": ");
    if (colon == std::string::npos) return std::nullopt;
    const std::string category = body.substr(0, colon);
    std::string detail = body.substr(colon + 2);
    if (detail.rfind("[", 0) == 0) { // Side tag: the player knows their side.
        const auto end = detail.find("] ");
        if (end != std::string::npos) detail.erase(0, end + 2);
    }
    const std::string suffix = " REJECTED";
    if (category.size() > suffix.size() &&
        category.compare(category.size() - suffix.size(), suffix.size(), suffix) == 0)
        return Alert{AlertKind::OrderRejected, 0, "Order refused: " + detail};
    if (category == "DAMAGE" || category == "DAMAGE CONTROL") return Alert{AlertKind::OwnDamage, 0, detail};
    if (category == "HELM" || category == "TIME" || category == "TURN" || category == "PLAYERS" || category == "GAME" || category == "UNITS" || category == "FUEL" || category == "FLIGHT" || category == "RADIO") return Alert{AlertKind::Notice, 0, detail};
    if (category == "TORPEDO WAKE") return Alert{AlertKind::IncomingMissile, 0, detail};
    if (category == "WEAPON IMPACT") return Alert{AlertKind::WeaponResult, 0, detail};
    return std::nullopt;
}

struct RangeBearing { double range_nm = 0.0; double bearing_deg = 0.0; };

inline RangeBearing range_bearing(double from_x, double from_y, double to_x, double to_y) {
    const auto way = geo::offset(geo::Place{from_x, from_y}, geo::Place{to_x, to_y});
    return {way.nm(), way.course()};
}

// 69°17.6'N 16°08.6'E
inline std::string place_text(double lon, double lat) {
    char text[64];
    const auto half = [](double degrees) { const long tenths = std::lround(std::abs(degrees) * 600.0); return std::pair(static_cast<int>(tenths / 600), static_cast<double>(tenths % 600) / 10.0); };
    const auto [d, m] = half(lat); const auto [e, n] = half(globe::wrapped(lon));
    std::snprintf(text, sizeof(text), "%02d°%04.1f'%c %03d°%04.1f'%c", d, m, lat < 0.0 ? 'S' : 'N', e, n, globe::wrapped(lon) < 0.0 ? 'W' : 'E');
    return text;
}

// The course field holds one decimal and stops at 359.9, so 359.96 is north.
inline double orderable_course(double degrees) {
    double course = std::fmod(degrees, 360.0);
    if (course < 0.0) course += 360.0;
    course = std::round(course * 10.0) / 10.0;
    return course >= 360.0 ? 0.0 : course;
}

// The least speed that can be ordered: astern for a surface ship.
inline double slowest_order_kts(const TrackState& unit) {
    return unit.is_aircraft || unit.is_submarine || unit.max_speed_kts <= 0.0f ? 0.0 : -game_ship_handling::ASTERN_SPEED * unit.max_speed_kts;
}

// Negative when the time is unknown.
inline double travel_minutes(double range_nm, double speed_kts) {
    return speed_kts > 0.0 ? range_nm / speed_kts * 60.0 : -1.0;
}

// Minutes until each point of a route, at the speeds planned for it. Negative from
// where the unit would lie still until told otherwise.
inline std::vector<double> route_minutes(const TrackState& unit, double lon, double lat, const RoutePacket& route) {
    std::vector<double> times;
    const double limit = unit.speed_limit_kts > 0.0f ? unit.speed_limit_kts : 1e9;
    double speed = std::min<double>(unit.ordered_speed_kts > 0.0f ? unit.ordered_speed_kts : unit.speed_kts, limit), time = 0.0;
    for (size_t i = 0; i < route.count && i < MAX_ROUTE_POINTS; ++i) {
        const bool there = i == 0 && unit.route_hold_min > 0.0f;
        if (!there && time >= 0.0) {
            const double leg = travel_minutes(geo::distance(geo::Place{lon, lat}, geo::Place{route.lon[i], route.lat[i]}), speed);
            time = leg < 0.0 ? -1.0 : time + leg;
        }
        times.push_back(time);
        lon = route.lon[i]; lat = route.lat[i];
        const RouteOrders orders = route.orders[i];
        if (!there && orders.set_speed && (orders.speed_kts > 0.0f || !orders.hold_min)) speed = std::min<double>(orders.speed_kts, limit);
        if (time >= 0.0) time += there ? unit.route_hold_min : orders.hold_min;
    }
    return times;
}

// Own units first, then contacts by threat and name. The unit list and the
// next/previous keys share this order. Own missiles are left out.
inline std::vector<uint64_t> unit_order(const SnapshotPacket& snapshot) {
    const auto rank = [](const TrackState& track) {
        if (track.solution == ContactSolution::Exact) return 0;
        if (is_missile_contact(track)) return 1;
        switch (track.affiliation) {
            case ContactAffiliation::Hostile: return 2;
            case ContactAffiliation::Unknown: return 3;
            case ContactAffiliation::Neutral: return 4;
            default: return 5;
        }
    };
    std::vector<const TrackState*> tracks;
    for (size_t i = 0; i < snapshot.track_count; ++i) {
        const auto& track = snapshot.tracks[i];
        if (track.solution != ContactSolution::Exact || !track.is_missile) tracks.push_back(&track);
    }
    std::sort(tracks.begin(), tracks.end(), [&](const auto* a, const auto* b) {
        if (rank(*a) != rank(*b)) return rank(*a) < rank(*b);
        if (rank(*a) == 0) return a->id < b->id; // Scenario order.
        const auto left = track_name(*a), right = track_name(*b);
        return left != right ? left < right : a->id < b->id;
    });
    std::vector<uint64_t> ids;
    for (const auto* track : tracks) ids.push_back(uint64_t{track->id});
    return ids;
}

inline uint64_t step_unit(const std::vector<uint64_t>& order, uint64_t current, int step) {
    if (order.empty()) return 0;
    const auto at = std::find(order.begin(), order.end(), current);
    if (at == order.end()) return step > 0 ? order.front() : order.back();
    const auto size = static_cast<long long>(order.size());
    return order[static_cast<size_t>(((at - order.begin()) + step % size + size) % size)];
}

} // namespace staff
