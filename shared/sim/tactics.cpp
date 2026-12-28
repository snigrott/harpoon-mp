// Tactics. Reactions: answering an attack, defending and attacking by doctrine.
// Part of class Simulation (sim_core.hpp).
#include "sim_core.hpp"

// Launch SAMs at tracked incoming anti-ship missiles. Radar EMCON stays the
// player's decision: with the director silent, nothing is launched.
void Simulation::evaluate_missile_defense(Entity& ship) {
    namespace rules = game_weapon_employment;
    if (ship.sam_cooldown_sec > 0.0) return;
    struct Threat { Entity* missile; double range; };
    std::vector<Threat> threats;
    for (auto& missile : entities) {
        if (!missile.alive || missile.side == ship.side) continue;
        // GR-028: only what this side has recognized as a missile. One that
        // is not closing on us is engaged only when defending freely.
        const SideContact* contact = contact_for(ship.side, missile.id);
        if (!contact || !(ship.doctrine.self_defense() == DoctrinePosture::Free
                ? game_auto_classification::is_missile(contact->contact_type)
                : game_auto_classification::is_vampire(contact->contact_type)) || contact->fcs_quality < FireControlQuality::Positional ||
            sim_time - contact->last_evidence_sec > rules::SAM_TRACK_MAX_AGE_SEC) continue;
        if (weapons_in_flight(ship.side, missile.id) >= ship.doctrine[DoctrineField::RoundsMissile]) continue;
        threats.push_back({&missile, contact_range_nm(ship.side, ship, missile)});
    }
    std::sort(threats.begin(), threats.end(), [](const Threat& a, const Threat& b) {
        return a.range != b.range ? a.range < b.range : a.missile->id < b.missile->id;
    });
    for (const auto& threat : threats) {
        WeaponInventoryItem* chosen = nullptr;
        for (auto& weapon : ship.weapon_inventory)
            if (weapon.surface_to_air &&
                gr017_refusal(ship, *threat.missile, weapon, Munition::Sam, false).empty() &&
                (!chosen || weapon.max_range_nm > chosen->max_range_nm)) chosen = &weapon;
        if (chosen && launch_gr017_weapon(ship, *threat.missile, *chosen, Munition::Sam, true)) return;
    }
}

void Simulation::evaluate_defense_doctrine(Entity& ship) {
    if (!ship.alive || ship.is_missile) return;
    if (ship.doctrine.self_defense() == DoctrinePosture::Hold) return;

    evaluate_missile_defense(ship);

    if (ship.doctrine[DoctrineField::AutoChaff] && ship.chaff_timer_sec <= 0.0) {
        const double chaff_trigger_nm =
            (ship.doctrine.self_defense() == DoctrinePosture::Free) ? 4.0 : 3.0;

        for (const auto& m : entities) {
            if (!m.alive || m.side == ship.side) continue;
            const SideContact* contact = contact_for(ship.side, m.id);
            if (!contact || !game_auto_classification::is_missile(contact->contact_type) ||
                sim_time - contact->last_evidence_sec > game_weapon_employment::SAM_TRACK_MAX_AGE_SEC) continue;
            // A seeker heard without a range is reason enough when defending freely.
            const bool near = is_positional(contact->kind)
                ? game_auto_classification::is_vampire(contact->contact_type) &&
                    contact_range_nm(ship.side, ship, m) <= chaff_trigger_nm
                : ship.doctrine.self_defense() == DoctrinePosture::Free && platform_bearing(ship, m.id).has_value();
            if (near) {
                if (try_deploy_chaff(ship, true, true)) {
                    break;
                }
            }
        }
    }
}

// Position error the weapon can absorb.
double Simulation::weapon_tolerance_nm(const WeaponInventoryItem& weapon) {
    if (weapon.category == WeaponInventoryCategory::Gun) return game_doctrine::GUN_TOLERANCE_NM;
    if (weapon.surface_to_air) return game_doctrine::SAM_TOLERANCE_NM;
    return weapon.category == WeaponInventoryCategory::Torpedo || weapon.payload.payload_damage_dp > 0.0
        ? game_doctrine::TORPEDO_TOLERANCE_NM : game_doctrine::HOMING_MISSILE_TOLERANCE_NM;
}

