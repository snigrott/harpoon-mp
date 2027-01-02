// GR-127: what a side knows of mines, safe lanes, sweeping and hunting, and keeping clear of them.
// Part of class Simulation (sim_core.hpp). The rules are in game_minesweeping.hpp.
#include "../geo.hpp"
#include "../scenario_places.hpp"
#include "sim_core.hpp"

namespace gm = game_mines;
using gm::SweepPhase;

namespace {
constexpr int HUNT_DICE = 0x130100;
constexpr double CLOSE_NM = 3.0, PASSES_NM = 0.3, WAITS_NM = 1.5;
bool next_is(const Entity& e, geo::Place at) { return !e.route.empty() && e.route.front().lon == at.lon && e.route.front().lat == at.lat; }
std::string minutes(double sec) { return std::to_string(std::max(1L, std::lround(sec / 60.0))) + " min"; }
std::string times(int n) { return std::to_string(n) + (n == 1 ? " pass" : " passes"); }
}

// ---- What a side knows ----

const gm::Lane* Simulation::find_lane(uint32_t id) const {
    const auto found = std::find_if(mine_lanes.begin(), mine_lanes.end(), [&](const auto& l) { return l.id == id; });
    return found == mine_lanes.end() ? nullptr : &*found;
}

// The passages that were left when a field of the scenario was laid.
void Simulation::read_passages(const nlohmann::json& field, Side side) {
    if (!field.contains("passages")) return;
    for (const auto& j : field.at("passages")) {
        gm::Lane lane;
        lane.side = side; lane.open = lane.no_mines = true;
        lane.width_nm = gm::nm(j.value("width_yd", sweep_rules.passage_yd));
        for (const auto& point : j.at("points")) lane.points.push_back(scenario_places::read(point, "a passage through a minefield"));
        if (lane.points.size() < 2 || lane.points.size() > 8 || !(lane.width_nm > 0.0 && lane.width_nm <= 5.0) || lane.length_nm() <= 0.0) throw std::runtime_error("minefields: a passage needs 2 to 8 points and a width of up to 5 nm");
        lane.id = next_mine_mark++;
        mine_lanes.push_back(std::move(lane));
    }
}

// What a player draws on the map for all of his side.
void Simulation::mark_mines(Side side, const CommandPacket& cmd) {
    const auto refuse = [&](const char* why) { side_weapon_event(side, std::string("MINES: cannot mark that: ") + why); if (answer) { answer->refused = true; answer->text = why; } };
    if (cmd.mark_mines == 3) {
        std::erase_if(mine_areas, [&](const auto& a) { return a.id == cmd.mine_mark_id && a.side == side; });
        // The sea stays as clean as it was: only the side takes the lane for safe no longer.
        for (auto& lane : mine_lanes) if (lane.id == cmd.mine_mark_id && lane.side == side) lane.open = false;
        std::erase_if(mine_lanes, [&](const auto& l) { return l.id == cmd.mine_mark_id && l.side == side && !l.no_mines && l.total_passes() <= 0.0 && l.hunted.empty(); });
        return;
    }
    const geo::Place from{cmd.mine_from_lon, cmd.mine_from_lat}, to{cmd.mine_to_lon, cmd.mine_to_lat};
    const double width = gm::nm(cmd.mine_spacing_yd);
    if (!geo::valid(from) || !geo::valid(to) || width <= 0.0) return refuse("no place for it");
    if (geo::distance(from, to) < 0.05) return refuse("the two ends are the same");
    if (geo::distance(from, to) > mine_rules.longest_nm) return refuse("it is too long");
    if (mine_areas.size() + mine_lanes.size() >= MAX_SIDE_MINE_MARKS) return refuse("there are too many marks already");
    if (cmd.mark_mines == 1) mine_areas.push_back({next_mine_mark++, 0, side, from, to, width, true});
    else { gm::Lane lane; lane.id = next_mine_mark++; lane.side = side; lane.points = {from, to}; lane.width_nm = width; lane.open = true; mine_lanes.push_back(std::move(lane)); }
}

