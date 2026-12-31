// Flight. Aircraft: handling, low flight, fuel, tankers, decks and bases.
// Part of class Simulation (sim_core.hpp).
#include "../geo.hpp"
#include "sim_core.hpp"

namespace { constexpr double HARD_TURN_DEG = 5.0; } // GR-093: less than this is only a correction.

double Simulation::altitude_of(const Entity& e) { return e.vertical.altitude_m.value_or(0.0); }

// GR-093: an ordinary turn costs no speed. It is made with the throttle setting that the speed needs.
double Simulation::ordinary_turn_g(const Entity& e) const {
    const auto& p = e.flight.spec.performance;
    const double altitude = altitude_of(e);
    const bool afterburner = e.speed_kts > e.flight.spec.bands[game_flight::band_index(altitude)].military + 0.5;
    const double hills = e.low.where == game_low_flight::Where::Hills ? 1.0 + 0.6 * game_low_flight::HILLS_MANEUVER : p.most_g;
    return turn_kept(e, std::min({p.ordinary_g, hills, game_flight::sustained_g(p, afterburner, e.flight.mass_kg(), e.speed_kts, altitude)}));
}

double Simulation::flight_turn_rate(const Entity& e) const {
    if (e.flight.spec.performance.fitted()) return game_flight::turn_deg_per_sec(e.flight.spec.performance, ordinary_turn_g(e), e.speed_kts);
    auto spec = e.flight.spec;
    if (e.low.where == game_low_flight::Where::Hills && !spec.rotary()) spec.maneuver = std::min(spec.maneuver, game_low_flight::HILLS_MANEUVER);
    return game_flight::turn_rate_deg_per_sec(game_flight::load_factor(spec), e.speed_kts);
}

double Simulation::turn_radius_nm(const Entity& e) const { return game_flight::turn_radius_nm(flight_turn_rate(e), e.speed_kts); }

// Throwing off a missile (GR-048). A drone needs its link for that.
bool Simulation::steers_clear(const Entity& e) const { return e.throws_off_missile(sim_time) && (!e.unmanned.fitted || e.unmanned.link); }

// GR-093: as hard as the wing and the airframe allow, on full power. It bleeds speed, down to about
// where the sustained turn is best; then only as hard as the engines can keep up. Returns its fuel use.
double Simulation::turn_hard(Entity& e, double course_deg, double dt_sec) {
    namespace flying = game_flight;
    const auto& p = e.flight.spec.performance;
    const double altitude = altitude_of(e), mass = e.flight.mass_kg();
    const double hardest = flying::hardest_g(p, mass, e.speed_kts, altitude);
    const double g = turn_kept(e, flying::has_speed_to_lose(p, mass, e.speed_kts, altitude) ? hardest : flying::sustained_g(p, true, mass, e.speed_kts, altitude));
    const double burned = flying::full_power_nm_h(e.flight.spec, true, e.speed_kts, altitude);
    e.heading_deg = flying::turn_towards(e.heading_deg, course_deg, flying::turn_deg_per_sec(p, g, e.speed_kts) * dt_sec);
    const double change = std::min(flying::speed_change_kts(p, true, g, mass, e.speed_kts, altitude), flying::acceleration_kts(e.flight.spec));
    e.speed_kts = std::clamp(e.speed_kts + change * dt_sec, std::min(minimum_kts(e), e.speed_kts), std::max(e.speed_kts, speed_limit_kts(e)));
    return burned;
}

// GR-049: turning, speed and fuel over time.
void Simulation::handle_aircraft(Entity& e, double dt_sec) {
    auto& f = e.flight;
    mind_fuel(e);
    mind_damage(e);
    const double heading_before = e.heading_deg;
    const bool fights = mind_dogfight(e); // GR-094: then he leaves his orders for a while.
    trade_height(e, fights, dt_sec);
    const auto bombing = fights || steers_clear(e) ? std::nullopt : mind_bombs(e);
    if (f.returning_to && !fights && !steers_clear(e)) fly_home(e);
    if (f.refuel_from && fights) f.refuel_since_sec = -1.0;
    else if (f.refuel_from) refuel(e);
    const double most = speed_limit_kts(e), least = std::min(most, minimum_kts(e));
    const double wanted = std::clamp(fights ? e.dogfight.plan.speed_kts : e.ordered_speed_kts.value_or(e.speed_kts), least, most);
    const auto course = fights ? std::optional(e.dogfight.plan.course_deg) : bombing ? bombing : e.ordered_heading_deg;
    // Who throws off a missile, or somebody on his tail, turns as hard as it can.
    const bool hard = f.spec.performance.fitted() && (fights ? e.dogfight.plan.hard : steers_clear(e)) && course &&
        std::abs(std::remainder(*course - e.heading_deg, 360.0)) > HARD_TURN_DEG;
    if (hard) f.fuel_nm -= turn_hard(e, *course, dt_sec) * dt_sec / 3600.0;
    else {
        const double step = game_flight::acceleration_kts(f.spec) * dt_sec;
        e.speed_kts += std::clamp(wanted - e.speed_kts, -step, step);
        if (course) e.heading_deg = game_flight::turn_towards(e.heading_deg, *course, flight_turn_rate(e) * dt_sec);
        f.fuel_nm -= game_flight::burn_per_hour(f.spec, e.speed_kts, altitude_of(e)) * dt_sec / 3600.0;
    }
    if (dt_sec > 0.0) e.dogfight.turn_deg_per_sec = std::remainder(e.heading_deg - heading_before, 360.0) / dt_sec;
    if (fights) mind_gun(e);
    mind_gunners(e);
    if (f.refuel_since_sec >= 0.0) take_fuel(e);
    if (f.tanks > 0 && f.fuel_nm <= f.spec.range_nm) {
        f.tanks = 0;
        tell_damage(e, "FUEL", "drop tanks empty and dropped");
    }
    if (f.fuel_nm > 0.0) return;
    e.alive = false;
    e.dp = 0;
    tell_damage(e, "FUEL", "out of fuel — AIRCRAFT LOST!");
}

int Simulation::aboard_count(uint32_t host_id) const {
    return static_cast<int>(std::count_if(aboard.begin(), aboard.end(), [&](const Stowed& s) { return s.host_id == host_id; }));
}

