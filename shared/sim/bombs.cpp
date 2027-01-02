// GR-118, GR-122: bombs, rockets and strafing. The aircraft flies to the target, lets them go, and they land after their fall.
#include "sim_core.hpp"
#include "geo.hpp"
#include "units.hpp"

using strikes::BombKind;

bool Simulation::order_bombs(Entity& plane, const Entity& target, WeaponInventoryItem* weapon, int count, BasePart part, bool automatic) {
    const std::string name = weapon ? weapon->name : plane.dogfight.gun.name; // Without a weapon: the pilot's gun.
    const auto reject = [&](const char* why) {
        if (!automatic) {
            log_event("LAUNCH REJECTED: [%s] %s %s", side_str(plane.side), name.c_str(), why);
            side_weapon_event(plane.side, "NOT DROPPED: " + name + " " + why);
        }
        return false;
    };
    const SideContact* contact = contact_for(plane.side, target.id);
    if (!plane.flight.fitted() || plane.vertical.domain != OperatingDomain::Air) return reject("can only be dropped by an aircraft");
    if (!weapon && plane.dogfight.rounds <= 0) return reject("has no shells left");
    if (!contact || side_fcs_quality(plane.side, target) < FireControlQuality::Positional) return reject("needs to know where the target is");
    if (!target.land_base && (target.vertical.domain != OperatingDomain::Surface || (weapon && !rated_against(plane, *weapon, target)))) return reject("cannot hit such a target");
    auto& run = plane.bomb_run;
    const bool same = run.active() && run.target_id == target.id && run.strafes == !weapon && run.weapon_id == (weapon ? weapon->catalogue_id : 0) && run.part == part;
    if (automatic && same) return false;
    const int before = same ? run.count : 0;
    run = {target.id, weapon ? weapon->catalogue_id : 0, weapon ? std::min(weapon->quantity, before + count) : before + count, part, !weapon, run.height_before_m};
    if (!same) side_weapon_event(plane.side, std::string(plane.name) + (weapon ? " begins a bombing run at " : " goes down to strafe ") + name_known(*contact));
    return true;
}

double Simulation::drop_distance_nm(const Entity& plane, BombKind kind, double farthest_nm) const {
    return std::min(farthest_nm, units::m_to_nm(strike_rules.drop_m(kind, plane.vertical.altitude_m.value_or(0.0), units::knots_to_mps(plane.speed_kts))));
}

