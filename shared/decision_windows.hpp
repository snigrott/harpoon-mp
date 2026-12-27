#pragma once

#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// GR-065: a game played in turns. Time stands still while the players plan, then runs for a
// while with the orders they gave. Only the clock differs from a live game: the simulation
// is the same and does not know about any of this.
class DecisionWindows {
public:
    // What happens to a side that is not ready when the time to plan is over.
    enum class Missed { StandingOrders, Wait, Computer };
    struct Options {
        double game_min = 0.0;     // Game time that runs between two pauses. Zero: a live game.
        double deadline_min = 5.0; // Real time to plan in. Zero: as long as it takes.
        Missed missed = Missed::StandingOrders;
        bool on() const { return game_min > 0.0; }
    };
    struct Message { Side side; std::string text; };
    using Messages = std::vector<Message>;
    using Sides = std::array<bool, 3>;
    // Harpoon V 2.3: turns are 30 minutes long, and 3 once there is something to decide.
    static constexpr double SHORTEST_SEC = 180.0, LONGEST_MIN = 24 * 60.0, LONGEST_DEADLINE_MIN = 30 * 24 * 60.0;

    static const char* name(Missed policy) {
        return policy == Missed::Wait ? "wait" : policy == Missed::Computer ? "computer" : "standing-orders";
    }
    static bool parse(const std::string& text, Missed& policy) {
        for (const Missed each : {Missed::StandingOrders, Missed::Wait, Missed::Computer})
            if (text == name(each)) { policy = each; return true; }
        return false;
    }

    // needed: sides that must have a player, because the computer will not command them.
    DecisionWindows() = default;
    explicit DecisionWindows(Options options, Sides needed = {}) : options_(options), needed_(needed) {}
    const Options& options() const { return options_; }
    bool on() const { return options_.on(); }
    bool planning() const { return on() && planning_; }

    // A side that has had a player stays theirs while they are away.
    void join(Side side) { claimed_[at(side)] = true; }
    bool claimed(Side side) const { return claimed_[at(side)]; }
    void ready(Side side, bool yes) { if (planning()) ready_[at(side)] = yes; }

    // Who commands what, for the computer players. players: joined clients per side.
    std::array<int, 3> seats(const std::array<int, 3>& players) const {
        if (!on()) return players;
        auto result = players;
        for (size_t i = 0; i < 3; ++i) if (claimed_[i] && !(computer_[i] && !planning_)) result[i] = std::max(result[i], 1);
        if (result[0] + result[1] + result[2] == 0 && (claimed_[0] || claimed_[1] || claimed_[2]))
            result[at(Side::Neutral)] = 1; // The computer plays only for somebody.
        return result;
    }

    // How far the game may go now.
    double allowed(double seconds, double sim_time) const {
        return !on() ? seconds : planning_ ? 0.0 : std::clamp(end_ - sim_time, 0.0, seconds);
    }

    // Something needs a decision by this side: the pause comes sooner. The others are not told why.
    Messages attention(Side side, const std::string& reason, double sim_time) {
        if (!on() || planning_) return {};
        const double sooner = std::max(start_ + SHORTEST_SEC, sim_time);
        if (sooner >= end_) return {};
        end_ = sooner;
        return {{side, "TURN: the next pause comes sooner: " + reason}};
    }

