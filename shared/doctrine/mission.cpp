// Where to be when nothing is more pressing, and what each kind of unit does in turn.
// Part of class ComputerCommander (commander.hpp).
#include "../geo.hpp"
#include "commander.hpp"
#include "../game_flight.hpp"
#include "../game_vertical_motion.hpp"

// Near enough to where this side has been sent. A ship on its way somewhere
// looks for nobody, but its aircraft look ahead.
bool ComputerCommander::concerns(const TrackState& c) const {
    if (travelling_) return scouting_;
    // Without an area of its own it leaves another fight, out of its reach, to others.
    if (!game_strategy::bounded(task_)) return !commanded_ || distance(*commanded_, c) <= std::max<double>(game_doctrine::SAME_FIGHT_NM, commanded_->weapon_range_nm);
    return game_strategy::concerns(task_, c.lon, c.lat);
}

bool ComputerCommander::chased_too_far(const TrackState& unit) const {
    return !travelling_ && game_strategy::bounded(task_) &&
        game_strategy::outside_nm(task_, unit.lon, unit.lat) > task_.pursuit_nm + 1.0;
}

void ComputerCommander::steer(const TrackState& unit, Unit& memory) {
    memory.arrived = memory.arrived || game_strategy::outside_nm(task_, unit.lon, unit.lat) <= 0.0;
    travelling_ = style().travel_first && !memory.arrived;
    scouting_ = travelling_ && unit.is_aircraft;
    may_look_ = style().look_on_hold || allowed(unit) != WeaponControlStatus::Hold;
    if (unit.is_aircraft) return fly(unit, memory);
    if (unit.is_submarine) return stalk(unit, memory);
    sail(unit, memory);
}

// Course that brings the unit to a distance from a contact and keeps it there.
double ComputerCommander::course_to_range(const TrackState& unit, const TrackState& c, double wanted_nm, double speed) const {
    const double range = distance(unit, c), toward = bearing(unit, c);
    if (range < wanted_nm * 0.7) return wrap(toward + 180.0);
    // Back and forth across the line of sight. Units take different sides.
    if (range <= wanted_nm * 1.1)
        return wrap(toward + ((static_cast<uint64_t>(now_ / LEG_SEC) + unit.id) % 2 ? 90.0 : -90.0));
    if (!c.motion_known || c.speed_kts < 1.0f || speed <= 0.0) return toward;
    // Aim ahead of it.
    const double hours = std::min(range / speed, 1.0);
    return geo::bearing(unit, geo::ahead(c, c.heading_deg, c.speed_kts * hours));
}

// The next point of this ship's part of the area or line. Ships and submarines
// of a mission share it out separately.
void ComputerCommander::hold_station(const TrackState& unit, Unit& memory, double speed, std::optional<double> elevation) {
    size_t index = 0, count = 0;
    for (const TrackState* other : own_) {
        if (other->is_aircraft || other->is_submarine != unit.is_submarine || other->mission != unit.mission) continue;
        if (other->id < unit.id) ++index;
        ++count;
    }
    const auto& orders = task_;
    auto at = game_strategy::station(orders, index, count, memory.leg);
    const double reach = orders.style.travel_first && memory.leg == 0 ? std::max(STATION_NM, 0.5 * orders.radius_nm) : STATION_NM;
    if (geo::distance(unit, at) <= reach) at = game_strategy::station(orders, index, count, ++memory.leg);
    go(unit, bearing(unit.lon, unit.lat, at.x, at.y), speed, elevation);
}

// Takes up what is left of a route that a fight has interrupted.
bool ComputerCommander::back_on_route(const TrackState& unit, const Unit& memory) {
    if (unit.route_count > 0 || memory.resume_route.count == 0) return false;
    routes_.push_back(memory.resume_route);
    return true;
}

// A ship lying still with a route, in port for example, has to be told to sail.
// One that waits at a waypoint sails by itself.
void ComputerCommander::start_route(const TrackState& unit, double speed) {
    if (unit.route_count == 0 || unit.route_hold_min > 0.0f || unit.ordered_speed_kts != 0.0f || unit.bridge_out || asked_for(unit, speed)) return;
    CommandPacket order = blank(&unit);
    order.target_speed_kts = static_cast<float>(speed);
    ordered_speed_[unit.id] = speed;
    orders_.push_back(order);
}

