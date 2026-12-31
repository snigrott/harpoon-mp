// Hostile bases: what the side knows of them, which part to attack, and the missiles and guns of ships (GR-125).
// Part of class ComputerCommander (commander.hpp). Aircraft are in air.cpp.
#include "../game_coastline.hpp"
#include "commander.hpp"
#include "../strike_settings.hpp"
#include <tuple>

namespace {
// Provisional game values.
constexpr double WARNED_FROM_DEG = 20.0;  // A radar that guides a missile, seen this close to the direction of a base, belongs to it.
constexpr double MISSILE_OVER_BASE_NM = 5.0;
constexpr double NOT_ACCEPTED_SEC = 1800.0; // A ship that did not carry out an order to fire is asked again after this long.
constexpr double SHELLING_KTS = 15.0;
constexpr double LOOKS_AHEAD_NM = 3.0;    // Beyond the distance she keeps from the shore.
constexpr double IN_REACH = 0.95;
}

air_war::Bases ComputerCommander::rule_for_bases(const TrackState& unit) {
    if (allowed(unit) == WeaponControlStatus::Hold) return air_war::Bases::Never;
    return static_cast<air_war::Bases>(unit.doctrine[DoctrineField::AttackBases]);
}

// Orders that send a unit after ships, submarines or aircraft, or that tie it to an area, are not about bases elsewhere.
// Aircraft of a land base go as far as they reach.
bool ComputerCommander::may_attack_base(const TrackState& unit, const Strategy& orders, const TrackState& base) const {
    return rule_for_bases(unit) != air_war::Bases::Never && orders.style.enemy == EnemyAction::Attack && orders.style.targets == TargetChoice::Any &&
        (unit.is_base || !game_strategy::bounded(orders) || game_strategy::concerns(orders, base.lon, base.lat));
}

// Once each time it thinks. Everybody can see that an aircraft flies near a base, or that one of ours is shot at there.
void ComputerCommander::note_bases(const SnapshotPacket& picture) {
    const auto& rules = waters_.air_war;
    leaving_.clear();
    has_bombers_ = has_guided_ = false;
    const auto seen_flying = std::exchange(flying_, {});
    for (const auto& a : picture.aircraft) {
        if (a.launch_ordered) leaving_.push_back(a.id);
        has_bombers_ |= a.bombs > 0; has_guided_ |= a.guided_bombs > 0;
    }
    std::vector<const TrackState*> up;
    for (const auto* list : {&own_, &homeward_}) for (const TrackState* t : *list) if (t->is_aircraft) {
        up.push_back(t);
        flying_[t->id] = geo::place(*t);
        for (size_t i = 0; i < t->weapon_count; ++i) if (t->weapons[i].weapon_type == 1 && t->weapons[i].bomb && t->weapons[i].ammo) {
            has_bombers_ = true;
            has_guided_ |= !strikes::aimed_by_pilot(static_cast<strikes::BombKind>(t->weapons[i].bomb));
        }
    }
    // What has become of the orders to fire: only what has left the ship counts.
    std::erase_if(shots_, [&](const Shot& shot) {
        if (now_ - shot.sec < 2.0 * THINK_SEC) return false;
        const auto unit = std::find_if(own_.begin(), own_.end(), [&](const TrackState* t) { return t->id == shot.unit; });
        if (unit == own_.end()) return true;
        int fired = shot.count;
        for (size_t i = 0; i < (*unit)->weapon_count; ++i)
            if ((*unit)->weapons[i].weapon_id == shot.weapon) fired = std::clamp(static_cast<int>(shot.before) - static_cast<int>((*unit)->weapons[i].ammo), 0, shot.count);
        BaseNotes& notes = base_notes_[shot.base];
        notes.at(shot.part) = std::max(0, notes.at(shot.part) - (shot.count - fired));
        if (fired == 0) { units_[shot.unit].no_missiles_until = now_ + NOT_ACCEPTED_SEC; notes.again_sec = now_; }
        return true;
    });
    for (const TrackState* base : bases_) {
        BaseNotes& notes = base_notes_[base->id];
        bool flies = false, shoots = false;
        for (const TrackState* c : all_contacts_) {
            if (!plotted(*c) || !doctrine::current(*c)) continue;
            const double away = distance(*c, *base);
            flies |= away <= rules.flying_seen_nm && hostile_aircraft(*c);
            shoots |= away <= MISSILE_OVER_BASE_NM && c->aging == static_cast<uint8_t>(contact_aging::Kind::Missile) && c->affiliation != ContactAffiliation::Friendly && c->affiliation != ContactAffiliation::Neutral;
        }
        for (const TrackState* t : up)
            shoots |= t->missile_warning && distance(*t, *base) <= rules.shoots_nm && std::abs(turn(bearing(*t, *base), t->missile_warning_deg)) <= WARNED_FROM_DEG;
        for (const auto& [id, place] : seen_flying) // Lost near it.
            shoots |= !flying_.contains(id) && geo::distance(place, *base) <= rules.shoots_nm &&
                std::none_of(picture.aircraft.begin(), picture.aircraft.end(), [&](const AircraftAboard& a) { return a.id == id; });
        // After what was sent has come down, this says that it was not enough.
        if (shoots) { notes.shot_sec = now_; if (now_ > notes.due(BasePart::Defences)) notes.at(BasePart::Defences) = 0; }
        if (flies) { notes.flew_sec = now_; if (now_ > notes.due(BasePart::Runway) + rules.look_after_sec) notes.at(BasePart::Runway) = 0; }
        if (notes.at(BasePart::Runway) && now_ > notes.due(BasePart::Runway) + rules.runway_again_sec) notes.at(BasePart::Runway) = 0; // Filled again by now.
    }
    // A raid sets out when nobody is left aboard, or when it has waited long enough.
    std::erase_if(raids_, [&](const auto& r) { return std::none_of(r.second.strikers.begin(), r.second.strikers.end(), [&](uint64_t id) { return air_tasks_.contains(id); }); });
    for (auto& [number, raid] : raids_)
        raid.under_way |= now_ >= raid.go_by_sec || std::none_of(raid.strikers.begin(), raid.strikers.end(), [&](uint64_t id) {
            return std::find(leaving_.begin(), leaving_.end(), id) != leaving_.end(); });
}

