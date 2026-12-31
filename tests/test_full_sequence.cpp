// #16: whole battles, watched from the inside. The order of play within each step, what each
// side is told, and that a battle comes out the same when it is saved or played in turns.
#include "miles.hpp"
#include "decision_windows.hpp"
#include "game_journal.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <tuple>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
#define FAIL(...) do { std::fprintf(stderr, "line %d: ", __LINE__); std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); std::exit(1); } while (0)

namespace {
const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);
constexpr Side SIDES[] = {Side::Neutral, Side::Blue, Side::Red};
using Seats = std::array<int, 3>;

void load(Simulation& sim, const std::string& battle) {
    sim.use_seed(16);
    auto file = root / "scenarios" / (battle + ".json");
    if (!std::filesystem::exists(file)) file = root / "tests" / "scenarios" / (battle + ".json");
    if (!miles::load(sim, file.string().c_str(), root)) FAIL("%s", sim.load_error.c_str());
}
const std::map<uint32_t, SideContact>& contacts(const Simulation& sim, Side side) {
    return side == Side::Blue ? sim.blue_contacts : side == Side::Red ? sim.red_contacts : sim.neutral_contacts;
}

// Listens to every phase of every step.
struct Watcher {
    Simulation& sim;
    std::set<uint32_t> weapons;                          // Seen in flight already.
    std::map<Side, std::set<uint32_t>> known;            // Contacts when the step began.
    std::map<std::tuple<uint32_t, int, uint32_t>, double> looked; // Observer, radar, target: last time.
    size_t logged = 0;
    double time = 0.0;
    int phase = -1, planned = 0, reactions = 0, hits = 0, scans = 0;

    explicit Watcher(Simulation& s) : sim(s) { sim.on_phase = [this](TickPhase next) { begins(next); }; }
    ~Watcher() { sim.on_phase = nullptr; }

    void begins(TickPhase next) {
        CHECK(static_cast<int>(next) == phase + 1); // Always all of them, in the same order.
        if (next == TickPhase::Clock) time = sim.sim_time;
        else CHECK(sim.sim_time > time);            // One moment for the whole step.
        ended();
        phase = static_cast<int>(next);
        if (next == TickPhase::Clock) for (const Side side : SIDES) { known[side].clear(); for (const auto& [id, c] : contacts(sim, side)) known[side].insert(id); }
    }
    // What the phase before has done.
    void ended() {
        const auto was = static_cast<TickPhase>(phase);
        for (; logged < sim.event_log.size(); ++logged)
            if (const auto& line = sim.event_log[logged]; line.find("] IMPACT: ") != std::string::npos && line.find(" hit #") != std::string::npos) {
                // Ships run into each other or aground as they move (GR-035), and flood from it.
                bool accident = false;
                for (const char* cause : {"Collision ", "Grounding ", "Flooding "}) accident |= line.find(std::string("] IMPACT: ") + cause) != std::string::npos;
                if (accident && was < TickPhase::DetectionAndContacts) continue;
                ++hits; // Weapons: never while units move or look.
                if (was < TickPhase::PlannedActions || was == TickPhase::DetectionAndContacts) FAIL("hit in the wrong phase: %s", line.c_str());
            }
        for (const auto& e : sim.entities) {
            if (!e.is_missile || !weapons.insert(e.id).second) continue;
            const uint32_t target = e.target_id;
            if (was == TickPhase::PlannedActions) {
                ++planned; // Ordered: only at what was known before this step.
                if (target && !known[e.side].contains(target)) FAIL("T+%.2f %s was ordered at a contact found in the same step", sim.sim_time, e.name);
            } else if (was == TickPhase::ReactionActions) {
                ++reactions; // On its own: only at what is known by now.
                if (target && !contacts(sim, e.side).contains(target)) FAIL("T+%.2f %s was fired at something its side does not know", sim.sim_time, e.name);
            } else CHECK(was == TickPhase::WeaponResolution); // Torpedoes released by a rocket, and close defence.
        }
        if (was == TickPhase::DetectionAndContacts) observations();
        else for (const Side side : SIDES) if (was < TickPhase::DetectionAndContacts && was != TickPhase::Clock && phase >= 0)
            for (const auto& [id, c] : contacts(sim, side)) if (!known[side].contains(id)) FAIL("T+%.2f a contact appeared outside detection", sim.sim_time);
    }
    // Each radar looks when it is due, and once.
    void observations() {
        for (const auto& [side, observers] : sim.platform_contacts) for (const auto& [observer, targets] : observers) for (const auto& [target, record] : targets) {
            std::set<std::tuple<int, double>> once;
            for (const auto& o : record.radar_observations) {
                CHECK(o.time_sec <= sim.sim_time && o.observer_id == observer);
                CHECK(once.insert({o.sensor_id, o.time_sec}).second);
                double& last = looked.try_emplace({observer, o.sensor_id, target}, -1.0).first->second;
                if (o.time_sec == last) continue;
                CHECK(o.time_sec == sim.sim_time && o.time_sec > last); // New ones are from now.
                const auto ship = std::find_if(sim.entities.begin(), sim.entities.end(), [&, id = observer](const Entity& e) { return e.id == id; });
                CHECK(ship != sim.entities.end());
                CHECK(std::any_of(ship->radars.begin(), ship->radars.end(), [&](const auto& r) { return r.sensor_id == o.sensor_id && r.scan_due && r.active_emitting; }));
                last = o.time_sec; ++scans;
            }
        }
    }
    void step_done() { ended(); CHECK(phase == static_cast<int>(TickPhase::WeaponResolution)); phase = -1; }
};

