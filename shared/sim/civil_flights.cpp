// Civil flights (GR-099): airliners that appear at their time and leave the map where their route ends.
// Part of class Simulation (sim_core.hpp). Making them is in shared/scenario_air_traffic.hpp.
#include "sim_core.hpp"
#include "air_arrival.hpp"

// True: the flight has not begun yet, and the unit is kept until then.
bool Simulation::awaits_departure(const Entity& e, const nlohmann::json& unit) {
    if (!unit.contains("flight_plan")) return false;
    const double minutes = unit.at("flight_plan").value("departs_min", 0.0);
    if (!e.flight.fitted() || e.vertical.domain != OperatingDomain::Air || e.route.empty() || !(minutes >= 0.0) || minutes > 100000.0)
        throw std::runtime_error(std::string(e.name) + ": a flight plan needs an aircraft in the air with a route, and departs_min from 0");
    civil_flights.insert(e.id);
    if (minutes > 0.0) departures.push_back({e, minutes * 60.0});
    return minutes > 0.0;
}

constexpr double TAKING_OFF_BELOW_M = 1500.0;

void Simulation::run_civil_flights() {
    watch_fights();
    for (auto& flight : departures) {
        if (sim_time < flight.at_sec) continue;
        // GR-105: nobody takes off beside a fight. Whoever is in the air already comes, and turns away.
        if (flight.unit.vertical.altitude_m.value_or(0.0) < TAKING_OFF_BELOW_M && std::any_of(fights.begin(), fights.end(), [&](const Fight& f) {
                return knows_of(f, flight.unit) && std::hypot(f.x_nm - flight.unit.x_nm, f.y_nm - flight.unit.y_nm) < civilians.aircraft_keep_off_nm; })) {
            flight.at_sec = sim_time + 60.0;
            continue;
        }
        log_event("FLIGHT: %s begins at (%.1f, %.1f)", flight.unit.name, flight.unit.x_nm, flight.unit.y_nm);
        entities.push_back(flight.unit);
    }
    std::erase_if(departures, [&](const Departure& flight) { return sim_time >= flight.at_sec; });
    // Nobody shot it down: like an aircraft that lands on its ship, it is simply no longer there.
    std::erase_if(entities, [&](const Entity& e) {
        if (!e.alive || !e.route.empty() || !e.routes_finished || !civil_flights.contains(e.id)) return false; // A route can also end by an order.
        log_event("FLIGHT: %s ends at (%.1f, %.1f)", e.name, e.x_nm, e.y_nm);
        civil_flights.erase(e.id);
        return true;
    });
}

// Goes by what the side has seen of it, never by what it is. A sea-skimmer on the way of an air route
// must not pass for an airliner, so its height has to be known, or the horizon has to vouch for it:
// what a ship plots from so far away flies high. An aircraft's radar sees low flyers that far too.
bool Simulation::flies_like_an_airliner(Side side, const SideContact& c) const {
    constexpr double SKIMMERS_HIDDEN_NM = 45.0, LOOKS_DOWN_NM = 250.0;
    if (!air_routes || !is_positional(c.kind) || !c.motion_known) return false;
    const auto height = c.height_time_sec >= 0.0 && sim_time - c.height_time_sec <= CONTACT_HEIGHT_VALID_SEC ? std::optional(c.height_m) : std::nullopt;
    const auto& first = c.automatic;
    if (!height && (first.origin_sec < 0.0 || std::any_of(entities.begin(), entities.end(), [&](const Entity& e) {
            if (!e.alive || e.is_missile || e.side != side) return false;
            return std::hypot(e.x_nm - first.origin_x_nm, e.y_nm - first.origin_y_nm) < (e.vertical.domain == OperatingDomain::Air ? LOOKS_DOWN_NM : SKIMMERS_HIDDEN_NM); }))) return false;
    const AirUse::Chart chart{map_center_lat, map_center_lon};
    const double way = c.estimated_heading_deg * game_esm::rad;
    const auto at = chart.point(c.estimated_x_nm, c.estimated_y_nm), next = chart.point(c.estimated_x_nm + std::sin(way) * 5.0, c.estimated_y_nm + std::cos(way) * 5.0);
    return static_cast<bool>(air_routes->flown_by(at, AirUse::bearing(at, next), c.estimated_speed_kts, height));
}