// GR-045: a unit told to follow others does so whenever doctrine has nothing
// more pressing for it, and goes back to them afterwards.
bool ComputerCommander::keep_company(const TrackState& unit, Unit& memory) {
    if (unit.follow_count > 0) return true;
    const auto there = [&](uint64_t id) { return [id](const TrackState* t) { return t->id == id && t->solution != ContactSolution::BearingOnly; }; };
    // GR-089: its guide is gone. The formation may have another one, which the server knows. It is asked once.
    if (memory.station != Station::AnySide && memory.resume_follow.size() == 1 && std::none_of(own_.begin(), own_.end(), there(memory.resume_follow[0])) &&
        std::none_of(contacts_.begin(), contacts_.end(), there(memory.resume_follow[0]))) {
        orders_.push_back(follow_order(unit, memory));
        memory.resume_follow.clear();
        return true;
    }
    std::erase_if(memory.resume_follow, [&](uint64_t id) {
        return std::none_of(own_.begin(), own_.end(), there(id)) && std::none_of(contacts_.begin(), contacts_.end(), there(id)); });
    if (memory.resume_follow.empty()) return false;
    orders_.push_back(follow_order(unit, memory));
    return true;
}

CommandPacket ComputerCommander::follow_order(const TrackState& unit, const Unit& memory) {
    CommandPacket order = blank(&unit);
    order.set_follow = 1; order.follow_nm = memory.follow_nm;
    order.station = memory.station; order.station_deg = memory.station_deg;
    for (const uint64_t id : memory.resume_follow) order.follow[order.follow_count++] = id;
    return order;
}

void ComputerCommander::patrol(const TrackState& unit, Unit& memory, double speed) {
    if (walk_lane(unit, memory, speed)) return; // GR-097.
    because(unit, doctrine::Stage::Mission, memory.hiding ? "hides in a shipping lane" : "carries out its orders");
    if (keep_company(unit, memory)) return;
    if (game_strategy::bounded(task_)) return hold_station(unit, memory, speed);
    if (unit.route_count > 0) return start_route(unit, speed); // It has been told where to go.
    if (back_on_route(unit, memory)) return go(unit, unit.ordered_heading_deg, speed);
    const double away = geo::distance(geo::Place{memory.home_x, memory.home_y}, unit);
    if (away > PATROL_LIMIT_NM) return go(unit, bearing(unit.lon, unit.lat, memory.home_x, memory.home_y), speed);
    // Keeps going back towards the start until it is well inside the area.
    const double back = bearing(unit.lon, unit.lat, memory.home_x, memory.home_y);
    if (away > PATROL_LIMIT_NM / 3.0 && std::abs(turn(unit.heading_deg, back)) < 30.0) return go(unit, back, speed);
    go(unit, away > PATROL_LIMIT_NM / 3.0 || !memory.home_speed ? unit.ordered_heading_deg : memory.home_course, speed);
}

