// Damage. Hits, armor, critical hits, fire, flooding and sinking.
// Part of class Simulation (sim_core.hpp).
#include "sim_core.hpp"

// Harpoon V 14.1.2: one torpedo or missile worth 60% of a ship can break its keel.
bool Simulation::breaks_keel(const Entity& shot, const Entity& target, bool torpedo) const {
    return !target.is_submarine && target.vertical.domain == OperatingDomain::Surface &&
        game_damage::can_break_keel(target.max_dp, shot.missile_damage_dp) &&
        weapon_roll(shot, target.id, 6) < (torpedo ? game_damage::TORPEDO_KEEL_BREAK : game_damage::MISSILE_KEEL_BREAK);
}

// Halves the damage of a gun or missile that does not get through, and lets the
// torpedo protection take its share.
double Simulation::damage_past_armor(Entity& tgt, double damage, game_critical_hits::Source& source) {
    using game_critical_hits::Cause;
    if (source.cause == Cause::Gun || source.cause == Cause::Missile) {
        source.penetrates = game_armor::goes_through(source.penetration_cm, tgt.armor.struck_cm(source.on_deck));
        return source.penetrates ? damage : damage * 0.5;
    }
    if (source.cause != Cause::Torpedo || !source.contact_fuze || tgt.is_submarine) return damage;
    const double off_bow = std::abs(std::remainder(source.from_bow_deg, 360.0));
    if (off_bow <= 20.0 || off_bow >= 160.0) { // Outside the vitals.
        source.stern_hit = off_bow >= 160.0;
        return damage * 0.5;
    }
    const auto side = static_cast<size_t>(std::remainder(source.from_bow_deg, 360.0) > 0.0 ? 0 : 1);
    const auto taken = game_armor::absorb(tgt.armor.torpedo_dp, tgt.armor.torpedo_left[side], damage);
    if (taken.damage > 0.0) {
        source.flooding = taken.flooding;
        tell_damage(tgt, "DAMAGE", std::string("torpedo protection to ") + (side ? "port" : "starboard") + " absorbed " +
            std::to_string(std::lround(taken.damage)) + " DP");
    }
    return damage - taken.damage;
}

// Critical hit protection.
bool Simulation::shielded(const Entity& e, game_critical_hits::Hit hit, double penetration_cm) {
    using game_critical_hits::Hit;
    const char* part = hit == Hit::Engineering ? "engineering" : hit == Hit::Sensor ? "sensors" : hit == Hit::Cic ? "cic" : nullptr;
    return part && e.armor.covers_part(part) && !game_armor::goes_through(penetration_cm, e.armor.component_cm);
}

void Simulation::hit_flight_deck(Entity& e, bool penetrates, double& secondary_dp, std::vector<std::string>& report) {
    using game_air_operations::Part;
    const auto part = static_cast<Part>((damage_die(e, 6) - 1) / 2);
    e.host.wreck(part);
    constexpr const char* NAMES[]{"forward", "amidships", "aft"};
    report.push_back(std::string("flight deck hit ") + NAMES[static_cast<int>(part)] + (e.host.deck == game_air_operations::Deck::None ? ", no flying"
        : part == Part::Forward ? ", aeroplanes cannot launch" : part == Part::Aft ? ", aeroplanes cannot land" : ""));
    // A third of those on deck stand in each part of it.
    int standing = 0;
    for (const auto& s : aboard) if (s.host_id == e.id && s.on_deck()) ++standing;
    hit_aircraft(e, std::min(damage_die(e, 6), (standing + 2) / 3), true, secondary_dp, report);
    if (penetrates && damage_die(e, 10) >= 6) hit_aircraft(e, damage_die(e, 6), false, secondary_dp, report);
}

void Simulation::hit_aircraft(Entity& e, int count, bool on_deck, double& secondary_dp, std::vector<std::string>& report) {
    std::vector<uint32_t> there;
    for (const auto& s : aboard) if (s.host_id == e.id && s.on_deck() == on_deck) there.push_back(s.unit.id);
    for (int n = 0; n < count && !there.empty(); ++n) {
        const auto pick = there.begin() + (damage_die(e, static_cast<int>(there.size())) - 1);
        const auto plane = std::find_if(aboard.begin(), aboard.end(), [&](const Stowed& s) { return s.unit.id == *pick; });
        there.erase(pick);
        const bool armed = plane->work.armed && plane->unit.load != game_air_operations::Load::None;
        double heaviest = 0.0;
        for (const auto& weapon : plane->unit.weapon_inventory)
            if (weapon.quantity > 0 && weapon.category != WeaponInventoryCategory::Gun)
                heaviest = std::max({heaviest, weapon.damage_dp, weapon.payload.payload_damage_dp});
        tell_damage(plane->unit, "FLIGHT", std::string("destroyed ") + (on_deck ? "on the deck of " : "in the hangar of ") + e.name + " — AIRCRAFT LOST!");
        aboard.erase(plane);
        const int roll = damage_die(e, 6);
        start_casualty(e, true, armed ? roll + 2 : roll - 2, false, secondary_dp, report);
        if (!armed || roll < 6 || heaviest <= 0.0) continue;
        secondary_dp += heaviest * 2.0 / 3.0 * (on_deck && e.armor.deck_cm > 0.0 ? 0.5 : 1.0);
        report.push_back("its weapons exploded");
    }
}

void Simulation::hit_aviation_stores(Entity& e, double& secondary_dp, std::vector<std::string>& report) {
    if (e.damage.fuel_purged) return;
    if (damage_die(e, 10) <= 3) {
        if (damage_die(e, 10) == 10) sink(e, "aviation magazine exploded");
        return;
    }
    e.damage.fuel_fire = true;
    report.push_back("aviation fuel hit");
    start_casualty(e, true, damage_die(e, 6) + 2, false, secondary_dp, report);
}

game_critical_hits::Source Simulation::impact_source(const Entity& shot, const Entity& target) const {
    using game_critical_hits::Cause;
    const bool torpedo = shot.munition.kind == Munition::Torpedo;
    const bool rocket = shot.munition.kind == Munition::AswRocket;
    game_critical_hits::Source source{torpedo ? Cause::Torpedo : rocket ? Cause::Rocket : Cause::Missile, static_cast<double>(shot.missile_damage_dp),
            shot.munition.caliber_mm, torpedo && follows_wake(shot, target), !rocket && breaks_keel(shot, target, torpedo)};
    if (source.cause == Cause::Missile) {
        source.penetration_cm = shot.munition.penetration_cm;
        source.on_deck = shot.popped || shot.vertical.altitude_m.value_or(0.0) > game_vertical_motion::VERY_LOW_ALTITUDE_M;
    }
    source.contact_fuze = shot.munition.contact_fuze;
    source.from_bow_deg = heading_to(target, shot.lon, shot.lat) - target.heading_deg;
    return source;
}