    // real_sec: any clock that runs steadily. Call it before each step and between them.
    Messages update(double real_sec, double sim_time) {
        Messages messages;
        if (!on()) return messages;
        if (!planning_) {
            if (sim_time + 1e-6 < end_) return messages;
            planning_ = true;
            timed_ = told_ = false;
            ready_ = computer_ = {};
            tell(messages, "TURN: time to plan");
        }
        if (!claimed_[0] && !claimed_[1] && !claimed_[2]) return messages; // Nobody has come yet.
        if (!timed_) { timed_ = true; deadline_ = real_sec + options_.deadline_min * 60.0; }
        const Sides missing = waiting();
        const bool somebody = missing[0] || missing[1] || missing[2];
        if (somebody && (options_.deadline_min <= 0.0 || real_sec < deadline_)) return messages;
        if (somebody && options_.missed == Missed::Wait) {
            if (!told_) tell(messages, "TURN: the time to plan is over; the game waits until everybody is ready");
            told_ = true;
            return messages;
        }
        for (const Side side : ALL) {
            if (!missing[at(side)] || !claimed_[at(side)]) continue;
            const bool computer = options_.missed == Missed::Computer && side != Side::Neutral;
            computer_[at(side)] = computer;
            messages.push_back({side, computer ? "TURN: the time to plan is over; the computer commands while you are away"
                                               : "TURN: the time to plan is over; your units carry on with their standing orders"});
        }
        planning_ = false;
        ready_ = {};
        start_ = sim_time;
        end_ = sim_time + options_.game_min * 60.0;
        char text[96];
        std::snprintf(text, sizeof(text), "TURN: the game runs for up to %g min", options_.game_min);
        tell(messages, text);
        return messages;
    }

    // What the players see. The other side's readiness is no secret, as with a chess clock.
    void show(SnapshotWireHeader& picture, Side viewer, double real_sec) const {
        if (!on()) return;
        picture.turn = planning_ ? TurnPhase::Planning : TurnPhase::Running;
        picture.turn_ready = ready_[at(viewer)];
        const Sides missing = planning_ ? waiting() : Sides{};
        for (size_t i = 0; i < 3; ++i) if (missing[i]) picture.turn_waiting_for |= static_cast<uint8_t>(1u << i);
        picture.turn_left_sec = planning_ && timed_ && options_.deadline_min > 0.0 ? static_cast<float>(std::max(0.0, deadline_ - real_sec)) : -1.0f;
        picture.turn_end_sec = planning_ ? picture.sim_time_sec + options_.game_min * 60.0 : end_;
    }

    // For the game file. A pause that was interrupted starts its deadline again.
    nlohmann::json state() const {
        return {{"planning", planning_}, {"start", start_}, {"end", end_}, {"claimed", claimed_}, {"ready", ready_}, {"computer", computer_}};
    }
    void restore(const nlohmann::json& state) {
        if (!state.is_object()) return;
        planning_ = state.at("planning"); start_ = state.at("start"); end_ = state.at("end");
        claimed_ = state.at("claimed"); ready_ = state.at("ready"); computer_ = state.at("computer");
        timed_ = told_ = false;
    }
    static nlohmann::json save(const Options& o) { return {{"game_min", o.game_min}, {"deadline_min", o.deadline_min}, {"missed", name(o.missed)}}; }
    static Options load(const nlohmann::json& saved) {
        Options o{saved.at("game_min"), saved.at("deadline_min"), Missed::StandingOrders};
        if (!parse(saved.at("missed"), o.missed)) throw std::runtime_error("unknown way to handle a missed deadline");
        return o;
    }

private:
    static constexpr std::array<Side, 3> ALL{Side::Neutral, Side::Blue, Side::Red};
    static size_t at(Side side) { return static_cast<size_t>(side); }
    // Observers have no say unless nobody else is there (GR-034).
    Sides waiting() const {
        Sides result{};
        for (const Side side : {Side::Blue, Side::Red}) result[at(side)] = claimed_[at(side)] || needed_[at(side)];
        if (!result[at(Side::Blue)] && !result[at(Side::Red)]) result[at(Side::Neutral)] = claimed_[at(Side::Neutral)];
        for (size_t i = 0; i < 3; ++i) if (ready_[i]) result[i] = false;
        return result;
    }
    void tell(Messages& messages, const std::string& text) const {
        for (const Side side : ALL) if (claimed_[at(side)]) messages.push_back({side, text});
    }

    Options options_;
    Sides needed_{}, claimed_{}, ready_{}, computer_{};
    bool planning_ = true, timed_ = false, told_ = false;
    double start_ = 0.0, end_ = 0.0, deadline_ = 0.0;
};
