// Orders. What players and the computer order: helm, routes, following, missions, doctrine and EMCON.
// Part of class Simulation (sim_core.hpp).
#include "../geo.hpp"
#include "sim_core.hpp"
#include "player_name.hpp"
#include <cstring>
#include <string_view>

void Simulation::reject_out_of_action(const Entity& ship, const WeaponInventoryItem& weapon) {
    log_event("LAUNCH REJECTED: [%s] %s %s %s", side_str(ship.side), ship.name, weapon.name.c_str(),
        ship.crash_diving ? "cannot fire during a crash dive" : ship.vehicle_waits() ? "can only be fired under direct control" : "is out of action");
}

void Simulation::order_follow(Entity& e, const CommandPacket& cmd) {
    const auto refuse = [&](const char* why) { tell_damage(e, "HELM", std::string("cannot follow: ") + why); };
    if (cmd.follow_count == 0) {
        if (!cmd.by_computer) e.patrol.reset();
        if (!e.following.empty()) { e.following.clear(); tell_damage(e, "HELM", "stops following, holding course"); }
        return;
    }
    if (e.land_base) return refuse("a base stays where it is");
    if (e.damage.bridge_out) return refuse("the bridge is out of action");
    std::vector<uint32_t> wanted; std::string names;
    for (size_t i = 0; i < cmd.follow_count; ++i) {
        const Entity* own = cmd.follow[i] <= std::numeric_limits<uint32_t>::max() ? find_by_id(static_cast<uint32_t>(cmd.follow[i])) : nullptr;
        // GR-089: back to a formation that has another guide by now.
        if (cmd.by_computer && cmd.station != Station::AnySide && own && own->side == e.side && (!own->alive || own->damage.abandoned())) {
            const auto left = std::exchange(e.left_station, std::nullopt);
            const Entity* guide = left && left->guide != own->id ? find_by_id(left->guide) : nullptr;
            if (!guide || !guide->alive || guide->id == e.id || follows(*guide, e.id)) return;
            e.following = {guide->id}; e.follow_nm = left->nm; e.station_deg = left->deg; e.station = left->station;
            e.route.clear(); e.ramming_id = 0;
            tell_damage(e, "HELM", std::string("takes station on ") + guide->name + ", the new guide");
            return;
        }
        uint32_t id = 0; std::string name;
        if (own && own->side == e.side) {
            if (own->id == e.id || !own->alive || own->is_missile) return refuse("no such unit");
            if (follows(*own, e.id)) return refuse((std::string(own->name) + " follows it").c_str());
            id = own->id; name = own->name;
        } else {
            const SideContact* contact = contact_for_handle(e.side, cmd.follow[i]);
            if (!contact) return refuse("no such contact");
            if (!is_positional(contact->kind)) return refuse("the contact has no position");
            const Entity* target = find_by_id(contact->target_id);
            id = contact->target_id;
            name = contact->platform_identified && target ? target->name : contact_designators.format(contact->contact_type, contact->track_number);
        }
        if (std::find(wanted.begin(), wanted.end(), id) != wanted.end()) continue;
        wanted.push_back(id);
        names += (names.empty() ? "" : ", ") + name;
    }
    e.following = std::move(wanted);
    e.left_station.reset();
    e.follow_nm = std::clamp<double>(cmd.follow_nm, game_follow::MIN_NM, game_follow::MAX_NM);
    e.station = cmd.station;
    e.station_deg = cmd.station_deg;
    e.route.clear(); e.ramming_id = 0;
    stop_returning(e);
    if (e.unmanned.waiting) { e.unmanned.waiting.reset(); e.unmanned.direct_at_sec = -1.0; }
    // GR-092: another place around one own unit is a new place for the whole patrol; anything else ends its turns.
    if (e.patrol && !cmd.by_computer) {
        const auto before = *e.patrol;
        const Entity* guide = e.station != Station::AnySide && e.following.size() == 1 ? find_by_id(e.following.front()) : nullptr;
        if (!guide || guide->side != e.side || guide->flight.fitted()) e.patrol.reset();
        else {
            const Entity::AirPatrol after{guide->id, e.follow_nm, e.station_deg, e.station, before.count};
            for (Entity& other : entities) {
                if (other.side != e.side || !other.patrol || !other.patrol->same_place(before)) continue;
                const bool there = other.following.size() == 1 && other.following.front() == before.guide;
                other.patrol = after;
                if (there) take_patrol_station(other);
            }
            for (Stowed& s : aboard) if (s.unit.side == e.side && s.unit.patrol && s.unit.patrol->same_place(before)) s.unit.patrol = after;
        }
    }
    char place[64];
    if (e.station == Station::AnySide) std::snprintf(place, sizeof(place), " at %.3g nm", e.follow_nm);
    else std::snprintf(place, sizeof(place), " at %.3g nm, %03.0f degrees %s", e.follow_nm, e.station_deg, e.station == Station::Relative ? "from its bow" : "true");
    tell_damage(e, "HELM", (e.station == Station::AnySide ? "follows " : "takes station on ") + names + place);
}

void Simulation::set_computer_command(Entity& e, bool on) {
    if (e.computer_commanded == on) return;
    e.computer_commanded = on;
    if (on) e.press_on = false;
    e.fire_held = false;
    if (!unattended.contains(e.side)) tell_damage(e, "HELM", on ? "now under the computer's command" : "back under your command");
}

void Simulation::order_ram(Entity& ship, uint64_t handle) {
    const SideContact* contact = contact_for_handle(ship.side, handle);
    const Entity* target = resolve_contact_target(ship.side, handle);
    const char* why = !target ? "no such contact" : !ship.handles_as_ship() ? "this unit cannot ram" :
        ship.damage.bridge_out ? "the bridge is out of action" : ship.joined_id ? "it is stuck in another vessel" :
        ship.aground_until_sec >= 0.0 ? "it is aground" :
        ship.readiness != game_underway::Readiness::Ready ? "its engines are not ready" :
        !is_positional(contact->kind) ? "the contact has no position" :
        target->vertical.domain == OperatingDomain::Air ? "the contact is an aircraft" :
        target->land_base ? "the contact is on land" : nullptr;
    if (why) { tell_damage(ship, "HELM", std::string("cannot ram: ") + why); return; }
    ship.ramming_id = target->id;
    ship.route.clear(); ship.following.clear();
    tell_damage(ship, "HELM", "steering to ram");
}

// GR-034: true when the route was accepted.
bool Simulation::order_route(Side side, const RoutePacket& order, bool by_computer) {
    Entity* unit = order.protocol_version == NETWORK_PROTOCOL_VERSION && order.count <= MAX_ROUTE_POINTS &&
        order.append <= 1 && order.loop <= 1 && order.edit <= 1 ? find_by_id(order.controlled_id) : nullptr;
    if (!unit || !unit->alive || unit->is_missile || unit->land_base || unit->side != side) return false;
    if (by_computer && (unit->flight.returning_to || unit->flight.refuel_from)) return false; // GR-049: it is going home for fuel.
    for (size_t i = 0; i < order.count; ++i)
        if (!geo::valid({order.lon[i], order.lat[i]}) || !game_route::valid(order.orders[i])) return false;
    if (unit->damage.bridge_out) {
        log_event("HELM REJECTED: [%s] %s bridge is out of action", side_str(side), unit->name);
        return false;
    }
    if (unit->unmanned.fitted && !unit->unmanned.link) {
        tell_damage(*unit, "HELM", "no control link, route not received");
        return false;
    }
    if (!by_computer) civil_flights.erase(unit->id); // From now on a player leads it: it neither turns away nor leaves the map by itself.
    if (unit->unmanned.waiting) { unit->unmanned.waiting.reset(); unit->unmanned.direct_at_sec = -1.0; }
    if (unit->route.size() * order.append + order.count > MAX_ROUTE_POINTS) {
        log_event("HELM REJECTED: [%s] %s route is full", side_str(side), unit->name);
        return false;
    }
    if (order.loop && !order.append && !game_route::can_repeat(order)) {
        log_event("HELM REJECTED: [%s] %s route is too small to repeat", side_str(side), unit->name);
        return false;
    }
    std::vector<Entity::RoutePoint> next;
    if (order.append) next = unit->route;
    for (size_t i = 0; i < order.count; ++i) next.push_back({order.lon[i], order.lat[i], order.orders[i]});
    const bool loop = order.append && !unit->route.empty() ? unit->route_loop : order.loop && !order.append;
    if (order.edit && !order.append)
        for (uint8_t passed = static_cast<uint8_t>(unit->route_passed - order.based_on); passed && !next.empty(); --passed) {
            if (loop) next.push_back(next.front());
            next.erase(next.begin());
        }
    // A stay goes on unless its point was changed.
    const bool same = !next.empty() && !unit->route.empty() && next.front().lon == unit->route.front().lon &&
        next.front().lat == unit->route.front().lat && game_route::same(next.front().orders, unit->route.front().orders);
    if (!same) end_hold(*unit, !next.empty() && !unit->route.empty());
    unit->route = std::move(next);
    unit->route_loop = loop;
    unit->ramming_id = 0; unit->following.clear();
    if (!by_computer) unit->patrol.reset(); // GR-092.
    if (order.count) stop_returning(*unit);
    if (!by_computer) set_computer_command(*unit, false);
    if (unit->handles_as_ship() && !unattended.contains(side)) {
        double x = unit->lon, y = unit->lat;
        auto legs = unit->route;
        if (loop && !legs.empty()) legs.push_back(legs.front());
        for (const auto& point : legs) {
            if (shore_between({x, y}, geo::place(point))) { tell_damage(*unit, "HELM", "the route crosses land"); break; }
            x = point.lon; y = point.lat;
        }
    }
    return true;
}

