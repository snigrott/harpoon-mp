// Movement. Ships and submarines under way: handling, speed limits, routes, following, depth, collisions and grounding.
// Part of class Simulation (sim_core.hpp).
#include "../geo.hpp"
#include "sim_core.hpp"

// Top speed after hull damage, propulsion hits, steering, flooding and power loss.
void Simulation::update_speed_limit(Entity& e) {
    double fraction = e.max_dp > 0 ? game_damage::speed_fraction(e.max_dp, e.max_dp - e.dp) : 1.0;
    fraction = std::max(0.0, fraction - 0.25 * e.damage.engineering * (e.single_shaft ? 2 : 1));
    if (e.damage.rudder_disabled) fraction = std::min(fraction, 1.0 / 3.0);
    fraction *= std::pow(game_collision::BOW_DAMAGE_SPEED, e.damage.bows_damaged);
    if (e.damage.power_out || e.damage.abandoned()) fraction = 0.0;
    e.max_speed_kts = e.base_max_speed_kts * fraction;
    if (e.severity(e.damage.flood_pct) >= game_critical_hits::Severity::Major)
        e.max_speed_kts = std::min(e.max_speed_kts, 15.0);
    if (!e.handles_as_ship()) e.speed_kts = std::min(e.speed_kts, e.max_speed_kts);
}

double Simulation::speed_limit_kts(const Entity& e, bool lookout) const {
    if (e.joined_id || e.aground_until_sec >= 0.0) return 0.0;
    if (e.flight.fitted())
        return (1.0 - dogfights.speed_lost * lost_share(e)) * std::min(e.max_speed_kts, game_flight::top_speed_kts(e.flight.spec, e.vertical.altitude_m.value_or(0.0), e.flight.tanks > 0, e.low.where == game_low_flight::Where::Hills));
    if (!e.handles_as_ship()) return e.max_speed_kts;
    double limit = e.max_speed_kts;
    if (e.readiness == game_underway::Readiness::ColdIron) return 0.0;
    if (e.readiness == game_underway::Readiness::InportSteaming) limit = std::min(limit, e.base_max_speed_kts * game_underway::INPORT_SPEED);
    if (e.is_submarine && !e.submerged() && e.surfaced_max_speed_kts > 0.0) limit = std::min(limit, e.surfaced_max_speed_kts);
    if (!e.diesels_running()) limit = game_submarine_battery::limit_kts(e.battery, limit);
    if (lookout && e.lookout_limit_kts > 0.0) limit = std::min(limit, e.lookout_limit_kts);
    if (e.sweeping.phase != game_mines::SweepPhase::None) limit = std::min(limit, sweep_limit_kts(e)); // GR-127: gear in the water.
    return e.press_on ? limit : std::min(limit, sea_limit_kts(e));
}

double Simulation::sea_limit_kts(const Entity& e) const {
    return game_ship_handling::sea_limit_kts(e.hull(), e.is_submarine, e.submerged(), sea_state);
}

// GR-033: what the sea does to a ship that will not slow down.
void Simulation::pound(Entity& e, double dt_sec) {
    namespace handling = game_ship_handling;
    const double limit = sea_limit_kts(e);
    const bool heave_to = handling::must_heave_to(e.base_max_speed_kts, limit);
    if (!e.press_on || e.speed_kts <= (heave_to ? handling::HEAVE_TO_MAX_KTS : limit + 0.05)) { e.pounding_sec = 0.0; return; }
    if (e.pounding_sec == 0.0)
        tell_damage(e, "HELM", heave_to ? "must heave to, or it will be lost in 3 min" : "pounding in heavy seas");
    e.pounding_sec += dt_sec;
    if (e.pounding_sec < handling::TURN_SEC) return;
    e.pounding_sec = dt_sec; // The next three minutes, without another warning.
    if (heave_to) { sink(e, "foundered in heavy seas"); return; }
    if (damage_die(e, 100) > std::lround(handling::pounding_chance(e.speed_kts, limit, e.base_max_speed_kts) * 100.0)) return;
    std::vector<std::string> report;
    double secondary_dp = 0.0;
    const auto dome = std::find_if(e.sonars.begin(), e.sonars.end(), [](const SonarSensorRuntime& sonar) { return sonar.array_type == SonarArrayType::Hull; });
    const auto part = handling::pounding_damage(damage_die(e, 6));
    if (part == handling::Pounding::SonarDome && dome != e.sonars.end()) {
        report.push_back(std::string(dome->name) + " lost");
        e.sonars.erase(dome);
        sensors_changed(e);
    } else if (part == handling::Pounding::Steering) {
        apply_critical_hit(e, game_critical_hits::Hit::Rudder, 1.0, false, secondary_dp, report);
    } else {
        report.push_back("hull plates buckled");
        apply_critical_hit(e, game_critical_hits::Hit::Flooding, 1.0, false, secondary_dp, report);
    }
    if (!e.alive) return;
    update_speed_limit(e);
    std::string text = "heavy seas";
    for (const auto& item : report) text += (&item == &report.front() ? ": " : ", ") + item;
    tell_damage(e, "DAMAGE", text);
    if (secondary_dp > 0.0) apply_hull_damage(e, secondary_dp, "Flooding");
}

