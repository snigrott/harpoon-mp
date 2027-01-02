// Air-to-air combat: the pilot at close range (GR-094), guns (GR-096) and what a missile makes of an aircraft (GR-090).
// Part of class Simulation (sim_core.hpp). What the pilot decides is in shared/doctrine/dogfight.cpp.
#include "../geo.hpp"
#include "sim_core.hpp"
#include "doctrine/assess.hpp"
#include "doctrine/dogfight.hpp"
#include "doctrine/gunner.hpp"

namespace {
constexpr double THINKS_SEC = 1.0, THINKS_CLOSE_SEC = 0.25, TELLS_AGAIN_SEC = 30.0;
constexpr double SEEN_LATELY_SEC = 15.0; // Lookouts report every ten seconds.
constexpr double METRES_PER_NM = 1852.0;
}

bool Simulation::is_fighter(const Entity& e, bool armed) {
    return e.vertical.domain == OperatingDomain::Air && !e.is_missile && !e.unmanned.fitted &&
        std::any_of(e.weapon_inventory.begin(), e.weapon_inventory.end(), [&](const WeaponInventoryItem& w) { return w.payload.air_rating && (!armed || w.quantity > 0); });
}

// Hostile aircraft, and unknown ones for who may fire freely, as this one's crew knows them (GR-082), if that is fresh and exact enough to fly by.
// The radar of a turning fighter looks elsewhere for a while: he goes on to where the other should be.
std::vector<doctrine::Opponent> Simulation::opponents_of(const Entity& e) const {
    std::vector<doctrine::Opponent> found;
    const bool free = static_cast<WeaponControlStatus>(e.doctrine[DoctrineField::WeaponsAir]) == WeaponControlStatus::Free;
    for (const auto& [id, known] : contacts_of(e.side)) {
        if (known.ended || doctrine::to_be_spared(known.affiliation, free) || contact_aging::kind_of(known) != contact_aging::Kind::Aircraft ||
            geo::distance(e, geo::estimated(known)) > 2.0 * std::max(dogfights.clear_nm, dogfights.fight_nm)) continue;
        const auto contact = told_of(e, id, known);
        if (!contact || !is_positional(contact->kind) || contact->uncertainty_major_nm > dogfights.vague_nm ||
            sim_time - contact->last_position_sec > dogfights.out_of_sight_sec) continue;
        doctrine::Opponent o;
        const Entity* seen = find_by_id(id);
        if (seen && seen->alive && keeps_eyes_on(e, *seen)) { // He looks at it: no need to guess.
            found.push_back({id, seen->lon, seen->lat, seen->heading_deg, seen->speed_kts, seen->vertical.altitude_m});
            continue;
        }
        o.id = id; o.lon = contact->estimated_lon; o.lat = contact->estimated_lat;
        if (contact->motion_known) { o.heading_deg = contact->estimated_heading_deg; o.speed_kts = contact->estimated_speed_kts; }
        if (contact->height_time_sec >= 0.0 && sim_time - contact->height_time_sec <= CONTACT_HEIGHT_VALID_SEC) o.height_m = contact->height_m;
        found.push_back(o);
    }
    return found;
}

