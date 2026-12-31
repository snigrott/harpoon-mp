// Who is that? What gives a contact away, and who goes to take a look.
// Part of class ComputerCommander (commander.hpp).
#include "commander.hpp"

bool ComputerCommander::civil_radar(const std::string& name) {
    for (const char* word : {"Merchant", "Navigat", "Furuno"}) if (name.find(word) != std::string::npos) return true;
    return false;
}

// Two ships that keep the same course and speed, neither with a merchant's radar.
bool ComputerCommander::in_company(const TrackState& a, const TrackState& b) const {
    if (&a == &b || !plotted(b) || fast(b) || torpedo(b) || b.platform_domain != PlatformDomain::Surface ||
        b.affiliation == ContactAffiliation::Neutral || evidence(b).civil_since >= 0.0) return false;
    return a.motion_known && b.motion_known && a.speed_kts > 5.0f && std::abs(a.speed_kts - b.speed_kts) <= 3.0f &&
        std::abs(turn(a.heading_deg, b.heading_deg)) <= 10.0 && distance(a, b) <= FORMATION_NM;
}

void ComputerCommander::note(const TrackState& c) {
    if (c.platform_identified || fast(c) || torpedo(c) || c.platform_domain == PlatformDomain::Air) return;
    Evidence& e = evidence_[c.id];
    const std::string radar = c.emitter;
    if (!radar.empty() && civil_radar(radar) && e.civil_since < 0.0) e.civil_since = now_;
    if (std::any_of(own_.begin(), own_.end(), [&](const TrackState* unit) {
            return plotted(c) && unit->is_aircraft && distance(*unit, c) <= LOOK_NM; })) e.looked_sec += THINK_SEC;
    if (radar.empty() && e.civil_since < 0.0 && plotted(c) && std::any_of(own_.begin(), own_.end(), [&](const TrackState* unit) {
            return unit->esm_range_nm > 0.0f && !unit->is_submarine && distance(*unit, c) <= SILENT_NM; })) e.silent_sec += THINK_SEC;
    const bool company = std::any_of(contacts_.begin(), contacts_.end(), [&](const TrackState* other) { return in_company(c, *other); });
    e.formation_sec = company ? e.formation_sec + THINK_SEC : 0.0;
    if ((!radar.empty() && !civil_radar(radar)) || (c.signal[0] && c.signal_military) || (c.claim[0] && c.claim_military)) e.suspicion = 1; // GR-103, GR-102.
    else {
        std::string why;
        const int signs = odd_signs(c, e, why); // GR-106. It takes two.
        if (signs >= 2 && !e.by_signs) reasons_.push_back(std::string("DECISION: ") + c.label + " looks suspicious: " + why);
        if (std::exchange(e.by_signs, signs >= 2) && signs < 2) e.suspicion = 0;
        if (e.by_signs) e.suspicion = 1;
        else if (e.civil_since >= 0.0) e.suspicion = signs ? 0 : -1;
        else if (c.platform_domain == PlatformDomain::Subsurface || e.silent_sec >= SILENT_SEC || e.formation_sec >= FORMATION_SEC) e.suspicion = 1;
    }
}

// GR-102: asks somebody nobody knows who it is: an aircraft, or a ship near enough to answer. Not a submarine. Whoever keeps radio silence asks nobody.
void ComputerCommander::ask_who(const TrackState& unit) {
    if (!unit.doctrine[DoctrineField::AskContacts] || unit.radio != RadioState::Reports || unit.unmanned_control || unit.is_base) return;
    const TrackState* who = nearest(unit, [&](const TrackState& c) {
        const auto asked = asked_.find(c.id);
        const bool flies = c.platform_domain == PlatformDomain::Air && c.speed_kts <= ASK_KTS && c.aging == static_cast<uint8_t>(contact_aging::Kind::Aircraft);
        if (!flies && c.platform_domain != PlatformDomain::Surface) return false;
        return plotted(c) && doctrine::current(c) && c.affiliation == ContactAffiliation::Unknown && !c.platform_identified &&
            !c.claim[0] && !c.signal[0] && c.motion_known &&
            distance(unit, c) <= (flies ? ASK_NM : ASK_SHIP_NM) && (asked == asked_.end() || now_ - asked->second.last_sec >= (!flies && distance(unit, c) <= ASK_CLOSE_NM ? ASK_CLOSE_SEC : ASK_AGAIN_SEC)); });
    if (!who) return;
    Asked& asked = asked_.try_emplace(who->id, Asked{now_, now_, unit.id}).first->second;
    asked.last_sec = now_; asked.by = unit.id;
    CommandPacket order = blank(&unit);
    order.ask_identity = 1;
    order.target_contact_handle = who->id;
    orders_.push_back(order);
}

