// GR-065: turns, their deadlines, and that they change nothing but the clock.
#include "decision_windows.hpp"
#include "game_clock.hpp"
#include "game_journal.hpp"
#include <cstdio>
#include <cstdlib>
#include <set>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Windows = DecisionWindows;
using Missed = Windows::Missed;
using Players = std::array<int, 3>; // NEUTRAL, BLUE, RED.
const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);

Windows game(Missed missed, double deadline = 5.0) {
    Windows w(Windows::Options{30.0, deadline, missed});
    w.join(Side::Blue); w.join(Side::Red);
    return w;
}
std::string told(const Windows::Messages& messages, Side side) {
    std::string all;
    for (const auto& m : messages) if (m.side == side) all += m.text + '\n';
    return all;
}
bool has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

void turns() {
    { // A live game is left alone.
        Windows w;
        w.join(Side::Blue);
        CHECK(!w.on() && !w.planning() && w.allowed(0.25, 9.0) == 0.25 && w.update(1e9, 9.0).empty());
        CHECK((w.seats({0, 0, 1}) == Players{0, 0, 1}) && w.attention(Side::Blue, "x", 5.0).empty());
        SnapshotPacket p; w.show(p, Side::Blue, 0.0);
        CHECK(p.turn == TurnPhase::Live);
    }
    { // Everybody ready: it runs at once, for exactly the time agreed.
        Windows w = game(Missed::StandingOrders);
        CHECK(w.update(100.0, 0.0).empty() && w.planning() && w.allowed(0.25, 0.0) == 0.0);
        w.ready(Side::Blue, true);
        SnapshotPacket p; w.show(p, Side::Blue, 160.0);
        CHECK(p.turn == TurnPhase::Planning && p.turn_ready && p.turn_waiting_for == 1u << 2 && p.turn_left_sec == 240.0f && p.turn_end_sec == 1800.0);
        w.ready(Side::Blue, false); w.ready(Side::Red, true);
        CHECK(w.update(160.0, 0.0).empty());
        w.ready(Side::Blue, true);
        CHECK(has(told(w.update(161.0, 0.0), Side::Red), "the game runs for up to 30 min") && !w.planning());
        CHECK(w.allowed(0.25, 1799.9) < 0.101 && w.allowed(0.25, 1800.0) == 0.0 && w.update(200.0, 1799.9).empty());
        CHECK(has(told(w.update(200.0, 1800.0), Side::Blue), "time to plan") && w.planning());
        SnapshotPacket next; w.show(next, Side::Blue, 200.0);
        CHECK(!next.turn_ready && next.turn_waiting_for == 6);
    }
    { // Missed: just below, at the deadline. Standing orders, and the side stays its player's.
        Windows w = game(Missed::StandingOrders);
        w.update(100.0, 0.0); w.ready(Side::Blue, true);
        CHECK(w.update(399.9, 0.0).empty());
        const auto messages = w.update(400.0, 0.0);
        CHECK(has(told(messages, Side::Red), "standing orders") && !has(told(messages, Side::Blue), "standing orders") && !w.planning());
        CHECK((w.seats({0, 1, 0}) == Players{0, 1, 1}));
    }
    { // The computer takes the side over until the pause or until its player is back.
        Windows w = game(Missed::Computer);
        w.update(100.0, 0.0); w.ready(Side::Blue, true);
        CHECK(has(told(w.update(400.0, 0.0), Side::Red), "computer commands"));
        CHECK((w.seats({0, 1, 0}) == Players{0, 1, 0}) && (w.seats({0, 1, 1}) == Players{0, 1, 1}) && (w.seats({0, 0, 0}) == Players{0, 1, 0}));
        w.update(500.0, 1800.0);
        CHECK((w.seats({0, 1, 0}) == Players{0, 1, 1}));
        w.update(800.0, 1800.0); // Nobody at all: the computer still plays.
        CHECK(!w.planning() && (w.seats({0, 0, 0}) == Players{1, 0, 0}));
    }
    { // Waiting: told once.
        Windows w = game(Missed::Wait);
        w.update(100.0, 0.0); w.ready(Side::Blue, true);
        CHECK(has(told(w.update(401.0, 0.0), Side::Blue), "waits until") && w.update(402.0, 0.0).empty() && w.planning());
        w.ready(Side::Red, true);
        CHECK(!w.update(1e6, 0.0).empty() && !w.planning());
    }
    { // No limit, nobody there yet, and sides that only a person can play.
        Windows w = game(Missed::StandingOrders, 0.0);
        CHECK(w.update(0.0, 0.0).empty() && w.update(1e9, 0.0).empty());
        SnapshotPacket p; w.show(p, Side::Red, 1.0); CHECK(p.turn_left_sec < 0.0f);
        Windows empty(Windows::Options{30.0, 5.0, Missed::StandingOrders}, {false, true, true});
        CHECK(empty.update(0.0, 0.0).empty() && empty.update(1e9, 0.0).empty()); // The time starts with the first player.
        empty.join(Side::Blue); empty.update(2e9, 0.0); empty.ready(Side::Blue, true);
        CHECK(empty.update(2e9 + 299.0, 0.0).empty() && !empty.update(2e9 + 300.0, 0.0).empty());
        Windows solo(Windows::Options{30.0, 5.0, Missed::StandingOrders}); // Against the computer.
        solo.join(Side::Blue); solo.join(Side::Neutral); solo.update(0.0, 0.0); solo.ready(Side::Blue, true);
        CHECK(!solo.update(1.0, 0.0).empty() && !solo.planning());
    }
    { // Something happens: a turn lasts three minutes at least, and only that side learns why.
        Windows w = game(Missed::StandingOrders);
        CHECK(w.attention(Side::Blue, "new contact", 0.0).empty());
        w.update(0.0, 0.0); w.ready(Side::Blue, true); w.ready(Side::Red, true); w.update(0.0, 0.0);
        const auto messages = w.attention(Side::Blue, "new contact X", 60.0);
        CHECK(has(told(messages, Side::Blue), "new contact X") && told(messages, Side::Red).empty());
        CHECK(w.attention(Side::Red, "another", 61.0).empty() && w.allowed(500.0, 60.0) == 120.0);
        SnapshotPacket p; w.show(p, Side::Red, 0.0); CHECK(p.turn == TurnPhase::Running && p.turn_end_sec == 180.0);
        w.update(1.0, 180.0); w.ready(Side::Blue, true); w.ready(Side::Red, true); w.update(1.0, 180.0);
        w.attention(Side::Red, "damage", 1000.0);
        CHECK(w.allowed(1.0, 1000.0) == 0.0);
    }
    { // Saved and restored, in the middle of a pause and of a turn.
        Windows w = game(Missed::Computer);
        w.update(0.0, 0.0); w.ready(Side::Blue, true);
        Windows again(Windows::load(Windows::save(w.options())));
        again.restore(nlohmann::json::parse(w.state().dump()));
        CHECK(again.state() == w.state() && again.planning() && again.update(5000.0, 0.0).empty()); // The deadline starts again.
        CHECK(!again.update(5300.0, 0.0).empty() && (again.seats({}) == Players{0, 1, 0}));
        Windows running(w.options()); running.restore(again.state());
        CHECK(!running.planning() && running.allowed(9e9, 0.0) == 1800.0 && (running.seats({}) == Players{0, 1, 0}));
        Missed m{}; CHECK(Windows::parse("wait", m) && m == Missed::Wait && !Windows::parse("nothing", m));
    }
}

