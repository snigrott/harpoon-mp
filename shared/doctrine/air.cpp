// Which aircraft leave their deck or base, what for, and when they come back (GR-086).
// Part of class ComputerCommander (commander.hpp).
#include "../geo.hpp"
#include "commander.hpp"
#include "../strike_settings.hpp"

namespace {
// Provisional game values.
constexpr double PLAN_SEC = 30.0;           // Looks at its aircraft this often.
constexpr double STRIKE_REACH_NM = 15.0;    // A missile must reach beyond the guns and short-range missiles of the target.
constexpr double INTERCEPT_NM = 200.0;      // Fighters are not sent farther than this.
constexpr double COMES_WITHIN_DEG = 30.0;    // An unknown aircraft on such a course comes to us.
constexpr double READY_WITHIN_MIN = 45.0;   // Others are for the next raid.
constexpr double TARGET_LOST_SEC = 600.0;   // Goes on this long to where the target was last reported.
constexpr double SEARCH_FOR_SEC = 1800.0;   // After the last missile of an attack somebody is still sent to look.
constexpr double LAUNCHED_BY_SEC = 3600.0;  // One that is not in the air by then never will be.
constexpr double LAND_SHOT = 0.9;           // Part of the reach of a missile for land from which an aircraft fires it.
constexpr int MISSILES_OF_ONE = 2;           // For land, from one aircraft.
constexpr double BOMBING_RUN_SEC = 900.0;   // After this long with its bombs still on it something is in the way.
constexpr size_t STRIKERS = 4, FIGHTERS = 2; // For one target.
}

