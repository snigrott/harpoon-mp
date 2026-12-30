// First: the unit itself. Away from torpedoes and missiles, and out of a fight it would lose.
// Part of class ComputerCommander (commander.hpp).
#include "commander.hpp"

// GR-089: a ship that runs for its life does not wait for its escorts.
bool ComputerCommander::saves_itself(const TrackState& unit, Unit& memory) {
    const size_t before = orders_.size();
    if (!survive(unit, memory)) return false;
    if (!unit.is_aircraft)
        for (size_t i = before; i < orders_.size(); ++i) if (orders_[i].controlled_id == unit.id) orders_[i].evading_missile = 1;
    return true;
}

// The ship comes first: away from torpedoes, then away from whoever is
// shooting at it or could finish it off. True while that decides the course.
bool ComputerCommander::survive(const TrackState& unit, Unit& memory) {
    const bool hit = memory.last_dp >= 0 && unit.dp < memory.last_dp;
    memory.last_dp = unit.dp;
    const bool evade = unit.doctrine[DoctrineField::Evade];
    if (evade && (unit.is_aircraft ? evade_missile(unit, memory) : evade_torpedo(unit, memory))) return true;

    const TrackState* missile = unit.is_submarine ? nullptr : unit.is_aircraft ? missile_at_aircraft(unit) : incoming_missile(unit);
    // GR-075: surface ships may be told to stand and fight.
    const auto how = unit.is_aircraft || unit.is_submarine ? game_surface_tactics::Aggressiveness::Cautious : aggressiveness(unit);
    if (evade && ((hit && game_surface_tactics::runs_when_hit(how)) || (missile && game_surface_tactics::runs_from_missiles(how)))) memory.withdraw_until = now_ + ALERT_SEC;
    const TrackState* enemy = nearest(unit, [&](const TrackState& c) {
        return hostile_vessel(c) && c.platform_domain != PlatformDomain::Subsurface; });
    const bool crippled = unit.max_dp > 0 && unit.dp < unit.max_dp * unit.doctrine[DoctrineField::WithdrawBelow] / 100.0 && enemy && distance(unit, *enemy) < SAFE_NM;
    if (now_ >= memory.withdraw_until && !crippled) return false;
    if (!memory.withdrew) notices_.push_back(std::string("HELM: ") + unit.label + (crippled ? " is badly damaged and withdraws" : " is under attack and withdraws"));
    memory.withdrew = true;
    if (enemy) memory.withdraw_course = bearing(*enemy, unit);
    else if (missile) memory.withdraw_course = missile->solution == ContactSolution::BearingOnly ? missile->bearing_deg + 180.0 : bearing(*missile, unit);
    else if (memory.withdraw_course < 0.0) memory.withdraw_course = unit.heading_deg;
    // It gets away with its stern to the enemy, where many launchers cannot fire. First it answers.
    const double away = clear_of_others(unit, memory.withdraw_course);
    const double course = enemy && !crippled && can_answer(unit, *enemy) ? unmask(unit, memory, *enemy, away, true) : away;
    if (course != away) because(unit, doctrine::Stage::Fight, "withdraws, but turns to fire back at", enemy);
    else because(unit, doctrine::Stage::Survive, crippled ? "badly damaged, withdraws" : "under attack, withdraws", enemy);
    // A submarine gets away by not being heard.
    // An aircraft takes afterburner off once nothing is coming at it any more: it would soon be empty (GR-094).
    go(unit, course, unit.is_submarine ? std::min(memory.quiet_speed, QUIET_WITHDRAWAL_KTS)
        : unit.is_aircraft && !missile && unit.military_kts > 0.0f ? unit.military_kts : maximum_speed());
    return true;
}

const TrackState* ComputerCommander::missile_at_aircraft(const TrackState& unit) const {
    const TrackState* missile = incoming_missile(unit);
    return missile && missile->solution != ContactSolution::BearingOnly && distance(unit, *missile) > AIRCRAFT_ALARM_NM ? nullptr : missile;
}