Mission* Simulation::find_mission(Side side, uint8_t id) {
    for (auto& mission : missions[side]) if (mission.id == id) return &mission;
    return nullptr;
}

// GR-044: the orders a unit carries out.
Strategy& Simulation::orders_for(Side side, uint8_t mission) {
    Mission* own = find_mission(side, mission);
    return own ? own->orders : side_strategy[side];
}

// GR-038, GR-044: what the side, or one of its missions, is to do from now on;
// or an end to a mission; or who carries it out.
bool Simulation::order_strategy(Side side, const StrategyPacket& order) {
    if (order.protocol_version != NETWORK_PROTOCOL_VERSION) return false;
    auto& list = missions[side];
    if (order.order == MissionOrder::Assign) {
        Entity* unit = find_by_id(order.unit);
        Mission* mission = find_mission(side, order.mission);
        if (!unit || !unit->alive || unit->is_missile || unit->side != side || (order.mission && !mission)) return false;
        if (unit->mission == order.mission) return true;
        unit->mission = order.mission;
        side_weapon_event(side, std::string("MISSION: ") + unit->name + (mission ? std::string(" joins ") + mission->name : std::string(" has no mission")));
        follow_orders(side);
        return true;
    }
    if (order.order == MissionOrder::Delete) {
        Mission* mission = find_mission(side, order.mission);
        if (!mission) return false;
        side_weapon_event(side, std::string("MISSION: ") + mission->name + " is ended");
        for (auto& e : entities) if (e.side == side && e.mission == order.mission) e.mission = 0;
        std::erase_if(list, [&](const Mission& m) { return m.id == order.mission; });
        follow_orders(side);
        return true;
    }
    if (order.order != MissionOrder::Set || !game_strategy::problem(order.strategy).empty()) return false;
    Strategy orders = order.strategy;
    game_doctrine::tidy_rules(orders);
    if (order.mission == 0) {
        if (side_strategy[side] == orders) return true;
        side_strategy[side] = orders;
        log_event("DOCTRINE: [%s] %s", side_str(side), orders.style.name);
        follow_orders(side);
        return true;
    }
    if (std::memchr(order.name, '\0', sizeof(order.name)) == nullptr) return false;
    Mission* mission = find_mission(side, order.mission);
    if (order.mission == NEW_MISSION) {
        if (list.size() >= MAX_MISSIONS) return false;
        Mission fresh;
        for (fresh.id = 1; find_mission(side, fresh.id);) ++fresh.id;
        list.push_back(fresh);
        mission = &list.back();
    }
    if (!mission) return false;
    // Scenario files and players tell missions apart by name. Without one the game makes one up (GR-111).
    const std::string wanted = order.name[0] ? std::string(order.name) : mission_name(side);
    game_strategy::set_text(mission->name, wanted);
    for (int n = 2; std::any_of(list.begin(), list.end(), [&](const Mission& m) { return &m != mission && std::string(mission->name) == m.name; }); ++n)
        game_strategy::number_name(mission->name, wanted.c_str(), n);
    mission->orders = orders;
    side_weapon_event(side, std::string("MISSION: ") + mission->name + ": " + orders.style.name);
    follow_orders(side);
    return true;
}

// GR-044: brings every unit of a side up to date with its mission and its side.
void Simulation::follow_orders(Side side) {
    for (auto& e : entities) if (e.side == side && !e.is_missile) follow_orders(e);
}

void Simulation::follow_orders(Entity& e) {
    game_doctrine::inherit(e.doctrine, e.doctrine_own, orders_for(e.side, e.mission), side_doctrine[e.side]);
    // Only a change is acted on, so that a radar switched on under attack stays on.
    const auto radar = static_cast<EmconMode>(e.doctrine[DoctrineField::Radar]), sonar = static_cast<EmconMode>(e.doctrine[DoctrineField::Sonar]);
    if (radar != e.radar_followed) radar_sensor::order_emcon(e, radar, false);
    if (sonar != e.sonar_followed) sonar_sensor::order_emcon(e, sonar, false);
    e.radar_followed = radar; e.sonar_followed = sonar;
}

// An order to the whole unit also covers sensors that were set one by one; a
// change further up leaves those alone.

// GR-044: the unit's own from now on, above its mission and side, until told to
// follow them again.
void Simulation::order_emcon(Entity& e, DoctrineField field, EmconModeOrder order) {
    if (order == EmconModeOrder::Preserve) return;
    const uint32_t bit = doctrine_bit(field);
    if (order == EmconModeOrder::Follow) {
        e.doctrine_own &= ~bit;
        e.doctrine[field] = game_doctrine::inherited(field, orders_for(e.side, e.mission), side_doctrine[e.side]);
    } else {
        e.doctrine_own |= bit;
        e.doctrine[field] = static_cast<uint8_t>(static_cast<uint8_t>(order) - 1);
    }
    const auto mode = static_cast<EmconMode>(e.doctrine[field]);
    if (field == DoctrineField::Radar) { radar_sensor::order_emcon(e, mode, true); e.radar_followed = mode; }
    else { sonar_sensor::order_emcon(e, mode, true); e.sonar_followed = mode; }
}

void Simulation::order_flight_speed(Entity& e, double knots, bool tell) {
    const double most = speed_limit_kts(e), least = std::min(most, minimum_kts(e));
    const double ordered = std::clamp(knots, least, most);
    if (e.ordered_speed_kts == ordered) return;
    e.ordered_speed_kts = ordered;
    if (!tell) return;
    if (knots < least - 0.5) tell_damage(e, "HELM", "flies no slower than " + std::to_string(std::lround(least)) + " kt");
    else if (knots > most + 0.5) tell_damage(e, "HELM", "flies no faster than " + std::to_string(std::lround(most)) + " kt at this height");
}

void Simulation::order_refuel(Entity& e, const CommandPacket& cmd) {
    if (!e.flight.spec.refuel_from_ships && !e.flight.spec.takes_fuel) { tell_damage(e, "FLIGHT", "cannot take fuel in the air"); return; }
    if (e.unmanned.fitted && !e.unmanned.link) { tell_damage(e, "HELM", "no control link, order not received"); return; }
    const Entity* from = cmd.base_id ? find_by_id(cmd.base_id) : nullptr;
    if (cmd.base_id && (!from || !can_give_fuel(e, *from))) { tell_damage(e, "FLIGHT", "no fuel to be had there"); return; }
    if (!cmd.base_id) for (const auto& ship : entities)
        if (can_give_fuel(e, ship) && (!from || distance(e, ship) < distance(e, *from))) from = &ship;
    if (!from) { tell_damage(e, "FLIGHT", e.flight.spec.takes_fuel ? "no tanker in the air can give it fuel" : "no ship can give it fuel"); return; }
    if (e.flight.refuel_from == from->id) return;
    if (!cmd.by_computer) set_computer_command(e, false);
    e.route.clear(); e.following.clear();
    e.route_hold_until_sec = -1.0; e.route_resume_kts.reset();
    e.flight.returning_to = 0;
    e.flight.refuel_from = from->id; e.flight.refuel_since_sec = -1.0;
    tell_damage(e, "FLIGHT", std::string("goes to refuel from ") + from->name);
}

