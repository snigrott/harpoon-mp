// Whom to fight, from where, and when to hold fire. Never more than the rules of engagement allow.
// Part of class ComputerCommander (commander.hpp).
#include "../geo.hpp"
#include "commander.hpp"

// Weapon control and range of the unit, whoever set them: itself, its mission or its side.
WeaponControlStatus ComputerCommander::allowed(const TrackState& unit, bool submarine) {
    return static_cast<WeaponControlStatus>(unit.doctrine[submarine ? DoctrineField::WeaponsSubsurface : DoctrineField::WeaponsSurface]);
}

// Part of a weapon's range from which to attack: no more than the rules allow.
double ComputerCommander::share(const TrackState& unit, double wanted, bool submarine) {
    return std::min(wanted, unit.doctrine[submarine ? DoctrineField::RangeSubsurface : DoctrineField::RangeSurface] / 100.0 * 0.95);
}

// Homing weapons take what they find. Is anybody else near the target, or
// could they be by the time the weapon gets there?
bool ComputerCommander::clear_shot(const TrackState& shooter, const TrackState& target, double weapon_speed) const {
    const double hours = weapon_speed > 0.0 ? distance(shooter, target) / weapon_speed : 0.0;
    const bool free = allowed(shooter, target.platform_domain == PlatformDomain::Subsurface) == WeaponControlStatus::Free;
    const auto in_danger = [&](const TrackState& other) {
        return doctrine::in_the_way(distance(other, target), target.uncertainty_major_nm, other.motion_known, other.speed_kts, hours);
    };
    for (const TrackState* unit : own_)
        if (unit != &shooter && !unit->is_aircraft && !unit->is_submarine && in_danger(*unit)) return false;
    for (const TrackState* c : contacts_)
        if (c != &target && plotted(*c) && doctrine::to_be_spared(c->affiliation, free) && !fast(*c) && !torpedo(*c) &&
            (c->platform_domain == PlatformDomain::Surface || c->platform_domain == PlatformDomain::Unknown) && in_danger(*c)) return false;
    return true;
}

// GR-036: whether the launcher points that way as the ship is heading now.
bool ComputerCommander::bears(const TrackState& unit, const WeaponState& w, const TrackState& target) {
    return !(w.arc & game_firing_arcs::ALL) || std::abs(game_firing_arcs::turn_to_bear(w.arc, turn(unit.heading_deg, bearing(unit, target)))) < 1.0;
}

// Fire a salvo, then wait for its result before spending another. Only holds
// back fire that the rules allow, and leaves the rules as they are. On Hold nothing is fired except in return.
void ComputerCommander::pace_fire(const TrackState& unit, Unit& memory) {
    const auto control = allowed(unit);
    if (unit.is_aircraft || control == WeaponControlStatus::Hold) return;
    int fired = 0; double slowest = 0.0;
    const WeaponState* missile = nullptr; const WeaponState* longest = nullptr;
    for (size_t i = 0; i < unit.weapon_count; ++i) {
        const auto& w = unit.weapons[i];
        if (!(w.weapon_type == 4 || (w.weapon_type == 1 && w.weapon_id <= 1)) || (w.land & LAND_ONLY)) continue;
        const int spent = memory.salvo_start.try_emplace(w.weapon_id, w.ammo).first->second - w.ammo;
        fired += spent;
        if (spent > 0 && w.speed_kts > 0.0f) slowest = slowest > 0.0 ? std::min<double>(slowest, w.speed_kts) : w.speed_kts;
        if (w.ammo == 0 || w.speed_kts <= 0.0f) continue;
        if (w.weapon_id == 0 && w.weapon_type == 1) missile = &w;
        if (!longest || w.range_nm > longest->range_nm) longest = &w;
    }
    const auto ship = [&](const TrackState& c) {
        return (hostile_vessel(c) || (control == WeaponControlStatus::Free && unknown_vessel(c))) && c.platform_domain != PlatformDomain::Subsurface;
    };
    const TrackState* target = nearest(unit, [&](const TrackState& c) { return ship(c) && hostile_vessel(c); });
    if (!target) target = nearest(unit, ship);
    const bool close = target && distance(unit, *target) <= unit.gun_range_nm;
    if (!memory.waiting && fired >= SALVO) {
        const double range = target ? distance(unit, *target) : unit.weapon_range_nm;
        memory.waiting = true;
        memory.fire_again_sec = now_ + std::clamp(slowest > 0.0 ? range / slowest * 3600.0 : 0.0, 0.0, 1200.0) + 60.0;
    } else if (memory.waiting && now_ >= memory.fire_again_sec) {
        memory.waiting = false;
        memory.salvo_start.clear();
    }
    const bool fouled = target && longest && !clear_shot(unit, *target, longest->speed_kts);
    // Long torpedo shots give the target too much time to turn away.
    const bool too_far = unit.is_submarine && target && longest && distance(unit, *target) > longest->range_nm * TORPEDO_SHOT;
    // Held unless there is a clear shot now: a contact can turn out to be hostile
    // at any moment, and automatic fire would not look who else is there.
    // Guns only hit what they are aimed at.
    const bool hold = !close && (memory.waiting || fouled || too_far || !target);
    if (hold != memory.holding) {
        memory.holding = hold;
        because(unit, doctrine::Stage::Rules, !hold ? "may fire" : !target ? "holds fire: nobody to fire at" : memory.waiting ? "holds fire: waits for the last salvo"
            : fouled ? "holds fire: somebody else is near" : "holds fire: too far for a torpedo at", target);
        hold_fire(unit, hold);
    }
    // Automatic fire goes to the nearest enemy. When that one is shielded by
    // somebody else, order a salvo at one that is not.
    if (fouled && !close && !memory.waiting && missile && missile->ready)
        if (const TrackState* other = nearest(unit, [&](const TrackState& c) {
                return ship(c) && c.fcs_quality >= FireControlQuality::Positional &&
                    distance(unit, c) <= missile->reach_nm * unit.doctrine[DoctrineField::RangeSurface] / 100.0 && bears(unit, *missile, c) && clear_shot(unit, c, missile->speed_kts); })) {
            CommandPacket shot = blank(&unit);
            shot.fire_missile = 1; shot.weapon_slot = missile->weapon_id; shot.target_contact_handle = other->id;
            for (int n = 0; n < std::min<int>(unit.doctrine[DoctrineField::RoundsSurface], missile->ammo); ++n) orders_.push_back(shot);
        }
}