bool ComputerCommander::base_shoots(const TrackState& base) const {
    const auto notes = base_notes_.find(base.id);
    return notes != base_notes_.end() && notes->second.shot_sec >= 0.0 && now_ - notes->second.shot_sec <= waters_.air_war.shoots_sec &&
        notes->second.at(BasePart::Defences) < waters_.air_war.enough[static_cast<size_t>(BasePart::Defences)];
}

int ComputerCommander::still_wanted(const TrackState& base, BasePart part) const {
    int wanted = waters_.air_war.enough[static_cast<size_t>(part)];
    if (const auto notes = base_notes_.find(base.id); notes != base_notes_.end()) wanted -= notes->second.at(part);
    for (const auto& [id, task] : air_tasks_) if (task.raid && task.target == base.id && task.part == part) wanted -= task.weapons; // On its way.
    return wanted;
}

// Batteries come first when bombers would have to fly over them. They are too small for free-falling bombs: those wait, with care,
// if somebody else can deal with them. Whoever has missiles need not care for the batteries, except to clear the way.
std::optional<BasePart> ComputerCommander::part_to_attack(const TrackState& base, Attack with, bool careful) {
    const auto& rules = waters_.air_war;
    if (base_shoots(base)) {
        if (with >= Attack::FreeBombs && careful && has_guided_) return std::nullopt;
        if (with != Attack::FreeBombs && (with != Attack::Missiles || has_bombers_)) {
            if (still_wanted(base, BasePart::Defences) > 0) return BasePart::Defences;
            if (with != Attack::Missiles && careful) return std::nullopt; // Others are on their way to them.
        }
    }
    BaseNotes& notes = base_notes_[base.id];
    if (with != Attack::LightWeapons && notes.flew_sec >= 0.0 && now_ - notes.flew_sec <= rules.flying_seen_sec && still_wanted(base, BasePart::Runway) > 0) return BasePart::Runway;
    const auto& parts = with == Attack::FreeBombs ? rules.first_free : with == Attack::LightWeapons ? rules.first_light : rules.first;
    for (const BasePart part : parts) if (still_wanted(base, part) > 0) return part;
    // All have had enough. When everything has come down, from the beginning; but other bases come first.
    if (std::any_of(notes.arrive.begin(), notes.arrive.end(), [&](double due) { return due > 0.0 && now_ < due + rules.look_after_sec; }) ||
        std::any_of(air_tasks_.begin(), air_tasks_.end(), [&](const auto& t) { return t.second.raid && t.second.target == base.id; })) return std::nullopt;
    for (const BasePart part : parts) notes.at(part) = 0;
    ++notes.rounds;
    return still_wanted(base, parts.front()) > 0 ? std::optional(parts.front()) : std::nullopt;
}

