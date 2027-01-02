// Gunnery. Guns against ships and shore, and what is seen and reported of the firing.
// Part of class Simulation (sim_core.hpp).
#include "sim_core.hpp"

namespace { constexpr double GUN_DIRECTOR_BUSY_SEC = 30.0; } // Since the last salvo it aimed.

// How far this ship can see another of medium size, in the present light and weather.
double Simulation::gun_sight_nm(const Entity& ship) const {
    const bool dark = ship.optical_director != 2 && sighting.is_night(sim_time, map_center_lat, map_center_lon);
    return game_visual::surface_to_surface_kyd(ship.visual_size(), 1,
        sighting.visibility(dark, game_sensor_environment.rain, sim_time)) * game_visual::NM_PER_KYD;
}

double Simulation::gun_number(const WeaponInventoryItem& gun, const char* key) {
    const auto value = gun.catalogue_attributes.find(key);
    return value != gun.catalogue_attributes.end() && value->is_number() ? value->get<double>() : 0.0;
}

// Radar first; then an optical director; then the gun's own sights.
Simulation::GunAim Simulation::aim_gun(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm) const {
    using game_gunnery::Aim;
    GunAim result;
    if (ship.vertical.domain == OperatingDomain::Surface && !ship.land_base &&
        game_gunnery::sea_steps(sea_state, ship.visual_size()) == game_gunnery::CANNOT_FIRE) {
        result.refusal = "cannot be aimed in this sea";
        return result;
    }
    const bool radar = !gun.director_required || free_gun_director(ship, gun, target.id, range_nm);
    const bool at_air = target.vertical.domain == OperatingDomain::Air;
    if (at_air) {
        if (radar) result.aim = Aim::Radar; else result.refusal = "requires a radiating fire-control director that covers the target";
        return result;
    }
    const auto view = evaluate_detection_environment(ship, target);
    result.visibility = view.visibility_percent;
    result.land_clutter = view.land_clutter > 0;
    if (radar) { result.aim = Aim::Radar; return result; }
    const bool electro = ship.optical_director == 2;
    if (electro) result.visibility = sighting.visibility(false, game_sensor_environment.rain, sim_time);
    const double d = distance(ship, target);
    if ((ship.optical_director || gun.local_control) && view.visual_path && d <= view.visual_horizon_nm &&
        d <= game_visual::surface_to_surface_kyd(ship.visual_size(), target.visual_size(), result.visibility) * game_visual::NM_PER_KYD)
        result.aim = electro ? Aim::ElectroOptic : ship.optical_director ? Aim::Optical : Aim::Local;
    else if (gun.sighted_id == target.id && sim_time - gun.sighted_sec <= game_damage::GUN_TURN_SEC)
        result.aim = Aim::DeadReckoning;
    else
        result.refusal = ship.optical_director || gun.local_control
            ? "requires a radiating fire-control director that covers the target, or a clear view of it"
            : "requires a radiating fire-control director that covers the target";
    return result;
}

// 8.3.3: a friendly ship close to the line of fire stops guns that shoot flat.
const Entity* Simulation::in_line_of_fire(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target) const {
    const double range = distance(ship, target), toward = heading_to(ship, target.lon, target.lat);
    for (const Entity& other : entities) {
        if (other.id == ship.id || other.id == target.id || !other.alive || other.side != ship.side || other.is_missile ||
            other.land_base || other.vertical.domain != OperatingDomain::Surface) continue;
        const double d = distance(ship, other);
        if (d < range && !game_gunnery::plunging(game_gunnery::band(gun.gun_damage, gun.max_range_nm, d)) &&
            std::abs(std::remainder(heading_to(ship, other.lon, other.lat) - toward, 360.0)) <= game_gunnery::LINE_OF_FIRE_DEG)
            return &other;
    }
    return nullptr;
}

// Everything but the reloading time.
bool Simulation::gun_can_fire_at(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm) {
    return gun.mounts_left > 0 && gun_can_engage(ship, gun, target, range_nm) && bears(ship, gun, target.id) &&
        aim_gun(ship, gun, target, range_nm).possible() &&
        (target.vertical.domain == OperatingDomain::Air || !in_line_of_fire(ship, gun, target));
}