void Simulation::order_aircraft(Side side, const CommandPacket& cmd) {
    if (cmd.air_order == AirOrder::Return) {
        Entity* e = find_by_id(cmd.controlled_id);
        if (!e || !e->alive || e->side != side || !e->flight.fitted() || (cmd.by_computer && e->flight.returning_to)) return;
        if (e->unmanned.fitted && !e->unmanned.link) { tell_damage(*e, "HELM", "no control link, order not received"); return; }
        const Entity* wanted = cmd.base_id ? find_by_id(cmd.base_id) : nullptr;
        if (cmd.base_id && (!wanted || !can_land(*e, *wanted))) { tell_damage(*e, "FLIGHT", "cannot land there"); return; }
        const Entity* host = wanted ? wanted : choose_base(*e);
        if (!host) { tell_damage(*e, "FLIGHT", "no ship or base can take it"); return; }
        if (!cmd.by_computer) set_computer_command(*e, false);
        return_to(*e, *host, "returning to ");
        return;
    }
    if (cmd.air_order == AirOrder::Refuel) {
        Entity* e = find_by_id(cmd.controlled_id);
        if (e && e->alive && e->side == side && e->flight.fitted()) order_refuel(*e, cmd);
        return;
    }
    if (cmd.air_order == AirOrder::Patrol) { order_patrol(side, cmd); return; }
    Stowed* plane = find_aboard(cmd.controlled_id);
    if (!plane || plane->unit.side != side) return;
    auto& work = plane->work;
    if (cmd.air_order == AirOrder::StandDown) {
        plane->unit.patrol.reset(); // GR-092.
        if (!work.prepare) return;
        work.stand_down();
        work.stood_down_sec = sim_time;
        tell_damage(plane->unit, "FLIGHT", "stood down");
        return;
    }
    const bool launch = cmd.air_order == AirOrder::Launch;
    if (work.prepare && work.launch == launch && work.accept_risk == (cmd.accept_risk != 0)) return;
    work.launch = launch;
    work.watch = false;
    work.accept_risk = launch && cmd.accept_risk;
    work.refused = false;
    work.begin(sim_time, plane->unit.load, plane->unit.flight.spec);
    const double left = work.minutes_left(sim_time, plane->unit.load, plane->unit.flight.spec);
    if (work.status == game_air_operations::Status::Launching) tell_damage(plane->unit, "FLIGHT", "ordered to launch");
    else if (work.status != game_air_operations::Status::Ready)
        tell_damage(plane->unit, "FLIGHT", std::string(launch ? "launches" : "ready") + " in about " + std::to_string(std::max(1L, std::lround(left))) + " min");
}

// GR-098. The staff's own list: no unit has to hear of it, so no link is needed.
void Simulation::order_group(Side side, const CommandPacket& cmd) {
    const auto all = [&](const auto& what) {
        for (Entity& e : entities) if (e.alive && e.side == side) what(e);
        for (Stowed& s : aboard) if (s.unit.side == side) what(s.unit);
    };
    const auto own = [&](uint32_t id) -> Entity* {
        Entity* e = find_by_id(id);
        if (!e) if (Stowed* s = find_aboard(id)) e = &s->unit;
        return e && e->alive && e->side == side && !e->is_missile && !e->land_base ? e : nullptr;
    };
    const auto fresh = [&]() -> uint8_t {
        for (unsigned n = 1; n <= MAX_GROUPS; ++n) {
            bool used = false;
            all([&](const Entity& e) { used |= e.group == n; });
            if (!used) return static_cast<uint8_t>(n);
        }
        return 0;
    };
    Entity* e = own(cmd.controlled_id);
    if (!e) return;
    if (cmd.group_order == GroupOrder::Name) {
        if (!e->group) return;
        auto& called = group_names[{side, e->group}];
        const std::string wanted = player_name::clean(std::string_view(cmd.name, strnlen(cmd.name, sizeof(cmd.name))), "", sizeof(cmd.name) - 1);
        if (wanted.empty()) { ++called.tries; called.kind = -1; called.suggested = true; name_groups(side); }
        else { called.name = wanted; called.suggested = false; }
        return;
    }
    uint8_t begun = 0;
    if (cmd.group_order == GroupOrder::Split) {
        if (const uint8_t ends = e->group) all([&](Entity& other) { if (other.group == ends) other.group = 0; });
    } else if (cmd.group_order == GroupOrder::Leave) e->group = 0;
    else if (cmd.group_with == e->id) { e->group = 0; e->group = begun = fresh(); }
    else if (Entity* with = own(cmd.group_with)) {
        if (!with->group) with->group = fresh();
        e->group = with->group;
    }
    // One alone is no group, except the one that has just begun it.
    std::array<int, MAX_GROUPS + 1> count{};
    all([&](const Entity& other) { ++count[other.group]; });
    all([&](Entity& other) { if (count[other.group] == 1 && other.group != begun) other.group = 0; });
    name_groups(side);
}

// All units of a side, also those on deck and those that are yet to come.
std::vector<Entity*> Simulation::units_of(Side side) {
    std::vector<Entity*> units;
    for (Entity& e : entities) if (e.alive && e.side == side && !e.is_missile) units.push_back(&e);
    for (Stowed& s : aboard) if (s.unit.side == side) units.push_back(&s.unit);
    for (Departure& d : departures) if (d.unit.side == side) units.push_back(&d.unit);
    return units;
}

static std::string country_of(const Entity& e) { return e.nationality[0] ? std::string(e.nationality) : e.country; }

naming::Tradition Simulation::tradition_of(Side side) {
    std::vector<std::string> countries;
    for (const Entity* e : units_of(side)) countries.push_back(country_of(*e));
    return naming::tradition_of(group_words, countries, side, scenario_year.value_or(9999));
}

std::string Simulation::mission_name(Side side) {
    std::vector<std::string> used;
    for (const auto& m : missions[side]) used.emplace_back(m.name);
    return naming::suggest_mission(group_words, tradition_of(side), used, seed() ^ (static_cast<uint64_t>(side) << 40) ^ ++mission_tries[side] * 0x9E3779B97F4A7C15ull);
}

// GR-111: wanted, or by the rules when that is empty, with the first number that nobody else of the side has.
std::string Simulation::callsign_for(const Entity& e, const std::string& wanted) {
    const std::string country = country_of(e);
    const naming::Named unit{e.side, country, naming::tradition_of(group_words, {country}, e.side, scenario_year.value_or(9999)), e.unit_type, e.class_name};
    std::string pattern = wanted;
    if (pattern.empty()) { const auto* rule = naming::rule_for(callsign_rules.rules, unit); pattern = rule ? rule->callsign : callsign_rules.otherwise[static_cast<size_t>(unit.tradition)]; }
    std::vector<std::string> used, words;
    for (const Entity* other : units_of(e.side)) {
        if (other->id == e.id || other->tactical.empty()) continue;
        used.push_back(other->tactical);
        if (other->unit_type != e.unit_type || country_of(*other) != country) words.push_back(other->tactical.substr(0, other->tactical.find_first_of("- ")));
    }
    if (const size_t at = pattern.find("[word]"); at != std::string::npos) pattern.replace(at, 6, naming::callsign_word(group_words, unit, words, seed()));
    return naming::numbered(pattern, used);
}

void Simulation::give_callsigns() {
    for (const Side side : {Side::Blue, Side::Red})
        for (Entity* e : units_of(side)) if (e->tactical.empty() && !e->civilian) e->tactical = callsign_for(*e, {});
}

void Simulation::order_callsign(Side side, const CommandPacket& cmd) {
    const auto units = units_of(side);
    const auto found = std::find_if(units.begin(), units.end(), [&](const Entity* e) { return e->id == cmd.controlled_id; });
    if (found == units.end()) return;
    (*found)->tactical = callsign_for(**found, player_name::clean(std::string_view(cmd.name, strnlen(cmd.name, sizeof(cmd.name))), "", sizeof(cmd.name) - 1));
}

// slot: as WeaponState.weapon_id.
WeaponInventoryItem* Simulation::weapon_in_slot(Entity& unit, uint8_t slot) {
    uint8_t next = 3;
    for (auto& item : unit.weapon_inventory) {
        const uint8_t own = item.catalogue_id == unit.weapon_catalogue_id ? 0 : item.catalogue_id == unit.alt_weapon_catalogue_id ? 1
            : item.catalogue_id == unit.gun_catalogue_id ? 2 : next++;
        if (own == slot) return &item;
    }
    return nullptr;
}

// GR-114.
void Simulation::order_tube(Side side, const CommandPacket& cmd) {
    Entity* boat = find_by_id(cmd.controlled_id);
    if (!boat || !boat->alive || boat->side != side) return;
    const WeaponInventoryItem* weapon = weapon_in_slot(*boat, cmd.weapon_slot);
    if (!weapon) return;
    const std::string why = boat->torpedo_room.change(cmd.change_tube - 1u, weapon->catalogue_id, boat->tube_stock());
    const std::string text = weapon->name + (why.empty() ? " goes into tube " + std::to_string(cmd.change_tube) : " " + why);
    if (!why.empty() && answer) { answer->refused = true; answer->text = text; }
    side_weapon_event(side, std::string("TUBES: ") + boat->name + ": " + text);
}