// The unit can tell the others at once.
bool Simulation::can_tell_side(const Entity& e) const {
    if (e.side == Side::Neutral) return false; // Merchants are no side with a net of its own.
    if (e.land_base) return true;
    return std::any_of(entities.begin(), entities.end(), [&](const Entity& other) {
        return (other.id == e.id || (e.signal_group && other.signal_group == e.signal_group && other.side == e.side)) && radio_works(other) && other.doctrine[DoctrineField::Radio] != static_cast<uint8_t>(EmconMode::Passive); });
}

// Somebody has met a mine here. Its side learns of it by radio, as of any contact.
void Simulation::note_mine(const Entity& finder, geo::Place at) {
    for (const auto& f : minefields) if (f.side == finder.side && gm::inside(f, at)) return; // Its own, and no news.
    for (const auto& a : mine_areas) if (a.side == finder.side && (!a.only_unit || a.only_unit == finder.id) && gm::inside(a.box(), at)) return;
    if (mine_areas.size() + mine_lanes.size() >= MAX_SIDE_MINE_MARKS) return;
    const double half = sweep_rules.mark_nm / 2.0;
    mine_areas.push_back({next_mine_mark++, finder.id, finder.side, geo::ahead(at, 270.0, half), geo::ahead(at, 90.0, half), sweep_rules.mark_nm, false});
}

void Simulation::report_mines() {
    for (auto& area : mine_areas) {
        if (!area.only_unit) continue;
        const Entity* finder = find_by_id(area.only_unit);
        if (!finder || !finder->alive || !can_tell_side(*finder)) continue;
        area.only_unit = 0;
        side_weapon_event(area.side, std::string("MINES: ") + finder->name + " reports mines. The place is marked on the map");
    }
    // What a ship that went down had not told is never known.
    std::erase_if(mine_areas, [&](const auto& a) { const Entity* finder = a.only_unit ? find_by_id(a.only_unit) : nullptr; return a.only_unit && (!finder || !finder->alive); });
}

// ---- Keeping clear ----

// What this unit would rather not sail into: fields of its own side, and places where somebody has met mines.
std::vector<gm::Box> Simulation::mined_places(const Entity& e) const {
    std::vector<gm::Box> all;
    if (e.sweeping.phase != SweepPhase::None && e.sweeping.phase != SweepPhase::Going) return all; // That is its work.
    for (const auto& f : minefields) if (f.side == e.side && f.id != e.laying.field && f.on && f.mines_left() > 0 && (e.is_submarine ? f.type.against_submarines : f.type.against_ships)) all.push_back(f.box());
    for (const auto& a : mine_areas) if (a.side == e.side && (!a.only_unit || a.only_unit == e.id)) all.push_back(a.box());
    return all;
}

// How much of a straight way is free of this, from 0 to 1. A safe lane that the unit is lined up for does not count as mined.
std::optional<double> Simulation::mined_at(const Entity& e, const gm::Box& box, geo::Place here, geo::Place there, double margin_nm) const {
    const auto part = gm::crossing(box, here, there, margin_nm);
    if (!part) return std::nullopt;
    for (const auto& lane : mine_lanes) {
        if (!lane.open || lane.side != e.side || !gm::on_lane(lane, here, gm::CORRIDOR_NM)) continue;
        const auto mined = gm::crossing(box, here, there);
        if (!mined) return std::nullopt;
        const double nm = geo::distance(here, there);
        for (double at = mined->enters * nm; at <= mined->leaves * nm; at += 0.03)
            if (!gm::inside(lane, geo::between(here, there, nm > 0.0 ? at / nm : 0.0))) return at / nm;
        return std::nullopt;
    }
    return part->enters;
}

// How far it is to mines that it knows of. One that is among them already has to get out somehow.
double Simulation::own_field_ahead_nm(const Entity& e, double course_deg, double reach_nm) const {
    double room = reach_nm;
    const auto here = geo::place(e), there = geo::ahead(e, course_deg, reach_nm);
    for (const auto& box : mined_places(e)) {
        if (gm::inside(box, here, mine_rules.margin_nm)) continue;
        if (const auto at = mined_at(e, box, here, there, mine_rules.margin_nm)) room = std::min(room, *at * reach_nm);
    }
    return room;
}

