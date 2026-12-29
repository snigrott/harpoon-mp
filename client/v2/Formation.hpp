#pragma once
#include "protocol.hpp"
#include "game_follow.hpp"
#include <algorithm>
#include <cmath>

// Places in a formation (GR-089), without Qt. The guide is the unit the others keep station on.
namespace formation {

struct Place { double nm = 0.0, deg = 0.0; }; // From the guide: from its bow, or from north.

inline double turn(double deg) { const double t = std::fmod(deg, 360.0); return t < 0.0 ? t + 360.0 : t; }

// Where a point is from the guide, x east and y north of it, as it can be ordered.
inline Place place(double x_nm, double y_nm, double course_deg, bool relative) {
    const double nm = std::hypot(x_nm, y_nm);
    const double bearing = nm > 1.0e-6 ? std::atan2(x_nm, y_nm) * 180.0 / 3.14159265358979323846 : course_deg;
    return {std::clamp(std::round(nm * 10.0) / 10.0, game_follow::MIN_NM, game_follow::MAX_NM), turn(std::round(turn(bearing - (relative ? course_deg : 0.0))))};
}
inline Place now(const TrackState& unit, const TrackState& guide, bool relative) {
    return place(unit.x_nm - guide.x_nm, unit.y_nm - guide.y_nm, guide.heading_deg, relative);
}
// The same place counted the other way.
inline Place recount(Place p, double course_deg, bool relative) { p.deg = turn(std::round(p.deg + (relative ? -course_deg : course_deg))); return p; }

inline bool keeps_station(const TrackState& unit, uint64_t guide) {
    return unit.station != Station::AnySide && unit.follow_count == 1 && unit.follow[0] == guide;
}

// The escort that decides how fast the guide goes, as on the server (keep_formations). Nullptr without one.
inline const TrackState* slowest(const SnapshotPacket& snapshot, uint64_t guide) {
    const TrackState* found = nullptr;
    for (size_t i = 0; i < snapshot.track_count; ++i) {
        const TrackState& t = snapshot.tracks[i];
        if (t.solution != ContactSolution::Exact || t.is_missile || t.is_aircraft || t.is_base || t.abandoned || t.unmanned_control || !keeps_station(t, guide) ||
            t.speed_limit_kts < game_follow::LEFT_BEHIND_KTS) continue;
        if (!found || t.speed_limit_kts < found->speed_limit_kts) found = &t;
    }
    return found;
}

inline CommandPacket order(const TrackState& unit, uint64_t guide, const Place& p, bool relative) {
    CommandPacket command{};
    command.controlled_id = static_cast<uint32_t>(unit.id);
    command.target_heading_deg = static_cast<float>(turn(unit.ordered_heading_deg));
    command.target_speed_kts = unit.ordered_speed_kts;
    command.set_follow = 1;
    if (!guide) return command; // Leaves the formation.
    command.follow_count = 1;
    command.follow[0] = guide;
    command.follow_nm = static_cast<float>(p.nm);
    command.station = relative ? Station::Relative : Station::True;
    command.station_deg = static_cast<float>(p.deg);
    return command;
}

} // namespace formation