// Every group has a name. While it is put together the game's suggestion follows what is in it; a player's name stays.
void Simulation::name_groups(Side side) {
    namespace names = naming;
    std::map<uint8_t, std::vector<const Entity*>> members;
    for (const Entity& e : entities) if (e.alive && e.side == side && e.group) members[e.group].push_back(&e);
    for (const Stowed& s : aboard) if (s.unit.side == side && s.unit.group) members[s.unit.group].push_back(&s.unit);
    std::erase_if(group_names, [&](const auto& g) { return g.first.first == side && !members.contains(g.first.second); });
    for (const auto& [number, units] : members) {
        auto& called = group_names[{side, number}];
        if (!called.suggested) continue;
        size_t ships = 0, boats = 0;
        const Entity* lead = nullptr;
        std::vector<std::string> countries;
        for (const Entity* e : units) {
            if (e->is_submarine) ++boats;
            else if (!e->flight.fitted()) { ++ships; if (!lead || e->displacement_t > lead->displacement_t) lead = e; }
            countries.push_back(e->nationality[0] ? std::string(e->nationality) : e->country);
        }
        names::Request wanted;
        wanted.kind = ships == units.size() ? names::Kind::Surface : boats == units.size() ? names::Kind::Submarine : !ships && !boats ? names::Kind::Aircraft : names::Kind::Mixed;
        if (called.kind == static_cast<int>(wanted.kind)) continue;
        called.kind = static_cast<int>(wanted.kind);
        if (const auto orders = missions.find(side); orders != missions.end())
            for (const auto& m : orders->second) if (m.id == units.front()->mission && m.orders.style.targets == TargetChoice::Submarines) wanted.task = names::Task::AntiSubmarine;
        wanted.tradition = names::tradition_of(group_words, countries, side, scenario_year.value_or(9999));
        if (lead) wanted.lead = lead->name;
        for (const auto& [key, other] : group_names) if (key.first == side && key.second != number) wanted.used.push_back(other.name);
        if (called.tries) wanted.used.push_back(called.name); // Another one was asked for.
        wanted.seed = seed() ^ (static_cast<uint64_t>(side) << 40) ^ (static_cast<uint64_t>(number) << 32) ^ called.tries * 0x9E3779B97F4A7C15ull;
        called.name = names::suggest(group_words, wanted);
    }
}

// GR-092. The new number applies to everybody at that place.
void Simulation::order_patrol(Side side, const CommandPacket& cmd) {
    Entity* e = find_by_id(cmd.controlled_id);
    Stowed* plane = e ? nullptr : find_aboard(cmd.controlled_id);
    if (plane) e = &plane->unit;
    if (!e || !e->alive || e->side != side || !e->flight.fitted()) return;
    if (!plane && e->unmanned.fitted && !e->unmanned.link) { tell_damage(*e, "HELM", "no control link, order not received"); return; }
    const auto refuse = [&](const char* why) { tell_damage(*e, "FLIGHT", std::string("cannot patrol there: ") + why); };
    if (cmd.follow_count == 0) {
        if (!e->patrol) return;
        const bool there = !plane && e->following.size() == 1 && e->following.front() == e->patrol->guide;
        e->patrol.reset();
        tell_damage(*e, "FLIGHT", "taken off the air patrol");
        if (plane) { if (plane->work.prepare) plane->work.stand_down(); return; }
        if (!there || e->flight.returning_to) return;
        if (const Entity* host = choose_base(*e)) return_to(*e, *host, "returning to ");
        return;
    }
    const Entity* guide = cmd.follow_count == 1 && cmd.follow[0] <= std::numeric_limits<uint32_t>::max() ? find_by_id(static_cast<uint32_t>(cmd.follow[0])) : nullptr;
    if (!guide || !guide->alive || guide->side != side || guide->flight.fitted() || guide->is_missile) return refuse("it needs an own ship or base to go around");
    if (cmd.station == Station::AnySide || !(cmd.station_deg >= 0.0f && cmd.station_deg < 360.0f) || !std::isfinite(cmd.follow_nm) ||
        cmd.patrol_count < 1 || cmd.patrol_count > MAX_PATROL_COUNT) return;
    const Entity::AirPatrol patrol{guide->id, std::clamp<double>(cmd.follow_nm, game_follow::MIN_NM, game_follow::MAX_NM), cmd.station_deg, cmd.station, cmd.patrol_count};
    const Entity* home = plane ? find_by_id(plane->host_id) : nullptr;
    const auto& f = e->flight;
    const double way = (home ? distance(*home, *guide) : distance(*e, *guide)) + patrol.nm;
    if (2.0 * way + f.reserve_nm() > 0.8 * f.spec.range_nm) return refuse("it is too far for its fuel");
    if (!cmd.by_computer) set_computer_command(*e, false);
    e->patrol = patrol;
    for (Entity& other : entities) if (other.side == side && other.patrol && other.patrol->same_place(patrol)) other.patrol->count = patrol.count;
    for (Stowed& other : aboard) if (other.unit.side == side && other.unit.patrol && other.unit.patrol->same_place(patrol)) other.unit.patrol->count = patrol.count;
    char place[80];
    std::snprintf(place, sizeof(place), ", %.3g nm, %03.0f degrees %s", patrol.nm, patrol.deg, patrol.station == Station::Relative ? "from its bow" : "true");
    tell_damage(*e, "FLIGHT", std::string("takes turns on patrol around ") + guide->name + place);
    if (!plane && !f.returning_to) take_patrol_station(*e);
    next_patrol_sec = 0.0;
}

void Simulation::apply_helm_order(Entity& ship, const CommandPacket& cmd) {
    namespace handling = game_ship_handling;
    const bool turning = std::abs(handling::turn_between(ship.heading_deg, cmd.target_heading_deg)) > 0.05;
    const bool new_course = turning && ship.ordered_heading_deg.value_or(ship.heading_deg) != cmd.target_heading_deg;
    if (!ship.damage.rudder_jammed) ship.ordered_heading_deg = cmd.target_heading_deg;
    else if (new_course) log_event("HELM REJECTED: [%s] %s rudder is jammed", side_str(ship.side), ship.name);
    const double ordered = std::clamp(static_cast<double>(cmd.target_speed_kts),
        ship.is_submarine ? 0.0 : -handling::ASTERN_SPEED * ship.base_max_speed_kts, ship.base_max_speed_kts);
    const bool new_speed = ordered != ship.ordered_speed_kts.value_or(ship.astern ? -ship.speed_kts : ship.speed_kts);
    ship.ordered_speed_kts = ordered;

    const bool was_hard = ship.helm == HelmMode::Hard;
    if (ship.helm == HelmMode::CrashStop && new_speed && cmd.helm == HelmMode::Preserve) ship.helm = HelmMode::Standard;
    if (cmd.helm != HelmMode::Preserve && cmd.helm != ship.helm) {
        if (cmd.helm == HelmMode::Evasive && (ship.is_submarine || !handling::can_evade(ship.hull().size))) {
            log_event("HELM REJECTED: [%s] %s cannot steer evasively", side_str(ship.side), ship.name);
        } else {
            ship.helm = cmd.helm;
            if (cmd.helm == HelmMode::CrashStop) {
                if (ship.speed_kts > 0.0) tell_damage(ship, "HELM", "engines full astern");
                if (ship.speed_kts > 0.0 && damage_die(ship, 100) <= handling::CRASH_STOP_DAMAGE_CHANCE * 100) {
                    std::vector<std::string> report;
                    engineering_hit(ship, report);
                    update_speed_limit(ship);
                    tell_damage(ship, "HELM", "crash stop damaged the engines" + std::string(report.size() > 1 ? ", all power lost" : ""));
                }
            }
        }
    }
    // Rudder hard over: each new turn risks jamming it.
    if (ship.helm == HelmMode::Hard && turning && (new_course || !was_hard) && ship.speed_kts > 0.0 && !ship.damage.rudder_jammed &&
        damage_die(ship, 100) <= handling::HARD_RUDDER_JAM_CHANCE * 100) {
        ship.rudder = handling::turn_between(ship.heading_deg, cmd.target_heading_deg) < 0.0 ? -1 : 1;
        ship.damage.rudder_jammed = ship.damage.jammed_by_helm = true;
        ship.damage.unjam_attempts = 0;
        ship.damage.next_unjam_sec = sim_time + game_damage::GUN_TURN_SEC;
        tell_damage(ship, "HELM", "rudder jammed hard over; the ship is circling");
    }
}

bool Simulation::queue_command(Side side, const CommandPacket& cmd, uint64_t order_id) {
    if (pending_orders.size() >= MAX_PENDING_ORDERS) return false;
    pending_orders.push_back({side, cmd, order_id});
    return true;
}

// Carries out what has been ordered, except for weapons and chaff: those wait for the next
// step. A player's order is taken as soon as it arrives, so it makes no difference whether
// time is standing still (GR-065).
void Simulation::take_orders() {
    std::deque<PendingOrder> orders;
    orders.swap(pending_orders);
    for (auto& order : orders) {
        if (order.id && hold_order(order.side, order.command.torpedo_id || order.command.mark_mines || order.command.doctrine_scope == DoctrineScope::Side || order.command.doctrine_scope == DoctrineScope::Mission ? 0u : order.command.controlled_id, order.command, order.id)) continue; // GR-124: orders of players.
        listen(order);
        Entity* ship = apply_order_state(order.side, order.command);
        const bool waits = ship && (order.command.fire_missile || order.command.fire_gun || order.command.deploy_chaff);
        if (waits) answer.reset();
        else conclude(order);
        if (waits) {
            order.command.controlled_id = ship->id;
            planned_actions.push_back(order);
        }
    }
}