// The course for somebody who wants to go this way: round the first of these places on it, or through a safe lane if that is shorter.
Simulation::MineCourse Simulation::course_clear_of_mines(const Entity& e, double wanted_deg) const {
    const auto here = geo::place(e), there = e.route.empty() ? geo::ahead(e, wanted_deg, 10.0) : geo::place(e.route.front());
    const double all = geo::distance(here, there), margin = 2.0 * mine_rules.margin_nm;
    const auto boxes = mined_places(e);
    const auto in_lane = [&] { return std::any_of(mine_lanes.begin(), mine_lanes.end(), [&](const auto& l) { return l.open && l.side == e.side && gm::inside(l, here); }); };
    const auto crosses = [&](const gm::Lane& lane, const gm::Box& box) {
        for (size_t i = 1; i < lane.points.size(); ++i) if (gm::crossing(box, lane.points[i - 1], lane.points[i])) return true;
        return false;
    };
    const auto lane_into = [&](const gm::Box& box) { return std::any_of(mine_lanes.begin(), mine_lanes.end(), [&](const auto& l) { return l.open && l.side == e.side && crosses(l, box); }); };
    const gm::Box* first = nullptr;
    double nearest = all;
    for (const auto& box : boxes) {
        if (gm::inside(box, here, mine_rules.margin_nm) && !in_lane()) continue;
        if (gm::inside(box, there, margin) && !lane_into(box)) continue; // That is where it is to go.
        if (const auto at = mined_at(e, box, here, there, margin); at && *at * all < nearest) { nearest = *at * all; first = &box; }
    }
    if (!first) return {wanted_deg, false, false};
    // Land farther off is a matter for the lookout.
    const auto roomy = [&](geo::Place at) {
        if (at == here || at == there) return true;
        for (const double course : {0.0, 90.0, 180.0, 270.0}) if (sea_room_nm(at.lon, at.lat, course, PASSES_NM) < PASSES_NM) return false;
        return !coastline->is_land(at.lat, at.lon);
    };
    const auto open = [&](geo::Place a, geo::Place b) {
        if (!coastline || e.route.empty() || !e.handles_as_ship()) return true;
        return roomy(a) && roomy(b) && (geo::distance(a, b) > CLOSE_NM || !shore_between(a, b));
    };
    const auto round = gm::inside(*first, here, mine_rules.margin_nm) ? std::nullopt : gm::way_round(*first, here, there, margin, open);
    MineCourse best{round ? round->course : wanted_deg, false, true};
    double shortest = round ? round->nm : gm::NO_WAY_NM;
    for (const auto& lane : mine_lanes) {
        if (!lane.open || lane.side != e.side || !crosses(lane, *first)) continue;
        for (const bool backward : {false, true}) {
            const auto &in = backward ? lane.points.back() : lane.points.front(), &out = backward ? lane.points.front() : lane.points.back();
            if (gm::inside(*first, out) ? geo::distance(out, there) >= geo::distance(in, there) : gm::crossing(*first, out, there) && !gm::inside(*first, there)) continue; // It would come out on the wrong side.
            const auto way = gm::through(lane, backward, here, there);
            if (way.nm >= shortest) continue;
            if (!way.lined_up && std::any_of(boxes.begin(), boxes.end(), [&](const auto& box) {
                return gm::crossing(box, here, geo::ahead(here, way.course, std::max(0.0, way.nm - lane.length_nm() - gm::LINE_UP_NM - geo::distance(backward ? lane.points.front() : lane.points.back(), there)))).has_value(); })) continue;
            shortest = way.nm;
            best = {way.course, way.lined_up, true};
        }
    }
    // Land on both sides: on towards it, and there she waits until somebody has cleared a lane, out of the way of whoever does.
    if (round && shortest >= gm::NO_WAY_NM) {
        for (const auto& lane : mine_lanes)
            if (!lane.open && lane.side == e.side && crosses(lane, *first)) for (const auto& end : {lane.points.front(), lane.points.back()}) nearest = std::min(nearest, geo::distance(here, end));
        return {wanted_deg, false, nearest < WAITS_NM, nearest < WAITS_NM};
    }
    return best;
}

