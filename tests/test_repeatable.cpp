// The same scenario, seed and orders give the same game (GR-062).
#include "miles.hpp"
#include "computer_players.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
struct Game {
    std::vector<std::string> events;     // The server's log.
    std::vector<std::string> positions;  // Every unit, once a minute.
    std::set<uint64_t> handles;          // What the players know contacts by.
    std::vector<std::string> flags;
};

// The computer plays both sides, and a player gives BLUE an order on the way.
Game play(uint64_t seed, const char* file, double seconds) {
    const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);
    Simulation sim; miles::map = {};
    sim.use_seed(seed);
    CHECK(miles::load(sim, (root / "tests" / "scenarios" / file).string().c_str(), root) && sim.seed() == seed);
    ComputerPlayers computer(true);
    Game game;
    for (const auto& e : sim.entities) game.flags.push_back(e.nationality);
    size_t logged = 0;
    while (sim.sim_time < seconds) {
        computer.update(sim, {0, 0, 1});
        if (sim.sim_time == 60.0) {
            CommandPacket order{};
            for (const auto& e : sim.entities) if (e.side == Side::Blue) { order.controlled_id = e.id; break; }
            order.target_heading_deg = 200.0f; order.target_speed_kts = 15.0f;
            CHECK(sim.queue_command(Side::Blue, order));
        }
        sim.tick(1.0);
        for (; logged < sim.event_log.size(); ++logged) game.events.push_back(sim.event_log[logged]);
        if (std::fmod(sim.sim_time, 60.0) != 0.0) continue;
        for (const auto& e : sim.entities) {
            char line[160];
            std::snprintf(line, sizeof(line), "%u %a %a %a %a %d %d", e.id, e.lon, e.lat, e.heading_deg, e.speed_kts, e.dp, e.alive);
            game.positions.push_back(line);
        }
        for (const Side side : {Side::Blue, Side::Red}) {
            const auto view = sim.build_snapshot(side);
            for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id >> 32) game.handles.insert(view.tracks[i].id);
        }
    }
    return game;
}
} // namespace

int main() {
    const auto first = play(7, "russia_china.json", 4500.0), again = play(7, "russia_china.json", 4500.0);
    std::printf("%zu events, %zu positions, %zu handles\n", first.events.size(), first.positions.size(), first.handles.size());
    CHECK(first.events.size() > 50 && first.positions.size() > 300 && !first.handles.empty());
    CHECK(std::any_of(first.events.begin(), first.events.end(), [](const std::string& line) { return line.find("IMPACT:") != std::string::npos; }));
    CHECK(first.events == again.events && first.positions == again.positions && first.handles == again.handles && first.flags == again.flags);
    // Another seed gives other handles. No game begins with the same ones unless asked to.
    const auto other = play(8, "russia_china.json", 300.0);
    for (const uint64_t handle : other.handles) CHECK(!first.handles.count(handle));
    const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);
    Simulation one, two; miles::map = {};
    CHECK(miles::load(one, (root / "tests" / "scenarios" / "twoship.json").string().c_str(), root) && miles::load(two, (root / "tests" / "scenarios" / "twoship.json").string().c_str(), root));
    CHECK(one.seed() != two.seed());
    std::puts("repeatable: ok");
    return 0;
}