// GR-066: what players order goes through these three and is written down.
bool Simulation::give_order(Side side, const CommandPacket& cmd) {
    const Entity* unit = own_unit(side, cmd.torpedo_id ? cmd.torpedo_id : cmd.controlled_id);
    const bool for_all = cmd.mark_mines || cmd.doctrine_scope == DoctrineScope::Side || cmd.doctrine_scope == DoctrineScope::Mission;
    order_log::Before before;
    std::string weapon;
    if (unit) {
        before = {unit->ordered_heading_deg.value_or(unit->heading_deg), unit->ordered_speed_kts.value_or(unit->astern ? -unit->speed_kts : unit->speed_kts), unit->contact_type == "air"};
        if (const auto* item = weapon_in_slot(const_cast<Entity&>(*unit), cmd.weapon_slot)) weapon = item->name;
        else if (cmd.weapon_slot == STRAFING_WEAPON_ID) weapon = unit->dogfight.gun.name;
    }
    const uint64_t id = player_orders.add(side, sim_time, for_all ? "" : unit ? unit->name : "?",
        order_log::describe(cmd, before, contact_name(side, cmd.target_contact_handle), weapon));
    const bool room = pending_order_count() < MAX_PENDING_ORDERS;
    if (!room || (!unit && !for_all && cmd.controlled_id) || !queue_command(side, cmd, id)) {
        player_orders.finish(side, id, order_log::Status::Refused, room ? "There is no such unit any more" : "Too many orders at once");
        return room;
    }
    take_orders();
    return true;
}

bool Simulation::give_route(Side side, const RoutePacket& route) {
    const Entity* unit = own_unit(side, route.controlled_id);
    const std::string what = route.count == 0 ? "End the route" : (route.append ? "Add " : "Route of ") + std::to_string(route.count) + (route.count == 1 ? " point" : " points");
    if (unit && holds_orders && cut_off(*unit)) { // GR-124.
        const uint64_t id = player_orders.add(side, sim_time, unit->name, what);
        return hold_order(side, route.controlled_id, route, id);
    }
    return written(side, unit ? unit->name : "?", what, [&] { return order_route(side, route); });
}

bool Simulation::give_strategy(Side side, const StrategyPacket& order) {
    const Entity* unit = order.order == MissionOrder::Assign ? own_unit(side, order.unit) : nullptr;
    const Mission* mission = order.mission && order.mission != NEW_MISSION ? find_mission(side, order.mission) : nullptr;
    const std::string named = mission ? std::string("mission ") + mission->name : order.mission == NEW_MISSION ? "a new mission" : "the side";
    const std::string what = order.order == MissionOrder::Assign ? (order.mission ? "Join " + named : std::string("Leave the mission"))
        : order.order == MissionOrder::Delete ? "End " + named : "Orders for " + named;
    return written(side, unit ? unit->name : "", what, [&] { return order_strategy(side, order); });
}

const Entity* Simulation::own_unit(Side side, uint32_t id) {
    for (const auto& e : entities) if (e.id == id && e.alive && e.side == side) return &e;
    const Stowed* plane = find_aboard(id); // On deck or in the hangar.
    return plane && plane->unit.side == side ? &plane->unit : nullptr;
}

// As the side itself calls it.
std::string Simulation::contact_name(Side side, uint64_t handle) {
    const SideContact* contact = handle ? contact_for_handle(side, handle) : nullptr;
    if (!contact) return {};
    const Entity* target = contact->platform_identified ? find_by_id(contact->target_id) : nullptr;
    return target ? target->name : contact_designators.format(contact->contact_type, contact->track_number);
}

void Simulation::listen(const PendingOrder& order) { if (order.id) answer = order_log::Answer{order.side}; }

void Simulation::conclude(const PendingOrder& order) {
    if (!order.id || !answer) return;
    player_orders.finish(order.side, order.id, answer->refused ? order_log::Status::Refused : order_log::Status::Done, answer->text);
    answer.reset();
}

void Simulation::order_torpedo_speed(Side side, const CommandPacket& cmd) {
    Entity* torpedo = find_by_id(cmd.torpedo_id);
    if (!torpedo || !torpedo->alive || torpedo->side != side || torpedo->munition.kind != Munition::Torpedo) return;
    const Entity* launcher = find_by_id(torpedo->missile_launcher_id);
    if (cmd.set_path) { // GR-047.
        auto& launch = torpedo->missile_launch;
        const auto shape = game_weapon_path::measure(cmd.path, torpedo->lon, torpedo->lat, launch.aim_lon, launch.aim_lat);
        const std::string why = !torpedo->munition.wire_guided || !launcher || !launcher->alive ? "is no longer on its wire"
            : game_weapon_path::problem(cmd.path, shape, game_weapon_path::WIRE_POINTS, torpedo->fuel_remaining_nm, 0.0);
        if (why.empty()) {
            std::vector<std::pair<double, double>> points;
            for (size_t i = 0; i < cmd.path.count; ++i) points.emplace_back(cmd.path.lon[i], cmd.path.lat[i]);
            take_path(launch, cmd.path, std::move(points));
        }
        side_weapon_event(side, std::string("TORPEDO: ") + torpedo->name + " " + (why.empty() ? "takes its new path" : why));
        return;
    }
    if (cmd.path.search_layer != SearchLayer::Automatic) { // GR-087.
        const bool held = torpedo->munition.wire_guided && launcher && launcher->alive;
        if (held) order_search_layer(torpedo->munition, cmd.path.search_layer, torpedo->lon, torpedo->lat);
        side_weapon_event(side, std::string("TORPEDO: ") + torpedo->name + (!held ? " is no longer on its wire"
            : thermal_layer == ThermalLayer::None ? " stays at its depth: there is no layer here"
            : cmd.path.search_layer == SearchLayer::Above ? " searches above the layer" : " searches below the layer"));
        return;
    }
    if (torpedo->munition.fast.kts <= 0.0 || cmd.torpedo_speed == TorpedoSpeed::Automatic ||
        torpedo_setting(torpedo->munition, cmd.torpedo_speed).kts <= 0.0) return;
    if (!torpedo->munition.wire_guided || !launcher || !launcher->alive)
        side_weapon_event(side, std::string("TORPEDO: ") + torpedo->name + " is no longer on its wire");
    else if (set_torpedo_speed(*torpedo, cmd.torpedo_speed))
        side_weapon_event(side, std::string("TORPEDO: ") + torpedo->name + " ordered to " +
            std::to_string(static_cast<int>(torpedo->speed_kts)) + " kt");
}

// GR-029: change only the named settings, for a unit or its whole side.
void Simulation::apply_doctrine_order(Side side, const CommandPacket& cmd) {
    const bool one_unit = cmd.doctrine_scope == DoctrineScope::Unit, of_mission = cmd.doctrine_scope == DoctrineScope::Mission;
    Entity* unit = one_unit ? find_by_id(cmd.controlled_id) : nullptr;
    if (one_unit && (!unit || !unit->alive || unit->is_missile || unit->side != side)) return;
    for (size_t i = 0; i < DOCTRINE_FIELDS; ++i)
        if ((cmd.doctrine_set & (1u << i)) && !game_doctrine::valid(static_cast<DoctrineField>(i), cmd.doctrine.value[i])) return;
    Mission* mission = of_mission ? find_mission(side, static_cast<uint8_t>(std::min(cmd.controlled_id, 255u))) : nullptr;
    if (of_mission && cmd.controlled_id && !mission) return;
    Strategy* orders = of_mission ? &orders_for(side, mission ? mission->id : 0) : nullptr;
    Doctrine& settings = orders ? orders->rules : unit ? unit->doctrine : side_doctrine[side];
    uint32_t* own = orders ? &orders->rules_set : unit ? &unit->doctrine_own : nullptr;
    const std::string whom = mission ? std::string("mission ") + mission->name : orders ? "units without a mission" : unit ? unit->name : "all units";
    const auto tell = [&](DoctrineField field, const std::string& value) {
        const std::string line = "DOCTRINE: " + whom + ": " +
            game_doctrine::info(field).label + ": " + value;
        side_weapon_event(side, line);
        log_event("[%s] %s", side_str(side), line.c_str());
    };
    for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
        const auto field = static_cast<DoctrineField>(i);
        const uint32_t bit = doctrine_bit(field);
        if (cmd.doctrine_set & bit) {
            settings.value[i] = cmd.doctrine.value[i];
            if (own) *own |= bit;
            tell(field, game_doctrine::text(field, settings.value[i]));
        } else if (own && (cmd.doctrine_reset & bit) && (*own & bit)) {
            *own &= ~bit;
            const bool by_mission = unit && (orders_for(side, unit->mission).rules_set & bit);
            tell(field, by_mission ? "as its mission" : "as its side");
        }
    }
    if (orders) game_doctrine::tidy_rules(*orders);
    // A unit told so itself may have been switched by hand since.
    if (unit && (cmd.doctrine_set & doctrine_bit(DoctrineField::Radar))) radar_sensor::order_emcon(*unit, static_cast<EmconMode>(unit->doctrine[DoctrineField::Radar]), true);
    if (unit && (cmd.doctrine_set & doctrine_bit(DoctrineField::Sonar))) sonar_sensor::order_emcon(*unit, static_cast<EmconMode>(unit->doctrine[DoctrineField::Sonar]), true);
    follow_orders(side);
}

