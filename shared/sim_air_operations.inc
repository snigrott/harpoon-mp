// Part of class Simulation (sim_core.hpp): flying aircraft (GR-049), aircraft aboard
// (GR-050), missile flight (GR-051) and land bases (GR-052). The rules themselves are
// in game_flight.hpp, game_air_operations.hpp and game_missile_flight.hpp.

    static double altitude_of(const Entity& e) { return e.vertical.altitude_m.value_or(0.0); }
    static double flight_turn_rate(const Entity& e) {
        auto spec = e.flight.spec;
        if (e.low.where == game_low_flight::Where::Hills && !spec.rotary()) spec.maneuver = std::min(spec.maneuver, game_low_flight::HILLS_MANEUVER);
        return game_flight::turn_rate_deg_per_sec(game_flight::load_factor(spec), e.speed_kts);
    }
    static double turn_radius_nm(const Entity& e) { return game_flight::turn_radius_nm(flight_turn_rate(e), e.speed_kts); }

    void order_flight_speed(Entity& e, double knots, bool tell = true) {
        const double most = speed_limit_kts(e), least = std::min(most, minimum_kts(e));
        const double ordered = std::clamp(knots, least, most);
        if (e.ordered_speed_kts == ordered) return;
        e.ordered_speed_kts = ordered;
        if (!tell) return;
        if (knots < least - 0.5) tell_damage(e, "HELM", "flies no slower than " + std::to_string(std::lround(least)) + " kt");
        else if (knots > most + 0.5) tell_damage(e, "HELM", "flies no faster than " + std::to_string(std::lround(most)) + " kt at this height");
    }

    // Throwing off a missile (GR-048). A drone needs its link for that.
    bool steers_clear(const Entity& e) const { return e.throws_off_missile(sim_time) && (!e.unmanned.fitted || e.unmanned.link); }

    // GR-049: turning, speed and fuel over time.
    void handle_aircraft(Entity& e, double dt_sec) {
        auto& f = e.flight;
        mind_fuel(e);
        if (f.returning_to && !steers_clear(e)) fly_home(e);
        if (f.refuel_from) refuel(e);
        const double most = speed_limit_kts(e), least = std::min(most, minimum_kts(e));
        const double wanted = std::clamp(e.ordered_speed_kts.value_or(e.speed_kts), least, most);
        const double step = game_flight::acceleration_kts(f.spec) * dt_sec;
        e.speed_kts += std::clamp(wanted - e.speed_kts, -step, step);
        if (e.ordered_heading_deg)
            e.heading_deg = game_flight::turn_towards(e.heading_deg, *e.ordered_heading_deg, flight_turn_rate(e) * dt_sec);
        f.fuel_nm -= game_flight::burn_per_hour(f.spec, e.speed_kts, altitude_of(e)) * dt_sec / 3600.0;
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

    int aboard_count(uint32_t host_id) const {
        return static_cast<int>(std::count_if(aboard.begin(), aboard.end(), [&](const Stowed& s) { return s.host_id == host_id; }));
    }
    // Whether this ship or base can take the aircraft now.
    bool can_land(const Entity& e, const Entity& host) const {
        if (host.side != e.side || host.id == e.id || host.air_operations_out() || !host.host.takes(e.flight.spec)) return false;
        if (game_air_operations::needs_wind(host.host.way_down(e.flight.spec)) && best_deck_wind(host) < game_air_operations::DECK_WIND_KTS) return false;
        int coming = aboard_count(host.id);
        for (const auto& other : entities) if (other.alive && other.id != e.id && other.flight.returning_to == host.id) ++coming;
        return coming < host.host.capacity;
    }
    // ---- GR-057: wind over the deck ----

    double deck_wind_at(double course_deg, double speed_kts) const {
        return game_air_operations::deck_wind_kts(course_deg, speed_kts, wind_from_deg.value_or(0.0), wind_from_deg ? wind_kts : 0.0);
    }
    double deck_wind(const Entity& ship) const { return deck_wind_at(ship.heading_deg, ship.astern ? -ship.speed_kts : ship.speed_kts); }
    // Heading into it as fast as she goes; one that cannot steer has only the course she is on.
    double best_deck_wind(const Entity& ship) const {
        return deck_wind_at(can_turn_for_flying(ship) ? into_wind(ship) : ship.heading_deg, speed_limit_kts(ship, false));
    }
    double into_wind(const Entity& ship) const { return wind_from_deg && wind_kts > 0.0 ? *wind_from_deg : ship.ordered_heading_deg.value_or(ship.heading_deg); }
    static bool can_turn_for_flying(const Entity& ship) { return !ship.damage.rudder_jammed && !ship.damage.rudder_disabled && !ship.damage.bridge_out; }

    // Somebody is about to leave by catapult or to land in the wires. The ship then leaves her
    // course for as long as it takes; the course and speed that were ordered are kept.
    void mind_flight_deck(Entity& ship) {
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
    const Entity* choose_base(const Entity& e) const {
        const Entity* best = nullptr;
        for (const auto& host : entities) {
            if (!can_land(e, host)) continue;
            const double range = distance(e, host);
            if (host.id == e.flight.home_id && range < e.flight.fuel_nm) return &host;
            if (!best || range < distance(e, *best)) best = &host;
        }
        return best;
    }

    void mind_fuel(Entity& e) {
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

    void return_to(Entity& e, const Entity& host, const char* why) {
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
    void stop_returning(Entity& e) {
        if (e.flight.refuel_from) {
            e.flight.refuel_from = 0; e.flight.refuel_since_sec = -1.0;
            e.flight.override_bingo = e.flight.told >= game_flight::Fuel::Bingo;
            tell_damage(e, "FLIGHT", "refuelling broken off by order");
        }
        if (!e.flight.returning_to) return;
        e.flight.returning_to = 0;
        e.flight.override_bingo = e.flight.told >= game_flight::Fuel::Bingo;
        tell_damage(e, "FLIGHT", "return broken off by order");
    }

    // ---- GR-055: helicopters take fuel from ships ----

    static bool can_give_fuel(const Entity& e, const Entity& ship) {
        if (ship.flight.gear) // GR-056: a tanker aircraft.
            return ship.id != e.id && ship.side == e.side && ship.alive && (ship.flight.gear & e.flight.spec.takes_fuel) && !ship.flight.refuel_from &&
                game_flight::to_give_nm(ship.flight) > 0.0;
        return e.flight.spec.refuel_from_ships && ship.id != e.id && ship.side == e.side && ship.alive && ship.contact_type == "surface" && !ship.land_base && !ship.is_missile &&
            !ship.unmanned.fitted && !ship.damage.power_out && !ship.damage.abandoned() && !ship.massive_damage();
    }

    void order_refuel(Entity& e, const CommandPacket& cmd) {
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

    // Comes alongside, keeps the ship's course and speed, and fills up through a hose.
    void refuel(Entity& e) {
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
        const double course = ship->course_made_good_deg() * game_esm::rad;
        const auto helm = game_follow::steer(e.x_nm, e.y_nm, e.heading_deg,
            {ship->x_nm, ship->y_nm, std::sin(course) * ship->speed_kts, std::cos(course) * ship->speed_kts},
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
        e.following.assign(1, ship->id); e.follow_nm = 1.0;
        if (!tanker && e.vertical_limits.controllable) e.vertical.ordered_elevation_m = std::min(300.0, e.vertical_limits.max_elevation_m);
        tell_damage(e, "FLIGHT", std::string("tanks full, stays with ") + ship->name);
    }

    // By weight: a mile's worth for a fighter is less than one for the tanker.
    void take_fuel(Entity& e) {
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

    static int safe_sea_state(const Entity& host, const game_flight::Spec& aircraft, bool landing) {
        return game_air_operations::safe_sea_state(host.host, host.land_base ? 'A' : host.size_letter(), landing, aircraft, host.speed_kts);
    }

    void fly_home(Entity& e) {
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
        e.ordered_heading_deg = heading_to(e, host->x_nm, host->y_nm);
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

    // ---- GR-050: aircraft aboard ----

    struct Stowed {
        Entity unit; uint32_t host_id = 0; game_air_operations::Work work; bool held = false; // Held: something keeps it from leaving.
        bool on_deck() const { return work.status >= game_air_operations::Status::Alerting; } // PROVISIONAL: the others are in the hangar.
    };
    std::vector<Stowed> aboard;               // Not in entities: nothing can see or hit them there.
    std::map<uint32_t, Entity> as_loaded;     // For new stores.
    std::vector<std::pair<uint32_t, uint32_t>> landed; // During this tick: aircraft, host.

    Stowed* find_aboard(uint32_t id) {
        for (auto& s : aboard) if (s.unit.id == id) return &s;
        return nullptr;
    }

    static game_air_operations::Load load_of(const Entity& e) {
        using game_air_operations::Load;
        Load most = Load::None;
        double longest = 0.0;
        for (const auto& weapon : e.weapon_inventory) {
            if (weapon.max_quantity <= 0) continue;
            const Load load = weapon.role == "air_to_air" ? Load::AirToAir
                : weapon.category == WeaponInventoryCategory::Torpedo || weapon.role == "asw" ? Load::AntiSubmarine
                : weapon.category == WeaponInventoryCategory::Missile ? Load::Guided : Load::Unguided;
            const double time = game_air_operations::arm_min(load, e.flight.spec.size);
            if (time > longest) { longest = time; most = load; }
        }
        return most;
    }

    static void read_air_operations(Entity& e, const nlohmann::json& record, const nlohmann::json& attrs, const nlohmann::json& unit, bool starts_aboard) {
        if (e.land_base) {
            e.host.capacity = attrs.at("aircraft_capacity").get<int>();
            e.host.spots = attrs.at("helicopter_spots").get<int>();
            for (const auto& runway : record.at("runways_m")) e.host.runway_m = std::max(e.host.runway_m, runway.get<double>());
            e.host.keep_ready = 1;
        } else if (e.contact_type == "surface") e.host = game_air_operations::read_ship(record);
        if (unit.contains("ready_aircraft")) {
            e.host.keep_ready = unit.at("ready_aircraft").get<int>();
            if (!e.host.fitted() || e.host.keep_ready < 0 || e.host.keep_ready > e.host.capacity)
                throw std::runtime_error(std::string(e.name) + ": ready_aircraft must be from 0 to the number of aircraft it has room for");
        }
        if (e.contact_type == "air" && attrs.contains("flight")) {
            e.flight.spec = game_flight::read(attrs.at("flight"));
            const auto& body = record.value("characteristics", nlohmann::json::object());
            if (const double fuel = body.value("fuel_kg", 0.0); fuel > 0.0) e.flight.spec.kg_per_nm = fuel / e.flight.spec.range_nm;
            if ((e.flight.spec.takes_fuel || e.flight.spec.gives_fuel) && e.flight.spec.kg_per_nm <= 0.0)
                throw std::runtime_error(std::string(e.name) + ": refuelling in the air needs characteristics.fuel_kg");
            if (const uint8_t can = e.flight.spec.gives_fuel) e.flight.gear = can & game_flight::BOOM ? game_flight::BOOM : game_flight::DROGUE;
            if (unit.contains("refuelling_gear")) {
                e.flight.gear = game_flight::gear_named(unit.at("refuelling_gear").get<std::string>());
                if (!(e.flight.gear & e.flight.spec.gives_fuel)) throw std::runtime_error(std::string(e.name) + ": cannot be fitted with that refuelling_gear");
            }
            e.flight.home_id = unit.value("based_on", 0u);
            e.flight.tanks = unit.value("drop_tanks", 0);
            if (e.flight.tanks < 0 || e.flight.tanks > e.flight.spec.max_tanks) throw std::runtime_error(std::string(e.name) + ": carries at most " + std::to_string(e.flight.spec.max_tanks) + " drop tanks");
            const double percent = unit.value("fuel_pct", 100.0);
            if (!std::isfinite(percent) || percent <= 0.0 || percent > 100.0) throw std::runtime_error(std::string(e.name) + ": fuel_pct must be above 0 and at most 100");
            e.flight.fuel_nm = e.flight.capacity_nm() * percent / 100.0;
            if (!starts_aboard) e.speed_kts = std::max(e.speed_kts, std::min(e.flight.spec.minimum_kts, e.max_speed_kts));
        } else if (starts_aboard) throw std::runtime_error(std::string(e.name) + ": its record has no flight data, so it cannot start on deck");
        else for (const char* key : {"fuel_pct", "drop_tanks", "refuelling_gear"})
            if (unit.contains(key)) throw std::runtime_error(std::string(e.name) + ": " + key + " needs an aircraft with flight data");
    }

    // Checks who is based where once every unit is there.
    void settle_aircraft() {
        const auto check = [&](const Entity& e, bool on_deck) {
            const uint32_t id = e.flight.home_id;
            if (!id) return;
            const Entity* host = find_by_id(id);
            if (!host || host->side != e.side) throw std::runtime_error(std::string(e.name) + ": based_on must name a ship or base of its side");
            if (!host->host.takes(e.flight.spec)) throw std::runtime_error(std::string(e.name) + " cannot operate from " + host->name);
            if (on_deck && aboard_count(id) > host->host.capacity) throw std::runtime_error(std::string(host->name) + " has no room for all its aircraft");
        };
        for (const auto& e : entities) check(e, false);
        for (const auto& s : aboard) check(s.unit, true);
    }

    void order_aircraft(Side side, const CommandPacket& cmd) {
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
        Stowed* plane = find_aboard(cmd.controlled_id);
        if (!plane || plane->unit.side != side) return;
        auto& work = plane->work;
        if (cmd.air_order == AirOrder::StandDown) {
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

    // Why it cannot leave at the moment, or nothing.
    std::string launch_refusal(const Stowed& s, const Entity& host) const {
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
    void keep_watch(const Entity& host) {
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

    void run_air_operations() {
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
            s.unit.x_nm = host->x_nm; s.unit.y_nm = host->y_nm;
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

    // Leaves slow and low, climbs out and circles near by until it is told where to go.
    void take_off(const Stowed& s, const Entity& host) {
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
        Entity::RoutePoint hold{host.x_nm + std::sin(e.heading_deg * game_esm::rad) * out, host.y_nm + std::cos(e.heading_deg * game_esm::rad) * out, {}};
        hold.orders.hold_min = 600;
        e.route.assign(1, hold);
        e.route_loop = false; e.route_hold_until_sec = -1.0;
        e.low = {}; e.low.departing = true;
        e.flight.returning_to = 0; e.flight.override_bingo = false; e.flight.told = flying::Fuel::Enough; e.flight.next_check_sec = 0.0;
        if (e.unmanned.fitted) {
            if (!e.unmanned.shore) e.unmanned.controller_id = host.id;
            e.unmanned.direct = e.unmanned.shore; e.unmanned.direct_at_sec = -1.0; e.unmanned.waiting.reset();
            e.unmanned.home_x = host.x_nm; e.unmanned.home_y = host.y_nm; e.unmanned.next_check_sec = 0.0;
        }
        follow_orders(e);
        entities.push_back(std::move(e));
        tell_damage(entities.back(), "FLIGHT", "airborne from " + from);
    }

    // Aircraft that landed in this tick leave the plot; work on them begins.
    void recover_aircraft() {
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
            s.work.armed = !fired_anything(e);
            restock(e);
            s.work.status = full ? game_air_operations::Status::Parked : game_air_operations::Status::Turnaround;
            tell_damage(e, "FLIGHT", std::string("landed on ") + host->name);
            aboard.push_back(std::move(s));
        }
    }
    static bool fired_anything(const Entity& e) {
        return std::any_of(e.weapon_inventory.begin(), e.weapon_inventory.end(), [](const WeaponInventoryItem& w) { return w.quantity < w.max_quantity; });
    }
    // Ships and bases are taken to have stores enough.
    void restock(Entity& e) {
        const auto fresh = as_loaded.find(e.id);
        if (fresh == as_loaded.end()) return;
        const Entity& full = fresh->second;
        e.weapon_inventory = full.weapon_inventory;
        e.countermeasure_inventory = full.countermeasure_inventory;
        e.chaff_count = full.chaff_count;
        e.magazine_expenditures.clear();
        e.ammo = full.ammo; e.alt_ammo = full.alt_ammo; e.gun_ammo = full.gun_ammo;
    }

    // ---- GR-051: how missiles turn, and pop-up attacks ----

    // How close to a waypoint of its path (GR-047) a missile turns to the next. It flies over the
    // point, but one it can no longer turn onto counts as passed: it would circle it.
    static double waypoint_reach_nm(const Entity& e, double dt_sec) {
        const double step = e.speed_kts * dt_sec / 3600.0;
        if (e.missile_launch.path.empty()) return step;
        const double radius = game_flight::turn_radius_nm(game_missile_flight::turn_rate(e.speed_kts), e.speed_kts);
        const auto& [x, y] = e.missile_launch.path.front();
        const double range = std::hypot(x - e.x_nm, y - e.y_nm);
        if (range < 2.1 * radius && std::abs(std::remainder(heading_to(e, x, y) - e.heading_deg, 360.0)) > 90.0) return range + 0.01;
        return step;
    }

    // Climbs before the target and dives onto it. Meanwhile it is no sea-skimmer.
    void mind_popup(Entity& e, const Entity* target) {
        if (!e.popup) return;
        const auto& launch = e.missile_launch;
        const double left = target ? distance(e, *target)
            : launch.bearing_only || launch.aim_reached ? -1.0 : std::hypot(launch.aim_x_nm - e.x_nm, launch.aim_y_nm - e.y_nm);
        if (left < 0.0) return;
        namespace flight = game_missile_flight;
        // Far enough out to be up there when close defence opens fire.
        if (!e.popped && target && left <= flight::POPUP_NM + 1.0) {
            e.popped = true;
            e.vertical.ordered_elevation_m = std::max(flight::POPUP_ALTITUDE_M, altitude_of(e));
            log_event("POP-UP: #%u %s climbs %.1f nm from its target", e.id, e.name, left);
        } else if (e.popped && left <= flight::POPUP_DIVE_NM) e.vertical.ordered_elevation_m = 5.0;
    }

    // ---- GR-052: land bases ----

    // One throw for each hit: the part of the base it wrecks is the chance that the radar goes.
    void damage_base(Entity& base, int damage) {
        const bool was_out = (base.dp + damage) * 2 <= base.max_dp;
        if (!was_out && base.runways_out()) tell_damage(base, "DAMAGE", "no more flying: runways and hangars are wrecked");
        if (base.radars.empty() || damage_die(base, 100) > std::lround(200.0 * damage / std::max(1, base.max_dp))) return;
        base.radars.clear();
        sensors_changed(base);
        tell_damage(base, "DAMAGE", "radar destroyed");
    }

    // Everybody has a map. Sensors add nothing to what it shows of a base.
    void chart_bases() {
        for (const auto& base : entities) {
            if (!base.land_base || !base.alive) continue;
            for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) {
                if (side == base.side) continue;
                auto& contacts = side == Side::Blue ? blue_contacts : side == Side::Red ? red_contacts : neutral_contacts;
                auto [entry, fresh] = contacts.try_emplace(base.id);
                SideContact& c = entry->second;
                if (fresh) {
                    c.target_id = base.id;
                    c.public_handle = allocate_public_handle();
                    c.created_sec = sim_time;
                    auto& number = side == Side::Blue ? next_blue_base_number : side == Side::Red ? next_red_base_number : next_neutral_base_number;
                    c.track_number = number++;
                    const auto views = relations.find(side);
                    if (views != relations.end())
                        if (const auto view = views->second.find(base.side); view != views->second.end()) c.affiliation = view->second;
                }
                c.contact_type = "land";
                c.classified = c.platform_identified = c.automatic.identity_assessed = true;
                c.kind = ContactKind::PassiveFix;
                c.fcs_quality = FireControlQuality::Positional;
                c.estimated_x_nm = base.x_nm; c.estimated_y_nm = base.y_nm;
                c.uncertainty_major_nm = c.uncertainty_minor_nm = 0.0;
                c.velocity_x = c.velocity_y = 0.0; c.velocity_var = -1.0;
                c.motion_known = false;
                c.last_update_sec = c.last_evidence_sec = sim_time;
            }
        }
    }
    uint32_t next_blue_base_number = 1, next_red_base_number = 1, next_neutral_base_number = 1;

    // ---- What the owning side is told ----

    void describe_flight(const Entity& e, TrackState& t) const {
        t.is_base = e.land_base ? 1 : 0;
        if (e.host.fitted()) {
            t.air_capacity = static_cast<uint8_t>(std::min(255, e.host.capacity));
            t.air_aboard = static_cast<uint8_t>(std::min(255, aboard_count(e.id)));
            t.helicopter_spots = static_cast<uint8_t>(std::min(255, e.host.spots));
            t.runway_m = static_cast<float>(e.host.runway_m);
            t.catapults = static_cast<uint8_t>(std::min(255, e.host.catapults));
            t.arresting_gear = e.host.arresting_gear ? 1 : 0;
            t.steers_for_flying = e.flying_course_deg >= 0.0 ? 1 : 0;
            t.deck_wind_kts = static_cast<float>(e.land_base ? 0.0 : deck_wind(e));
        }
        const auto& f = e.flight;
        if (!f.fitted()) return;
        const double altitude = altitude_of(e);
        const auto& band = f.spec.bands[game_flight::band_index(altitude)];
        t.has_flight = 1;
        t.throttle = static_cast<uint8_t>(game_flight::throttle(f.spec, e.speed_kts, altitude));
        t.fuel_state = static_cast<uint8_t>(f.told);
        t.drop_tanks = static_cast<uint8_t>(f.tanks);
        t.fuel_nm = static_cast<float>(f.fuel_nm);
        t.fuel_pct = static_cast<float>(100.0 * f.fuel_nm / f.capacity_nm());
        t.endurance_min = static_cast<float>(f.hours_left(e.speed_kts, altitude) * 60.0);
        t.home_nm = static_cast<float>(f.to_home_nm);
        t.home_id = f.nearest_base;
        t.returning_to = f.returning_to;
        t.can_refuel = static_cast<uint8_t>((f.spec.refuel_from_ships ? game_flight::FROM_SHIP : 0) | f.spec.takes_fuel);
        t.gives_fuel = f.gear;
        t.fuel_to_give_kg = static_cast<float>(game_flight::to_give_nm(f) * f.spec.kg_per_nm);
        t.refuel_from = f.refuel_from;
        t.refuel_min = f.refuel_since_sec < 0.0 ? -1.0f : static_cast<float>(std::max(0.0, f.refuel_since_sec + f.refuel_hookup_sec + f.refuel_fill_sec - sim_time) / 60.0);
        t.minimum_kts = static_cast<float>(minimum_kts(e));
        t.ground_m = static_cast<float>(e.low.ground_m);
        t.low_flight = static_cast<uint8_t>(e.low.where);
        t.crash_risk_pct = e.flight.spec.rotary() ? 0.0f : static_cast<float>(e.low.pct(e.speed_kts, sim_time));
        t.climbs_over_ground = e.low.floor_m > e.vertical.ordered_elevation_m.value_or(altitude) + 1.0 ? 1 : 0;
        const double top = speed_limit_kts(e);
        t.cruise_kts = static_cast<float>(std::min(top, band.cruise));
        t.military_kts = static_cast<float>(std::min(top, band.military));
        t.afterburner_kts = static_cast<float>(band.afterburner > 0.0 ? std::min(top, band.afterburner) : 0.0);
    }

    void describe_aboard(Side side, SnapshotPacket& snap) const {
        for (const auto& s : aboard) {
            if (s.unit.side != side || snap.aircraft.size() >= MAX_AIRCRAFT_ABOARD) continue;
            const Entity* host = find_by_id(s.host_id);
            AircraftAboard a;
            a.id = s.unit.id; a.host_id = s.host_id;
            std::snprintf(a.name, sizeof(a.name), "%s", s.unit.name);
            std::snprintf(a.class_name, sizeof(a.class_name), "%s", s.unit.class_name);
            a.status = static_cast<uint8_t>(s.work.status);
            a.armed = s.work.armed ? 1 : 0;
            a.launch_ordered = s.work.launch ? 1 : 0;
            a.rotary = s.unit.flight.spec.rotary() ? 1 : 0;
            a.minutes = static_cast<float>(s.work.minutes_left(sim_time, s.unit.load, s.unit.flight.spec));
            if (host) {
                a.waits_for_wind = s.work.status == game_air_operations::Status::Launching && game_air_operations::needs_wind(host->host.way_up(s.unit.flight.spec)) &&
                    deck_wind(*host) < game_air_operations::DECK_WIND_KTS ? 1 : 0;
                a.host_ready = host->air_operations_out() ? 0 : 1;
                a.risk_pct = static_cast<uint8_t>(std::lround(100.0 * game_air_operations::crash_chance(sea_state, safe_sea_state(*host, s.unit.flight.spec, false))));
            }
            snap.aircraft.push_back(a);
        }
    }