// Whether this ship or base can take the aircraft now.
bool Simulation::can_land(const Entity& e, const Entity& host) const {
    if (host.side != e.side || host.id == e.id || host.air_operations_out() || !host.host.takes(e.flight.spec)) return false;
    if (game_air_operations::needs_wind(host.host.way_down(e.flight.spec)) && best_deck_wind(host) < game_air_operations::DECK_WIND_KTS) return false;
    int coming = aboard_count(host.id);
    for (const auto& other : entities) if (other.alive && other.id != e.id && other.flight.returning_to == host.id) ++coming;
    return coming < host.host.capacity;
}

double Simulation::deck_wind_at(double course_deg, double speed_kts) const {
    return game_air_operations::deck_wind_kts(course_deg, speed_kts, wind_from_deg.value_or(0.0), wind_from_deg ? wind_kts : 0.0);
}

double Simulation::deck_wind(const Entity& ship) const { return deck_wind_at(ship.heading_deg, ship.astern ? -ship.speed_kts : ship.speed_kts); }

// Heading into it as fast as she goes; one that cannot steer has only the course she is on.
double Simulation::best_deck_wind(const Entity& ship) const {
    return deck_wind_at(can_turn_for_flying(ship) ? into_wind(ship) : ship.heading_deg, speed_limit_kts(ship, false));
}

double Simulation::into_wind(const Entity& ship) const { return wind_from_deg && wind_kts > 0.0 ? *wind_from_deg : ship.ordered_heading_deg.value_or(ship.heading_deg); }

bool Simulation::can_turn_for_flying(const Entity& ship) { return !ship.damage.rudder_jammed && !ship.damage.rudder_disabled && !ship.damage.bridge_out; }

// Somebody is about to leave by catapult or to land in the wires. The ship then leaves her
// course for as long as it takes; the course and speed that were ordered are kept.
void Simulation::mind_flight_deck(Entity& ship) {
    namespace air = game_air_operations;
    auto& host = ship.host;
    if (!host.catapults && !host.arresting_gear) return;
    const bool was = ship.flying_course_deg >= 0.0;
    const auto stop = [&] {
        ship.flying_course_deg = -1.0;
        if (was) tell_damage(ship, "FLIGHT", "flying done, back to the ordered course and speed");
    };
    if (sim_time < ship.next_deck_sec) return;
    ship.next_deck_sec = sim_time + 2.0;
    if (ship.air_operations_out() || !ship.handles_as_ship()) { stop(); return; }
    bool wanted = std::any_of(aboard.begin(), aboard.end(), [&](const Stowed& s) {
        return s.host_id == ship.id && s.work.status == air::Status::Launching && !s.held && host.way_up(s.unit.flight.spec) == air::Way::Catapult; });
    wanted = wanted || std::any_of(entities.begin(), entities.end(), [&](const Entity& e) {
        return e.alive && e.flight.returning_to == ship.id && host.way_down(e.flight.spec) == air::Way::Wire &&
            distance(e, ship) <= std::max(air::TURN_FOR_LANDING_NM, e.speed_kts * air::TURN_FOR_LANDING_SEC / 3600.0); });
    if (!wanted) { stop(); return; }
    const double limit = speed_limit_kts(ship), own = std::min(limit, std::max(ship.ordered_speed_kts.value_or(ship.speed_kts), 0.0));
    double course = ship.ordered_heading_deg.value_or(ship.heading_deg), speed = own;
    // Her own course may do.
    if (deck_wind_at(course, speed) < air::DECK_WIND_KTS + 1.0) {
        if (deck_wind_at(course, limit) >= air::DECK_WIND_KTS + 1.0) speed = air::DECK_WIND_KTS + 1.0 - deck_wind_at(course, 0.0);
        else {
            course = into_wind(ship);
            speed = std::min(limit, std::max(own, air::DECK_WIND_KTS + 1.0 - deck_wind_at(course, 0.0)));
        }
    }
    // Not onto the shore, and nobody shot at or damaged turns for it.
    if (!can_turn_for_flying(ship) || ship.steers_evasively() || ship.ramming_id || ship.helm == HelmMode::CrashStop ||
        room_nm(ship, course, air::SEA_ROOM_NM) < air::SEA_ROOM_NM) { stop(); return; }
    if (!was) { // What she goes back to.
        if (!ship.ordered_heading_deg) ship.ordered_heading_deg = ship.heading_deg;
        if (!ship.ordered_speed_kts) ship.ordered_speed_kts = ship.astern ? -ship.speed_kts : ship.speed_kts;
    }
    ship.flying_course_deg = course;
    ship.flying_speed_kts = speed;
    if (!was) tell_damage(ship, "FLIGHT", "steers for flying: course " + std::to_string(std::lround(course) % 360) + ", " + std::to_string(std::lround(speed)) + " kt");
}

// Home while the fuel lasts for it, else the nearest.
const Entity* Simulation::choose_base(const Entity& e) const {
    const Entity* best = nullptr;
    for (const auto& host : entities) {
        if (!can_land(e, host)) continue;
        const double range = distance(e, host);
        if (host.id == e.flight.home_id && range < e.flight.fuel_nm) return &host;
        if (!best || range < distance(e, *best)) best = &host;
    }
    return best;
}

void Simulation::mind_fuel(Entity& e) {
    namespace flying = game_flight;
    auto& f = e.flight;
    if (sim_time < f.next_check_sec) return;
    f.next_check_sec = sim_time + 5.0;
    const Entity* aim = f.returning_to ? find_by_id(f.returning_to) : nullptr;
    if (!aim || !can_land(e, *aim)) aim = choose_base(e);
    f.nearest_base = aim ? aim->id : 0;
    f.to_home_nm = aim ? distance(e, *aim) : -1.0;
    const auto now = aim ? flying::judge(f) : f.fuel_nm < 2.0 * f.reserve_nm() ? flying::Fuel::Unreachable : flying::Fuel::Enough;
    if (now == flying::Fuel::Bingo && !f.returning_to && !f.refuel_from && !f.override_bingo) return_to(e, *aim, "BINGO fuel, returning to ");
    if (now > f.told) {
        const long left = std::lround(f.hours_left(e.speed_kts, altitude_of(e)) * 60.0);
        if (now == flying::Fuel::Joker) tell_damage(e, "FUEL", "joker: must turn back soon");
        else if (now == flying::Fuel::Bingo && f.override_bingo) tell_damage(e, "FUEL", "BINGO, goes on as ordered; fuel for " + std::to_string(left) + " min");
        else if (now == flying::Fuel::Unreachable)
            tell_damage(e, "FUEL", std::string(aim ? "too little fuel to reach a base" : "fuel is low and no base can take it") + "; " + std::to_string(left) + " min left");
        // Even so it heads for the nearest: a ship may come to meet it.
        if (now == flying::Fuel::Unreachable && aim && !f.returning_to && !f.refuel_from && !f.override_bingo) return_to(e, *aim, "heading for ");
    }
    f.told = now;
}