Entity* Simulation::apply_order_state(Side side, const CommandPacket& cmd) {
    if (side != Side::Blue && side != Side::Red && side != Side::Neutral) return nullptr;
    if (cmd.type != PacketType::CommandOrder || cmd.protocol_version != NETWORK_PROTOCOL_VERSION ||
        !std::isfinite(cmd.target_heading_deg) ||
        !std::isfinite(cmd.target_speed_kts) || cmd.target_heading_deg < 0 ||
        cmd.target_heading_deg >= 360 || cmd.target_speed_kts < -1000 || static_cast<unsigned>(cmd.helm) > 4 ||
        static_cast<unsigned>(cmd.emcon_order) > 3 ||
        static_cast<unsigned>(cmd.sensor_family) > static_cast<unsigned>(SensorFamily::ESM) ||
        cmd.set_sensor_emcon > 1 || static_cast<unsigned>(cmd.sensor_emcon) > 2 ||
        (cmd.set_sensor_emcon && (cmd.sensor_family == SensorFamily::None || cmd.sensor_family == SensorFamily::ESM || cmd.sensor_id == 0)) ||
        cmd.fire_missile > 1 || (cmd.weapon_slot >= MAX_TRACK_WEAPONS && cmd.weapon_slot != STRAFING_WEAPON_ID) ||
        cmd.deploy_chaff > 1 || cmd.fire_gun > 1 || cmd.set_contact_affiliation > 1 ||
        static_cast<unsigned>(cmd.contact_affiliation) > 3 ||
        static_cast<unsigned>(cmd.doctrine_scope) > 3 ||
        cmd.set_elevation > 1 || cmd.set_callsign > 1 || cmd.new_course > 1 || cmd.emergency_blow > 1 || cmd.crash_dive > 1 || cmd.ask_identity > 1 || cmd.ram > 1 ||
        cmd.set_follow > 1 || cmd.follow_count > MAX_FOLLOWED || (cmd.set_follow && (!std::isfinite(cmd.follow_nm) || !(cmd.station_deg >= 0.0f && cmd.station_deg < 360.0f))) || static_cast<unsigned>(cmd.station) > 2 || static_cast<unsigned>(cmd.computer_order) > 2 || static_cast<unsigned>(cmd.fire_hold) > 2 ||
        static_cast<unsigned>(cmd.torpedo_speed) > 3 || cmd.set_path > 1 || !game_weapon_path::valid(cmd.path) || static_cast<unsigned>(cmd.link_jammer_order) > 2 || static_cast<unsigned>(cmd.jam_radars) > 2 || static_cast<unsigned>(cmd.lay_chaff) > 2 || static_cast<unsigned>(cmd.press_on_order) > 2 ||
        static_cast<unsigned>(cmd.group_order) > 4 || static_cast<unsigned>(cmd.air_order) > 6 || cmd.accept_risk > 1 ||
        static_cast<unsigned>(cmd.mast_order) > 2 || static_cast<unsigned>(cmd.wire_order) > 2 || static_cast<unsigned>(cmd.snorkel_order) > 2 ||
        (cmd.set_elevation && !std::isfinite(cmd.target_elevation_m))) return nullptr;
    if (cmd.doctrine_scope != DoctrineScope::None) { apply_doctrine_order(side, cmd); return nullptr; }
    if (cmd.torpedo_id) { order_torpedo_speed(side, cmd); return nullptr; }
    if (cmd.air_order != AirOrder::None) { order_aircraft(side, cmd); return nullptr; }
    if (cmd.change_tube) { order_tube(side, cmd); return nullptr; }
    if (cmd.set_callsign) { order_callsign(side, cmd); return nullptr; }
    if (cmd.group_order != GroupOrder::None) { order_group(side, cmd); return nullptr; }
    if (cmd.ask_identity) { ask_identity(side, cmd); return nullptr; }
    if (cmd.mark_mines) { if (cmd.mark_mines <= 3) mark_mines(side, cmd); else if (cmd.mark_mines <= 5) switch_field(side, cmd.mine_mark_id, cmd.mark_mines == 4); return nullptr; }
    Entity* ship = cmd.controlled_id ? find_by_id(cmd.controlled_id) : find_ship(side);
    if (!ship || !ship->alive || ship->is_missile || ship->side != side) return nullptr;
    if (cmd.drop_buoy != BuoyKind::None) { drop_buoy(*ship, cmd.drop_buoy); return nullptr; }
    if (cmd.lay_mines) { if (cmd.lay_mines <= 2) order_mines(*ship, cmd); else if (cmd.lay_mines == 3 && cmd.by_computer) ship->mine_job_waits = false; return nullptr; }
    if (cmd.sweep_mines) { if (cmd.sweep_mines <= 2) order_sweep(*ship, cmd); return nullptr; }
    if (cmd.call_up) { if (ship->unmanned.fitted) call_up(*ship); return nullptr; }
    if (ship->unmanned.fitted && !ship->unmanned.link && !cmd.set_contact_affiliation) {
        if (!unattended.contains(side)) tell_damage(*ship, "HELM", "no control link, order not received");
        return nullptr;
    }

    // Manual affiliation is an operator/side assessment only. It changes
    // neither Entity.side nor classification/PID/FCS quality.
    if (cmd.set_contact_affiliation) {
        SideContact* observed = contact_for_handle(side, cmd.target_contact_handle);
        Entity* observed_target = observed ? find_by_id(observed->target_id) : nullptr;
        if (observed && observed_target && !observed->ended &&
            observed_target->side != side) {
            observed->affiliation = cmd.contact_affiliation;
            observed->affiliation_manually_assigned =
                cmd.contact_affiliation != ContactAffiliation::Unknown;
            // The player's judgement also replaces the memory of an attack.
            observed->automatic.attacked_us = false;
            attackers[side].erase(observed_target->id);
        }
        return nullptr;
    }

    if (cmd.set_sensor_emcon && cmd.sensor_family != SensorFamily::None) {
        bool found = false;
        if (cmd.sensor_family == SensorFamily::Radar) {
            for (auto& sensor : ship->radars) if (sensor.sensor_id == cmd.sensor_id) {
                radar_sensor::order_emcon(*ship, sensor, cmd.sensor_emcon);
                found = true; break;
            }
        } else if (cmd.sensor_family == SensorFamily::Sonar) {
            for (auto& sensor : ship->sonars) if (sensor.sensor_id == cmd.sensor_id) {
                sonar_sensor::order_emcon(*ship, sensor, cmd.sensor_emcon);
                found = true; break;
            }
        }
        if (!found) return nullptr;
        log_event("EMCON: [%s] %s sensor #%u set to %s", side_str(side), ship->name, cmd.sensor_id, emcon_mode_name(cmd.sensor_emcon));
    }

    if (cmd.emcon_order != EmconModeOrder::Preserve) {
        const auto mode = static_cast<EmconMode>(static_cast<uint8_t>(cmd.emcon_order) - 1);
        // The unit's own from now on, until it is told to follow its mission again.
        for (const auto field : {DoctrineField::Radar, DoctrineField::Sonar}) {
            ship->doctrine[field] = static_cast<uint8_t>(mode);
            ship->doctrine_own |= doctrine_bit(field);
        }
        radar_sensor::order_emcon(*ship, mode, true);
        sonar_sensor::order_emcon(*ship, mode, true);
        ship->radar_followed = ship->sonar_followed = mode;
        if (ship->radar_damaged && mode != EmconMode::Passive)
            log_event("SYSTEMS: [%s] %s search radar inoperable due to battle damage!", side_str(side), ship->name);
        log_event("EMCON: [%s] %s ship EMCON set to %s; sensor overrides cleared",
                  side_str(side), ship->name, emcon_mode_name(mode));
    }

    if (cmd.press_on_order != SwitchOrder::Preserve && ship->handles_as_ship()) {
        const bool on = cmd.press_on_order == SwitchOrder::On;
        if (ship->press_on != on) tell_damage(*ship, "HELM", on ? "presses on whatever the sea" : "slows down for the sea again");
        ship->press_on = on;
    }
    if (cmd.jam_radars != SwitchOrder::Preserve || cmd.lay_chaff != SwitchOrder::Preserve) { order_jamming(*ship, cmd); return nullptr; } // GR-123.
    if (cmd.link_jammer_order != SwitchOrder::Preserve && ship->link_jammer.fitted) {
        const bool on = cmd.link_jammer_order == SwitchOrder::On;
        if (ship->link_jammer.on != on) tell_damage(*ship, "EMCON", on ? "jams control links" : "stopped jamming control links");
        ship->link_jammer.on = on;
    }

    if (cmd.evading_missile && cmd.by_computer && ship->vertical.domain == OperatingDomain::Air)
        ship->evading_missile_until_sec = sim_time + EVADING_SEC;
    if (cmd.fire_hold != SwitchOrder::Preserve) { if (cmd.by_computer) ship->fire_held = cmd.fire_hold == SwitchOrder::On; return nullptr; }
    if (cmd.computer_order != SwitchOrder::Preserve) { ship->patrol.reset(); set_computer_command(*ship, cmd.computer_order == SwitchOrder::On); return nullptr; }
    if (ship->computer_commanded && !cmd.by_computer && (cmd.set_follow || cmd.new_course || cmd.set_elevation || cmd.ram || cmd.emergency_blow || cmd.crash_dive ||
            std::abs(cmd.target_speed_kts - ship->ordered_speed_kts.value_or(ship->speed_kts)) > 1.0)) set_computer_command(*ship, false);
    if (!cmd.by_computer && ship->flight.fitted() && (cmd.new_course || cmd.set_follow || cmd.set_elevation)) ship->dogfight.obeys_until_sec = sim_time + dogfights.obeys_sec; // GR-094.
    if (ship->bomb_run.active() && (cmd.new_course || cmd.set_follow)) { // GR-118.
        if (ship->bomb_run.height_before_m && !cmd.set_elevation) ship->vertical.ordered_elevation_m = ship->bomb_run.height_before_m;
        ship->bomb_run = {};
        side_weapon_event(ship->side, std::string(ship->name) + " breaks off the bombing run");
    }
    const bool homeward = ship->flight.returning_to != 0 || ship->flight.refuel_from != 0;
    if (homeward && cmd.by_computer && cmd.evading_missile && steers_clear(*ship)) { // GR-048 comes first; the return goes on after it.
        ship->ordered_heading_deg = cmd.target_heading_deg;
        order_flight_speed(*ship, cmd.target_speed_kts, false);
        return nullptr;
    }
    if (homeward && cmd.by_computer && !cmd.fire_missile && !cmd.fire_gun && !cmd.deploy_chaff) return nullptr; // GR-049: going home for fuel.
    if (cmd.set_follow) { order_follow(*ship, cmd); return nullptr; }
    if (ship->land_base) return ship;

    if (ship->unmanned.fitted && !ship->unmanned.direct && ship->is_submarine) { // Masts need no operator.
        CommandPacket masts{};
        masts.mast_order = cmd.mast_order; masts.snorkel_order = cmd.snorkel_order;
        apply_vertical_order(*ship, masts);
    }
    if (ship->unmanned.fitted && !steer_unmanned(*ship, cmd)) return ship;
    if (cmd.set_elevation) ship->unmanned.coming_up = false;

    // On a route the course changes by itself; an older one must not bring it back.
    CommandPacket steering = cmd;
    if ((!ship->route.empty() || ship->ramming_id || !ship->following.empty() || homeward) && !cmd.new_course)
        steering.target_heading_deg = static_cast<float>(ship->ordered_heading_deg.value_or(ship->heading_deg));
    const CommandPacket& orders = steering;
    if (ship->damage.bridge_out &&
        (static_cast<float>(ship->ordered_heading_deg.value_or(ship->heading_deg)) != orders.target_heading_deg ||
         static_cast<float>(ship->ordered_speed_kts.value_or(ship->speed_kts)) != cmd.target_speed_kts ||
         (cmd.helm != HelmMode::Preserve && cmd.helm != ship->helm) || cmd.set_elevation || cmd.emergency_blow || cmd.crash_dive)) {
        log_event("HELM REJECTED: [%s] %s bridge is out of action", side_str(side), ship->name);
        return ship;
    }
    if (homeward && !cmd.new_course) return ship;
    if (cmd.new_course) stop_returning(*ship);
    if (cmd.new_course) {
        if (!cmd.by_computer) { ship->left_station.reset(); ship->patrol.reset(); } // Steered by hand: no more turns on patrol (GR-092).
        else if (ship->station != Station::AnySide && ship->following.size() == 1)
            ship->left_station = Entity::LeftStation{ship->following.front(), ship->follow_nm, ship->station_deg, ship->station};
        ship->route.clear(); ship->ramming_id = 0; ship->following.clear();
    }
    if (cmd.helm == HelmMode::CrashStop) { ship->ramming_id = 0; ship->following.clear(); }
    if (ship->handles_as_ship()) {
        if (cmd.by_computer && cmd.evading_missile) ship->runs_until_sec = sim_time + RUNNING_SEC;
        else if (cmd.new_course || std::abs(cmd.target_speed_kts - ship->ordered_speed_kts.value_or(ship->speed_kts)) > 0.5) ship->runs_until_sec = -1.0;
        apply_helm_order(*ship, orders);
    } else if (ship->flight.fitted()) {
        ship->ordered_heading_deg = orders.target_heading_deg;
        order_flight_speed(*ship, cmd.target_speed_kts, !cmd.by_computer);
    } else {
        if (!ship->damage.rudder_jammed) ship->heading_deg = orders.target_heading_deg;
        else if (ship->heading_deg != orders.target_heading_deg)
            log_event("HELM REJECTED: [%s] %s rudder is jammed", side_str(side), ship->name);
        ship->speed_kts = std::fmin(std::fmax(0.0, cmd.target_speed_kts), ship->max_speed_kts);
    }
    apply_vertical_order(*ship, cmd);
    if (cmd.ram) order_ram(*ship, cmd.target_contact_handle);

    return ship;
}

