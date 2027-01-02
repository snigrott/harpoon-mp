// What the commander of a side does each time it thinks, and how it gives an order.
// Part of class ComputerCommander (commander.hpp).
#include "commander.hpp"

// handed_over_only: a player commands the side and has given it some units (GR-045).
std::vector<CommandPacket> ComputerCommander::think(const SnapshotPacket& picture, bool handed_over_only, Knows knows) {
    knows_ = std::move(knows);
    if (!look(picture)) return {};

    for (const TrackState* c : contacts_) note(*c);
    investigated_.clear(); after_before_ = std::exchange(after_, {});
    investigate(picture, handed_over_only);
    guard_homeward(handed_over_only ? std::optional(true) : std::nullopt);
    for (const TrackState* unit : own_) {
        if (handed_over_only && !unit->computer_commanded) {
            give_back(*unit);
            continue;
        }
        auto [entry, is_new] = units_.try_emplace(unit->id);
        Unit& memory = entry->second;
        if (is_new) remember(*unit, memory);
        listen_to(*unit);
        stream_wire(*unit);
        take_up(picture, *unit, memory);
        note_attack(*unit, memory);
        ask_who(*unit);
        // A route from the scenario or an earlier player is kept through a fight.
        if (unit->laying_mines || unit->sweep_phase) {} // GR-129: that is no route of its own.
        else if (unit->route_count > 0) {
            memory.resume_route = game_route::from_track(*unit);
        } else if (unit->routes_finished != memory.routes_finished) memory.resume_route = RoutePacket();
        memory.routes_finished = unit->routes_finished;
        if (unit->follow_count > 0) {
            memory.resume_follow.assign(unit->follow, unit->follow + unit->follow_count);
            memory.follow_nm = unit->follow_nm;
            memory.station = unit->station; memory.station_deg = unit->station_deg;
        }
        const bool surviving = saves_itself(*unit, memory);
        if (surviving) { watch_for_fight(*unit, memory); if (memory.fought) leave_lane(*unit, memory, true); } // GR-097.
        else if (seek_cover(*unit, memory)) continue;
        if (!surviving && works_on_mines(*unit)) { if (armed(*unit)) pace_fire(*unit, memory); continue; } // GR-129.
        if (!armed(*unit) && !unit->is_aircraft) { // Supply ships otherwise keep to their course.
            if (!surviving && keep_company(*unit, memory)) continue;
            if (!surviving && walk_lane(*unit, memory, cruise_speed(memory))) continue;
            if (!surviving && style().supply_ships && game_strategy::bounded(task_)) hold_station(*unit, memory, cruise_speed(memory));
            else if (!surviving && back_on_route(*unit, memory)) go(*unit, unit->ordered_heading_deg, memory.home_speed);
            else if (!surviving) start_route(*unit, std::max(memory.home_speed, 12.0));
            continue;
        }
        if (surviving) if (const auto task = air_tasks_.find(unit->id); task != air_tasks_.end()) task->second.run_sec = -1.0; // The new course has ended its bombing run.
        if (!surviving && unit->is_aircraft && (unit->refuel_from || take_fuel_near(*unit))) continue; // GR-126: nothing else until its tanks are full.
        if (!surviving && !(unit->is_aircraft && (fly_task(*unit) || fly_patrol(*unit, memory)))) steer(*unit, memory);
        pace_fire(*unit, memory);
        if (!surviving && !unit->is_aircraft) { fire_at_bases(*unit, memory); shell_base(*unit, memory); }
    }
    if (!handed_over_only) mind_controlled(); // GR-129.
    if (!handed_over_only) launch_aircraft(picture); // A player launches their own.
    return std::move(orders_);
}