void ComputerCommander::sail(const TrackState& unit, Unit& memory) {
    const double cruise = cruise_speed(memory);
    if (chased_too_far(unit)) { because(unit, doctrine::Stage::Mission, "chased far enough, goes back"); return hold_station(unit, memory, 20.0); }
    if (hunt_submarine(unit, memory)) return;
    const TrackState* enemy = nearest(unit, [&](const TrackState& c) {
        return quarry(c) && c.platform_domain != PlatformDomain::Subsurface; });
    if (enemy) {
        // Fight from missile range. Without missiles, or on Hold, keep away:
        // guns are for an enemy that has stopped.
        const bool shadow = style().enemy == EnemyAction::Shadow;
        const bool attack = !shadow && allowed(unit) != WeaponControlStatus::Hold;
        const bool stopped = enemy->motion_known && enemy->speed_kts < 3.0f;
        const double wanted = style().keep_nm > 0.0f ? style().keep_nm : shadow ? SHADOW_NM : attack && unit.weapon_range_nm > 0.0f ? std::min<double>(unit.weapon_range_nm * share(unit, 0.7), SHIP_STANDOFF_NM)
            : attack && stopped ? unit.gun_range_nm * 0.7 : SHIP_STANDOFF_NM;
        if (attack && style().keep_nm <= 0.0f && unit.weapon_range_nm <= 0.0f && fight(unit, *enemy)) return;
        if (attack && style().keep_nm <= 0.0f && unit.weapon_range_nm > 0.0f && !stopped && stay_with_group(unit, *enemy)) return;
        const double speed = 25.0;
        if (!attack && !shadow && distance(unit, *enemy) > SHIP_STANDOFF_NM * 1.1) return patrol(unit, memory, cruise);
        because(unit, doctrine::Stage::Fight, shadow ? "shadows" : attack && (unit.weapon_range_nm > 0.0f || stopped) ? "attacks" : "keeps its distance from", enemy);
        return go(unit, unmask(unit, memory, *enemy, course_to_range(unit, *enemy, wanted, speed)), speed);
    }
    if (memory.hiding) return patrol(unit, memory, cruise); // GR-097: a merchant looks at nobody.
    if (is_carrier(unit)) return patrol(unit, memory, cruise); // GR-106: it sends somebody.
    if (!escorts_carrier(memory) && pursue_attacker(unit, memory)) return;
    if (const TrackState* contact = sent_to(unit)) {
        because(unit, doctrine::Stage::Identify, "goes to find out who it is:", contact);
        return go(unit, course_to_look(unit, memory, *contact, style().inspect_nm, 20.0), 20.0);
    }
    if (escorts_carrier(memory)) return patrol(unit, memory, cruise); // One is sent. The others stay with her.
    if (const TrackState* contact = most_suspicious(unit, [&](const TrackState& c) {
            const Inquiry* inquiry = inquiry_into(c);
            return c.platform_domain != PlatformDomain::Subsurface && (!inquiry || inquiry->by_air); })) {
        // Let an aircraft look first. Go closer when it could not tell.
        const bool wait = (has_scout_ || inquiry_into(*contact)) && evidence(*contact).looked_sec < LOOK_SEC;
        const double speed = 18.0;
        because(unit, doctrine::Stage::Identify, wait ? "waits for an aircraft to look at" : "takes a look at", contact);
        return go(unit, wait ? course_to_range(unit, *contact, UNKNOWN_STANDOFF_NM, speed) : course_to_look(unit, memory, *contact, style().inspect_nm, speed), speed);
    }
    if (const auto line = still_looking(unit, memory)) { because(unit, doctrine::Stage::Identify, "follows a bearing"); return go(unit, *line, 18.0); }
    if (go_and_shell(unit, memory)) return;
    patrol(unit, memory, cruise);
}

