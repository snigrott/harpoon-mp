// The pilot at close range (GR-094): what he knows, and carrying out what he decides.
// Part of class Simulation (sim_core.hpp). The decision is in shared/doctrine/dogfight.cpp.
#include "sim_core.hpp"
#include "doctrine/assess.hpp"
#include "doctrine/dogfight.hpp"

namespace {
constexpr double THINKS_SEC = 1.0, TELLS_AGAIN_SEC = 30.0;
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
    state.next_sec = sim_time + THINKS_SEC;
    const auto opponents = opponents_of(e);
    if (opponents.empty()) return ends();

    const double altitude = altitude_of(e);
    const auto& band = spec.bands[flying::band_index(altitude)];
    doctrine::Pilot pilot;
    pilot.x_nm = e.x_nm; pilot.y_nm = e.y_nm; pilot.heading_deg = e.heading_deg; pilot.speed_kts = e.speed_kts;
    pilot.top_kts = speed_limit_kts(e); pilot.military_kts = std::min(band.military, pilot.top_kts);
    pilot.best_kts = spec.performance.fitted() ? flying::long_turn_kts(spec.performance, e.flight.mass_kg(), altitude) : pilot.military_kts;
    pilot.turn_radius_nm = turn_radius_nm(e);
    const bool evades = e.doctrine[DoctrineField::Evade], busy = e.flight.returning_to || e.flight.refuel_from;
    pilot.may_attack = !busy && spec.maneuver >= dogfights.least_rating && is_fighter(e, true) &&
        static_cast<WeaponControlStatus>(e.doctrine[DoctrineField::WeaponsAir]) != WeaponControlStatus::Hold;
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
