#pragma once
#include "protocol.hpp"
#include "game_follow.hpp"
#include "geo.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

// Places in a formation (GR-089), without Qt. The guide is the unit the others keep station on.
namespace formation {

struct Place { double nm = 0.0, deg = 0.0; }; // From the guide: from its bow, or from north.

inline double turn(double deg) { const double t = std::fmod(deg, 360.0); return t < 0.0 ? t + 360.0 : t; }

// Where a point is from the guide, x east and y north of it, as it can be ordered.
inline Place place(double east_nm, double north_nm, double course_deg, bool relative) {
    const double nm = std::hypot(east_nm, north_nm);
    const double bearing = nm > 1.0e-6 ? std::atan2(east_nm, north_nm) * 180.0 / 3.14159265358979323846 : course_deg;
    return {std::clamp(std::round(nm * 10.0) / 10.0, game_follow::MIN_NM, game_follow::MAX_NM), turn(std::round(turn(bearing - (relative ? course_deg : 0.0))))};
}
inline Place now(const TrackState& unit, const TrackState& guide, bool relative) {
    const auto way = geo::offset(guide, unit);
    return place(way.east, way.north, guide.heading_deg, relative);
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

// What a ship is for in a screen, by the type its symbol names (GR-005). Provisional.
enum class Role : uint8_t { MainBody, AirDefense, AntiSubmarine, Picket };
inline constexpr size_t ROLES = 4;

inline Role role(const TrackState& t) {
    const std::string_view code(t.symbol);
    if (t.is_submarine || code.starts_with("35")) return Role::Picket;
    if (code == "30120000" || code.starts_with("30120202") || code.starts_with("30120203")) return Role::AirDefense; // Cruisers, destroyers, warships of no given type.
    if (code.starts_with("301202") && !code.starts_with("30120200") && !code.starts_with("30120201")) return Role::AntiSubmarine; // Frigates and smaller.
    if (code.starts_with("301204") || code.starts_with("301205") || code.starts_with("301207")) return Role::AntiSubmarine;
    return Role::MainBody; // Carriers, battleships, landing ships, auxiliaries and merchants.
}
inline bool screens(const TrackState& t) {
    return !t.is_aircraft && !t.is_missile && !t.is_base && !t.abandoned && !t.unmanned_control && t.speed_limit_kts >= game_follow::LEFT_BEHIND_KTS;
}

struct Post { uint64_t id = 0; Role role = Role::MainBody; Place place; };

// A place for every ship: the middle of the ring of its role, `ring_nm` wide. The main body and the air
// defense stand all around, anti-submarine ships and pickets toward `facing_deg`, where submarines
// have to wait. Within a role everybody takes the place that makes for the shortest ways in all.
inline std::vector<Post> screen(const std::vector<const TrackState*>& units, const TrackState& guide, double ring_nm, double facing_deg, bool relative) {
    std::vector<const TrackState*> by_role[ROLES];
    for (const TrackState* t : units) if (t->id != guide.id && screens(*t)) by_role[static_cast<size_t>(role(*t))].push_back(t);
    // Without frigates every other destroyer hunts submarines.
    auto &air = by_role[static_cast<size_t>(Role::AirDefense)], &hunters = by_role[static_cast<size_t>(Role::AntiSubmarine)];
    if (hunters.empty()) {
        std::vector<const TrackState*> stay;
        int destroyers = 0;
        for (const TrackState* t : air) (std::string_view(t->symbol).starts_with("30120203") && ++destroyers % 2 == 0 ? hunters : stay).push_back(t);
        air = std::move(stay);
    }
    std::vector<Post> posts;
    for (size_t r = 0; r < ROLES; ++r) {
        auto& ships = by_role[r];
        const size_t n = ships.size();
        if (!n) continue;
        const auto what = static_cast<Role>(r);
        const double count = static_cast<double>(n);
        const double nm = std::clamp((static_cast<double>(r) + 0.5) * ring_nm, game_follow::MIN_NM, game_follow::MAX_NM);
        const bool around = what == Role::MainBody || what == Role::AirDefense;
        const double step = around ? 360.0 / count : n == 2 ? 60.0 : std::min(30.0, 150.0 / std::max(1.0, count - 1.0));
        const double first = !around ? -step * (count - 1.0) / 2.0 : n == 2 ? (what == Role::MainBody ? 90.0 : 60.0) : what == Role::MainBody ? 180.0 : 0.0;
        std::vector<Place> places;
        for (size_t i = 0; i < n; ++i)
            places.push_back({nm, turn(std::round(facing_deg + (around && n == 2 && what == Role::AirDefense ? (i ? 300.0 : 60.0) : first + step * static_cast<double>(i))))});
        // Both in order around the guide: then only where to begin is left to choose.
        std::sort(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.deg < b.deg; });
        std::sort(ships.begin(), ships.end(), [&](const TrackState* a, const TrackState* b) {
            return std::pair(now(*a, guide, relative).deg, a->id) < std::pair(now(*b, guide, relative).deg, b->id); });
        size_t best = 0;
        double shortest = 0.0;
        for (size_t shift = 0; shift < n; ++shift) {
            double way = 0.0;
            for (size_t i = 0; i < n; ++i) {
                const Place from = now(*ships[i], guide, relative), &to = places[(i + shift) % n];
                way += std::sqrt(std::max(0.0, from.nm * from.nm + to.nm * to.nm - 2.0 * from.nm * to.nm * std::cos((to.deg - from.deg) * 3.14159265358979323846 / 180.0)));
            }
            if (!shift || way < shortest) { shortest = way; best = shift; }
        }
        for (size_t i = 0; i < n; ++i) posts.push_back({ships[i]->id, what, places[(i + best) % n]});
    }
    return posts;
}
// The smallest distance between two of them, or to the guide.
inline double closest(const std::vector<Post>& posts) {
    double least = game_follow::MAX_NM;
    for (size_t i = 0; i < posts.size(); ++i) {
        const Place& a = posts[i].place;
        least = std::min(least, a.nm);
        for (size_t j = i + 1; j < posts.size(); ++j) {
            const Place& b = posts[j].place;
            least = std::min(least, std::sqrt(std::max(0.0, a.nm * a.nm + b.nm * b.nm - 2.0 * a.nm * b.nm * std::cos((a.deg - b.deg) * 3.14159265358979323846 / 180.0))));
        }
    }
    return least;
}

} // namespace formation