void ComputerCommander::stalk(const TrackState& unit, Unit& memory) {
    // GR-110: an active sonobuoy has found it, or soon will. Away from it, deep, and no louder than before.
    if (unit.ping_warning && unit.doctrine[DoctrineField::Evade]) {
        because(unit, doctrine::Stage::Survive, "slips away from an active sonobuoy");
        return go(unit, wrap(unit.ping_bearing_deg + 180.0), std::min(memory.quiet_speed, QUIET_WITHDRAWAL_KTS), unit.min_elevation_m * 0.75);
    }
    // Quiet comes first: never faster than the propeller stays silent.
    if (unit.cavitating && unit.helm != HelmMode::Hard) memory.quiet_speed = std::max(4.0, std::min(memory.quiet_speed, unit.speed_kts - 1.5));
    // A torpedo that may still be on its wire keeps it slow (GR-087).
    const auto quiet = [&](double speed) { return std::min({speed, memory.quiet_speed, memory.waiting ? WIRE_KTS : speed}); };
    const double depth = memory.cruise_elevation;
    if (chased_too_far(unit)) { because(unit, doctrine::Stage::Mission, "chased far enough, goes back"); return hold_station(unit, memory, quiet(12.0), depth); }
    const TrackState* target = nearest(unit, [&](const TrackState& c) { return quarry(c); });
    const TrackState* unknown = target ? nullptr : most_suspicious(unit, [](const TrackState&) { return true; });
    if (unknown) {
        const double speed = quiet(distance(unit, *unknown) > 2.0 * style().inspect_nm ? 12.0 : 7.0);
        because(unit, doctrine::Stage::Identify, "takes a look at", unknown);
        return go(unit, course_to_look(unit, memory, *unknown, style().inspect_nm, speed), speed, depth);
    }
    if (target) {
        double reach = 0.0;
        for (size_t i = 0; i < unit.weapon_count; ++i)
            if (unit.weapons[i].weapon_type != 2 && unit.weapons[i].ammo > 0) reach = std::max<double>(reach, unit.weapons[i].reach_nm);
        const bool boat = target->platform_domain == PlatformDomain::Subsurface;
        const double wanted = style().keep_nm > 0.0f ? style().keep_nm : style().enemy == EnemyAction::Shadow || allowed(unit, boat) == WeaponControlStatus::Hold ? SHADOW_NM
            : std::min(std::clamp(reach * 0.35, 3.0, SUBMARINE_STANDOFF_NM), reach * share(unit, 1.0, boat));
        // GR-017: with the target in reach of its missiles the boat is slow enough to fire them.
        bool missiles = false;
        for (size_t i = 0; i < unit.weapon_count; ++i)
            missiles = missiles || (unit.weapons[i].weapon_type == 1 && unit.weapons[i].ammo > 0 && unit.weapons[i].range_nm >= distance(unit, *target));
        const double speed = quiet(distance(unit, *target) <= 2.0 * wanted ? 7.0 : missiles && !boat ? game_vertical_motion::MAX_MISSILE_LAUNCH_KTS - 0.5 : 12.0);
        because(unit, doctrine::Stage::Fight, style().enemy == EnemyAction::Shadow || allowed(unit, boat) == WeaponControlStatus::Hold ? "shadows" : "stalks", target);
        return go(unit, unmask(unit, memory, *target, course_to_range(unit, *target, wanted, speed)), speed, depth);
    }
    if (cross_bearing(unit, quiet(8.0), depth)) return;
    because(unit, doctrine::Stage::Mission, "carries out its orders");
    if (keep_company(unit, memory)) return;
    const double speed = quiet(style().submarine_kts > 0.0f ? style().submarine_kts : std::clamp(memory.home_speed, 5.0, 10.0));
    if (game_strategy::bounded(task_)) return hold_station(unit, memory, speed, depth);
    patrol(unit, memory, speed);
}

// GR-110: a pilot drops sonobuoys on his way, without turning for it. While he searches they lie far apart, and some are kept
// for a contact. Over a submarine they lie close, and one that pings gives the position for an attack.
void ComputerCommander::lay_buoys(const TrackState& unit) {
    const auto& habits = waters_.buoys;
    if (!unit.has_buoys || unit.returning_to || unit.ordered_elevation_m > waters_.highest_drop_m || style().enemy == EnemyAction::Ignore) return;
    const auto nearest_one = [&](BuoyKind kind) {
        double nm = std::numeric_limits<double>::infinity();
        for (const auto& b : buoys_) if (b.kind == kind) nm = std::min(nm, geo::distance(unit, b));
        return nm;
    };
    const auto drop = [&](BuoyKind kind) { CommandPacket order = blank(&unit); order.drop_buoy = kind; orders_.push_back(order); };
    const TrackState* boat = nearest(unit, [&](const TrackState& c) {
        return c.platform_domain == PlatformDomain::Subsurface && c.affiliation != ContactAffiliation::Friendly && c.affiliation != ContactAffiliation::Neutral && doctrine::current(c); });
    if (boat && distance(unit, *boat) <= habits.contact_nm) {
        if (unit.buoys_active && allowed(unit, true) != WeaponControlStatus::Hold && distance(unit, *boat) <= habits.active_nm && nearest_one(BuoyKind::Active) > habits.contact_apart_nm)
            return drop(BuoyKind::Active);
        if (unit.buoys_passive && nearest_one(BuoyKind::Passive) > habits.contact_apart_nm) drop(BuoyKind::Passive);
        return;
    }
    const int full = most_buoys_.try_emplace(unit.id, unit.buoys_passive).first->second;
    if (unit.buoys_passive > full * habits.kept && nearest_one(BuoyKind::Passive) > habits.search_apart_nm) drop(BuoyKind::Passive);
}

