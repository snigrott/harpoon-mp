// What a ship does by itself. Nothing here knows the game, only OwnShip (captain.hpp).
#include "../geo.hpp"
#include "captain.hpp"
#include "assess.hpp"
#include <algorithm>
#include <string>
#include <utility>

namespace doctrine {
namespace {

// Position error the weapon can absorb.
double tolerance_nm(const WeaponInventoryItem& weapon) {
    if (weapon.category == WeaponInventoryCategory::Gun) return game_doctrine::GUN_TOLERANCE_NM;
    if (weapon.surface_to_air) return game_doctrine::SAM_TOLERANCE_NM;
    return weapon.category == WeaponInventoryCategory::Torpedo || weapon.payload.payload_damage_dp > 0.0
        ? game_doctrine::TORPEDO_TOLERANCE_NM : game_doctrine::HOMING_MISSILE_TOLERANCE_NM;
}

// Launch SAMs at tracked incoming anti-ship missiles. Radar EMCON stays the
// player's decision: with the director silent, nothing is launched.
void shoot_down(OwnShip& own) {
    Entity& ship = own.self();
    if (ship.sam_cooldown_sec > 0.0) return;
    struct Threat { Known missile; double range; };
    std::vector<Threat> threats;
    for (const Known& missile : own.known()) {
        // GR-028: only what this side has recognized as a missile. One that
        // is not closing on us is engaged only when defending freely.
        const SideContact& contact = *missile.contact;
        if (!(ship.doctrine.self_defense() == DoctrinePosture::Free
                ? game_auto_classification::is_missile(contact.contact_type)
                : game_auto_classification::is_vampire(contact.contact_type)) || contact.fcs_quality < FireControlQuality::Positional ||
            !current(contact, own.now())) continue;
        if (own.on_the_way(missile) >= ship.doctrine[DoctrineField::RoundsMissile]) continue;
        threats.push_back({missile, own.range_nm(missile)});
    }
    std::sort(threats.begin(), threats.end(), [](const Threat& a, const Threat& b) {
        return a.range != b.range ? a.range < b.range : a.missile.id < b.missile.id;
    });
    for (const auto& threat : threats) {
        // A ship takes the one that reaches farthest. A fighter takes the one most likely to hit, and only
        // evades if none has a real chance (GR-090). When it does both, it fires first. Neither wastes one on a
        // missile it will hardly hit, such as one that flies past to another ship (GR-127).
        WeaponInventoryItem* chosen = nullptr;
        double best = 0.0;
        for (auto& weapon : ship.weapon_inventory) {
            if (!weapon.surface_to_air || !own.sam_ready(weapon, threat.missile)) continue;
            const auto chance = own.chance_against_missile(weapon, threat.missile);
            if (chance && *chance < own.least_chance_against_missile()) continue;
            const double merit = chance && ship.vertical.domain == OperatingDomain::Air ? *chance : weapon.max_range_nm;
            if (!chosen || merit > best) { chosen = &weapon; best = merit; }
        }
        if (chosen && own.launch(*chosen, threat.missile, Munition::Sam)) return;
    }
}

// Could a homing weapon find somebody else near the target? Uses the side's
// own picture. Friends and neutrals always count, the unknown unless on Free.
bool bystander_near(OwnShip& own, const Known& aimed_at, double range_nm, double weapon_speed_kts, bool free) {
    const Entity& ship = own.self();
    const SideContact& target = *aimed_at.contact;
    const double hours = weapon_speed_kts > 0.0 ? range_nm / weapon_speed_kts : 0.0;
    const auto near = [&](double x, double y, bool motion_known, double speed) {
        return in_the_way(geo::distance(geo::estimated(target), geo::Place{x, y}), target.uncertainty_major_nm, motion_known, speed, hours);
    };
    if (own.any_friend([&](const Entity& e) {
            return e.alive && !e.is_missile && e.id != ship.id && !e.is_submarine && !e.land_base && !e.vertical.altitude_m &&
                near(e.lon, e.lat, true, e.speed_kts); })) return true;
    return std::any_of(own.contacts().begin(), own.contacts().end(), [&](const auto& entry) {
        const SideContact& c = entry.second;
        const Kind kind = contact_aging::kind_of(c);
        if (entry.first == aimed_at.id || c.ended || !to_be_spared(c.affiliation, free) || !is_positional(c.kind) ||
            (kind != Kind::Ship && kind != Kind::Unknown)) return false;
        return near(c.estimated_lon, c.estimated_lat, c.motion_known, c.estimated_speed_kts);
    });
}

// For the nearest known enemy: how far the ship got on the way to firing at it.
struct Reason {
    int step = 0;
    const char* why = "";
    void reached(int now, const char* text) { if (now > step) { step = now; why = text; } }
};

} // namespace

// GR-029: signs of an attack that the unit itself can see.
Attack under_attack(OwnShip& own) {
    const Entity& ship = own.self();
    const auto any = [&](bool (*attack)(const Report&)) {
        return std::any_of(own.contacts().begin(), own.contacts().end(), [&](const auto& entry) {
            const SideContact& contact = entry.second;
            return !contact.ended && attack(report(contact, own.now(), ship.lon, ship.lat, !is_positional(contact.kind) && own.hears(entry.first)));
        });
    };
    const double hit = std::max(ship.struck_sec, ship.shelled_sec);
    Attack attack;
    attack.by_missile_or_shell = (hit >= 0.0 && hit >= own.now() - 1.0) || any(missile_attack);
    // Radars are no help against a torpedo, but the ship may still shoot back.
    attack.by_torpedo = !attack.by_missile_or_shell && any(torpedo_attack);
    return attack;
}

// GR-029: an attack on one is answered by every unit of the side in the same fight whose own rules say so.
bool may_return_fire(OwnShip& own) {
    const Entity& ship = own.self();
    if (!ship.doctrine[DoctrineField::ReturnFire]) return false;
    const auto attacked = [&](const Entity& e) {
        return e.return_fire_sec >= 0.0 && own.now() - e.return_fire_sec <= game_doctrine::ATTACK_OVER_SEC;
    };
    if (attacked(ship)) return true;
    return own.any_friend([&](const Entity& e) {
        return !e.is_missile && attacked(e) && geo::distance(ship, e) <= game_doctrine::SAME_FIGHT_NM;
    });
}

void defend(OwnShip& own) {
    Entity& ship = own.self();
    if (!ship.alive || ship.is_missile) return;
    if (ship.doctrine.self_defense() == DoctrinePosture::Hold) return;

    shoot_down(own);

    if (!ship.doctrine[DoctrineField::AutoChaff] || ship.chaff_timer_sec > 0.0) return;
    const bool freely = ship.doctrine.self_defense() == DoctrinePosture::Free;
    const double chaff_trigger_nm = freely ? 4.0 : 3.0;
    for (const Known& missile : own.known()) {
        const SideContact& contact = *missile.contact;
        if (!game_auto_classification::is_missile(contact.contact_type) || !current(contact, own.now())) continue;
        // A seeker heard without a range is reason enough when defending freely.
        const bool near = is_positional(contact.kind)
            ? game_auto_classification::is_vampire(contact.contact_type) && own.range_nm(missile) <= chaff_trigger_nm
            : freely && own.hears(missile.id);
        if (near && own.chaff()) break;
    }
}

// GR-029: who may be engaged depends on what the side knows, never on the truth.
void engage(OwnShip& own) {
    Entity& ship = own.self();
    if (!ship.alive || ship.is_missile) return;
    const bool return_fire = may_return_fire(own);
    Doctrine rules = ship.doctrine;
    if (ship.fire_held) rules[DoctrineField::WeaponsSurface] = static_cast<uint8_t>(WeaponControlStatus::Hold);
    struct Candidate {
        Known target;
        game_doctrine::TargetKind kind;
        double range;
    };
    std::vector<Candidate> candidates;
    std::optional<Known> enemy; // The nearest, for the reason.
    double enemy_nm = 0.0;
    Reason enemy_reason;
    for (const Known& target : own.known()) {
        const SideContact& contact = *target.contact;
        const Kind what = contact_aging::kind_of(contact);
        // GR-052: bases only by order. Missiles and torpedoes are for the ship's defenses.
        if (what == Kind::Land || what == Kind::Missile || what == Kind::Torpedo) continue;
        const bool hostile = contact.affiliation == ContactAffiliation::Hostile;
        const auto nearest_enemy = [&](int step, const char* why) {
            const double range = own.range_nm(target);
            if (!hostile || (enemy && enemy_nm <= range)) return;
            enemy = target; enemy_nm = range; enemy_reason = {step, why};
        };
        // Weapon release requires a side-owned positional solution.
        if (own.quality(target) < FireControlQuality::Positional) { nearest_enemy(1, "no position to fire at"); continue; }
        if (!current(contact, own.now())) { nearest_enemy(1, "contact lost"); continue; }
        // GR-030: a pause between salvos also holds while the ship is under attack. It is no rule that return fire could lift.
        const bool pause = ship.fire_held && game_doctrine::target_kind(contact) == game_doctrine::TargetKind::Surface;
        const auto permission = game_doctrine::may_engage(rules, contact, return_fire && !pause);
        if (!permission.allowed) { nearest_enemy(2, ship.fire_held ? "fire held by the commander" : permission.reason); continue; }
        // GR-099: weapons free is no reason to fire at somebody who by all signs carries passengers.
        if (!hostile && permission.kind == game_doctrine::TargetKind::Air && own.taken_for_airliner(target)) {
            own.because(Stage::Identify, "flies like an airliner, not fired at", target);
            continue;
        }
        candidates.push_back({target, permission.kind, own.range_nm(target)});
        nearest_enemy(3, "no weapon for it");
    }
    const auto explain = [&] {
        // Reloading, it is still in the fight it was in.
        const bool reloading = ship.salvo_cooldown_sec > 0.0 || std::any_of(ship.weapon_inventory.begin(), ship.weapon_inventory.end(),
            [](const WeaponInventoryItem& w) { return w.category == WeaponInventoryCategory::Gun && w.cooldown_sec > 0.0; });
        if (enemy && (enemy_reason.step == 9 || !reloading)) own.because(enemy_reason.step == 2 ? Stage::Rules : Stage::Fight, enemy_reason.why, *enemy);
    };
    const auto reached = [&](const Candidate& c, int step, const char* why) { if (enemy && enemy->id == c.target.id) enemy_reason.reached(step, why); };
    if (candidates.empty()) return explain();
    // GR-029: a ship that is itself under attack does not wait for a hostile ship to come closer.
    const bool answers_far = ship.doctrine[DoctrineField::ReturnFire] && ship.contact_type == "surface" &&
        ship.return_fire_sec >= 0.0 && own.now() - ship.return_fire_sec <= game_doctrine::ATTACK_OVER_SEC;

    // Contacts known to be hostile first, then the closest.
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        const bool hostile_a = a.target.contact->affiliation == ContactAffiliation::Hostile;
        const bool hostile_b = b.target.contact->affiliation == ContactAffiliation::Hostile;
        return hostile_a != hostile_b ? hostile_a : a.range < b.range;
    });
    // A weapon must suit the target as it is believed to be.
    const auto suits = [&](const Candidate& candidate, const WeaponInventoryItem& weapon) {
        const char* believed = game_doctrine::domain_name(candidate.kind);
        if (!game_weapon_employment::lists(weapon.target_domains, believed)) return false;
        if (game_doctrine::position_good_enough(ship.doctrine, *candidate.target.contact, tolerance_nm(weapon))) return true;
        reached(candidate, 4, "its position is too uncertain");
        return false;
    };

    if (ship.doctrine[DoctrineField::AutoGuns])
        for (auto& gun : ship.weapon_inventory) { // GR-069: each kind of gun picks its own target.
            if (gun.category != WeaponInventoryCategory::Gun || gun.cooldown_sec > 0.0) continue;
            const auto candidate = std::find_if(candidates.begin(), candidates.end(), [&](const Candidate& c) {
                return suits(c, gun) && own.gun_can_fire(gun, c.target, c.range);
            });
            if (candidate != candidates.end()) {
                reached(*candidate, 9, "fires at it");
                own.fire_gun(gun, candidate->target, candidate->range);
            }
        }

    if (ship.salvo_cooldown_sec > 0.0) return explain();
    const int reserve = ship.doctrine[DoctrineField::MissileReserve];
    for (const auto& candidate : candidates) {
        const SideContact& contact = *candidate.target.contact;
        const int salvo_size = game_doctrine::rounds(ship.doctrine, candidate.kind);
        double range_fraction = game_doctrine::range_fraction(ship.doctrine, candidate.kind);
        if (answers_far && candidate.kind == game_doctrine::TargetKind::Surface && contact.affiliation == ContactAffiliation::Hostile)
            range_fraction = std::max(range_fraction, game_doctrine::range_fraction(Doctrine{}, candidate.kind));
        int fired = 0;
        for (auto& weapon : ship.weapon_inventory) {
            if (weapon.category == WeaponInventoryCategory::Gun ||
                !weapon.supported_by_current_employment_model ||
                weapon.quantity <= reserve || weapon.max_range_nm <= 0.0 || !suits(candidate, weapon)) continue;
            const bool straight = weapon.payload.straight; // GR-072: aimed at where the target will be, so that must be known.
            if (straight && (!contact.motion_known ||
                !game_doctrine::position_good_enough(ship.doctrine, contact, game_straight_torpedo::AUTOMATIC_TOLERANCE_NM))) continue;
            // A torpedo with several speeds is fired automatically only where its fast one gets there:
            // a target that is awake outruns the others.
            const bool at_air = weapon.surface_to_air && candidate.kind == game_doctrine::TargetKind::Air;
            const double reach = at_air ? own.air_limit_nm(weapon, candidate.target)
                : weapon.payload.fast.range_nm > 0.0 && !straight ? weapon.payload.fast.range_nm : candidate.kind == game_doctrine::TargetKind::Air ? weapon.max_range_nm : weapon.surface_reach_nm(); // GR-072 has its own limit.
            if (candidate.range > reach * range_fraction + 0.01 || !own.gets_there(weapon, candidate.target, at_air)) {
                reached(candidate, 5, "out of range");
                continue;
            }
            // Nobody ordered this shot, so it must not endanger others.
            if (candidate.kind != game_doctrine::TargetKind::Air && !straight && // It looks along its lane instead.
                bystander_near(own, candidate.target, candidate.range, weapon.speed_kts,
                    rules[game_doctrine::control_for(candidate.kind)] == static_cast<uint8_t>(WeaponControlStatus::Free))) {
                reached(candidate, 6, "somebody else is near it");
                continue;
            }
            if (const auto kind = own.munition(weapon, candidate.target)) {
                // One weapon type per target, topped up to the salvo size.
                // SAMs are kept for air targets unless ordered manually.
                if (*kind == Munition::Sam && candidate.kind != game_doctrine::TargetKind::Air) continue;
                // Each ship fires its own spreads; most of one will miss.
                if ((straight ? own.own_spreads(candidate.target) : own.on_the_way(candidate.target)) >= salvo_size) {
                    reached(candidate, 8, "enough weapons on their way");
                    if (straight) continue;
                    break;
                }
                reached(candidate, 7, "not ready to launch");
                if (own.launch(weapon, candidate.target, *kind)) { ++fired; break; }
                continue;
            }
            const int rounds = std::min(salvo_size, weapon.quantity - reserve);
            reached(candidate, 7, "not ready to launch");
            for (int n = 0; n < rounds; ++n)
                if (own.launch_missile(weapon, candidate.target)) ++fired;
        }
        if (fired > 0) {
            reached(candidate, 9, "fires at it");
            ship.salvo_cooldown_sec = 20.0;
            break;
        }
    }
    explain();
}

} // namespace doctrine