// GR-105: it has flown like an airliner, has left the airway, and still flies as high and as fast, towards none of our ships or bases.
bool Simulation::turned_away(Side side, const SideContact& c) const {
    constexpr double NEAR_NM = 60.0, TOWARDS_DEG = 30.0;
    const bool height_known = c.height_time_sec >= 0.0 && sim_time - c.height_time_sec <= CONTACT_HEIGHT_VALID_SEC;
    if (c.estimated_speed_kts > AirUse::CRUISE_KTS[1] || (height_known && c.height_m < AirUse::CRUISE_FROM_M)) return false;
    return std::none_of(entities.begin(), entities.end(), [&](const Entity& e) {
        if (!e.alive || e.is_missile || e.side != side || e.vertical.domain == OperatingDomain::Air) return false;
        const double dx = e.x_nm - c.estimated_x_nm, dy = e.y_nm - c.estimated_y_nm;
        return std::hypot(dx, dy) < NEAR_NM && std::abs(std::remainder(std::atan2(dx, dy) / game_esm::rad - c.estimated_heading_deg, 360.0)) < TOWARDS_DEG;
    });
}

void Simulation::look_for_airliners(Side side, std::map<uint32_t, SideContact>& contacts) const {
    constexpr double EVERY_SEC = 5.0, LEFT_AIRWAY_SEC = 3600.0;
    if (!air_routes) return;
    for (auto& [id, c] : contacts) {
        auto& known = c.automatic;
        if (!c.motion_known || c.estimated_speed_kts < game_auto_classification::FLYING_KTS || sim_time - known.airliner_checked_sec < EVERY_SEC) continue;
        known.airliner_checked_sec = sim_time;
        known.like_airliner = flies_like_an_airliner(side, c);
        if (known.like_airliner) known.on_airway_sec = sim_time;
        else known.like_airliner = known.on_airway_sec >= 0.0 && sim_time - known.on_airway_sec <= LEFT_AIRWAY_SEC && turned_away(side, c);
    }
}

// ---- GR-105: out of the way of a fight ----

// Something was fired there, or hit.
void Simulation::note_fight(double x_nm, double y_nm) {
    for (Fight& f : fights)
        if (std::hypot(f.x_nm - x_nm, f.y_nm - y_nm) <= civilians.same_fight_nm) { f.last_sec = sim_time; f.fresh = true; return; }
    fights.push_back({x_nm, y_nm, sim_time});
}

// It has seen it, or has been warned: whoever sees it tells the controllers, and they tell everybody who listens.
bool Simulation::knows_of(const Fight& fight, const Entity& crew) const {
    return fight.seen_by.contains(crew.id) || (fight.warned_sec >= 0.0 && sim_time >= fight.warned_sec && radio_works(crew));
}