// ---- Sweeping and hunting ----

double Simulation::lane_share(const gm::Field& f, size_t line, geo::Place at) const {
    double share = 1.0;
    for (const auto& lane : mine_lanes)
        if (gm::inside(lane, at)) share = std::min({share, gm::swept_share(sweep_rules, lane, f.type), gm::hunted_share(lane, f, line)});
    return share;
}

double Simulation::sweep_limit_kts(const Entity& e) const {
    const auto& work = e.sweeping;
    if (work.phase == SweepPhase::Streaming || work.phase == SweepPhase::Recovering) return sweep_rules.stream_kts;
    if (work.phase == SweepPhase::Running && work.gear == gm::HUNT) return gm::gear_of(sweep_rules, gm::HUNT).most_kts;
    return work.gear_out() && e.handles_as_ship() ? gm::together(sweep_rules, work.gear).most_kts : 1.0e9;
}

double Simulation::stream_sec(const Entity& e, uint8_t gear) const {
    return gear == gm::HUNT ? 0.0 : e.flight.fitted() ? sweep_rules.helicopter_stream_sec : gm::together(sweep_rules, gear).stream_sec;
}

void Simulation::order_sweep(Entity& e, const CommandPacket& cmd) {
    auto& work = e.sweeping;
    const auto refuse = [&](const std::string& why) { tell_damage(e, "MINES", "cannot sweep: " + why); };
    if (cmd.sweep_mines == 2) {
        if (work.phase == SweepPhase::None || work.phase == SweepPhase::Recovering) return;
        return end_sweep(e, "stops sweeping");
    }
    const uint8_t gear = cmd.sweep_gear;
    if (!gm::can_tow(e.sweep_fit, e.sweeps_both, gear)) return refuse("it has no such gear");
    if (work.phase == SweepPhase::Streaming || work.phase == SweepPhase::Recovering) return refuse("the gear is half out. Wait " + minutes(work.until_sec - sim_time));
    const bool ready = work.gear_out() && work.gear == gear;
    if (work.gear_out() && !ready) return refuse("it has to recover the other gear first");
    const geo::Place from{cmd.mine_from_lon, cmd.mine_from_lat}, to{cmd.mine_to_lon, cmd.mine_to_lat};
    if (!geo::valid(from) || !geo::valid(to) || cmd.sweep_passes < 1 || cmd.sweep_passes > gm::MAX_PASSES) return;
    const double length = geo::distance(from, to);
    if (length < 0.2) return refuse("the lane is too short");
    if (length > mine_rules.longest_nm) return refuse("the lane is longer than " + std::to_string(std::lround(mine_rules.longest_nm)) + " nm");
    for (int i = 0; coastline && i <= 20; ++i) { const auto at = geo::between(from, to, i / 20.0); if (coastline->is_land(at.lat, at.lon)) return refuse("the lane runs over land"); }
    if (e.handles_as_ship() && sea_state > mine_rules.ship_sea) return refuse("the sea is too rough");
    // Somebody who sweeps where others did adds to their passes.
    const double width = gm::nm(gm::together(sweep_rules, gear).width_yd);
    gm::Lane* lane = nullptr;
    for (auto& l : mine_lanes) {
        if (l.side != e.side || l.no_mines || l.points.size() != 2) continue;
        const auto near = [&](geo::Place a, geo::Place b) { return geo::distance(a, b) <= 0.15; };
        if ((near(l.points[0], from) && near(l.points[1], to)) || (near(l.points[0], to) && near(l.points[1], from))) lane = &l;
    }
    if (!lane) {
        if (mine_areas.size() + mine_lanes.size() >= MAX_SIDE_MINE_MARKS) return refuse("there are too many marks on the map");
        gm::Lane fresh; fresh.id = next_mine_mark++; fresh.side = e.side; fresh.points = {from, to}; fresh.width_nm = width;
        mine_lanes.push_back(std::move(fresh));
        lane = &mine_lanes.back();
    }
    gm::Sweeping next;
    next.gear = gear; next.lane = lane->id; next.passes = gear == gm::HUNT ? 1 : cmd.sweep_passes;
    // From the end that is nearer.
    next.from = lane->points[0]; next.to = lane->points[1];
    if (geo::distance(e, next.to) < geo::distance(e, next.from)) std::swap(next.from, next.to);
    place_run(next);
    next.phase = ready ? SweepPhase::Turning : SweepPhase::Going;
    next.until_sec = sim_time;
    RoutePacket route;
    route.controlled_id = e.id; route.count = 1;
    route.lon[0] = next.first.lon; route.lat[0] = next.first.lat;
    if (!order_route(e.side, route, cmd.by_computer != 0)) return refuse("it cannot go there now");
    if (e.laying.type) stop_laying(e, "stops laying");
    next.first = geo::place(e.route.front()); // As the order has rounded it.
    lane->width_nm = std::min(lane->width_nm, width);
    work = std::move(next);
    if (!ready && e.ordered_speed_kts.value_or(e.speed_kts) < 1.0) e.ordered_speed_kts = e.flight.fitted() ? 80.0 : std::min(10.0, e.max_speed_kts);
    if (!ready && geo::distance(e, work.first) < 0.25) e.route.clear();
    if (ready) { e.route.clear(); begin_run(e); }
    tell_damage(e, "MINES", gear == gm::HUNT ? "goes to hunt mines in lane " + std::to_string(lane->id) : "goes to sweep lane " + std::to_string(lane->id) + ": " + gm::gear_text(gear) + ", " + times(work.passes));
}