ComputerCommander::Evidence ComputerCommander::evidence(const TrackState& c) const {
    const auto found = evidence_.find(c.id);
    return found == evidence_.end() ? Evidence{} : found->second;
}

// Whom doctrine wants looked at first; among equals it is the nearest.
int ComputerCommander::interest(const TrackState& c) const {
    const int suspicion = evidence(c).suspicion;
    return style().look_first == LookFirst::Merchants ? -suspicion : style().look_first == LookFirst::Warships ? suspicion : 0;
}

// This unit's own fresh bearing to a contact whose position is a rough guess at best.
std::optional<double> ComputerCommander::own_bearing(const TrackState& unit, const TrackState& c) const {
    if (!doctrine::current(c) || (c.solution != ContactSolution::BearingOnly &&
        (c.solution != ContactSolution::PassiveFix || c.uncertainty_major_nm <= ROUGH_NM))) return {};
    if (c.esm_bearing_count >= 2 && c.esm_observer2_id == unit.id) return c.esm_bearing2_deg;
    if (c.esm_bearing_count >= 1 && c.esm_observer1_id == unit.id) return c.bearing_deg;
    if (c.solution == ContactSolution::BearingOnly && std::hypot(c.bearing_origin_x_nm - unit.x_nm, c.bearing_origin_y_nm - unit.y_nm) < 1.0) return c.bearing_deg;
    return {};
}

bool ComputerCommander::rough(const TrackState& c) {
    return c.solution == ContactSolution::BearingOnly || (c.solution == ContactSolution::PassiveFix && c.uncertainty_major_nm > ROUGH_NM);
}

// The bearing on which this unit hears the contact it is looking for, or last heard it.
std::optional<double> ComputerCommander::line_to(const TrackState& unit, Unit& memory, const TrackState& c) const {
    if (memory.looking_at != c.id) { memory.looking_at = c.id; memory.looking_since = now_; memory.heard_at = -1.0; }
    if (!rough(c)) return {};
    if (const auto heard = own_bearing(unit, c)) { memory.heard_bearing = wrap(*heard); memory.heard_at = now_; }
    if (memory.heard_at < 0.0 || now_ - memory.heard_at > HEARD_SEC) return {};
    return memory.heard_bearing;
}

// Goes to see what a contact is. The bearing on which it is heard leads there
// even when the estimated position does not.
double ComputerCommander::course_to_look(const TrackState& unit, Unit& memory, const TrackState& c, double wanted_nm, double speed) const {
    const auto line = line_to(unit, memory, c);
    return line ? *line : course_to_range(unit, c, wanted_nm, speed);
}

// Where to go for a contact it was already looking for, now that nobody has a position for it.
std::optional<double> ComputerCommander::still_looking(const TrackState& unit, Unit& memory) const {
    if (!memory.looking_at || !may_look_ || style().look_first == LookFirst::Nobody || now_ - memory.looking_since > FOLLOW_UP_SEC) return {};
    for (const TrackState* c : contacts_)
        if (c->id == memory.looking_at && c->solution == ContactSolution::BearingOnly && !c->platform_identified && c->affiliation == ContactAffiliation::Unknown &&
            c->platform_domain != PlatformDomain::Air && !torpedo(*c) && (!unit.is_aircraft || evidence(*c).looked_sec < LOOK_SEC)) return line_to(unit, memory, *c);
    return {};
}

