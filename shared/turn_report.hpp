#pragma once

#include "decision_windows.hpp"
#include "sim_core.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>

// GR-068: what happened in each turn, in a file beside the saved game, for programs that tell
// players about it. One JSON object to a line, for one side each, with only what that side
// knows. It reads the simulation and never changes it; nothing in the game depends on it.
class TurnReports {
public:
    static constexpr size_t MOST_MESSAGES = 200;

    static std::filesystem::path beside(std::filesystem::path game) { return game.replace_extension(".turns.jsonl"); }

    // After a restart it goes on after the last whole line. A new game has no such file.
    void open(const std::filesystem::path& path) {
        *this = TurnReports{};
        std::error_code failed;
        std::uintmax_t whole = 0;
        if (std::ifstream in(path, std::ios::binary); in) {
            std::string line;
            while (std::getline(in, line) && !in.eof()) {
                const auto turn = nlohmann::json::parse(line, nullptr, false);
                Side side{};
                if (!turn.is_object() || !parse_player_side(turn.value("side", std::string{}).c_str(), side)) break;
                whole += line.size() + 1;
                Seat& seat = seats_[side];
                seat.turn = turn.value("turn", 0); seat.until = turn.value("to", 0.0); seat.sequence = turn.value("sequence", uint64_t{0});
                for (const auto& unit : turn.value("units", nlohmann::json::array())) if (unit.value("lost", false)) seat.lost.insert(unit.value("id", 0u));
            }
        }
        if (std::filesystem::exists(path, failed) && std::filesystem::file_size(path, failed) > whole) std::filesystem::resize_file(path, whole, failed);
        path_ = path;
    }

    // Call it when the game stops to plan. False if the file cannot be written.
    bool pause(const Simulation& sim, const DecisionWindows& windows, const std::array<int, 3>& players) {
        if (path_.empty()) return true;
        for (const Side side : {Side::Neutral, Side::Blue, Side::Red}) {
            if (!windows.claimed(side)) continue;
            Seat& seat = seats_[side];
            if (sim.sim_time <= seat.until) continue; // Written before the restart, or nothing has happened yet.
            nlohmann::json units = nlohmann::json::array();
            for (const auto& e : sim.entities) {
                if (e.side != side || e.is_missile || e.max_dp <= 0) continue;
                const int hull = static_cast<int>(std::lround(100.0 * std::max(0, e.dp) / e.max_dp));
                if (e.alive ? !e.handles_as_ship() && hull >= 100 : !seat.lost.insert(e.id).second) continue; // Whole aircraft go without saying.
                units.push_back({{"id", e.id}, {"name", e.name}, {"hull_pct", e.alive && e.dp < e.max_dp ? std::min(hull, 99) : hull}, {"lost", !e.alive}});
            }
            std::vector<std::string> messages;
            uint64_t last = seat.sequence;
            for (const auto& event : sim.events_for_side(side)) {
                if (event.sequence <= seat.sequence) continue;
                last = event.sequence;
                if (!event.routine) messages.push_back(event.text);
            }
            const size_t left_out = messages.size() > MOST_MESSAGES ? messages.size() - MOST_MESSAGES : 0;
            messages.erase(messages.begin(), messages.begin() + static_cast<std::ptrdiff_t>(left_out));
            const nlohmann::json line{{"turn", seat.turn + 1}, {"side", player_side_name(side)}, {"scenario", sim.scenario_title}, {"from", seat.until}, {"to", sim.sim_time},
                {"present", players[static_cast<size_t>(side)] > 0}, {"deadline_min", windows.options().deadline_min},
                {"units", std::move(units)}, {"messages", std::move(messages)}, {"left_out", left_out}, {"sequence", last}};
            std::ofstream out(path_, std::ios::binary | std::ios::app);
            out << line.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) << '\n' << std::flush;
            if (!out) return false;
            ++seat.turn; seat.until = sim.sim_time; seat.sequence = last;
        }
        return true;
    }

private:
    struct Seat { int turn = 0; double until = 0.0; uint64_t sequence = 0; std::set<uint32_t> lost; };
    std::map<Side, Seat> seats_;
    std::filesystem::path path_;
};
