// Which aircraft leave their deck or base, what for, and when they come back (GR-086).
// Part of class ComputerCommander (commander.hpp).
#include "../geo.hpp"
#include "commander.hpp"

namespace {
// Provisional game values.
constexpr double PLAN_SEC = 30.0;           // Looks at its aircraft this often.
constexpr double STRIKE_REACH_NM = 15.0;    // A missile must reach beyond the guns and short-range missiles of the target.
constexpr double INTERCEPT_NM = 200.0;      // Fighters are not sent farther than this.
constexpr double READY_WITHIN_MIN = 45.0;   // Others are for the next raid.
constexpr double TARGET_LOST_SEC = 600.0;   // Goes on this long to where the target was last reported.
constexpr double SEARCH_FOR_SEC = 1800.0;   // After the last missile of an attack somebody is still sent to look.
constexpr double LAUNCHED_BY_SEC = 3600.0;  // One that is not in the air by then never will be.
constexpr size_t STRIKERS = 4, FIGHTERS = 2; // For one target.
}

// K2: missiles came from nobody on the plot, and no aircraft is up to look for him. One is launched. It needs no
// weapons: a helicopter goes first, then whoever is ready soonest. It comes home when its fuel says so.
void ComputerCommander::launch_searchers(const SnapshotPacket& picture) {
    for (Trail& trail : trails_) {
        const auto up = [&](uint64_t id) { return id && std::any_of(own_.begin(), own_.end(), [&](const TrackState* t) { return t->id == id; }); };
        if (trail.enemy || now_ - trail.alarm > SEARCH_FOR_SEC || up(trail.scout) || up(trail.launched) || (trail.launched && now_ - trail.launched_sec < LAUNCHED_BY_SEC)) continue;
        const AircraftAboard* best = nullptr;
        const auto rank = [](const AircraftAboard& a) { return std::tuple(!a.rotary, a.strike_nm > 0.0f, a.minutes_to_launch(), a.id); };
        for (const TrackState* host : own_) {
            if (!host->air_aboard || host->abandoned || geo::distance(*host, trail) > ANSWERS_NM) continue;
            const auto style = picture.orders_of(host->mission).style;
            const auto memory = units_.find(host->id);
            if (style.look_first == LookFirst::Nobody || style.enemy == EnemyAction::Ignore || memory == units_.end() || memory->second.told_of != trail.missile) continue; // It has not heard of it.
            for (const auto& a : picture.aircraft)
                if (a.host_id == host->id && a.host_ready && !a.launch_ordered && a.risk_pct == 0 && a.minutes_to_launch() <= READY_WITHIN_MIN && !air_tasks_.contains(a.id) &&
                    a.radius_nm >= geo::distance(*host, trail) + 0.5 * TRAIL_NM && (!best || rank(a) < rank(*best))) best = &a;
        }
        if (!best) continue;
        CommandPacket order = blank(nullptr);
        order.controlled_id = best->id;
        order.air_order = AirOrder::Launch;
        orders_.push_back(order);
        trail.launched = best->id; trail.launched_sec = now_;
        reasons_.push_back(std::string("DECISION: ") + best->name + " " + doctrine::name(doctrine::Stage::Identify) + ": launched to search for whoever fired at us");
    }
}