// A bearing alone: cut across it, which also helps to work out the range.
// Nobody knows how far away it is, so a ship on its way elsewhere leaves it alone.
bool ComputerCommander::cross_bearing(const TrackState& unit, double speed, std::optional<double> depth) {
    if (travelling_ || style().enemy == EnemyAction::Ignore) return false;
    for (const TrackState* c : contacts_)
        if (game_strategy::about(style(), c->platform_domain) &&
            ((style().look_first != LookFirst::Nobody && may_look_) || c->affiliation == ContactAffiliation::Hostile) &&
            c->solution == ContactSolution::BearingOnly && doctrine::current(*c) && !torpedo(*c) &&
            c->affiliation != ContactAffiliation::Neutral && c->affiliation != ContactAffiliation::Friendly &&
            c->platform_domain != PlatformDomain::Air &&
            std::hypot(c->bearing_origin_x_nm - unit.x_nm, c->bearing_origin_y_nm - unit.y_nm) < 1.0) {
            const double right = wrap(c->bearing_deg + 40.0), left = wrap(c->bearing_deg - 40.0);
            because(unit, doctrine::Stage::Identify, "cuts across the bearing to", c);
            go(unit, std::abs(turn(unit.heading_deg, right)) <= std::abs(turn(unit.heading_deg, left)) ? right : left, speed, depth);
            return true;
        }
    return false;
}

// GR-030: where a missile was first noticed is the best hint at who fired it. Later ones of the same attack add nothing.
void ComputerCommander::note_attack(const TrackState& unit, Unit& memory) {
    if (!unit.is_aircraft && !unit.is_submarine)
        if (const TrackState* missile = incoming_missile(unit)) {
            auto trail = std::find_if(trails_.begin(), trails_.end(), [&](const Trail& t) { return std::hypot(t.x - unit.x_nm, t.y - unit.y_nm) <= SAME_FIGHT_NM; });
            // A new attack by somebody still unknown gives a fresh direction.
            if (trail != trails_.end() && !trail->enemy && now_ - trail->alarm > ALERT_SEC) { trails_.erase(trail); trail = trails_.end(); }
            if (trail == trails_.end()) {
                Trail fresh;
                fresh.missile = missile->id; fresh.x = unit.x_nm; fresh.y = unit.y_nm;
                fresh.bearing_deg = missile->solution == ContactSolution::BearingOnly ? missile->bearing_deg : bearing(unit, *missile);
                trail = trails_.insert(trails_.end(), fresh);
            }
            trail->alarm = now_;
        }
    for (const Trail& trail : trails_) // One far away is for others to answer.
        if (std::hypot(trail.x - unit.x_nm, trail.y - unit.y_nm) <= ANSWERS_NM && std::any_of(contacts_.begin(), contacts_.end(), [&](const TrackState* c) { return c->id == trail.missile; })) memory.told_of = trail.missile;
}

// The attack this unit answers, if its orders let it look for anybody.
ComputerCommander::Trail* ComputerCommander::trail_of(const TrackState& unit, const Unit& memory) {
    if (!memory.told_of || !may_look_ || style().enemy == EnemyAction::Ignore) return nullptr;
    const auto trail = std::find_if(trails_.begin(), trails_.end(), [&](const Trail& t) { return t.missile == memory.told_of; });
    if (trail == trails_.end()) return nullptr;
    // Not outside the area where it has been sent.
    return game_strategy::bounded(task_) && !game_strategy::concerns(task_, unit.x_nm, unit.y_nm) ? nullptr : &*trail;
}

// The enemy ship that is on the plot now. Notes where it is.
const TrackState* ComputerCommander::enemy_on(Trail& trail, const TrackState& unit) {
    const TrackState* enemy = nearest(unit, [&](const TrackState& c) {
        return quarry(c) && c.platform_domain != PlatformDomain::Subsurface && doctrine::current(c); });
    if (enemy) { trail.enemy = enemy->id; trail.seen_x = enemy->x_nm; trail.seen_y = enemy->y_nm; }
    return enemy;
}

// Whoever is where the missiles came from and does not sound like a merchant.
const TrackState* ComputerCommander::suspect_on(const Trail& trail, const TrackState& unit) const {
    return nearest(unit, [&](const TrackState& c) {
        return unknown_vessel(c) && c.platform_domain != PlatformDomain::Subsurface && concerns(c) && evidence(c).civil_since < 0.0 &&
            (!unit.is_aircraft || evidence(c).looked_sec < LOOK_SEC) &&
            (trail.enemy ? std::hypot(c.x_nm - trail.seen_x, c.y_nm - trail.seen_y) <= 2.0 * TRAIL_AROUND_NM
                         : std::abs(turn(trail.bearing_deg, bearing(trail.x, trail.y, c.x_nm, c.y_nm))) <= TRAIL_DEG); });
}

