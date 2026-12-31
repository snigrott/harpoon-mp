// Who flies with a strike, and who keeps watch at home: escorts, tankers and air patrols (GR-126).
// Part of class ComputerCommander (commander.hpp). The strikes themselves are in air.cpp.
#include "../game_flight.hpp"
#include "commander.hpp"

namespace {
// Provisional game values.
constexpr double TANKER_READY_MIN = 45.0;
constexpr double TANKER_HEIGHT_M = 6000.0;
constexpr double AT_TANKER_NM = 40.0;       // From here an aircraft joins the tanker by itself.
constexpr double MEET_NM = 10.0;            // The tanker circles this near to the place where they meet.
constexpr double FULL_PCT = 90.0;
constexpr double LEAST_LEG_NM = 50.0;       // Nearer to home than this a tanker is no help.
constexpr double STATION_KEPT_NM = 3.0;
constexpr double NO_PATROL_SEC = 3600.0;    // After an order for a patrol that was not carried out.
constexpr double CLOSES_TO = 0.5;           // Part of the reach of its missile to which a fighter closes.
constexpr double KEEPS_FOE = 0.6;
constexpr double SLOWEST_KTS = 200.0, FASTEST_KTS = 700.0, HIGH_M = 1000.0; // An aircraft, not a missile.
constexpr double LOOKS_FROM_NM = 2.0;
constexpr double TANKER_KTS = 420.0;        // To compare times on the way.
}

// Without a radar it would not find anybody.
bool ComputerCommander::is_fighter(const AircraftAboard& a) { return a.intercept_nm > 0.0f && a.radar && !a.jammer && !a.bombs && !a.rotary && a.land_nm <= 0.0f && a.strike_nm < 15.0f; }

// Nobody knows who he is, or he flies so straight at us that he is taken for a missile (GR-028). Too slow and too high for one, and no
// airliner by what he sends or says: somebody has a look at him. Whoever sees him knows him.
bool ComputerCommander::suspect_aircraft(const TrackState& c) const {
    if (!plotted(c) || !doctrine::current(c) || !c.motion_known || c.speed_kts < SLOWEST_KTS || c.speed_kts > FASTEST_KTS || torpedo(c) ||
        c.affiliation == ContactAffiliation::Friendly || c.affiliation == ContactAffiliation::Neutral || (c.signal[0] && !c.signal_military) || (c.claim[0] && !c.claim_military)) return false;
    if (c.aging == static_cast<uint8_t>(contact_aging::Kind::Missile)) return c.elevation_known && c.elevation_m >= HIGH_M;
    return c.affiliation == ContactAffiliation::Unknown && c.aging == static_cast<uint8_t>(contact_aging::Kind::Aircraft);
}

double ComputerCommander::closes_to_nm(const TrackState& unit, const TrackState& c, double reach_nm) const {
    const bool may_fire = hostile_aircraft(c) || (c.aging == static_cast<uint8_t>(contact_aging::Kind::Aircraft) &&
        static_cast<WeaponControlStatus>(unit.doctrine[DoctrineField::WeaponsAir]) == WeaponControlStatus::Free);
    return may_fire ? reach_nm * CLOSES_TO : LOOKS_FROM_NM;
}

// A raid sets out when nobody is left aboard, or when it has waited long enough.
void ComputerCommander::mind_raids() {
    std::erase_if(raids_, [&](const auto& r) { return std::none_of(r.second.strikers.begin(), r.second.strikers.end(), [&](uint64_t id) { return air_tasks_.contains(id); }); });
    const auto aboard = [&](uint64_t id) { return std::find(leaving_.begin(), leaving_.end(), id) != leaving_.end(); };
    const auto up = [&](uint64_t id) { const auto t = std::find_if(own_.begin(), own_.end(), [&](const TrackState* o) { return o->id == id; }); return t == own_.end() ? nullptr : *t; };
    for (auto& [number, raid] : raids_) {
        if (!raid.under_way) {
            bool late = std::any_of(raid.strikers.begin(), raid.strikers.end(), aboard) || std::any_of(raid.escorts.begin(), raid.escorts.end(), aboard) || (raid.tanker && aboard(raid.tanker)) || (raid.jammer && aboard(raid.jammer));
            // One from another base may have farther to go than they have.
            const TrackState* tanker = raid.tanker ? up(raid.tanker) : nullptr;
            const TrackState* first = nullptr;
            for (const uint64_t id : raid.strikers) if (!first) first = up(id);
            const geo::Place meet{raid.meet_lon, raid.meet_lat};
            if (tanker && first && geo::distance(*tanker, meet) > geo::distance(*first, meet) + AT_TANKER_NM) late = true;
            raid.under_way = !late || now_ >= raid.go_by_sec;
        }
        // All that are still there have been at the tanker: on together.
        if (raid.tanker && !raid.fuelled)
            raid.fuelled = std::all_of(air_tasks_.begin(), air_tasks_.end(), [&, n = number](const auto& t) { return t.second.raid != n || t.second.role == AirTask::Role::Tanker || t.second.fuelled || aboard(t.first); });
    }
}