void Simulation::watch_fights() {
    constexpr double EVERY_SEC = 5.0;
    if (fights.empty() || sim_time < next_civil_look_sec) return;
    next_civil_look_sec = sim_time + EVERY_SEC;
    std::erase_if(fights, [&](const Fight& f) { return sim_time - f.last_sec > civilians.quiet_after_sec; });
    const double visible = sighting.visibility(false, game_sensor_environment.rain, sim_time) / 100.0; // Fire shows at night as well.
    for (Fight& f : fights) {
        if (!std::exchange(f.fresh, false)) continue;
        for (const Entity& e : entities) {
            if (!e.alive || !e.civilian || e.side != Side::Neutral || f.seen_by.contains(e.id)) continue;
            const double sees = (e.vertical.domain == OperatingDomain::Air ? civilians.aircraft_see_nm : civilians.ships_see_nm) * visible;
            if (std::hypot(e.x_nm - f.x_nm, e.y_nm - f.y_nm) > sees) continue;
            f.seen_by.insert(e.id);
            if (f.warned_sec >= 0.0 || !radio_works(e)) continue;
            f.warned_sec = sim_time + civilians.warned_after_sec;
            log_event("CIVIL: %s reports a fight at (%.1f, %.1f)", e.name, f.x_nm, f.y_nm);
            side_weapon_event(Side::Neutral, std::string("RADIO: [NEUTRAL] ") + e.name + " reports shooting and warns everybody");
        }
    }
    for (const uint32_t id : civil_flights)
        if (Entity* e = find_by_id(id); e && e->alive && !e->route.empty()) keep_clear_of_fights(*e);
}

void Simulation::keep_clear_of_fights(Entity& e) {
    const doctrine::Spot at{e.x_nm, e.y_nm};
    std::vector<doctrine::Danger> dangers;
    for (const Fight& f : fights)
        if (std::hypot(f.x_nm - e.x_nm, f.y_nm - e.y_nm) <= civilians.aircraft_look_ahead_nm && knows_of(f, e)) dangers.push_back({{f.x_nm, f.y_nm}, civilians.aircraft_keep_off_nm});
    if (dangers.empty()) return;
    std::vector<doctrine::Spot> planned;
    for (const auto& p : e.route) planned.push_back({p.x_nm, p.y_nm});
    // A turn cuts a corner: a little too close is no reason to plan again.
    doctrine::Detour detour;
    auto nearly = dangers;
    for (auto& d : nearly) d.keep_off_nm *= 0.95;
    if (doctrine::keep_clear(at, planned, nearly, detour) == doctrine::KeepClear::GoOn) return;
    const auto decision = doctrine::keep_clear(at, planned, dangers, detour);
    if (decision == doctrine::KeepClear::GoOn) return;
    if (decision == doctrine::KeepClear::GoRound) {
        std::vector<Entity::RoutePoint> way(e.route.begin(), e.route.begin() + static_cast<std::ptrdiff_t>(detour.first));
        RouteOrders missed{}; // Climbing or slowing down as ordered on the part left out.
        for (size_t i = detour.first; i < detour.resume; ++i) {
            const auto& o = e.route[i].orders;
            if (o.set_speed) { missed.set_speed = 1; missed.speed_kts = o.speed_kts; }
            if (o.set_elevation) { missed.set_elevation = 1; missed.elevation_m = o.elevation_m; }
        }
        for (const auto& p : detour.around) { way.push_back({p.x_nm, p.y_nm, missed}); missed = {}; }
        way.insert(way.end(), e.route.begin() + static_cast<std::ptrdiff_t>(detour.resume), e.route.end());
        e.route = std::move(way);
        e.route_hold_until_sec = -1.0;
        log_event("CIVIL: %s turns away from a fight, %zu points round it", e.name, detour.around.size());
        side_weapon_event(Side::Neutral, std::string("FLIGHT: [NEUTRAL] ") + e.name + " goes round the fighting");
        return;
    }
    if (land_elsewhere(e, dangers)) return;
    // No airport it can reach: straight away, and off the map.
    double x = 0.0, y = 0.0;
    for (const auto& d : dangers) { x += (e.x_nm - d.at.x_nm) / dangers.size(); y += (e.y_nm - d.at.y_nm) / dangers.size(); }
    const double off = std::hypot(x, y);
    const auto there = off > 0.1 ? doctrine::Spot{e.x_nm + x / off * 400.0, e.y_nm + y / off * 400.0} : doctrine::Spot{e.x_nm, e.y_nm + 400.0};
    e.route.assign(1, {there.x_nm, there.y_nm, {}});
    log_event("CIVIL: %s turns away from a fight and leaves", e.name);
}