// True while the pilot steers by himself instead of by his orders.
bool Simulation::mind_dogfight(Entity& e) {
    namespace flying = game_flight;
    auto& state = e.dogfight;
    const auto& spec = e.flight.spec;
    const auto ends = [&] {
        if (state.climbs) { e.vertical.ordered_elevation_m = state.ordered_height_m; state.climbs = false; }
        state.plan = {};
        return false;
    };
    if (spec.rotary() || e.unmanned.fitted || !e.alive || steers_clear(e) || sim_time < state.obeys_until_sec) return state.plan.active() || state.climbs ? ends() : false;
    if (sim_time < state.next_sec) return state.plan.active();
    const auto opponents = opponents_of(e);
    const bool close = std::any_of(opponents.begin(), opponents.end(), [&](const auto& o) { return geo::distance(e, o) <= dogfights.break_nm; });
    state.next_sec = sim_time + (close ? THINKS_CLOSE_SEC : THINKS_SEC);
    if (opponents.empty()) return ends();

    const double altitude = altitude_of(e);
    const auto& band = spec.bands[flying::band_index(altitude)];
    doctrine::Pilot pilot;
    pilot.lon = e.lon; pilot.lat = e.lat; pilot.heading_deg = e.heading_deg; pilot.speed_kts = e.speed_kts;
    pilot.top_kts = speed_limit_kts(e); pilot.military_kts = std::min(band.military, pilot.top_kts);
    pilot.best_kts = spec.performance.fitted() ? flying::long_turn_kts(spec.performance, e.flight.mass_kg(), altitude) : pilot.military_kts;
    pilot.turn_radius_nm = turn_radius_nm(e);
    const bool evades = e.doctrine[DoctrineField::Evade], busy = e.flight.returning_to || e.flight.refuel_from;
    const bool damaged = lost_share(e) >= dogfights.goes_home_from;
    pilot.may_attack = !busy && !damaged && spec.maneuver >= (is_fighter(e, false) ? dogfights.least_rating : dogfights.least_with_gun) && (is_fighter(e, true) || state.rounds > 0) &&
        static_cast<WeaponControlStatus>(e.doctrine[DoctrineField::WeaponsAir]) != WeaponControlStatus::Hold;
    pilot.only_gun = !is_fighter(e, true);
    if (state.rounds > 0) {
        pilot.gun_reach_nm = dogfights.gun.farthest_m / METRES_PER_NM;
        pilot.shell_kts = state.gun.muzzle_mps / units::knots_to_mps(1.0);
    }
    pilot.trail_nm = pilot.only_gun ? 0.5 * (dogfights.gun.nearest_m + 0.5 * dogfights.gun.farthest_m) / METRES_PER_NM : dogfights.missile_trail_nm;
    pilot.may_break = evades;
    pilot.may_leave = evades && !busy && is_fighter(e, false);
    pilot.short_of_fuel = e.flight.told >= flying::Fuel::Joker;
    pilot.height_m = e.vertical.altitude_m;
    for (const Entity& other : entities)
        if (other.alive && other.id != e.id && other.side == e.side && is_fighter(other, true) && distance(e, other) <= dogfights.fight_nm)
            pilot.friends.push_back({other.id, other.lon, other.lat, other.heading_deg, other.vertical.altitude_m, other.dogfight.plan.move == game_dogfight::Move::Attack ? other.dogfight.plan.opponent : 0u});
    pilot.before = state.plan;

    const auto plan = doctrine::dogfight(pilot, opponents, dogfights);
    if (!plan.active()) return ends();
    if (plan.move != pilot.before.move || plan.opponent != pilot.before.opponent) {
        if (plan.move != pilot.before.move || sim_time - state.told_sec > TELLS_AGAIN_SEC) {
            const auto* contact = contact_for(e.side, plan.opponent);
            const std::string who = contact ? name_known(*contact) : "an aircraft";
            const Entity* helped = plan.helps ? find_by_id(plan.helps) : nullptr;
            tell_damage(e, "PILOT", (helped ? "helps " + std::string(helped->name) + ", turns to get behind " : plan.move == game_dogfight::Move::Attack ? std::string("turns to get behind ") : plan.move == game_dogfight::Move::Break ? "breaks: behind him is "
                : pilot.short_of_fuel ? "short of fuel, leaves the fight with " : damaged ? "damaged, leaves the fight with " : is_fighter(e, true) ? "outnumbered, leaves the fight with " : "no missiles left, leaves the fight with ") + who);
            state.told_sec = sim_time;
        }
    }
    state.plan = plan;
    if (plan.height_m && e.vertical_limits.controllable) {
        if (!state.climbs) { state.ordered_height_m = e.vertical.ordered_elevation_m; state.climbs = true; }
        e.vertical.ordered_elevation_m = std::clamp(std::max(*plan.height_m, dogfights.lowest_m), std::min(dogfights.lowest_m, e.vertical_limits.max_elevation_m), e.vertical_limits.max_elevation_m);
    }
    return true;
}

// GR-096: how hard it turns at the moment.
double Simulation::turn_g(const Entity& e) {
    const double sideways = units::knots_to_mps(e.speed_kts) * std::abs(e.dogfight.turn_deg_per_sec) * game_esm::rad / game_air_gun::EARTH_GRAVITY;
    return std::sqrt(1.0 + sideways * sideways);
}

// Nobody in a fighter sees what is right behind it.
bool Simulation::behind_his_back(const Entity& pilot, const Entity& other) const {
    return is_fighter(pilot, false) && std::abs(std::remainder(heading_to(pilot, other.lon, other.lat) - pilot.heading_deg, 360.0)) > 180.0 - dogfights.blind_deg;
}

