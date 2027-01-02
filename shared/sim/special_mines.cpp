// GR-129: mines that hold a torpedo, mines that swim to their place, fields switched from the shore, and work on mines
// that a scenario gives its units. Part of class Simulation (sim_core.hpp). The rules are in game_mines.hpp.
#include "../geo.hpp"
#include "../mine_settings.hpp"
#include "../scenario_places.hpp"
#include "sim_core.hpp"

namespace gm = game_mines;

// ---- Work given by the scenario ----

void Simulation::read_mine_jobs(Entity& e, const nlohmann::json& unit) const {
    if (!unit.contains("mine_work")) return;
    for (const auto& entry : unit.at("mine_work")) {
        gm::Job job;
        job.from = scenario_places::read(entry.at("from"), "the beginning of work on mines"); job.to = scenario_places::read(entry.at("to"), "the end of work on mines");
        job.computer_only = entry.value("computer_only", false);
        if (entry.contains("lay")) {
            job.lay = entry.at("lay").get<int>();
            if (std::none_of(e.mines.begin(), e.mines.end(), [&](const auto& s) { return s.type == job.lay; })) throw std::runtime_error(std::string(e.name) + ": mine_work: weapon_id " + std::to_string(job.lay) + " is not among its mines");
            job.spacing_yd = entry.at("spacing_yd").get<double>();
            if (!(job.spacing_yd >= 1.0 && job.spacing_yd <= 65535.0)) throw std::runtime_error(std::string(e.name) + ": mine_work: spacing_yd is out of range");
        } else {
            job.sweep = mine_settings::sweep_fit({{"gear", entry.at("sweep")}});
            const int passes = entry.value("passes", 4);
            if (!gm::can_tow(e.sweep_fit, e.sweeps_both, job.sweep) || passes < 1 || passes > gm::MAX_PASSES) throw std::runtime_error(std::string(e.name) + ": mine_work: it cannot sweep like that");
            job.passes = static_cast<uint8_t>(passes);
        }
        if (e.mine_jobs.size() == 20) throw std::runtime_error(std::string(e.name) + ": mine_work: too much of it");
        e.mine_jobs.push_back(job);
    }
}

// The next piece of work, once the last one is over.
void Simulation::mind_mine_jobs(Entity& e) {
    if (e.mine_jobs.empty() || e.mine_job_waits) return;
    if (e.mine_job_begun) { // Nothing came of it, or it goes on.
        if (e.laying.type || e.sweeping.phase != gm::SweepPhase::None) return;
        mine_job_over(e, true);
        if (e.mine_jobs.empty()) return;
    }
    if (e.laying.type || (e.sweeping.phase != gm::SweepPhase::None && e.sweeping.phase != gm::SweepPhase::Towing) || e.flight.returning_to || e.damage.bridge_out) return;
    const auto& job = e.mine_jobs.front();
    const bool computer = e.computer_commanded || unattended.contains(e.side);
    if (job.computer_only && !computer) return;
    if (const auto* type = job.lay ? mine_type(job.lay) : nullptr; type && type->mobile_nm > 0.0 && !e.route.empty() &&
        std::max(geo::distance(e, job.from), geo::distance(e, job.to)) > type->mobile_nm) return; // Her route may bring her nearer.
    if (e.after_mine_jobs.empty()) { e.after_mine_jobs = e.route; e.after_mine_kts = e.ordered_speed_kts.value_or(e.speed_kts); }
    CommandPacket order{};
    order.by_computer = computer; order.controlled_id = e.id;
    order.mine_from_lon = static_cast<float>(job.from.lon); order.mine_from_lat = static_cast<float>(job.from.lat);
    order.mine_to_lon = static_cast<float>(job.to.lon); order.mine_to_lat = static_cast<float>(job.to.lat);
    e.mine_job_begun = true;
    if (job.lay) { order.lay_mines = 1; order.mine_type = static_cast<uint32_t>(job.lay); order.mine_spacing_yd = static_cast<uint16_t>(std::lround(job.spacing_yd)); order_mines(e, order); }
    else { order.sweep_mines = 1; order.sweep_gear = job.sweep; order.sweep_passes = job.passes; order_sweep(e, order); }
}