// GR-048: whether a ship that is running may still fire missiles at whoever attacked it. Only for ships whose
// fire the computer paces: after a salvo they go on running.
bool ComputerCommander::can_answer(const TrackState& unit, const TrackState& enemy) const {
    return commanded_ == &unit && !unit.is_aircraft && !unit.is_submarine && doctrine::current(enemy) && enemy.fcs_quality >= FireControlQuality::Positional &&
        (allowed(unit) != WeaponControlStatus::Hold || unit.doctrine[DoctrineField::ReturnFire]) &&
        game_doctrine::position_good_enough(unit.doctrine, enemy, game_doctrine::HOMING_MISSILE_TOLERANCE_NM);
}

// GR-036: the nearest course on which something can fire at a target in range. answers: with missiles, in return.
double ComputerCommander::unmask(const TrackState& unit, const Unit& memory, const TrackState& target, double course, bool answers) const {
    const bool submerged = target.platform_domain == PlatformDomain::Subsurface;
    if ((!submerged && (memory.waiting || memory.holding)) || (!answers && allowed(unit, submerged) == WeaponControlStatus::Hold)) return course;
    const double relative = turn(course, bearing(unit, target)), range = distance(unit, target);
    // A ship that runs has the enemy right astern, where both sides are as good. Then she goes on turning the way she does,
    // or the last decimal would decide, anew each time.
    const auto better = [&](double a, double b) {
        const double less = std::abs(a) - std::abs(b);
        return std::abs(less) > EVEN_DEG ? less < 0.0 : std::abs(turn(unit.heading_deg, course + a)) < std::abs(turn(unit.heading_deg, course + b)); };
    double best = 360.0;
    for (size_t i = 0; i < unit.weapon_count; ++i) {
        const auto& w = unit.weapons[i];
        if (answers && w.weapon_type != 1) continue;
        const double part = w.weapon_type == 4 ? share(unit, TORPEDO_SHOT, submerged) : w.weapon_type == 2 ? 1.0
            : unit.doctrine[submerged ? DoctrineField::RangeSubsurface : DoctrineField::RangeSurface] / 100.0;
        if (!(w.weapon_type == 4 || w.weapon_type == 2 || (w.weapon_type == 1 && w.weapon_id <= 1)) ||
            w.ammo == 0 || range > w.reach_nm * part || !(w.arc & game_firing_arcs::ALL)) continue;
        // Well inside the arc: on its edge the next small change of the bearing would mask it again.
        const double left = game_firing_arcs::turn_to_bear(w.arc, relative - ARC_MARGIN_DEG), right = game_firing_arcs::turn_to_bear(w.arc, relative + ARC_MARGIN_DEG);
        const bool astride = left * right < 0.0; // One way for each side of the arc.
        const auto fully = [](double way) { return way + std::copysign(ARC_MARGIN_DEG, way); };
        const double needed = astride ? (better(left, right) ? fully(left) : fully(right)) : std::abs(left) > std::abs(right) ? left : right;
        if (best == 360.0 || better(needed, best)) best = needed;
    }
    return best == 360.0 ? course : wrap(course + best);
}

