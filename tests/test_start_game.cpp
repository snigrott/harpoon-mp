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
    const Json convoy = entry("convoy.json"), guardian = entry("guardian.json");
    CHECK(matches(convoy, "") && matches(convoy, "  BERGEN convoy ") && !matches(convoy, "convoy carrier") && matches(convoy, "convoy.json"));
    CHECK(forces({{"forces", {{"RED", {{"ships", 1}, {"submarines", 2}, {"aircraft", 0}, {"bases", 1}}}}}}, Side::Red) == "1 ship, 2 submarines, 1 base");
    CHECK(forces(convoy, Side::Blue) != "no units" && forces(guardian, Side::Neutral) == "no units");
    CHECK(can_play(guardian, Side::Neutral) && playable_side(guardian, Side::Red) == Side::Red);
    const Json red_only{{"forces", {{"RED", {{"ships", 1}}}}}};
    CHECK(!can_play(red_only, Side::Blue) && playable_side(red_only, Side::Blue) == Side::Red);
    CHECK(playable_side(Json::object(), Side::Blue) == Side::Neutral && !can_play({{"error", "broken"}}, Side::Neutral));

    // What a side is told: its own briefing only, and no names of the units.
    const auto blue = details(root, "convoy.json", Side::Blue), red = details(root, "convoy.json", Side::Red);
    CHECK(has(blue.briefing, "Northern Star") && has(red.briefing, "enemy convoy") && !has(blue.briefing, "enemy convoy"));
    CHECK(details(root, "convoy.json", Side::Neutral).briefing.empty());
    CHECK(blue.date == "14 June 1985, 06:00 UTC" && blue.place == "61°00′ N, 2°54′ E");
    CHECK(blue.weather == "Day, visibility 70 %, sea state 2");
    CHECK(has(details(root, "default.json", Side::Blue).weather, "moderate rain") && details(root, "default.json", Side::Blue).date.empty());
    CHECK(degrees(-0.999, 'N', 'S') == "1°00′ S");
    CHECK(details(root, "../README.md", Side::Blue).place.empty() && details(root, "missing.json", Side::Blue).weather.empty());
    for (const auto& s : list) { CHECK(!s.contains("briefing")); CHECK(s["user"] == true || !details(root, s["file"], Side::Blue).place.empty()); }

    // The command line of the server.
    Choice choice{"convoy.json", Side::Red};
    const auto contains = [&](const char* option) {
        const auto arguments = server_arguments(choice, root);
        return std::find(arguments.begin(), arguments.end(), option) != arguments.end(); };
    CHECK(contains("--bind=127.0.0.1") && contains("--computer=on") && contains("--stop-with-input") && !contains("--debug-view"));
    const auto arguments = server_arguments(choice, root);
    CHECK(arguments[arguments.size() - 2] == "--scenario" && fs::equivalent(scenario_files::from_utf8(arguments.back()), root / "scenarios" / "convoy.json"));
    CHECK(!contains("--turns=0") && !contains("--deadline=5"));
    choice.turns = {10.0, 1440.0, DecisionWindows::Missed::Computer};
    CHECK(contains("--turns=10") && contains("--deadline=1440") && contains("--missed-deadline=computer"));
    choice.others = choice.debug_view = true;
    choice.computer = false;
    CHECK(contains("--bind=0.0.0.0") && contains("--computer=off") && contains("--debug-view"));
    choice.file = "../README.md";
    CHECK(server_arguments(choice, root).empty());
    CHECK(has(computer_text(Side::Blue), "commands RED") && has(computer_text(Side::Red), "commands BLUE") && has(computer_text(Side::Neutral), "BLUE and RED"));

    // What the server says.
    CHECK(is_ready("Coastline ready\nScenario ready: a.json\n") && is_ready("Scenario ready: a") && !is_ready("loading scenario...\nNot Scenario ready: x"));
    CHECK(has(failure("x\nFailed to create ENet server on UDP port 7777. The port may already be in use or unavailable.\n"), "already running"));
    const auto bad = failure("log\r\nFailed to load scenario JSON: unknown ship 5\r\nmore");
    CHECK(has(bad, "cannot be played: unknown ship 5\n") && !has(bad, "more"));
    CHECK(has(failure("one\nlast words\n\n"), "last words") && !has(failure(""), "last message"));
    CHECK(has(no_answer("10.0.0.5"), "10.0.0.5"));
    std::puts("start game tests passed");
}