// The course to fly, while it is on its run.
std::optional<double> Simulation::mind_bombs(Entity& plane) {
    auto& run = plane.bomb_run;
    if (!run.active()) return std::nullopt;
    const auto ends = [&](const char* why) -> std::optional<double> {
        if (run.height_before_m) plane.vertical.ordered_elevation_m = run.height_before_m;
        run = {};
        if (why) side_weapon_event(plane.side, std::string(plane.name) + " breaks off the attack: " + why);
        return std::nullopt;
    };
    if (plane.flight.returning_to || plane.flight.refuel_from) return ends("it is on its way home or to a tanker");
    Entity* target = nullptr;
    for (auto& e : entities) if (e.id == run.target_id && e.alive) target = &e;
    const SideContact* contact = contact_for(plane.side, run.target_id);
    if (!target || !contact || contact->ended || side_fcs_quality(plane.side, *target) < FireControlQuality::Positional) return ends("the target is lost");
    const auto weapon = std::find_if(plane.weapon_inventory.begin(), plane.weapon_inventory.end(), [&](const auto& w) { return w.catalogue_id == run.weapon_id; });
    if (run.strafes ? plane.dogfight.rounds <= 0 : weapon == plane.weapon_inventory.end() || weapon->quantity <= 0) return ends("nothing left to drop");
    const BombKind kind = run.strafes ? BombKind::Gun : weapon->bomb;
    const auto how = strike_rules.flown(kind);
    const double course = heading_to(plane, contact->estimated_lon, contact->estimated_lat), away = geo::distance(plane, geo::estimated(*contact));
    const double off = std::abs(std::remainder(course - plane.heading_deg, 360.0));
    const double drop = drop_distance_nm(plane, kind, run.strafes ? 5.0 : weapon->max_range_nm), room = drop + 3.0 * turn_radius_nm(plane) + 0.5;
    const double height = plane.vertical.altitude_m.value_or(0.0);
    if (how.highest_m > 0.0 && plane.vertical_limits.controllable && !run.height_before_m && plane.vertical.ordered_elevation_m.value_or(height) > how.attack_m) {
        // He comes down in time, and goes back up afterwards.
        const double down_sec = (height - how.attack_m) / std::max(1.0, plane.vertical_limits.descent_mps) * 1.2 + 20.0;
        if (away <= drop + plane.speed_kts * down_sec / 3600.0) {
            run.height_before_m = plane.vertical.ordered_elevation_m.value_or(height);
            plane.vertical.ordered_elevation_m = how.attack_m;
        }
    }
    // A target inside the circle of his turn cannot be turned at, and nor can one that he is too high for: on until there is room, then back.
    const double circle = 2.0 * turn_radius_nm(plane) * std::sin(std::min(off, 180.0) * 3.14159265358979323846 / 180.0);
    if ((off > strike_rules.bombs.within_deg && away < circle + 0.1) || (away <= drop && (off > strike_rules.bombs.within_deg || (how.highest_m > 0.0 && height > how.highest_m)))) run.goes_round = true;
    if (run.goes_round && away < room) return plane.heading_deg;
    run.goes_round = false;
    if (off > strike_rules.bombs.within_deg || away > drop) return course;
    if (height < how.lowest_m) return ends("it is too low for this weapon");
    if (kind == BombKind::Laser && !sighting.clouds.empty() && sighting.gap_chance(height, 0.0, units::nm_to_m(away)) <= 0.0)
        return ends("clouds hide the target from the laser");
    if (run.strafes) strafe(plane, *target); else drop_bombs(plane, *target, *weapon);
    return ends(nullptr);
}

// Half of what a pilot aims with his bombsight comes down this near.
double Simulation::pilots_cep_m(const Entity& plane, const Entity& target) const {
    const auto& rules = strike_rules.bombs;
    const double slant_km = std::hypot(plane.vertical.altitude_m.value_or(0.0), units::nm_to_m(distance(plane, target))) / 1000.0;
    const bool under_fire = std::any_of(target.weapon_inventory.begin(), target.weapon_inventory.end(), [](const auto& w) {
        return w.quantity > 0 && w.mounts_left > 0 && game_weapon_employment::lists(w.target_domains, "air"); });
    return std::max(rules.least_cep_m, rules.mils[static_cast<size_t>(plane.bombsight)] * slant_km) * (under_fire ? rules.under_fire : 1.0);
}