// done: as far as it could be. Otherwise a player has other plans, and the computer comes back to it.
void Simulation::mine_job_over(Entity& e, bool done) {
    if (e.mine_jobs.empty() || !e.mine_job_begun) return;
    e.mine_job_begun = false;
    if (!done && (e.computer_commanded || unattended.contains(e.side))) { e.mine_job_waits = true; return; }
    if (!done) { e.mine_jobs.clear(); e.after_mine_jobs.clear(); return; }
    e.mine_jobs.erase(e.mine_jobs.begin());
    if (!e.mine_jobs.empty()) return;
    if (!e.after_mine_jobs.empty()) { e.route = std::move(e.after_mine_jobs); e.ordered_speed_kts = std::max(5.0, e.after_mine_kts); } // Back to what it was to do.
    e.after_mine_jobs.clear();
}

// ---- Mines that swim ----

// As many as there are tubes, and then again once those are loaded.
void Simulation::launch_mobile_mines(Entity& e) {
    auto& work = e.laying;
    const auto& type = *mine_type(work.type);
    const auto stock = std::find_if(e.mines.begin(), e.mines.end(), [&](const auto& s) { return s.type == work.type; });
    const int wanted = gm::in_line(geo::distance(work.from, work.to), work.spacing_yd);
    if (!e.submerged() && e.vertical.domain != OperatingDomain::Surface) return stop_laying(e, "stops laying");
    if (std::max(geo::distance(e, work.from), geo::distance(e, work.to)) > type.mobile_nm + 0.2) return stop_laying(e, "is too far away to send more mines");
    if (sim_time < work.next_sec) return;
    if (!work.field) {
        if (minefields.size() >= MAX_MINE_MARKS) return stop_laying(e, "cannot lay mines: there are too many fields");
        gm::Field f;
        f.side = e.side; f.type = type; f.from = f.to = work.from;
        f.spacing_yd = work.spacing_yd; f.gap_yd = mine_rules.gap_yd; f.case_depth_m = mine_rules.case_depth_m;
        f.scattered = true; f.left.assign(1, 0);
        f.first_sec = f.last_sec = sim_time + geo::distance(e, work.from) / type.mobile_kts * 3600.0;
        work.field = add_field(std::move(f));
    }
    auto& f = *find_field(work.field);
    const int now = std::min({static_cast<int>(e.torpedo_room.tubes.size()), stock->count, wanted - work.laid});
    stock->count -= now; work.laid += now; f.in_line += now; f.left[0] += now;
    f.to = geo::ahead(f.from, geo::bearing(work.from, work.to), gm::nm(f.spacing_yd) * (f.in_line - 1));
    f.last_sec = sim_time + geo::distance(geo::place(e), f.to) / type.mobile_kts * 3600.0;
    work.next_sec = sim_time + (1.0 + mine_rules.reload_turns) * gm::TURN_SEC;
    if (work.laid >= wanted) return stop_laying(e, "has sent out all of them");
    if (stock->count == 0) return stop_laying(e, "has sent out the last of them");
}

// ---- Mines that hold a torpedo ----

// It lies somewhere within its hearing. From here on the torpedo is like any other.
void Simulation::release_from_mine(const Entity& target, const gm::Field& f, geo::Place at, double dice) {
    const auto carried = mine_payloads.find(f.type.id);
    if (carried == mine_payloads.end()) return;
    auto profile = carried->second;
    profile.intended_target_id = target.id;
    const auto from = geo::ahead(at, 360.0 * dice, 0.5 * f.type.torpedo_reach_nm);
    MissileLaunchSolution launch{};
    launch.aim_lon = target.lon; launch.aim_lat = target.lat;
    Entity torpedo = payload_torpedo(profile, f.side, 0, from, geo::bearing(from, geo::place(target)), launch);
    torpedo.fired_at_id = target.id;
    log_event("MINE TORPEDO: #%u %s from field %u, %s, at #%u %s", torpedo.id, torpedo.name, f.id, f.type.name.c_str(), target.id, target.name);
    mine_torpedoes.push_back(std::move(torpedo));
}

// ---- Fields switched from the shore ----

void Simulation::switch_field(Side side, uint32_t id, bool on) {
    auto* f = find_field(id);
    if (!f || f->side != side || !f->controlled || f->on == on) return;
    f->on = on;
    side_weapon_event(side, "MINES: the field of " + f->type.name + (on ? " is switched on" : " is switched off: ships can pass"));
}

// Without the station at the other end of the cable nobody can switch it, and it is dead.
void Simulation::mind_stations() {
    for (auto& f : minefields) {
        if (!f.controlled || !f.station) continue;
        if (const Entity* from = find_by_id(f.station); from && from->alive) continue;
        f.controlled = f.on = false;
        side_weapon_event(f.side, "MINES: the station that controls the field of " + f.type.name + " is lost, and the mines are dead");
    }
}