void ComputerCommander::count_sent(uint64_t base, BasePart part, int weapons, double arrives_sec) {
    BaseNotes& notes = base_notes_[base];
    notes.at(part) += weapons;
    notes.due(part) = std::max(notes.due(part), arrives_sec);
    notes.again_sec = std::max(notes.again_sec, arrives_sec + waters_.air_war.look_after_sec);
    notes.salvo_sec = now_;
}

// One that has had less so far, then one that flies or shoots, then the nearest. Nobody fires again before the last salvo has come down.
std::pair<const TrackState*, BasePart> ComputerCommander::base_to_attack(const TrackState& from, const Strategy& orders, Attack with, const std::function<bool(const TrackState&)>& reached) {
    const TrackState* best = nullptr;
    BasePart part = BasePart::Automatic;
    std::tuple<int, bool, double> rank;
    for (const TrackState* base : bases_) {
        const BaseNotes& notes = base_notes_[base->id];
        if (!may_attack_base(from, orders, *base) || !reached(*base) || (now_ < notes.again_sec && notes.salvo_sec != now_)) continue;
        const bool active = std::max(notes.flew_sec, notes.shot_sec) >= 0.0 && now_ - std::max(notes.flew_sec, notes.shot_sec) <= waters_.air_war.flying_seen_sec;
        const std::tuple<int, bool, double> own{notes.rounds, !active, distance(from, *base)};
        if (best && !(own < rank)) continue;
        if (const auto wanted = part_to_attack(*base, with, rule_for_bases(from) != air_war::Bases::PressHome)) { best = base; part = *wanted; rank = own; }
    }
    return {best, part};
}

// Missiles for land, by an order: automatic fire leaves bases alone (GR-052).
void ComputerCommander::fire_at_bases(const TrackState& unit, Unit& memory) {
    const auto& rules = waters_.air_war;
    const auto rule = rule_for_bases(unit);
    if (bases_.empty() || rule == air_war::Bases::Never || memory.hiding || travelling_ || now_ < memory.no_missiles_until ||
        std::any_of(shots_.begin(), shots_.end(), [&](const Shot& s) { return s.unit == unit.id; })) return;
    const int kept = unit.doctrine[DoctrineField::MissileReserve];
    const WeaponState* missile = nullptr;
    double reach = 0.0;
    for (size_t i = 0; i < unit.weapon_count; ++i) {
        const auto& w = unit.weapons[i];
        const double nm = w.reach_nm * unit.doctrine[DoctrineField::RangeSurface] / 100.0;
        if (w.weapon_type != 1 || !(w.land & LAND_CAN) || (w.land & LAND_NUCLEAR) || w.bomb || !w.ready || static_cast<int>(w.ammo) <= kept || w.speed_kts <= 0.0f || nm <= reach) continue;
        missile = &w; reach = nm;
    }
    if (!missile || (rule == air_war::Bases::FromAfar && reach < rules.afar_nm)) return;
    // A launch gives a submarine away.
    if (unit.is_submarine && rule != air_war::Bases::PressHome && nearest(unit, [&](const TrackState& c) { return hostile_vessel(c) && distance(unit, c) <= rules.enemy_nm; })) return;
    const auto [base, part] = base_to_attack(unit, task_, Attack::Missiles, [&](const TrackState& b) { return distance(unit, b) <= reach && (rule != air_war::Bases::FromAfar || distance(unit, b) >= rules.afar_nm); });
    if (!base) return;
    const int count = std::min({still_wanted(*base, part), rules.missiles_from_one_ship, static_cast<int>(missile->ammo) - kept});
    CommandPacket shot = blank(&unit);
    shot.fire_missile = 1; shot.weapon_slot = missile->weapon_id; shot.target_contact_handle = base->id; shot.path.aim_part = part;
    for (int n = 0; n < count; ++n) orders_.push_back(shot);
    shots_.push_back({unit.id, base->id, missile->weapon_id, missile->ammo, count, part, now_});
    count_sent(base->id, part, count, now_ + distance(unit, *base) / missile->speed_kts * 3600.0);
    reasons_.push_back(std::string("DECISION: ") + unit.label + " " + doctrine::name(doctrine::Stage::Fight) + ": fires " + std::to_string(count) + " " + missile->name + " at " +
        strikes::PART_NAMES[static_cast<size_t>(part)] + " of " + base->label);
}