// Nothing in what a client gets tells more than its side has worked out.
struct Privacy {
    std::map<Side, uint64_t> read;
    std::map<uint64_t, std::pair<Side, uint32_t>> handles; // One for each side and target.
    int checked = 0;

    void look(const Simulation& sim, bool pictures) {
        for (const Side side : SIDES) {
            std::set<std::string> secret;
            std::set<std::string> open;
            for (const auto& e : sim.entities) {
                if (e.is_missile || std::strlen(e.name) < 5) continue;
                const auto held = contacts(sim, side).find(e.id);
                const bool told = e.side == side || (held != contacts(sim, side).end() && held->second.platform_identified) || named[side].contains(e.id);
                if (told) { named[side].insert(e.id); open.insert(e.name); } else secret.insert(e.name);
            }
            for (const auto& name : open) secret.erase(name);
            const auto clean = [&](const char* what, std::string_view text) {
                for (const auto& name : secret) if (text.find(name) != std::string_view::npos) FAIL("T+%.1f %s for %s names %s: %.*s", sim.sim_time, what, player_side_name(side), name.c_str(), static_cast<int>(std::min<size_t>(text.size(), 200)), text.data());
            };
            for (const auto& e : sim.events_for_side(side)) if (e.sequence > read[side]) { read[side] = e.sequence; clean("a message", e.text); }
            if (!pictures) continue;
            auto picture = sim.build_snapshot(side);
            CHECK(snapshot_matches_viewer(picture, side));
            for (size_t i = 0; i < picture.track_count; ++i) {
                auto& t = picture.tracks[i];
                if (t.solution == ContactSolution::Exact) continue;
                CHECK(t.id >> 32); // Not an entity number.
                for (const auto& [id, c] : contacts(sim, side)) if (c.public_handle == t.id) {
                    const auto [seen, fresh] = handles.try_emplace(t.id, side, id);
                    CHECK(fresh || seen->second == std::pair(side, id));
                    // A contact may name itself, by radio or transponder (GR-102, GR-103): just what was received, and nowhere else.
                    CHECK(c.claim.words == t.claim && c.signal.words == t.signal && (c.signal.words.empty() || (c.signal.sec >= 0.0 && t.has_transponder)));
                    std::memset(t.claim, 0, sizeof(t.claim)); std::memset(t.signal, 0, sizeof(t.signal));
                }
            }
            const auto bytes = encode_snapshot(picture);
            CHECK(!bytes.empty());
            clean("the picture", {reinterpret_cast<const char*>(bytes.data()), bytes.size()});
            ++checked;
        }
    }
private:
    std::map<Side, std::set<uint32_t>> named;
};