// GR-107: the share of its damage points that shells have taken from an aircraft.
double Simulation::lost_share(const Entity& aircraft) { return aircraft.max_dp > 0 ? std::clamp(aircraft.dogfight.shell_damage / aircraft.max_dp, 0.0, 1.0) : 0.0; }

// What a damaged aircraft can still do of a turn.
double Simulation::turn_kept(const Entity& e, double g) const { return 1.0 + (g - 1.0) * (1.0 - dogfights.turn_lost * lost_share(e)); }

// Badly damaged it goes home by itself, as it does when fuel is low. An order from the player ends that.
void Simulation::mind_damage(Entity& e) {
    auto& f = e.flight;
    if (e.dogfight.shell_damage <= 0.0 || f.returning_to || e.dogfight.goes_on_damaged || lost_share(e) < dogfights.goes_home_from) return;
    if (const Entity* host = choose_base(e)) return_to(e, *host, "badly damaged, returning to ");
    else e.dogfight.goes_on_damaged = true;
}

void Simulation::return_to(Entity& e, const Entity& host, const char* why) {
    e.route.clear(); e.following.clear(); e.ramming_id = 0;
    e.route_hold_until_sec = -1.0; e.route_resume_kts.reset();
    e.flight.returning_to = host.id;
    e.flight.refuel_from = 0; e.flight.refuel_since_sec = -1.0;
    tell_damage(e, "FLIGHT", std::string(why) + host.name);
    if (e.unmanned.waiting) { e.unmanned.waiting.reset(); e.unmanned.direct_at_sec = -1.0; }
    const double risk = game_air_operations::crash_chance(sea_state, safe_sea_state(host, e.flight.spec, true));
    if (risk > 0.0) tell_damage(e, "FLIGHT", "sea state " + std::to_string(sea_state) + ": " + std::to_string(std::lround(risk * 100.0)) + "% risk of a crash on landing");
}

// A new course, route or unit to follow ends the return, and the pilot is not asked again.
void Simulation::stop_returning(Entity& e) {
    if (e.flight.refuel_from) {
        e.flight.refuel_from = 0; e.flight.refuel_since_sec = -1.0;
        e.flight.override_bingo = e.flight.told >= game_flight::Fuel::Bingo;
        tell_damage(e, "FLIGHT", "refuelling broken off by order");
    }
    if (!e.flight.returning_to) return;
    e.flight.returning_to = 0;
    e.flight.override_bingo = e.flight.told >= game_flight::Fuel::Bingo;
    e.dogfight.goes_on_damaged = lost_share(e) >= dogfights.goes_home_from; // Asked again only if it is hit again.
    tell_damage(e, "FLIGHT", "return broken off by order");
}

bool Simulation::can_give_fuel(const Entity& e, const Entity& ship) {
    if (ship.flight.gear) // GR-056: a tanker aircraft.
        return ship.id != e.id && ship.side == e.side && ship.alive && (ship.flight.gear & e.flight.spec.takes_fuel) && !ship.flight.refuel_from &&
            game_flight::to_give_nm(ship.flight) > 0.0;
    return e.flight.spec.refuel_from_ships && ship.id != e.id && ship.side == e.side && ship.alive && ship.contact_type == "surface" && !ship.land_base && !ship.is_missile &&
        !ship.unmanned.fitted && !ship.damage.power_out && !ship.damage.abandoned() && !ship.massive_damage();
}

// Comes alongside, keeps the ship's course and speed, and fills up through a hose.
void Simulation::refuel(Entity& e) {
    namespace flying = game_flight;
    auto& f = e.flight;
    const auto let_go = [&] { f.refuel_since_sec = -1.0; };
    const Entity* ship = find_by_id(f.refuel_from);
    if (!ship || !can_give_fuel(e, *ship)) {
        f.refuel_from = 0; let_go();
        tell_damage(e, "FLIGHT", ship && ship->flight.gear && ship->alive ? std::string(ship->name) + " has no more fuel to give, holding course" : "it can no longer get fuel there, holding course");
        return;
    }
    if (steers_clear(e)) { let_go(); return; }
    const bool taken = std::any_of(entities.begin(), entities.end(), [&](const Entity& other) {
        return other.alive && other.id != e.id && other.flight.refuel_from == ship->id && other.flight.refuel_since_sec >= 0.0; });
    const bool tanker = ship->flight.gear != 0;
    const auto& band = f.spec.bands[flying::band_index(altitude_of(e))];
    const auto each_hour = geo::along(ship->course_made_good_deg(), ship->speed_kts);
    const auto helm = game_follow::steer(e.lon, e.lat, e.heading_deg,
        {ship->lon, ship->lat, each_hour.east, each_hour.north},
        taken ? (tanker ? 1.0 : flying::REFUEL_WAIT_NM) : flying::REFUEL_BESIDE_NM, game_follow::AIRCRAFT_CLOSING_SEC,
        tanker ? std::min(band.military, std::max(band.cruise, ship->speed_kts + (distance(e, *ship) > 5.0 ? 120.0 : 40.0))) : band.cruise);
    e.ordered_heading_deg = helm.course_deg;
    e.ordered_speed_kts = helm.speed_kts;
    const double range = distance(e, *ship);
    const double reach = tanker ? flying::TANKER_REACH_NM : flying::REFUEL_REACH_NM;
    if ((tanker || range <= 3.0) && e.vertical_limits.controllable)
        e.vertical.ordered_elevation_m = tanker ? std::min(altitude_of(*ship), e.vertical_limits.max_elevation_m) : flying::REFUEL_HEIGHT_M;
    const bool level = tanker ? std::abs(altitude_of(e) - altitude_of(*ship)) <= flying::TANKER_HEIGHT_M : altitude_of(e) <= flying::REFUEL_HEIGHT_M + 20.0;
    const bool beside = !taken && range <= reach && level &&
        std::abs(e.speed_kts - ship->speed_kts) <= (tanker ? flying::TANKER_SPEED_KTS : flying::REFUEL_SPEED_KTS);
    if (f.refuel_since_sec < 0.0) {
        if (!beside) return;
        f.refuel_since_sec = sim_time; f.refuel_began_nm = f.fuel_nm;
        std::tie(f.refuel_hookup_sec, f.refuel_fill_sec) = tanker ? flying::tanker_times(f.spec.size, ship->flight.gear) : std::pair(0.0, flying::REFUEL_SEC);
        tell_damage(e, "FLIGHT", std::string("takes fuel from ") + ship->name + ", " + std::to_string(std::lround((f.refuel_hookup_sec + f.refuel_fill_sec) / 60.0)) + " min");
        return;
    }
    if (range > 2.0 * reach) {
        let_go();
        tell_damage(e, "FLIGHT", "hose let go, comes alongside again");
        return;
    }
    if (sim_time < f.refuel_since_sec + f.refuel_hookup_sec + f.refuel_fill_sec) return;
    take_fuel(e);
    f.refuel_from = 0; let_go();
    f.override_bingo = false; f.told = flying::Fuel::Enough; f.next_check_sec = 0.0;
    e.following.assign(1, ship->id); e.follow_nm = 1.0; e.station = Station::AnySide;
    if (!tanker && e.vertical_limits.controllable) e.vertical.ordered_elevation_m = std::min(300.0, e.vertical_limits.max_elevation_m);
    tell_damage(e, "FLIGHT", std::string("tanks full, stays with ") + ship->name);
}