// For ships a player commands, or nobody does: only what keeps them afloat, as
// the computer does for its own. A player who steers the ship is not overruled.
std::vector<CommandPacket> ComputerCommander::protect(const SnapshotPacket& picture, Knows knows) {
    knows_ = std::move(knows);
    if (!look(picture)) return {};
    guard_homeward(false);
    for (const TrackState* unit : own_) {
        if (unit->computer_commanded) { units_.erase(unit->id); continue; } // It saves that one itself.
        listen_to(*unit);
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
            memory.station = unit->station; memory.station_deg = unit->station_deg;
        }
        if (saves_itself(*unit, memory)) {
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

// Releases fire that was held back, for the player who takes over.
std::vector<CommandPacket> ComputerCommander::hand_over(const SnapshotPacket& picture) {
    orders_.clear();
    for (size_t i = 0; i < picture.track_count; ++i) {
        const auto& t = picture.tracks[i];
        const auto found = units_.find(t.id);
        if (t.solution == ContactSolution::Exact && found != units_.end() && found->second.holding) hold_fire(t, false);
        if (t.solution == ContactSolution::Exact && found != units_.end() && found->second.hiding) silence(t, found->second, false);
    }
    clearing_.clear(); mines_told_.clear();
    units_.clear(); evidence_.clear(); air_tasks_.clear(); raids_.clear(); no_patrol_until_.clear(); threatened_sec_.clear(); shots_.clear(); base_notes_.clear(); flying_.clear(); inquiries_.clear(); looked_into_.clear(); asked_.clear(); next_think_sec_ = 0.0;
    return std::move(orders_);
}

// The player has taken this unit back. The server releases its fire.
void ComputerCommander::give_back(const TrackState& unit) {
    units_.erase(unit.id);
    ordered_speed_.erase(unit.id);
}

bool ComputerCommander::look(const SnapshotPacket& picture) {
    orders_.clear();
    now_ = picture.sim_time_sec;
    if (now_ < next_think_sec_) return false;
    next_think_sec_ = now_ + THINK_SEC;
    buoys_ = picture.buoys; mine_marks_ = picture.mines;
    sunk_.clear();
    for (const auto& marker : picture.sunk) if (marker.affiliation != ContactAffiliation::Friendly) sunk_.push_back(marker.id);
    std::erase_if(trails_, [&](const Trail& t) { return t.enemy && std::find(sunk_.begin(), sunk_.end(), t.enemy) != sunk_.end(); });
    own_.clear(); contacts_.clear(); all_contacts_.clear(); homeward_.clear(); own_missiles_.clear(); bases_.clear(); hosts_.clear(); commanded_ = nullptr;
    for (size_t i = 0; i < picture.track_count; ++i) {
        const auto& t = picture.tracks[i];
        if (t.solution != ContactSolution::Exact) {
            if (t.platform_domain != PlatformDomain::Land) contacts_.push_back(&t);
            else if (plotted(t) && t.affiliation == ContactAffiliation::Hostile) bases_.push_back(&t); // GR-125.
        } else if (t.is_missile) own_missiles_.push_back(&t);
        else if (!t.abandoned) {
            if (t.air_capacity || t.air_aboard) hosts_.push_back(&t);
            if (!t.is_base) (t.returning_to ? homeward_ : own_).push_back(&t);
        }
    }
    all_contacts_ = contacts_;
    note_bases(picture);
    mind_raids();
    return true;
}

// A boat that is slow enough listens.
void ComputerCommander::stream_wire(const TrackState& unit) {
    if (!unit.wire_max_kts || unit.wire_streamed || unit.elevation_m >= 0.0f || -unit.elevation_m > unit.wire_max_m ||
        unit.speed_kts > unit.wire_max_kts || unit.ordered_speed_kts > unit.wire_max_kts) return;
    CommandPacket order = blank(&unit);
    order.wire_order = MastOrder::Raise;
    orders_.push_back(order);
}

// GR-082: a unit decides by what it has seen or been told. The rest of the picture is not its own.
void ComputerCommander::listen_to(const TrackState& unit) {
    contacts_.clear();
    for (const TrackState* c : all_contacts_) if (!knows_ || knows_(unit.id, c->id)) contacts_.push_back(c);
}

// They throw off a missile (GR-048) and then go on home. Nothing else concerns them.
void ComputerCommander::guard_homeward(std::optional<bool> handed_over) {
    for (const TrackState* unit : homeward_) {
        if (handed_over && (unit->computer_commanded != 0) != *handed_over) continue;
        auto [entry, is_new] = units_.try_emplace(unit->id);
        if (is_new) remember(*unit, entry->second);
        listen_to(*unit);
        if (unit->doctrine[DoctrineField::Evade]) evade_missile(*unit, entry->second);
    }
}

void ComputerCommander::take_up(const SnapshotPacket& picture, const TrackState& unit, Unit& memory) {
    task_ = picture.orders_of(unit.mission);
    commanded_ = &unit;
    mission_ = unit.mission;
    Strategy plain = task_;
    plain.rules = {}; plain.rules_set = 0;
    if (!(plain == memory.orders)) { memory.told_of = 0; memory.orders = plain; memory.leg = 0; memory.arrived = false; memory.beat_known = memory.lane_planned = false; } // New orders: start afresh.
    has_scout_ = std::any_of(own_.begin(), own_.end(), [&](const TrackState* t) { return t->is_aircraft && t->mission == mission_; });
}

void ComputerCommander::because(const TrackState& unit, doctrine::Stage stage, const char* why, const TrackState* about) {
    Unit& memory = units_[unit.id];
    std::string& last = stage == doctrine::Stage::Rules ? memory.fire_reason : memory.course_reason;
    const std::string reason = std::string(why) + (about ? std::string(" ") + about->label : "");
    if (reason == last) return;
    last = reason;
    reasons_.push_back(std::string("DECISION: ") + unit.label + " " + doctrine::name(stage) + ": " + reason);
}

void ComputerCommander::remember(const TrackState& unit, Unit& memory) const {
    memory.home_x = unit.lon; memory.home_y = unit.lat;
    memory.home_course = memory.search_bearing = unit.heading_deg;
    memory.home_speed = unit.speed_kts;
    memory.cruise_elevation = unit.ordered_elevation_m;
}

CommandPacket ComputerCommander::blank(const TrackState* unit) {
    CommandPacket order{};
    order.by_computer = 1;
    if (unit) {
        order.controlled_id = static_cast<uint32_t>(unit->id);
        order.target_heading_deg = unit->ordered_heading_deg;
        order.target_speed_kts = unit->ordered_speed_kts;
    }
    return order;
}

void ComputerCommander::hold_fire(const TrackState& unit, bool hold) {
    CommandPacket order = blank(&unit);
    order.fire_hold = hold ? SwitchOrder::On : SwitchOrder::Off;
    orders_.push_back(order);
}

void ComputerCommander::go(const TrackState& unit, double course, double speed, std::optional<double> elevation) {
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

bool ComputerCommander::asked_for(const TrackState& unit, double speed) const {
    const auto last = ordered_speed_.find(unit.id);
    return last != ordered_speed_.end() && std::abs(last->second - speed) <= 1.0;
}
