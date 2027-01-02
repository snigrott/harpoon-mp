// What the computer does about mines (GR-129): it lets its units finish the work the scenario gave them, sends sweepers
// ahead of whoever has to pass a place where mines were met, and switches its controlled fields.
// Part of class ComputerCommander (commander.hpp).
#include "../game_minesweeping.hpp"
#include "../geo.hpp"
#include "commander.hpp"

namespace gm = game_mines;

namespace {
constexpr double DANGER_NM = 20.0;        // With an enemy this near, mines can wait.
constexpr double BOAT_DANGER_NM = 3.0;    // A boat under water lays hers unseen.
constexpr double GO_ON_SEC = 300.0;
constexpr double SWEEP_WITHIN_NM = 40.0;  // How far a sweeper goes for it.
constexpr double BEYOND_NM = 1.0;         // The lane begins and ends outside the marked place.
constexpr int PASSES = 4;
constexpr double ENEMY_NM = 6.0, OWN_NM = 1.5;
gm::Box box_of(const MineMark& m) { return {{m.from_lon, m.from_lat}, {m.to_lon, m.to_lat}, m.depth_nm / 2.0, 0.0}; }
}

// True: leave it to its work.
bool ComputerCommander::works_on_mines(const TrackState& unit) {
    if (!unit.laying_mines && !unit.sweep_phase && !unit.mine_jobs && !unit.sweep_fit) return false;
    const double danger_nm = unit.is_submarine && unit.elevation_m < 0.0f ? BOAT_DANGER_NM : DANGER_NM;
    const bool threatened = std::any_of(contacts_.begin(), contacts_.end(), [&](const TrackState* c) {
        return c->affiliation == ContactAffiliation::Hostile && !c->is_missile && c->solution != ContactSolution::BearingOnly && distance(unit, *c) < danger_nm; });
    if (threatened && (armed(unit) || unit.is_aircraft)) return false;
    const auto phase = static_cast<gm::SweepPhase>(unit.sweep_phase);
    if (unit.laying_mines || (unit.sweep_phase && phase != gm::SweepPhase::Towing)) {
        because(unit, doctrine::Stage::Mission, unit.laying_mines ? "lays mines" : "clears mines");
        return true;
    }
    if (unit.mine_jobs) {
        because(unit, doctrine::Stage::Mission, "has work to do on mines");
        auto& told = mines_told_.try_emplace(unit.id, -1.0e9).first->second;
        if (now_ - told >= GO_ON_SEC) { told = now_; CommandPacket order = blank(&unit); order.lay_mines = 3; orders_.push_back(order); }
        return true;
    }
    return clear_the_way(unit);
}