// GR-035: 250 yards, or 100 with small craft, is too close. One throw each
// time two vessels come that near.
void Simulation::check_collisions() {
    namespace crash = game_collision;
    std::vector<Entity*> afloat;
    for (auto& e : entities)
        if (e.alive && (e.hovers() || (e.handles_as_ship() &&
            (e.vertical.domain == OperatingDomain::Surface || e.vertical.domain == OperatingDomain::Periscope)))) afloat.push_back(&e);
    std::set<std::pair<uint32_t, uint32_t>> close;
    for (Entity* e : afloat) {
        const bool rudder_ok = !e->damage.rudder_jammed && !e->damage.rudder_disabled;
        if (e->mobility_seen_kts > e->max_speed_kts + 1e-6 || (e->rudder_seen_ok && !rudder_ok)) e->mobility_lost_sec = sim_time;
        e->mobility_seen_kts = e->max_speed_kts; e->rudder_seen_ok = rudder_ok;
        if (sim_time - e->mobility_lost_sec <= crash::CASUALTY_SEC) continue; // Keep how it sailed before.
        e->steady_course_deg = e->course_made_good_deg(); e->steady_speed_kts = e->speed_kts;
    }
    for (size_t i = 0; i < afloat.size(); ++i)
        for (size_t k = i + 1; k < afloat.size(); ++k) {
            Entity& a = *afloat[i]; Entity& b = *afloat[k];
            Entity* rammer = a.ramming_id == b.id ? &a : b.ramming_id == a.id ? &b : nullptr;
            if (a.is_submarine && b.is_submarine && a.submerged() != b.submerged()) continue;
            if (a.is_submarine && b.is_submarine && a.submerged() && !rammer) continue; // Only by ramming on purpose.
            const bool helicopter = a.hovers() || b.hovers(); // GR-053. As near as small craft.
            const double range = distance(a, b), danger = helicopter ? crash::distance_nm(5, 5) : crash::distance_nm(a.hull().size, b.hull().size);
            const auto pair = std::minmax(a.id, b.id);
            const bool already = passing_close.contains(pair);
            if (range > danger * (already ? 1.5 : 1.0)) continue;
            close.insert(pair);
            if (already || !a.alive || !b.alive) continue;
            const auto vessel = [&](const Entity& own, const Entity& other) {
                return crash::Vessel{own.hull().size, own.speed_kts, own.course_made_good_deg(), heading_to(own, other.lon, other.lat),
                    static_cast<double>(own.max_dp), own.merchant_hull, own.damage.bridge_out, own.damage.rudder_jammed || own.damage.rudder_disabled};
            };
            const auto one = vessel(a, b), two = vessel(b, a);
            const double visibility = sighting.visibility(sighting.is_night(sim_time, map_center_lat, map_center_lon), game_sensor_environment.rain, sim_time);
            const bool casualty = a.side == b.side && std::max(a.mobility_lost_sec, b.mobility_lost_sec) >= sim_time - crash::CASUALTY_SEC &&
                crash::in_company(a.steady_course_deg, a.steady_speed_kts, b.steady_course_deg, b.steady_speed_kts);
            const int modifiers = !rammer ? crash::modifiers(one, two, visibility, casualty)
                : rammer == &a ? crash::ram_modifiers(one, two, b.submerged()) : crash::ram_modifiers(two, one, a.submerged());
            const int throw_total = damage_die(a, 10) + damage_die(b, 10) + modifiers;
            if (rammer) {
                // Whoever sees it coming knows it was no accident.
                Entity& target = rammer == &a ? b : a;
                auto& seen = target.side == Side::Blue ? blue_contacts : target.side == Side::Red ? red_contacts : neutral_contacts;
                if (const auto it = seen.find(rammer->id); it != seen.end()) it->second.automatic.attacked_us = true;
            }
            if (throw_total < crash::COLLISION_TOTAL) {
                tell_damage(a, "HELM", "near collision");
                if (b.side != a.side) tell_damage(b, "HELM", "near collision");
                continue;
            }
            const auto dice = [&](Entity& e) { return damage_die(e, 10) + damage_die(e, 10) + damage_die(e, 10); };
            const int percent_a = dice(a), percent_b = dice(b);
            const auto result = crash::resolve(one, two, percent_a, percent_b);
            const auto suffer = [&](Entity& e, double damage, double kept, bool bow, bool locked) {
                if (e.hovers()) return this->crash(e, "was run into while it hovered");
                if (helicopter) return apply_hull_damage(e, damage, "Collision", {game_critical_hits::Cause::Collision});
                tell_damage(e, "DAMAGE", bow ? "rammed another vessel" : "collided with another vessel");
                if (bow) ++e.damage.bows_damaged;
                e.speed_kts *= kept;
                if (locked && e.speed_kts > 0.0) { e.helm = HelmMode::CrashStop; e.route.clear(); }
                update_speed_limit(e);
                apply_hull_damage(e, damage, "Collision", {game_critical_hits::Cause::Collision});
            };
            a.ramming_id = b.ramming_id = 0;
            suffer(a, result.damage_a, result.speed_a, result.bow_a, result.locked);
            suffer(b, result.damage_b, result.speed_b, result.bow_b, result.locked);
            if (!result.locked || helicopter) continue;
            Entity& striker = result.bow_a ? a : b;
            Entity& struck = result.bow_a ? b : a;
            if (!striker.alive || !struck.alive) {
                // Cut in two: the striker carries on, a quarter slower.
                if (striker.alive && striker.helm == HelmMode::CrashStop) striker.helm = HelmMode::Standard;
                striker.speed_kts *= 0.75;
                continue;
            }
            striker.joined_id = struck.id; struck.joined_id = striker.id;
            striker.joined_as_striker = true; struck.joined_as_striker = false;
            striker.backing_sec = 0.0;
            tell_damage(striker, "HELM", "stuck in the other vessel; order astern to pull clear");
            if (struck.side != striker.side) tell_damage(struck, "HELM", "held fast by the other vessel");
        }
    passing_close = std::move(close);
}

// GR-039: steers to meet the target where the side's contact says it will be.
void Simulation::follow_ram(Entity& e) {
    if (!e.ramming_id) return;
    const SideContact* contact = contact_for(e.side, e.ramming_id);
    const char* why = e.damage.bridge_out ? "the bridge is out of action" :
        !contact || !is_positional(contact->kind) ? "the contact is lost" : nullptr;
    if (why) {
        e.ramming_id = 0;
        tell_damage(e, "HELM", std::string("ram broken off: ") + why);
        return;
    }
    auto there = geo::offset(e, geo::estimated(*contact));
    const double course = contact->estimated_heading_deg, speed = contact->motion_known ? contact->estimated_speed_kts : 0.0;
    const double seconds = game_missile_guidance::intercept_seconds(there.east, there.north, course, speed, e.speed_kts);
    if (seconds > 0.0) there = there + geo::along(course, speed * seconds / 3600.0);
    e.ordered_heading_deg = there.course();
}