// GR-018: an order outside the platform's limits is held at the limit.
void Simulation::apply_vertical_order(Entity& unit, const CommandPacket& cmd) {
    auto& vertical = unit.vertical;
    if (cmd.emergency_blow && unit.is_submarine && unit.vertical_limits.controllable && !unit.blowing) {
        if (vertical.depth_m <= game_vertical_motion::PERISCOPE_LIMIT_M)
            log_event("HELM REJECTED: [%s] %s is already near the surface", side_str(unit.side), unit.name);
        else {
            unit.blowing = true;
            vertical.ordered_elevation_m = 0.0;
            tell_damage(unit, "HELM", "emergency blow, coming up");
        }
    }
    if (cmd.set_elevation) unit.crash_diving = false; // A new depth replaces it.
    if (cmd.crash_dive && unit.is_submarine) {
        const double floor_m = std::min(-unit.vertical_limits.min_elevation_m, unit.depth_limit_m());
        if (!unit.can_crash_dive || vertical.domain != OperatingDomain::Surface)
            log_event("HELM REJECTED: [%s] %s cannot crash dive%s", side_str(unit.side), unit.name,
                unit.can_crash_dive ? " unless surfaced" : "");
        else if (floor_m < game_vertical_motion::CRASH_DIVE_DEPTH_M)
            log_event("HELM REJECTED: [%s] %s cannot crash dive: the water is too shallow or the hull is damaged",
                side_str(unit.side), unit.name);
        else {
            unit.crash_diving = true;
            vertical.ordered_elevation_m = -std::min(floor_m, game_vertical_motion::DEFAULT_SUBMERGED_DEPTH_M);
            tell_damage(unit, "HELM", "crash dive");
        }
    }
    if (cmd.set_elevation && unit.blowing) {
        log_event("HELM REJECTED: [%s] %s is blowing its tanks and must surface first", side_str(unit.side), unit.name);
    } else if (cmd.set_elevation && unit.vertical_limits.controllable) {
        const double deepest = unit.is_submarine ? unit.depth_limit_m() : std::numeric_limits<double>::infinity();
        if (-cmd.target_elevation_m > deepest)
            log_event("HELM: [%s] %s is too badly damaged to dive below %.0f m", side_str(unit.side), unit.name, deepest);
        const double ordered = std::clamp(static_cast<double>(cmd.target_elevation_m),
            std::max(unit.vertical_limits.min_elevation_m, -deepest), unit.vertical_limits.max_elevation_m);
        // Its altitude was never specified, so there is nothing to climb from.
        if (vertical.domain == OperatingDomain::Air && !vertical.altitude_m)
            vertical.altitude_m = ordered;
        if (vertical.ordered_elevation_m != ordered) {
            vertical.ordered_elevation_m = ordered;
            log_event("HELM: [%s] %s ordered to %s %.0f m", side_str(unit.side), unit.name,
                vertical.domain == OperatingDomain::Air ? "altitude" : "depth", std::abs(ordered));
        }
    }
    if (vertical.em_mast_deployed && unit.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS) {
        vertical.em_mast_deployed = false;
        log_event("HELM: [%s] %s mast lowered above %.0f kt", side_str(unit.side), unit.name,
            game_vertical_motion::MAX_MAST_SPEED_KTS);
    }
    if (cmd.snorkel_order != MastOrder::Preserve && unit.battery.fitted()) {
        const bool up = cmd.snorkel_order == MastOrder::Raise;
        if (up && vertical.domain != OperatingDomain::Periscope)
            log_event("HELM: [%s] %s cannot snorkel away from periscope depth", side_str(unit.side), unit.name);
        else if (up && unit.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS)
            log_event("HELM: [%s] %s must slow to %.0f kt to snorkel", side_str(unit.side), unit.name,
                game_vertical_motion::MAX_MAST_SPEED_KTS);
        else if (vertical.snorkel_deployed != up) {
            vertical.snorkel_deployed = up;
            log_event("HELM: [%s] %s %s", side_str(unit.side), unit.name,
                up ? "is snorkeling, diesels running" : "stopped snorkeling");
        }
    }
    if (cmd.wire_order != MastOrder::Preserve && unit.wire.fitted()) { // GR-082.
        const bool out = cmd.wire_order == MastOrder::Raise;
        if (out && !unit.submerged())
            log_event("HELM: [%s] %s needs no wire antenna at the surface", side_str(unit.side), unit.name);
        else if (out && unit.speed_kts > unit.wire.max_speed_kts)
            log_event("HELM: [%s] %s must slow to %.0f kt to stream its wire antenna", side_str(unit.side), unit.name, unit.wire.max_speed_kts);
        else if (unit.wire.streamed != out) {
            unit.wire.streamed = out;
            unit.wire.ready_sec = sim_time + comms.wire_stream_sec;
            log_event("HELM: [%s] %s %s its wire antenna", side_str(unit.side), unit.name, out ? "streams" : "reels in");
        }
    }
    if (cmd.mast_order == MastOrder::Preserve) return;
    const bool raise = cmd.mast_order == MastOrder::Raise;
    if (raise && vertical.domain != OperatingDomain::Periscope) {
        log_event("HELM: [%s] %s cannot raise a mast away from periscope depth",
            side_str(unit.side), unit.name);
    } else if (raise && unit.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS) {
        log_event("HELM: [%s] %s must slow to %.0f kt to raise a mast",
            side_str(unit.side), unit.name, game_vertical_motion::MAX_MAST_SPEED_KTS);
    } else if (vertical.em_mast_deployed != raise) {
        vertical.em_mast_deployed = raise;
        log_event("HELM: [%s] %s mast %s", side_str(unit.side), unit.name, raise ? "raised" : "lowered");
    }
}