game_surface_tactics::Aggressiveness ComputerCommander::aggressiveness(const TrackState& unit) {
    return static_cast<game_surface_tactics::Aggressiveness>(unit.doctrine[DoctrineField::Aggressiveness]);
}

// K1, GR-075: her missiles do not reach the enemy, but those of a ship beside her do. Then she stays with that ship and
// lends it her defences, instead of closing alone under fire, whatever her captain is like.
bool ComputerCommander::stay_with_group(const TrackState& unit, const TrackState& enemy) {
    if (distance(unit, enemy) <= unit.weapon_range_nm * share(unit, 1.0)) return false;
    const TrackState* with = nullptr;
    for (const TrackState* other : own_) {
        if (other == &unit || other->is_aircraft || other->is_submarine || !armed(*other) || other->weapon_range_nm <= unit.weapon_range_nm ||
            (distance(unit, *other) > COMPANY_NM && !(unit.group && unit.group == other->group))) continue;
        if (!with || distance(unit, *other) < distance(unit, *with)) with = other;
    }
    if (!with) return false;
    because(unit, doctrine::Stage::Fight, "out of her reach, stays with her group against", &enemy);
    if (distance(unit, *with) > COMPANY_KEEP_NM) go(unit, bearing(unit, *with), 25.0);
    else go(unit, with->heading_deg, with->speed_kts);
    return true;
}

// GR-075: with guns and unguided torpedoes. False when the ship had better keep away.
bool ComputerCommander::fight(const TrackState& unit, const TrackState& enemy) {
    namespace tactics = game_surface_tactics;
    tactics::Ship ship{unit.heading_deg, unit.gun_range_nm, false, share(unit, 1.0)};
    for (size_t i = 0; i < unit.weapon_count; ++i) ship.torpedoes_ready |= unit.weapons[i].spreads_ready > 0;
    const auto plan = tactics::plan(ship, aggressiveness(unit));
    if (plan.distance_nm <= 0.0) return false;
    const double range = distance(unit, enemy);
    // Where they meet if she keeps her course.
    double ahead = bearing(unit, enemy);
    if (enemy.motion_known && enemy.speed_kts >= 1.0f) {
        const double hours = std::min(range / tactics::FIGHTING_KTS, 0.5);
        ahead = geo::bearing(unit, geo::ahead(enemy, enemy.heading_deg, enemy.speed_kts * hours));
    }
    because(unit, doctrine::Stage::Fight, plan.torpedo_run ? "goes in with torpedoes at" : "fights with guns", &enemy);
    go(unit, tactics::course(ship, plan, bearing(unit, enemy), ahead, range), plan.torpedo_run && aggressiveness(unit) == tactics::Aggressiveness::Press && range > plan.distance_nm * 1.1 ? maximum_speed() : tactics::FIGHTING_KTS);
    return true;
}

// Ships leave submarines to others unless submarines are what they are there for.
bool ComputerCommander::hunt_submarine(const TrackState& unit, const Unit& memory) {
    if (style().targets != TargetChoice::Submarines) return false;
    double reach = 0.0;
    for (size_t i = 0; i < unit.weapon_count; ++i)
        if (unit.weapons[i].weapon_type == 4 && unit.weapons[i].ammo > 0) reach = std::max<double>(reach, unit.weapons[i].reach_nm);
    if (reach <= 0.0) return false; // It keeps listening on its station.
    const TrackState* boat = nearest(unit, [&](const TrackState& c) { return c.platform_domain == PlatformDomain::Subsurface && fair_game(unit, c); });
    if (!boat) return cross_bearing(unit, 12.0); // Slow enough to go on hearing it.
    const double speed = style().enemy == EnemyAction::Attack ? 15.0 : 12.0, wanted = style().keep_nm > 0.0f ? style().keep_nm : style().enemy == EnemyAction::Attack && allowed(unit, true) != WeaponControlStatus::Hold ? reach * share(unit, 0.6, true) : SHADOW_NM;
    because(unit, doctrine::Stage::Fight, "hunts submarine", boat);
    go(unit, unmask(unit, memory, *boat, course_to_range(unit, *boat, wanted, speed)), speed);
    return true;
}

// A submarine to go after: a known enemy, or anyone at all when the rules say so.
bool ComputerCommander::fair_game(const TrackState& unit, const TrackState& c) const {
    return quarry(c) || (unit.doctrine[DoctrineField::WeaponsSubsurface] == static_cast<uint8_t>(WeaponControlStatus::Free) && style().enemy != EnemyAction::Ignore &&
        game_strategy::about(style(), c.platform_domain) && unknown_vessel(c) && concerns(c));
}