// GR-045. False when it is no longer there, or no longer known where.
bool Simulation::followed_motion(const Entity& e, uint32_t id, game_follow::Motion& motion) {
    double course = 0.0, speed = 0.0;
    if (const Entity* unit = find_by_id(id); unit && unit->side == e.side) {
        if (!unit->alive) return false;
        motion.lon = unit->lon; motion.lat = unit->lat;
        course = unit->course_made_good_deg(); speed = unit->speed_kts;
        motion.course_deg = unit->heading_deg;
    } else {
        const SideContact* contact = contact_for(e.side, id);
        if (!contact || !is_positional(contact->kind)) return false;
        motion.lon = contact->estimated_lon; motion.lat = contact->estimated_lat;
        if (contact->motion_known) { course = contact->estimated_heading_deg; speed = contact->estimated_speed_kts; }
        motion.course_deg = course;
    }
    const auto each_hour = geo::along(course, speed);
    motion.east_kts = each_hour.east; motion.north_kts = each_hour.north;
    return true;
}

// GR-089. Guides that are gone are replaced, and the others learn how fast their escorts can go.
void Simulation::keep_formations() {
    std::vector<uint32_t> lost;
    struct Pace { Entity* guide; double limit_kts; uint32_t slowest; };
    std::vector<Pace> paces;
    const auto gone = [](const Entity& guide) { return !guide.alive || guide.damage.abandoned(); };
    for (const Entity& e : entities) {
        if (!e.alive || e.is_missile) continue;
        const bool away = e.following.empty() && e.left_station;
        if (!away && (e.station == Station::AnySide || e.following.size() != 1)) continue;
        Entity* guide = find_by_id(away ? e.left_station->guide : e.following.front());
        if (!guide || guide->side != e.side || !guide->handles_as_ship()) continue;
        if (gone(*guide)) { if (!away && std::find(lost.begin(), lost.end(), guide->id) == lost.end()) lost.push_back(guide->id); continue; }
        if (away || !e.handles_as_ship() || e.unmanned.fitted || e.damage.abandoned()) continue;
        // An escort with escorts of its own cannot outrun those.
        const double able = e.formation_limit_kts >= 0.0 ? std::min(speed_limit_kts(e, false), e.formation_limit_kts) : speed_limit_kts(e, false);
        if (able < game_follow::LEFT_BEHIND_KTS) continue;
        const auto place = game_follow::station({guide->lon, guide->lat, 0.0, 0.0, guide->heading_deg}, e.follow_nm, e.station_deg, e.station == Station::Relative);
        const double limit = game_follow::guide_limit_kts(able, e.lon, e.lat, place);
        const auto known = std::find_if(paces.begin(), paces.end(), [&](const Pace& p) { return p.guide == guide; });
        if (known == paces.end()) paces.push_back({guide, limit, e.id});
        else if (limit < known->limit_kts) { known->limit_kts = limit; known->slowest = e.id; }
    }
    for (Entity& e : entities) e.formation_limit_kts = -1.0;
    for (const Pace& pace : paces) { pace.guide->formation_limit_kts = pace.limit_kts; pace.guide->formation_slowest = pace.slowest; }
    for (const uint32_t id : lost) if (Entity* guide = find_by_id(id)) replace_guide(*guide);
}

// The strongest escort takes over the course, speed and route, and everybody else's place is counted from it.
void Simulation::replace_guide(Entity& lost) {
    const auto keeps = [&](const Entity& e) {
        return e.alive && !e.is_missile && e.side == lost.side && e.station != Station::AnySide && e.following.size() == 1 && e.following.front() == lost.id; };
    Entity* next = nullptr;
    const auto rank = [](const Entity& e) { return std::tuple{!e.is_submarine, e.max_dp, -static_cast<int64_t>(e.id)}; };
    for (Entity& e : entities) {
        if (!keeps(e) || !e.handles_as_ship() || e.unmanned.fitted || e.damage.bridge_out || e.damage.abandoned() ||
            speed_limit_kts(e, false) < game_follow::LEFT_BEHIND_KTS) continue;
        if (!next || rank(e) > rank(*next)) next = &e;
    }
    if (!next) return; // Nobody can: they hold their course.
    const game_follow::Place from{next->follow_nm, next->station_deg, next->station == Station::Relative};
    int others = 0;
    for (Entity& e : entities) {
        if (&e == next) continue;
        const auto recount = [&](double& nm, double& deg, Station station) {
            const auto place = game_follow::recount({nm, deg, station == Station::Relative}, from, lost.heading_deg);
            nm = place.nm; deg = place.deg;
            ++others;
        };
        if (keeps(e)) { recount(e.follow_nm, e.station_deg, e.station); e.following.front() = next->id; }
        else if (e.alive && e.side == lost.side && e.left_station && e.left_station->guide == lost.id) {
            recount(e.left_station->nm, e.left_station->deg, e.left_station->station);
            e.left_station->guide = next->id;
        }
    }
    // GR-092: so do air patrols, also for aircraft on deck or on their way home.
    const auto move_patrol = [&](Entity& e) {
        if (e.side != lost.side || !e.patrol || e.patrol->guide != lost.id) return;
        const auto place = game_follow::recount({e.patrol->nm, e.patrol->deg, e.patrol->station == Station::Relative}, from, lost.heading_deg);
        e.patrol->guide = next->id; e.patrol->nm = place.nm; e.patrol->deg = place.deg;
    };
    for (Entity& e : entities) move_patrol(e);
    for (Stowed& s : aboard) move_patrol(s.unit);
    next->left_station.reset();
    // An escort of somebody else itself: the formation goes on around that one.
    const Entity* above = lost.station != Station::AnySide && lost.following.size() == 1 ? find_by_id(lost.following.front()) : nullptr;
    if (above && above->alive && above->id != next->id) {
        next->following = lost.following; next->follow_nm = lost.follow_nm; next->station = lost.station; next->station_deg = lost.station_deg;
    } else {
        next->following.clear();
        next->station = Station::AnySide;
        if (lost.runs_until_sec < sim_time) { // Not the course of a ship that was running away.
            if (lost.ordered_heading_deg) next->ordered_heading_deg = lost.ordered_heading_deg;
            if (lost.ordered_speed_kts.value_or(0.0) > 0.0) next->ordered_speed_kts = lost.ordered_speed_kts;
        }
        next->route = lost.route; next->route_loop = lost.route_loop; next->route_passed = lost.route_passed;
        next->route_hold_until_sec = lost.route_hold_until_sec; next->route_resume_kts = lost.route_resume_kts;
    }
    lost.route.clear(); lost.following.clear();
    tell_damage(*next, "HELM", std::string("takes over from ") + lost.name + (others ? " as guide of the formation" : ", on its course") + (next->route.empty() ? "" : " and route"));
}