// What a base or carrier has been told of decides, not the whole picture of the side.
void ComputerCommander::launch_aircraft(const SnapshotPacket& picture) {
    if (now_ < next_air_plan_sec_) return;
    next_air_plan_sec_ = now_ + PLAN_SEC;
    // Tasks of those that have been lost, or have come back.
    std::erase_if(air_tasks_, [&](const auto& entry) {
        return std::none_of(own_.begin(), own_.end(), [&](const TrackState* t) { return t->id == entry.first; }) &&
            std::none_of(picture.aircraft.begin(), picture.aircraft.end(), [&](const AircraftAboard& a) { return a.id == entry.first && a.launch_ordered; }) &&
            now_ - entry.second.ordered_sec > PLAN_SEC; });
    launch_searchers(picture);
    for (size_t i = 0; i < picture.track_count; ++i) {
        const TrackState& host = picture.tracks[i];
        if (host.solution != ContactSolution::Exact || host.air_aboard == 0 || host.abandoned) continue;
        listen_to(host);
        for (const bool strike : {true, false}) {
            const DoctrineField rule = strike ? DoctrineField::WeaponsSurface : DoctrineField::WeaponsAir;
            if (static_cast<WeaponControlStatus>(host.doctrine[rule]) == WeaponControlStatus::Hold) continue;
            std::vector<const AircraftAboard*> ready;
            for (const auto& a : picture.aircraft)
                if (a.host_id == host.id && a.armed && a.host_ready && !a.launch_ordered && a.risk_pct == 0 && a.minutes_to_launch() <= READY_WITHIN_MIN &&
                    !air_tasks_.contains(a.id) && (strike ? a.strike_nm >= STRIKE_REACH_NM : a.intercept_nm > 0.0f)) ready.push_back(&a);
            std::sort(ready.begin(), ready.end(), [](const AircraftAboard* a, const AircraftAboard* b) {
                return a->minutes_to_launch() != b->minutes_to_launch() ? a->minutes_to_launch() < b->minutes_to_launch() : a->id < b->id; });
            for (const AircraftAboard* plane : ready) {
                const size_t enough = strike ? STRIKERS : FIGHTERS;
                const double reach = strike ? plane->radius_nm + 0.5 * plane->strike_nm : std::min<double>(INTERCEPT_NM, plane->radius_nm);
                const TrackState* target = nearest(host, [&](const TrackState& c) {
                    return (strike ? hostile_vessel(c) && c.platform_domain != PlatformDomain::Subsurface : hostile_aircraft(c)) && doctrine::current(c) &&
                        distance(host, c) <= reach && static_cast<size_t>(std::count_if(air_tasks_.begin(), air_tasks_.end(),
                            [&](const auto& t) { return t.second.target == c.id && t.second.strike == strike; })) < enough; });
                if (!target) continue;
                CommandPacket order = blank(nullptr);
                order.controlled_id = plane->id;
                order.air_order = AirOrder::Launch;
                orders_.push_back(order);
                air_tasks_[plane->id] = {target->id, strike, now_, now_, target->lon, target->lat};
                reasons_.push_back(std::string("DECISION: ") + plane->name + " " + doctrine::name(doctrine::Stage::Mission) + ": launched " +
                    (strike ? "to strike " : "to intercept ") + target->label);
            }
        }
    }
}

// An aircraft on such an errand does nothing else. Its weapons go by the rules of engagement, as always.
bool ComputerCommander::fly_task(const TrackState& unit) {
    const auto entry = air_tasks_.find(unit.id);
    if (entry == air_tasks_.end()) return false;
    AirTask& task = entry->second;
    if (task.look) return fly_look(unit, task);
    const auto known = std::find_if(contacts_.begin(), contacts_.end(), [&](const TrackState* c) { return c->id == task.target; });
    const TrackState* target = known != contacts_.end() && plotted(**known) && doctrine::current(**known) ? *known : nullptr;
    if (target) { task.seen_sec = now_; task.lon = target->lon; task.lat = target->lat; }
    double reach = task.strike ? unit.weapon_range_nm : 0.0;
    if (!task.strike) for (size_t i = 0; i < unit.weapon_count; ++i)
        if (unit.weapons[i].ammo > 0) reach = std::max<double>(reach, unit.weapons[i].air_run_nm);
    const bool lost = !target && (now_ - task.seen_sec > TARGET_LOST_SEC || geo::distance(unit, task) < 5.0);
    if (reach <= 0.0 || lost) {
        because(unit, doctrine::Stage::Mission, reach <= 0.0 ? "has fired its missiles, goes home" : "finds nobody there, goes home");
        CommandPacket order = blank(&unit);
        order.air_order = AirOrder::Return;
        orders_.push_back(order);
        air_tasks_.erase(entry);
        return true;
    }
    const double speed = task.strike ? unit.cruise_kts : std::max(unit.cruise_kts, unit.military_kts);
    if (!target) {
        because(unit, doctrine::Stage::Mission, "flies to where its target was last reported");
        go(unit, bearing(unit.lon, unit.lat, task.lon, task.lat), speed);
        return true;
    }
    because(unit, doctrine::Stage::Fight, task.strike ? "flies to strike" : "intercepts", target);
    go(unit, course_to_range(unit, *target, reach * (task.strike ? share(unit, 0.7) : 0.5), speed), speed);
    return true;
}