// By weight: a mile's worth for a fighter is less than one for the tanker.
void Simulation::take_fuel(Entity& e) {
    auto& f = e.flight;
    if (sim_time < f.refuel_since_sec + f.refuel_hookup_sec) return;
    const double full = game_flight::refuelled_nm(f, sim_time);
    Entity* from = find_by_id(f.refuel_from);
    if (from && from->flight.gear) {
        const double worth = f.spec.kg_per_nm / from->flight.spec.kg_per_nm;
        const double taken = std::min(std::max(0.0, full - f.fuel_nm), game_flight::to_give_nm(from->flight) / worth);
        from->flight.fuel_nm -= taken * worth;
        f.fuel_nm += taken;
    } else f.fuel_nm = std::max(f.fuel_nm, full);
}

int Simulation::safe_sea_state(const Entity& host, const game_flight::Spec& aircraft, bool landing) {
    return game_air_operations::safe_sea_state(host.host, host.land_base ? 'A' : host.size_letter(), landing, aircraft, host.speed_kts);
}

void Simulation::fly_home(Entity& e) {
    namespace flying = game_flight;
    auto& f = e.flight;
    const Entity* host = find_by_id(f.returning_to);
    if (!host || !can_land(e, *host)) {
        host = choose_base(e);
        f.returning_to = 0;
        if (!host) { tell_damage(e, "FLIGHT", "has nowhere to land, holding course"); f.override_bingo = true; return; }
        return_to(e, *host, "diverts to ");
    }
    const double range = distance(e, *host), altitude = altitude_of(e);
    e.ordered_heading_deg = heading_to(e, host->lon, host->lat);
    const auto& band = f.spec.bands[flying::band_index(altitude)];
    const double landing_kts = std::max({f.spec.minimum_kts * 1.1, game_air_operations::ROLLING_KTS * f.spec.bands[0].military,
        std::min(host->speed_kts + 20.0, band.cruise)});
    const double low = f.spec.rotary() ? 60.0 : 150.0;
    // Room to come down and slow down in.
    const double descent = std::max(0.0, altitude - low) / std::max(1.0, e.vertical_limits.descent_mps) / 3600.0 * band.cruise;
    const double braking = std::max(0.0, e.speed_kts - landing_kts) / flying::acceleration_kts(f.spec) / 3600.0 * (e.speed_kts + landing_kts) / 2.0;
    if (e.vertical_limits.controllable) {
        if (range <= descent * 1.3 + 3.0) e.vertical.ordered_elevation_m = low;
        else if (f.spec.engine == flying::Engine::Jet && altitude < flying::MEDIUM_M && range > 40.0) // Down low it burns twice as much.
            e.vertical.ordered_elevation_m = std::min(8000.0, e.vertical_limits.max_elevation_m);
    }
    e.ordered_speed_kts = range <= braking * 1.3 + 1.0 ? landing_kts : band.cruise;
    if (range > std::max(0.3, turn_radius_nm(e)) || altitude > low + 100.0 || e.speed_kts > landing_kts * 1.3) return;
    auto& deck = find_by_id(host->id)->host;
    const auto way = deck.way_down(f.spec);
    deck.landing_until_sec = sim_time + 2.0;
    // It goes round until the deck is clear and the wind is right.
    if (!deck.may_land(way, sim_time) || (game_air_operations::needs_wind(way) && deck_wind(*host) < game_air_operations::DECK_WIND_KTS)) return;
    deck.lands(way, sim_time);
    const double risk = game_air_operations::crash_chance(sea_state, safe_sea_state(*host, f.spec, true));
    if (risk > 0.0 && damage_die(e, 100) <= std::lround(risk * 100.0)) {
        e.alive = false; e.dp = 0;
        tell_damage(e, "FLIGHT", "crashed while landing in high seas — AIRCRAFT LOST!");
        return;
    }
    landed.emplace_back(e.id, host->id);
}

Simulation::Stowed* Simulation::find_aboard(uint32_t id) {
    for (auto& s : aboard) if (s.unit.id == id) return &s;
    return nullptr;
}