// A run begins and ends outside the lane, so that the ship is on her course in all of it, unless there is land.
void Simulation::place_run(gm::Sweeping& work) const {
    const double course = geo::bearing(work.from, work.to);
    const auto outside = [&](geo::Place end, double way) {
        const auto at = geo::ahead(end, way, sweep_rules.run_up_nm);
        for (int i = 1; coastline && i <= 5; ++i) { const auto p = geo::between(end, at, i / 5.0); if (coastline->is_land(p.lat, p.lon)) return end; }
        return at;
    };
    work.first = outside(work.from, course + 180.0); work.last = outside(work.to, course);
}

void Simulation::begin_run(Entity& e) {
    auto& work = e.sweeping;
    work.phase = SweepPhase::Running; work.until_sec = -1.0;
    const double most = e.flight.fitted() ? sweep_rules.helicopter_kts : std::min(gm::together(sweep_rules, work.gear).most_kts, e.max_speed_kts);
    e.route.clear(); e.route_loop = false; e.following.clear();
    e.route.push_back({work.from.lon, work.from.lat, {}});
    e.route.push_back({work.last.lon, work.last.lat, {}});
    e.ordered_speed_kts = most;
}

void Simulation::end_sweep(Entity& e, const std::string& why) {
    auto& work = e.sweeping;
    e.route.clear(); e.ordered_speed_kts = 0.0; // It waits there for its next order.
    if (!e.mine_jobs.empty() && e.mine_jobs.front().sweep) mine_job_over(e, why.starts_with("has "));
    const double wait = stream_sec(e, work.gear);
    if (!work.gear_out() || wait <= 0.0) { work = {}; return tell_damage(e, "MINES", why); }
    work.phase = SweepPhase::Recovering; work.until_sec = sim_time + wait;
    tell_damage(e, "MINES", why + ", takes in the gear: " + minutes(wait) + " at " + std::to_string(std::lround(sweep_rules.stream_kts)) + " kt or less");
}