// Seen by himself, close, and not lost behind him since: a pilot does not take his eyes off it.
bool Simulation::keeps_eyes_on(const Entity& pilot, const Entity& other) const {
    if (distance(pilot, other) > dogfights.eyes_nm || behind_his_back(pilot, other)) return false;
    const auto side = platform_contacts.find(pilot.side);
    if (side == platform_contacts.end()) return false;
    const auto log = side->second.find(pilot.id);
    if (log == side->second.end()) return false;
    const auto record = log->second.find(other.id);
    return record != log->second.end() && std::any_of(record->second.visual_observations.begin(), record->second.visual_observations.end(),
        [&](const auto& seen) { return sim_time - seen.time_sec <= SEEN_LATELY_SEC; });
}

// GR-119: in a fight he climbs and dives as steeply as he can; afterwards as ever.
game_vertical_motion::Limits Simulation::climb_limits(const Entity& e) const {
    auto limits = e.vertical_limits;
    if (!e.dogfight.plan.active() || !e.flight.spec.performance.fitted()) return limits;
    const double along = units::knots_to_mps(e.speed_kts);
    limits.climb_mps = std::max(limits.climb_mps, along * std::sin(dogfights.climb_deg * game_esm::rad));
    limits.descent_mps = std::max(limits.descent_mps, along * std::sin(dogfights.dive_deg * game_esm::rad));
    limits.acceleration_mps2 = std::max(limits.acceleration_mps2, dogfights.pull_mps2);
    return limits;
}

// Height for speed: what the last step up or down did to it.
void Simulation::trade_height(Entity& e, bool fights, double dt_sec) {
    auto& state = e.dogfight;
    const double height = altitude_of(e), up = state.height_before_m ? height - *state.height_before_m : 0.0;
    state.height_before_m = height;
    state.climb_mps = dt_sec > 0.0 ? up / dt_sec : 0.0;
    if (!fights || !e.flight.spec.performance.fitted()) return;
    const double along = std::max(units::knots_to_mps(e.speed_kts), 30.0);
    e.speed_kts = std::clamp(e.speed_kts - game_air_gun::EARTH_GRAVITY * up / along / units::knots_to_mps(1.0), std::min(minimum_kts(e), e.speed_kts), std::max(speed_limit_kts(e), e.speed_kts));
}

// The gun: fired when the nose is on the lead long enough. Where the shells go is decided by the
// real aircraft, not by what he believes.
void Simulation::mind_gun(Entity& e) {
    namespace gunnery = game_air_gun;
    auto& state = e.dogfight;
    const auto& skill = dogfights.gun;
    Entity* target = state.plan.move == game_dogfight::Move::Attack && state.rounds > 0 ? find_by_id(state.plan.opponent) : nullptr;
    const auto not_now = [&] { state.aims_since_sec = -1.0; };
    if (!target || !target->alive || target->is_missile || target->vertical.domain != OperatingDomain::Air || !keeps_eyes_on(e, *target)) return not_now();
    const double height = altitude_of(*target) - altitude_of(e), range = std::hypot(distance(e, *target) * METRES_PER_NM, height);
    if (range < skill.nearest_m || range > skill.farthest_m) return not_now();
    const double shell_mps = state.gun.muzzle_mps + units::knots_to_mps(e.speed_kts), flight = range / shell_mps;
    const double ahead = units::knots_to_mps(target->speed_kts) * flight / METRES_PER_NM;
    if (std::abs(std::remainder(geo::bearing(e, geo::ahead(*target, target->heading_deg, ahead)) - e.heading_deg, 360.0)) > skill.aim_within_deg) return not_now();
    // GR-119: up and down the nose goes along the way he flies; the other climbs or dives on until the shells are there.
    const double nose = std::atan2(state.climb_mps, units::knots_to_mps(std::max(e.speed_kts, 1.0))), there = std::asin(std::clamp((height + target->dogfight.climb_mps * flight) / range, -1.0, 1.0));
    if (std::abs(there - nose) / game_esm::rad > skill.aim_within_deg + dogfights.pulls_deg) return not_now();
    if (state.aims_since_sec < 0.0) state.aims_since_sec = sim_time;
    if (sim_time - state.aims_since_sec < skill.steady_sec || sim_time < state.fires_again_sec) return;

    const int fired = std::min(state.rounds, std::max(1, static_cast<int>(std::lround(state.gun.per_minute / 60.0 * skill.burst_sec))));
    state.rounds -= fired;
    note_shot(e, *target);
    state.fires_again_sec = sim_time + skill.burst_sec + skill.pause_sec;
    const auto& body = target->dogfight;
    const double off_tail = std::abs(std::remainder(target->heading_deg - heading_to(e, target->lon, target->lat), 360.0)), g = turn_g(*target);
    const double area = gunnery::area_m2(body.length_m > 0.0 ? body.length_m : 18.0, body.span_m > 0.0 ? body.span_m : 12.0, body.height_m > 0.0 ? body.height_m : 4.5, off_tail, g);
    const double expected = fired * gunnery::share_of_hits(skill, range, flight, g, area);
    const int hits = gunnery::hits(expected, weapon_roll(e, target->id, 60));
    const auto* contact = contact_for(e.side, target->id);
    const std::string who = contact ? name_known(*contact) : "an aircraft";
    tell_damage(e, "GUN", "fires " + std::to_string(fired) + " rounds at " + who + (hits ? ", hits" : ", misses") + "; " + std::to_string(state.rounds) + " left");
    log_event("GUN: #%u at #%u from %.0f m, %.0f deg off the tail, %.1f g: %.1f hits expected, %d", e.id, target->id, range, off_tail, g, expected, hits);
    if (hits == 0) return;
    hit_by_shells(*target, hits, state.gun);
}