// ---- Tankers (GR-056) ----

// Where they meet lies on the way to the target. A tanker of another base may come there too.
std::optional<ComputerCommander::Tanker> ComputerCommander::find_tanker(const SnapshotPacket& picture, const TrackState& host, geo::Place target, const AircraftAboard& thirsty) const {
    if (!thirsty.takes_fuel) return std::nullopt;
    const auto& rules = waters_.air_war;
    const double leg = std::min(rules.meet_share * thirsty.radius_nm, geo::distance(host, target) - rules.meet_off_nm);
    if (leg < LEAST_LEG_NM) return std::nullopt;
    Tanker best;
    best.meet = geo::place(geo::ahead(host, geo::bearing(host, target), leg));
    double nearest_nm = 0.0;
    for (const auto& a : picture.aircraft) {
        if (!(a.gives_fuel & thirsty.takes_fuel) || !a.host_ready || a.launch_ordered || a.risk_pct || a.minutes_to_launch() > TANKER_READY_MIN || air_tasks_.contains(a.id)) continue;
        const auto from = std::find_if(hosts_.begin(), hosts_.end(), [&](const TrackState* h) { return h->id == a.host_id; });
        if (from == hosts_.end()) continue;
        const double nm = geo::distance(**from, best.meet);
        if (nm > a.radius_nm || (best.plane && nm >= nearest_nm)) continue;
        best.plane = &a; best.host = *from; nearest_nm = nm;
    }
    return best.plane ? std::optional(best) : std::nullopt;
}

// Full again after the first leg, it saves that leg on the way out: half of it for each way.
double ComputerCommander::with_tanker_nm(const Tanker& tanker, const TrackState& host, const AircraftAboard& a) const {
    return a.radius_nm + 0.5 * std::min<double>(geo::distance(host, tanker.meet), a.radius_nm);
}

void ComputerCommander::support_raid(const SnapshotPacket& picture, const TrackState& host, unsigned number, const Tanker* tanker, geo::Place target, double& last_min) {
    const auto& rules = waters_.air_war;
    Raid& raid = raids_[number];
    if (tanker) {
        AirTask task{raid.base, false, now_, now_, tanker->meet.lon, tanker->meet.lat};
        task.role = AirTask::Role::Tanker;
        order_launch(*tanker->plane, number, task, "as a tanker for the strike");
        raid.tanker = tanker->plane->id; raid.meet_lon = tanker->meet.lon; raid.meet_lat = tanker->meet.lat;
        last_min = std::max(last_min, tanker->plane->minutes_to_launch() + std::max(0.0, geo::distance(*tanker->host, tanker->meet) - geo::distance(host, tanker->meet)) / TANKER_KTS * 60.0);
    }
    const double away = geo::distance(host, target);
    const auto joins = [&](const AircraftAboard& a, AirTask::Role role, double stays_off_nm, const char* what) {
        if (a.minutes_to_launch() > last_min + rules.leave_within_min) return false;
        const bool drinks = tanker && (tanker->plane->gives_fuel & a.takes_fuel);
        if (away - stays_off_nm > (drinks ? with_tanker_nm(*tanker, host, a) : static_cast<double>(a.radius_nm))) return false;
        AirTask task{0, false, now_, now_, target.lon, target.lat};
        task.role = role;
        task.fuelled = !tanker || away - stays_off_nm <= a.radius_nm; // It needs none.
        order_launch(a, number, task, what);
        last_min = std::max(last_min, a.minutes_to_launch());
        return true;
    };
    // GR-123: its crew switches the jammer on by itself.
    for (const AircraftAboard* a : ready_aboard(picture, host, [](const AircraftAboard& p) { return p.jammer != 0; }))
        if (joins(*a, AirTask::Role::Jammer, rules.jammer_off_target_nm, "to jam radars for the strike")) { raid.jammer = a->id; break; }
    if (static_cast<WeaponControlStatus>(host.doctrine[DoctrineField::WeaponsAir]) == WeaponControlStatus::Hold) return;
    const int at_home = static_cast<int>(std::count_if(picture.aircraft.begin(), picture.aircraft.end(), [&](const AircraftAboard& a) { return a.host_id == host.id && is_fighter(a) && !a.launch_ordered && !air_tasks_.contains(a.id); }));
    const int wanted = std::min({(static_cast<int>(raid.strikers.size()) + rules.strikers_for_each_escort - 1) / rules.strikers_for_each_escort, rules.most_escorts, at_home - rules.kept_home});
    for (const AircraftAboard* a : ready_aboard(picture, host, is_fighter)) {
        if (static_cast<int>(raid.escorts.size()) >= wanted) break;
        if (!a->patrol.guide && joins(*a, AirTask::Role::Escort, rules.escort_off_base_nm, "to escort the strike")) raid.escorts.push_back(a->id);
    }
}