int Simulation::damage_die(const Entity& e, int sides) {
    const double roll = game_radar_detection_roll(e.id, ++damage_rolls, 0x270000, sim_time);
    return std::min(sides, 1 + static_cast<int>(roll * sides));
}

void Simulation::sink(Entity& e, const char* why) {
    e.dp = 0;
    e.alive = false;
    tell_damage(e, "IMPACT", std::string(why) + (e.is_submarine ? " — SUBMARINE SUNK!" : " — SHIP SUNK!"));
}

void Simulation::damage_base(Entity& base, int damage) {
    const bool was_out = (base.dp + damage) * 2 <= base.max_dp;
    if (!was_out && base.runways_out()) tell_damage(base, "DAMAGE", "no more flying: runways and hangars are wrecked");
}

// Engine damage without the fire that a weapon would start.
void Simulation::engineering_hit(Entity& e, std::vector<std::string>& report) {
    e.damage.next_repair_sec = -1.0;
    const int nth = ++e.damage.engineering;
    report.push_back("engineering hit");
    if (damage_die(e, 6) > (nth == 1 ? 1 : nth == 2 ? 3 : 5)) return;
    e.damage.power_out = e.radar_damaged = true;
    e.radar_active = false;
    e.damage.power_out_until_sec = std::max(e.damage.power_out_until_sec, sim_time) +
        damage_die(e, 6) * game_critical_hits::CONTROL_SEC;
    report.push_back("all power lost");
}

// GR-026. A burst of gunfire can be worth a fraction of a point, so
// fractions add up until a whole point is lost.
void Simulation::apply_hull_damage(Entity& tgt, double damage, const char* source_name,
                       game_critical_hits::Source source) {
    if (!tgt.alive || (tgt.damage.abandoned() && tgt.dp <= 0)) return; // GR-079.
    if (damage > 0.0) tgt.damage.next_repair_sec = -1.0;
    using game_critical_hits::Cause;
    if (source.cause != Cause::None && source.cause != Cause::Collision && damage > 0.0 && !tgt.submerged()) note_fight(tgt.lon, tgt.lat); // GR-105: fire and smoke.
    const bool aircraft = tgt.vertical.domain == OperatingDomain::Air && !tgt.is_missile;
    int dmg_dp = 0;
    if (!aircraft && !tgt.land_base && !source.keel_broken) {
        damage = damage_past_armor(tgt, damage, source);
        if (source.cause != Cause::Collision) damage = game_damage::grounded_damage(damage, tgt.aground_until_sec >= 0.0);
    }
    if (source.cause == Cause::Gun && !aircraft && !tgt.land_base) {
        // Published gunfire critical hits are rolled for three minutes of fire.
        auto& state = tgt.damage;
        if (state.gun_until_sec < 0.0) state.gun_until_sec = sim_time + game_damage::GUN_TURN_SEC;
        state.gun_dp += damage;
        state.gun_caliber_mm = std::max(state.gun_caliber_mm, source.caliber_mm);
        state.gun_penetration_cm = std::max(state.gun_penetration_cm, source.penetration_cm);
        state.gun_penetrated = state.gun_penetrated || source.penetrates;
        state.gun_deck_pct = std::max(state.gun_deck_pct, source.deck_pct);
    }
    if (aircraft) { // Harpoon V 14.1: an aircraft that is hit is out of play.
        dmg_dp = tgt.dp;
    } else if (source.keel_broken) {
        log_event("KEEL BROKEN: [%s] %s", side_str(tgt.side), tgt.name);
        dmg_dp = tgt.dp;
    } else {
        tgt.partial_dp += std::max(0.0, damage);
        dmg_dp = static_cast<int>(std::floor(tgt.partial_dp + 1e-9));
        if (dmg_dp <= 0) return;
        tgt.partial_dp = std::max(0.0, tgt.partial_dp - dmg_dp);
    }
    const bool weapons_were_out = tgt.massive_damage();
    tgt.dp = std::max(0, tgt.dp - dmg_dp);
    const bool lost = tgt.dp <= 0;
    const bool stays_afloat = lost && !aircraft && !tgt.land_base && !tgt.submerged() && !source.keel_broken && source.cause != Cause::None;
    const bool weapons_lost = !lost && !weapons_were_out && tgt.massive_damage();
    if (!lost) update_speed_limit(tgt);
    const char* destroyed = stays_afloat ? " — ABANDONED, SINKING!" : aircraft ? " — AIRCRAFT DESTROYED!" : tgt.land_base ? " — BASE DESTROYED!" :
        tgt.is_submarine ? " — SUBMARINE SUNK!" : " — SHIP SUNK!";
    char limits[96]{};
    if (!lost && tgt.land_base) std::snprintf(limits, sizeof(limits), "%s", tgt.runways_out() ? ", no flying" : "");
    else if (!lost) std::snprintf(limits, sizeof(limits), ", max speed %.0f kt%s", tgt.max_speed_kts,
                             weapons_lost ? ", weapons out of action" : "");
    // Own ship's measured damage is known to its side. The attacker
    // identity is not: use a generic weapons-impact description.
    char own_hit[384]{};
    std::snprintf(own_hit, sizeof(own_hit),
                  "[T+%06.1fs] IMPACT: [%s] %s took %d DP%s (Remaining DP: %d/%d%s)%s",
                  sim_time, side_str(tgt.side), tgt.name, dmg_dp, source.penetrates ? "" : ", armor held", tgt.dp, tgt.max_dp, limits,
                  lost ? destroyed : "");
    queue_side_event(tgt.side, own_hit);
    if (lost) {
        if (stays_afloat) begin_sinking(tgt); else tgt.alive = false;
        log_event("IMPACT: %s hit #%u %s for %d DP%s",
                  source_name, tgt.id, tgt.name, dmg_dp, destroyed);
        return;
    }
    log_event("IMPACT: %s hit #%u %s for %d DP%s (Remaining DP: %d/%d%s)",
              source_name, tgt.id, tgt.name, dmg_dp, source.penetrates ? "" : ", stopped by armor", tgt.dp, tgt.max_dp, limits);
    if (source.cause != Cause::None) tgt.struck_sec = sim_time;
    if (tgt.land_base) { damage_base(tgt, dmg_dp); return; }
    if (source.cause != Cause::None && source.cause != Cause::Gun) roll_critical_hits(tgt, dmg_dp, source);
    if (tgt.alive) obey_depth_limit(tgt);
}