// GR-107: until its damage points are used up it flies on, slower and with wider turns.
void Simulation::hit_by_shells(Entity& target, int hits, const game_air_gun::Gun& gun) {
    auto& damage = target.dogfight.shell_damage;
    const double before = lost_share(target);
    damage += hits * game_air_gun::shell_dp(dogfights.gun, gun.shell_kg);
    if (damage < target.dp) {
        const double now = lost_share(target);
        if (now >= dogfights.goes_home_from && before < dogfights.goes_home_from) target.dogfight.goes_on_damaged = false;
        tell_damage(target, "HIT", "hit by gunfire, " + std::to_string(std::max(1L, std::lround(now * 100.0))) + "% damaged");
        return;
    }
    game_critical_hits::Source source;
    source.cause = game_critical_hits::Cause::Gun;
    apply_hull_damage(target, damage, gun.name.c_str(), source);
}

// GR-107: turrets, tail guns and guns by hand. Each gunner looks for himself; the guns turn with the aircraft.
void Simulation::mind_gunners(Entity& e) {
    namespace gunnery = game_air_gun;
    if (e.dogfight.mounts.empty() || !e.alive) return;
    const auto& skill = dogfights.gunners;
    double farthest = 0.0;
    for (const auto& mount : e.dogfight.mounts) if (mount.rounds > 0) farthest = std::max(farthest, skill.of(mount.aimed).farthest_m);
    if (std::none_of(entities.begin(), entities.end(), [&](const Entity& other) { return other.side != e.side && other.alive && !other.is_missile && other.vertical.domain == OperatingDomain::Air &&
            distance(e, other) * METRES_PER_NM <= farthest; })) return; // Nobody there: saves the rest.
    const auto orders = static_cast<WeaponControlStatus>(e.doctrine[DoctrineField::WeaponsAir]);
    struct Near { const Entity* it; double range_m, bearing_deg, up_deg; bool seen; doctrine::InHisArc view; };
    std::vector<Near> near_by;
    for (const auto& o : opponents_of(e)) {
        const Entity* other = find_by_id(o.id);
        if (!other || !other->alive || other->is_missile || other->vertical.domain != OperatingDomain::Air) continue;
        const double range = std::hypot(distance(e, *other) * METRES_PER_NM, altitude_of(*other) - altitude_of(e));
        if (range <= farthest) near_by.push_back({other, range, heading_to(e, other->lon, other->lat), std::asin(std::clamp((altitude_of(*other) - altitude_of(e)) / std::max(range, 1.0), -1.0, 1.0)) / game_esm::rad, keeps_eyes_on(e, *other),
            {o.id, range, std::abs(std::remainder(heading_to(*other, e.lon, e.lat) - other->heading_deg, 360.0))}});
    }
    for (size_t i = 0; i < e.dogfight.mounts.size(); ++i) {
        auto& mount = e.dogfight.mounts[i];
        const auto& gunner = skill.of(mount.aimed);
        std::vector<doctrine::InHisArc> in_arc;
        if (mount.rounds > 0) for (const auto& n : near_by)
            if (n.range_m <= gunner.farthest_m && (n.seen || mount.aimed == gunnery::Aimed::Radar) &&
                std::cos(std::remainder(n.bearing_deg - e.heading_deg - mount.faces_deg, 360.0) * game_esm::rad) * std::cos(n.up_deg * game_esm::rad) >= std::cos(mount.arc_deg * game_esm::rad)) in_arc.push_back(n.view);
        const uint32_t target_id = doctrine::gunner_fires_at(in_arc, orders, skill.attacks_within_deg);
        if (target_id != mount.target) { mount.target = target_id; mount.aims_since_sec = sim_time; }
        if (!target_id || sim_time - mount.aims_since_sec < skill.steady_sec || sim_time < mount.fires_again_sec) continue;
        Entity* target = find_by_id(target_id);
        const auto& n = *std::find_if(near_by.begin(), near_by.end(), [&](const Near& one) { return one.it->id == target_id; });
        const int fired = std::min(mount.rounds, std::max(1, static_cast<int>(std::lround(mount.gun.per_minute / 60.0 * skill.burst_sec))));
        mount.rounds -= fired;
        mount.fires_again_sec = sim_time + skill.burst_sec + skill.pause_sec;
        note_shot(e, *target);
        gunnery::Skill aim = dogfights.gun;
        aim.scatter_mrad = gunner.scatter_mrad * turn_g(e); // A turning aircraft is a bad place to aim from.
        const auto& body = target->dogfight;
        const double g = turn_g(*target), area = gunnery::area_m2(body.length_m > 0.0 ? body.length_m : 18.0, body.span_m > 0.0 ? body.span_m : 12.0, body.height_m > 0.0 ? body.height_m : 4.5, n.view.nose_off_deg, g);
        const double expected = fired * gunnery::share_of_hits(aim, n.range_m, n.range_m / mount.gun.muzzle_mps, g, area);
        const int hits = gunnery::hits(expected, weapon_roll(e, target_id, 70 + static_cast<int>(i)));
        const auto* contact = contact_for(e.side, target_id);
        const std::string who = contact ? name_known(*contact) : "an aircraft";
        tell_damage(e, "GUN", mount.gun.name + ": " + std::to_string(fired) + " rounds at " + who + (hits ? ", hits" : ", misses") + "; " + std::to_string(mount.rounds) + " left");
        log_event("GUNNER: #%u %s at #%u from %.0f m, %.1f g: %.1f hits expected, %d", e.id, mount.gun.name.c_str(), target_id, n.range_m, g, expected, hits);
        if (hits) hit_by_shells(*target, hits, mount.gun);
    }
}