void Simulation::follow_others(Entity& e) {
    if (e.following.empty()) return;
    const auto stop = [&](const char* why) { e.following.clear(); tell_damage(e, "HELM", std::string("stops following: ") + why); };
    if (e.damage.bridge_out) return stop("the bridge is out of action");
    if (e.unmanned.fitted && !e.unmanned.link) return stop("no control link");
    game_follow::Motion middle{};
    geo::Offset heads, spread; // Their courses, averaged as directions; and where they are from the first of them.
    std::optional<geo::Place> first;
    const size_t before = e.following.size();
    std::erase_if(e.following, [&](uint32_t id) {
        game_follow::Motion one{};
        if (!followed_motion(e, id, one)) return true;
        if (!first) first = geo::place(one);
        spread = spread + geo::offset(*first, one);
        middle.east_kts += one.east_kts; middle.north_kts += one.north_kts;
        heads = heads + geo::along(one.course_deg, 1.0);
        return false;
    });
    if (e.following.empty()) return stop("lost sight of it, holding course");
    if (e.following.size() < before) tell_damage(e, "HELM", "has lost one of those it follows");
    const double count = static_cast<double>(e.following.size());
    middle.course_deg = heads.course();
    geo::put(middle, geo::moved(*first, spread * (1.0 / count)));
    middle.east_kts /= count; middle.north_kts /= count;
    const bool ship = e.handles_as_ship();
    // An aircraft keeps up without afterburner.
    const double fastest = e.flight.fitted() ? std::min(speed_limit_kts(e), e.flight.spec.bands[game_flight::band_index(e.vertical.altitude_m.value_or(0.0))].military)
        : ship ? speed_limit_kts(e) : e.max_speed_kts;
    const double closing_sec = ship ? game_follow::SHIP_CLOSING_SEC : game_follow::AIRCRAFT_CLOSING_SEC;
    const double closing_kts = e.is_submarine ? game_follow::SUBMARINE_CLOSING_KTS : 1.0e9;
    const bool stationed = e.station != Station::AnySide; // GR-089.
    const auto place = stationed ? game_follow::station(middle, e.follow_nm, e.station_deg, e.station == Station::Relative) : middle;
    const auto helm = stationed ? game_follow::steer_to(e.lon, e.lat, e.heading_deg, place, closing_sec, fastest, closing_kts)
        : game_follow::steer(e.lon, e.lat, e.heading_deg, middle, e.follow_nm, closing_sec, fastest, closing_kts);
    e.ordered_speed_kts = helm.speed_kts;
    // GR-049: too slow to stay beside it, an aeroplane flies circles around it.
    // On patrol a helicopter does so as well: hovering takes more fuel (GR-092).
    const double loiter = e.flight.fitted() ? game_flight::LOITER_SPEED * e.flight.spec.bands[game_flight::band_index(altitude_of(e))].cruise : 0.0;
    if (e.flight.fitted() && helm.speed_kts < (e.patrol ? std::max(loiter, minimum_kts(e)) : minimum_kts(e))) {
        e.ordered_speed_kts = loiter;
        return circle(e, place.lon, place.lat, stationed ? 1.0 : std::max(1.0, e.follow_nm));
    }
    if (e.steers_gradually()) { e.ordered_heading_deg = helm.course_deg; return; }
    if (!e.damage.rudder_jammed) e.heading_deg = helm.course_deg;
    e.ordered_heading_deg = e.heading_deg;
    e.speed_kts = helm.speed_kts;
}

bool Simulation::follows(const Entity& e, uint32_t id, int depth) {
    return depth < 32 && std::any_of(e.following.begin(), e.following.end(), [&](uint32_t next) {
        const Entity* other = next == id ? nullptr : find_by_id(next);
        return next == id || (other && other->side == e.side && follows(*other, id, depth + 1)); });
}

// Joined ships part when one sinks or the striker has backed down for a turn.
void Simulation::hold_joined(Entity& e, double dt_sec) {
    if (!e.joined_id) return;
    Entity* other = find_by_id(e.joined_id);
    if (other && other->alive) {
        // Submarines have no astern order, so any speed will do for them.
        const double ordered = e.ordered_speed_kts.value_or(0.0);
        const bool backing = e.joined_as_striker && !e.damage.power_out && (e.is_submarine ? ordered > 0.0 : ordered < 0.0);
        e.backing_sec = backing ? e.backing_sec + dt_sec : 0.0;
        if (e.backing_sec < game_collision::BREAK_FREE_SEC) return;
        other->joined_id = 0;
        tell_damage(*other, "HELM", "clear of the other vessel");
    }
    e.joined_id = 0;
    tell_damage(e, "HELM", "clear of the other vessel");
}