// GR-027: how many critical hits, and what each one breaks.
void Simulation::roll_critical_hits(Entity& tgt, double damage, const game_critical_hits::Source& source) {
    namespace crit = game_critical_hits;
    using crit::Cause; using crit::Hit; using crit::Column;
    if (tgt.max_dp <= 0 || damage * 100.0 < tgt.max_dp) return;
    const bool submerged = tgt.is_submarine && tgt.vertical.domain != OperatingDomain::Surface;
    const bool underwater = source.cause == Cause::Torpedo || source.cause == Cause::Rocket || source.cause == Cause::Collision;
    if (tgt.damage.sensors_fitted < 0) tgt.damage.sensors_fitted = sensor_count(tgt);

    // 14.2.3: a hull opened by an underwater hit is noisy.
    if (underwater && damage * 10.0 >= tgt.max_dp &&
        sonar_sensor::noise_rank(tgt.passive_acoustic_noise_class) <
            sonar_sensor::noise_rank(PassiveAcousticNoiseClass::Noisy)) {
        tgt.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Noisy;
        tgt.anechoic_coating = false;
    }

    std::vector<std::string> report;
    double secondary_dp = 0.0; // Explosions and flooding that count at once.
    const int size = std::min(3, std::max(0, tgt.size_letter() - 'A' - (tgt.size_letter() >= 'D' ? 1 : 0)));
    if (tgt.is_submarine && underwater && source.cause != Cause::Collision) {
        const int chance = source.hull_penetration_pct >= 0 ? source.hull_penetration_pct : source.cause == Cause::Torpedo
            ? crit::torpedo_penetration_pct(source.caliber_mm, tgt.double_hull, size)
            : crit::rocket_penetration_pct(tgt.double_hull, size);
        if (damage_die(tgt, 100) <= chance) { rupture_pressure_hull(tgt, source.rise_pct); return; }
    }
    // 14.1.2: for small craft the original points count, not those left.
    const bool small_craft = !tgt.is_submarine && tgt.displacement_t > 0.0 && game_visual::size_class(tgt.displacement_t) >= 5;
    int hits = crit::count(damage, small_craft ? tgt.max_dp : tgt.dp, damage_die(tgt, 6));
    // 14.1.2: this much damage at once leaves a wreck.
    if (damage >= 3.0 * tgt.dp) {
        tgt.dp = std::max(1, std::min(tgt.dp, tgt.max_dp / 10));
        update_speed_limit(tgt);
    }
    if (source.cause == Cause::Missile) {
        hits += crit::missile_extra(source.weapon_dp, damage_die(tgt, 6));
        if (source.weapon_dp >= 10.0) start_casualty(tgt, true, damage_die(tgt, 6), false, secondary_dp, report);
    }
    if (source.cause == Cause::Torpedo && source.contact_fuze && !submerged) // 14.1.2: not one that explodes below the keel.
        start_casualty(tgt, false, damage_die(tgt, 6) * source.flooding, true, secondary_dp, report);
    if (tgt.aviation_ship() && source.penetrates && source.deck_pct > 0 && damage_die(tgt, 100) <= source.deck_pct)
        hit_flight_deck(tgt, true, secondary_dp, report);
    const Column column = submerged ? Column::SubmarineMajor : underwater ? Column::Underwater
        : tgt.aviation_ship() ? Column::Aviation : !tgt.cargo.empty() ? Column::Merchant : source.cause == Cause::Missile ? Column::GuidedVsCombatant
        : tgt.in_service_year < 1955 ? Column::Pre1955Combatant : Column::Combatant;
    const double caliber = source.cause == Cause::Gun ? source.caliber_mm : 0.0;
    for (int n = 0; n < hits && tgt.alive && !tgt.damage.abandoned(); ++n) {
        const Hit hit = source.cause == Cause::Torpedo && source.wake_homing && n < 2
            ? (n == 0 ? Hit::Rudder : Hit::Engineering)
            : source.stern_hit && n < 2 ? (n == 0 ? Hit::Engineering : Hit::Rudder)
            : source.cause == Cause::Collision && n == 0 ? Hit::Flooding : crit::roll(column, damage_die(tgt, 100));
        if (source.cause == Cause::Burning && hit == Hit::HullPenetration) continue;
        if (!crit::gun_can_cause(caliber, hit) || (!source.penetrates && crit::needs_penetration(hit)) ||
            shielded(tgt, hit, source.penetration_cm)) continue;
        const double share = (crit::light_gun(caliber) ? 0.5 : 1.0) * (source.penetrates ? 1.0 : 0.5);
        if (hit == Hit::Weapon) hit_weapon(tgt, secondary_dp, report, source.penetration_cm);
        else apply_critical_hit(tgt, hit, share, underwater, secondary_dp, report);
    }
    if (!tgt.alive) return;
    update_speed_limit(tgt);
    std::string text;
    for (auto item = report.begin(); item != report.end(); ++item)
        if (item->ends_with('%') || std::find(report.begin(), item, *item) == item) // What is destroyed is told once.
            text += (text.empty() ? "" : ", ") + *item;
    if (!text.empty()) tell_damage(tgt, "DAMAGE", text);
    if (secondary_dp > 0.0) apply_hull_damage(tgt, secondary_dp, "Flooding and explosions");
}

int Simulation::sensor_count(const Entity& e) {
    return static_cast<int>(e.radars.size() + e.sonars.size() + e.esm_receivers.size() + e.detectors.infrared.size()) + (has_decoys(e) ? 1 : 0) + (e.optical_director || has_cameras(e) ? 1 : 0) + (e.displacement_t > 0.0 && !e.damage.radio_disabled ? 1 : 0);
}

bool Simulation::has_cameras(const Entity& e) {
    return std::any_of(e.visual_sensors.begin(), e.visual_sensors.end(), [](const auto& eyes) { return eyes.needs_a_cue; });
}

bool Simulation::has_decoys(const Entity& e) {
    return e.chaff_count > 0 || std::any_of(e.countermeasure_inventory.begin(), e.countermeasure_inventory.end(),
        [](const CountermeasureInventoryItem& store) { return store.quantity > 0; });
}