void Simulation::drop_bombs(Entity& plane, const Entity& target, WeaponInventoryItem& weapon) {
    const double height = plane.vertical.altitude_m.value_or(0.0), fall = weapon.bomb == BombKind::Rocket
        ? std::hypot(height, units::nm_to_m(distance(plane, target))) / strike_rules.rockets.speed_mps : strikes::fall_sec(height);
    FallingBombs bombs;
    bombs.count = std::min(plane.bomb_run.count, weapon.quantity);
    bombs.kind = weapon.bomb;
    bombs.part = plane.bomb_run.part;
    bombs.fall_sec = fall;
    bombs.lands_sec = sim_time + fall;
    bombs.cep_m = weapon.catalogue_attributes.value("cep_m", strike_rules.default_cep_m);
    if (strikes::aimed_by_pilot(weapon.bomb)) bombs.cep_m = pilots_cep_m(plane, target);
    Entity& bomb = bombs.bomb;
    bomb.id = next_id++;
    bomb.side = plane.side;
    bomb.is_missile = true;
    std::snprintf(bomb.name, sizeof(bomb.name), "%s", weapon.name.c_str());
    bomb.weapon_source_id = weapon.catalogue_id;
    bomb.lon = plane.lon; bomb.lat = plane.lat;
    bomb.vertical.domain = OperatingDomain::Air;
    bomb.vertical.altitude_m = height;
    bombs.damage_dp = weapon.damage_dp;
    bomb.warhead_kg = weapon.catalogue_attributes.value("warhead", nlohmann::json::object()).value("weight_kg", 0.0);
    bomb.missile_damage_dp = static_cast<int>(std::lround(weapon.damage_dp));
    bomb.munition.penetration_cm = weapon.payload.penetration_cm * (weapon.bomb == BombKind::Retarded ? 0.5 : 1.0);
    bomb.missile_launcher_id = plane.id;
    bomb.fired_at_id = target.id;
    weapon.spend(bombs.count, 0.0);
    plane.record_magazine_expenditure(weapon.magazine_id, bombs.count);
    if (weapon.catalogue_id == plane.weapon_catalogue_id) plane.ammo = weapon.quantity;
    if (weapon.catalogue_id == plane.alt_weapon_catalogue_id) plane.alt_ammo = weapon.quantity;
    note_shot(plane, target);
    const auto* contact = contact_for(plane.side, target.id);
    log_event("BOMBS: [%s] %s drops %d %s at %s from %.0f m, CEP %.0f m", side_str(plane.side), plane.name, bombs.count, weapon.name.c_str(), target.name, height, bombs.cep_m);
    side_weapon_event(plane.side, std::string(plane.name) + (weapon.bomb == BombKind::Rocket ? " fires " : " drops ") + std::to_string(bombs.count) + " " + weapon.name + " at " + (contact ? name_known(*contact) : "its target") +
        (weapon.bomb == BombKind::Rocket ? std::string() : ", " + std::to_string(std::lround(fall)) + " s to fall"));
    bombs.airburst = weapon.catalogue_attributes.value("airburst", false);
    falling_bombs.push_back(std::move(bombs));
}