// GR-029: signs of an attack that the unit itself can see, and the radar order they trigger.
void Simulation::answer_attack(Entity& ship) {
    const double hit = std::max(ship.struck_sec, ship.shelled_sec);
    bool attacked = hit >= 0.0 && hit >= sim_time - 1.0;
    const auto& contacts = ship.side == Side::Blue ? blue_contacts : ship.side == Side::Red ? red_contacts : neutral_contacts;
    for (const auto& [id, contact] : contacts) {
        if (attacked) break;
        if (!game_auto_classification::is_vampire(contact.contact_type) ||
            sim_time - contact.last_evidence_sec > game_auto_classification::EVIDENCE_AGE_SEC) continue;
        attacked = is_positional(contact.kind)
            ? std::hypot(contact.estimated_x_nm - ship.x_nm, contact.estimated_y_nm - ship.y_nm) <= game_doctrine::ATTACK_WARNING_NM
            : platform_bearing(ship, id).has_value();
    }
    // Radars are no help against a torpedo, but the ship may still shoot back.
    const bool torpedo = !attacked && std::any_of(contacts.begin(), contacts.end(), [&](const auto& entry) {
        const SideContact& contact = entry.second;
        if (contact.contact_type != "torpedo" || sim_time - contact.last_evidence_sec > game_auto_classification::EVIDENCE_AGE_SEC) return false;
        return is_positional(contact.kind)
            ? std::hypot(contact.estimated_x_nm - ship.x_nm, contact.estimated_y_nm - ship.y_nm) <= game_doctrine::TORPEDO_WARNING_NM
            : platform_bearing(ship, entry.first).has_value();
    });
    if (attacked || torpedo) {
        const bool begins = ship.return_fire_sec < 0.0 || sim_time - ship.return_fire_sec > game_doctrine::ATTACK_OVER_SEC;
        ship.return_fire_sec = sim_time;
        if (begins && ship.doctrine[DoctrineField::ReturnFire])
            side_weapon_event(ship.side, std::string("DOCTRINE: ") + ship.name + " is under attack; returning fire at hostile contacts");
    }
    // The exception ends with the attack; then the unit's EMCON applies again.
    if (!attacked && ship.radar_alarm && sim_time - ship.attacked_sec > game_doctrine::ATTACK_OVER_SEC) {
        // Radars somebody has set one by one keep that, from during the attack or before it.
        radar_sensor::order_emcon(ship, static_cast<EmconMode>(ship.doctrine[DoctrineField::Radar]), false);
        for (auto& radar : ship.radars) if (!radar.mode_overridden && radar.own_mode_before_alarm) {
            radar.operating_mode = *radar.own_mode_before_alarm;
            radar.active_emitting = radar.operating_mode == EmconMode::Active && !ship.radar_damaged;
            radar.mode_overridden = true;
        }
        side_weapon_event(ship.side, std::string("EMCON: ") + ship.name + ": attack over, radars as ordered");
    }
    if (!attacked) return;
    const bool new_attack = ship.attacked_sec < 0.0 || sim_time - ship.attacked_sec > game_doctrine::ATTACK_OVER_SEC;
    ship.attacked_sec = sim_time;
    // Once for each attack, so the player can still order silence.
    if (!new_attack || !ship.doctrine[DoctrineField::RadarWhenAttacked] || ship.radar_damaged || ship.radars.empty() ||
        !ship.vertical.electromagnetic_exposed()) return;
    ship.radar_alarm = ship.doctrine[DoctrineField::Radar] != static_cast<uint8_t>(EmconMode::Active);
    ship.emcon_mode = EmconMode::Active;
    ship.radar_active = true;
    for (auto& radar : ship.radars) {
        radar.own_mode_before_alarm = radar.mode_overridden ? std::optional(radar.operating_mode) : std::nullopt;
        radar.mode_overridden = false;
        radar.operating_mode = EmconMode::Active;
        radar.active_emitting = true;
    }
    side_weapon_event(ship.side, std::string("EMCON: ") + ship.name + " is under attack; radars on");
}

// GR-029: an attack on one is answered by every unit of the side in the same fight whose own rules say so.
bool Simulation::may_return_fire(const Entity& ship) const {
    if (!ship.doctrine[DoctrineField::ReturnFire]) return false;
    const auto attacked = [&](const Entity& e) {
        return e.return_fire_sec >= 0.0 && sim_time - e.return_fire_sec <= game_doctrine::ATTACK_OVER_SEC;
    };
    if (attacked(ship)) return true;
    return std::any_of(entities.begin(), entities.end(), [&](const Entity& e) {
        return e.side == ship.side && !e.is_missile && attacked(e) && distance(e, ship) <= game_doctrine::SAME_FIGHT_NM;
    });
}