// The nearest of the strike that is still on its way.
const TrackState* ComputerCommander::charge_of(const TrackState& unit, const Raid& raid) const {
    const TrackState* charge = nullptr;
    for (const TrackState* t : own_)
        if (std::find(raid.strikers.begin(), raid.strikers.end(), t->id) != raid.strikers.end() && (!charge || distance(unit, *t) < distance(unit, *charge))) charge = t;
    return charge;
}

// Behind the strike, as the target sees it: there the noise hides it best. It keeps its distance from the target.
bool ComputerCommander::fly_jammer(const TrackState& unit, AirTask& task) {
    const auto& rules = waters_.air_war;
    const auto raid = raids_.find(task.raid);
    if (raid == raids_.end()) return order_home(unit, "the strike is on its way home, goes with it");
    const TrackState* charge = charge_of(unit, raid->second);
    if (!charge || !raid->second.under_way) { because(unit, doctrine::Stage::Mission, "waits for the strike"); return true; }
    if (meet_tanker(unit, task) || !air_tasks_.contains(unit.id)) return true;
    because(unit, doctrine::Stage::Mission, "jams radars for the strike");
    const double cruise = std::max(unit.cruise_kts, unit.minimum_kts), target_nm = geo::distance(unit, task);
    if (target_nm <= rules.jammer_off_target_nm * 1.1) { // Across the line, one way for ten minutes and then the other.
        const double toward = geo::bearing(unit, task), side = static_cast<uint64_t>(now_ / LEG_SEC) % 2 ? 1.0 : -1.0;
        go(unit, toward + side * (target_nm < rules.jammer_off_target_nm ? 110.0 : 90.0), cruise);
        return true;
    }
    const auto place = geo::ahead(*charge, geo::bearing(task, *charge), rules.jammer_behind_nm);
    const double behind = geo::distance(unit, place);
    const bool past = std::abs(turn(charge->heading_deg, geo::bearing(unit, place))) > 90.0;
    go(unit, past ? charge->heading_deg : geo::bearing(unit, place), past ? std::max<double>(0.85 * charge->speed_kts, unit.minimum_kts)
        : std::clamp<double>(charge->speed_kts + 5.0 * behind, cruise, std::max(unit.cruise_kts, unit.military_kts)));
    return true;
}

// Circles where they meet until all have been there, then goes home.
bool ComputerCommander::fly_tanker(const TrackState& unit, AirTask& task) {
    const auto raid = raids_.find(task.raid);
    if (raid == raids_.end() || raid->second.fuelled) return order_home(unit, raid == raids_.end() ? "nobody needs its fuel any more, goes home" : "has fuelled the strike, goes home");
    because(unit, doctrine::Stage::Mission, "flies to where it meets the strike");
    const geo::Place meet = geo::place(task);
    const double away = geo::distance(unit, meet), speed = std::max(unit.cruise_kts, unit.minimum_kts);
    go(unit, away > MEET_NM ? geo::bearing(unit, meet) : away > 0.5 * MEET_NM ? geo::bearing(unit, meet) + 80.0 : unit.ordered_heading_deg, speed, std::min<double>(TANKER_HEIGHT_M, unit.max_elevation_m));
    return true;
}