// Losses leave no trace in the sensor lists, so nothing can use them by mistake.
void Simulation::sensors_changed(Entity& e) {
    if (e.radars.empty()) { e.damage.radars_lost = e.radar_damaged = true; e.radar_active = false; e.radar_range_nm = 0.0; }
    if (e.sonars.empty()) e.active_sonar_range_nm = 0.0;
    if (e.esm_receivers.empty()) e.esm_range_nm = 0.0;
    if (e.damage.sensors_fitted >= 0) e.damage.sensors_lost = std::max(0, e.damage.sensors_fitted - sensor_count(e));
}

// Losing a weapon also changes the display slots.
void Simulation::weapons_changed(Entity& e) {
    for (const auto& item : e.weapon_inventory) {
        if (item.catalogue_id == e.weapon_catalogue_id) e.ammo = item.quantity;
        if (item.catalogue_id == e.alt_weapon_catalogue_id) e.alt_ammo = item.quantity;
        if (item.catalogue_id == e.gun_catalogue_id) e.gun_ammo = item.quantity;
    }
}

// Percent is of the original hull points. Fire and most flooding take
// effect over the next nine minutes; underwater flooding at once.
void Simulation::start_casualty(Entity& e, bool fire, double percent, bool at_once, double& secondary_dp,
                    std::vector<std::string>& report) {
    if (percent <= 0.0) return;
    namespace crit = game_critical_hits;
    (fire ? e.damage.fire_pct : e.damage.flood_pct) += percent;
    if (!fire && game_damage::small_craft(e.displacement_t, e.is_submarine) && e.damage.flood_pct >= game_damage::small_craft_flood_limit(e.displacement_t)) {
        e.dp = 0; begin_sinking(e); report.push_back("reserve buoyancy lost"); return;
    }
    const double points = percent / 100.0 * e.max_dp;
    if (at_once) secondary_dp += points;
    else e.damage.burns.push_back({points, points, sim_time + crit::FIRST_LOSS_SEC});
    if (e.damage.next_control_sec < 0.0) e.damage.next_control_sec = sim_time + crit::FIRST_LOSS_SEC;
    char text[48]{};
    std::snprintf(text, sizeof(text), "%s %.0f%%", fire ? "fire" : "flooding", percent);
    report.push_back(text);
}

void Simulation::lose_radars(Entity& e, bool navigation) {
    std::erase_if(e.radars, [&](const RadarSensorRuntime& radar) {
        if (radar.navigation != navigation) return false;
        e.repair_radars.push_back(radar);
        return true;
    });
    sensors_changed(e);
}

void Simulation::rupture_pressure_hull(Entity& e, int rise_pct) {
    const bool can_rise = e.vertical.depth_m <= game_critical_hits::INTERMEDIATE_1_M && (rise_pct == 50 ? damage_die(e, 2) == 1 : damage_die(e, 100) <= rise_pct);
    if (!can_rise) { sink(e, "pressure hull ruptured"); return; }
    e.damage.sinking_at_sec = sim_time + damage_die(e, 10) * 2 * game_damage::GUN_TURN_SEC;
    e.vertical.ordered_elevation_m = 0.0;
    update_speed_limit(e);
    tell_damage(e, "DAMAGE", "pressure hull ruptured; surfacing to abandon ship");
}