// Could a homing weapon find somebody else near the target? Uses the side's
// own picture: anyone not known to be hostile counts.
bool Simulation::bystander_near(const Entity& ship, uint32_t target_id, const SideContact& target, double range_nm, double weapon_speed_kts) const {
    const double hours = weapon_speed_kts > 0.0 ? range_nm / weapon_speed_kts : 0.0;
    const auto near = [&](double x, double y, double speed) {
        return std::hypot(x - target.estimated_x_nm, y - target.estimated_y_nm) <=
            game_doctrine::bystander_distance_nm(target.uncertainty_major_nm, speed, hours);
    };
    for (const Entity& e : entities)
        if (e.alive && !e.is_missile && e.side == ship.side && e.id != ship.id && !e.is_submarine && !e.land_base && !e.vertical.altitude_m &&
            near(e.x_nm, e.y_nm, e.speed_kts)) return true;
    const auto& contacts = ship.side == Side::Blue ? blue_contacts : ship.side == Side::Red ? red_contacts : neutral_contacts;
    return std::any_of(contacts.begin(), contacts.end(), [&](const auto& entry) {
        const SideContact& c = entry.second;
        if (entry.first == target_id || c.affiliation == ContactAffiliation::Hostile || !is_positional(c.kind) ||
            game_auto_classification::is_missile(c.contact_type) || c.contact_type == "torpedo" || c.contact_type == "air" || c.contact_type == "land" ||
            c.contact_type == "subsurface") return false;
        return near(c.estimated_x_nm, c.estimated_y_nm, c.motion_known ? c.estimated_speed_kts : 20.0);
    });
}

