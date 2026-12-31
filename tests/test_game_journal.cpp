// GR-063: a game read back from its file is the same game, and goes on as it would have.
#include "miles.hpp"
#include "saved_games.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);

struct Table {
    Simulation sim;
    ComputerPlayers computer{true};
    GameJournal journal;
    std::vector<std::string> events;

    void load(const GameJournal::Start& start) {
        sim.use_seed(start.seed);
        CHECK(miles::load_json(sim, start.scenario, root));
        sim.event_log.clear();
    }
    // One step, as the server takes it.
    void step(double seconds, const std::array<int, 3>& players) {
        computer.update(sim, players);
        sim.tick(seconds);
        journal.step(sim, seconds, players);
        events.insert(events.end(), sim.event_log.begin(), sim.event_log.end());
        sim.event_log.clear();
    }
    template <class Packet> void send(Side side, const Packet& packet) {
        journal.order(side, packet);
        if constexpr (std::is_same_v<Packet, CommandPacket>) CHECK(sim.give_order(side, packet));
        else if constexpr (std::is_same_v<Packet, RoutePacket>) CHECK(sim.order_route(side, packet));
        else sim.order_strategy(side, packet);
    }
    uint32_t first(Side side) const { for (const auto& e : sim.entities) if (e.side == side) return e.id; return 0; }
};

// Uneven steps, as from a real clock. RED's player leaves half-way and the computer takes over.
void play(Table& t, int from, int to) {
    for (int i = from; i < to; ++i) {
        if (i == 100) {
            CommandPacket order{};
            order.controlled_id = t.first(Side::Blue); order.new_course = 1; order.target_heading_deg = 200.0f; order.target_speed_kts = 15.0f;
            t.send(Side::Blue, order);
        }
        if (i == 150) {
            RoutePacket route{};
            route.controlled_id = t.first(Side::Red); route.count = 1; to_east(route.lon[0]) = 30.0f; to_north(route.lat[0]) = -12.5f;
            t.send(Side::Red, route);
        }
        if (i == 160) {
            StrategyPacket order{};
            std::snprintf(order.name, sizeof(order.name), "Patrol");
            order.mission = NEW_MISSION;
            t.send(Side::Blue, order);
        }
        if (i == 200) { t.journal.notice(Side::Blue, "TIME: back to real time"); t.sim.queue_side_event(Side::Blue, "TIME: back to real time"); }
        t.step(0.9 + 0.1 * (i % 3), {0, 1, i < 1000 ? 1 : 0});
    }
}
std::string text_of(const std::filesystem::path& path) { std::ifstream in(path, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
void put(const std::filesystem::path& path, const std::string& text) { std::ofstream(path, std::ios::binary | std::ios::trunc) << text; }
bool resumes(const std::filesystem::path& path, std::string& problem) {
    GameJournal::Start start;
    if (!GameJournal::read_start(path, start, problem)) return false;
    Table t;
    t.load(start);
    return t.journal.resume(path, t.sim, t.computer, problem);
}
} // namespace

int main() {
    const auto folder = std::filesystem::temp_directory_path() / "harpoon-journal-test";
    std::filesystem::create_directories(folder);
    const auto file = folder / "game.hgame", other = folder / "other.hgame";
    constexpr int STOP = 2000, END = 3500;

    GameJournal::Start start{"russia_china.json", "test", {}, 18446744073709551615ull, true};
    std::ifstream(root / "tests" / "scenarios" / "russia_china.json") >> start.scenario;
    Table whole;
    whole.load(start);
    CHECK(whole.journal.create(file, start));
    play(whole, 0, STOP);
    const std::string saved = text_of(file);
    const uint64_t at_stop = GameJournal::digest(whole.sim);
    const size_t events_at_stop = whole.events.size();
    play(whole, STOP, END);
    CHECK(whole.events.size() > events_at_stop + 20);

    { // The server stopped in the middle of a line.
        put(other, saved + "[\"step\",0.2");
        std::string problem;
        GameJournal::Start read;
        CHECK(GameJournal::read_start(other, read, problem) && read.seed == start.seed && read.scenario_file == start.scenario_file);
        Table again;
        again.load(read);
        std::vector<std::string> replayed;
        CHECK(again.journal.resume(other, again.sim, again.computer, problem, [&](const Simulation& sim) {
            replayed.insert(replayed.end(), sim.event_log.begin(), sim.event_log.end()); }));
        CHECK(text_of(other) == saved && GameJournal::digest(again.sim) == at_stop);
        CHECK(replayed == std::vector<std::string>(whole.events.begin(), whole.events.begin() + static_cast<std::ptrdiff_t>(events_at_stop)));
        // Unread messages are still there, with the same numbers.
        const auto &before = whole.sim.events_for_side(Side::Blue), &now = again.sim.events_for_side(Side::Blue);
        CHECK(!now.empty() && before.back().sequence >= now.back().sequence);
        play(again, STOP, END);
        CHECK(again.events == std::vector<std::string>(whole.events.begin() + static_cast<std::ptrdiff_t>(events_at_stop), whole.events.end()));
        CHECK(GameJournal::digest(again.sim) == GameJournal::digest(whole.sim));
    }
    { // Orders that have come in but not been carried out are kept.
        CommandPacket order{};
        order.controlled_id = whole.first(Side::Blue);
        order.deploy_chaff = 1; // The rest is done at once.
        whole.send(Side::Blue, order);
        Table again;
        again.load(start);
        std::string problem;
        CHECK(again.journal.resume(file, again.sim, again.computer, problem) && again.sim.pending_order_count() == 1);
    }
    { // As the start window lists it.
        const auto shown = saved_games::read(file);
        CHECK(shown.problem.empty() && !shown.title.empty() && !shown.turns && shown.game_sec > 0.0 && shown.game_sec <= whole.sim.sim_time && shown.game_sec > whole.sim.sim_time - 60.0);
        auto older = saved;
        older.replace(older.find("\"protocol\":"), 12, "\"protocol\":1");
        put(other, older);
        const auto old = saved_games::read(other);
        CHECK(old.problem.find("another version") != std::string::npos && old.title == shown.title);
        CHECK(saved_games::duration(30) == "less than a minute" && saved_games::duration(3700) == "1 h 1 min");
    }
    std::string problem;
    { // Something changed: refused, and the file is left alone.
        std::string changed = saved;
        const auto at = changed.find("\"step\",", changed.size() / 3);
        changed.replace(changed.find("0.9", at), 3, "0.8");
        put(other, changed);
        CHECK(!resumes(other, problem) && problem.find("comes out differently") != std::string::npos && text_of(other) == changed);
    }
    put(other, saved + "[\"order\",1,3,\"00\"]\n");
    CHECK(!resumes(other, problem) && problem.find("wrong size") != std::string::npos);
    put(other, "hello\n");
    CHECK(!resumes(other, problem) && problem.find("not a saved game") != std::string::npos);
    CHECK(!resumes(folder / "missing", problem));
    whole.journal = {}; // Windows does not delete open files.
    std::filesystem::remove_all(folder);
    std::puts("game journal: ok");
    return 0;
}