void Simulation::apply_critical_hit(Entity& e, game_critical_hits::Hit hit, double share, bool underwater,
                        double& secondary_dp, std::vector<std::string>& report) {
    using game_critical_hits::Hit;
    if (hit != Hit::None) e.damage.next_repair_sec = -1.0;
    const auto small_fire = [&](int modifier) {
        start_casualty(e, true, (damage_die(e, 6) + modifier) * share, false, secondary_dp, report);
    };
    switch (hit) {
    case Hit::Fire: small_fire(0); return;
    case Hit::Flooding:
        start_casualty(e, false, damage_die(e, 6) * share, underwater, secondary_dp, report);
        return;
    case Hit::Weapon: hit_weapon(e, secondary_dp, report); return;
    case Hit::Sensor: {
        // Roll among everything first fitted: a hit on a wreck changes nothing.
        const int fitted = std::max(1, e.damage.sensors_fitted);
        size_t pick = static_cast<size_t>(damage_die(e, fitted) - 1);
        const auto take = [&](auto& list, auto& disabled) {
            if (pick >= list.size()) { pick -= list.size(); return false; }
            report.push_back(std::string(list[pick].name) + " lost");
            disabled.push_back(list[pick]);
            list.erase(list.begin() + static_cast<std::ptrdiff_t>(pick));
            return true;
        };
        if (!take(e.radars, e.repair_radars) && !take(e.sonars, e.repair_sonars) && !take(e.esm_receivers, e.repair_esm) && !take(e.detectors.infrared, e.repair_infrared)) {
            const bool decoys = has_decoys(e);
            const bool optics = e.optical_director || has_cameras(e);
            if (e.displacement_t > 0.0 && !e.damage.radio_disabled && pick == static_cast<size_t>(decoys + optics)) {
                e.damage.radio_disabled = true;
                e.radio_until_sec = -1.0;
                report.push_back("radio equipment disabled");
            } else if (pick == 0 && decoys) {
                e.chaff_count = 0;
                for (auto& store : e.countermeasure_inventory) store.quantity = 0;
                report.push_back("decoys lost");
            } else if (pick == (decoys ? 1u : 0u) && (e.optical_director || has_cameras(e))) { // The guns are left with their own sights.
                report.push_back(!has_cameras(e) ? "optical gun director lost" : e.optical_director ? "optical gun director and cameras lost" : "cameras lost");
                e.optical_director = 0;
                std::erase_if(e.visual_sensors, [](const auto& eyes) { return eyes.needs_a_cue; });
            }
        }
        sensors_changed(e);
        return;
    }
    case Hit::Cic:
        if (!e.cargo.empty()) { apply_critical_hit(e, Hit::Cargo, share, underwater, secondary_dp, report); return; }
        // Only guns that aim themselves and the bridge radar still work.
        for (auto& item : e.weapon_inventory) {
            const auto local = item.catalogue_attributes.find("autonomous_ciws");
            if (local != item.catalogue_attributes.end() && *local == true) continue;
            item.mounts_left = item.quantity = 0;
        }
        weapons_changed(e);
        e.damage.cic_destroyed = true; // A destroyed command center requires dockyard work.
        e.damage.radio_disabled = true; e.radio_until_sec = -1.0;
        e.jammer_fitted = false;
        e.sonars.clear(); e.esm_receivers.clear();
        lose_radars(e, false);
        report.push_back("CIC destroyed");
        return;
    case Hit::Engineering: {
        small_fire(-2);
        engineering_hit(e, report);
        return;
    }
    case Hit::Bridge:
        if (e.aviation_ship() && damage_die(e, 6) >= 4) { apply_critical_hit(e, Hit::AirPlot, share, underwater, secondary_dp, report); return; }
        e.damage.bridge_out = true;
        e.damage.bridge_degraded = true;
        e.damage.bridge_helm = {};
        e.damage.bridge_out_until_sec = sim_time + (damage_die(e, 6) + 1) / 2 * game_damage::GUN_TURN_SEC;
        small_fire(-2);
        lose_radars(e, true);
        if (e.is_submarine && e.vertical_limits.controllable && e.vertical.depth_m > game_vertical_motion::PERISCOPE_DEPTH_M)
            e.vertical.ordered_elevation_m = -game_vertical_motion::PERISCOPE_DEPTH_M;
        report.push_back(e.is_submarine ? "control room hit" : "bridge hit");
        return;
    case Hit::Control:
        apply_critical_hit(e, Hit::Bridge, share, underwater, secondary_dp, report);
        apply_critical_hit(e, Hit::Cic, share, underwater, secondary_dp, report);
        return;
    case Hit::Rudder:
        if (damage_die(e, 6) <= 3) {
            if (!e.damage.rudder_jammed) {
                e.damage.unjam_attempts = 0;
                e.damage.next_unjam_sec = sim_time + damage_die(e, 6) * game_damage::GUN_TURN_SEC;
            }
            // It stays where it was. A weaving ship could have it anywhere.
            if (!e.damage.rudder_jammed && e.steers_evasively()) e.rudder = (damage_die(e, 6) + 1) / 2 - 2;
            e.damage.rudder_jammed = true;
            e.damage.jammed_by_helm = false;
            report.push_back(e.rudder ? "rudder jammed, circling" : "rudder jammed");
        } else {
            e.damage.rudder_disabled = true;
            report.push_back("steering disabled");
        }
        return;
    case Hit::Cargo:
        report.push_back("cargo hit");
        if (e.cargo == "crude_oil") small_fire(1);
        return;
    case Hit::AirPlot:
        e.damage.air_plot_out_until_sec = sim_time + (damage_die(e, 6) + 1) / 2 * game_damage::GUN_TURN_SEC;
        small_fire(-2);
        report.push_back("air plot hit, no flying");
        return;
    case Hit::FlightDeck: hit_flight_deck(e, true, secondary_dp, report); return;
    case Hit::Hangar:
        report.push_back("hangar hit");
        hit_aircraft(e, damage_die(e, 6), false, secondary_dp, report);
        return;
    case Hit::AviationStores: hit_aviation_stores(e, secondary_dp, report); return;
    case Hit::HullPenetration: rupture_pressure_hull(e); return;
    case Hit::Battery:
        if (e.battery.fitted()) {
            const int lost = damage_die(e, 6) * 5;
            game_submarine_battery::lose_cells(e.battery, lost / 100.0);
            report.push_back("battery hit, " + std::to_string(lost) + "% of its cells lost");
        }
        return;
    case Hit::None: return;
    }
}

void Simulation::hit_weapon(Entity& e, double& secondary_dp, std::vector<std::string>& report, double penetration_cm, bool may_explode) {
    int fitted = 0;
    for (const auto& item : e.weapon_inventory) fitted += item.mounts;
    if (fitted <= 0) return;
    int pick = damage_die(e, fitted) - 1;
    for (auto& item : e.weapon_inventory) {
        if (pick >= item.mounts) { pick -= item.mounts; continue; }
        if (item.mounts_left <= 0) return; // All lost with the CIC.
        if (e.armor.covers_weapon(item.catalogue_id) && !game_armor::goes_through(penetration_cm, e.armor.component_cm)) return;
        if (item.arcs.empty() ? pick >= item.mounts_left : item.arcs[static_cast<size_t>(pick)].wrecked) return;
        if (item.director_required && damage_die(e, 10) <= 2) {
            const auto director = std::find_if(e.radars.begin(), e.radars.end(), [&](const RadarSensorRuntime& radar) {
                return game_fire_control::director_roles_match(radar, item.director_roles, 0.0); });
            if (director == e.radars.end()) return;
            report.push_back(std::string(director->name) + " lost");
            e.repair_radars.push_back(*director);
            e.radars.erase(director);
            sensors_changed(e);
            return;
        }
        const int stored = item.quantity;
        int share = (item.quantity + item.mounts_left - 1) / item.mounts_left;
        if (!item.arcs.empty()) {
            auto& mount = item.arcs[static_cast<size_t>(pick)];
            share = std::min(item.quantity, std::exchange(mount.rounds, 0));
            mount.wrecked = true;
        }
        e.damage.next_repair_sec = -1.0;
        e.repair_mounts.emplace_back(static_cast<int>(&item - e.weapon_inventory.data()), pick);
        item.quantity -= share;
        if (--item.mounts_left == 0) item.quantity = 0;
        report.push_back(item.name + (item.mounts_left > 0 ? " mount lost" : " lost"));
        weapons_changed(e);
        if (!may_explode || stored <= 0 || damage_die(e, 10) < 10) return;
        // Its ammunition goes up. Magazines are below decks; tubes and canisters are not.
        const auto caliber = item.catalogue_attributes.find("caliber_mm");
        const bool gun = item.category == WeaponInventoryCategory::Gun;
        const bool shells = gun && caliber != item.catalogue_attributes.end() && caliber->is_number() && caliber->get<double>() >= 57.0;
        if (shells || item.surface_to_air) { sink(e, (item.name + " magazine exploded").c_str()); return; }
        if (gun) return;
        secondary_dp += std::max(item.damage_dp, item.payload.payload_damage_dp) * std::max(1, std::min(share, 4) / 2);
        report.push_back("its ammunition exploded");
        return;
    }
}