// Why it cannot leave at the moment, or nothing.
std::string Simulation::launch_refusal(const Stowed& s, const Entity& host) const {
    if (host.air_operations_out()) return "flying has stopped there";
    const auto way = host.host.way_up(s.unit.flight.spec);
    if (host.damage.fuel_purged && (!s.work.armed || s.work.fuel_done_sec >= 0.0)) return "the ship has no fuel or weapons left for it";
    if (way == game_air_operations::Way::None) return host.host.wrecked[0] || host.host.wrecked[1] || host.host.wrecked[2] ? "the flight deck is wrecked" : "it cannot leave from there";
    if (game_air_operations::needs_wind(way) && best_deck_wind(host) < game_air_operations::DECK_WIND_KTS)
        return "the ship cannot make 30 kt of wind over the deck, at most " + std::to_string(std::max(0L, static_cast<long>(best_deck_wind(host)))) + " kt";
    const double risk = game_air_operations::crash_chance(sea_state, safe_sea_state(host, s.unit.flight.spec, false));
    if (risk > 0.0 && !s.work.accept_risk) return "the sea is too high, " + std::to_string(std::lround(risk * 100.0)) + "% risk of a crash; order the launch at risk to go";
    if (s.unit.unmanned.fitted && !s.unit.unmanned.shore) {
        int minded = 0;
        for (const auto& e : entities) if (e.alive && e.unmanned.fitted && e.unmanned.controller_id == host.id) ++minded;
        if (minded >= game_unmanned::MAX_VEHICLES) return "its ship already controls four vehicles";
    }
    return {};
}

// Keeps as many aircraft at Ready 5 as the base is told to. Nobody waits longer than an
// hour, so the next is begun as long before the end of the watch as it takes to make ready.
void Simulation::keep_watch(const Entity& host) {
    namespace air = game_air_operations;
    const auto left = [&](const Stowed& s) { return s.work.minutes_left(sim_time, s.unit.load, s.unit.flight.spec); };
    // One that the player just stood down is the last to be asked again.
    const auto order = [&](const Stowed& s) { return std::pair(sim_time - s.work.stood_down_sec < air::READY_FOR_MIN * air::MINUTE, left(s)); };
    // Those on watch can come again after it, often sooner than one that is still to be armed.
    const auto again = [&](const Stowed& s) { return left(s) + (s.work.status == air::Status::Ready ? 0.0 : air::READY_FOR_MIN) +
        air::alert_min(s.unit.flight.spec.size, s.unit.flight.spec.rotary()) + air::READY_AFTER_ALERT_MIN; };
    for (;;) {
        Stowed* next = nullptr;
        double soonest_again = 1.0e9;
        std::vector<double> watch_ends; // In minutes from now.
        for (auto& s : aboard) {
            if (s.host_id != host.id || s.unit.flight.gear) continue; // A tanker does not stand watch.
            if (!s.work.prepare) { if (!next || order(s) < order(*next)) next = &s; }
            else if (!s.work.launch) soonest_again = std::min(soonest_again, again(s)), watch_ends.push_back(left(s) + (s.work.status == air::Status::Ready ? 0.0 : air::READY_FOR_MIN));
        }
        if (!next) return;
        std::sort(watch_ends.rbegin(), watch_ends.rend());
        const auto needed = static_cast<size_t>(host.host.keep_ready);
        if (watch_ends.size() >= needed && watch_ends[needed - 1] > left(*next) + 1.0) return;
        if (watch_ends.size() >= needed && soonest_again < left(*next)) return;
        next->work.begin(sim_time, next->unit.load, next->unit.flight.spec);
        next->work.watch = true;
    }
}

void Simulation::run_air_operations() {
    if (!aboard.empty()) for (const auto& e : entities) if (e.host.keep_ready > 0 && e.alive && !e.air_operations_out()) keep_watch(e);
    std::vector<uint32_t> gone;
    for (size_t i = 0; i < aboard.size(); ++i) {
        Stowed& s = aboard[i];
        Entity* host = find_by_id(s.host_id);
        if (!host || !host->alive) {
            tell_damage(s.unit, "FLIGHT", "lost aboard — AIRCRAFT LOST!");
            gone.push_back(s.unit.id);
            continue;
        }
        s.unit.lon = host->lon; s.unit.lat = host->lat;
        const auto before = s.work.status;
        if (host->air_operations_out()) continue; // Nobody works on it.
        if (host->damage.fuel_purged && (!s.work.armed || s.work.fuel_done_sec >= 0.0)) continue; // GR-061: nothing left to fuel or arm it with.
        const bool watch = s.work.watch;
        if (s.work.advance(sim_time, s.unit.flight.spec)) {
            if (!watch) tell_damage(s.unit, "FLIGHT", "waited an hour at Ready 5 and stood down");
        }
        if (s.work.status == game_air_operations::Status::Ready && before != s.work.status) tell_damage(s.unit, "FLIGHT", std::string(watch ? "takes over Ready 5 on " : "at Ready 5 on ") + host->name);
        if (s.work.status != game_air_operations::Status::Launching) continue;
        if (const auto why = launch_refusal(s, *host); !why.empty()) {
            if (!s.work.refused) tell_damage(s.unit, "FLIGHT", "cannot launch: " + why);
            s.work.refused = s.held = true;
            continue;
        }
        s.held = false;
        const auto way = host->host.way_up(s.unit.flight.spec);
        if (!host->host.may_leave(way, sim_time) || (game_air_operations::needs_wind(way) && deck_wind(*host) < game_air_operations::DECK_WIND_KTS)) continue;
        host->host.leaves(way, sim_time);
        const double risk = game_air_operations::crash_chance(sea_state, safe_sea_state(*host, s.unit.flight.spec, false));
        gone.push_back(s.unit.id);
        if (risk > 0.0 && damage_die(s.unit, 100) <= std::lround(risk * 100.0)) {
            tell_damage(s.unit, "FLIGHT", "crashed on leaving in high seas — AIRCRAFT LOST!");
            continue;
        }
        take_off(s, *host); // Adds to entities; host is not used after this.
    }
    std::erase_if(aboard, [&](const Stowed& s) { return std::find(gone.begin(), gone.end(), s.unit.id) != gone.end(); });
}

// GR-092. Aircraft that share a place around a ship take turns there.
namespace {
constexpr double PATROL_CHECK_SEC = 5.0;
constexpr double RELIEF_MARGIN_MIN = 5.0; // PROVISIONAL: for the deck, the climb and finding the place.
constexpr double PATROL_THERE_NM = 3.0;
}

