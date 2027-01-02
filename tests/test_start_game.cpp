// The start window's logic: scenario list, descriptions, side choice, server command
// line and failure messages.
#include "start_game.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace fs = std::filesystem;
using Json = nlohmann::json;

int main() {
    using namespace start_game;
    const fs::path root = HARPOON_SOURCE_DIR;
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };

    // The game's folder: the first complete one.
    CHECK(find_root({"", root / "docs", root, "/nowhere"}) == fs::absolute(root));
    CHECK(!find_root({"", root / "docs"}));

    // Search and the side to offer, on the scenarios that come with the game.
    const Json list = scenario_files::list(root);
    const auto entry = [&](const char* file) -> Json { for (const auto& s : list) if (s["file"] == file) return s; CHECK(false); return {}; };
    const Json submarines = entry("tutorial_2_submarines.json"), ships = entry("tutorial_1_ships.json");
    CHECK(matches(submarines, "") && matches(submarines, "  SUBMARINES tutorial ") && !matches(submarines, "tutorial carrier") && matches(submarines, "tutorial_2_submarines.json"));
    CHECK(forces({{"forces", {{"RED", {{"ships", 1}, {"submarines", 2}, {"aircraft", 0}, {"bases", 1}}}}}}, Side::Red) == "1 ship, 2 submarines, 1 base");
    CHECK(forces(submarines, Side::Blue) == "1 ship, 1 submarine" && forces(ships, Side::Neutral) == "3 ships");
    CHECK(can_play(ships, Side::Neutral) && playable_side(ships, Side::Red) == Side::Red);
    const Json red_only{{"forces", {{"RED", {{"ships", 1}}}}}};
    CHECK(!can_play(red_only, Side::Blue) && playable_side(red_only, Side::Blue) == Side::Red);
    CHECK(playable_side(Json::object(), Side::Blue) == Side::Neutral && !can_play({{"error", "broken"}}, Side::Neutral));

    // What a side is told: its own briefing only, and no names of the units.
    const auto blue = details(root, "tutorial_2_submarines.json", Side::Blue), red = details(root, "tutorial_2_submarines.json", Side::Red);
    CHECK(has(blue.briefing, "USS Annapolis") && has(red.briefing, "Yuan Zheng 68") && !has(blue.briefing, "Yuan Zheng 68"));
    CHECK(details(root, "tutorial_2_submarines.json", Side::Neutral).briefing.empty());
    CHECK(blue.date == "12 May 2026, 02:00 UTC" && blue.place == "22°21′ N, 119°52′ E");
    CHECK(blue.weather == "Day, visibility 80 %, sea state 2");
    CHECK(has(details(root, "default.json", Side::Blue).weather, "moderate rain") && details(root, "default.json", Side::Blue).date.empty());
    CHECK(degrees(-0.999, 'N', 'S') == "1°00′ S");
    CHECK(details(root, "../README.md", Side::Blue).place.empty() && details(root, "missing.json", Side::Blue).weather.empty());
    for (const auto& s : list) { CHECK(!s.contains("briefing")); CHECK(s["user"] == true || !details(root, s["file"], Side::Blue).place.empty()); }

    // The command line of the server.
    std::string problem;
    auto network = NetworkSettings::load(root,problem);
    CHECK(problem.empty());
    Choice choice{"tutorial_2_submarines.json", Side::Red};
    const auto contains = [&](const char* option) {
        const auto arguments = server_arguments(choice, root, network);
        return std::find(arguments.begin(), arguments.end(), option) != arguments.end(); };
    CHECK(contains("--bind=0.0.0.0") && !contains("--bind=127.0.0.1") && contains("--no-lobby") && contains("--computer=on") && contains("--stop-with-input") && contains("--no-debug-view") && contains("--port=28150"));
    const auto arguments = server_arguments(choice, root, network);
    CHECK(arguments[arguments.size() - 2] == "--scenario" && fs::equivalent(scenario_files::from_utf8(arguments.back()), root / "scenarios" / "tutorial_2_submarines.json"));
    CHECK(contains("--live") && !contains("--deadline=5") && contains("--scenario-time-limit"));
    choice.turns = {10.0, 1440.0, DecisionWindows::Missed::Computer};
    CHECK(contains("--turns=10") && contains("--deadline=1440") && contains("--missed-deadline=computer"));
    choice.others = choice.computer = false;
    choice.debug_view = choice.lobby = true;
    CHECK(contains("--bind=127.0.0.1") && contains("--computer=on") && contains("--debug-view") && contains("--no-lobby"));
    CHECK(contains("--style-blue=") && contains("--style-red="));
    choice.styles = {"", "sneaky"};
    CHECK(contains("--style-red=sneaky") && contains("--style-blue="));
    network.port = 29152; network.listen_on = "192.0.2.1";
    CHECK(local_endpoint(network,false) == "127.0.0.1:29152");
    CHECK(local_endpoint(network,true) == "192.0.2.1:29152");
    const auto resumed = resume_arguments(root/"example.hgame",false,false,root,network);
    CHECK(std::find(resumed.begin(),resumed.end(),"--bind=127.0.0.1") != resumed.end());
    CHECK(std::find(resumed.begin(),resumed.end(),"--live") == resumed.end());
    const auto dedicated = dedicated_arguments(root,root/"test-control");
    CHECK(std::find(dedicated.begin(),dedicated.end(),"--keep-running") != dedicated.end());
    choice.file = "../README.md";
    CHECK(server_arguments(choice, root, network).empty());
    CHECK(has(computer_text(Side::Blue), "commands RED") && has(computer_text(Side::Red), "commands BLUE") && has(computer_text(Side::Neutral), "BLUE and RED"));

    // What the server says.
    CHECK(is_ready("Coastline ready\nScenario ready: a.json\n") && is_ready("Scenario ready: a") && !is_ready("loading scenario...\nNot Scenario ready: x"));
    CHECK(!is_ready("Scenario ready: a\n", RESUMED) && is_ready("Scenario ready: a\nResuming x ...\nGame resumed at T+60 s\n", RESUMED));
    CHECK(resumed_to("Resuming a.hgame ...\nResuming: game time 30 min\r\nResuming: game time 60 min\n") == "60 min" && resumed_to("Resuming a.hgame ...").empty());
    CHECK(has(failure("x\nCannot resume C:\\g\\a.hgame: the game comes out differently at T+60 s; changed.\n"), "cannot go on: the game comes out differently"));
    CHECK(has(failure("x\nFailed to create ENet server on UDP port 28150. The port may already be in use or unavailable.\n"), "UDP port 28150 is in use"));
    const auto bad = failure("log\r\nFailed to load scenario JSON: unknown ship 5\r\nmore");
    CHECK(has(bad, "cannot be played: unknown ship 5\n") && !has(bad, "more"));
    CHECK(has(failure("one\nlast words\n\n"), "last words") && !has(failure(""), "last message"));
    CHECK(has(no_answer("10.0.0.5", 28151), "UDP port 28151"));
    std::puts("start game tests passed");
}