// K2: missiles came from nobody on the plot, and no aircraft is up to look for him. One is launched. It needs no
// weapons: a helicopter goes first, then whoever is ready soonest. It comes home when its fuel says so.
void ComputerCommander::launch_searchers(const SnapshotPacket& picture) {
    for (Trail& trail : trails_) {
        const auto up = [&](uint64_t id) { return id && std::any_of(own_.begin(), own_.end(), [&](const TrackState* t) { return t->id == id; }); };
        if (trail.enemy || now_ - trail.alarm > SEARCH_FOR_SEC || up(trail.scout) || up(trail.launched) || (trail.launched && now_ - trail.launched_sec < LAUNCHED_BY_SEC)) continue;
        const AircraftAboard* best = nullptr;
        const auto rank = [](const AircraftAboard& a) { return std::tuple(!a.rotary, a.strike_nm > 0.0f || a.bombs || a.gives_fuel || a.jammer, a.minutes_to_launch(), a.id); };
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
    for (const TrackState* host : hosts_) {
        if (!host->air_aboard) continue;
        listen_to(*host);
        launch_strike(picture, *host);
        launch_interceptors(picture, *host);
        launch_raid(picture, *host);
        keep_patrol(picture, *host);
    }
}

std::vector<const AircraftAboard*> ComputerCommander::ready_aboard(const SnapshotPacket& picture, const TrackState& host, const std::function<bool(const AircraftAboard&)>& wanted) const {
    std::vector<const AircraftAboard*> ready;
    for (const auto& a : picture.aircraft)
        if (a.host_id == host.id && a.armed && a.host_ready && !a.launch_ordered && a.risk_pct == 0 && a.minutes_to_launch() <= READY_WITHIN_MIN && !air_tasks_.contains(a.id) && wanted(a)) ready.push_back(&a);
    std::sort(ready.begin(), ready.end(), [](const AircraftAboard* a, const AircraftAboard* b) {
        return a->minutes_to_launch() != b->minutes_to_launch() ? a->minutes_to_launch() < b->minutes_to_launch() : a->id < b->id; });
    return ready;
}

// raid: zero for one that goes alone.
void ComputerCommander::order_launch(const AircraftAboard& a, unsigned raid, const AirTask& task, const std::string& what) {
    CommandPacket order = blank(nullptr);
    order.controlled_id = a.id;
    order.air_order = AirOrder::Launch;
    orders_.push_back(order);
    air_tasks_[a.id] = task;
    air_tasks_[a.id].raid = raid;
    leaving_.push_back(a.id);
    reasons_.push_back(std::string("DECISION: ") + a.name + " " + doctrine::name(doctrine::Stage::Mission) + ": launched " + what);
}

// At ships. They leave together if somebody goes with them (GR-126), otherwise each by itself.
void ComputerCommander::launch_strike(const SnapshotPacket& picture, const TrackState& host) {
    if (static_cast<WeaponControlStatus>(host.doctrine[DoctrineField::WeaponsSurface]) == WeaponControlStatus::Hold) return;
    const auto ready = ready_aboard(picture, host, [](const AircraftAboard& a) { return a.strike_nm >= STRIKE_REACH_NM && !a.jammer; });
    std::map<uint64_t, std::pair<const TrackState*, std::vector<const AircraftAboard*>>> strikes_;
    std::map<uint64_t, Tanker> tankers;
    const auto on_it = [&](const TrackState& c) {
        const auto now = strikes_.find(c.id);
        return (now == strikes_.end() ? 0 : now->second.second.size()) + static_cast<size_t>(std::count_if(air_tasks_.begin(), air_tasks_.end(), [&](const auto& t) {
            return t.second.target == c.id && t.second.strike && t.second.role == AirTask::Role::Strike; })); };
    for (const AircraftAboard* plane : ready) {
        const double missile = 0.5 * plane->strike_nm;
        const auto free_target = [&](const TrackState& c) { return hostile_vessel(c) && c.platform_domain != PlatformDomain::Subsurface && doctrine::current(c) && on_it(c) < STRIKERS; };
        const TrackState* target = nearest(host, [&](const TrackState& c) { return free_target(c) && distance(host, c) <= plane->radius_nm + missile; });
        if (!target) target = nearest(host, [&](const TrackState& c) { // Farther out with a tanker.
            if (!free_target(c)) return false;
            if (!tankers.contains(c.id)) { const auto found = find_tanker(picture, host, geo::place(c), *plane); if (!found) return false; tankers[c.id] = *found; }
            return distance(host, c) <= with_tanker_nm(tankers[c.id], host, *plane) + missile; });
        if (!target) continue;
        auto& group = strikes_[target->id];
        group.first = target; group.second.push_back(plane);
    }
    for (const auto& [id, group] : strikes_) {
        const auto& [target, wing] = group;
        const bool far = std::any_of(wing.begin(), wing.end(), [&](const AircraftAboard* a) { return distance(host, *target) > a->radius_nm + 0.5 * a->strike_nm; });
        const auto tanker = far ? tankers.find(id) : tankers.end();
        const unsigned number = ++last_raid_;
        Raid& raid = raids_[number];
        double last = 0.0;
        for (const AircraftAboard* plane : wing) {
            order_launch(*plane, number, AirTask{id, true, now_, now_, target->lon, target->lat}, std::string("to strike ") + target->label);
            raid.strikers.push_back(plane->id);
            last = std::max(last, plane->minutes_to_launch());
        }
        support_raid(picture, host, number, tanker != tankers.end() ? &tanker->second : nullptr, geo::place(*target), last);
        raid.go_by_sec = now_ + last * 60.0 + waters_.air_war.wait_sec;
        if (raid.escorts.empty() && !raid.tanker && !raid.jammer) raid.under_way = true;
    }
}

void ComputerCommander::launch_interceptors(const SnapshotPacket& picture, const TrackState& host) {
    if (static_cast<WeaponControlStatus>(host.doctrine[DoctrineField::WeaponsAir]) == WeaponControlStatus::Hold) return;
    auto ready = ready_aboard(picture, host, [](const AircraftAboard& a) { return a.intercept_nm > 0.0f && !a.bombs && !a.jammer; });
    std::stable_sort(ready.begin(), ready.end(), [](const AircraftAboard* a, const AircraftAboard* b) { return !a->patrol.guide && b->patrol.guide; }); // Those take turns already.
    for (const AircraftAboard* plane : ready) {
        const TrackState* target = nearest(host, [&](const TrackState& c) {
            const double away = distance(host, c);
            const bool comes = c.motion_known && std::abs(turn(c.heading_deg, bearing(c, host))) <= COMES_WITHIN_DEG;
            return ((hostile_aircraft(c) && doctrine::current(c)) || (plane->radar && suspect_aircraft(c) && comes && away <= waters_.air_war.scramble_nm)) && away <= std::min<double>(INTERCEPT_NM, plane->radius_nm) &&
                static_cast<size_t>(std::count_if(air_tasks_.begin(), air_tasks_.end(), [&](const auto& t) { return t.second.target == c.id && !t.second.strike && !t.second.look; })) < FIGHTERS; });
        if (target) order_launch(*plane, 0, AirTask{target->id, false, now_, now_, target->lon, target->lat}, std::string("to intercept ") + target->label);
    }
}

bool ComputerCommander::order_home(const TrackState& unit, const char* why) {
    because(unit, doctrine::Stage::Mission, why);
    CommandPacket order = blank(&unit);
    order.air_order = AirOrder::Return;
    orders_.push_back(order);
    air_tasks_.erase(unit.id);
    return true;
}

// GR-125: aircraft with bombs, or missiles for land, leave together for a base.
void ComputerCommander::launch_raid(const SnapshotPacket& picture, const TrackState& host) {
    const auto& rules = waters_.air_war;
    const Strategy& orders = picture.orders_of(host.mission);
    if (bases_.empty()) return;
    const auto ready = ready_aboard(picture, host, [](const AircraftAboard& a) { return (a.bombs || a.land_nm > 0.0f) && !a.jammer; });
    if (ready.empty()) return;
    // First those whose missiles keep them away from it.
    for (const bool over : {false, true}) {
        if (over && rule_for_bases(host) == air_war::Bases::FromAfar) continue;
        std::vector<const AircraftAboard*> wing;
        for (const AircraftAboard* a : ready) {
            if ((a->land_nm < rules.afar_nm) != over || (over && !a->bombs)) continue;
            if (!wing.empty() && a->minutes_to_launch() > wing.front()->minutes_to_launch() + rules.leave_within_min) break;
            wing.push_back(a);
        }
        if (wing.empty()) continue;
        const auto reach = [&](const AircraftAboard& a) { return static_cast<double>(a.radius_nm) + (over ? 0.0 : LAND_SHOT * a.land_nm); };
        const bool careful = rule_for_bases(host) != air_war::Bases::PressHome;
        const auto with = [&](const AircraftAboard& a) { return !over ? Attack::Missiles : a.guided_bombs ? Attack::GuidedBombs : a.light_bombs == a.bombs ? Attack::LightWeapons : Attack::FreeBombs; };
        const Attack best = std::any_of(wing.begin(), wing.end(), [](const AircraftAboard* a) { return a->guided_bombs > 0; }) && over ? Attack::GuidedBombs : with(*wing.front());
        std::map<uint64_t, Tanker> tankers;
        const auto goes = [&](const AircraftAboard& a, const TrackState& b) { // By itself, or with a tanker on the way.
            if (distance(host, b) <= reach(a)) return true;
            if (!a.takes_fuel) return false;
            if (!tankers.contains(b.id)) { const auto found = find_tanker(picture, host, geo::place(b), a); if (!found) return false; tankers[b.id] = *found; }
            const Tanker& tanker = tankers[b.id];
            return (tanker.plane->gives_fuel & a.takes_fuel) && distance(host, b) <= with_tanker_nm(tanker, host, a) + reach(a) - a.radius_nm;
        };
        const TrackState* base = base_to_attack(host, orders, best, [&](const TrackState& b) {
            return std::any_of(wing.begin(), wing.end(), [&](const AircraftAboard* a) { return goes(*a, b); }); }).first;
        if (!base) continue;
        bool far = false;
        Raid raid;
        raid.base = base->id;
        double last = 0.0;
        const unsigned number = ++last_raid_;
        for (const AircraftAboard* a : wing) {
            if (!goes(*a, *base)) continue;
            if (raid.strikers.size() >= static_cast<size_t>(rules.raid_aircraft)) break;
            const auto aim = part_to_attack(*base, with(*a), careful); // Each takes what the others have left.
            if (!aim) continue;
            AirTask task{base->id, true, now_, now_, base->lon, base->lat};
            task.part = *aim; task.weapons = !over ? MISSILES_OF_ONE : with(*a) == Attack::FreeBombs ? std::max(1, static_cast<int>(std::lround(rules.free_bomb_counts * a->bombs))) : a->bombs;
            order_launch(*a, number, task, std::string("to attack ") + strikes::PART_NAMES[static_cast<size_t>(*aim)] + " of " + base->label);
            raid.strikers.push_back(a->id);
            last = std::max(last, a->minutes_to_launch());
            far |= distance(host, *base) > reach(*a);
        }
        if (raid.strikers.empty()) continue;
        raids_[number] = std::move(raid);
        support_raid(picture, host, number, far ? &tankers[base->id] : nullptr, geo::place(*base), last);
        raids_[number].go_by_sec = now_ + last * 60.0 + rules.wait_sec;
    }
}

// Out together, one bombing run, and home. The run is flown by the crew (GR-118): a course given meanwhile would end it.
bool ComputerCommander::fly_raid(const TrackState& unit, AirTask& task) {
    const auto& rules = waters_.air_war;
    const auto at = std::find_if(bases_.begin(), bases_.end(), [&](const TrackState* b) { return b->id == task.target; });
    int left = 0, bombs = 0;
    const WeaponState* weapon = nullptr;
    for (size_t i = 0; i < unit.weapon_count; ++i) {
        const auto& w = unit.weapons[i];
        if (w.weapon_type != 1 || !(w.land & LAND_CAN) || (w.land & LAND_NUCLEAR) || w.ammo == 0) continue;
        left += static_cast<int>(w.ammo);
        if (w.bomb) bombs += static_cast<int>(w.ammo);
        if (!weapon) weapon = &w;
    }
    if (left == 0) {
        if (task.weapons > 0) count_sent(task.target, task.part, task.weapons, now_ + 60.0);
        return order_home(unit, "has dropped its load, goes home");
    }
    if (at == bases_.end()) return order_home(unit, "its target is no more, goes home");
    const TrackState& base = **at;
    const double away = distance(unit, base), speed = std::max(unit.cruise_kts, unit.minimum_kts);
    const auto fire = [&](int rounds) {
        CommandPacket shot = blank(&unit);
        shot.fire_missile = 1; shot.weapon_slot = weapon->weapon_id; shot.target_contact_handle = base.id; shot.path.aim_part = task.part;
        if (unit.military_kts > 0.0f) shot.target_speed_kts = unit.military_kts;
        for (int n = 0; n < rounds; ++n) orders_.push_back(shot);
    };
    if (!weapon->bomb) {
        if (weapon->reach_nm <= 0.0f || away > weapon->reach_nm * LAND_SHOT) {
            because(unit, doctrine::Stage::Fight, "flies to fire at", &base);
            go(unit, bearing(unit, base), speed);
        } else if (task.run_sec < 0.0) {
            because(unit, doctrine::Stage::Fight, "fires at", &base);
            const int rounds = std::min(std::max(1, task.weapons), left);
            fire(rounds);
            count_sent(base.id, task.part, rounds, now_ + away / std::max(weapon->speed_kts, 1.0f) * 3600.0);
            task.weapons = 0; task.run_sec = now_;
        } else if (now_ - task.run_sec > 3.0 * THINK_SEC) return order_home(unit, "has fired, goes home");
        return true;
    }
    const auto kind = static_cast<strikes::BombKind>(weapon->bomb);
    const double height = !strikes::aimed_by_pilot(kind) ? rules.guided_bombs_from_m : strikes::cuts_runways(kind) ? rules.free_bombs_from_m : rules.light_weapons_from_m;
    if (task.run_sec >= 0.0) {
        if (now_ - task.run_sec <= BOMBING_RUN_SEC) return true;
        task.run_sec = -1.0;
        if (++task.runs >= 2) return order_home(unit, "cannot drop its bombs, goes home");
    }
    if (away > rules.bombing_run_nm) {
        because(unit, doctrine::Stage::Fight, "flies to bomb", &base);
        go(unit, bearing(unit, base), speed, away > rules.descend_nm ? std::min<double>(rules.cruise_m, unit.max_elevation_m) : height); // Low down a jet burns twice as much.
        return true;
    }
    // It has been fired at on the way: the batteries first after all.
    if (kind != strikes::BombKind::Free && base_shoots(base) && still_wanted(base, BasePart::Defences) > 0) task.part = BasePart::Defences;
    because(unit, doctrine::Stage::Fight, "begins its bombing run at", &base);
    task.run_sec = now_;
    fire(bombs);
    return true;
}

// An aircraft on such an errand does nothing else. Its weapons go by the rules of engagement, as always.
bool ComputerCommander::fly_task(const TrackState& unit) {
    const auto entry = air_tasks_.find(unit.id);
    if (entry == air_tasks_.end()) return false;
    AirTask& task = entry->second;
    if (task.look) return fly_look(unit, task);
    if (task.role == AirTask::Role::Tanker) return fly_tanker(unit, task);
    if (task.role == AirTask::Role::Jammer) return fly_jammer(unit, task);
    if (task.role == AirTask::Role::Escort) return fly_escort(unit, task);
    if (const auto raid = raids_.find(task.raid); raid != raids_.end()) { // GR-125, GR-126.
        if (!raid->second.under_way) {
            because(unit, doctrine::Stage::Mission, "waits for the others of its raid");
            return true;
        }
        if (meet_tanker(unit, task)) return true;
    }
    if (std::any_of(bases_.begin(), bases_.end(), [&](const TrackState* b) { return b->id == task.target; }) || task.part != BasePart::Automatic) return fly_raid(unit, task);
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
    go(unit, course_to_range(unit, *target, task.strike ? reach * share(unit, 0.7) : closes_to_nm(unit, *target, reach), speed), speed);
    return true;
}