// The gear has gone once from end to end.
void Simulation::finish_pass(Entity& e) {
    auto& work = e.sweeping;
    const auto found = std::find_if(mine_lanes.begin(), mine_lanes.end(), [&](const auto& l) { return l.id == work.lane; });
    if (found == mine_lanes.end()) return end_sweep(e, "has lost its lane");
    auto& lane = *found;
    ++work.done;
    std::string news;
    if (work.gear != gm::HUNT) {
        std::vector<double> before;
        for (const auto& f : minefields) before.push_back(gm::swept_share(sweep_rules, lane, f.type));
        lane.passes[work.gear] += e.flight.fitted() ? sweep_rules.helicopter_pass : 1.0;
        bool caught = false;
        for (size_t i = 0; i < minefields.size(); ++i) {
            const auto& f = minefields[i];
            const auto part = gm::crossing(f, work.from, work.to);
            if (!part || f.mines_left() == 0) continue;
            const auto at = geo::between(work.from, work.to, (part->enters + part->leaves) / 2.0);
            const double water = water_depth_m(at.lon, at.lat);
            if (!gm::works(f.type, f.case_depth_m, water) || !gm::armed(mine_rules, f, at, water, sim_time) || !gm::sweeps(work.gear, f.type)) continue;
            if (gm::swept_share(sweep_rules, lane, f.type) >= before[i]) continue;
            caught = true;
            note_mine(e, at);
        }
        news = caught ? work.gear == gm::WIRE ? ", mines cut" : ", mines set off" : ", no mines";
    }
    if (work.done < work.passes) {
        tell_damage(e, "MINES", "pass " + std::to_string(work.done) + " of " + std::to_string(work.passes) + " through lane " + std::to_string(lane.id) + news);
        std::swap(work.from, work.to); std::swap(work.first, work.last);
        work.phase = SweepPhase::Turning;
        work.until_sec = sim_time + ((work.gear & gm::WIRE) && e.handles_as_ship() ? sweep_rules.wire_turn_sec : 0.0);
        return;
    }
    const bool others = std::any_of(entities.begin(), entities.end(), [&](const Entity& other) { return other.alive && other.id != e.id && other.side == e.side && other.sweeping.lane == lane.id && other.sweeping.phase != SweepPhase::Recovering; });
    if (!others) lane.open = true;
    end_sweep(e, (work.gear == gm::HUNT ? "has been through lane " : "has swept lane ") + std::to_string(lane.id) + news + (others ? ". Others are still at work in it" : ". It counts as safe now"));
}