// Light guns are kept for aircraft and missiles while a larger one can fire.
bool Simulation::gun_held_back(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm) {
    if (target.vertical.domain == OperatingDomain::Air || gun_number(gun, "caliber_mm") >= game_gunnery::MAIN_GUN_MM) return false;
    return std::any_of(ship.weapon_inventory.begin(), ship.weapon_inventory.end(), [&](const WeaponInventoryItem& other) {
        return other.category == WeaponInventoryCategory::Gun && gun_number(other, "caliber_mm") >= game_gunnery::MAIN_GUN_MM &&
            gun_can_fire_at(ship, other, target, range_nm);
    });
}

int Simulation::gun_hit_steps(const Entity& ship, const Entity& target, const WeaponInventoryItem& gun, const GunAim& aim,
                  game_gunnery::Band band, double range_nm, int barrels) const {
    namespace g = game_gunnery;
    const double now = sim_time;
    int steps = g::barrel_steps(barrels) + g::aim_steps(aim.aim) +
        g::visibility_steps(aim.aim, aim.visibility, target.damage.fire_pct > 0.0);
    if (ship.shelled_sec < 0.0 || now - ship.shelled_sec > game_damage::GUN_TURN_SEC) ++steps; // Nobody shoots back.
    if (ship.vertical.domain == OperatingDomain::Surface && !ship.land_base) steps += std::max(-6, g::sea_steps(sea_state, ship.visual_size()));
    if (range_nm <= g::short_range_nm(gun.gun_damage, gun.max_range_nm) / 2.0 && aim.visibility >= g::POINT_BLANK_VISIBILITY)
        steps += g::POINT_BLANK_STEPS;
    if (aim.aim == g::Aim::Radar && aim.land_clutter && !target.land_base) --steps;
    const double caliber = gun_number(gun, "caliber_mm");
    if (g::by_eye(aim.aim) && g::plunging(band))
        for (const auto& splash : target.splashes)
            if (splash.shooter != ship.id && splash.size == g::splash_size(caliber) && now - splash.time_sec <= game_damage::GUN_TURN_SEC) --steps;
    const bool heavy = caliber > game_ship_handling::LIGHT_GUN_MM; // GR-033.
    if (heavy && ship.steers_evasively()) steps -= game_ship_handling::EVASIVE_SHOOTER_STEPS;
    steps += g::speed_steps(target.speed_kts);
    if (target.land_base) return steps + g::aspect_steps(0, game_collision::Aspect::Broad); // 11.4: a base is as large as the largest ship.
    if (heavy && target.steers_evasively()) steps -= game_ship_handling::evasive_target_steps(target.hull().size);
    game_collision::Vessel seen{};
    seen.course_deg = target.heading_deg;
    seen.bearing_deg = heading_to(target, ship.lon, ship.lat);
    return steps + g::aspect_steps(target.visual_size(), game_collision::aspect(seen));
}

// Armor-piercing shells when they are expected to do more to a ship whose class is
// known. Large guns also load them for a ship that is not.
bool Simulation::loads_armor_piercing(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, game_gunnery::Band band) const {
    if (!gun.penetrating.fitted() || target.land_base || target.vertical.domain == OperatingDomain::Air) return false;
    const SideContact* contact = contact_for(ship.side, target.id);
    if (!contact || !contact->platform_identified) return gun_number(gun, "caliber_mm") >= game_gunnery::LARGE_GUN_MM;
    const size_t i = game_gunnery::index(band);
    const double deck = game_armor::deck_pct(game_gunnery::typical_share(band)) / 100.0;
    const auto worth = [&](double damage, double belt_cm, double deck_cm) {
        const auto part = [&](double cm, double armor_cm) { return game_armor::goes_through(cm, armor_cm) ? 1.0 : 0.5; };
        return damage * ((1.0 - deck) * part(belt_cm, target.armor.belt_cm) + deck * part(deck_cm, target.armor.deck_cm));
    };
    const auto he = game_armor::shell(gun_number(gun, "caliber_mm"), game_gunnery::typical_share(band));
    return worth(gun.penetrating.damage_dp[i], gun.penetrating.belt_cm[i], gun.penetrating.deck_cm[i]) >
        worth(gun.gun_damage.empty() ? 0.0 : gun.gun_damage[std::min(i, gun.gun_damage.size() - 1)].damage_dp, he.belt_cm, he.deck_cm);
}

