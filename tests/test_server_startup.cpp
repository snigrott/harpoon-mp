#include "../server/startup.hpp"
#include <iostream>
#include <limits>

using namespace server_startup;
#define CHECK(x) do { if (!(x)) { std::cerr << "CHECK " << __LINE__ << ": " << #x << '\n'; std::abort(); } } while (false)
template<class F> void rejects(F f) { bool failed = false; try { f(); } catch(const std::exception&) { failed = true; } CHECK(failed); }

int main() {
    const fs::path root = HARPOON_SOURCE_DIR;
    const auto defaults = server_config::parse(server_config::shipped_file(root));
    auto config = defaults;
    server_config::overlay(config, {{"game", {{"resume", "player/games/save.hgame"}, {"seed", 9}, {"computer", false}, {"time_rate", 5}, {"turns", {{"game_min", 10}}}}}, {"console", {{"color", "never"}}}});
    auto args = parse({"--scenario", "scenarios/a.json", "--computer=on", "--seed=18446744073709551615", "--time-rate=30", "--deadline=0", "--port=28151", "--bind=127.0.0.1", "--lobby", "--debug-view-remote", "--data-root=/data", "--config=custom.json", "--stop-with-input"});
    auto s = apply(root, config, args);
    CHECK(s.resume.empty() && s.scenario == fs::path("scenarios/a.json") && !s.hunt);
    CHECK(s.seed == std::numeric_limits<uint64_t>::max() && s.computer);
    CHECK(s.time_rate == 30 && s.turns.game_min == 10 && s.turns.deadline_min == 0);
    CHECK(s.color == server_config::Color::Never && s.debug_view == server_config::DebugView::Remote);
    CHECK(s.stop_with_input && args.port == 28151 && args.lobby.value_or(false) && args.bind == "127.0.0.1");
    CHECK(args.config == "custom.json" && args.data_root == fs::path("/data"));
    CHECK(!apply(root, config, parse({})).resume.empty());
    rejects([&]{ apply(root, config, parse({"--seed=1"})); });
    rejects([&]{ apply(root, defaults, parse({"--deadline=7"})); });
    rejects([&]{ apply(root, defaults, parse({"--resume=save.hgame","--turns=3"})); });
    CHECK(apply(root, defaults, parse({"--random-hunt"})).hunt == scenario_hunt::Task::Any);
    CHECK(apply(root, defaults, parse({"--random-hunt=convoy"})).hunt == scenario_hunt::Task::Convoy);
    const auto local = parse({"--no-lobby","--live","--no-debug-view","--scenario-time-limit","--scenario=x.json"});
    CHECK(local.lobby.has_value() && !*local.lobby);
    const auto localSettings = apply(root,config,local);
    CHECK(!localSettings.turns.on() && localSettings.debug_view == server_config::DebugView::Off && localSettings.time_limit_min == 0);
    rejects([&]{ apply(root, defaults, parse({"--resume=save.hgame","--live"})); });
    rejects([&]{ apply(root, defaults, parse({"--live","--deadline=5"})); });
    CHECK(apply(root, defaults, parse({"--color=always","--debug-view"})).debug_view == server_config::DebugView::Local);
    CHECK(apply(root, defaults, parse({"--debug-view-remote","--debug-view"})).debug_view == server_config::DebugView::Remote);
    CHECK(parse({"--help"}).help && parse({"--version"}).version && parse({"--start-window"}).start_window);
    CHECK(parse({"--check-config","--config","file.json"}).check);
    for (const auto& bad : std::vector<std::vector<std::string>>{
            {"--seed=-1"}, {"--seed=18446744073709551616"}, {"--time-rate=4294967297"}, {"--time-rate=0"},
            {"--turns=2"}, {"--deadline=nan"}, {"--time-limit=0"}, {"--missed-deadline=bad"},
            {"--port=65536"}, {"--random-hunt=bad"}, {"--resume=a","--scenario=b"}, {"--random-hunt","b"},
            {"--help","--check-config"}, {"--scenario"}, {"--config="}, {"--config"}, {"--unknown"}})
        rejects([&]{parse(bad);});
    auto resumed = apply(root, config, parse({}));
    resumed.time_limit_min = 40; resumed.style_blue = "bold";
    const auto overrides = apply_saved(resumed, {{"time", {{"duration_min", nullptr}}}}, 1, true, nullptr, 0);
    CHECK(!resumed.turns.on() && resumed.seed == 1 && resumed.computer && resumed.time_rate == 0);
    CHECK(resumed.style_blue.empty() && resumed.time_limit_min == 0 && overrides.size() == 6);
    rejects([&]{ apply_saved(resumed, Json::object(), 1, true, nullptr, 31); });
    rejects([&]{ apply_saved(resumed, Json::object(), 1, true, {{"game_min", 1}, {"deadline_min", 5}, {"missed", "wait"}}, 0); });
    std::cout << "server startup parser checks passed\n";
}