void Simulation::take_patrol_station(Entity& e) {
    if (!e.patrol) return;
    e.route.clear(); e.route_hold_until_sec = -1.0; e.route_resume_kts.reset(); e.ramming_id = 0;
    e.left_station.reset();
    e.following.assign(1, e.patrol->guide);
    e.follow_nm = e.patrol->nm; e.station_deg = e.patrol->deg; e.station = e.patrol->station;
}

// Until it must turn back.
double Simulation::patrol_minutes_left(const Entity& e) {
    const auto& f = e.flight;
    const double altitude = e.vertical.ordered_elevation_m.value_or(altitude_of(e)); // It may still be climbing.
    const double burn = game_flight::burn_per_hour(f.spec, game_flight::LOITER_SPEED * f.spec.bands[game_flight::band_index(altitude)].cruise, altitude);
    return burn > 0.0 ? std::max(0.0, f.fuel_nm - std::max(0.0, f.to_home_nm) - f.reserve_nm()) / burn * 60.0 : 0.0;
}

void Simulation::run_air_patrols() {
    if (sim_time < next_patrol_sec) return;
    next_patrol_sec = sim_time + PATROL_CHECK_SEC;
    std::vector<std::pair<Side, Entity::AirPatrol>> patrols;
    const auto note = [&](const Entity& e) {
        if (e.alive && e.patrol && std::none_of(patrols.begin(), patrols.end(), [&](const auto& p) { return p.first == e.side && p.second.same_place(*e.patrol); }))
            patrols.emplace_back(e.side, *e.patrol);
    };
    for (const Entity& e : entities) note(e);
    for (const Stowed& s : aboard) note(s.unit);
    for (const auto& [side, patrol] : patrols) run_air_patrol(side, patrol);
}

void Simulation::run_air_patrol(Side side, const Entity::AirPatrol& patrol) {
    const auto takes_part = [&](const Entity& e) { return e.alive && e.side == side && e.patrol && e.patrol->same_place(patrol); };
    const Entity* guide = find_by_id(patrol.guide);
    if (!guide || !guide->alive || guide->damage.abandoned()) {
        for (Entity& e : entities) {
            if (!takes_part(e)) continue;
            e.patrol.reset();
            if (e.flight.returning_to) continue;
            tell_damage(e, "FLIGHT", "the ship it patrolled around is lost");
            if (const Entity* host = choose_base(e)) return_to(e, *host, "returning to ");
        }
        for (Stowed& s : aboard) if (takes_part(s.unit)) { s.unit.patrol.reset(); if (s.work.launch) s.work.stand_down(); }
        return;
    }
    const auto place = game_follow::station({guide->lon, guide->lat, 0.0, 0.0, guide->heading_deg}, patrol.nm, patrol.deg, patrol.station == Station::Relative);
    std::vector<Entity*> up;
    for (Entity& e : entities) {
        if (!takes_part(e) || e.flight.returning_to) continue;
        const auto stores = [](const WeaponInventoryItem& w) { return w.category != WeaponInventoryCategory::Gun && w.max_quantity > 0; };
        const bool armed = std::any_of(e.weapon_inventory.begin(), e.weapon_inventory.end(), stores);
        const bool spent = armed && std::none_of(e.weapon_inventory.begin(), e.weapon_inventory.end(), [&](const auto& w) { return stores(w) && w.quantity > 0; });
        if (const Entity* host = spent ? choose_base(e) : nullptr) { return_to(e, *host, "no weapons left, returning to "); continue; }
        // After refuelling, or when it lost its place. One that evades comes back by itself.
        if (!e.flight.refuel_from && !e.computer_commanded && !e.left_station && !steers_clear(e) && (e.following.size() != 1 || e.following.front() != patrol.guide)) take_patrol_station(e);
        up.push_back(&e);
    }
    // Enough there already: those with the least fuel go home.
    std::vector<Entity*> there;
    for (Entity* e : up) if (geo::distance(place, *e) <= std::max(PATROL_THERE_NM, 2.5 * turn_radius_nm(*e))) there.push_back(e);
    std::sort(there.begin(), there.end(), [](const Entity* a, const Entity* b) {
        const double left_a = patrol_minutes_left(*a), left_b = patrol_minutes_left(*b);
        return left_a != left_b ? left_a > left_b : a->id < b->id; });
    for (size_t i = static_cast<size_t>(patrol.count); i < there.size(); ++i)
        if (const Entity* host = choose_base(*there[i])) { return_to(*there[i], *host, "relieved on patrol, returning to "); std::erase(up, there[i]); }
    // The next ones leave in time to be there before somebody has to turn back: the one that must go
    // first is relieved by the one that can come first, the second by the second, and so on.
    std::vector<double> stays(static_cast<size_t>(patrol.count), 0.0); // Zero: a place with nobody.
    for (const Entity* e : up) stays.push_back(patrol_minutes_left(*e));
    std::sort(stays.rbegin(), stays.rend());
    stays.resize(static_cast<size_t>(patrol.count));
    std::reverse(stays.begin(), stays.end());
    const auto coming = static_cast<size_t>(std::count_if(aboard.begin(), aboard.end(), [&](const Stowed& s) { return takes_part(s.unit) && s.work.launch && !s.held; }));
    std::vector<std::pair<double, Stowed*>> reliefs; // Minutes until it can be there.
    for (Stowed& s : aboard) {
        const Entity* host = takes_part(s.unit) && !s.work.launch ? find_by_id(s.host_id) : nullptr;
        if (!host || !host->alive || !launch_refusal(s, *host).empty()) continue;
        const auto& spec = s.unit.flight.spec;
        // One at Ready 5 can leave at once. When its hour is up it needs a new alert: better a little early then.
        double ready = s.work.minutes_left(sim_time, s.unit.load, spec);
        if (s.work.status == game_air_operations::Status::Ready)
            ready = ready > 2.0 * PATROL_CHECK_SEC / 60.0 ? 0.0 : game_air_operations::alert_min(spec.size, spec.rotary()) + game_air_operations::READY_AFTER_ALERT_MIN;
        const double way = geo::distance(place, *host) / std::max(1.0, spec.bands[0].cruise) * 60.0;
        reliefs.emplace_back(ready + way, &s);
    }
    std::sort(reliefs.begin(), reliefs.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second->unit.id < b.second->unit.id; });
    for (size_t i = coming; i < stays.size() && i - coming < reliefs.size(); ++i) {
        const auto [minutes, next] = reliefs[i - coming];
        if (stays[i] > minutes + RELIEF_MARGIN_MIN) continue;
        next->work.launch = true;
        next->work.watch = next->work.refused = next->work.accept_risk = false;
        next->work.begin(sim_time, next->unit.load, next->unit.flight.spec);
        tell_damage(next->unit, "FLIGHT", "is next on patrol around " + std::string(guide->name));
    }
}

