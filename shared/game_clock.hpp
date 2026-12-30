#pragma once

#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string>

// GR-034: how fast game time passes. Harpoon V uses 30-minute turns while nothing
// happens and 3-minute turns once there is contact (2.3); here the players speed
// up the clock and it falls back to real time when something needs a decision.
class GameClock {
public:
    static constexpr std::array<int, 4> RATES{1, 5, 15, 30}; // What the client offers.
    static constexpr double WORK_SEC = 0.15; // Real time the server may spend on steps before it answers its players again.
    static constexpr double STEP_SEC = 0.25; // The simulation never takes larger steps.

    enum class Kind { Live, Fixed, Turns }; // Fixed: nobody can change it. Turns: GR-065.
    explicit GameClock(Kind kind = Kind::Live, int usual = 1) : kind_(kind), usual_(usual) { for (auto& s : seats_) s.wanted = usual; }

    // Any whole number up to the fastest: saved games and older clients have others than RATES.
    static bool valid(int rate) { return rate >= 1 && rate <= RATES.back(); }
    // The next speed offered, or the same at either end.
    static int next(int rate, int direction) {
        if (direction > 0) { for (const int each : RATES) if (each > rate) return each; return RATES.back(); }
        for (auto each = RATES.rbegin(); each != RATES.rend(); ++each) if (*each < rate) return *each;
        return RATES.front();
    }

    void request(Side side, int rate) { if (valid(rate) && kind_ != Kind::Fixed) seat(side).wanted = rate; }
    int wanted(Side side) const { return seats_[static_cast<size_t>(side)].wanted; }

    // Every side with a player has to agree. Observers do not count unless
    // nobody else is there. players: joined clients per side, indexed by Side.
    int rate(const std::array<int, 3>& players) {
        if (kind_ == Kind::Fixed) return usual_;
        const bool combatants = players[static_cast<size_t>(Side::Blue)] + players[static_cast<size_t>(Side::Red)] > 0;
        int result = 0;
        for (const Side side : {Side::Neutral, Side::Blue, Side::Red}) {
            if (players[static_cast<size_t>(side)] == 0) {
                if (kind_ == Kind::Live) seat(side) = {}; // Who comes back is not told that everything is new.
                else seat(side).wanted = usual_;
                continue;
            }
            if (side == Side::Neutral && combatants) continue;
            result = result ? std::min(result, seat(side).wanted) : seat(side).wanted;
        }
        return result ? result : usual_;
    }

    // Looks at what one side can see. If something new needs its attention, the
    // side goes back to real time and the reason is returned.
    std::optional<std::string> watch(Side side, const SnapshotPacket& picture) {
        Seat& mine = seat(side);
        std::string reason;
        std::map<uint64_t, Own> own;
        for (size_t i = 0; i < picture.track_count; ++i) {
            const auto& t = picture.tracks[i];
            const std::string name(t.label);
            if (t.solution == ContactSolution::Exact) {
                if (t.is_missile) continue;
                const Own now{t.dp, t.routes_finished};
                const auto before = mine.own.find(t.id);
                if (before != mine.own.end()) {
                    if (now.dp < before->second.dp) reason = name + " is damaged";
                    else if (reason.empty() && now.routes != before->second.routes) reason = name + " has finished its route";
                }
                own[t.id] = now;
                continue;
            }
            const bool threat = t.inbound == InboundThreat::Inbound;
            if (threat && mine.threats.insert(t.id).second) reason = name + " is inbound";
            if (mine.contacts.insert(t.id).second && reason.empty()) reason = "new contact " + name;
        }
        for (const auto& [id, before] : mine.own) if (!own.contains(id)) reason = "a unit is lost";
        mine.own = std::move(own);
        const bool first = !std::exchange(mine.started, true);
        if (reason.empty() || first) return std::nullopt;
        if (kind_ == Kind::Turns) return reason; // The game stops to plan instead.
        if (kind_ == Kind::Fixed || mine.wanted == 1) return std::nullopt;
        mine.wanted = 1;
        return reason;
    }

private:
    struct Own { int dp = 0, routes = 0; };
    struct Seat {
        int wanted = 1;
        bool started = false;
        std::map<uint64_t, Own> own;
        std::set<uint64_t> contacts, threats;
    };
    Kind kind_ = Kind::Live;
    int usual_ = 1;
    Seat& seat(Side side) { return seats_[static_cast<size_t>(side)]; }
    std::array<Seat, 3> seats_;
};
