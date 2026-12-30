// Air-to-air combat: the pilot at close range (GR-094), guns (GR-096) and what a missile makes of an aircraft (GR-090).
// Part of class Simulation (sim_core.hpp). What the pilot decides is in shared/doctrine/dogfight.cpp.
#include "sim_core.hpp"
#include "doctrine/assess.hpp"
#include "doctrine/dogfight.hpp"

namespace {
constexpr double THINKS_SEC = 1.0, THINKS_CLOSE_SEC = 0.25, TELLS_AGAIN_SEC = 30.0;
constexpr double SEEN_LATELY_SEC = 15.0; // Lookouts report every ten seconds.
constexpr double METRES_PER_NM = 1852.0;
constexpr double LOWEST_M = 300.0; // He does not follow anybody below this.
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
            std::hypot(known.estimated_x_nm - e.x_nm, known.estimated_y_nm - e.y_nm) > 2.0 * std::max(dogfights.clear_nm, dogfights.fight_nm)) continue;
        const auto contact = told_of(e, id, known);
        if (!contact || !is_positional(contact->kind) || contact->uncertainty_major_nm > dogfights.vague_nm ||
            sim_time - contact->last_position_sec > dogfights.out_of_sight_sec) continue;
        doctrine::Opponent o;
        const Entity* seen = find_by_id(id);
        if (seen && seen->alive && keeps_eyes_on(e, *seen)) { // He looks at it: no need to guess.
            found.push_back({id, seen->x_nm, seen->y_nm, seen->heading_deg, seen->speed_kts, seen->vertical.altitude_m});
            continue;
        }
        o.id = id; o.x_nm = contact->estimated_x_nm; o.y_nm = contact->estimated_y_nm;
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
    const bool close = std::any_of(opponents.begin(), opponents.end(), [&](const auto& o) { return std::hypot(o.x_nm - e.x_nm, o.y_nm - e.y_nm) <= dogfights.break_nm; });
    state.next_sec = sim_time + (close ? THINKS_CLOSE_SEC : THINKS_SEC);
    if (opponents.empty()) return ends();

    const double altitude = altitude_of(e);
    const auto& band = spec.bands[flying::band_index(altitude)];
    doctrine::Pilot pilot;
    pilot.x_nm = e.x_nm; pilot.y_nm = e.y_nm; pilot.heading_deg = e.heading_deg; pilot.speed_kts = e.speed_kts;
    pilot.top_kts = speed_limit_kts(e); pilot.military_kts = std::min(band.military, pilot.top_kts);
    pilot.best_kts = spec.performance.fitted() ? flying::long_turn_kts(spec.performance, e.flight.mass_kg(), altitude) : pilot.military_kts;
    pilot.turn_radius_nm = turn_radius_nm(e);
    const bool evades = e.doctrine[DoctrineField::Evade], busy = e.flight.returning_to || e.flight.refuel_from;
    pilot.may_attack = !busy && spec.maneuver >= (is_fighter(e, false) ? dogfights.least_rating : dogfights.least_with_gun) && (is_fighter(e, true) || state.rounds > 0) &&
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
    pilot.friends = static_cast<int>(std::count_if(entities.begin(), entities.end(), [&](const Entity& other) {
        return other.alive && other.id != e.id && other.side == e.side && is_fighter(other, true) && distance(e, other) <= dogfights.fight_nm; }));
    pilot.before = state.plan;

    const auto plan = doctrine::dogfight(pilot, opponents, dogfights);
    if (!plan.active()) return ends();
    if (plan.move != pilot.before.move || plan.opponent != pilot.before.opponent) {
        if (plan.move != pilot.before.move || sim_time - state.told_sec > TELLS_AGAIN_SEC) {
            const auto* contact = contact_for(e.side, plan.opponent);
            const std::string who = contact ? contact_designators.format(contact->contact_type, contact->track_number) : "an aircraft";
            tell_damage(e, "PILOT", (plan.move == game_dogfight::Move::Attack ? "turns to get behind " : plan.move == game_dogfight::Move::Break ? "breaks: behind him is "
                : pilot.short_of_fuel ? "short of fuel, leaves the fight with " : is_fighter(e, true) ? "outnumbered, leaves the fight with " : "no missiles left, leaves the fight with ") + who);
            state.told_sec = sim_time;
        }
    }
    state.plan = plan;
    if (plan.height_m && e.vertical_limits.controllable) {
        if (!state.climbs) { state.ordered_height_m = e.vertical.ordered_elevation_m; state.climbs = true; }
        e.vertical.ordered_elevation_m = std::clamp(std::max(*plan.height_m, LOWEST_M), std::min(LOWEST_M, e.vertical_limits.max_elevation_m), e.vertical_limits.max_elevation_m);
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
    return is_fighter(pilot, false) && std::abs(std::remainder(heading_to(pilot, other.x_nm, other.y_nm) - pilot.heading_deg, 360.0)) > 180.0 - dogfights.blind_deg;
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
    const double lead_x = target->x_nm + std::sin(target->heading_deg * game_esm::rad) * ahead, lead_y = target->y_nm + std::cos(target->heading_deg * game_esm::rad) * ahead;
    if (std::abs(std::remainder(heading_to(e, lead_x, lead_y) - e.heading_deg, 360.0)) > skill.aim_within_deg) return not_now();
    if (state.aims_since_sec < 0.0) state.aims_since_sec = sim_time;
    if (sim_time - state.aims_since_sec < skill.steady_sec || sim_time < state.fires_again_sec) return;

    const int fired = std::min(state.rounds, std::max(1, static_cast<int>(std::lround(state.gun.per_minute / 60.0 * skill.burst_sec))));
    state.rounds -= fired;
    note_shot(e, *target);
    state.fires_again_sec = sim_time + skill.burst_sec + skill.pause_sec;
    const auto& body = target->dogfight;
    const double off_tail = std::abs(std::remainder(target->heading_deg - heading_to(e, target->x_nm, target->y_nm), 360.0)), g = turn_g(*target);
    const double area = gunnery::area_m2(body.length_m > 0.0 ? body.length_m : 18.0, body.span_m > 0.0 ? body.span_m : 12.0, body.height_m > 0.0 ? body.height_m : 4.5, off_tail, g);
    const double expected = fired * gunnery::share_of_hits(skill, range, flight, g, area);
    const int hits = gunnery::hits(expected, weapon_roll(e, target->id, 60));
    const auto* contact = contact_for(e.side, target->id);
    const std::string who = contact ? contact_designators.format(contact->contact_type, contact->track_number) : "an aircraft";
    tell_damage(e, "GUN", "fires " + std::to_string(fired) + " rounds at " + who + (hits ? ", hits" : ", misses") + "; " + std::to_string(state.rounds) + " left");
    log_event("GUN: #%u at #%u from %.0f m, %.0f deg off the tail, %.1f g: %.1f hits expected, %d", e.id, target->id, range, off_tail, g, expected, hits);
    if (hits == 0) return;
    target->dogfight.shell_damage += hits * gunnery::shell_dp(skill, state.gun.shell_kg);
    if (target->dogfight.shell_damage < target->dp) { tell_damage(*target, "HIT", "hit by gunfire"); return; }
    game_critical_hits::Source source;
    source.cause = game_critical_hits::Cause::Gun;
    apply_hull_damage(*target, target->dogfight.shell_damage, state.gun.name.c_str(), source);
}

// ---- GR-090: air-to-air missiles ----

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
    const air::Shot shot{m.air_rating.value_or(0.0), m.guidance_generation, m.infrared, m.radar_generation, m.sea_skimmer_capable ? 0 : m.sea_skimmer_partial ? 1 : 2};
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