// Steers for the next point. A ship needs room to turn, so it counts as there
// once it is within its turning radius, or has the point abeam near by.
void Simulation::follow_route(Entity& e, double dt_sec) {
    if (e.route.empty()) return end_hold(e, false); // Ended by a new course, for example.
    if (e.unmanned.lost) return; // GR-043: it does not know where it is.
    if (e.route_hold_until_sec >= 0.0) {
        if (sim_time < e.route_hold_until_sec) return circle_point(e);
        end_hold(e, true);
        pass_point(e);
    }
    // Once round at most: a repeated route never runs out of points.
    for (size_t left = e.route.size(); left > 0 && !e.route.empty(); --left) {
        const auto way = geo::offset(e, e.route.front());
        const double range = way.nm(), step = e.speed_kts * dt_sec / 3600.0;
        double radius = 0.0;
        if (e.handles_as_ship())
            radius = units::m_to_nm(game_ship_handling::turning(e.hull(), e.submerged(), e.helm == HelmMode::Hard).advance_yd *
                game_ship_handling::YARD_M * 4.0 / 3.14159265358979323846);
        else if (e.flight.fitted()) radius = turn_radius_nm(e);
        const double course = way.course();
        const bool abeam = range < 2.5 * radius &&
            std::abs(game_ship_handling::turn_between(e.heading_deg, course)) > 60.0;
        if (range > std::max({0.05, radius, step * 1.5}) && !abeam) {
            steer_vehicle(e, course);
            return;
        }
        carry_out_point(e);
        if (e.route_hold_until_sec >= 0.0) return;
        pass_point(e);
    }
}

void Simulation::pass_point(Entity& e) {
    ++e.route_passed;
    if (e.route_loop) { std::rotate(e.route.begin(), e.route.begin() + 1, e.route.end()); return; }
    e.route.erase(e.route.begin());
    if (!e.route.empty()) return;
    ++e.routes_finished;
    if (e.sweeping.phase == game_mines::SweepPhase::None) tell_damage(e, "HELM", "end of the route, holding course");
}

// The orders planned for the point just reached. They are the unit's own, so an
// unmanned vehicle needs no operator for them (GR-043).
void Simulation::carry_out_point(Entity& e) {
    const RouteOrders planned = e.route.front().orders;
    if (!game_route::any(planned)) return;
    if (!e.unmanned.fitted || e.unmanned.link)
        tell_damage(e, "HELM", "at its waypoint: " + game_route::describe(planned, e.vertical.domain == OperatingDomain::Air));
    if ((planned.set_speed || planned.set_elevation) && e.damage.bridge_out)
        log_event("HELM REJECTED: [%s] %s bridge is out of action", side_str(e.side), e.name);
    else {
        if (planned.set_speed) {
            const double before = e.steers_gradually() ? e.ordered_speed_kts.value_or(e.speed_kts) : e.speed_kts;
            if (planned.hold_min && planned.speed_kts <= 0.0f && before > 0.0) e.route_resume_kts = before;
            set_route_speed(e, planned.speed_kts);
        }
        CommandPacket order{};
        order.set_elevation = planned.set_elevation;
        order.target_elevation_m = planned.elevation_m;
        apply_vertical_order(e, order); // Also lowers a mast that the new speed would damage.
    }
    order_emcon(e, DoctrineField::Radar, planned.radar);
    order_emcon(e, DoctrineField::Sonar, planned.sonar);
    if (planned.rules_set || planned.rules_follow) { // GR-044: above its mission and side, like radar and sonar.
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i)
            if (planned.rules_set & (1u << i)) e.doctrine.value[i] = planned.rules.value[i];
        e.doctrine_own = (e.doctrine_own | planned.rules_set) & ~planned.rules_follow;
        follow_orders(e);
    }
    if (planned.hold_min) e.route_hold_until_sec = sim_time + planned.hold_min * 60.0;
}

void Simulation::set_route_speed(Entity& e, double knots) {
    if (e.flight.fitted()) { order_flight_speed(e, knots); return; }
    if (!e.handles_as_ship()) { e.speed_kts = std::clamp(knots, 0.0, e.max_speed_kts); return; }
    CommandPacket order{};
    order.target_heading_deg = static_cast<float>(e.ordered_heading_deg.value_or(e.heading_deg));
    order.target_speed_kts = static_cast<float>(knots);
    apply_helm_order(e, order);
}

void Simulation::end_hold(Entity& e, bool resume) {
    const auto speed = std::exchange(e.route_resume_kts, std::nullopt);
    e.route_hold_until_sec = -1.0;
    // Not when somebody has ordered another speed since.
    if (resume && speed && !e.damage.bridge_out && (e.steers_gradually() ? e.ordered_speed_kts.value_or(e.speed_kts) : e.speed_kts) == 0.0)
        set_route_speed(e, *speed);
}

// Keeps going round the point, at a distance it can turn in.
void Simulation::circle_point(Entity& e) {
    if (e.speed_kts < 0.5 || e.astern) return;
    circle(e, e.route.front().lon, e.route.front().lat, 1.0);
}

void Simulation::circle(Entity& e, double lon, double lat, double radius) {
    if (e.handles_as_ship())
        radius = std::max(radius, 2.0 * units::m_to_nm(game_ship_handling::turning(e.hull(), e.submerged(), false).advance_yd * game_ship_handling::YARD_M));
    else if (e.flight.fitted()) radius = std::max(radius, 2.0 * turn_radius_nm(e));
    const auto way = geo::offset(e, geo::Place{lon, lat});
    const double course = std::fmod(way.course() + 90.0 * std::min(1.5, radius / std::max(0.01, way.nm())), 360.0);
    steer_vehicle(e, course);
}

