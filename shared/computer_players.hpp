#pragma once

#include "doctrine/commander.hpp"
#include "civil_skippers.hpp"
#include "sea_use.hpp"
#include "sim_core.hpp"
#include <algorithm>
#include <array>
#include <optional>

// GR-030: decides which sides the computer commands. It plays a side only while
// that side has no player and somebody else is there to play against or watch.
class ComputerPlayers {
public:
    // Time for a second player to join, or for a lost connection to come back.
    static constexpr double WAIT_SEC = 20.0;

    explicit ComputerPlayers(bool enabled) : enabled_(enabled) {}

    // players: joined clients per side, indexed by Side.
    void update(Simulation& sim, const std::array<int, 3>& players) {
        const bool somebody = players[0] + players[1] + players[2] > 0;
        for (const Side side : {Side::Neutral, Side::Blue, Side::Red})
            if (players[static_cast<size_t>(side)] > 0) sim.unattended.erase(side);
            else sim.unattended.insert(side); // GR-041: lookouts, whether or not the computer commands.
        // A neutral player's ships save themselves too.
        if (players[static_cast<size_t>(Side::Neutral)] > 0) protect(sim, neutral_);
        else { neutral_.guard.reset(); assist(sim, neutral_); skippers_.update(sim); } // Some may be handed to the computer.
        for (Seat& seat : seats_) {
            const bool vacant = enabled_ && somebody && players[static_cast<size_t>(seat.side)] == 0;
            if (!vacant) {
                seat.vacant_since = -1.0;
                if (seat.commander) release(sim, seat, players);
                protect(sim, seat);
                continue;
            }
            if (seat.vacant_since < 0.0) seat.vacant_since = sim.sim_time;
            if (!seat.commander) {
                if (sim.sim_time - seat.vacant_since < WAIT_SEC) { protect(sim, seat); continue; }
                seat.guard.reset(); seat.helper.reset();
                seat.commander.emplace();
                announce(sim, players, std::string("COMPUTER: now commands ") + player_side_name(seat.side));
            }
            if (!seat.commander->due(sim.sim_time)) continue; // A picture is costly to draw.
            seat.commander->set_waters(waters(sim));
            for (const auto& order : seat.commander->think(sim.build_snapshot(seat.side), false, knows(sim))) sim.queue_command(seat.side, order);
            for (const auto& route : seat.commander->take_routes()) sim.order_route(seat.side, route, true);
            seat.commander->take_notices(); // Nobody there to read them.
            write_down(sim, seat.side, *seat.commander);
        }
    }

    bool commands(Side side) const {
        for (const Seat& seat : seats_) if (seat.side == side) return seat.commander.has_value();
        return false;
    }

    // Whether a unit has had a report of a contact (GR-082).
    static ComputerCommander::Knows knows(Simulation& sim) {
        return [&sim](uint64_t unit, uint64_t contact) { return sim.unit_knows(static_cast<uint32_t>(unit), contact); };
    }

private:
    struct Seat { Side side; double vacant_since = -1.0; std::optional<ComputerCommander> commander, guard, helper; };

    // Ships save themselves whoever commands them, unless told not to (GR-029).
    static void protect(Simulation& sim, Seat& seat) {
        assist(sim, seat);
        if (!seat.guard) seat.guard.emplace();
        if (!seat.guard->due(sim.sim_time)) return;
        for (const auto& order : seat.guard->protect(sim.build_snapshot(seat.side), knows(sim))) sim.queue_command(seat.side, order);
        for (const auto& route : seat.guard->take_routes()) sim.order_route(seat.side, route, true);
        for (const auto& notice : seat.guard->take_notices()) sim.queue_side_event(seat.side, notice);
        write_down(sim, seat.side, *seat.guard);
    }

    // GR-045: single units that a player has handed over.
    static void assist(Simulation& sim, Seat& seat) {
        const bool wanted = std::any_of(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) {
            return e.alive && e.computer_commanded && e.side == seat.side; });
        if (!wanted && !seat.helper) return;
        if (!seat.helper) seat.helper.emplace();
        if (!seat.helper->due(sim.sim_time)) return;
        seat.helper->set_waters(waters(sim));
        for (const auto& order : seat.helper->think(sim.build_snapshot(seat.side), true, knows(sim))) sim.queue_command(seat.side, order);
        for (const auto& route : seat.helper->take_routes()) sim.order_route(seat.side, route, true);
        for (const auto& notice : seat.helper->take_notices()) sim.queue_side_event(seat.side, notice);
        write_down(sim, seat.side, *seat.helper);
        if (!wanted) seat.helper.reset();
    }

    // GR-081: only in the server's log, never to a player.
    static void write_down(Simulation& sim, Side side, ComputerCommander& commander) {
        for (const auto& reason : commander.take_reasons()) sim.log_event("%s [%s]", reason.c_str(), player_side_name(side));
    }

    static void announce(Simulation& sim, const std::array<int, 3>& players, const std::string& text) {
        sim.log_event("%s", text.c_str());
        for (const Side side : {Side::Neutral, Side::Blue, Side::Red})
            if (players[static_cast<size_t>(side)] > 0) sim.queue_side_event(side, text);
    }
    void release(Simulation& sim, Seat& seat, const std::array<int, 3>& players) {
        for (const auto& order : seat.commander->hand_over(sim.build_snapshot(seat.side))) sim.queue_command(seat.side, order);
        seat.commander.reset();
        if (players[static_cast<size_t>(seat.side)] > 0)
            announce(sim, players, std::string("COMPUTER: a player now commands ") + player_side_name(seat.side));
    }

    bool enabled_;
    // GR-097. Only ships whose scenario says so may hide.
    static ComputerCommander::Waters waters(const Simulation& sim) {
        return {sim.sea_use.get(), sim.coastline.get(), [&sim](uint64_t id) {
            return std::any_of(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id && e.doctrine[DoctrineField::HideAmongMerchants]; }); },
            sim.buoy_habits, sim.buoy_settings.highest_m, sim.air_war_rules};
    }

    CivilSkippers skippers_;
    // Without a player, neutral shipping keeps to its course or its lane.
    Seat neutral_{Side::Neutral, -1.0, {}, {}};
    std::array<Seat, 2> seats_{Seat{Side::Blue, -1.0, {}, {}}, Seat{Side::Red, -1.0, {}, {}}};
};
