#pragma once
// Pure client-side logic behind the staff messages, unit list, course plotting
// and range/bearing tools. No Qt, so it is tested without a display. It uses
// only the side-owned snapshot and event text the player already receives.
#include "protocol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace staff {

enum class AlertKind : uint8_t { NewContact, IncomingMissile, OwnDamage, WeaponResult, OrderRejected };

struct Alert {
    AlertKind kind = AlertKind::NewContact;
    uint64_t track_id = 0; // Track to show; zero when there is none.
    std::string text;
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
            if (is_missile_contact(track)) {
                if (missiles_.insert(id).second && started_)
                    alerts.push_back({AlertKind::IncomingMissile, track.id, "Missile detected: " + track_name(track)});
            } else if (contacts_.insert(id).second && started_) {
                fresh.push_back(&track);
            }
        }
        // A truncated snapshot can omit a unit that is still alive.
        if (!snapshot.truncated())
            for (const auto& [id, unit] : own_)
                if (!own.count(id))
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
    if (category == "WEAPON IMPACT") return Alert{AlertKind::WeaponResult, 0, detail};
    return std::nullopt;
}

struct RangeBearing { double range_nm = 0.0; double bearing_deg = 0.0; };

inline RangeBearing range_bearing(double from_x, double from_y, double to_x, double to_y) {
    const double dx = to_x - from_x, dy = to_y - from_y;
    double bearing = std::atan2(dx, dy) * 180.0 / 3.14159265358979323846;
    if (bearing < 0.0) bearing += 360.0;
    return {std::hypot(dx, dy), bearing};
}

// The course field holds one decimal and stops at 359.9, so 359.96 is north.
inline double orderable_course(double degrees) {
    double course = std::fmod(degrees, 360.0);
    if (course < 0.0) course += 360.0;
    course = std::round(course * 10.0) / 10.0;
    return course >= 360.0 ? 0.0 : course;
}

// Negative when the time is unknown.
inline double travel_minutes(double range_nm, double speed_kts) {
    return speed_kts > 0.0 ? range_nm / speed_kts * 60.0 : -1.0;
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
