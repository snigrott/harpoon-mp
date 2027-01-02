#include "settings_changes.hpp"
#include "server_settings.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace server_config;
#define CHECK(x) do { if (!(x)) { std::cerr << "CHECK " << __LINE__ << ": " << #x << '\n'; std::abort(); } } while (false)

template<class F> void rejects(F f) {
    bool failed = false;
    try { f(); } catch (const std::exception&) { failed = true; }
    CHECK(failed);
}
void write(const fs::path& file, const std::string& contents) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file); out << contents; CHECK(out.good());
}

int main() {
    {
        const nlohmann::json before = {{"game",{{"seed",123},{"computer",true}}},{"other",4}};
        auto after = before; after["game"]["seed"] = nullptr;
        const auto delta = settings_changes(before,after);
        const nlohmann::json wanted = {{"game",{{"seed",nullptr}}}};
        CHECK(delta == wanted);
        auto merged = before; server_config::overlay(merged,delta);
        CHECK(merged == after);
        CHECK(settings_changes(before,before).empty());
    }

    const fs::path source = HARPOON_SOURCE_DIR;
    const auto root = fs::temp_directory_path() / ("harpoon-server-config-" + std::to_string(std::random_device{}()));
    fs::create_directories(root / "config");
    struct Clean { fs::path root; ~Clean() { std::error_code ec; fs::remove_all(root, ec); } } clean{root};
    fs::copy_file(source / "config/server.json", root / "config/server.json");
    player_folder::elsewhere() = root / "personal";
    auto d = load(root);
    CHECK(d.overrides.empty());
    CHECK(d.settings.computer && !d.settings.seed && d.settings.time_rate == 0);
    CHECK(d.settings.logs == root / "logs" && d.settings.games == root / "personal/games");
    CHECK(d.settings.console_mode == ConsoleMode::Status);
    CHECK(d.settings.turns.game_min == 0 && d.settings.turns.deadline_min == 5);
    auto a = save(root, {{"game", {{"seed", std::numeric_limits<uint64_t>::max()}, {"scenario", "scenarios/a.json"}, {"time_rate", 30}}}, {"paths", {{"logs", "other/logs"}}}});
    CHECK(a.settings.seed == std::numeric_limits<uint64_t>::max());
    CHECK(a.settings.scenario == root / "scenarios/a.json");
    CHECK(a.settings.logs == root / "other/logs");
    CHECK(load(root).effective == a.effective);
    auto b = save(root, {{"game", {{"seed", nullptr}, {"scenario", nullptr}, {"random_hunt", "patrol"}, {"turns", {{"game_min", 3}}}}}});
    CHECK(!b.settings.seed && b.settings.hunt == scenario_hunt::Task::Patrol);
    CHECK(b.settings.turns.game_min == 3 && b.settings.turns.deadline_min == 5);
    CHECK(b.settings.time_rate == 30 && b.settings.logs == root / "other/logs");
    const auto explicit_path = root / "alternate.json";
    rejects([&] { load(root, "alternate.json"); });
    auto e = save(root, {{"game", {{"computer", false}}}}, "alternate.json");
    CHECK(!e.settings.computer && !e.settings.hunt && e.settings.logs == root / "logs");
    CHECK(load(root, explicit_path).effective == e.effective);
    CHECK(load(root).effective == b.effective);
    for (const auto& bad : std::vector<Json>{
            {{"port", 1234}}, {{"schema_version", 2}}, {{"game", {{"time_rate", 31}}}},
            {{"game", {{"seed", -1}}}}, {{"game", {{"seed", 1.5}}}}, {{"game", {{"computer", 1}}}},
            {{"game", {{"scenario", "a.json"}}}}, {{"game", {{"turns", {{"game_min", 2}}}}}},
            {{"game", {{"turns", {{"deadline_min", -1}}}}}}, {{"game", {{"time_limit_min", .5}}}},
            {{"console", {{"mode", "unknown"}}}}, {{"paths", {{"logs", nullptr}}}},
            {{"logging", {{"bogus", true}}}}, {{"lifecycle", {{"idle_seconds", -1}}}}}) {
        rejects([&] { save(root, bad); });
        CHECK(load(root).effective == b.effective);
    }
    rejects([&] { save(root, Json::object(), "config/server.json"); });
    write(explicit_path, "{\"game\":{\"computer\":true,\"computer\":false}}");
    rejects([&] { load(root, explicit_path); });
    rejects([&] { save(root, Json::object(), explicit_path); });
    std::ifstream in(explicit_path);
    std::string before((std::istreambuf_iterator<char>(in)), {});
    CHECK(before == "{\"game\":{\"computer\":true,\"computer\":false}}");
    in.close();
    write(explicit_path, "{\"game\":{\"time_rate\":99}}");
    rejects([&] { save(root, {{"game", {{"time_rate", 1}}}}, explicit_path); });
    write(explicit_path, "{broken");
    rejects([&] { save(root, Json::object(), explicit_path); });
    std::cout << "server configuration checks passed\n";
}