// One tick of fire, flooding, damage control and repairs.
void Simulation::update_damage(Entity& e, double dt_sec) {
    namespace crit = game_critical_hits;
    auto& state = e.damage;
    check_equipment_breakdown(e);
    if (state.abandoned() && sim_time >= state.sinking_at_sec) { sink(e, "went down"); return; }
    if (state.abandoned() && e.dp <= 0) return;
    if (state.gun_until_sec >= 0.0 && sim_time >= state.gun_until_sec) {
        const double damage = std::exchange(state.gun_dp, 0.0);
        crit::Source source{crit::Cause::Gun, damage, std::exchange(state.gun_caliber_mm, 0.0)};
        source.penetration_cm = std::exchange(state.gun_penetration_cm, 0.0);
        source.penetrates = std::exchange(state.gun_penetrated, false);
        source.deck_pct = std::exchange(state.gun_deck_pct, 0);
        state.gun_until_sec = -1.0;
        roll_critical_hits(e, damage, source);
        if (e.alive) obey_depth_limit(e);
        if (!e.alive) return;
    }
    if (state.bridge_out && sim_time >= state.bridge_out_until_sec) {
        state.bridge_out = false;
        tell_damage(e, "DAMAGE CONTROL", "bridge manned again; helm response degraded");
    }
    if (state.air_plot_out_until_sec >= 0.0 && sim_time >= state.air_plot_out_until_sec) {
        state.air_plot_out_until_sec = -1.0;
        tell_damage(e, "DAMAGE CONTROL", "air plot manned again");
    }
    if (state.power_out && sim_time >= state.power_out_until_sec) {
        state.power_out = false;
        e.radar_damaged = state.radars_lost;
        update_speed_limit(e);
        tell_damage(e, "DAMAGE CONTROL", "power restored");
    }
    if (state.rudder_jammed && state.next_unjam_sec >= 0.0 && sim_time >= state.next_unjam_sec) {
        ++state.unjam_attempts;
        state.next_unjam_sec = state.unjam_attempts < 3 || state.jammed_by_helm ? sim_time + game_damage::GUN_TURN_SEC : -1.0;
        if (state.jammed_by_helm ? damage_die(e, 100) <= game_ship_handling::UNJAM_CHANCE * 100
                                 : damage_die(e, 10) <= 2 * state.unjam_attempts) {
            state.rudder_jammed = state.jammed_by_helm = false;
            if (e.handles_as_ship()) e.ordered_heading_deg = e.heading_deg; // Steady as she goes.
            state.next_unjam_sec = -1.0;
            tell_damage(e, "DAMAGE CONTROL", "rudder freed");
        } else if (state.unjam_attempts == 3 && !state.jammed_by_helm) tell_damage(e, "DAMAGE CONTROL", "rudder cannot be freed");
    }
    repair_equipment(e);
    update_damage_assistance(e);
    if (state.burns.empty() && state.next_control_sec < 0.0) return;

    double finished = 0.0;
    for (auto& burn : state.burns) {
        const double left = burn.until_sec - (sim_time - dt_sec);
        const double loss = left <= dt_sec ? burn.points : burn.points * dt_sec / left;
        burn.points -= loss;
        e.partial_dp += loss;
        if (sim_time >= burn.until_sec) finished += burn.start_points;
    }
    state.burns.erase(std::remove_if(state.burns.begin(), state.burns.end(),
        [&](const crit::Burn& burn) { return sim_time >= burn.until_sec; }), state.burns.end());
    if (const int points = static_cast<int>(std::floor(e.partial_dp + 1e-9)); points > 0) {
        e.partial_dp = std::max(0.0, e.partial_dp - points);
        const bool weapons_were_out = e.massive_damage();
        e.dp = std::max(0, e.dp - points);
        if (e.dp <= 0) {
            if (!e.submerged() && !e.land_base && e.vertical.domain == OperatingDomain::Surface) begin_sinking(e);
            else sink(e, state.flood_pct > state.fire_pct ? "lost to flooding" : "lost to fire");
            return;
        }
        update_speed_limit(e);
        if (!weapons_were_out && e.massive_damage()) tell_damage(e, "DAMAGE", "weapons out of action");
        obey_depth_limit(e);
    }
    if (finished > 0.0) {
        roll_critical_hits(e, finished, {crit::Cause::Burning});
        if (!e.alive) return;
    }
    if (state.next_control_sec >= 0.0 && sim_time >= state.next_control_sec) fight_casualties(e);
}

void Simulation::fight_casualties(Entity& e) {
    namespace crit = game_critical_hits;
    auto& state = e.damage;
    const auto level = e.severity(state.fire_pct + state.flood_pct);
    const int assisted = state.assistance_since_sec >= 0.0 && sim_time - state.assistance_since_sec >= 300.0 ? 1 : 0;
    const auto fight = [&](double percent, int modifier) {
        if (percent <= 0.0) return 0.0;
        const int dice = crit::control_dice(level, damage_die(e, 10) + modifier);
        for (int n = 0; n < std::abs(dice); ++n) percent += (dice > 0 ? 1 : -1) * damage_die(e, 6);
        return std::max(0.0, percent);
    };
    const int no_power = state.power_out ? 2 : 0;
    // A serious fire is fanned by speed unless the ship slows down.
    const int fanned = !e.is_submarine && e.speed_kts > 15.0 && e.severity(state.fire_pct) >= crit::Severity::Major ? 2 : 0;
    state.fire_pct = fight(state.fire_pct, no_power + fanned + (state.fuel_fire ? 2 : 0) - assisted);
    if (state.fuel_fire && e.severity(state.fire_pct) == crit::Severity::Overwhelmed) {
        state.fuel_purged = true; // The last resort against burning aviation fuel.
        state.fire_pct = 0.0;
        tell_damage(e, "DAMAGE", "aviation fuel and magazines flooded: fire out, no more fuelling or arming of aircraft");
    }
    if (state.fire_pct <= 0.0) state.fuel_fire = false;
    state.flood_pct = fight(state.flood_pct, no_power);
    const double total = state.fire_pct + state.flood_pct;
    if (total <= 0.0) {
        state.next_control_sec = -1.0;
        update_speed_limit(e);
        tell_damage(e, "DAMAGE CONTROL", "fire and flooding under control");
        return;
    }
    char text[96]{};
    std::snprintf(text, sizeof(text), "fire %.0f%%, flooding %.0f%% (%s)", state.fire_pct, state.flood_pct,
                  crit::severity_name(e.severity(total)));
    tell_damage(e, "DAMAGE CONTROL", text);
    if (e.severity(state.flood_pct) == crit::Severity::Overwhelmed && damage_die(e, 4) == 1) { sink(e, "capsized"); return; }
    if (e.severity(state.fire_pct) == crit::Severity::Overwhelmed && !state.magazines_flooded) {
        state.magazines_flooded = true; // Otherwise the magazines would explode.
        tell_damage(e, "DAMAGE", "fire out of control; magazines flooded, weapons out of action");
    }
    const double points = total / 100.0 * e.max_dp;
    state.burns.push_back({points, points, sim_time + crit::CONTROL_SEC});
    state.next_control_sec = sim_time + crit::CONTROL_SEC;
    update_speed_limit(e);
    obey_depth_limit(e);
}