struct Result { std::vector<std::string> events; uint64_t digest = 0; };

// RED has a player, who turns a little now and then and fires at the first contact with a
// position. The computer plays BLUE.
struct Orders {
    double next = 300.0;
    template <class Give> void give(const Simulation& sim, Give&& send) {
        if (sim.sim_time + 1e-6 < next) return;
        next += 600.0;
        for (const Side side : {Side::Red}) {
            const auto picture = sim.build_snapshot(side);
            uint64_t target = 0;
            for (size_t i = 0; i < picture.track_count && !target; ++i)
                if (picture.tracks[i].solution != ContactSolution::Exact && picture.tracks[i].solution != ContactSolution::BearingOnly && !picture.tracks[i].is_missile) target = picture.tracks[i].id;
            for (size_t i = 0; i < picture.track_count; ++i) {
                const auto& t = picture.tracks[i];
                if (t.solution != ContactSolution::Exact || t.is_missile || t.is_aircraft || t.is_base) continue;
                CommandPacket c{};
                c.controlled_id = static_cast<uint32_t>(t.id); c.target_speed_kts = t.ordered_speed_kts; c.new_course = 1;
                c.target_heading_deg = std::fmod(t.heading_deg + 5.0f, 360.0f);
                c.fire_missile = target != 0; c.target_contact_handle = target;
                send(side, c);
            }
        }
    }
};

constexpr double STEP = 0.5;

Result play(const std::string& battle, double seconds, GameJournal* journal, bool in_turns, bool watched) {
    Simulation sim; miles::map = {}; load(sim, battle);
    ComputerPlayers computer(true);
    DecisionWindows windows = in_turns ? DecisionWindows(DecisionWindows::Options{10.0, 5.0, DecisionWindows::Missed::StandingOrders}) : DecisionWindows();
    windows.join(Side::Red);
    std::optional<Watcher> watcher;
    if (watched) watcher.emplace(sim);
    Privacy privacy; Orders orders; Result result;
    double real = 0.0;
    int step = 0;
    while (sim.sim_time < seconds - 1e-6) {
        if (windows.planning()) windows.ready(Side::Red, true);
        windows.update(real += 1.0, sim.sim_time);
        orders.give(sim, [&](Side side, const CommandPacket& c) { if (journal) journal->order(side, c); CHECK(sim.give_order(side, c)); });
        const double dt = windows.allowed(STEP, sim.sim_time);
        if (dt <= 0.0) continue;
        const Seats seats = windows.seats(in_turns ? Seats{} : Seats{0, 0, 1}); // In turns nobody stays.
        computer.update(sim, seats);
        sim.tick(dt);
        if (watcher) watcher->step_done();
        if (journal) journal->step(sim, dt, seats);
        if (watched) privacy.look(sim, ++step % 40 == 0);
    }
    if (watcher) {
        std::printf("%s: %d ordered shots, %d reactions, %d hits, %d radar observations, %d pictures\n", battle.c_str(),
            watcher->planned, watcher->reactions, watcher->hits, watcher->scans, privacy.checked);
        CHECK(privacy.checked > 100);
        if (battle == "russia_china") CHECK(watcher->planned > 0 && watcher->reactions > 0 && watcher->hits > 0);
        if (battle == "convoy") CHECK(watcher->reactions > 0 && watcher->hits > 0 && watcher->scans > 1000);
    }
    result.events = sim.event_log; result.digest = GameJournal::digest(sim);
    return result;
}

