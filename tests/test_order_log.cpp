// GR-066: every order of a player is written down, with what became of it, for their side alone.
#include "miles.hpp"
#include "game_journal.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using order_log::Record;
using order_log::Status;
const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);

void load(Simulation& sim, const char* scenario) {
    sim.use_seed(5);
    if (!miles::load(sim, (root / "tests" / "scenarios" / scenario).string().c_str(), root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity& ship_of(Simulation& sim, Side side) { for (auto& e : sim.entities) if (e.side == side && e.handles_as_ship() && !e.is_submarine) return e; std::exit(2); }
Record last(const Simulation& sim, Side side) { const auto all = sim.player_orders.since(side, 0); CHECK(!all.empty()); return all.back(); }
CommandPacket keep(const Entity& e) {
    CommandPacket c{};
    c.controlled_id = e.id; c.target_heading_deg = static_cast<float>(e.heading_deg); c.target_speed_kts = static_cast<float>(e.speed_kts);
    return c;
}
bool has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

void results() {
    Simulation sim; miles::map = {}; load(sim, "russia_china.json");
    Entity& ship = ship_of(sim, Side::Blue);
    CommandPacket c = keep(ship);
    c.new_course = 1; c.target_heading_deg = 77.0f; c.target_speed_kts = 11.0f;
    CHECK(sim.give_order(Side::Blue, c));
    Record r = last(sim, Side::Blue);
    CHECK(r.id == 1 && r.unit == ship.name && r.order == "Course 077°, Speed 11 kt" && r.status == Status::Done && r.given_sec == 0.0);
    CHECK(sim.player_orders.since(Side::Red, 0).empty() && sim.player_orders.since(Side::Neutral, 0).empty()); // Nobody else hears of it.

    // Weapons and decoys wait for the next step.
    const auto before = sim.player_orders.revision(Side::Blue);
    c.deploy_chaff = 1; sim.give_order(Side::Blue, c);
    CHECK(last(sim, Side::Blue).status == Status::Waiting && last(sim, Side::Blue).order == "Chaff");
    sim.tick(0.25);
    CHECK(last(sim, Side::Blue).status == Status::Done && sim.player_orders.since(Side::Blue, before).size() == 1); // Sent once, as it is now.
    c.deploy_chaff = 0; c.fire_missile = 1; c.target_contact_handle = 424242;
    sim.give_order(Side::Blue, c); sim.tick(0.25);
    r = last(sim, Side::Blue);
    CHECK(r.id == 3 && r.status == Status::Refused && r.result == "unavailable contact" && has(r.order, "Fire "));

    // Refused at once, with the unit's own answer.
    ship.damage.bridge_out = true;
    RoutePacket route{}; route.controlled_id = ship.id; route.count = 1; to_east(route.lon[0]) = 5.0f;
    CHECK(!sim.give_route(Side::Blue, route));
    r = last(sim, Side::Blue);
    CHECK(r.order == "Route of 1 point" && r.status == Status::Refused && has(r.result, "bridge is out of action") && !has(r.result, "[BLUE]"));
    ship.damage.bridge_out = false;
    CHECK(sim.give_route(Side::Blue, route) && last(sim, Side::Blue).status == Status::Done);

    // Another side's unit: refused in the same words as one that is gone, without its name.
    Entity& enemy = ship_of(sim, Side::Red);
    const double course = enemy.ordered_heading_deg.value_or(enemy.heading_deg);
    sim.give_order(Side::Blue, keep(enemy)); const Record foreign = last(sim, Side::Blue);
    CommandPacket none = keep(enemy); none.controlled_id = 99999; sim.give_order(Side::Blue, none); const Record gone = last(sim, Side::Blue);
    CHECK(foreign.status == Status::Refused && foreign.unit == gone.unit && foreign.result == gone.result && enemy.ordered_heading_deg.value_or(enemy.heading_deg) == course);

    StrategyPacket mission{}; mission.mission = NEW_MISSION; std::snprintf(mission.name, sizeof(mission.name), "Screen");
    CHECK(sim.give_strategy(Side::Blue, mission) && last(sim, Side::Blue).order == "Orders for a new mission");
    mission = {}; mission.order = MissionOrder::Assign; mission.mission = 1; mission.unit = ship.id;
    CHECK(sim.give_strategy(Side::Blue, mission) && last(sim, Side::Blue).order == "Join mission Screen" && last(sim, Side::Blue).unit == ship.name);
    CommandPacket rules{}; rules.doctrine_scope = DoctrineScope::Side;
    sim.give_order(Side::Blue, rules); CHECK(last(sim, Side::Blue).order == "Rules of engagement for the side" && last(sim, Side::Blue).status == Status::Done);

    // The computer's own orders are not a player's, and an old list is cut short.
    const auto count = last(sim, Side::Blue).id;
    CHECK(sim.queue_command(Side::Blue, keep(ship))); sim.tick(0.25);
    CHECK(last(sim, Side::Blue).id == count);
    for (size_t i = 0; i < order_log::Log::LIMIT + 5; ++i) sim.give_order(Side::Blue, keep(ship));
    CHECK(sim.player_orders.since(Side::Blue, 0).size() == order_log::Log::LIMIT && last(sim, Side::Blue).id == count + order_log::Log::LIMIT + 5 && last(sim, Side::Blue).order == "Carry on");
}

void aircraft() {
    Simulation sim; miles::map = {}; load(sim, "two_carriers.json");
    const auto picture = sim.build_snapshot(Side::Blue);
    CHECK(!picture.aircraft.empty());
    CommandPacket c{}; c.controlled_id = picture.aircraft[0].id; c.air_order = AirOrder::Launch;
    CHECK(sim.give_order(Side::Blue, c));
    const Record r = last(sim, Side::Blue);
    CHECK(r.unit == picture.aircraft[0].name && r.order == "Launch" && r.status == Status::Done && (has(r.result, "launch")));
}

void saved() {
    const auto folder = std::filesystem::temp_directory_path() / "harpoon-test-orders";
    std::filesystem::remove_all(folder); std::filesystem::create_directories(folder);
    std::vector<Record> first;
    {
        Simulation sim; miles::map = {}; load(sim, "russia_china.json");
        ComputerPlayers computer(true); GameJournal journal;
        CHECK(journal.create(folder / "game", {"russia_china.json", "test", {}, 5, true}));
        const std::array<int, 3> players{0, 1, 0};
        for (int i = 0; i < 200; ++i) {
            if (i % 50 == 0) {
                CommandPacket c = keep(ship_of(sim, Side::Blue)); c.new_course = 1; c.target_heading_deg = static_cast<float>(i); c.deploy_chaff = i == 150;
                const std::string by = i ? "Anna" : ""; journal.order(Side::Blue, c, by); sim.player_orders.speaker = by; sim.give_order(Side::Blue, c);
            }
            computer.update(sim, players); sim.tick(0.25); journal.step(sim, 0.25, players);
        }
        first = sim.player_orders.since(Side::Blue, 0);
        CHECK(first.size() == 4 && sim.player_orders.since(Side::Red, 0).empty());
    }
    Simulation sim; miles::map = {}; load(sim, "russia_china.json");
    { ComputerPlayers computer(true); GameJournal journal; std::string problem; CHECK(journal.resume(folder / "game", sim, computer, problem)); }
    const auto again = sim.player_orders.since(Side::Blue, 0);
    CHECK(again.size() == first.size());
    for (size_t i = 0; i < again.size(); ++i)
        CHECK(again[i].id == first[i].id && again[i].order == first[i].order && again[i].status == first[i].status && again[i].given_sec == first[i].given_sec && again[i].result == first[i].result && again[i].by == first[i].by);
    CHECK(again[0].by.empty() && again[1].by == "Anna");
    std::filesystem::remove_all(folder);
}
// Somebody who was away still gets what matters, however often the sensors have reported.
void messages() {
    Simulation sim; miles::map = {}; load(sim, "russia_china.json");
    const auto count = [&] { return sim.events_for_side(Side::Blue).size(); };
    sim.queue_side_event(Side::Blue, "[T+0001.0s] DAMAGE: [BLUE] hit");
    for (int i = 0; i < 5000; ++i) sim.queue_side_event(Side::Blue, "[T+0002.0s] RADAR OBSERVATION [BLUE]: SKUNK-001");
    CHECK(count() == Simulation::ROUTINE_EVENT_LIMIT + 1 && has(sim.events_for_side(Side::Blue).front().text, "DAMAGE"));
    // GR-070: what a commander needs is told, the rest is not.
    for (const char* told : {"[T+0001.0s] TRACK [BLUE]: LOST SKUNK-001 (track stale 300s)", "USS Clark / AN/SPS-49: ACQUIRED CONTACT-001 via ACTIVE RADAR (Est Dist: 20.00 nm)",
            "Andoya / Lookout: SIGHTED CONTACT-001 (bearing 10 deg, about 5 nm)", "CLASSIFIED [BLUE]: VAMPIRE-001 (600 kt, very low)", "SONAR FIX [RED]: ACQUIRED CONTACT-027 via PASSIVE SONAR FIX (2 bearings)", "Own ship / Sonar: ACQUIRED CONTACT-027 via ACTIVE SONAR", "IDENTIFIED [BLUE]: SKUNK-001 is Slava",
            "AFFILIATION [BLUE]: EMITTER-001 assessed HOSTILE (missile came from it)", "AFFILIATION [BLUE]: SKUNK-001 assessed HOSTILE (attacked us before)", "AFFILIATION [BLUE]: SKUNK-001 assessed HOSTILE",
            "LAUNCH [AUTO]: x", "LAUNCH REJECTED: [BLUE] x", "SAM MISS: x", "WEAPON IMPACT: [BLUE] x", "DAMAGE: [BLUE] x", "EMCON: [BLUE] x radars off", "COUNTERMEASURES: [BLUE] x chaff deployed",
            "DOCTRINE: x is under attack; returning fire at hostile contacts", "HELM: x is under attack and withdraws"}) CHECK(!player_log::routine(told));
    for (const char* quiet : {"[T+0001.0s] RADAR OBSERVATION [BLUE]: SKUNK-001", "[T+12345.0s] PASSIVE SONAR [BLUE]: GOBLIN-001", "ESM [BLUE]: SKUNK-001 EMISSION LOST", "ACTIVE SONAR ECHO [RED]: SKUNK-023 — sensor 458", "MAGNETIC CONTACT [BLUE]: CONTACT-002", "AFFILIATION [BLUE]: SKUNK-001 assessed HOSTILE (identified)",
            "AFFILIATION [BLUE]: VAMPIRE-001 assessed HOSTILE (missile seeker heard, steady bearing)", "COUNTERMEASURES: [BLUE] x chaff bloom dissipated", "EMCON: x is under attack; radars on", "EMCON: x: attack over, radars as ordered"}) CHECK(player_log::routine(quiet));
    uint64_t before = 0;
    for (const auto& e : sim.events_for_side(Side::Blue)) { CHECK(e.sequence > before); before = e.sequence; }
    CHECK(before == 5001);
    for (size_t i = 0; i < Simulation::CLIENT_EVENT_HISTORY_LIMIT; ++i) sim.queue_side_event(Side::Blue, "TURN: x");
    CHECK(count() == Simulation::CLIENT_EVENT_HISTORY_LIMIT + Simulation::ROUTINE_EVENT_LIMIT && !has(sim.events_for_side(Side::Blue).front().text, "DAMAGE"));
}
// A single actual echo acquires one contact. Following pings refresh the
// picture, not the player log, and never generate an imaginary ESM bearing.
void active_sonar_messages() {
    Simulation sim; miles::map = {};
    Entity listener{}; listener.id = 8891; listener.side = Side::Red;
    std::snprintf(listener.name, sizeof(listener.name), "Own ship");
    SonarSensorRuntime array{};
    array.sensor_id = 458; array.active_capable = true; array.active_range_nm = 10.0;
    array.surface_search = true; array.scan_interval_sec = 5.0; array.bearing_error_deg = 0.5;
    array.operating_mode = EmconMode::Active; array.active_emitting = true; listener.sonars = {array};
    Entity target{}; target.id = 8892; target.side = Side::Blue;
    std::snprintf(target.name, sizeof(target.name), "Hidden target");
    target.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Large;
    to_north(target.lat) = 1.0;
    sim.entities = {listener, target};
    for (int i = 0; i < 20; ++i) sim.tick(1.0);
    CHECK(sim.red_contacts.count(target.id) == 1 && sim.red_contacts.at(target.id).kind == ContactKind::ActiveSonarEcho);
    int acquired = 0, echoes = 0;
    for (const auto& e : sim.events_for_side(Side::Red)) {
        CHECK(!has(e.text, "PASSIVE ESM") && !has(e.text, "Hidden target"));
        if (has(e.text, "ACTIVE SONAR ECHO")) { CHECK(e.routine); ++echoes; }
        if (has(e.text, "ACQUIRED")) { CHECK(!e.routine && has(e.text, "via ACTIVE SONAR")); ++acquired; }
    }
    CHECK(acquired == 1 && echoes > 1);
    CHECK(sim.events_for_side(Side::Blue).empty() && sim.events_for_side(Side::Neutral).empty());
    CHECK(!has(sim.build_snapshot(Side::Red).recent_event, "sensor 458"));
}

// A name containing another side's tag is not authority to receive the event.
void side_event_privacy() {
    Simulation sim;
    sim.log_event("EMCON: [RED] Ship [BLUE] [NEUTRAL] switched radar off");
    CHECK(sim.events_for_side(Side::Red).size() == 1);
    CHECK(sim.events_for_side(Side::Blue).empty() && sim.events_for_side(Side::Neutral).empty());
    sim.log_event("LAUNCH REJECTED: diagnostic mentions [BLUE] but has no owner");
    CHECK(sim.events_for_side(Side::Blue).empty());
    sim.log_event("LAUNCH REJECTED: [BLUE] Weapon [RED] was not fired");
    CHECK(sim.events_for_side(Side::Blue).size() == 1 && sim.events_for_side(Side::Red).size() == 1);
    sim.log_side_sensor_event(Side::Red, "CLASSIFIED [RED]: SKUNK-002", "CLASSIFIED [RED]: SKUNK-002 [TRUE: hidden]");
    sim.log_side_sensor_event(Side::Red, "Own detector: ACQUIRED CONTACT-003", "TRUE: hidden ship");
    CHECK(sim.events_for_side(Side::Red).size() == 3 && sim.events_for_side(Side::Blue).size() == 1);
    CHECK(sim.events_for_side(Side::Neutral).empty());
    for (const auto& e : sim.events_for_side(Side::Red)) CHECK(!has(e.text, "TRUE:"));
}
} // namespace

int main() {
    messages(); active_sonar_messages(); side_event_privacy(); results(); aircraft(); saved();
    std::puts("order log: ok");
    return 0;
}
