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
    if (!radar.empty() && !civil_radar(radar)) e.suspicion = 1;
    else if (e.civil_since >= 0.0) e.suspicion = -1;
    else if (c.platform_domain == PlatformDomain::Subsurface || e.silent_sec >= SILENT_SEC || e.formation_sec >= FORMATION_SEC) e.suspicion = 1;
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
    if (c.solution_age_sec > 120.0f || (c.solution != ContactSolution::BearingOnly &&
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
            c->solution == ContactSolution::BearingOnly && c->solution_age_sec <= 120.0f && !torpedo(*c) &&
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