// After each step of a unit that sweeps or hunts.
void Simulation::mind_sweeping(Entity& e, double dt_sec) {
    auto& work = e.sweeping;
    if (work.phase == SweepPhase::None) return;
    const bool still = work.phase == SweepPhase::Streaming || work.phase == SweepPhase::Turning || work.phase == SweepPhase::Neutralizing || work.phase == SweepPhase::Recovering;
    const auto broken_off = [&] {
        if (!e.mine_jobs.empty() && e.mine_jobs.front().sweep) mine_job_over(e, false);
        if (work.gear_out()) { work.phase = SweepPhase::Towing; tell_damage(e, "MINES", "leaves the lane. The sweep gear is still out: " + std::to_string(std::lround(sweep_limit_kts(e))) + " kt at most"); }
        else { work = {}; tell_damage(e, "MINES", "gives up its work on mines"); }
    };
    if (!e.following.empty() || e.ramming_id || e.flight.returning_to) {
        if (e.flight.returning_to) { work = {}; return tell_damage(e, "MINES", "takes in the gear and goes home"); }
        if (work.phase != SweepPhase::Towing && work.phase != SweepPhase::Recovering) return broken_off();
    }
    // Told to go somewhere else, or to move while it has to lie still.
    if (still && work.phase != SweepPhase::Recovering && ((!e.route.empty() && !next_is(e, work.last) && !next_is(e, work.first)) || (e.route.empty() && e.ordered_speed_kts.value_or(0.0) > 0.0 && work.phase != SweepPhase::Turning))) return broken_off();

    switch (work.phase) {
        case SweepPhase::None: case SweepPhase::Towing: return;
        case SweepPhase::Going:
            if (next_is(e, work.first)) return;
            if (!e.route.empty() || geo::distance(e, work.first) > 1.0) return broken_off();
            e.ordered_speed_kts = 0.0;
            if (const double wait = stream_sec(e, work.gear); wait > 0.0) {
                if (e.speed_kts > sweep_rules.stream_kts) return;
                work.phase = SweepPhase::Streaming; work.until_sec = sim_time + wait;
                return tell_damage(e, "MINES", "streams its " + gm::gear_text(work.gear) + ": " + minutes(wait));
            }
            return begin_run(e);
        case SweepPhase::Streaming:
            if (sim_time >= work.until_sec) begin_run(e);
            return;
        case SweepPhase::Turning: // It goes on to the end of its run first.
            if (!e.route.empty()) return;
            if (sim_time < work.until_sec) { e.ordered_speed_kts = 0.0; return; }
            return begin_run(e);
        case SweepPhase::Recovering:
            if (e.speed_kts > sweep_rules.stream_kts + 0.5) { work.until_sec += dt_sec; return; }
            if (sim_time < work.until_sec) return;
            work = {};
            return tell_damage(e, "MINES", "has its sweep gear aboard");
        case SweepPhase::Neutralizing: {
            if (e.struck_sec >= 0.0 && sim_time - e.struck_sec < sweep_rules.fight_sec) { work.until_sec += dt_sec; return; } // 13.8.4: not in a fight.
            if (sim_time < work.until_sec) return;
            auto& find = work.finds.front();
            if (auto* f = find_field(find.field); f && f->left[find.line] > 0) {
                --f->left[find.line];
                for (auto& lane : mine_lanes) if (lane.id == work.lane) ++lane.hunted[{find.field, find.line}];
            }
            if (--find.mines <= 0) work.finds.erase(work.finds.begin());
            tell_damage(e, "MINES", "has destroyed a mine");
            if (!work.finds.empty()) return work_on_mine(e);
            work.phase = SweepPhase::Running;
            e.ordered_speed_kts = std::min(gm::gear_of(sweep_rules, gm::HUNT).most_kts, e.max_speed_kts);
            return;
        }
        case SweepPhase::Running: {
            if (!work.finds.empty()) return work_on_mine(e);
            const auto seen = geo::seen_from(work.from, geo::bearing(work.from, work.to), geo::place(e));
            const double length = geo::distance(work.from, work.to);
            if (next_is(e, work.from)) return;
            if (seen.ahead >= length && std::abs(seen.right) < 1.0) return finish_pass(e);
            if (!next_is(e, work.last)) {
                if (e.route.empty() && seen.ahead > length - 0.5) return finish_pass(e); // Counted as there a turning circle early.
                return broken_off();
            }
            return;
        }
    }
}

// One after another, and the ship lies still meanwhile.
void Simulation::work_on_mine(Entity& e) {
    auto& work = e.sweeping;
    const double dice = game_radar_detection_roll(e.id, ++mine_throws, HUNT_DICE, sim_time);
    const double wait = sweep_rules.least_hunt_sec + dice * (sweep_rules.most_hunt_sec - sweep_rules.least_hunt_sec);
    work.phase = SweepPhase::Neutralizing; work.until_sec = sim_time + wait;
    e.ordered_speed_kts = 0.0;
    tell_damage(e, "MINES", "has found a mine and goes to work on it: " + minutes(wait));
    note_mine(e, geo::place(e));
}

// A hunter looks ahead with her sonar: she finds the mines of her lane before she is over them.
bool Simulation::hunts_here(const Entity& e, geo::Place at) const {
    if (e.sweeping.gear != gm::HUNT || e.sweeping.phase != SweepPhase::Running) return false;
    const auto* lane = find_lane(e.sweeping.lane);
    return lane && gm::inside(*lane, at);
}

void Simulation::find_by_sonar(Entity& e, const gm::Field& f, size_t line, geo::Place at) {
    const auto* lane = find_lane(e.sweeping.lane);
    const double water = water_depth_m(at.lon, at.lat);
    if (!lane || !gm::works(f.type, f.case_depth_m, water)) return;
    const auto done = lane->hunted.find({f.id, line});
    const int mines = std::min(f.left[line], gm::mines_across(f, lane->width_nm) - (done == lane->hunted.end() ? 0 : done->second));
    if (mines > 0) e.sweeping.finds.push_back({f.id, line, mines});
}