// ---- GR-090, GR-128: missiles against aircraft and missiles ----

// The best radar that is on and can guide missiles. Zero without one.
int Simulation::fighter_radar_generation(const Entity& aircraft) {
    int best = 0;
    if (aircraft.vertical.domain == OperatingDomain::Air && !aircraft.radar_damaged)
        for (const auto& radar : aircraft.radars)
            if (radar.fire_control_director && radar_sensor::transmitting(aircraft, radar)) best = std::max(best, radar.generation);
    return best;
}

double Simulation::air_missile_chance(const Entity& missile, const Entity& target) const {
    namespace air = game_air_combat;
    const auto& m = missile.munition;
    air::Shot shot{m.air_rating.value_or(0.0), m.guidance_generation, m.infrared, m.radar_generation, m.sea_skimmer_capable ? 0 : m.sea_skimmer_partial ? 1 : 2};
    if (m.from_surface) {
        const Entity* launcher = find_by_id(missile.missile_launcher_id);
        shot.from_surface = true;
        shot.combat_generation = m.man_aimed ? 0 : launcher ? launcher->combat_generation : 1;
        shot.automatic = !m.man_aimed && launcher && launcher->automatic_combat;
        shot.range_nm = launcher ? distance(*launcher, target) : 0.0;
        shot.bearing_shift_deg = m.bearing_shift_deg;
    }
    air::Target at;
    at.missile = target.is_missile;
    at.evades = !target.is_missile && target.evades_missile(sim_time);
    at.turns = !target.is_missile && turn_g(target) >= air_combat.turning_from_g;
    at.maneuver = target.flight.spec.maneuver;
    at.speed_kts = target.speed_kts;
    at.size = static_cast<int>(target.radar_signature);
    at.low = target.vertical.altitude_m.value_or(1.0e9) < game_weapon_employment::SAM_LOW_TARGET_M;
    at.weaves = target.maneuver == game_point_defense::Maneuver::Weaving;
    at.countermeasures = target.missile_countermeasures;
    return air_combat.chance(shot, at);
}