void ComputerCommander::fly(const TrackState& unit, Unit& memory) {
    lay_buoys(unit);
    const double speed = std::max(memory.home_speed, 60.0);
    // A torpedo attack needs a low and slow pass over the submarine (GR-017).
    if (std::any_of(unit.weapons, unit.weapons + unit.weapon_count, [](const WeaponState& w) { return w.weapon_type == 4 && w.ammo > 0; }))
        if (const TrackState* boat = nearest(unit, [&](const TrackState& c) {
                return style().enemy == EnemyAction::Attack && allowed(unit, true) != WeaponControlStatus::Hold && c.platform_domain == PlatformDomain::Subsurface && fair_game(unit, c) && doctrine::current(c); });
            boat && distance(unit, *boat) < 40.0) {
            because(unit, doctrine::Stage::Fight, "attacks submarine", boat);
            const bool pass = distance(unit, *boat) < 5.0;
            const double slow = unit.military_kts > 0.0f ? std::max(game_flight::TORPEDO_DROP_SHARE * unit.military_kts, unit.minimum_kts * 1.05) : speed;
            return go(unit, bearing(unit, *boat), pass ? std::min(speed, slow) : speed, pass ? 60.0 : memory.cruise_elevation);
        }
    if (find_attacker(unit, memory)) return;
    // Look at whatever nobody has identified yet, one aircraft for each.
    if (const TrackState* contact = most_suspicious(unit, [&](const TrackState& c) {
            return c.platform_domain != PlatformDomain::Subsurface && evidence(c).looked_sec < LOOK_SEC &&
                std::find(investigated_.begin(), investigated_.end(), c.id) == investigated_.end(); })) {
        investigated_.push_back(contact->id);
        because(unit, doctrine::Stage::Identify, "takes a look at", contact);
        return go(unit, course_to_look(unit, memory, *contact, 2.0, speed), speed,
            distance(unit, *contact) < LOOK_NM ? std::max(memory.cruise_elevation, LOOK_ALTITUDE_M) : memory.cruise_elevation);
    }
    if (const auto line = still_looking(unit, memory)) { because(unit, doctrine::Stage::Identify, "follows a bearing"); return go(unit, *line, speed, memory.cruise_elevation); }
    if (const TrackState* enemy = nearest(unit, [&](const TrackState& c) {
            return quarry(c) && c.platform_domain != PlatformDomain::Subsurface; })) {
        because(unit, doctrine::Stage::Fight, "keeps an eye on", enemy);
        return go(unit, course_to_range(unit, *enemy, SCOUT_STANDOFF_NM, speed), speed, memory.cruise_elevation);
    }
    because(unit, doctrine::Stage::Mission, "carries out its orders");
    if (keep_company(unit, memory)) return;
    // Search around the ships it works with, or over the area when it is there alone.
    double x = memory.home_x, y = memory.home_y, radius = SEARCH_RADIUS_NM;
    const auto ship = std::find_if(own_.begin(), own_.end(), [&](const TrackState* t) { return !t->is_aircraft && !t->is_submarine && t->mission == unit.mission; });
    if (ship != own_.end()) { x = (*ship)->lon; y = (*ship)->lat; }
    else if (game_strategy::bounded(task_)) {
        const auto middle = game_strategy::middle(task_);
        x = middle.x; y = middle.y; radius = std::clamp<double>(task_.radius_nm * 0.7, 3.5, SEARCH_RADIUS_NM);
    }
    const auto to = geo::ahead(geo::Place{x, y}, memory.search_bearing, radius);
    if (geo::distance(unit, to) < 3.0) memory.search_bearing = wrap(memory.search_bearing + 60.0);
    go(unit, geo::bearing(unit, to), speed, memory.cruise_elevation);
}