// How close to a waypoint of its path (GR-047) a missile turns to the next. It flies over the
// point, but one it can no longer turn onto counts as passed: it would circle it.
double Simulation::waypoint_reach_nm(const Entity& e, double dt_sec) {
    const double step = e.speed_kts * dt_sec / 3600.0;
    if (e.missile_launch.path.empty()) return step;
    const double radius = game_flight::turn_radius_nm(game_missile_flight::turn_rate(e.speed_kts), e.speed_kts);
    const auto& [x, y] = e.missile_launch.path.front();
    const double range = geo::distance(e, geo::Place{x, y});
    if (range < 2.1 * radius && std::abs(std::remainder(heading_to(e, x, y) - e.heading_deg, 360.0)) > 90.0) return range + 0.01;
    return step;
}

// GR-033: the helm answers over time.
void Simulation::handle_ship(Entity& e, double dt_sec) {
    namespace handling = game_ship_handling;
    const double limit = speed_limit_kts(e);
    if (!e.ordered_speed_kts && e.speed_kts > limit) e.ordered_speed_kts = e.astern ? -e.speed_kts : e.speed_kts;
    const bool crash = e.helm == HelmMode::CrashStop;
    handling::Helm helm;
    helm.course_deg = e.lookout_course_deg >= 0.0 ? e.lookout_course_deg : e.ordered_heading_deg.value_or(e.heading_deg);
    helm.speed_kts = e.ordered_speed_kts.value_or(e.astern ? -e.speed_kts : e.speed_kts);
    if (e.flying_course_deg >= 0.0 && e.lookout_course_deg < 0.0 && !crash) { helm.course_deg = e.flying_course_deg; helm.speed_kts = e.flying_speed_kts; } // GR-057.
    else if (e.formation_limit_kts >= 0.0 && !crash && !e.ramming_id && !e.steers_evasively() && e.runs_until_sec < sim_time) { // GR-089.
        const bool held = helm.speed_kts > e.formation_limit_kts && limit > e.formation_limit_kts;
        if (held) helm.speed_kts = e.formation_limit_kts;
        // Once for each ship that holds it up.
        if (held && e.formation_told != e.formation_slowest && std::min(limit, e.ordered_speed_kts.value_or(0.0)) > e.formation_limit_kts + 1.0) {
            e.formation_told = e.formation_slowest;
            if (const Entity* slowest = find_by_id(e.formation_slowest)) tell_damage(e, "HELM", std::string("holds back so that ") + slowest->name + " can keep up");
        }
    }
    if (e.formation_limit_kts < 0.0) e.formation_told = 0;
    if (e.lookout_backing) helm.speed_kts = -game_grounding::BACKING_KTS;
    // Emergency collision/grounding avoidance and crash stops are never queued.
    if (e.damage.bridge_degraded && e.lookout_course_deg < 0.0 && !crash) {
        if (e.damage.bridge_out) helm.course_deg = e.heading_deg;
        else helm.course_deg = e.damage.bridge_helm.course(e.heading_deg, helm.course_deg, sim_time);
    } else if (e.damage.bridge_degraded) e.damage.bridge_helm = {};
    helm.limit_kts = limit;
    helm.hard = e.helm == HelmMode::Hard;
    helm.crash_stop = crash;
    helm.coasting = e.damage.power_out || e.damage.abandoned();
    helm.quiet = e.submerged() && !helm.hard && !crash;
    helm.submerged = e.submerged();
    helm.jammed = e.damage.rudder_jammed;
    helm.steering_disabled = e.damage.rudder_disabled;
    handling::Motion motion{e.heading_deg, e.astern ? -e.speed_kts : e.speed_kts, e.rudder};
    const double before = std::abs(motion.speed_kts);
    handling::advance(motion, e.hull(), helm, dt_sec);
    e.heading_deg = motion.heading_deg;
    e.rudder = motion.rudder;
    e.astern = motion.speed_kts < 0.0;
    e.speed_kts = std::abs(motion.speed_kts);
    // Reversed or hard-driven propellers are heard.
    e.labouring = e.blowing || (crash && before > 0.0) || (e.submerged() && helm.hard && e.speed_kts > before);
    if (crash && e.speed_kts <= 0.0) {
        e.helm = HelmMode::Standard;
        e.ordered_speed_kts = 0.0;
    }
    if (e.vertical.em_mast_deployed && e.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS) {
        e.vertical.em_mast_deployed = false;
        log_event("HELM: [%s] %s mast lowered above %.0f kt", side_str(e.side), e.name,
            game_vertical_motion::MAX_MAST_SPEED_KTS);
    }
    if (e.vertical.snorkel_deployed && e.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS) {
        e.vertical.snorkel_deployed = false;
        tell_damage(e, "HELM", "snorkel lowered above 15 kt, diesels stopped");
    }
    if (!e.astern) { e.astern_sec = 0.0; return; }
    // A cable astern of the ship ends up under it.
    const auto towed = std::find_if(e.sonars.begin(), e.sonars.end(), [&](const SonarSensorRuntime& sonar) {
        return (sonar.array_type == SonarArrayType::Towed || sonar.array_type == SonarArrayType::VariableDepth) &&
            sonar_array_ready(e, sonar); });
    if (towed == e.sonars.end()) return;
    e.astern_sec += dt_sec;
    if (e.astern_sec < handling::TURN_SEC) return;
    e.astern_sec = 0.0;
    if (damage_die(e, 100) <= handling::TOWED_LOSS_CHANCE * 100) {
        tell_damage(e, "HELM", std::string(towed->name) + " lost: going astern cut its cable");
        e.sonars.erase(towed);
        sensors_changed(e);
    }
    if (damage_die(e, 100) <= handling::TOWED_FOULS_CHANCE * 100) {
        std::vector<std::string> report;
        engineering_hit(e, report);
        update_speed_limit(e);
        tell_damage(e, "HELM", "propeller fouled by the sonar cable");
    }
}

