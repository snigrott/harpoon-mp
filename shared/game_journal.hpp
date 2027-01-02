#pragma once

#include "computer_players.hpp"
#include "sim_core.hpp"
#include <bit>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <type_traits>

// GR-063: a game on disk is its scenario, its seed and everything that was put into it: the
// orders, the length of each step and who was there. Playing that again (GR-062) gives the
// same game back. One JSON value to a line; each line is written out at once.
class GameJournal {
public:
    static constexpr int FORMAT = 2; // 2: civilian ships follow the lanes (GR-097).
    static constexpr double CHECK_SEC = 60.0; // Game time between checks of the whole state.

    struct Start {
        std::string scenario_file, program;
        nlohmann::json scenario;
        uint64_t seed = 0;
        bool computer = true;
        nlohmann::json turns; // GR-065: DecisionWindows::save(). Null: a live game.
        int time_rate = 0;    // Zero: the players choose.
    };

    bool create(const std::filesystem::path& path, const Start& start) {
        next_check_ = CHECK_SEC;
        orders_ = 0;
        out_ = std::ofstream(path, std::ios::binary | std::ios::trunc);
        write({{"harpoon_game", FORMAT}, {"protocol", NETWORK_PROTOCOL_VERSION}, {"program", start.program},
               {"scenario_file", start.scenario_file}, {"seed", start.seed}, {"computer", start.computer},
               {"turns", start.turns}, {"time_rate", start.time_rate}, {"scenario", start.scenario}});
        return good();
    }
    bool good() const { return out_.is_open() && out_.good(); }
    bool finish() { if (!good()) return false; out_.close(); return !out_.fail(); }

    // Call these with what a player sent, before the simulation gets it.
    void order(Side side, const CommandPacket& packet, const std::string& by = {}) { packet_line("order", side, packet, by); }
    void order(Side side, const RoutePacket& packet, const std::string& by = {}) { packet_line("route", side, packet, by); }
    void order(Side side, const StrategyPacket& packet, const std::string& by = {}) { packet_line("strategy", side, packet, by); }
    void notice(Side side, const std::string& text) { write({"notice", static_cast<int>(side), text}); }
    // Whatever the server needs to go on and the simulation does not know: the last one counts.
    void turn(const nlohmann::json& state) { write({"turn", state}); }
    void read(Side side, uint64_t sequence) { write({"read", static_cast<int>(side), sequence}); }
    void units(const nlohmann::json& who) { write({"units", who}); } // GR-101: which player has which unit.
    nlohmann::json last_turn, last_units;
    std::array<uint64_t, 3> last_read{};
    // After each step. With no time passing, only the computer has looked and given its orders.
    void step(const Simulation& sim, double seconds, const std::array<int, 3>& players) {
        write({"step", seconds, players[0], players[1], players[2]});
        if (sim.sim_time < next_check_) return;
        write({"check", sim.sim_time, digest(sim)});
        next_check_ = sim.sim_time + CHECK_SEC;
    }

    static bool read_start(const std::filesystem::path& path, Start& start, std::string& problem) {
        std::ifstream in(path, std::ios::binary);
        std::string line;
        if (!in || !std::getline(in, line)) { problem = "cannot read " + path.string(); return false; }
        const auto head = nlohmann::json::parse(line, nullptr, false);
        if (!head.is_object() || !head.contains("harpoon_game")) { problem = "this is not a saved game"; return false; }
        try {
            if (head.at("harpoon_game") != FORMAT || head.at("protocol") != NETWORK_PROTOCOL_VERSION) {
                problem = "it was saved by another version of the game (" + head.value("program", std::string("unknown")) + ")";
                return false;
            }
            start = {head.at("scenario_file"), head.at("program"), head.at("scenario"), head.at("seed"), head.at("computer"),
                     head.at("turns"), head.at("time_rate")};
        } catch (const std::exception& error) { problem = std::string("its first line is damaged: ") + error.what(); return false; }
        return true;
    }