// GR-029: who may be engaged depends on what the side knows, never on the truth.
void Simulation::evaluate_offense_doctrine(Entity& ship) {
    if (!ship.alive || ship.is_missile) return;
    const bool return_fire = may_return_fire(ship);
    Doctrine rules = ship.doctrine;
    if (ship.fire_held) rules[DoctrineField::WeaponsSurface] = static_cast<uint8_t>(WeaponControlStatus::Hold);
    struct Candidate {
        Entity* target;
        const SideContact* contact;
        game_doctrine::TargetKind kind;
        double range;
    };
    std::vector<Candidate> candidates;
    for (auto& target : entities) {
        if (!target.alive || target.side == ship.side || target.land_base) continue; // GR-052: bases only by order.
        const SideContact* contact = contact_for(ship.side, target.id);
        // Weapon release requires a side-owned positional solution.
        if (!contact || side_fcs_quality(ship.side, target) < FireControlQuality::Positional) continue;
        const auto permission = game_doctrine::may_engage(rules, *contact, return_fire);
        if (!permission.allowed) continue;
        candidates.push_back({&target, contact, permission.kind, contact_range_nm(ship.side, ship, target)});
    }
    if (candidates.empty()) return;
    // GR-029: a ship that is itself under attack does not wait for a hostile ship to come closer.
    const bool answers_far = ship.doctrine[DoctrineField::ReturnFire] && ship.contact_type == "surface" &&
        ship.return_fire_sec >= 0.0 && sim_time - ship.return_fire_sec <= game_doctrine::ATTACK_OVER_SEC;

    // Contacts known to be hostile first, then the closest.
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        const bool hostile_a = a.contact->affiliation == ContactAffiliation::Hostile;
        const bool hostile_b = b.contact->affiliation == ContactAffiliation::Hostile;
        return hostile_a != hostile_b ? hostile_a : a.range < b.range;
    });
    // A weapon must suit the target as it is believed to be, and as it is:
    // the launch itself would fail otherwise.
    const auto suits = [&](const Candidate& candidate, const WeaponInventoryItem& weapon) {
        const char* believed = game_doctrine::domain_name(candidate.kind);
        return std::string(believed) == domain_name(candidate.target->vertical.domain) &&
            game_weapon_employment::lists(weapon.target_domains, believed) &&
            game_doctrine::position_good_enough(ship.doctrine, *candidate.contact, weapon_tolerance_nm(weapon));
    };

    if (ship.doctrine[DoctrineField::AutoGuns])
        for (auto& gun : ship.weapon_inventory) { // GR-069: each kind of gun picks its own target.
            if (gun.category != WeaponInventoryCategory::Gun || gun.cooldown_sec > 0.0) continue;
            const auto candidate = std::find_if(candidates.begin(), candidates.end(), [&](const Candidate& c) {
                return c.target->alive && !c.target->is_missile && suits(c, gun) && gun_can_fire_at(ship, gun, *c.target, c.range) &&
                    !gun_held_back(ship, gun, *c.target, c.range);
            });
            if (candidate != candidates.end()) fire_gun_salvo(ship, *candidate->target, gun, candidate->range, true);
        }

    if (ship.salvo_cooldown_sec > 0.0) return;
    const int reserve = ship.doctrine[DoctrineField::MissileReserve];
    for (const auto& candidate : candidates) {
        Entity& target = *candidate.target;
        const int salvo_size = game_doctrine::rounds(ship.doctrine, candidate.kind);
        double range_fraction = game_doctrine::range_fraction(ship.doctrine, candidate.kind);
        if (answers_far && candidate.kind == game_doctrine::TargetKind::Surface && candidate.contact->affiliation == ContactAffiliation::Hostile)
            range_fraction = std::max(range_fraction, game_doctrine::range_fraction(Doctrine{}, candidate.kind));
        int fired = 0;
        for (auto& weapon : ship.weapon_inventory) {
            if (weapon.category == WeaponInventoryCategory::Gun ||
                !weapon.supported_by_current_employment_model ||
                weapon.quantity <= reserve || weapon.max_range_nm <= 0.0 || !suits(candidate, weapon)) continue;
            const bool straight = weapon.payload.straight; // GR-072: aimed at where the target will be, so that must be known.
            if (straight && (!candidate.contact->motion_known ||
                !game_doctrine::position_good_enough(ship.doctrine, *candidate.contact, game_straight_torpedo::AUTOMATIC_TOLERANCE_NM))) continue;
            // A torpedo with several speeds is fired automatically only where its fast one gets there:
            // a target that is awake outruns the others.
            const bool at_air = weapon.surface_to_air && candidate.kind == game_doctrine::TargetKind::Air;
            const double reach = at_air ? air_launch_limit_nm(ship, weapon, *candidate.contact)
                : weapon.payload.fast.range_nm > 0.0 && !straight ? weapon.payload.fast.range_nm : candidate.kind == game_doctrine::TargetKind::Air ? weapon.max_range_nm : weapon.surface_reach_nm(); // GR-072 has its own limit.
            if (candidate.range > reach * range_fraction + 0.01 ||
                !(at_air ? gets_there(ship, *candidate.contact, weapon.speed_kts, air_run_nm(ship, weapon) + 0.01)
                         : gets_there(ship, *candidate.contact, weapon))) continue;
            // Nobody ordered this shot, so it must not endanger others, unless on Free.
            if (rules[game_doctrine::control_for(candidate.kind)] != static_cast<uint8_t>(WeaponControlStatus::Free) &&
                candidate.kind != game_doctrine::TargetKind::Air && !straight && // It looks along its lane instead.
                bystander_near(ship, target.id, *candidate.contact, candidate.range, weapon.speed_kts)) continue;
            if (const auto kind = gr017_munition(weapon, target)) {
                // One weapon type per target, topped up to the salvo size.
                // SAMs are kept for air targets unless ordered manually.
                if (*kind == Munition::Sam && candidate.kind != game_doctrine::TargetKind::Air) continue;
                // Each ship fires its own spreads; most of one will miss.
                if (straight ? std::count_if(entities.begin(), entities.end(), [&](const Entity& e) {
                        return e.alive && e.is_missile && e.missile_launcher_id == ship.id && e.munition.straight && e.munition.intended_target_id == target.id; }) >= salvo_size
                    : weapons_in_flight(ship.side, target.id) >= salvo_size) { if (straight) continue; break; }
                if (launch_gr017_weapon(ship, target, weapon, *kind, true)) { ++fired; break; }
                continue;
            }
            if (target.is_missile) continue;
            const int rounds = std::min(salvo_size, weapon.quantity - reserve);
            for (int n = 0; n < rounds; ++n)
                if (launch_single_missile(ship, target, weapon, true)) ++fired;
        }
        if (fired > 0) {
            ship.salvo_cooldown_sec = 20.0;
            break;
        }
    }
}