void Simulation::land_bombs() {
    for (size_t i = 0; i < falling_bombs.size();) {
        if (falling_bombs[i].lands_sec > sim_time) { ++i; continue; }
        const FallingBombs fallen = std::move(falling_bombs[i]);
        falling_bombs.erase(falling_bombs.begin() + static_cast<std::ptrdiff_t>(i));
        Entity* target = nullptr;
        bool plane_there = false;
        for (auto& e : entities) {
            if (e.id == fallen.bomb.fired_at_id && e.alive) target = &e;
            if (e.id == fallen.bomb.missile_launcher_id && e.alive) plane_there = true;
        }
        if (!target) continue;
        int hits = 0;
        const bool guided = fallen.kind != BombKind::Laser || plane_there; // Somebody has to hold the laser on it.
        const BasePart part = target->land_base ? part_to_hit(*target, fallen.part, strikes::cuts_runways(fallen.kind)) : BasePart::Automatic;
        double chance = 0.0;
        const double covers = fallen.kind == BombKind::Cluster ? strike_rules.covers_m : 0.0;
        if (guided && target->land_base) chance = strike_rules.chance(part, fallen.cep_m, covers);
        else if (guided) { // A satellite bomb falls where the ship was.
            const double run = units::knots_to_mps(target->speed_kts) * fallen.fall_sec;
            const double miss = strikes::aimed_by_pilot(fallen.kind) ? strike_rules.bombs.dodge * run : fallen.kind == BombKind::Satellite ? run : 0.0;
            chance = strike_rules.best * strikes::on_deck((target->length_m > 0.0 ? target->length_m : 120.0) + 2.0 * covers, (target->beam_m > 0.0 ? target->beam_m : 15.0) + 2.0 * covers, std::hypot(fallen.cep_m, miss));
        }
        const bool one_by_one = fallen.kind != BombKind::Rocket; // A salvo of rockets counts as one blow.
        const auto source = impact_source(fallen.bomb, *target);
        for (int n = 0; n < fallen.count && target->alive; ++n) {
            if (weapon_roll(fallen.bomb, target->id, 50u + static_cast<uint32_t>(n)) >= chance) continue;
            ++hits;
            if (!one_by_one) continue;
            if (target->land_base) strike_part(*target, part, fallen.damage_dp, fallen.bomb.name, source);
            else if (fallen.airburst) airburst_damage(*target, fallen.damage_dp);
            else if (fallen.kind == BombKind::Cluster) fragments(*target, game_critical_hits::airburst_hits(fallen.bomb.warhead_kg, damage_die(*target, 6)), {}); // Bomblets do not open a hull.
            else apply_hull_damage(*target, fallen.damage_dp, fallen.bomb.name, source);
        }
        if (!one_by_one && hits) {
            if (target->land_base) strike_part(*target, part, hits * fallen.damage_dp, fallen.bomb.name, source);
            else apply_hull_damage(*target, hits * fallen.damage_dp, fallen.bomb.name, source);
        }
        log_event("BOMBS: %d of %d %s hit %s (%.0f%% each)", hits, fallen.count, fallen.bomb.name, target->name, 100.0 * chance);
        const auto* contact = contact_for(fallen.bomb.side, target->id);
        if (plane_there) side_weapon_event(fallen.bomb.side, std::to_string(hits) + " of " + std::to_string(fallen.count) + std::string(fallen.kind == BombKind::Rocket ? " rockets hit " : " bombs hit ") + (contact ? name_known(*contact) : "the target"));
        if (!hits) tell_damage(*target, "BOMBS", std::to_string(fallen.count) + (fallen.kind == BombKind::Rocket ? " rockets go" : fallen.count == 1 ? " bomb falls" : " bombs fall") + " wide");
    }
}

// One pass with the gun over a ship or base: it breaks what stands in the open.
void Simulation::strafe(Entity& plane, Entity& target) {
    auto& state = plane.dogfight;
    const int fired = std::min(state.rounds, std::max(1, static_cast<int>(std::lround(state.gun.per_minute / 60.0 * strike_rules.burst_sec))));
    state.rounds -= fired;
    note_shot(plane, target);
    const double cep = pilots_cep_m(plane, target);
    const BasePart part = target.land_base ? part_to_hit(target, plane.bomb_run.part, false) : BasePart::Automatic;
    const double chance = target.land_base ? strike_rules.chance(part, cep)
        : strike_rules.best * strikes::on_deck(target.length_m > 0.0 ? target.length_m : 120.0, target.beam_m > 0.0 ? target.beam_m : 15.0, cep);
    const bool hit = weapon_roll(plane, target.id, 45) < chance;
    const auto* contact = contact_for(plane.side, target.id);
    log_event("STRAFING: [%s] %s, %d rounds at %s: %s (%.0f%%)", side_str(plane.side), plane.name, fired, target.name, hit ? "hit" : "missed", 100.0 * chance);
    side_weapon_event(plane.side, std::string(plane.name) + " strafes " + (contact ? name_known(*contact) : "its target") + (hit ? ", hits; " : ", misses; ") + std::to_string(state.rounds) + " shells left");
    if (!hit) { tell_damage(target, "STRAFED", "an aircraft fires and misses"); return; }
    if (target.land_base) { strike_part(target, part, strike_rules.strafing_dp, state.gun.name.c_str(), {}); return; }
    // The heavier the shell, the more it breaks.
    const int light = state.gun.shell_kg <= 0.06 ? 2 : state.gun.shell_kg <= 0.2 ? 1 : 0;
    fragments(target, std::max(0, (damage_die(target, 6) + 1) / 2 - light), {});
}