// Leaves slow and low, climbs out and circles near by until it is told where to go.
void Simulation::take_off(const Stowed& s, const Entity& host) {
    namespace flying = game_flight;
    Entity e = s.unit;
    const auto& spec = e.flight.spec;
    const std::string from = host.name;
    e.heading_deg = host.land_base ? 0.0 : host.heading_deg;
    e.ordered_heading_deg = e.heading_deg;
    e.speed_kts = std::max({spec.minimum_kts * 1.1, game_air_operations::ROLLING_KTS * spec.bands[0].military});
    e.vertical.altitude_m = spec.rotary() ? 60.0 : 150.0;
    const double climb_to = spec.rotary() ? 300.0 : spec.engine == flying::Engine::Jet ? 6000.0 : 3000.0;
    e.vertical.ordered_elevation_m = std::min(climb_to, e.vertical_limits.max_elevation_m);
    e.ordered_speed_kts = spec.bands[0].cruise;
    const double out = spec.rotary() ? 2.0 : 6.0;
    Entity::RoutePoint hold;
    geo::put(hold, geo::ahead(host, e.heading_deg, out));
    hold.orders.hold_min = 600;
    e.route.assign(1, hold);
    e.route_loop = false; e.route_hold_until_sec = -1.0;
    e.low = {}; e.low.departing = true;
    e.flight.returning_to = 0; e.flight.override_bingo = false; e.flight.told = flying::Fuel::Enough; e.flight.next_check_sec = 0.0;
    if (e.unmanned.fitted) {
        if (!e.unmanned.shore) e.unmanned.controller_id = host.id;
        e.unmanned.direct = e.unmanned.shore; e.unmanned.direct_at_sec = -1.0; e.unmanned.waiting.reset();
        e.unmanned.home_x = host.lon; e.unmanned.home_y = host.lat; e.unmanned.next_check_sec = 0.0;
    }
    follow_orders(e);
    if (e.patrol) { // GR-092: at the height of the one that is there.
        for (const auto& other : entities)
            if (other.alive && other.side == e.side && other.patrol && other.patrol->same_place(*e.patrol) && !other.flight.returning_to && other.vertical.ordered_elevation_m)
                e.vertical.ordered_elevation_m = std::min(*other.vertical.ordered_elevation_m, e.vertical_limits.max_elevation_m);
        take_patrol_station(e);
    }
    entities.push_back(std::move(e));
    tell_damage(entities.back(), "FLIGHT", "airborne from " + from);
}

// Aircraft that landed in this tick leave the plot; work on them begins.
void Simulation::recover_aircraft() {
    for (const auto& [id, host_id] : std::exchange(landed, {})) {
        const auto at = std::find_if(entities.begin(), entities.end(), [id = id](const Entity& e) { return e.id == id; });
        const Entity* host = find_by_id(host_id);
        if (at == entities.end() || !at->alive || !host) continue;
        Stowed s{std::move(*at), host_id, {}};
        entities.erase(at);
        host = find_by_id(host_id);
        Entity& e = s.unit;
        const auto& spec = e.flight.spec;
        const bool full = e.flight.fuel_nm >= 0.98 * spec.range_nm;
        if (!full) s.work.fuel_done_sec = sim_time + game_air_operations::fuel_min(spec.size) * game_air_operations::MINUTE;
        e.flight.fuel_nm = std::max(e.flight.fuel_nm, spec.range_nm); // Counted from the end of the work.
        e.flight.returning_to = 0; e.flight.home_id = host_id;
        e.route.clear(); e.following.clear();
        e.ordered_heading_deg.reset(); e.ordered_speed_kts.reset(); e.speed_kts = 0.0;
        if (const double lost = lost_share(e); lost > 0.0) { // GR-107: patched up before anything else is done with it.
            const double hours = lost * dogfights.repair_hours;
            s.work.fuel_done_sec = std::max(s.work.fuel_done_sec, sim_time) + hours * 3600.0;
            tell_damage(e, "FLIGHT", "damaged, repairs take " + std::to_string(std::max(1L, std::lround(hours))) + " h");
        }
        e.dogfight.shell_damage = 0.0; e.dogfight.goes_on_damaged = false;
        s.work.armed = !fired_anything(e);
        restock(e);
        s.work.status = s.work.fuel_done_sec < 0.0 ? game_air_operations::Status::Parked : game_air_operations::Status::Turnaround;
        tell_damage(e, "FLIGHT", std::string("landed on ") + host->name);
        aboard.push_back(std::move(s));
    }
}

bool Simulation::fired_anything(const Entity& e) {
    return std::any_of(e.weapon_inventory.begin(), e.weapon_inventory.end(), [](const WeaponInventoryItem& w) { return w.quantity < w.max_quantity; });
}

DepthBand Simulation::ground_at(geo::Place at) const {
    return land_heights ? land_heights->at(at.lat, at.lon) : DepthBand{};
}

// The coastline knows fjords and sounds that the heights call land.
bool Simulation::over_land(const Entity& e) const {
    return ground_at(geo::place(e)).to_m > 0.0 && (!coastline || coastline->is_land(e.lat, e.lon));
}

// 4.3: a helicopter hovers only at low altitude.
double Simulation::minimum_kts(const Entity& e) {
    const auto& spec = e.flight.spec;
    return spec.rotary() && altitude_of(e) > game_flight::LOW_M ? 0.4 * spec.bands[game_flight::band_index(altitude_of(e))].cruise : spec.minimum_kts;
}

bool Simulation::sees_the_ground(const Entity& e) const {
    const double visibility = sighting.visibility(sighting.is_night(sim_time, map_center_lat, map_center_lon), game_sensor_environment.rain, sim_time);
    return visibility >= game_low_flight::CLEAR_SIGHT_PCT || (visibility >= game_low_flight::NIGHT_VISION_PCT &&
        std::any_of(e.visual_sensors.begin(), e.visual_sensors.end(), [](const VisualSensorRuntime& v) { return v.night_vision; }));
}