// GR-037: the battery runs down under water and fills while the diesels run.
void Simulation::run_battery(Entity& e, double dt_sec) {
    namespace power = game_submarine_battery;
    if (!e.battery.fitted()) return;
    const bool diesels = e.diesels_running() && !e.damage.power_out;
    const bool was_exhausted = e.battery.exhausted, was_full = e.battery.charge >= e.battery.capacity;
    const bool had_aip = e.battery.aip_left > 0.0;
    power::advance(e.battery, e.speed_kts, e.base_max_speed_kts, diesels, dt_sec);
    if (had_aip && e.battery.aip_left <= 0.0) tell_damage(e, "BATTERY", "air-independent power used up");
    if (diesels && !was_full && e.battery.charge >= e.battery.capacity) tell_damage(e, "BATTERY", "fully charged");
    if (e.battery.exhausted && !was_exhausted)
        tell_damage(e, "BATTERY", e.battery.aip_left > 0.0 ? "empty; air-independent power gives 6 kt at most"
            : "empty; the boat drifts until it snorkels or surfaces");
    constexpr double WARN_AT[]{0.5, 0.25, 0.1};
    int warning = 0;
    for (const double level : WARN_AT) if (e.battery.level() < level) ++warning;
    if (warning > e.battery_warning && !diesels && !e.battery.exhausted)
        tell_damage(e, "BATTERY", "below " + std::to_string(static_cast<int>(WARN_AT[warning - 1] * 100.0 + 0.5)) + "%");
    e.battery_warning = warning;
}

void Simulation::obey_depth_limit(Entity& e) {
    if (!e.is_submarine || !e.vertical_limits.controllable || e.vertical.domain == OperatingDomain::Air) return;
    const double deepest = e.depth_limit_m();
    const double wanted = e.vertical.ordered_elevation_m.value_or(-e.vertical.depth_m);
    if (-wanted <= deepest) return;
    e.vertical.ordered_elevation_m = deepest > 0.0 ? -deepest : 0.0;
    tell_damage(e, "HELM", deepest > 0.0 ? "must come shallow" : "must surface");
}

double Simulation::heading_to(const Entity& from, double lon, double lat) {
    return geo::bearing(from, geo::Place{lon, lat});
}

std::optional<double> Simulation::shore_between(geo::Place from, geo::Place to) const {
    if (!coastline) return std::nullopt;
    return coastline->shore_between(from.lat, from.lon, to.lat, geo::onto_side_of(from, to));
}

// Distance to land on a course, at most reach.
double Simulation::sea_room_nm(double x, double y, double course_deg, double reach_nm) const {
    return reach_nm * shore_between({x, y}, geo::ahead(geo::Place{x, y}, course_deg, reach_nm)).value_or(1.0);
}

// GR-046: the sea here. A scenario that names a depth means it for the whole sea.
std::optional<DepthBand> Simulation::water_at(geo::Place at) const {
    if (sonar_conditions.water_depth_m > 0.0) return DepthBand{sonar_conditions.water_depth_m, sonar_conditions.water_depth_m};
    if (!sea_depths) return std::nullopt;
    return sea_depths->at(at.lat, at.lon);
}

// Zero where it is unknown, which counts as deep but gives no long sonar paths.
double Simulation::water_depth_m(double lon, double lat) const {
    const auto water = water_at({lon, lat});
    return water ? water->middle_m() : 0.0;
}

// Keeps a submarine off the bottom, here and a little way ahead.
void Simulation::mind_sea_floor(Entity& e, bool under_way) {
    if (!e.is_submarine || !e.vertical_limits.controllable || sonar_conditions.water_depth_m > 0.0 || !sea_depths) return;
    double deepest = e.hull_depth_m;
    for (const double nm : {0.0, 0.5, 1.0}) {
        if (nm > 0.0 && e.speed_kts < 0.5) break;
        if (const auto water = water_at(geo::ahead(e, e.course_made_good_deg(), nm)))
            deepest = std::min(deepest, game_vertical_motion::deepest_above_bottom(std::max(0.1, water->from_m), e.small_boat));
    }
    e.vertical_limits.min_elevation_m = -deepest;
    if (!under_way) return;
    const bool too_deep = e.vertical.depth_m > deepest + 0.5;
    if (too_deep && !e.vertical.ordered_elevation_m) e.vertical.ordered_elevation_m = -e.vertical.depth_m;
    if (too_deep && !e.shoal_reported)
        tell_damage(e, "HELM", deepest > 0.0 ? "shoal water, comes up to " + std::to_string(static_cast<int>(deepest)) + " m" : "too shallow to stay submerged, surfacing");
    e.shoal_reported = too_deep;
}

// How far a vessel can go this way: to the shore, or for a submerged boat to
// water it cannot stay submerged in.
double Simulation::room_nm(const Entity& e, double course_deg, double reach_nm, bool mines) const {
    double room = sea_room_nm(e.lon, e.lat, course_deg, reach_nm);
    if (mines && mines_known()) room = std::min(room, own_field_ahead_nm(e, course_deg, reach_nm)); // GR-113, GR-127.
    if (!e.submerged() || sonar_conditions.water_depth_m > 0.0 || !sea_depths) return room;
    for (double nm = 0.5; nm < room; nm += 0.5) {
        const auto water = water_at(geo::ahead(e, course_deg, nm));
        if (water && game_vertical_motion::deepest_above_bottom(std::max(0.1, water->from_m), e.small_boat) <= 0.0) return nm;
    }
    return room;
}

// Any order to move, by whoever gives it, starts the engines.
void Simulation::get_underway(Entity& e) {
    if (e.readiness == game_underway::Readiness::Ready) return;
    if (e.underway_at_sec < 0.0) {
        if (e.ordered_speed_kts.value_or(0.0) == 0.0) return;
        const double wait = game_underway::time_sec(e.acoustic_propulsion_type, e.readiness, e.hull().size,
            [&](int sides) { return damage_die(e, sides); });
        e.underway_at_sec = sim_time + wait;
        tell_damage(e, "HELM", "getting underway, engines ready in about " + std::to_string(std::max(1, static_cast<int>(std::lround(wait / 60.0)))) + " min");
    }
    if (sim_time < e.underway_at_sec) return;
    e.readiness = game_underway::Readiness::Ready;
    e.underway_at_sec = -1.0;
    tell_damage(e, "HELM", "engines ready");
}