// Whatever a client sends, it must not touch another side's units or stop the game.
void hostile_clients() {
    Simulation sim; miles::map = {}; load(sim, "russia_china");
    ComputerPlayers computer(true);
    for (int i = 0; i < 600; ++i) { computer.update(sim, {0, 1, 1}); sim.tick(1.0); }
    std::mt19937 random(16);
    const auto orders_of = [&](Side side) {
        std::vector<std::tuple<uint32_t, std::optional<double>, std::optional<double>, size_t, bool>> all;
        for (const auto& e : sim.entities) if (e.side == side && !e.is_missile) all.emplace_back(e.id, e.ordered_heading_deg, e.ordered_speed_kts, e.route.size(), e.computer_commanded);
        return all;
    };
    const auto before = orders_of(Side::Red);
    const auto garble = [&](auto& packet, size_t from) { auto* bytes = reinterpret_cast<unsigned char*>(&packet); for (size_t i = from; i < sizeof(packet); ++i) if (random() % 4 == 0) bytes[i] = static_cast<unsigned char>(random()); };
    for (int i = 0; i < 4000; ++i) {
        CommandPacket c{}; garble(c, 5); c.controlled_id = sim.entities[random() % sim.entities.size()].id; c.protocol_version = NETWORK_PROTOCOL_VERSION; c.type = PacketType::CommandOrder;
        c.torpedo_id = 0;
        if (i % 2) { c.target_heading_deg = static_cast<float>(random() % 360); c.target_speed_kts = static_cast<float>(random() % 30); }
        sim.give_order(Side::Blue, c);
        RoutePacket r{}; garble(r, 1); r.controlled_id = c.controlled_id; r.protocol_version = NETWORK_PROTOCOL_VERSION; sim.give_route(Side::Blue, r);
        StrategyPacket s{}; garble(s, 1); s.unit = c.controlled_id; s.protocol_version = NETWORK_PROTOCOL_VERSION; sim.give_strategy(Side::Blue, s);
    }
    CHECK(before == orders_of(Side::Red));
    for (int i = 0; i < 120; ++i) sim.tick(1.0);
    for (const auto& e : sim.entities) CHECK(std::isfinite(east(e.lon)) && std::isfinite(north(e.lat)) && std::isfinite(e.heading_deg) && std::isfinite(e.speed_kts));
    for (const Side side : SIDES) CHECK(!encode_snapshot(sim.build_snapshot(side)).empty());
}
} // namespace

int main(int argc, char** argv) {
    const std::string battle = argc > 1 ? argv[1] : "russia_china";
    const double seconds = battle == "two_carriers" ? 1800.0 : 7200.0;
    const auto folder = std::filesystem::temp_directory_path() / ("harpoon-test-sequence-" + battle);
    std::filesystem::remove_all(folder); std::filesystem::create_directories(folder);
    const auto file = folder / "game";

    GameJournal journal;
    CHECK(journal.create(file, {battle + ".json", "test", {}, 16, true}));
    const Result live = play(battle, seconds, &journal, false, true);
    journal = {};
    CHECK(live.events.size() > 20);

    // Restarted from its file: the same events in the same order, and the same end.
    Result again;
    { Simulation sim; miles::map = {}; load(sim, battle); ComputerPlayers computer(true); GameJournal saved; std::string problem;
      if (!saved.resume(file, sim, computer, problem, [&](const Simulation& at) { again.events.insert(again.events.end(), at.event_log.begin(), at.event_log.end()); })) FAIL("%s", problem.c_str());
      again.digest = GameJournal::digest(sim); }
    CHECK(again.digest == live.digest && again.events == live.events);

    // In turns, with nobody there while time runs.
    const Result turns = play(battle, seconds, nullptr, true, false);
    CHECK(turns.digest == live.digest && turns.events == live.events);
    std::filesystem::remove_all(folder);
    if (battle == "russia_china") hostile_clients();
    std::printf("full sequence %s: ok\n", battle.c_str());
    return 0;
}