// The way of a strike to its tanker, and the wait for the others there. False: it goes on.
bool ComputerCommander::meet_tanker(const TrackState& unit, AirTask& task) {
    const auto found = raids_.find(task.raid);
    if (found == raids_.end() || !found->second.tanker || found->second.fuelled) return false;
    Raid& raid = found->second;
    const auto tanker = std::find_if(own_.begin(), own_.end(), [&](const TrackState* t) { return t->id == raid.tanker; });
    if (tanker == own_.end() || (task.at_tanker_sec >= 0.0 && now_ - task.at_tanker_sec > waters_.air_war.tanker_wait_sec)) {
        if (task.fuelled) return false;
        return order_home(unit, "finds no tanker, goes home");
    }
    if (task.fuelled) { because(unit, doctrine::Stage::Mission, "waits at the tanker for the others"); if (!unit.follow_count) go(unit, bearing(unit, **tanker), std::max(unit.cruise_kts, unit.minimum_kts)); return true; }
    const geo::Place meet{raid.meet_lon, raid.meet_lat};
    if (task.at_tanker_sec < 0.0 && (distance(unit, **tanker) > AT_TANKER_NM || geo::distance(unit, meet) > AT_TANKER_NM)) {
        because(unit, doctrine::Stage::Mission, "flies to its tanker");
        go(unit, geo::distance(unit, meet) > MEET_NM ? geo::bearing(unit, meet) : bearing(unit, **tanker), std::max(unit.cruise_kts, unit.minimum_kts), std::min<double>(TANKER_HEIGHT_M, unit.max_elevation_m));
        return true;
    }
    if (task.at_tanker_sec < 0.0) task.at_tanker_sec = now_;
    if (unit.fuel_pct >= FULL_PCT) { task.fuelled = true; return true; }
    CommandPacket order = blank(&unit);
    order.air_order = AirOrder::Refuel;
    order.base_id = static_cast<uint32_t>(raid.tanker);
    orders_.push_back(order);
    because(unit, doctrine::Stage::Mission, "takes fuel on the way");
    return true;
}

// On patrol, when fuel runs low and a tanker is up near by; a helicopter from a ship (GR-055). Otherwise it goes home for it.
bool ComputerCommander::take_fuel_near(const TrackState& unit) {
    if (unit.fuel_state != static_cast<uint8_t>(game_flight::Fuel::Joker) || !unit.can_refuel) return false;
    const auto& rules = waters_.air_war;
    const TrackState* from = nullptr;
    for (const TrackState* t : own_) {
        const bool tanker = t->gives_fuel & unit.can_refuel, ship = (unit.can_refuel & game_flight::FROM_SHIP) && !t->is_aircraft && !t->is_submarine && !t->power_out && !t->unmanned_control;
        if (t == &unit || (!tanker && !ship) || (tanker && (t->fuel_to_give_kg <= 0.0f || (!unit.patrol.guide && !air_tasks_.contains(unit.id))))) continue;
        const double away = distance(unit, *t);
        if (away > (tanker ? rules.patrol_tanker_nm : rules.ship_fuel_nm) || (unit.home_nm >= 0.0f && away > 0.7 * unit.home_nm)) continue;
        if (!from || away < distance(unit, *from)) from = t;
    }
    if (!from) return false;
    CommandPacket order = blank(&unit);
    order.air_order = AirOrder::Refuel;
    order.base_id = static_cast<uint32_t>(from->id);
    orders_.push_back(order);
    because(unit, doctrine::Stage::Mission, "takes fuel from", from);
    return true;
}

// ---- Escorts and patrols ----

