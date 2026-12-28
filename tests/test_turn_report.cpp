// GR-068: the summary of a turn holds exactly what the side was told in that turn.
#include "turn_report.hpp"
#include "decision_windows.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: CHECK(%s)\n", __LINE__, #x); std::exit(1); } } while (0)
namespace fs = std::filesystem;
using nlohmann::json;

static std::vector<json> lines(const fs::path& path) {
    std::vector<json> all; std::ifstream in(path, std::ios::binary);
    for (std::string line; std::getline(in, line);) all.push_back(json::parse(line));
    return all;
}

int main() {
    const fs::path root = HARPOON_SOURCE_DIR;
    auto sim = std::make_unique<Simulation>();
    if (!sim->load_scenario((root / "tests" / "scenarios" / "russia_china.json").string().c_str(), root)) { std::fprintf(stderr, "%s\n", sim->load_error.c_str()); return 1; }
    const fs::path file = TurnReports::beside(fs::temp_directory_path() / "harpoon-turn-report-test.hgame");
    CHECK(file.filename() == "harpoon-turn-report-test.turns.jsonl");
    fs::remove(file);
    TurnReports reports; reports.open(file);

    DecisionWindows windows(DecisionWindows::Options{10.0, 5.0, DecisionWindows::Missed::StandingOrders});
    windows.join(Side::Red); windows.join(Side::Blue);
    std::map<Side, std::map<int, std::vector<std::string>>> told; // What the engine told each side, turn by turn.
    std::map<Side, uint64_t> seen;
    int turn = 1; double real = 0.0; size_t shots = 0;
    for (int guard = 0; turn <= 9 && guard < 200000; ++guard) {
        const bool before = windows.planning();
        if (before) { windows.ready(Side::Red, true); windows.ready(Side::Blue, true); }
        windows.update(real += 1.0, sim->sim_time);
        if (windows.planning() && !before) {
            for (const Side side : {Side::Blue, Side::Red}) for (const auto& event : sim->events_for_side(side)) {
                if (event.sequence <= seen[side]) continue;
                seen[side] = event.sequence;
                if (!event.routine) { told[side][turn - (sim->sim_time > 0 ? 0 : 1)].push_back(event.text); shots += event.text.find("HIT") != std::string::npos || event.text.find("IMPACT") != std::string::npos; }
            }
            CHECK(reports.pause(*sim, windows, {0, 1, 0}));
            const size_t size = fs::exists(file) ? fs::file_size(file) : 0;
            CHECK(reports.pause(*sim, windows, {0, 1, 0}) && (!fs::exists(file) || fs::file_size(file) == size)); // Once only.
            if (sim->sim_time > 0) ++turn;
            if (turn == 5) { // The server is killed while it writes, and starts again.
                std::ofstream(file, std::ios::binary | std::ios::app) << "{\"turn\":5,\"side\":\"BL";
                reports.open(file);
                CHECK(fs::file_size(file) == size && reports.pause(*sim, windows, {0, 1, 0}) && fs::file_size(file) == size);
            }
        }
        const double dt = windows.allowed(0.5, sim->sim_time);
        if (dt > 0) sim->tick(dt);
    }
    const auto all = lines(file);
    CHECK(turn == 10 && all.size() == 18 && shots > 0); // Two sides, nine turns; NEUTRAL has no player.
    std::map<Side, int> last; std::map<Side, double> until;
    for (const auto& line : all) {
        const Side side = line["side"] == "BLUE" ? Side::Blue : Side::Red;
        CHECK(line["turn"] == last[side] + 1 && line["from"] == until[side]);
        last[side] = line["turn"]; until[side] = line["to"];
        CHECK(line["present"] == (side == Side::Blue) && line["deadline_min"] == 5.0);
        auto expected = told[side][0]; // Before the first turn: with the first.
        if (last[side] != 1) expected.clear();
        for (const auto& text : told[side][last[side]]) expected.push_back(text);
        const auto messages = line["messages"].get<std::vector<std::string>>();
        CHECK(messages.size() + line["left_out"].get<size_t>() == expected.size());
        CHECK(std::equal(messages.rbegin(), messages.rend(), expected.rbegin()));
        for (const auto& unit : line["units"]) { // Only its own.
            bool own = false; for (const auto& e : sim->entities) own |= e.id == unit["id"].get<uint32_t>() && e.side == side && unit["name"] == e.name;
            CHECK(own || unit["lost"] == true);
        }
    }
    fs::remove(file);
    std::printf("turn report: ok (%zu messages about hits)\n", shots);
}