// One aircraft that has heard of the attack searches back along the missile's path. Once an enemy ship is on
// the plot it keeps it there, so that the others can fire, and looks for it again when it is lost. A missile
// with waypoints leads it astray, as it would anybody.
bool ComputerCommander::find_attacker(const TrackState& unit, Unit& memory) {
    Trail* trail = trail_of(unit, memory);
    if (!trail || (trail->scout != unit.id && std::any_of(own_.begin(), own_.end(), [&](const TrackState* t) { return t->id == trail->scout; }))) return false;
    trail->scout = unit.id;
    const double height = std::max(memory.cruise_elevation, LOOK_ALTITUDE_M);
    if (const TrackState* enemy = enemy_on(*trail, unit)) {
        const double speed = std::max(memory.home_speed, 60.0);
        because(unit, doctrine::Stage::Fight, "keeps an eye on", enemy);
        go(unit, course_to_range(unit, *enemy, SCOUT_STANDOFF_NM, speed), speed, height);
        return true;
    }
    const double speed = unit.military_kts > 0.0f ? unit.military_kts : maximum_speed();
    if (const TrackState* suspect = suspect_on(*trail, unit)) {
        investigated_.push_back(suspect->id);
        because(unit, doctrine::Stage::Identify, "may have fired at us, takes a look at", suspect);
        go(unit, course_to_look(unit, memory, *suspect, 2.0, speed), speed, height);
        return true;
    }
    double x = 0.0, y = 0.0;
    if (trail->enemy) { // Around the place where it was.
        because(unit, doctrine::Stage::Identify, "searches where the enemy was last seen");
        const auto corner = [&] {
            const double radians = memory.search_bearing * 3.14159265358979323846 / 180.0;
            x = trail->seen_x + std::sin(radians) * TRAIL_AROUND_NM; y = trail->seen_y + std::cos(radians) * TRAIL_AROUND_NM;
        };
        corner();
        if (std::hypot(x - unit.x_nm, y - unit.y_nm) < 3.0) { memory.search_bearing = wrap(memory.search_bearing + 60.0); corner(); }
    } else { // Out along the line and back.
        because(unit, doctrine::Stage::Identify, "searches where the missiles came from");
        const double radians = trail->bearing_deg * 3.14159265358979323846 / 180.0, east = std::sin(radians), north = std::cos(radians);
        const double along = (unit.x_nm - trail->x) * east + (unit.y_nm - trail->y) * north;
        if (along >= TRAIL_NM) trail->back = true;
        else if (along <= 5.0) trail->back = false;
        const double next = trail->back ? along - 10.0 : std::max(along, 0.0) + 10.0;
        x = trail->x + east * next; y = trail->y + north * next;
    }
    go(unit, bearing(unit.x_nm, unit.y_nm, x, y), speed, height);
    return true;
}

// GR-075: a ship whose captain stands and fights goes after whoever fired at it. A cautious one leaves that to others.
bool ComputerCommander::pursue_attacker(const TrackState& unit, Unit& memory) {
    if (aggressiveness(unit) == game_surface_tactics::Aggressiveness::Cautious || allowed(unit) == WeaponControlStatus::Hold) return false;
    Trail* trail = trail_of(unit, memory);
    if (!trail || enemy_on(*trail, unit)) return false; // With an enemy on the plot it fights as usual.
    double x = trail->seen_x, y = trail->seen_y;
    if (!trail->enemy) {
        const double radians = trail->bearing_deg * 3.14159265358979323846 / 180.0, east = std::sin(radians), north = std::cos(radians);
        const double along = (unit.x_nm - trail->x) * east + (unit.y_nm - trail->y) * north;
        if (along >= TRAIL_NM) return false;
        x = trail->x + east * (std::max(along, 0.0) + 10.0); y = trail->y + north * (std::max(along, 0.0) + 10.0);
    } else if (std::hypot(x - unit.x_nm, y - unit.y_nm) < TRAIL_AROUND_NM) return false; // Nobody there any more.
    because(unit, doctrine::Stage::Fight, trail->enemy ? "goes where the enemy was last seen" : "goes after whoever fired at it");
    go(unit, bearing(unit.x_nm, unit.y_nm, x, y), game_surface_tactics::FIGHTING_KTS);
    return true;
}