// Towards a hostile aircraft near `around`, one fighter for each first. Its missiles go by the rules of engagement, and at close range the pilot decides (GR-094).
bool ComputerCommander::go_after(const TrackState& unit, const TrackState& around, double within_nm) {
    double reach = 0.0;
    for (size_t i = 0; i < unit.weapon_count; ++i) if (unit.weapons[i].ammo > 0) reach = std::max<double>(reach, unit.weapons[i].air_run_nm);
    if (reach <= 0.0 || static_cast<WeaponControlStatus>(unit.doctrine[DoctrineField::WeaponsAir]) == WeaponControlStatus::Hold) return false;
    const auto taken = [&](const TrackState& c) { return std::count_if(after_.begin(), after_.end(), [&](const auto& a) { return a.second == c.id; }); };
    const auto near = [&](const TrackState& c) { return ((hostile_aircraft(c) && doctrine::current(c)) || suspect_aircraft(c)) && distance(around, c) <= within_nm; };
    const TrackState* foe = nearest(unit, [&](const TrackState& c) { return near(c) && taken(c) == 0; });
    if (!foe) foe = nearest(unit, [&](const TrackState& c) { return near(c) && taken(c) == 1; });
    if (!foe) return false;
    // He stays with the one he has, unless another is much closer.
    if (const auto before = after_before_.find(unit.id); before != after_before_.end() && before->second != foe->id)
        if (const TrackState* same = nearest(unit, [&](const TrackState& c) { return c.id == before->second && near(c) && taken(c) < 2; }); same && distance(unit, *foe) > KEEPS_FOE * distance(unit, *same)) foe = same;
    after_[unit.id] = foe->id;
    because(unit, doctrine::Stage::Fight, "turns to", foe);
    const double speed = std::max(unit.cruise_kts, unit.military_kts);
    go(unit, course_to_range(unit, *foe, closes_to_nm(unit, *foe, reach), speed), speed);
    return true;
}

// In front of the strike and above it. Not over a base that shoots: there it waits for the others to come back.
bool ComputerCommander::fly_escort(const TrackState& unit, AirTask& task) {
    const auto& rules = waters_.air_war;
    const auto raid = raids_.find(task.raid);
    const bool armed_still = std::any_of(unit.weapons, unit.weapons + unit.weapon_count, [](const WeaponState& w) { return w.ammo > 0 && w.air_run_nm > 0.0f; });
    if (raid == raids_.end()) return order_home(unit, "the strike is on its way home, goes with it");
    if (!armed_still) return order_home(unit, "has no missiles left, goes home");
    const TrackState* charge = charge_of(unit, raid->second);
    if (!charge) { because(unit, doctrine::Stage::Mission, "waits for the strike"); return true; }
    if (go_after(unit, *charge, rules.escort_turns_nm)) return true;
    if (!raid->second.under_way) { because(unit, doctrine::Stage::Mission, "waits for the strike"); return true; }
    if (meet_tanker(unit, task)) return true;
    if (!air_tasks_.contains(unit.id)) return true; // On its way home for want of fuel.
    because(unit, doctrine::Stage::Mission, "escorts the strike");
    const double cruise = std::max(unit.cruise_kts, unit.minimum_kts), height = std::min<double>(charge->elevation_m + rules.escort_higher_m, unit.max_elevation_m);
    const auto base = std::find_if(bases_.begin(), bases_.end(), [&](const TrackState* b) { return b->id == raid->second.base; });
    if (base != bases_.end() && distance(unit, **base) <= rules.escort_off_base_nm * 1.1) {
        go(unit, course_to_range(unit, **base, rules.escort_off_base_nm, cruise), cruise, height);
        return true;
    }
    const double side = unit.id % 2 ? 20.0 : -20.0;
    const auto place = geo::ahead(*charge, charge->heading_deg + side, rules.escort_ahead_nm);
    const double behind = geo::distance(unit, place);
    if (behind <= STATION_KEPT_NM) go(unit, charge->heading_deg, std::max(charge->speed_kts, unit.minimum_kts), height);
    else if (distance(unit, *charge) < rules.escort_ahead_nm && std::abs(turn(charge->heading_deg, geo::bearing(unit, place))) > 120.0) go(unit, charge->heading_deg, std::max(0.85 * charge->speed_kts, static_cast<double>(unit.minimum_kts)), height); // Too far in front: slower.
    else go(unit, geo::bearing(unit, place), std::clamp<double>(charge->speed_kts + 10.0 * behind, cruise, std::max(unit.cruise_kts, unit.military_kts)), height);
    return true;
}