static constexpr double WAITING_KTS = 0.5; // GR-129: off a mined strait.
void Simulation::keep_lookout(Entity& e) {
    namespace ground = game_grounding;
    if ((!coastline && !sea_depths && !mines_known()) || !e.handles_as_ship()) return;
    if (e.aground_until_sec >= 0.0) {
        if (sim_time < e.aground_until_sec) return;
        e.aground_until_sec = -1.0;
        tell_damage(e, "HELM", "afloat again");
    }
    if (sim_time < e.next_lookout_sec) return;
    e.next_lookout_sec = sim_time + ground::LOOKOUT_SEC;
    const bool alone = unattended.contains(e.side) || e.vehicle_waits() || !e.following.empty() || e.computer_commanded; // Nobody at the helm to do it.
    const bool steers_clear = alone && !e.ramming_id && !e.damage.bridge_out && e.ordered_speed_kts.value_or(e.speed_kts) > 0.0;
    if (!steers_clear) {
        e.lookout_course_deg = -1.0; e.lookout_side = 0; e.lookout_limit_kts = 0.0; e.lookout_backing = false;
        // A player's ship on a route goes round mines, and through safe lanes, by herself. By hand she goes where she is told.
        if (!alone && !e.route.empty() && mines_known() && !e.laying.type && !e.ramming_id && !e.damage.bridge_out) {
            const double wanted = e.ordered_heading_deg.value_or(e.heading_deg);
            const auto way = course_clear_of_mines(e, wanted);
            if (way.turns) e.lookout_course_deg = way.course_deg;
            if (way.turns && !e.mines_reported) tell_damage(e, "HELM", way.waits ? "waits: there is no way round the mines, and no safe lane" : way.in_lane ? "takes the safe lane through the mines" : "keeps clear of mines on its route");
            if (way.waits) e.lookout_limit_kts = WAITING_KTS;
            e.mines_reported = way.turns;
            if (way.turns) return;
        }
        if (alone || e.speed_kts < 1.0) return;
        const double reach = std::max(e.speed_kts * ground::WARNING_SEC / 3600.0, e.submerged() ? 2.0 : 0.0); // It rises from 1 nm.
        const double room = room_nm(e, e.course_made_good_deg(), reach);
        const bool near = room < reach;
        if (near && !e.land_reported)
            tell_damage(e, "HELM", (mines_known() && own_field_ahead_nm(e, e.course_made_good_deg(), reach) <= room ? "mines ahead, " : e.submerged() ? "land or shoal water ahead, " : "land ahead, ") + std::to_string(std::max(1, static_cast<int>(std::lround(room / e.speed_kts * 60.0)))) + " min");
        e.land_reported = near;
        return;
    }
    const auto clear = mines_known() ? course_clear_of_mines(e, e.ordered_heading_deg.value_or(e.heading_deg)) : MineCourse{e.ordered_heading_deg.value_or(e.heading_deg)};
    const double wanted = clear.course_deg;
    double reach = ground::lookout_nm(e.speed_kts);
    if (!e.route.empty()) // Land beyond the next point does not matter yet.
        reach = std::min(reach, std::max(1.0, geo::distance(e, e.route.front())));
    const double course = ground::clear_course(e.heading_deg, wanted, reach, e.lookout_side,
        [&](double way, double nm) { return room_nm(e, way, nm, !clear.in_lane); });
    e.lookout_course_deg = e.lookout_side || course != e.ordered_heading_deg.value_or(e.heading_deg) ? course : -1.0;
    const double ahead = room_nm(e, e.heading_deg, 3.0, !clear.in_lane);
    const double astern = sea_room_nm(e.lon, e.lat, e.heading_deg + 180.0, 0.5);
    const bool must_turn = std::abs(game_ship_handling::turn_between(e.heading_deg, course)) > 10.0;
    e.lookout_backing = !e.is_submarine && must_turn && astern > 0.2 && ahead < (e.lookout_backing ? ground::BACKED_OFF_NM : ground::BACK_OFF_NM);
    e.lookout_limit_kts = clear.waits ? WAITING_KTS : ahead < 3.0 ? ground::safe_speed_kts(ahead) : 0.0;
}

// The last step took it from the water onto the shore.
void Simulation::meet_shore(Entity& e, double from_x, double from_y) {
    if (!coastline || !e.handles_as_ship() || (e.lon == from_x && e.lat == from_y) || !shore_between({from_x, from_y}, geo::place(e))) return;
    if (!ashore(e)) return; // One that started on land gets off it.
    e.lon = from_x; e.lat = from_y;
    const double speed = e.speed_kts;
    e.speed_kts = 0.0;
    e.aground_until_sec = sim_time + game_grounding::aground_sec(damage_die(e, 6), damage_die(e, 6));
    e.route.clear(); e.following.clear(); e.ramming_id = 0; e.lookout_course_deg = -1.0; e.lookout_backing = e.land_reported = false;
    if (!unattended.contains(e.side)) e.ordered_speed_kts = 0.0; // Not straight back onto the shore.
    tell_damage(e, "DAMAGE", "ran aground, about " + std::to_string(static_cast<int>((e.aground_until_sec - sim_time) / 60.0)) + " min to float free");
    apply_hull_damage(e, game_grounding::damage(damage_die(e, 6), speed), "Grounding", {game_critical_hits::Cause::Collision});
}

// Whether a ship or submarine is on land, as far as the coastline can tell.
bool Simulation::ashore(const Entity& e) const {
    if (!coastline || e.is_missile || e.land_base || e.vertical.domain == OperatingDomain::Air) return false;
    return coastline->is_land(e.lat, e.lon);
}
