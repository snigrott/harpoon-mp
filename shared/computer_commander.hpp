#pragma once

#include "game_torpedo_wake.hpp"
#include "game_surface_tactics.hpp"
#include "game_doctrine.hpp"
#include "game_strategy.hpp"
#include "game_firing_arcs.hpp"
#include "game_route.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// GR-030: commands one side. It is given the same picture as a player's client
// and answers with the same orders, so it cannot use anything a player in its
// place would not know. A unit's mission, or else its side's doctrine (GR-038, GR-044),
// says where to go and whom to go after. The rules of engagement (GR-029) say who may be fired on: it never allows
// itself more than its side and units are allowed.
class ComputerCommander {
public:
    static constexpr double THINK_SEC = 5.0;

    // handed_over_only: a player commands the side and has given it some units (GR-045).
    std::vector<CommandPacket> think(const SnapshotPacket& picture, bool handed_over_only = false) {
        if (!look(picture)) return {};

        for (const TrackState* c : contacts_) note(*c);
        investigated_.clear();
        guard_homeward(handed_over_only ? std::optional(true) : std::nullopt);
        for (const TrackState* unit : own_) {
            if (handed_over_only && !unit->computer_commanded) {
                give_back(*unit);
                continue;
            }
            auto [entry, is_new] = units_.try_emplace(unit->id);
            Unit& memory = entry->second;
            if (is_new) remember(*unit, memory);
            take_up(picture, *unit, memory);
            // A route from the scenario or an earlier player is kept through a fight.
            if (unit->route_count > 0) {
                memory.resume_route = game_route::from_track(*unit);
            } else if (unit->routes_finished != memory.routes_finished) memory.resume_route = RoutePacket();
            memory.routes_finished = unit->routes_finished;
            if (unit->follow_count > 0) {
                memory.resume_follow.assign(unit->follow, unit->follow + unit->follow_count);
                memory.follow_nm = unit->follow_nm;
            }
            const bool surviving = survive(*unit, memory);
            if (!armed(*unit) && !unit->is_aircraft) { // Supply ships otherwise keep to their course.
                if (!surviving && keep_company(*unit, memory)) continue;
                if (!surviving && style().supply_ships && game_strategy::bounded(task_)) hold_station(*unit, memory, cruise_speed(memory));
                else if (!surviving && back_on_route(*unit, memory)) go(*unit, unit->ordered_heading_deg, memory.home_speed);
                else if (!surviving) start_route(*unit, std::max(memory.home_speed, 12.0));
                continue;
            }
            if (!surviving) steer(*unit, memory);
            pace_fire(*unit, memory);
        }
        return std::move(orders_);
    }

    bool due(double now) const { return now >= next_think_sec_; }

    // For ships a player commands, or nobody does: only what keeps them afloat, as
    // the computer does for its own. A player who steers the ship is not overruled.
    std::vector<CommandPacket> protect(const SnapshotPacket& picture) {
        if (!look(picture)) return {};
        guard_homeward(false);
        for (const TrackState* unit : own_) {
            if (unit->computer_commanded) { units_.erase(unit->id); continue; } // It saves that one itself.
            auto [entry, is_new] = units_.try_emplace(unit->id);
            Unit& memory = entry->second;
            if (is_new) remember(*unit, memory);
            if (memory.evading && !unit->bridge_out && unit->steering != 1 && (unit->route_count > 0 || unit->follow_count > 0 || std::abs(turn(unit->ordered_heading_deg, memory.ordered_course)) > 3.0)) {
                memory.evading = false;
                if (!unit->is_aircraft) memory.hands_off_until = now_ + ALERT_SEC; // A missile gives no time to argue.
            }
            if (now_ < memory.hands_off_until) continue;
            if (!memory.evading) {
                memory.resume_course = unit->ordered_heading_deg;
                // Lying still at a waypoint for a while, it still has to get back there.
                if (unit->route_hold_min <= 0.0f || unit->ordered_speed_kts != 0.0f) memory.resume_speed = unit->ordered_speed_kts;
                memory.cruise_elevation = unit->ordered_elevation_m;
                memory.resume_route = game_route::from_track(*unit);
                memory.resume_follow.assign(unit->follow, unit->follow + unit->follow_count);
                memory.follow_nm = unit->follow_nm;
            }
            if (survive(*unit, memory)) {
                memory.evading = true;
            } else if (memory.evading) {
                memory.evading = false;
                // Back to the player's course after a torpedo, but not back towards an attacker.
                const bool on_route = !memory.withdrew && memory.resume_route.count > 0;
                if (on_route) {
                    routes_.push_back(memory.resume_route);
                }
                go(*unit, memory.withdrew || on_route ? unit->ordered_heading_deg : memory.resume_course, memory.resume_speed,
                   unit->is_submarine ? std::optional<double>(memory.cruise_elevation) : std::nullopt);
                if (!memory.withdrew && !memory.resume_follow.empty()) {
                    orders_.push_back(follow_order(*unit, memory));
                } else notices_.push_back(std::string("HELM: ") + unit->label + (memory.withdrew ? " slows down, still heading away" : on_route ? " returns to its route" : " returns to its course"));
                memory.withdrew = false;
            }
        }
        return std::move(orders_);
    }

    // What the player should be told about orders given for them.
    std::vector<RoutePacket> take_routes() { return std::exchange(routes_, {}); }
    std::vector<std::string> take_notices() { return std::exchange(notices_, {}); }