// The guns that still have more shells than are kept for ships.
double ComputerCommander::shelling_reach(const TrackState& unit) const {
    double reach = 0.0;
    for (size_t i = 0; i < unit.weapon_count; ++i) {
        const auto& w = unit.weapons[i];
        if (w.weapon_type == 2 && (w.land & LAND_CAN) && w.ready && w.ammo > waters_.air_war.shells_kept * w.max_ammo) reach = std::max<double>(reach, w.reach_nm);
    }
    return reach;
}

// Wherever she is, a ship fires at a base in reach, unless an enemy at sea is in reach of her guns or nearly so.
void ComputerCommander::shell_base(const TrackState& unit, Unit& memory) {
    const auto& rules = waters_.air_war;
    if (bases_.empty() || unit.is_submarine || memory.hiding || rule_for_bases(unit) < air_war::Bases::WithCare || (memory.shelled_sec >= 0.0 && now_ - memory.shelled_sec < rules.shell_every_sec)) return;
    const double reach = shelling_reach(unit);
    if (reach <= 0.0) return;
    const TrackState* target = nullptr;
    for (const TrackState* base : bases_)
        if (distance(unit, *base) <= reach && may_attack_base(unit, task_, *base) && (!target || distance(unit, *base) < distance(unit, *target))) target = base;
    if (!target || nearest(unit, [&](const TrackState& c) { return hostile_vessel(c) && doctrine::current(c) && distance(unit, c) <= 1.2 * reach; })) return;
    if (memory.shelled_sec < 0.0) reasons_.push_back(std::string("DECISION: ") + unit.label + " " + doctrine::name(doctrine::Stage::Fight) + ": shells " + target->label);
    memory.shelled_sec = now_;
    for (size_t i = 0; i < unit.weapon_count; ++i) {
        const auto& w = unit.weapons[i];
        if (w.weapon_type != 2 || !(w.land & LAND_CAN) || !w.ready || w.ammo <= rules.shells_kept * w.max_ammo || distance(unit, *target) > w.reach_nm || !bears(unit, w, *target)) continue;
        CommandPacket shot = blank(&unit);
        shot.fire_missile = 1; shot.weapon_slot = w.weapon_id; shot.target_contact_handle = target->id;
        orders_.push_back(shot);
    }
}

// Nothing else to do, no enemy near, and a base not far out of her way. She stays off the shore, and leaves a base that lies behind land.
bool ComputerCommander::go_and_shell(const TrackState& unit, const Unit& memory) {
    const auto& rules = waters_.air_war;
    const auto rule = rule_for_bases(unit);
    if (bases_.empty() || rule < air_war::Bases::WithCare || is_carrier(unit) || unit.follow_count || !memory.resume_follow.empty()) return false;
    const double reach = shelling_reach(unit);
    if (reach <= 0.0) return false;
    const double detour = rule == air_war::Bases::PressHome ? rules.detour_pressing_nm : rules.detour_nm;
    if (nearest(unit, [&](const TrackState& c) { return hostile_vessel(c) && doctrine::current(c) && distance(unit, c) <= rules.enemy_nm; })) return false;
    const TrackState* target = nullptr;
    for (const TrackState* base : bases_)
        if (distance(unit, *base) <= reach + detour && may_attack_base(unit, task_, *base) && (!target || distance(unit, *base) < distance(unit, *target))) target = base;
    if (!target) return false;
    const double away = distance(unit, *target), wanted = reach * rules.gun_range;
    // With an area or a route of her own she fires in passing.
    if (away <= reach * IN_REACH && (game_strategy::bounded(task_) || unit.route_count || memory.resume_route.count)) return false;
    const auto clear = [&](double course, double nm) {
        if (!waters_.coast) return true;
        const auto there = geo::ahead(unit, course, nm);
        return !waters_.coast->shore_between(unit.lat, unit.lon, there.lat, there.lon);
    };
    const double toward = bearing(unit, *target);
    if (away > wanted && !clear(toward, away - wanted + rules.off_shore_nm)) return false;
    const double course = course_to_range(unit, *target, wanted, SHELLING_KTS);
    for (const double off : {0.0, 30.0, -30.0, 60.0, -60.0, 90.0, -90.0, 135.0, -135.0, 180.0})
        if (clear(course + off, rules.off_shore_nm + LOOKS_AHEAD_NM)) {
            because(unit, doctrine::Stage::Fight, "goes to shell", target);
            go(unit, course + off, SHELLING_KTS);
            return true;
        }
    return false;
}