// The nearest sweeper without other work takes the first marked place that is in somebody's way.
bool ComputerCommander::clear_the_way(const TrackState& unit) {
    if (!unit.sweep_fit || unit.is_base) return false;
    const auto free = [](const TrackState& t) { return t.sweep_fit && !t.sweep_phase && !t.mine_jobs && !t.laying_mines; };
    if (!free(unit)) return false;
    for (const auto& mark : mine_marks_) {
        if (mark.kind != MineMarkKind::Danger) continue;
        const auto box = box_of(mark);
        const auto middle = geo::between(box.from, box.to, 0.5);
        if (geo::distance(unit, middle) > SWEEP_WITHIN_NM) continue;
        if (std::any_of(mine_marks_.begin(), mine_marks_.end(), [&](const auto& lane) { // Done already.
                return lane.kind == MineMarkKind::Lane && lane.open && gm::crossing(box, {lane.from_lon, lane.from_lat}, {lane.to_lon, lane.to_lat}); })) continue;
        auto found = clearing_.find(mark.id);
        if (found == clearing_.end()) {
            // Along the way of the first of its own that has to cross.
            std::optional<Clearing> lane;
            for (const TrackState* other : own_) {
                if (lane || other->is_aircraft || other->sweep_fit || !other->route_count) continue;
                geo::Place from = geo::place(*other);
                for (size_t i = 0; i < other->route_count && !lane; ++i) {
                    const geo::Place to{other->route_lon[i], other->route_lat[i]};
                    if (const auto part = gm::crossing(box, from, to)) {
                        const double nm = geo::distance(from, to), course = geo::bearing(from, to);
                        lane = Clearing{geo::ahead(from, course, part->enters * nm - BEYOND_NM), geo::ahead(from, course, part->leaves * nm + BEYOND_NM)};
                    }
                    from = to;
                }
            }
            if (!lane) continue; // In nobody's way.
            found = clearing_.emplace(mark.id, *lane).first;
        }
        auto& lane = found->second;
        // Somebody is at it. If that one is lost, what it was doing has to be done again.
        if (lane.by) {
            const auto at_it = std::find_if(own_.begin(), own_.end(), [&](const TrackState* t) { return t->id == lane.by; });
            if (at_it != own_.end() && (*at_it)->sweep_phase) continue;
            if (at_it == own_.end()) lane.ordered = static_cast<uint8_t>(lane.ordered & ~lane.now);
            lane.by = 0;
        }
        // Hunting leaves nothing. Otherwise first the moored mines, then the others.
        const uint8_t influence = unit.sweep_fit & gm::INFLUENCE_SWEEPS;
        uint8_t gear = 0;
        if (lane.ordered & gm::HUNT) continue;
        if (unit.sweep_fit & gm::HUNT) gear = gm::HUNT;
        else if ((unit.sweep_fit & gm::WIRE) && !(lane.ordered & gm::WIRE)) gear = gm::WIRE;
        else if (influence == gm::INFLUENCE_SWEEPS && !unit.sweeps_both) gear = !(lane.ordered & gm::MAGNETIC_SWEEP) ? gm::MAGNETIC_SWEEP : !(lane.ordered & gm::ACOUSTIC_SWEEP) ? gm::ACOUSTIC_SWEEP : 0;
        else if (influence && (lane.ordered & influence) != influence) gear = influence;
        if (!gear) continue;
        if (std::any_of(own_.begin(), own_.end(), [&](const TrackState* t) { return t->id != unit.id && free(*t) && (t->sweep_fit & gear) && geo::distance(*t, middle) < geo::distance(unit, middle); })) continue;
        CommandPacket order = blank(&unit);
        order.sweep_mines = 1; order.sweep_gear = gear; order.sweep_passes = PASSES;
        order.mine_from_lon = static_cast<float>(lane.from.lon); order.mine_from_lat = static_cast<float>(lane.from.lat);
        order.mine_to_lon = static_cast<float>(lane.to.lon); order.mine_to_lat = static_cast<float>(lane.to.lat);
        orders_.push_back(order);
        lane.ordered |= gear; lane.now = gear; lane.by = unit.id;
        because(unit, doctrine::Stage::Mission, "goes to clear mines that are in the way");
        return true;
    }
    return false;
}

// Off while one of its own is near, or a ship that may be neutral with no enemy about. On otherwise: a boat comes unseen.
void ComputerCommander::mind_controlled() {
    for (const auto& mark : mine_marks_) {
        if (mark.kind != MineMarkKind::Field || !mark.controlled) continue;
        const auto box = box_of(mark);
        const auto near = [&](const std::vector<const TrackState*>& all, double nm, auto&& counts) {
            return std::any_of(all.begin(), all.end(), [&](const TrackState* t) {
                return !t->is_aircraft && !t->is_missile && t->platform_domain != PlatformDomain::Air && t->solution != ContactSolution::BearingOnly && counts(*t) && gm::inside(box, geo::place(*t), nm); });
        };
        const auto enemy = [](const TrackState& t) { return t.affiliation == ContactAffiliation::Hostile; };
        const auto other = [&](const TrackState& t) { return !enemy(t) && t.platform_domain == PlatformDomain::Surface; };
        const bool wanted = !near(own_, OWN_NM, [](const TrackState&) { return true; }) && (near(all_contacts_, ENEMY_NM, enemy) || !near(all_contacts_, OWN_NM, other));
        if (wanted == (mark.on != 0)) continue;
        CommandPacket order = blank(nullptr);
        order.controlled_id = own_.empty() ? 0u : static_cast<uint32_t>(own_.front()->id);
        order.mark_mines = wanted ? 4 : 5; order.mine_mark_id = mark.id;
        orders_.push_back(order);
    }
}