// The nearest civil airport that is out of danger and far enough away to come down to.
bool Simulation::land_elsewhere(Entity& e, const std::vector<doctrine::Danger>& dangers) {
    constexpr double FARTHEST_NM = 400.0, RUNWAY_M = 1800.0, LINING_UP_NM = 25.0;
    if (!air_routes) return false;
    const AirUse::Chart chart{map_center_lat, map_center_lon};
    const double height = e.vertical.altitude_m.value_or(0.0), middle = std::clamp(height, 1000.0, air_arrival::TEN_THOUSAND_FT_M);
    const double down = 30.0 + std::max(0.0, height - middle) / air_arrival::THREE_DEGREES_M;
    const AirUse::Airport* best = nullptr;
    std::vector<doctrine::Spot> way;
    double least = FARTHEST_NM;
    for (const auto& a : air_routes->airports) {
        const auto [x, y] = chart.place(a.at);
        const doctrine::Spot field{x, y};
        if (a.traffic == 0 || a.runways.empty() || a.runways.front().length_m < RUNWAY_M || std::hypot(x - e.x_nm, y - e.y_nm) >= least) continue;
        // With room to line up on any side of it.
        if (std::any_of(dangers.begin(), dangers.end(), [&](const auto& d) { return doctrine::apart(field, d.at) < d.keep_off_nm + LINING_UP_NM; })) continue;
        const auto there = doctrine::way_round({e.x_nm, e.y_nm}, field, dangers);
        if (there.empty()) continue;
        double nm = 0.0;
        for (size_t i = 0; i < there.size(); ++i) nm += doctrine::apart(i ? there[i - 1] : doctrine::Spot{e.x_nm, e.y_nm}, there[i]);
        if (nm >= least || nm < down + 5.0) continue;
        least = nm; best = &a; way = there;
    }
    if (!best) return false;
    const auto at = [&](double s) {
        doctrine::Spot from{e.x_nm, e.y_nm};
        for (const auto& to : way) {
            const double leg = doctrine::apart(from, to);
            if (s <= leg && leg > 0.0) return air_arrival::Place{from.x_nm + (to.x_nm - from.x_nm) * s / leg, from.y_nm + (to.y_nm - from.y_nm) * s / leg};
            s -= leg; from = to;
        }
        return air_arrival::Place{from.x_nm, from.y_nm};
    };
    const auto& kind = air_arrival::kind_of(e.max_speed_kts < 350.0 ? AirUse::Size::Propeller : AirUse::Size::Narrow);
    std::vector<air_arrival::Step> steps;
    const double last = std::max(1.0, least - down);
    double sum = 0.0;
    for (size_t i = 0; i + 1 < way.size(); ++i) {
        sum += doctrine::apart(i ? way[i - 1] : doctrine::Spot{e.x_nm, e.y_nm}, way[i]);
        if (sum < last - 2.0) steps.push_back({{way[i].x_nm, way[i].y_nm}, {}, {}});
    }
    air_arrival::arrive(steps, *best, kind, chart.place(best->at), at, least, last, middle, wind_from_deg);
    e.route.clear();
    e.route_hold_until_sec = -1.0;
    for (const auto& step : steps) {
        RouteOrders o{};
        if (step.altitude_m) { o.set_elevation = 1; o.elevation_m = static_cast<float>(*step.altitude_m); }
        if (step.speed_kts) { o.set_speed = 1; o.speed_kts = static_cast<float>(std::min(*step.speed_kts, e.max_speed_kts)); }
        e.route.push_back({step.at[0], step.at[1], o});
    }
    std::snprintf(e.voyage_to, sizeof(e.voyage_to), "%s", best->city.c_str());
    log_event("CIVIL: %s turns away from a fight and lands at %s instead", e.name, best->city.c_str());
    side_weapon_event(Side::Neutral, std::string("FLIGHT: [NEUTRAL] ") + e.name + " turns away from the fighting, to " + best->city);
    return true;
}