// GR-048. Across the missile's path, which is hardest for it to follow.
bool ComputerCommander::evade_missile(const TrackState& unit, Unit& memory) {
    const TrackState* missile = missile_at_aircraft(unit);
    if (missile || unit.missile_warning) {
        memory.withdraw_until = now_ + ALERT_SEC; // Afterwards it keeps away from whoever fired.
        const double from = !missile ? unit.missile_warning_deg : missile->solution == ContactSolution::BearingOnly ? missile->bearing_deg : bearing(unit, *missile);
        memory.withdraw_course = wrap(from + 180.0);
        const double right = wrap(from + 90.0), left = wrap(from - 90.0);
        if (!memory.dodging) memory.evade_course = std::abs(turn(unit.heading_deg, right)) >= std::abs(turn(unit.heading_deg, left)) ? right : left; // The harder turn.
        memory.evade_until = now_ + 2.0 * THINK_SEC;
    }
    if (now_ >= memory.evade_until) { memory.dodging = false; return false; }
    if (!memory.dodging) notices_.push_back(std::string("HELM: ") + unit.label + " evades a missile");
    memory.dodging = true;
    because(unit, doctrine::Stage::Survive, "evades a missile", missile);
    const size_t before = orders_.size();
    go(unit, memory.evade_course, maximum_speed());
    if (orders_.size() == before) orders_.push_back(blank(&unit)); // Already on that course.
    orders_.back().evading_missile = 1;
    return true;
}

// Running past a merchant would draw the missiles to it.
double ComputerCommander::clear_of_others(const TrackState& unit, double course) const {
    const TrackState* other = nearest(unit, [](const TrackState& c) {
        return plotted(c) && c.affiliation != ContactAffiliation::Hostile && (c.platform_domain == PlatformDomain::Surface || c.platform_domain == PlatformDomain::Unknown); });
    if (!other || distance(unit, *other) > 10.0) return course;
    const double off = turn(course, bearing(unit, *other));
    return std::abs(off) < 60.0 ? wrap(course + off + (off >= 0.0 ? -60.0 : 60.0)) : course;
}

// A missile coming at this ship, or its seeker heard by it.
const TrackState* ComputerCommander::incoming_missile(const TrackState& unit) const {
    const TrackState* best = nullptr; double best_range = std::numeric_limits<double>::infinity();
    for (const TrackState* c : contacts_) {
        const auto r = doctrine::report(*c, unit);
        if (!doctrine::missile_attack(r)) continue;
        const double range = r.plotted ? r.range_nm : game_doctrine::ATTACK_WARNING_NM;
        if (range < best_range) { best = c; best_range = range; }
    }
    return best;
}

bool ComputerCommander::evade_torpedo(const TrackState& unit, Unit& memory) {
    const TrackState* closest = nullptr; double closest_range = std::numeric_limits<double>::infinity(), from = 0.0;
    for (const TrackState* c : contacts_) {
        const auto r = doctrine::report(*c, unit);
        if (!doctrine::torpedo_attack(r)) continue;
        const double range = r.plotted ? r.range_nm : game_doctrine::TORPEDO_WARNING_NM;
        const double direction = r.plotted ? bearing(unit, *c) : c->bearing_deg;
        if (range < closest_range) { closest = c; closest_range = range; from = direction; }
    }
    if (closest) { memory.evade_until = now_ + EVADE_SEC; memory.evade_course = wrap(from + 180.0); }
    // GR-074: tracks in sight are close, and combed.
    const bool combs = !closest && unit.wake_warning;
    if (combs) {
        memory.evade_until = std::max(memory.evade_until, now_ + game_torpedo_wake::EVADE_SEC);
        memory.evade_course = game_torpedo_wake::comb(unit.heading_deg, unit.wake_track_deg);
    }
    if (now_ >= memory.evade_until) { memory.dodging = false; return false; }
    if (!memory.dodging) notices_.push_back(std::string("HELM: ") + unit.label + (combs ? " combs torpedo tracks" : " turns away from a torpedo"));
    memory.dodging = true;
    because(unit, doctrine::Stage::Survive, combs ? "combs torpedo tracks" : "turns away from a torpedo");
    // Submarines also leave the depth the torpedo was sent to.
    std::optional<double> depth;
    if (unit.is_submarine) depth = memory.cruise_elevation > unit.min_elevation_m * 0.5 ? unit.min_elevation_m * 0.75 : unit.min_elevation_m * 0.25;
    go(unit, memory.evade_course, maximum_speed(), depth);
    return true;
}
