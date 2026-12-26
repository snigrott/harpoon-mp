#pragma once

#include "computer_commander.hpp"
#include "sim_core.hpp"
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
        else neutral_.guard.reset();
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
                seat.guard.reset();
                seat.commander.emplace(torpedo_designator(sim));
                announce(sim, players, std::string("COMPUTER: now commands ") + player_side_name(seat.side));
            }
            if (!seat.commander->due(sim.sim_time)) continue; // A picture is costly to draw.
            for (const auto& order : seat.commander->think(sim.build_snapshot(seat.side))) sim.queue_command(seat.side, order);
            for (const auto& route : seat.commander->take_routes()) sim.order_route(seat.side, route);
            seat.commander->take_notices(); // Nobody there to read them.
        }
    }

    bool commands(Side side) const {
        for (const Seat& seat : seats_) if (seat.side == side) return seat.commander.has_value();
        return false;
    }

private:
    struct Seat { Side side; double vacant_since = -1.0; std::optional<ComputerCommander> commander, guard; };

    static std::string torpedo_designator(const Simulation& sim) {
        const std::string number = sim.contact_designators.format("torpedo", 1);
        return number.substr(0, number.rfind('-'));
    }
    // Ships save themselves whoever commands them, unless told not to (GR-029).
    static void protect(Simulation& sim, Seat& seat) {
        if (!seat.guard) seat.guard.emplace(torpedo_designator(sim));
        if (!seat.guard->due(sim.sim_time)) return;
        for (const auto& order : seat.guard->protect(sim.build_snapshot(seat.side))) sim.queue_command(seat.side, order);
        for (const auto& route : seat.guard->take_routes()) sim.order_route(seat.side, route);
        for (const auto& notice : seat.guard->take_notices()) sim.queue_side_event(seat.side, notice);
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
    // Without a player, neutral shipping simply keeps to its course.
    Seat neutral_{Side::Neutral, -1.0, {}, {}};
    std::array<Seat, 2> seats_{Seat{Side::Blue, -1.0, {}, {}}, Seat{Side::Red, -1.0, {}, {}}};
};