void Simulation::land_shells(Entity& target, const WeaponInventoryItem& gun, game_gunnery::Band band, double range_nm, int barrels,
                 bool armor_piercing, bool point_blank) {
    const size_t i = game_gunnery::index(band);
    const double caliber = gun_number(gun, "caliber_mm"), share = game_gunnery::typical_share(band);
    const double multiplier = game_gunnery::damage_multiplier(barrels, band) * (point_blank ? 2.0 : 1.0);
    const double turn = armor_piercing ? gun.penetrating.damage_dp[i] * gun.reload_sec / game_damage::GUN_TURN_SEC
        : game_damage::gun_burst_damage(gun.gun_damage, range_nm, gun.reload_sec);
    game_critical_hits::Source source{game_critical_hits::Cause::Gun, gun.damage_dp, caliber};
    const auto he = game_armor::shell(caliber, share);
    const int deck_pct = game_armor::deck_pct(share);
    source.on_deck = deck_pct > 0 && target.armor.any() && damage_die(target, 100) <= deck_pct;
    source.penetration_cm = armor_piercing ? (source.on_deck ? gun.penetrating.deck_cm[i] : gun.penetrating.belt_cm[i])
        : source.on_deck ? he.deck_cm : he.belt_cm;
    if (caliber >= game_armor::DECK_SHELL_MM) source.deck_pct = deck_pct;
    if (!armor_piercing && gun.catalogue_attributes.value("airburst", false))
        airburst_damage(target, turn * multiplier);
    else apply_hull_damage(target, turn * multiplier, gun.name.c_str(), source);
}

// One salvo from every mount that bears. The rules throw once for three minutes of
// fire; here each salvo is thrown for and does its share of that damage.
void Simulation::fire_surface_salvo(Entity& ship, Entity& target, WeaponInventoryItem& gun, double range_nm, bool automatic) {
    namespace g = game_gunnery;
    const GunAim aim = aim_gun(ship, gun, target, range_nm);
    if (!aim.possible()) return;
    if (aim.aim == g::Aim::Radar && gun.director_required) {
        mark_director_guiding(ship, gun.director_roles, range_nm);
        if (const auto* free = free_gun_director(ship, gun, target.id, range_nm)) {
            auto& busy = ship.radars[static_cast<size_t>(free - ship.radars.data())].gun_targets;
            std::erase_if(busy, [&](const auto& b) { return b.gun == gun.catalogue_id || sim_time - b.last_sec > GUN_DIRECTOR_BUSY_SEC; });
            busy.push_back({target.id, gun.catalogue_id, sim_time});
        }
    }
    if (g::by_eye(aim.aim) && aim.aim != g::Aim::DeadReckoning) { gun.sighted_id = target.id; gun.sighted_sec = sim_time; }
    const int mounts = gun.spend_salvo(relative_bearing(ship, target.id).value_or(0.0));
    if (mounts <= 0) return;
    ship.record_magazine_expenditure(gun.magazine_id, mounts * gun.rounds_per_salvo);
    if (gun.catalogue_id == ship.gun_catalogue_id) ship.gun_ammo = gun.quantity; // Compatibility/display adapter.
    const int barrels = mounts * gun.barrels;
    const auto band = g::band(gun.gun_damage, gun.max_range_nm, range_nm);
    const double chance = g::chance(ship.gunnery_standard, band, gun_hit_steps(ship, target, gun, aim, band, range_nm, barrels));
    const bool piercing = loads_armor_piercing(ship, gun, target, band);
    const bool point_blank = range_nm <= g::short_range_nm(gun.gun_damage, gun.max_range_nm) / 2.0 && aim.visibility >= g::POINT_BLANK_VISIBILITY;

    auto& splashes = target.splashes;
    const int size = g::splash_size(gun_number(gun, "caliber_mm"));
    splashes.erase(std::remove_if(splashes.begin(), splashes.end(), [&](const g::Splash& s) {
        return sim_time - s.time_sec > game_damage::GUN_TURN_SEC || (s.shooter == ship.id && s.size == size); }), splashes.end());
    splashes.push_back({ship.id, size, sim_time});

    const bool hit = defence_roll(ship) <= chance && target.alive; // Nothing is there any more: GR-079.
    log_event("GUNFIRE %s%s: [%s] %s %s %s at %.1f nm (%d barrels, %s range, %s, %s, %.0f%%; Ammo: %d)",
              hit ? "HIT" : "MISS", automatic ? " [AUTO]" : "", side_str(ship.side), gun.name.c_str(),
              hit ? "scored direct hits on" : "bracketed", target.name, range_nm, barrels, g::BAND_NAMES[g::index(band)],
              g::AIM_NAMES[static_cast<int>(aim.aim)], piercing ? gun.penetrating.type.c_str() : "HE", chance * 100.0, gun.quantity);
    report_gunfire(ship, target, gun_number(gun, "caliber_mm"), range_nm, hit);
    if (hit && target.land_base) { // 11.6: much of a base is empty ground.
        const BasePart part = strike_rules.shelled(defence_roll(ship));
        const double caliber = gun_number(gun, "caliber_mm");
        if (part == BasePart::Automatic) { log_event("GUNFIRE: the shells of %s come down on empty ground", ship.name); return; }
        if (part != BasePart::Runway || caliber >= strike_rules.runway_shell_mm) strike_part(target, part_to_hit(target, part), 0.0, gun.name.c_str(), {});
        land_shells(target, gun, band, range_nm, barrels, piercing, point_blank);
    } else if (hit) land_shells(target, gun, band, range_nm, barrels, piercing, point_blank);
    else if (!target.land_base) endanger_neighbours(ship, target, gun, aim, band, range_nm, barrels, piercing);
}