void speed() {
    GameClock turns(GameClock::Kind::Turns, 30), fixed(GameClock::Kind::Fixed, 5);
    CHECK(turns.rate({0, 0, 0}) == 30 && turns.rate({0, 1, 1}) == 30);
    turns.request(Side::Blue, 2);
    CHECK(turns.rate({0, 1, 1}) == 2 && turns.rate({0, 0, 1}) == 30 && turns.rate({0, 1, 1}) == 30); // Who leaves does not slow the others.
    fixed.request(Side::Blue, 1);
    CHECK(fixed.rate({0, 0, 0}) == 5 && fixed.rate({0, 1, 0}) == 5 && fixed.wanted(Side::Blue) == 5);
    SnapshotPacket picture; picture.track_count = 1; picture.tracks[0].solution = ContactSolution::BearingOnly; picture.tracks[0].id = 9;
    SnapshotPacket nothing;
    CHECK(!turns.watch(Side::Red, nothing) && turns.rate({0, 1, 0}) == 30 && turns.watch(Side::Red, picture) && !turns.watch(Side::Red, picture)); // Also while away.
    CHECK(!fixed.watch(Side::Red, nothing) && !fixed.watch(Side::Red, picture));
}

struct Order { double at; Side side; CommandPacket packet; };
void prepare(Simulation& sim) {
    sim.use_seed(77);
    if (!sim.load_scenario((root / "tests" / "scenarios" / "russia_china.json").string().c_str(), root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
std::vector<Order> orders() {
    Simulation sim; prepare(sim);
    std::vector<Order> list;
    int n = 0;
    for (const double at : {0.0, 600.0, 1200.0}) for (const auto& e : sim.entities) {
        if (e.is_missile || !e.handles_as_ship()) continue;
        CommandPacket c{};
        c.controlled_id = e.id; c.new_course = 1; c.target_speed_kts = 12.0f + static_cast<float>(n % 9);
        c.target_heading_deg = static_cast<float>((n * 37) % 360);
        c.deploy_chaff = n % 5 == 0;
        list.push_back({at, e.side, c}); ++n;
    }
    return list;
}

// The same orders at the same game times: live, and with the clock stopped in between.
void same_battle() {
    const auto all = orders();
    CHECK(all.size() >= 6);
    const auto play = [&](bool in_turns, GameJournal* journal) {
        auto sim = std::make_unique<Simulation>(); prepare(*sim);
        ComputerPlayers computer(true);
        Windows w = in_turns ? Windows(Windows::Options{10.0, 5.0, Missed::StandingOrders}) : Windows();
        w.join(Side::Blue); w.join(Side::Red);
        double real = 0.0; size_t next = 0;
        while (sim->sim_time < 1799.9) {
            // In turns nobody is connected while time runs: orders were given in advance.
            const Players players = in_turns && !w.planning() ? Players{} : Players{0, 1, 1};
            for (; next < all.size() && all[next].at <= sim->sim_time + 1e-6 && (!in_turns || w.planning()); ++next) {
                if (journal) journal->order(all[next].side, all[next].packet);
                CHECK(sim->give_order(all[next].side, all[next].packet));
            }
            if (w.planning()) { w.ready(Side::Blue, true); w.ready(Side::Red, true); }
            w.update(real += 1.0, sim->sim_time);
            const double step = w.allowed(0.25, sim->sim_time);
            if (step <= 0.0) continue;
            const auto seats = w.seats(players);
            computer.update(*sim, seats); sim->tick(step);
            if (journal) journal->step(*sim, step, seats);
        }
        CHECK(next == all.size());
        return sim;
    };
    const auto live = play(false, nullptr);
    const auto folder = std::filesystem::temp_directory_path() / "harpoon-test-turns";
    std::filesystem::remove_all(folder); std::filesystem::create_directories(folder);
    GameJournal journal;
    GameJournal::Start start{"russia_china.json", "test", {}, 77, true};
    CHECK(journal.create(folder / "game", start));
    const auto turns = play(true, &journal);
    CHECK(live->sim_time == turns->sim_time && GameJournal::digest(*live) == GameJournal::digest(*turns));

    // The computer's look at a stopped game, the turn and what was read come back from the file.
    ComputerPlayers unused(true);
    journal.turn({{"planning", true}}); journal.read(Side::Red, 12); journal.read(Side::Red, 15);
    journal = {};
    GameJournal again; ComputerPlayers computer(true); Simulation sim; prepare(sim);
    std::string problem;
    CHECK(again.resume(folder / "game", sim, computer, problem));
    CHECK(GameJournal::digest(sim) == GameJournal::digest(*turns) && again.last_read[2] == 15 && again.last_read[1] == 0 && again.last_turn["planning"] == true);
    again = {};
    std::filesystem::remove_all(folder);

    // Orders are visible while time stands still; weapons wait.
    Simulation still; prepare(still);
    CommandPacket c = all[0].packet; c.deploy_chaff = 1; c.target_heading_deg = 123.0f;
    CHECK(still.give_order(all[0].side, c) && still.sim_time == 0.0 && still.pending_order_count() == 1);
    const auto picture = still.build_snapshot(all[0].side);
    bool shown = false;
    for (size_t i = 0; i < picture.track_count; ++i) shown |= picture.tracks[i].id == c.controlled_id && picture.tracks[i].ordered_heading_deg == 123.0f;
    CHECK(shown);
    still.tick(0.25);
    CHECK(still.pending_order_count() == 0);
}
} // namespace

int main() {
    turns(); speed(); same_battle();
    std::puts("decision windows: ok");
    return 0;
}
