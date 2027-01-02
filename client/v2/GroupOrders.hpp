#pragma once
#include "geo.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

// One order for several own units. The game knows single units only, so the client sends the
// order once for each; nothing here gives a unit anything a player could not order by hand.
namespace group_orders {

using Units = std::vector<const TrackState*>;

// GR-098: the units of a saved group that can take orders now. Fewer than two are no group.
inline std::vector<uint64_t> saved(const SnapshotPacket& snapshot, uint8_t number) {
    std::vector<uint64_t> found;
    for (size_t i = 0; number && i < snapshot.track_count; ++i) {
        const TrackState& t = snapshot.tracks[i];
        if (t.group == number && t.solution == ContactSolution::Exact && !t.is_missile && !t.abandoned) found.push_back(t.id);
    }
    if (found.size() < 2) found.clear();
    return found;
}
inline std::vector<uint8_t> saved_numbers(const SnapshotPacket& snapshot) {
    std::vector<uint8_t> found;
    bool used[MAX_GROUPS + 1]{};
    for (size_t i = 0; i < snapshot.track_count; ++i) used[std::min(snapshot.tracks[i].group, MAX_GROUPS)] = true;
    for (unsigned n = 1; n <= MAX_GROUPS; ++n) if (used[n] && !saved(snapshot, static_cast<uint8_t>(n)).empty()) found.push_back(static_cast<uint8_t>(n));
    return found;
}

// Keeps station on somebody else in the group, so moving the group moves it too.
inline bool escorts(const TrackState& unit, const Units& group) {
    for (size_t i = 0; i < std::min<size_t>(unit.follow_count, MAX_FOLLOWED); ++i)
        for (const TrackState* other : group) if (other->id != unit.id && other->id == unit.follow[i]) return true;
    return false;
}

// Ships go no faster than the slowest of them. Aircraft and ships do not hold each other back.
inline float together_kts(float wanted, const TrackState& leader, const Units& group) {
    for (const TrackState* unit : group)
        if (unit->is_aircraft == leader.is_aircraft && unit->max_speed_kts > 0.0f) wanted = std::min(wanted, unit->max_speed_kts);
    return wanted;
}

// The order for another unit, or nothing when it is not one to share: firing, chaff,
// ramming, single sensors, depth and everything about one torpedo or aircraft.
inline std::optional<CommandPacket> for_member(const CommandPacket& given, bool new_speed, const TrackState& leader, const TrackState& unit, const Units& group) {
    if (unit.id == given.controlled_id || given.fire_missile || given.fire_gun || given.deploy_chaff || given.ram || given.call_up || given.drop_buoy != BuoyKind::None || given.lay_mines || given.mark_mines || given.sweep_mines ||
        given.crash_dive || given.emergency_blow || given.set_sensor_emcon || given.torpedo_id || given.set_contact_affiliation || given.ask_identity ||
        given.air_order != AirOrder::None || given.group_order != GroupOrder::None) return std::nullopt;
    const bool alike = unit.is_aircraft == leader.is_aircraft, steered = !escorts(unit, group);
    CommandPacket next{};
    next.controlled_id = static_cast<uint32_t>(unit.id);
    const float heading = std::fmod(unit.ordered_heading_deg + 360.0f, 360.0f);
    next.target_heading_deg = given.new_course && steered ? given.target_heading_deg : heading;
    next.new_course = given.new_course && steered;
    next.target_speed_kts = new_speed && alike && steered ? given.target_speed_kts : unit.ordered_speed_kts;
    next.helm = alike && steered ? given.helm : HelmMode::Preserve;
    next.press_on_order = alike ? given.press_on_order : SwitchOrder::Preserve;
    next.emcon_order = given.emcon_order;
    next.computer_order = given.computer_order;
    if (given.set_follow) {
        for (size_t i = 0; i < given.follow_count; ++i) if (given.follow[i] == unit.id) return std::nullopt; // It is the one followed.
        next.set_follow = 1;
        next.follow_count = given.follow_count;
        next.follow_nm = given.follow_nm;
        next.station = given.station; next.station_deg = given.station_deg;
        std::copy(std::begin(given.follow), std::end(given.follow), std::begin(next.follow));
    }
    const bool any = next.new_course || (new_speed && alike && steered) || next.helm != HelmMode::Preserve || next.press_on_order != SwitchOrder::Preserve ||
        next.emcon_order != EmconModeOrder::Preserve || next.computer_order != SwitchOrder::Preserve || next.set_follow;
    return any ? std::optional(next) : std::nullopt;
}

// The same route beside the leader's, so that the group keeps its shape.
inline std::optional<RoutePacket> route_for(const RoutePacket& given, const TrackState& leader, const TrackState& unit, const Units& group) {
    if (unit.id == given.controlled_id || unit.is_aircraft != leader.is_aircraft || escorts(unit, group)) return std::nullopt;
    if (given.append && unit.route_count + given.count > MAX_ROUTE_POINTS) return std::nullopt;
    RoutePacket next = given;
    next.controlled_id = static_cast<uint32_t>(unit.id);
    next.edit = next.based_on = 0;
    // Points the leader has passed since the route was taken up for a change.
    const size_t passed = given.edit ? std::min<size_t>(static_cast<uint8_t>(leader.route_passed - given.based_on), given.count) : 0;
    next.count = 0;
    const auto beside = geo::offset(leader, unit);
    for (size_t i = 0; i < given.count; ++i) {
        const size_t from = given.loop ? (i + passed) % given.count : i + passed;
        if (from >= given.count) break;
        const auto at = geo::moved(geo::Place{given.lon[from], given.lat[from]}, beside);
        next.lon[next.count] = static_cast<float>(at.lon);
        next.lat[next.count] = static_cast<float>(at.lat);
        next.orders[next.count++] = given.orders[from];
    }
    return next;
}

} // namespace group_orders