// 7.3: shells that miss may strike whoever is near the target, friend or foe, as if one band farther away.
void Simulation::endanger_neighbours(Entity& ship, Entity& target, const WeaponInventoryItem& gun, const GunAim& aim,
                         game_gunnery::Band band, double range_nm, int barrels, bool piercing) {
    namespace g = game_gunnery;
    if (band == g::Band::Extreme) return;
    const auto farther = static_cast<g::Band>(g::index(band) + 1);
    const double toward = heading_to(ship, target.lon, target.lat);
    for (Entity& other : entities) {
        if (other.id == ship.id || other.id == target.id || !other.alive || other.is_missile || other.land_base ||
            other.vertical.domain != OperatingDomain::Surface) continue;
        const double d = distance(ship, other);
        if (std::abs(d - range_nm) > range_nm * g::DANGER_SPACE_SHARE ||
            std::abs(std::remainder(heading_to(ship, other.lon, other.lat) - toward, 360.0)) > g::LINE_OF_FIRE_DEG) continue;
        other.shelled_sec = sim_time;
        const double chance = g::chance(ship.gunnery_standard, farther, gun_hit_steps(ship, other, gun, aim, farther, range_nm, barrels));
        if (defence_roll(ship) > chance) continue;
        log_event("GUNFIRE ASTRAY: [%s] %s meant for %s struck %s", side_str(ship.side), gun.name.c_str(), target.name, other.name);
        land_shells(other, gun, farther, range_nm, barrels, piercing, false);
        return;
    }
}

void Simulation::report_gunfire(const Entity& ship, const Entity& target, double caliber_mm, double range_nm, bool hit) {
    for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) {
        const bool own = ship.side == side, struck = target.side == side;
        const SideContact* shooter = own ? nullptr : contact_for(side, ship.id);
        const SideContact* aimed_at = struck ? nullptr : contact_for(side, target.id);
        const bool plotted = shooter && is_positional(shooter->kind);
        // A side sees its own fire, what falls near its own ships, and ships in sight that fire at others in sight.
        if (!own && !struck && !(plotted && in_sight(side, ship.id) && in_sight(side, target.id))) continue;
        if (!struck && !(aimed_at && is_positional(aimed_at->kind))) continue;
        MapEffect effect;
        effect.time_sec = sim_time;
        effect.hit = hit; effect.size = map_effect::size_of_gun(caliber_mm);
        effect.from_known = own || plotted;
        if (effect.from_known) {
            effect.from_lon = static_cast<float>(own ? ship.lon : shooter->estimated_lon);
            effect.from_lat = static_cast<float>(own ? ship.lat : shooter->estimated_lat);
        }
        effect.to_lon = static_cast<float>(struck ? target.lon : aimed_at->estimated_lon);
        effect.to_lat = static_cast<float>(struck ? target.lat : aimed_at->estimated_lat);
        map_effects[side].add(effect);

        const std::string tag = std::string("GUNFIRE: [") + side_str(side) + "] ";
        if (own && own_fire[side].salvo(ship.id, target.id, hit, sim_time)) {
            char range[32]{};
            std::snprintf(range, sizeof(range), " at %.1f nm", range_nm);
            side_weapon_event(side, tag + ship.name + " opens fire on " + reported_name(side, target.id) + range);
        } else if (!own && struck && enemy_fire[side].salvo(ship.id, target.id, hit, sim_time))
            side_weapon_event(side, tag + target.name + " is under fire from " + (shooter ? reported_name(side, ship.id) : "an unseen ship"));
    }
}