    // Releases fire that was held back, for the player who takes over.
    std::vector<CommandPacket> hand_over(const SnapshotPacket& picture) {
        orders_.clear();
        for (size_t i = 0; i < picture.track_count; ++i) {
            const auto& t = picture.tracks[i];
            const auto found = units_.find(t.id);
            if (t.solution == ContactSolution::Exact && found != units_.end() && found->second.holding) hold_fire(t, false);
        }
        units_.clear(); evidence_.clear(); next_think_sec_ = 0.0;
        return std::move(orders_);
    }

private:
    struct Unit {
        double home_x = 0.0, home_y = 0.0, home_course = 0.0, home_speed = 0.0;
        double cruise_elevation = 0.0;
        double evade_until = -1.0, evade_course = 0.0;
        double withdraw_until = -1.0, withdraw_course = -1.0;
        int last_dp = -1;
        bool dodging = false, evading = false, withdrew = false;  // Used while protecting a player's ship.
        double ordered_course = 0.0, resume_course = 0.0, resume_speed = 0.0, hands_off_until = -1.0;
        RoutePacket resume_route;
        std::vector<uint64_t> resume_follow;
        float follow_nm = 0.0f;
        double search_bearing = 0.0;
        double quiet_speed = 100.0; // Just below where the propeller was heard to cavitate.
        double fire_again_sec = -1.0; // While waiting to see what a salvo does.
        std::map<uint8_t, int> salvo_start; // Rounds left of each weapon when the salvo began.
        bool waiting = false, holding = false;
        uint8_t routes_finished = 0;
        uint64_t looking_at = 0; double looking_since = 0.0, heard_bearing = 0.0, heard_at = -1.0;
        bool arrived = false; // Has been where doctrine sends it.
        unsigned leg = 0; // Counts the points of its beat that it has reached.
        Strategy orders;  // As last seen, without the rules of engagement.
    };

    // What has been noticed about a contact that nobody has identified. This only
    // decides who is worth a closer look, never who may be fired on.
    struct Evidence {
        double civil_since = -1.0, silent_sec = 0.0, formation_sec = 0.0, looked_sec = 0.0;
        int suspicion = 0; // -1 sounds like a merchant, 1 behaves like a warship.
    };

    // Provisional game values.
    static constexpr double SILENT_SEC = 300.0;          // Merchants do not switch their radar off.
    static constexpr double SILENT_NM = 20.0;            // Near enough that a radar would have been heard.
    static constexpr double FORMATION_SEC = 240.0;       // Merchants do not keep company for long.
    static constexpr double FORMATION_NM = 15.0;
    static constexpr double LOOK_SEC = 600.0;            // An aircraft that has seen nothing by now will not.
    static constexpr double STALE_SEC = 900.0;           // Older positions are not worth chasing.
    static constexpr double TORPEDO_ALARM_NM = 8.0;
    static constexpr double EVADE_SEC = 180.0;
    static constexpr double AIRCRAFT_ALARM_NM = 15.0;    // A missile this close to an aircraft is meant for it.
    static constexpr double QUIET_WITHDRAWAL_KTS = 10.0;
    static constexpr double ALERT_SEC = 300.0;
    static constexpr double UNKNOWN_STANDOFF_NM = 17.0;  // Ships wait here while an aircraft takes a look.
    static constexpr double LEG_SEC = 600.0;             // Time on each leg while keeping a distance.
    static constexpr double SCOUT_STANDOFF_NM = 30.0;
    static constexpr double LOOK_NM = 10.0, LOOK_ALTITUDE_M = 600.0; // Above the haze (GR-021).
    static constexpr double SHIP_STANDOFF_NM = 40.0;
    static constexpr double SUBMARINE_STANDOFF_NM = 10.0;
    static constexpr double SEARCH_RADIUS_NM = 30.0;
    static constexpr double PATROL_LIMIT_NM = 60.0;
    static constexpr double SAFE_NM = 40.0;              // A damaged ship runs until the enemy is this far away.
    static constexpr double SHADOW_NM = 15.0;            // A submarine that may not attack.
    static constexpr double TORPEDO_SHOT = 0.4;          // Part of the torpedo range from which it is worth firing.
    static constexpr int SALVO = 4;
    static constexpr double ROUGH_NM = 1.5;              // A position less certain than this is not worth steering for.
    static constexpr double HEARD_SEC = 900.0;           // Keeps going on a bearing it no longer hears.
    static constexpr double FOLLOW_UP_SEC = 3600.0;      // After this long on a bearing it gives up.
    static constexpr double STATION_NM = 1.5;            // Near enough to a point of the beat to turn for the next.

    double now_ = 0.0, next_think_sec_ = 0.0;
    bool has_scout_ = false; // Somebody on the same mission who can take a look first.
    uint8_t mission_ = 0;
    Strategy task_; // Of the unit being commanded at the moment.
    const TrackState* commanded_ = nullptr; // That unit.
    std::map<uint64_t, Unit> units_;
    std::map<uint64_t, Evidence> evidence_;
    std::vector<const TrackState*> own_, contacts_;
    std::vector<const TrackState*> homeward_; // GR-049: aircraft going back to land.
    std::vector<uint64_t> investigated_;
    std::vector<CommandPacket> orders_;
    std::vector<std::string> notices_;
    std::vector<RoutePacket> routes_;

    // The player has taken this unit back. The server releases its fire.
    void give_back(const TrackState& unit) {
        units_.erase(unit.id);
        ordered_speed_.erase(unit.id);
    }

    bool look(const SnapshotPacket& picture) {
        orders_.clear();
        now_ = picture.sim_time_sec;
        if (now_ < next_think_sec_) return false;
        next_think_sec_ = now_ + THINK_SEC;
        own_.clear(); contacts_.clear(); homeward_.clear(); commanded_ = nullptr;
        for (size_t i = 0; i < picture.track_count; ++i) {
            const auto& t = picture.tracks[i];
            if (t.solution != ContactSolution::Exact) {
                if (t.platform_domain != PlatformDomain::Land) contacts_.push_back(&t); // GR-052: it has no orders about bases.
            } else if (!t.is_missile && !t.abandoned && !t.is_base) (t.returning_to ? homeward_ : own_).push_back(&t);
        }
        return true;
    }

    // They throw off a missile (GR-048) and then go on home. Nothing else concerns them.
    void guard_homeward(std::optional<bool> handed_over) {
        for (const TrackState* unit : homeward_) {
            if (handed_over && (unit->computer_commanded != 0) != *handed_over) continue;
            auto [entry, is_new] = units_.try_emplace(unit->id);
            if (is_new) remember(*unit, entry->second);
            if (unit->doctrine[DoctrineField::Evade]) evade_missile(*unit, entry->second);
        }
    }

    void take_up(const SnapshotPacket& picture, const TrackState& unit, Unit& memory) {
        task_ = picture.orders_of(unit.mission);
        commanded_ = &unit;
        mission_ = unit.mission;
        Strategy plain = task_;
        plain.rules = {}; plain.rules_set = 0;
        if (!(plain == memory.orders)) { memory.orders = plain; memory.leg = 0; memory.arrived = false; } // New orders: start afresh.
        has_scout_ = std::any_of(own_.begin(), own_.end(), [&](const TrackState* t) { return t->is_aircraft && t->mission == mission_; });
    }