    // Plays the file on a simulation that has just loaded its scenario and maps, then goes on
    // writing to it. False, with the file untouched, if it does not lead to the same game.
    bool resume(const std::filesystem::path& path, Simulation& sim, ComputerPlayers& computer, std::string& problem,
                const std::function<void(const Simulation&)>& after_step = {},
                const std::function<bool()>& cancelled = {}) {
        std::ifstream in(path, std::ios::binary);
        std::string line;
        std::getline(in, line); // The start.
        std::uintmax_t whole = line.size() + 1;
        size_t number = 1;
        next_check_ = CHECK_SEC;
        while (std::getline(in, line)) {
            if (cancelled && cancelled()) { problem = "resume cancelled"; return false; }
            if (in.eof()) break; // Cut short when the server stopped.
            ++number;
            whole += line.size() + 1;
            try {
                const auto entry = nlohmann::json::parse(line);
                const std::string kind = entry.at(0);
                if (kind == "step") {
                    const double seconds = entry.at(1);
                    computer.update(sim, {entry.at(2), entry.at(3), entry.at(4)});
                    if (seconds > 0.0) sim.tick(seconds);
                    else sim.take_orders();
                    if (after_step) after_step(sim);
                    sim.event_log.clear();
                } else if (kind == "check") {
                    if (entry.at(1) != sim.sim_time || entry.at(2) != digest(sim)) {
                        char when[32];
                        std::snprintf(when, sizeof(when), "T+%.0f s", sim.sim_time);
                        problem = std::string("the game comes out differently at ") + when + "; the program or its data have changed since";
                        return false;
                    }
                    next_check_ = sim.sim_time + CHECK_SEC;
                } else if (kind == "turn") {
                    last_turn = entry.at(1);
                } else if (kind == "units") {
                    last_units = entry.at(1);
                } else {
                    const int number_of_side = entry.at(1);
                    if (number_of_side < 0 || number_of_side > 2) throw std::runtime_error("unknown side");
                    const Side side = static_cast<Side>(number_of_side);
                    if (kind != "notice" && kind != "read") orders_ = entry.at(2);
                    if (kind == "order" || kind == "route" || kind == "strategy") sim.player_orders.speaker = entry.size() > 4 ? entry.at(4).get<std::string>() : std::string{};
                    if (kind == "read") last_read[static_cast<size_t>(number_of_side)] = entry.at(2);
                    else if (kind == "notice") sim.queue_side_event(side, entry.at(2));
                    else if (kind == "order") sim.give_order(side, packet<CommandPacket>(entry.at(3)));
                    else if (kind == "route") sim.give_route(side, packet<RoutePacket>(entry.at(3)));
                    else if (kind == "strategy") sim.give_strategy(side, packet<StrategyPacket>(entry.at(3)));
                    else throw std::runtime_error("unknown entry");
                }
            } catch (const std::exception& error) {
                problem = "line " + std::to_string(number) + " is damaged: " + error.what();
                return false;
            }
        }
        if (cancelled && cancelled()) { problem = "resume cancelled"; return false; }
        in.close();
        std::error_code failed;
        if (std::filesystem::file_size(path, failed) > whole) std::filesystem::resize_file(path, whole, failed);
        out_ = std::ofstream(path, std::ios::binary | std::ios::app);
        if (failed || !good()) { problem = "cannot write to " + path.string(); return false; }
        return true;
    }

    // One number for where everything is and what each side knows.
    static uint64_t digest(const Simulation& sim) {
        uint64_t sum = 14695981039346656037ull;
        const auto add = [&](uint64_t value) { for (int i = 0; i < 8; ++i, value >>= 8) sum = (sum ^ (value & 255)) * 1099511628211ull; };
        const auto real = [&](double value) { add(std::bit_cast<uint64_t>(value)); };
        real(sim.sim_time);
        for (const auto& e : sim.entities) {
            add(e.id); add(static_cast<uint64_t>(e.alive)); add(static_cast<uint64_t>(e.dp)); add(static_cast<uint64_t>(e.ammo));
            real(e.lon); real(e.lat); real(e.heading_deg); real(e.speed_kts);
            for (const auto& item : e.weapon_inventory) add(static_cast<uint64_t>(item.quantity));
        }
        for (const auto* contacts : {&sim.neutral_contacts, &sim.blue_contacts, &sim.red_contacts})
            for (const auto& [id, contact] : *contacts) { add(id); add(contact.public_handle); real(contact.estimated_lon); real(contact.estimated_lat); }
        for (const Side side : {Side::Neutral, Side::Blue, Side::Red})
            if (const auto& events = sim.events_for_side(side); !events.empty()) add(events.back().sequence);
        return sum;
    }

private:
    void write(const nlohmann::json& entry) { if (out_.is_open()) out_ << entry.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) << '\n' << std::flush; }

    template <class Packet> void packet_line(const char* kind, Side side, const Packet& sent, const std::string& by) {
        static_assert(std::is_trivially_copyable_v<Packet>);
        static constexpr char DIGITS[] = "0123456789abcdef";
        const auto* bytes = reinterpret_cast<const unsigned char*>(&sent);
        std::string text;
        for (size_t i = 0; i < sizeof(Packet); ++i) { text += DIGITS[bytes[i] >> 4]; text += DIGITS[bytes[i] & 15]; }
        nlohmann::json line{kind, static_cast<int>(side), ++orders_, text};
        if (!by.empty()) line.push_back(by); // GR-067.
        write(line);
    }
    template <class Packet> static Packet packet(const std::string& text) {
        if (text.size() != 2 * sizeof(Packet)) throw std::runtime_error("an order of the wrong size");
        const auto digit = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            throw std::runtime_error("an order that cannot be read");
        };
        Packet result{};
        auto* bytes = reinterpret_cast<unsigned char*>(&result);
        for (size_t i = 0; i < sizeof(Packet); ++i) bytes[i] = static_cast<unsigned char>(digit(text[2 * i]) << 4 | digit(text[2 * i + 1]));
        return result;
    }

    std::ofstream out_;
    double next_check_ = CHECK_SEC;
    uint64_t orders_ = 0;
};