// On its way in or out it flies as its base lays down, not by this rule.
bool Simulation::knows_the_way(Entity& e) const {
    const Entity* host = e.flight.returning_to ? find_by_id(e.flight.returning_to) : e.low.departing ? find_by_id(e.flight.home_id) : nullptr;
    if (host && distance(e, *host) <= (host->land_base ? game_low_flight::APPROACH_NM : game_low_flight::SHIP_APPROACH_NM)) return true;
    e.low.departing = false;
    return false;
}

// The height it needs for the ground here and on its course. Zero while the height it was
// ordered is enough, or will be enough for as long as it can still climb in time.
double Simulation::floor_ahead(const Entity& e, double ordered_m, double clearance_m) const {
    namespace low = game_low_flight;
    double needed = 0.0;
    for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) needed = std::max(needed, ground_at(geo::moved(e, {static_cast<double>(dx), static_cast<double>(dy)})).to_m);
    if (e.speed_kts > low::HOVER_KTS) {
        const double reach = e.speed_kts * low::AHEAD_SEC / 3600.0, step = std::max(low::AHEAD_STEP_NM, reach / low::AHEAD_STEPS);
        // It takes a while to begin the climb and to level off again.
        const auto& limits = e.vertical_limits;
        const double lost_nm = 1.0 + 1.2 * limits.climb_mps / limits.acceleration_mps2 * e.speed_kts / 3600.0;
        for (const double course : {e.heading_deg, e.ordered_heading_deg.value_or(e.heading_deg)})
            for (double nm = step; nm <= reach; nm += step) {
                const double climbed = limits.climb_mps * low::CLIMB_SHARE * std::max(0.0, nm - lost_nm) / e.speed_kts * 3600.0;
                const double ground = ground_at(geo::ahead(e, course, nm)).to_m;
                if (ground > needed && ground + clearance_m - climbed > ordered_m) needed = ground;
            }
    }
    return needed > 0.0 ? needed + clearance_m : 0.0;
}

// Looks at the ground, and holds the aircraft above it whatever height was ordered.
void Simulation::fly_over_ground(Entity& e, double dt_sec) {
    namespace low = game_low_flight;
    auto& s = e.low;
    const double wanted = e.vertical.ordered_elevation_m.value_or(altitude_of(e));
    if (sim_time >= s.next_look_sec) {
        s.next_look_sec = sim_time + low::LOOK_SEC;
        const bool land = over_land(e), known = knows_the_way(e);
        const auto ground = land ? ground_at(geo::place(e)) : DepthBand{};
        const bool sees = sees_the_ground(e), hugging = wanted <= low::OVER_LAND_M && sees;
        s.ground_m = ground.to_m;
        s.floor_m = known || !land_heights ? 0.0 : floor_ahead(e, wanted, hugging ? wanted : low::CLEARANCE_M);
        if (!land && e.speed_kts <= low::HOVER_KTS) s.floor_m = 0.0; // It stays where it is.
        if (s.floor_m > wanted + 1.0 && !hugging && s.told_for != wanted) {
            s.told_for = wanted;
            if (altitude_of(e) < s.floor_m) tell_damage(e, "FLIGHT", wanted <= low::OVER_LAND_M ? "cannot see the ground well enough to fly between the hills, stays above them" : "climbs over high ground, and comes down again after it");
        }
        const bool too_high = s.floor_m > e.vertical_limits.max_elevation_m;
        if (too_high && !s.told_too_high) tell_damage(e, "FLIGHT", "the mountains ahead are higher than it can fly: turn away");
        s.told_too_high = too_high;
        // No crew flies into what it can still pull up over.
        if (!known && altitude_of(e) < ground.from_m) {
            if (ground.from_m >= e.vertical_limits.max_elevation_m) return crash(e, "flew into a mountain");
            e.vertical.altitude_m = ground.from_m;
        }
        const auto where = known ? low::Where::No : land ? (hugging && (s.where == low::Where::Hills || altitude_of(e) - ground.to_m <= low::OVER_LAND_M) ? low::Where::Hills : low::Where::No)
            : altitude_of(e) <= low::OVER_SEA_M + 0.5 ? low::Where::Sea : low::Where::No;
        if (where == low::Where::No || s.where == low::Where::No) {
            s.since_sec = sim_time; s.next_throw_sec = sim_time + low::THROW_SEC;
            s.turned = {}; s.told_risk = where != low::Where::No && s.told_risk;
        }
        s.where = where;
    }
    s.turned[s.slot] += std::abs(std::remainder(e.heading_deg - s.last_heading_deg, 360.0));
    s.last_heading_deg = e.heading_deg;
    if (s.where != low::Where::No && !e.flight.spec.rotary()) {
        const double pct = s.pct(e.speed_kts, sim_time);
        if (pct > 0.0 && !s.told_risk) {
            s.told_risk = true;
            tell_damage(e, "FLIGHT", std::string(s.where == low::Where::Sea ? "very low over the sea" : "between the hills") + ": " + std::to_string(std::lround(pct)) + "% risk of a crash every 3 minutes");
        }
        if (sim_time >= s.next_throw_sec) {
            s.next_throw_sec = sim_time + low::THROW_SEC;
            s.slot = (s.slot + 1) % s.turned.size();
            s.turned[s.slot] = 0.0;
            if (game_radar_detection_roll(e.id, ++damage_rolls, 0x530000, sim_time) < low::chance_each_throw(pct))
                return crash(e, s.where == low::Where::Sea ? "flew into the sea" : "flew into the ground");
        }
    }
    if (s.floor_m <= wanted) return game_vertical_motion::advance(e.vertical, e.vertical_limits, units::knots_to_mps(e.speed_kts), dt_sec);
    const auto ordered = std::exchange(e.vertical.ordered_elevation_m, s.floor_m);
    game_vertical_motion::advance(e.vertical, e.vertical_limits, units::knots_to_mps(e.speed_kts), dt_sec);
    e.vertical.ordered_elevation_m = ordered.value_or(wanted);
}

void Simulation::crash(Entity& e, const char* how) {
    e.alive = false; e.dp = 0;
    tell_damage(e, "FLIGHT", std::string(how) + " — AIRCRAFT LOST!");
}