    static double wrap(double course) { course = std::fmod(course, 360.0); return course < 0.0 ? course + 360.0 : course; }
    static double turn(double from, double to) { return std::remainder(to - from, 360.0); }
    static double distance(const TrackState& a, const TrackState& b) { return std::hypot(a.x_nm - b.x_nm, a.y_nm - b.y_nm); }
    static double bearing(double from_x, double from_y, double to_x, double to_y) {
        return wrap(std::atan2(to_x - from_x, to_y - from_y) * 180.0 / 3.14159265358979323846);
    }
    static double bearing(const TrackState& from, const TrackState& to) { return bearing(from.x_nm, from.y_nm, to.x_nm, to.y_nm); }
    static bool plotted(const TrackState& c) { return c.solution != ContactSolution::BearingOnly && c.solution_age_sec <= STALE_SEC; }
    static bool fast(const TrackState& c) { return c.motion_known && c.speed_kts > 60.0f; }
    static bool shootable(const WeaponState& w) { return w.ammo > 0 && w.ready && (w.weapon_type == 1 || w.weapon_type == 2 || w.weapon_type == 4); }
    static bool armed(const TrackState& unit) {
        return std::any_of(unit.weapons, unit.weapons + unit.weapon_count, shootable);
    }
    static float maximum_speed() { return 1000.0f; } // The server holds an order to what the unit can do.
    static bool torpedo(const TrackState& c) { return c.known_torpedo != 0; }
    // Near enough to where this side has been sent. A ship on its way somewhere
    // looks for nobody, but its aircraft look ahead.
    bool concerns(const TrackState& c) const {
        if (travelling_) return scouting_;
        // Without an area of its own it leaves another fight, out of its reach, to others.
        if (!game_strategy::bounded(task_)) return !commanded_ || distance(*commanded_, c) <= std::max<double>(game_doctrine::SAME_FIGHT_NM, commanded_->weapon_range_nm);
        return game_strategy::concerns(task_, c.x_nm, c.y_nm);
    }
    bool chased_too_far(const TrackState& unit) const {
        return !travelling_ && game_strategy::bounded(task_) &&
            game_strategy::outside_nm(task_, unit.x_nm, unit.y_nm) > task_.pursuit_nm + 1.0;
    }
    // For the unit being steered: still on its way to the area, or flying ahead of those who are.
    bool travelling_ = false, scouting_ = false;
    bool may_look_ = true; // Doctrine and rules together: at whoever nobody has identified yet.
    const DoctrineStyle& style() const { return task_.style; }
    double cruise_speed(const Unit& memory) const { return style().patrol_kts > 0.0f ? style().patrol_kts : std::max(memory.home_speed, 12.0); }
    // The enemies doctrine lets a unit go after.
    bool quarry(const TrackState& c) const { return style().enemy != EnemyAction::Ignore && game_strategy::about(style(), c.platform_domain) && hostile_vessel(c) && concerns(c); }
    // Something that could be a ship or submarine and still has to be told apart.
    bool unknown_vessel(const TrackState& c) const {
        return plotted(c) && !c.platform_identified && c.affiliation == ContactAffiliation::Unknown &&
            c.platform_domain != PlatformDomain::Air && !fast(c) && !torpedo(c);
    }
    bool hostile_vessel(const TrackState& c) const {
        return plotted(c) && c.affiliation == ContactAffiliation::Hostile &&
            c.platform_domain != PlatformDomain::Air && !fast(c) && !torpedo(c);
    }
    template<class Wanted>
    const TrackState* nearest(const TrackState& unit, Wanted wanted) const {
        const TrackState* best = nullptr;
        for (const TrackState* c : contacts_)
            if (wanted(*c) && (!best || distance(unit, *c) < distance(unit, *best))) best = c;
        return best;
    }

    static bool civil_radar(const std::string& name) {
        for (const char* word : {"Merchant", "Navigat", "Furuno"}) if (name.find(word) != std::string::npos) return true;
        return false;
    }

    // Two ships that keep the same course and speed, neither with a merchant's radar.
    bool in_company(const TrackState& a, const TrackState& b) const {
        if (&a == &b || !plotted(b) || fast(b) || torpedo(b) || b.platform_domain != PlatformDomain::Surface ||
            b.affiliation == ContactAffiliation::Neutral || evidence(b).civil_since >= 0.0) return false;
        return a.motion_known && b.motion_known && a.speed_kts > 5.0f && std::abs(a.speed_kts - b.speed_kts) <= 3.0f &&
            std::abs(turn(a.heading_deg, b.heading_deg)) <= 10.0 && distance(a, b) <= FORMATION_NM;
    }