// Manual actions use the already-persisted contact picture, before this
// tick's detection pass. The issuing platform is revalidated here.
void Simulation::apply_planned_actions(Side side, const CommandPacket& cmd) {
    Entity* ship = find_by_id(cmd.controlled_id);
    if (!ship || !ship->alive || ship->is_missile || ship->side != side) return;

    if (cmd.deploy_chaff) {
        if (!try_deploy_chaff(*ship, false, false) && ship->chaff_count <= 0) {
            log_event("COUNTERMEASURES: [%s] %s out of chaff!",
                      side_str(side), ship->name);
        }
    }

    auto weapon_for_slot = [&](uint8_t slot) -> WeaponInventoryItem* {
        uint8_t next_id = 3;
        for (auto& item : ship->weapon_inventory) {
            const bool primary = item.catalogue_id == ship->weapon_catalogue_id;
            const bool alternate = item.catalogue_id == ship->alt_weapon_catalogue_id;
            const bool gun = item.catalogue_id == ship->gun_catalogue_id;
            const uint8_t id = primary ? 0 : alternate ? 1 : gun ? 2 : next_id++;
            if (id == slot) return &item;
        }
        return nullptr;
    };

    if (cmd.fire_gun || cmd.fire_missile) {
        WeaponInventoryItem* selected = cmd.fire_missile
            ? weapon_for_slot(cmd.weapon_slot)
            : [&]() -> WeaponInventoryItem* {
                // The gun button uses the first gun that can engage this
                // target; otherwise the first gun, so the refusal is explained.
                if (const Entity* aimed = resolve_contact_target(side, cmd.target_contact_handle, false)) {
                    const double range = contact_range_nm(side, *ship, *aimed);
                    for (const bool loaded : {true, false})
                        for (auto& item : ship->weapon_inventory)
                            if ((!loaded || item.cooldown_sec <= 0.0) && gun_can_fire_at(*ship, item, *aimed, range) &&
                                !gun_held_back(*ship, item, *aimed, range)) return &item;
                }
                auto it = std::find_if(ship->weapon_inventory.begin(), ship->weapon_inventory.end(),
                    [](const WeaponInventoryItem& item) {
                        return item.category == WeaponInventoryCategory::Gun;
                    });
                return it == ship->weapon_inventory.end() ? nullptr : &*it;
            }();
        // Only a surface-to-air missile may be ordered against a missile in flight.
        Entity* target = resolve_contact_target(side, cmd.target_contact_handle,
            selected && selected->surface_to_air);
        if (!target) {
            log_event("WEAPON RELEASE REJECTED: [%s] unavailable contact", side_str(side));
        } else if (!unit_knows(ship->id, cmd.target_contact_handle)) { // GR-082.
            log_event("WEAPON RELEASE REJECTED: [%s] %s has had no report of this contact", side_str(side), ship->name);
            side_weapon_event(side, std::string("NOT FIRED: ") + ship->name + " has had no report of this contact");
        } else if (cmd.fire_missile && cmd.weapon_slot == STRAFING_WEAPON_ID && ship->flight.fitted()) {
            order_bombs(*ship, *target, nullptr, 1, cmd.path.aim_part, false); // GR-122.
        } else if (!selected) {
            log_event("WEAPON RELEASE REJECTED: [%s] no inventory item selected", side_str(side));
        } else if (selected->category == WeaponInventoryCategory::Gun) {
            if (selected->cooldown_sec > 0.0) {
                log_event("GUNFIRE REJECTED: [%s] %s reloading (%.0fs left)",
                          side_str(side), selected->name.c_str(), std::ceil(selected->cooldown_sec));
            } else if (selected->quantity < selected->rounds_per_salvo ||
                       selected->rounds_per_salvo <= 0) {
                log_event("GUNFIRE REJECTED: [%s] %s out of ammunition",
                          side_str(side), selected->name.c_str());
            } else {
                const double d = contact_range_nm(side, *ship, *target);
                if (side_fcs_quality(side, *target) < FireControlQuality::Positional)
                    log_contact_solution_rejection("GUNFIRE REJECTED", side, target->id);
                else if (d > selected->max_range_nm)
                    log_event("GUNFIRE REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                              side_str(side), selected->name.c_str(), d, selected->max_range_nm);
                else if (d + 0.01 < selected->min_range_nm)
                    log_event("GUNFIRE REJECTED: [%s] %s is inside minimum range",
                              side_str(side), selected->name.c_str());
                else if (!game_weapon_employment::lists(selected->target_domains,
                                                        target_domain(*target)))
                    log_event("GUNFIRE REJECTED: [%s] %s is not rated for %s targets",
                              side_str(side), selected->name.c_str(), target_domain(*target));
                else if (const auto aim = aim_gun(*ship, *selected, *target, d); !aim.possible())
                    log_event("GUNFIRE REJECTED: [%s] %s %s", side_str(side), selected->name.c_str(), aim.refusal.c_str());
                else if (const auto refusal = arc_refusal(*ship, *selected, target->id); !refusal.empty())
                    log_event("GUNFIRE REJECTED: [%s] %s %s", side_str(side), selected->name.c_str(), refusal.c_str());
                else if (const Entity* friendly = target->vertical.domain == OperatingDomain::Air ? nullptr : in_line_of_fire(*ship, *selected, *target))
                    log_event("GUNFIRE REJECTED: [%s] %s cannot fire past %s", side_str(side), selected->name.c_str(), friendly->name);
                else {
                    fire_gun_salvo(*ship, *target, *selected, d, false);
                    // The gun button fires everything that is loaded and can reach.
                    if (!cmd.fire_missile)
                        for (auto& gun : ship->weapon_inventory)
                            if (target->alive && gun.category == WeaponInventoryCategory::Gun && gun.cooldown_sec <= 0.0 &&
                                gun_can_fire_at(*ship, gun, *target, d) && !gun_held_back(*ship, gun, *target, d))
                                fire_gun_salvo(*ship, *target, gun, d, false);
                }
            }
        } else if (selected->supported_by_current_employment_model &&
                   gr017_munition(*selected, *target)) {
            launch_single_missile(*ship, *target, *selected, false, cmd.torpedo_speed, cmd.path);
        } else if (selected->category == WeaponInventoryCategory::Missile &&
                   selected->supported_by_current_employment_model) {
            const FireControlQuality quality = side_fcs_quality(side, *target);
            const bool bearing_only = quality == FireControlQuality::BearingOnly &&
                selected->bearing_only_launch;
            if (quality < FireControlQuality::Positional && !bearing_only) {
                log_contact_solution_rejection("WEAPON RELEASE REJECTED", side, target->id);
            } else if (selected->quantity <= 0) {
                log_event("LAUNCH REJECTED: [%s] %s out of ammunition",
                          side_str(side), selected->name.c_str());
            } else if (!bearing_only && selected->bomb == strikes::BombKind::None && contact_range_nm(side, *ship, *target) >
                       (target->vertical.domain == OperatingDomain::Air ? selected->max_range_nm : selected->surface_reach_nm())) {
                log_event("LAUNCH REJECTED: [%s] %s out of range",
                          side_str(side), selected->name.c_str());
            } else {
                launch_single_missile(*ship, *target, *selected, false, TorpedoSpeed::Automatic, cmd.path);
            }
        } else {
            log_event("WEAPON RELEASE REJECTED: [%s] selected inventory item has no employment model",
                      side_str(side));
        }
    }
}