// Shared surface-fragment damage: airbursts, cluster weapons and intercepted missiles.
void Simulation::fragments(Entity& target, int hits, std::vector<std::string> report) {
    using game_critical_hits::Hit;
    if (target.damage.sensors_fitted < 0) target.damage.sensors_fitted = sensor_count(target);
    double secondary_dp = 0.0;
    for (int n = 0; n < hits && target.alive; ++n) {
        Hit what = game_critical_hits::roll(game_critical_hits::Column::Airburst, damage_die(target, 100));
        if (target.land_base) { // GR-052: a base has nothing else yet that fragments could break.
            if (what != Hit::Sensor || target.radars.empty()) continue;
            report.push_back(std::string(target.radars.back().name) + " lost");
            target.radars.pop_back();
            sensors_changed(target);
        } else {
            if (what == Hit::FlightDeck && !target.aviation_ship()) what = Hit::Weapon;
            // Fragment strikes cannot reach internal compartments through armor.
            if ((target.armor.any() && what != Hit::Sensor) || shielded(target, what, 0.0)) continue;
            if (what == Hit::Weapon) hit_weapon(target, secondary_dp, report, 0.0, false);
            else if (what == Hit::FlightDeck) hit_flight_deck(target, false, secondary_dp, report);
            else apply_critical_hit(target, what, 1.0, false, secondary_dp, report);
        }
    }
    std::string text;
    for (auto item = report.begin(); item != report.end(); ++item)
        if (std::find(report.begin(), item, *item) == item) text += (text.empty() ? "" : ", ") + *item;
    tell_damage(target, "DAMAGE", "fragments: " + (text.empty() ? std::string("nothing important hit") : text));
    if (target.alive && !target.land_base) update_speed_limit(target);
    if (secondary_dp > 0.0) apply_hull_damage(target, secondary_dp, "Explosions");
}

void Simulation::repair_equipment(Entity& e) {
    auto& state = e.damage;
    const bool sensor_work = !state.cic_destroyed && (!e.repair_radars.empty() || !e.repair_sonars.empty() ||
        !e.repair_esm.empty() || !e.repair_infrared.empty() || !e.repair_mounts.empty() || state.radio_disabled);
    const bool pending = state.engineering > 0 || state.bridge_degraded || state.rudder_disabled ||
        (state.rudder_jammed && state.next_unjam_sec < 0.0) || sensor_work;
    const bool quiet = e.alive && !e.is_missile && !e.land_base && e.vertical.domain == OperatingDomain::Surface &&
        !state.abandoned() && !state.power_out && !state.bridge_out && state.fire_pct <= 0.0 &&
        state.flood_pct <= 0.0 && state.burns.empty() && e.dp > 0;
    const double integrity = e.max_dp > 0 ? static_cast<double>(e.dp) / e.max_dp : 0.0;
    if (!game_damage::repair_ready(sim_time, state.next_repair_sec, quiet, pending, integrity)) return;
    std::string restored;
    if (state.engineering > 0) { --state.engineering; restored = "propulsion"; }
    else if (state.bridge_degraded) { state.bridge_degraded = false; state.bridge_helm = {}; restored = "bridge"; }
    else if (state.rudder_disabled || state.rudder_jammed) {
        state.rudder_disabled = state.rudder_jammed = false; state.next_unjam_sec = -1.0; restored = "steering";
    } else if (!state.cic_destroyed && state.radio_disabled) { state.radio_disabled = false; restored = "radio equipment"; }
    else {
        const auto put_back = [&](auto& live, auto& disabled) {
            if (disabled.empty()) return false;
            restored = disabled.back().name;
            live.push_back(std::move(disabled.back())); disabled.pop_back();
            return true;
        };
        if (put_back(e.radars, e.repair_radars)) {
            state.radars_lost = e.radar_damaged = false;
            for (const auto& radar : e.radars) e.radar_range_nm = std::max(e.radar_range_nm, radar.nominal_range_nm);
        } else if (put_back(e.sonars, e.repair_sonars)) {
            for (const auto& sonar : e.sonars) e.active_sonar_range_nm = std::max(e.active_sonar_range_nm, sonar.active_range_nm);
        } else if (put_back(e.esm_receivers, e.repair_esm)) {
            for (const auto& receiver : e.esm_receivers) e.esm_range_nm = std::max(e.esm_range_nm, receiver.nominal_range_nm);
        } else if (!put_back(e.detectors.infrared, e.repair_infrared) && !e.repair_mounts.empty()) {
            const auto [index, mount] = e.repair_mounts.back();
            e.repair_mounts.pop_back();
            if (index >= 0 && static_cast<size_t>(index) < e.weapon_inventory.size()) {
                auto& item = e.weapon_inventory[index];
                item.mounts_left = std::min(item.mounts, item.mounts_left + 1);
                if (mount >= 0 && static_cast<size_t>(mount) < item.arcs.size()) item.arcs[mount].wrecked = false;
                restored = item.name + " mount (no ammunition restored)";
                weapons_changed(e);
            }
        }
    }
    if (!restored.empty()) {
        sensors_changed(e);
        update_speed_limit(e);
        tell_damage(e, "REPAIR", restored + " restored");
    }
}

void Simulation::begin_sinking(Entity& e) {
    if (e.damage.abandoned()) return;
    e.damage.sinking_at_sec = sim_time + game_damage::afloat_sec(damage_die(e, 6), e.damage.flood_pct);
    e.damage.power_out = e.radar_damaged = true;
    e.radar_active = false;
    e.damage.power_out_until_sec = e.damage.sinking_at_sec;
    e.dp = 0;
    e.ordered_speed_kts = 0.0;
    e.damage.bridge_out = true;
    e.damage.bridge_out_until_sec = e.damage.sinking_at_sec;
    for (auto& radar : e.radars) radar.active_emitting = false;
    for (auto& sonar : e.sonars) sonar.active_emitting = false;
    update_speed_limit(e);
    tell_damage(e, "DAMAGE", "abandoned and settling; hull remains afloat");
}