    void note(const TrackState& c) {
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
    Evidence evidence(const TrackState& c) const {
        const auto found = evidence_.find(c.id);
        return found == evidence_.end() ? Evidence{} : found->second;
    }

    // Whom doctrine wants looked at first; among equals it is the nearest.
    int interest(const TrackState& c) const {
        const int suspicion = evidence(c).suspicion;
        return style().look_first == LookFirst::Merchants ? -suspicion : style().look_first == LookFirst::Warships ? suspicion : 0;
    }

    // The unidentified contact most worth a closer look.
    template<class Wanted>
    const TrackState* most_suspicious(const TrackState& unit, Wanted wanted) const {
        const TrackState* best = nullptr;
        if (style().look_first == LookFirst::Nobody || !may_look_) return nullptr;
        for (const TrackState* c : contacts_) {
            if (!unknown_vessel(*c) || !game_strategy::about(style(), c->platform_domain) || !concerns(*c) || !wanted(*c)) continue;
            const int now = interest(*c), before = best ? interest(*best) : -2;
            if (!best || now > before || (now == before && distance(unit, *c) < distance(unit, *best))) best = c;
        }
        return best;
    }

    void remember(const TrackState& unit, Unit& memory) const {
        memory.home_x = unit.x_nm; memory.home_y = unit.y_nm;
        memory.home_course = memory.search_bearing = unit.heading_deg;
        memory.home_speed = unit.speed_kts;
        memory.cruise_elevation = unit.ordered_elevation_m;
    }

    // Orders

    static CommandPacket blank(const TrackState* unit) {
        CommandPacket order{};
        order.by_computer = 1;
        if (unit) {
            order.controlled_id = static_cast<uint32_t>(unit->id);
            order.target_heading_deg = unit->ordered_heading_deg;
            order.target_speed_kts = unit->ordered_speed_kts;
        }
        return order;
    }
    void hold_fire(const TrackState& unit, bool hold) {
        CommandPacket order = blank(&unit);
        order.fire_hold = hold ? SwitchOrder::On : SwitchOrder::Off;
        orders_.push_back(order);
    }
    void go(const TrackState& unit, double course, double speed, std::optional<double> elevation = {}) {
        if (unit.bridge_out) return; // Nobody there to carry it out.
        course = wrap(course);
        units_[unit.id].ordered_course = course;
        CommandPacket order = blank(&unit);
        // A route would steer away from this course again (GR-034).
        const bool turning = unit.steering != 1 && (unit.route_count > 0 || unit.follow_count > 0 || std::abs(turn(unit.ordered_heading_deg, course)) > 3.0);
        // A unit already doing its best is not told to go faster every few seconds.
        const bool changing = std::abs(unit.ordered_speed_kts - speed) > 1.0 && !(speed > unit.ordered_speed_kts && asked_for(unit, speed));
        const bool climbing = elevation && unit.elevation_controllable && std::abs(unit.ordered_elevation_m - *elevation) > 5.0;
        if (turning) order.new_course = 1;
        if (turning) order.target_heading_deg = static_cast<float>(course >= 359.99 ? 0.0 : course);
        if (changing) order.target_speed_kts = static_cast<float>(speed);
        if (climbing) { order.set_elevation = 1; order.target_elevation_m = static_cast<float>(*elevation); }
        // GR-033: a submarine in a hurry accepts being heard.
        const HelmMode helm = unit.is_submarine && speed >= maximum_speed() ? HelmMode::Hard : HelmMode::Standard;
        const bool helm_change = helm != unit.helm && !unit.is_aircraft;
        if (helm_change) order.helm = helm;
        if (turning || changing || climbing || helm_change) orders_.push_back(order);
        if (changing) ordered_speed_[unit.id] = speed;
    }
    // What was last asked of a unit. The server holds it to what the unit can do,
    // so asking again for more achieves nothing.
    std::map<uint64_t, double> ordered_speed_;
    bool asked_for(const TrackState& unit, double speed) const {
        const auto last = ordered_speed_.find(unit.id);
        return last != ordered_speed_.end() && std::abs(last->second - speed) <= 1.0;
    }

    // Weapon control and range of the unit, whoever set them: itself, its mission or its side.
    static WeaponControlStatus allowed(const TrackState& unit, bool submarine = false) {
        return static_cast<WeaponControlStatus>(unit.doctrine[submarine ? DoctrineField::WeaponsSubsurface : DoctrineField::WeaponsSurface]);
    }
    // Part of a weapon's range from which to attack: no more than the rules allow.
    static double share(const TrackState& unit, double wanted, bool submarine = false) {
        return std::min(wanted, unit.doctrine[submarine ? DoctrineField::RangeSubsurface : DoctrineField::RangeSurface] / 100.0 * 0.95);
    }

    // Homing weapons take what they find. Is anybody else near the target, or
    // could they be by the time the weapon gets there?
    bool clear_shot(const TrackState& shooter, const TrackState& target, double weapon_speed) const {
        const double hours = weapon_speed > 0.0 ? distance(shooter, target) / weapon_speed : 0.0;
        const auto in_danger = [&](const TrackState& other) {
            const double speed = other.motion_known ? std::max<double>(other.speed_kts, 5.0) : 20.0;
            return distance(other, target) <= game_doctrine::bystander_distance_nm(target.uncertainty_major_nm, speed, hours);
        };
        for (const TrackState* unit : own_)
            if (unit != &shooter && !unit->is_aircraft && !unit->is_submarine && in_danger(*unit)) return false;
        for (const TrackState* c : contacts_)
            if (c != &target && plotted(*c) && c->affiliation != ContactAffiliation::Hostile && !fast(*c) && !torpedo(*c) &&
                (c->platform_domain == PlatformDomain::Surface || c->platform_domain == PlatformDomain::Unknown) && in_danger(*c)) return false;
        return true;
    }

    // GR-036: whether the launcher points that way as the ship is heading now.
    static bool bears(const TrackState& unit, const WeaponState& w, const TrackState& target) {
        return !(w.arc & game_firing_arcs::ALL) || std::abs(game_firing_arcs::turn_to_bear(w.arc, turn(unit.heading_deg, bearing(unit, target)))) < 1.0;
    }

    // Fire a salvo, then wait for its result before spending another. Only holds
    // back fire that the rules allow, and leaves the rules as they are. On Hold nothing is fired except in return.
    void pace_fire(const TrackState& unit, Unit& memory) {
        const auto control = allowed(unit);
        if (unit.is_aircraft || control == WeaponControlStatus::Hold) return;
        int fired = 0; double slowest = 0.0;
        const WeaponState* missile = nullptr; const WeaponState* longest = nullptr;
        for (size_t i = 0; i < unit.weapon_count; ++i) {
            const auto& w = unit.weapons[i];
            if (!(w.weapon_type == 4 || (w.weapon_type == 1 && w.weapon_id <= 1))) continue;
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

    // Movement

    void steer(const TrackState& unit, Unit& memory) {
        memory.arrived = memory.arrived || game_strategy::outside_nm(task_, unit.x_nm, unit.y_nm) <= 0.0;
        travelling_ = style().travel_first && !memory.arrived;
        scouting_ = travelling_ && unit.is_aircraft;
        may_look_ = style().look_on_hold || allowed(unit) != WeaponControlStatus::Hold;
        if (unit.is_aircraft) return fly(unit, memory);
        if (unit.is_submarine) return stalk(unit, memory);
        sail(unit, memory);
    }

    // The ship comes first: away from torpedoes, then away from whoever is
    // shooting at it or could finish it off. True while that decides the course.
    bool survive(const TrackState& unit, Unit& memory) {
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
        // A submarine gets away by not being heard.
        go(unit, clear_of_others(unit, memory.withdraw_course), unit.is_submarine ? std::min(memory.quiet_speed, QUIET_WITHDRAWAL_KTS) : maximum_speed());
        return true;
    }

    const TrackState* missile_at_aircraft(const TrackState& unit) const {
        const TrackState* missile = incoming_missile(unit);
        return missile && missile->solution != ContactSolution::BearingOnly && distance(unit, *missile) > AIRCRAFT_ALARM_NM ? nullptr : missile;
    }

    // GR-048. Across the missile's path, which is hardest for it to follow.
    bool evade_missile(const TrackState& unit, Unit& memory) {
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
        const size_t before = orders_.size();
        go(unit, memory.evade_course, maximum_speed());
        if (orders_.size() == before) orders_.push_back(blank(&unit)); // Already on that course.
        orders_.back().evading_missile = 1;
        return true;
    }

    // Running past a merchant would draw the missiles to it.
    double clear_of_others(const TrackState& unit, double course) const {
        const TrackState* other = nearest(unit, [](const TrackState& c) {
            return plotted(c) && c.affiliation != ContactAffiliation::Hostile && (c.platform_domain == PlatformDomain::Surface || c.platform_domain == PlatformDomain::Unknown); });
        if (!other || distance(unit, *other) > 10.0) return course;
        const double off = turn(course, bearing(unit, *other));
        return std::abs(off) < 60.0 ? wrap(course + off + (off >= 0.0 ? -60.0 : 60.0)) : course;
    }

    // A missile coming at this ship, or its seeker heard by it.
    const TrackState* incoming_missile(const TrackState& unit) const {
        const TrackState* best = nullptr; double best_range = std::numeric_limits<double>::infinity();
        for (const TrackState* c : contacts_) {
            if (c->affiliation != ContactAffiliation::Hostile || c->platform_domain != PlatformDomain::Air || c->solution_age_sec > 30.0f) continue;
            double range = game_doctrine::ATTACK_WARNING_NM;
            if (c->solution == ContactSolution::BearingOnly) {
                if (std::string(c->label).rfind("VAMPIRE", 0) != 0 ||
                    std::hypot(c->bearing_origin_x_nm - unit.x_nm, c->bearing_origin_y_nm - unit.y_nm) > 1.0) continue;
            } else {
                range = distance(unit, *c);
                if (!fast(*c) || c->speed_kts < 300.0f || range > game_doctrine::ATTACK_WARNING_NM ||
                    std::abs(turn(c->heading_deg, bearing(*c, unit))) > 30.0) continue;
            }
            if (range < best_range) { best = c; best_range = range; }
        }
        return best;
    }

    bool evade_torpedo(const TrackState& unit, Unit& memory) {
        const TrackState* closest = nullptr; double closest_range = std::numeric_limits<double>::infinity(), from = 0.0;
        for (const TrackState* c : contacts_) {
            if (!torpedo(*c) || c->solution_age_sec > 60.0f) continue;
            double range = 0.0, direction = 0.0;
            if (c->solution == ContactSolution::BearingOnly) {
                // Another ship's bearing says nothing about this one.
                if (std::hypot(c->bearing_origin_x_nm - unit.x_nm, c->bearing_origin_y_nm - unit.y_nm) > 1.0) continue;
                direction = c->bearing_deg; range = TORPEDO_ALARM_NM;
            } else {
                range = distance(unit, *c); direction = bearing(unit, *c);
                if (range > TORPEDO_ALARM_NM || (c->motion_known && std::abs(turn(c->heading_deg, bearing(*c, unit))) > 60.0)) continue;
            }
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
        // Submarines also leave the depth the torpedo was sent to.
        std::optional<double> depth;
        if (unit.is_submarine) depth = memory.cruise_elevation > unit.min_elevation_m * 0.5 ? unit.min_elevation_m * 0.75 : unit.min_elevation_m * 0.25;
        go(unit, memory.evade_course, maximum_speed(), depth);
        return true;
    }

    // Course that brings the unit to a distance from a contact and keeps it there.
    double course_to_range(const TrackState& unit, const TrackState& c, double wanted_nm, double speed) const {
        const double range = distance(unit, c), toward = bearing(unit, c);
        if (range < wanted_nm * 0.7) return wrap(toward + 180.0);
        // Back and forth across the line of sight. Units take different sides.
        if (range <= wanted_nm * 1.1)
            return wrap(toward + ((static_cast<uint64_t>(now_ / LEG_SEC) + unit.id) % 2 ? 90.0 : -90.0));
        if (!c.motion_known || c.speed_kts < 1.0f || speed <= 0.0) return toward;
        // Aim ahead of it.
        const double hours = std::min(range / speed, 1.0), radians = c.heading_deg * 3.14159265358979323846 / 180.0;
        return bearing(unit.x_nm, unit.y_nm, c.x_nm + std::sin(radians) * c.speed_kts * hours, c.y_nm + std::cos(radians) * c.speed_kts * hours);
    }

    // This unit's own fresh bearing to a contact whose position is a rough guess at best.
    std::optional<double> own_bearing(const TrackState& unit, const TrackState& c) const {
        if (c.solution_age_sec > 120.0f || (c.solution != ContactSolution::BearingOnly &&
            (c.solution != ContactSolution::PassiveFix || c.uncertainty_major_nm <= ROUGH_NM))) return {};
        if (c.esm_bearing_count >= 2 && c.esm_observer2_id == unit.id) return c.esm_bearing2_deg;
        if (c.esm_bearing_count >= 1 && c.esm_observer1_id == unit.id) return c.bearing_deg;
        if (c.solution == ContactSolution::BearingOnly && std::hypot(c.bearing_origin_x_nm - unit.x_nm, c.bearing_origin_y_nm - unit.y_nm) < 1.0) return c.bearing_deg;
        return {};
    }
    static bool rough(const TrackState& c) {
        return c.solution == ContactSolution::BearingOnly || (c.solution == ContactSolution::PassiveFix && c.uncertainty_major_nm > ROUGH_NM);
    }
    // The bearing on which this unit hears the contact it is looking for, or last heard it.
    std::optional<double> line_to(const TrackState& unit, Unit& memory, const TrackState& c) const {
        if (memory.looking_at != c.id) { memory.looking_at = c.id; memory.looking_since = now_; memory.heard_at = -1.0; }
        if (!rough(c)) return {};
        if (const auto heard = own_bearing(unit, c)) { memory.heard_bearing = wrap(*heard); memory.heard_at = now_; }
        if (memory.heard_at < 0.0 || now_ - memory.heard_at > HEARD_SEC) return {};
        return memory.heard_bearing;
    }
    // Goes to see what a contact is. The bearing on which it is heard leads there
    // even when the estimated position does not.
    double course_to_look(const TrackState& unit, Unit& memory, const TrackState& c, double wanted_nm, double speed) const {
        const auto line = line_to(unit, memory, c);
        return line ? *line : course_to_range(unit, c, wanted_nm, speed);
    }
    // Where to go for a contact it was already looking for, now that nobody has a position for it.
    std::optional<double> still_looking(const TrackState& unit, Unit& memory) const {
        if (!memory.looking_at || !may_look_ || style().look_first == LookFirst::Nobody || now_ - memory.looking_since > FOLLOW_UP_SEC) return {};
        for (const TrackState* c : contacts_)
            if (c->id == memory.looking_at && c->solution == ContactSolution::BearingOnly && !c->platform_identified && c->affiliation == ContactAffiliation::Unknown &&
                c->platform_domain != PlatformDomain::Air && !torpedo(*c) && (!unit.is_aircraft || evidence(*c).looked_sec < LOOK_SEC)) return line_to(unit, memory, *c);
        return {};
    }

    // GR-036: the nearest course on which something can fire at a target in range.
    double unmask(const TrackState& unit, const Unit& memory, const TrackState& target, double course) const {
        const bool submerged = target.platform_domain == PlatformDomain::Subsurface;
        if ((!submerged && (memory.waiting || memory.holding)) || allowed(unit, submerged) == WeaponControlStatus::Hold) return course;
        const double relative = turn(course, bearing(unit, target)), range = distance(unit, target);
        double best = 360.0;
        for (size_t i = 0; i < unit.weapon_count; ++i) {
            const auto& w = unit.weapons[i];
            const double part = w.weapon_type == 4 ? share(unit, TORPEDO_SHOT, submerged) : w.weapon_type == 2 ? 1.0
                : unit.doctrine[submerged ? DoctrineField::RangeSubsurface : DoctrineField::RangeSurface] / 100.0;
            if (!(w.weapon_type == 4 || w.weapon_type == 2 || (w.weapon_type == 1 && w.weapon_id <= 1)) ||
                w.ammo == 0 || range > w.reach_nm * part || !(w.arc & game_firing_arcs::ALL)) continue;
            const double needed = game_firing_arcs::turn_to_bear(w.arc, relative);
            if (std::abs(needed) < std::abs(best)) best = needed;
        }
        return best == 360.0 ? course : wrap(course + best);
    }

    // The next point of this ship's part of the area or line. Ships and submarines
    // of a mission share it out separately.
    void hold_station(const TrackState& unit, Unit& memory, double speed, std::optional<double> elevation = {}) {
        size_t index = 0, count = 0;
        for (const TrackState* other : own_) {
            if (other->is_aircraft || other->is_submarine != unit.is_submarine || other->mission != unit.mission) continue;
            if (other->id < unit.id) ++index;
            ++count;
        }
        const auto& orders = task_;
        auto at = game_strategy::station(orders, index, count, memory.leg);
        const double reach = orders.style.travel_first && memory.leg == 0 ? std::max(STATION_NM, 0.5 * orders.radius_nm) : STATION_NM;
        if (std::hypot(at.x - unit.x_nm, at.y - unit.y_nm) <= reach) at = game_strategy::station(orders, index, count, ++memory.leg);
        go(unit, bearing(unit.x_nm, unit.y_nm, at.x, at.y), speed, elevation);
    }

    // Takes up what is left of a route that a fight has interrupted.
    bool back_on_route(const TrackState& unit, const Unit& memory) {
        if (unit.route_count > 0 || memory.resume_route.count == 0) return false;
        routes_.push_back(memory.resume_route);
        return true;
    }

    // A ship lying still with a route, in port for example, has to be told to sail.
    // One that waits at a waypoint sails by itself.
    void start_route(const TrackState& unit, double speed) {
        if (unit.route_count == 0 || unit.route_hold_min > 0.0f || unit.ordered_speed_kts != 0.0f || unit.bridge_out || asked_for(unit, speed)) return;
        CommandPacket order = blank(&unit);
        order.target_speed_kts = static_cast<float>(speed);
        ordered_speed_[unit.id] = speed;
        orders_.push_back(order);
    }

    // GR-045: a unit told to follow others does so whenever doctrine has nothing
    // more pressing for it, and goes back to them afterwards.
    bool keep_company(const TrackState& unit, Unit& memory) {
        if (unit.follow_count > 0) return true;
        std::erase_if(memory.resume_follow, [&](uint64_t id) {
            const auto there = [&](const TrackState* t) { return t->id == id && t->solution != ContactSolution::BearingOnly; };
            return std::none_of(own_.begin(), own_.end(), there) && std::none_of(contacts_.begin(), contacts_.end(), there); });
        if (memory.resume_follow.empty()) return false;
        orders_.push_back(follow_order(unit, memory));
        return true;
    }
    static CommandPacket follow_order(const TrackState& unit, const Unit& memory) {
        CommandPacket order = blank(&unit);
        order.set_follow = 1; order.follow_nm = memory.follow_nm;
        for (const uint64_t id : memory.resume_follow) order.follow[order.follow_count++] = id;
        return order;
    }

    void patrol(const TrackState& unit, Unit& memory, double speed) {
        if (keep_company(unit, memory)) return;
        if (game_strategy::bounded(task_)) return hold_station(unit, memory, speed);
        if (unit.route_count > 0) return start_route(unit, speed); // It has been told where to go.
        if (back_on_route(unit, memory)) return go(unit, unit.ordered_heading_deg, speed);
        const double away = std::hypot(unit.x_nm - memory.home_x, unit.y_nm - memory.home_y);
        if (away > PATROL_LIMIT_NM) return go(unit, bearing(unit.x_nm, unit.y_nm, memory.home_x, memory.home_y), speed);
        // Keeps going back towards the start until it is well inside the area.
        const double back = bearing(unit.x_nm, unit.y_nm, memory.home_x, memory.home_y);
        if (away > PATROL_LIMIT_NM / 3.0 && std::abs(turn(unit.heading_deg, back)) < 30.0) return go(unit, back, speed);
        go(unit, away > PATROL_LIMIT_NM / 3.0 || !memory.home_speed ? unit.ordered_heading_deg : memory.home_course, speed);
    }

    static game_surface_tactics::Aggressiveness aggressiveness(const TrackState& unit) {
        return static_cast<game_surface_tactics::Aggressiveness>(unit.doctrine[DoctrineField::Aggressiveness]);
    }
    // GR-075: with guns and unguided torpedoes. False when the ship had better keep away.
    bool fight(const TrackState& unit, const TrackState& enemy) {
        namespace tactics = game_surface_tactics;
        tactics::Ship ship{unit.heading_deg, unit.gun_range_nm, false, share(unit, 1.0)};
        for (size_t i = 0; i < unit.weapon_count; ++i) ship.torpedoes_ready |= unit.weapons[i].spreads_ready > 0;
        const auto plan = tactics::plan(ship, aggressiveness(unit));
        if (plan.distance_nm <= 0.0) return false;
        const double range = distance(unit, enemy);
        // Where they meet if she keeps her course.
        double ahead = bearing(unit, enemy);
        if (enemy.motion_known && enemy.speed_kts >= 1.0f) {
            const double hours = std::min(range / tactics::FIGHTING_KTS, 0.5), radians = enemy.heading_deg * 3.14159265358979323846 / 180.0;
            ahead = bearing(unit.x_nm, unit.y_nm, enemy.x_nm + std::sin(radians) * enemy.speed_kts * hours, enemy.y_nm + std::cos(radians) * enemy.speed_kts * hours);
        }
        go(unit, tactics::course(ship, plan, bearing(unit, enemy), ahead, range), plan.torpedo_run && aggressiveness(unit) == tactics::Aggressiveness::Press && range > plan.distance_nm * 1.1 ? maximum_speed() : tactics::FIGHTING_KTS);
        return true;
    }

    void sail(const TrackState& unit, Unit& memory) {
        const double cruise = cruise_speed(memory);
        if (chased_too_far(unit)) return hold_station(unit, memory, 20.0);
        if (hunt_submarine(unit, memory)) return;
        const TrackState* enemy = nearest(unit, [&](const TrackState& c) {
            return quarry(c) && c.platform_domain != PlatformDomain::Subsurface; });
        if (enemy) {
            // Fight from missile range. Without missiles, or on Hold, keep away:
            // guns are for an enemy that has stopped.
            const bool shadow = style().enemy == EnemyAction::Shadow;
            const bool attack = !shadow && allowed(unit) != WeaponControlStatus::Hold;
            const bool stopped = enemy->motion_known && enemy->speed_kts < 3.0f;
            const double wanted = style().keep_nm > 0.0f ? style().keep_nm : shadow ? SHADOW_NM : attack && unit.weapon_range_nm > 0.0f ? std::min<double>(unit.weapon_range_nm * share(unit, 0.7), SHIP_STANDOFF_NM)
                : attack && stopped ? unit.gun_range_nm * 0.7 : SHIP_STANDOFF_NM;
            if (attack && style().keep_nm <= 0.0f && unit.weapon_range_nm <= 0.0f && fight(unit, *enemy)) return;
            const double speed = 25.0;
            if (!attack && !shadow && distance(unit, *enemy) > SHIP_STANDOFF_NM * 1.1) return patrol(unit, memory, cruise);
            return go(unit, unmask(unit, memory, *enemy, course_to_range(unit, *enemy, wanted, speed)), speed);
        }
        if (const TrackState* contact = most_suspicious(unit, [](const TrackState& c) { return c.platform_domain != PlatformDomain::Subsurface; })) {
            // Let an aircraft look first. Go closer when it could not tell.
            const bool wait = has_scout_ && evidence(*contact).looked_sec < LOOK_SEC;
            const double speed = 18.0;
            return go(unit, wait ? course_to_range(unit, *contact, UNKNOWN_STANDOFF_NM, speed) : course_to_look(unit, memory, *contact, style().inspect_nm, speed), speed);
        }
        if (const auto line = still_looking(unit, memory)) return go(unit, *line, 18.0);
        patrol(unit, memory, cruise);
    }

    // A bearing alone: cut across it, which also helps to work out the range.
    // Nobody knows how far away it is, so a ship on its way elsewhere leaves it alone.
    bool cross_bearing(const TrackState& unit, double speed, std::optional<double> depth = {}) {
        if (travelling_ || style().enemy == EnemyAction::Ignore) return false;
        for (const TrackState* c : contacts_)
            if (game_strategy::about(style(), c->platform_domain) &&
                ((style().look_first != LookFirst::Nobody && may_look_) || c->affiliation == ContactAffiliation::Hostile) &&
                c->solution == ContactSolution::BearingOnly && c->solution_age_sec <= 120.0f && !torpedo(*c) &&
                c->affiliation != ContactAffiliation::Neutral && c->affiliation != ContactAffiliation::Friendly &&
                c->platform_domain != PlatformDomain::Air &&
                std::hypot(c->bearing_origin_x_nm - unit.x_nm, c->bearing_origin_y_nm - unit.y_nm) < 1.0) {
                const double right = wrap(c->bearing_deg + 40.0), left = wrap(c->bearing_deg - 40.0);
                go(unit, std::abs(turn(unit.heading_deg, right)) <= std::abs(turn(unit.heading_deg, left)) ? right : left, speed, depth);
                return true;
            }
        return false;
    }

    // Ships leave submarines to others unless submarines are what they are there for.
    bool hunt_submarine(const TrackState& unit, const Unit& memory) {
        if (style().targets != TargetChoice::Submarines) return false;
        double reach = 0.0;
        for (size_t i = 0; i < unit.weapon_count; ++i)
            if (unit.weapons[i].weapon_type == 4 && unit.weapons[i].ammo > 0) reach = std::max<double>(reach, unit.weapons[i].reach_nm);
        if (reach <= 0.0) return false; // It keeps listening on its station.
        const TrackState* boat = nearest(unit, [&](const TrackState& c) { return c.platform_domain == PlatformDomain::Subsurface && fair_game(unit, c); });
        if (!boat) return cross_bearing(unit, 12.0); // Slow enough to go on hearing it.
        const double speed = style().enemy == EnemyAction::Attack ? 15.0 : 12.0, wanted = style().keep_nm > 0.0f ? style().keep_nm : style().enemy == EnemyAction::Attack && allowed(unit, true) != WeaponControlStatus::Hold ? reach * share(unit, 0.6, true) : SHADOW_NM;
        go(unit, unmask(unit, memory, *boat, course_to_range(unit, *boat, wanted, speed)), speed);
        return true;
    }
    // A submarine to go after: a known enemy, or anyone at all when the rules say so.
    bool fair_game(const TrackState& unit, const TrackState& c) const {
        return quarry(c) || (unit.doctrine[DoctrineField::WeaponsSubsurface] == static_cast<uint8_t>(WeaponControlStatus::Free) && style().enemy != EnemyAction::Ignore &&
            game_strategy::about(style(), c.platform_domain) && unknown_vessel(c) && concerns(c));
    }

    void stalk(const TrackState& unit, Unit& memory) {
        // Quiet comes first: never faster than the propeller stays silent.
        if (unit.cavitating && unit.helm != HelmMode::Hard) memory.quiet_speed = std::max(4.0, std::min(memory.quiet_speed, unit.speed_kts - 1.5));
        const auto quiet = [&](double speed) { return std::min(speed, memory.quiet_speed); };
        const double depth = memory.cruise_elevation;
        if (chased_too_far(unit)) return hold_station(unit, memory, quiet(12.0), depth);
        const TrackState* target = nearest(unit, [&](const TrackState& c) { return quarry(c); });
        const TrackState* unknown = target ? nullptr : most_suspicious(unit, [](const TrackState&) { return true; });
        if (unknown) {
            const double speed = quiet(distance(unit, *unknown) > 2.0 * style().inspect_nm ? 12.0 : 7.0);
            return go(unit, course_to_look(unit, memory, *unknown, style().inspect_nm, speed), speed, depth);
        }
        if (target) {
            double reach = 0.0;
            for (size_t i = 0; i < unit.weapon_count; ++i)
                if (unit.weapons[i].weapon_type != 2 && unit.weapons[i].ammo > 0) reach = std::max<double>(reach, unit.weapons[i].reach_nm);
            const bool boat = target->platform_domain == PlatformDomain::Subsurface;
            const double wanted = style().keep_nm > 0.0f ? style().keep_nm : style().enemy == EnemyAction::Shadow || allowed(unit, boat) == WeaponControlStatus::Hold ? SHADOW_NM
                : std::min(std::clamp(reach * 0.35, 3.0, SUBMARINE_STANDOFF_NM), reach * share(unit, 1.0, boat));
            const double speed = quiet(distance(unit, *target) > 2.0 * wanted ? 12.0 : 7.0);
            return go(unit, unmask(unit, memory, *target, course_to_range(unit, *target, wanted, speed)), speed, depth);
        }
        if (cross_bearing(unit, quiet(8.0), depth) || keep_company(unit, memory)) return;
        const double speed = quiet(style().submarine_kts > 0.0f ? style().submarine_kts : std::clamp(memory.home_speed, 5.0, 10.0));
        if (game_strategy::bounded(task_)) return hold_station(unit, memory, speed, depth);
        patrol(unit, memory, speed);
    }

    void fly(const TrackState& unit, Unit& memory) {
        const double speed = std::max(memory.home_speed, 60.0);
        // A torpedo attack needs a low pass over the submarine.
        if (std::any_of(unit.weapons, unit.weapons + unit.weapon_count, [](const WeaponState& w) { return w.weapon_type == 4 && w.ammo > 0; }))
            if (const TrackState* boat = nearest(unit, [&](const TrackState& c) {
                    return style().enemy == EnemyAction::Attack && allowed(unit, true) != WeaponControlStatus::Hold && c.platform_domain == PlatformDomain::Subsurface && fair_game(unit, c) && c.solution_age_sec < 120.0f; });
                boat && distance(unit, *boat) < 40.0)
                return go(unit, bearing(unit, *boat), speed, distance(unit, *boat) < 5.0 ? 60.0 : memory.cruise_elevation);
        // Look at whatever nobody has identified yet, one aircraft for each.
        if (const TrackState* contact = most_suspicious(unit, [&](const TrackState& c) {
                return c.platform_domain != PlatformDomain::Subsurface && evidence(c).looked_sec < LOOK_SEC &&
                    std::find(investigated_.begin(), investigated_.end(), c.id) == investigated_.end(); })) {
            investigated_.push_back(contact->id);
            return go(unit, course_to_look(unit, memory, *contact, 2.0, speed), speed,
                distance(unit, *contact) < LOOK_NM ? std::max(memory.cruise_elevation, LOOK_ALTITUDE_M) : memory.cruise_elevation);
        }
        if (const auto line = still_looking(unit, memory)) return go(unit, *line, speed, memory.cruise_elevation);
        if (const TrackState* enemy = nearest(unit, [&](const TrackState& c) {
                return quarry(c) && c.platform_domain != PlatformDomain::Subsurface; }))
            return go(unit, course_to_range(unit, *enemy, SCOUT_STANDOFF_NM, speed), speed, memory.cruise_elevation);
        if (keep_company(unit, memory)) return;
        // Search around the ships it works with, or over the area when it is there alone.
        double x = memory.home_x, y = memory.home_y, radius = SEARCH_RADIUS_NM;
        const auto ship = std::find_if(own_.begin(), own_.end(), [&](const TrackState* t) { return !t->is_aircraft && !t->is_submarine && t->mission == unit.mission; });
        if (ship != own_.end()) { x = (*ship)->x_nm; y = (*ship)->y_nm; }
        else if (game_strategy::bounded(task_)) {
            const auto middle = game_strategy::middle(task_);
            x = middle.x; y = middle.y; radius = std::clamp<double>(task_.radius_nm * 0.7, 3.5, SEARCH_RADIUS_NM);
        }
        const double radians = memory.search_bearing * 3.14159265358979323846 / 180.0;
        const double to_x = x + std::sin(radians) * radius, to_y = y + std::cos(radians) * radius;
        if (std::hypot(to_x - unit.x_nm, to_y - unit.y_nm) < 3.0) memory.search_bearing = wrap(memory.search_bearing + 60.0);
        go(unit, bearing(unit.x_nm, unit.y_nm, to_x, to_y), speed, memory.cruise_elevation);
    }
};