void Simulation::summarize_gunfire() {
    for (auto& [side, log] : own_fire)
        for (const auto& r : log.due(sim_time))
            if (const Entity* ship = find_by_id(r.shooter))
                side_weapon_event(side, std::string("GUNFIRE: [") + side_str(side) + "] " + ship->name + " at " + reported_name(side, r.target) + ": " +
                    std::to_string(r.salvos) + (r.salvos == 1 ? " salvo, " : " salvos, ") + std::to_string(r.hits) + (r.hits == 1 ? " hit" : " hits"));
    for (auto& [side, log] : enemy_fire) log.due(sim_time); // Its own damage reports tell the side the rest.
}

bool Simulation::gun_can_engage(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm) {
    return gun.category == WeaponInventoryCategory::Gun && gun.rounds_per_salvo > 0 &&
        gun.quantity >= gun.rounds_per_salvo && range_nm + 0.01 >= gun.min_range_nm &&
        range_nm <= gun.max_range_nm &&
        rated_against(ship, gun, target);
}

// A gun whose record requires a director needs one that is radiating and covers the target.
// 6.2.2: and one that does not aim another gun at somebody else.
const RadarSensorRuntime* Simulation::free_gun_director(const Entity& ship, const WeaponInventoryItem& gun, uint32_t target_id, double range_nm) const {
    if (!game_fire_control::has_compatible_director(ship, gun.director_roles, range_nm)) return nullptr;
    for (const auto& radar : ship.radars) {
        if (!game_fire_control::director_roles_match(radar, gun.director_roles, range_nm) || !radar_sensor::transmitting(ship, radar)) continue;
        std::set<uint32_t> others;
        for (const auto& busy : radar.gun_targets)
            if (busy.gun != gun.catalogue_id && busy.target_id != target_id && sim_time - busy.last_sec <= GUN_DIRECTOR_BUSY_SEC) others.insert(busy.target_id);
        if (static_cast<int>(others.size()) < std::max(1, radar.engagement_channels)) return &radar;
    }
    return nullptr;
}

void Simulation::fire_gun_salvo(Entity& ship, Entity& enemy, WeaponInventoryItem& weapon,
                    double d, bool auto_triggered) {
    enemy.low.under_fire_sec = sim_time;
    if (ship.cannot_fire() || weapon.mounts_left <= 0) {
        if (!auto_triggered) reject_out_of_action(ship, weapon);
        return;
    }
    if (weapon.quantity < weapon.rounds_per_salvo || weapon.rounds_per_salvo <= 0) return;
    weapon.cooldown_sec = std::max(0.0, weapon.reload_sec);
    const double caliber = gun_number(weapon, "caliber_mm");
    ship.show_flash(caliber >= 75.0 ? 3 : 2, sim_time);
    note_shot(ship, enemy);
    if (enemy.vertical.domain != OperatingDomain::Air) {
        fire_surface_salvo(ship, enemy, weapon, d, auto_triggered);
        enemy.shelled_sec = sim_time;
        return;
    }
    // Aircraft: one mount, with the game's own hit chance.
    weapon.spend(weapon.rounds_per_salvo, relative_bearing(ship, enemy.id).value_or(0.0));
    ship.record_magazine_expenditure(weapon.magazine_id, weapon.rounds_per_salvo);
    if (weapon.catalogue_id == ship.gun_catalogue_id) ship.gun_ammo = weapon.quantity; // Compatibility/display adapter.
    if (weapon.director_required) mark_director_guiding(ship, weapon.director_roles, d);
    enemy.shelled_sec = sim_time;
    const double range = weapon.max_range_nm;
    const double hit_prob = std::clamp(0.35 + (range > 0.0 ? 1.0 - d / (range * 1.25) : -1.0) * 0.50, 0.25, 0.85);
    const bool hit = defence_roll(ship) <= hit_prob && enemy.alive;
    log_event("GUNFIRE %s%s: [%s] %s %s %s at %.1f nm (Ammo: %d)", hit ? "HIT" : "MISS",
              auto_triggered ? " [AUTO]" : "", side_str(ship.side), weapon.name.c_str(),
              hit ? "scored direct hits on" : "bracketed", enemy.name, d, weapon.quantity);
    report_gunfire(ship, enemy, caliber, d, hit);
    if (!hit) return;
    game_critical_hits::Source source{game_critical_hits::Cause::Gun, weapon.damage_dp, caliber};
    source.penetration_cm = game_armor::shell(caliber, range > 0.0 ? d / range : 0.0).belt_cm;
    apply_hull_damage(enemy, game_damage::gun_burst_damage(weapon.gun_damage, d, weapon.reload_sec), weapon.name.c_str(), source);
}