// GR-092 has the turns. The computer only says where, and whom to turn to.
void ComputerCommander::keep_patrol(const SnapshotPacket& picture, const TrackState& host) {
    const auto& rules = waters_.air_war;
    const bool carrier = is_carrier(host);
    if ((!carrier && !host.is_base) || static_cast<WeaponControlStatus>(host.doctrine[DoctrineField::WeaponsAir]) == WeaponControlStatus::Hold) return;
    const TrackState* foe = nearest(host, [&](const TrackState& c) { 
        return distance(host, c) <= rules.threat_nm && ((hostile_aircraft(c) && doctrine::current(c)) || (suspect_aircraft(c) && distance(host, c) <= rules.scramble_nm)); });
    if (foe) threatened_sec_[host.id] = now_;
    std::vector<const AircraftAboard*> fighters;
    size_t takes_part = static_cast<size_t>(std::count_if(own_.begin(), own_.end(), [&](const TrackState* t) { return t->patrol.guide == host.id; })) +
        static_cast<size_t>(std::count_if(homeward_.begin(), homeward_.end(), [&](const TrackState* t) { return t->patrol.guide == host.id; }));
    for (const auto& a : picture.aircraft) {
        if (a.patrol.guide == host.id) ++takes_part;
        if (a.host_id == host.id && is_fighter(a)) fighters.push_back(&a);
    }
    const auto threat = threatened_sec_.find(host.id);
    const bool wanted = carrier ? foe || !bases_.empty() || nearest(host, [&](const TrackState& c) { return hostile_vessel(c); })
                                : threat != threatened_sec_.end() && now_ - threat->second <= rules.threat_sec;
    if (takes_part) {
        if (wanted) return;
        const auto end = [&](uint64_t id) { CommandPacket order = blank(nullptr); order.controlled_id = static_cast<uint32_t>(id); order.air_order = AirOrder::Patrol; orders_.push_back(order); };
        for (const auto* list : {&own_, &homeward_}) for (const TrackState* t : *list) if (t->patrol.guide == host.id) end(t->id);
        for (const auto& a : picture.aircraft) if (a.patrol.guide == host.id) end(a.id);
        reasons_.push_back(std::string("DECISION: ") + host.label + " " + doctrine::name(doctrine::Stage::Mission) + ": ends its air patrol");
        return;
    }
    if (!wanted || fighters.size() < 2 || now_ < no_patrol_until_[host.id]) return;
    no_patrol_until_[host.id] = now_ + NO_PATROL_SEC;
    // Towards the danger: an aircraft, else a ship, else the nearest base.
    const TrackState* danger = foe ? foe : nearest(host, [&](const TrackState& c) { return hostile_vessel(c); });
    if (!danger) for (const TrackState* b : bases_) if (!danger || distance(host, *b) < distance(host, *danger)) danger = b;
    std::sort(fighters.begin(), fighters.end(), [](const AircraftAboard* a, const AircraftAboard* b) { return std::pair(a->minutes_to_launch(), a->id) < std::pair(b->minutes_to_launch(), b->id); });
    CommandPacket order = blank(nullptr);
    order.air_order = AirOrder::Patrol;
    order.follow_count = 1; order.follow[0] = host.id;
    order.follow_nm = static_cast<float>(rules.patrol_nm);
    order.station = Station::True;
    order.station_deg = static_cast<float>(danger ? std::floor(bearing(host, *danger)) : 0.0);
    order.patrol_count = fighters.size() >= static_cast<size_t>(rules.fighters_for_two_up) ? 2 : 1;
    for (size_t i = 0; i < (fighters.size() + 1) / 2; ++i) if (!air_tasks_.contains(fighters[i]->id)) {
        order.controlled_id = fighters[i]->id;
        orders_.push_back(order);
    }
    reasons_.push_back(std::string("DECISION: ") + host.label + " " + doctrine::name(doctrine::Stage::Mission) + ": keeps an air patrol up");
}

bool ComputerCommander::fly_patrol(const TrackState& unit, Unit& memory) {
    if (!unit.patrol.guide) return false;
    const auto guide = std::find_if(hosts_.begin(), hosts_.end(), [&](const TrackState* h) { return h->id == unit.patrol.guide; });
    if (guide != hosts_.end() && go_after(unit, **guide, waters_.air_war.patrol_turns_nm)) return true;
    because(unit, doctrine::Stage::Mission, "is on patrol");
    keep_company(unit, memory);
    return true;
}