void Simulation::record_survivors(const Entity& e) {
    if (!search_and_rescue || e.is_missile || e.land_base || e.submerged() || over_land(e)) return;
    if (std::any_of(survivors.begin(), survivors.end(), [&](const SurvivorGroup& g) { return g.origin_id == e.id; })) return;
    survivors.push_back({e.id, e.side, e.lon, e.lat});
}

void Simulation::recover_survivors() {
    if (!search_and_rescue) return;
    for (auto& group : survivors) {
        if (group.recovered) continue;
        const auto eligible = [&](const Entity& e) {
            return e.alive && !e.is_missile && !e.is_submarine && !e.land_base && e.side == group.side &&
                e.vertical.domain == OperatingDomain::Surface && !e.damage.abandoned() && e.speed_kts <= 3.0 &&
                geo::distance(e, group) <= 0.25;
        };
        const Entity* helper = group.helper_id ? find_by_id(group.helper_id) : nullptr;
        if (!helper || !eligible(*helper)) {
            group.helper_id = 0; group.alongside_since = -1.0;
            for (const auto& e : entities) if (eligible(e)) {
                group.helper_id = e.id; group.alongside_since = sim_time;
                tell_damage(e, "RESCUE", "survivors sighted; recovering");
                break;
            }
        } else if (sim_time - group.alongside_since >= 120.0) {
            group.recovered = true;
            tell_damage(*helper, "RESCUE", "survivor group recovered");
        }
    }
}

// Scenario authors may prescribe abstract damage for extraordinary events (including
// a nuclear-themed scenario). No blast, yield, fallout, or propagation model.
void Simulation::run_scripted_damage() {
    for (auto& event : scripted_special_damage) {
        if (event.applied || sim_time < event.time_sec) continue;
        event.applied = true;
        if (Entity* e = find_by_id(event.target_id); e && e->alive && !e->is_missile)
            apply_hull_damage(*e, std::min(event.points, static_cast<double>(std::max(0, e->dp))), "Scenario event");
    }
}

void Simulation::update_damage_assistance(Entity& e) {
    auto& state = e.damage;
    if (state.fire_pct <= 0.0 || e.is_submarine || e.vertical.domain != OperatingDomain::Surface ||
        state.abandoned() || e.speed_kts > 8.0) {
        state.damage_helper_id = 0; state.assistance_since_sec = -1.0; return;
    }
    const auto eligible = [&](const Entity& other) {
        return other.id != e.id && other.side == e.side && other.alive && !other.is_missile &&
            !other.land_base && !other.is_submarine && other.vertical.domain == OperatingDomain::Surface &&
            !other.damage.abandoned() && !other.damage.power_out && other.damage.fire_pct <= 0.0 &&
            other.damage.flood_pct <= 0.0 && other.max_dp > 0 && other.dp > other.max_dp / 2 &&
            other.speed_kts <= 8.0 && std::abs(e.speed_kts - other.speed_kts) <= 1.0 &&
            (e.speed_kts < 1.0 || std::abs(std::remainder(e.heading_deg - other.heading_deg, 360.0)) <= 15.0) &&
            geo::distance(e, other) <= 0.12;
    };
    const Entity* helper = state.damage_helper_id ? find_by_id(state.damage_helper_id) : nullptr;
    if (helper && eligible(*helper)) return;
    state.damage_helper_id = 0; state.assistance_since_sec = -1.0;
    for (const auto& other : entities) if (eligible(other)) {
        state.damage_helper_id = other.id; state.assistance_since_sec = sim_time;
        tell_damage(e, "DAMAGE CONTROL", std::string(other.name) + " alongside, preparing firefighting assistance");
        break;
    }
}

void Simulation::airburst_damage(Entity& e, double effort) {
    if (!e.alive || e.damage.abandoned()) return;
    const int hits = game_damage::fragment_credit(e.damage.fragment_credit, effort);
    if (hits > 0) fragments(e, hits, {"airburst"});
}

void Simulation::check_equipment_breakdown(Entity& e) {
    auto& state = e.damage;
    if (!equipment_breakdowns || e.land_base || e.is_missile || !e.alive || state.abandoned() ||
        e.vertical.domain == OperatingDomain::Air || sim_time < state.next_breakdown_sec) return;
    state.next_breakdown_sec = sim_time + 24.0 * 3600.0;
    std::vector<std::string> report;
    // One daily check for each working system. A breakdown disables hardware
    // without exploding ammunition or inflicting structural damage.
    if (e.base_max_speed_kts > 0.0 && state.engineering == 0 && damage_die(e, 100) == 1)
        engineering_hit(e, report);
    const auto disable = [&](auto& live, auto& disabled) {
        for (size_t i = 0; i < live.size();) {
            if (damage_die(e, 100) != 1) { ++i; continue; }
            report.push_back(std::string(live[i].name) + " unavailable");
            disabled.push_back(std::move(live[i]));
            live.erase(live.begin() + static_cast<std::ptrdiff_t>(i));
        }
    };
    if (state.sensors_fitted < 0) state.sensors_fitted = sensor_count(e);
    disable(e.radars, e.repair_radars);
    disable(e.sonars, e.repair_sonars);
    disable(e.esm_receivers, e.repair_esm);
    disable(e.detectors.infrared, e.repair_infrared);
    for (size_t i = 0; i < e.weapon_inventory.size(); ++i) {
        auto& item = e.weapon_inventory[i];
        if (item.mounts_left <= 0 || damage_die(e, 100) != 1) continue;
        int mount = item.mounts_left - 1;
        if (!item.arcs.empty()) {
            const auto it = std::find_if(item.arcs.begin(), item.arcs.end(), [](const auto& arc) { return !arc.wrecked; });
            if (it == item.arcs.end()) continue;
            mount = static_cast<int>(it - item.arcs.begin()); it->wrecked = true;
        }
        --item.mounts_left;
        e.repair_mounts.emplace_back(static_cast<int>(i), mount);
        report.push_back(item.name + " mount unavailable");
    }
    if (!report.empty()) {
        state.next_repair_sec = -1.0;
        sensors_changed(e); weapons_changed(e); update_speed_limit(e);
        for (const auto& message : report) tell_damage(e, "BREAKDOWN", message);
    }
}
