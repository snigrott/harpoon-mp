// GR-082: who knows of what, and how it reaches the other units.
#include "computer_players.hpp"
#include "comms_settings.hpp"
#include "contact_presentation.hpp"
#include "link_presentation.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int BURKE = 999000244, BIDDLE = 999000055, PERRY = 1769, SUBMARINE = 685, MERCHANT = 999000001;

Json unit(int id, int ship, const char* side, double x, double y) {
    return {{"unit_id", id}, {"ship_id", ship}, {"name", std::string(side) + std::to_string(id)}, {"side", side},
            {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", 0.0}, {"speed_kts", 0.0}}}};
}
// The first ship looks with its radar, at a merchant 15 nm to the east. The second, to the west, is blind.
struct Game {
    Simulation sim;
    Game(int seer, int hearer, double apart, int radio) {
        const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 61.0}, {"center_lon", 2.0}}}, {"environment", Json::object({{"visibility_percent", 100}})}, {"sides", Json::array({Json{{"id", "BLUE"}, {"rules_of_engagement", Json::object({{"radar", "passive"}})}}, Json{{"id", "RED"}, {"rules_of_engagement", Json::object({{"radar", "passive"}, {"radio", "passive"}})}}})},
            {"units", Json::array({unit(1, seer, "BLUE", 0, 0), unit(2, hearer, "BLUE", -apart, 0), unit(3, MERCHANT, "RED", 15, 0)})}};
        if (!sim.load_scenario_json(file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); CHECK(false); }
        rule(1, DoctrineField::Radio, static_cast<uint8_t>(radio));
        rule(2, DoctrineField::Radio, 1);
        rule(1, DoctrineField::Radar, 0);
        rule(2, DoctrineField::Radar, 1);
    }
    Entity& at(uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); return sim.entities[0]; }
    void rule(uint32_t id, DoctrineField field, uint8_t value) {
        CommandPacket c{};
        c.controlled_id = id; c.doctrine_scope = DoctrineScope::Unit; c.doctrine_set = doctrine_bit(field); c.doctrine = at(id).doctrine; c.doctrine.value[static_cast<size_t>(field)] = value;
        sim.queue_command(Side::Blue, c); sim.tick(0.05);
        CHECK(at(id).doctrine[field] == value);
    }
    void run(double seconds) { for (double t = 0; t < seconds; t += 0.25) sim.tick(0.25); }
    const TrackState* target() {
        view = sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].solution != ContactSolution::Exact) return &view.tracks[i];
        return nullptr;
    }
    const TrackState& own(uint32_t id) {
        view = sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == id && view.tracks[i].solution == ContactSolution::Exact) return view.tracks[i];
        CHECK(false); return view.tracks[0];
    }
    bool knows(uint32_t id) { const auto* t = target(); return t && sim.unit_knows(id, t->id); }
    SnapshotPacket view{};
};

void tables() {
    using namespace game_comms;
    const auto own = player_folder::of(root) / "communications.json";
    std::error_code ignored;
    std::filesystem::remove(own, ignored);
    std::string problem;
    const Settings s = load_settings(root, problem);
    CHECK(problem.empty());
    CHECK(std::abs(s.lamp_kyd(100, false) - 16.0) < 1e-9 && std::abs(s.lamp_kyd(35, false) - 5.6) < 1e-9 && s.lamp_kyd(5, false) == 0.8 && s.lamp_kyd(0, false) == 0.3);
    CHECK(s.lamp_kyd(50, true) == 20.0 && s.lamp_kyd(15, true) == 10.0 && s.lamp_kyd(5, true) == 5.0 && s.lamp_kyd(2, true) == 2.0);
    CHECK(Link::Voice < Link::Slow && Link::Slow < Link::NearRealTime && Link::NearRealTime < Link::RealTime);
    CHECK(s.of(Link::Own).added_doubt_nm == 0.0 && s.of(Link::NearRealTime).added_doubt_nm < s.of(Link::Voice).added_doubt_nm);
    // The player's file changes only what it names, and a bad one is left out.
    std::filesystem::create_directories(own.parent_path());
    const auto with = [&](const char* text) { std::ofstream(own) << text; std::string why; const Settings got = load_settings(root, why); return std::pair{got, why}; };
    const auto [changed, fine] = with(R"({"links": {"voice": {"active_report_sec": 90}}, "wire_antenna_stream_sec": 60})");
    CHECK(fine.empty() && changed.of(Link::Voice).active_report_sec == 90.0 && changed.of(Link::Voice).added_doubt_nm == s.of(Link::Voice).added_doubt_nm && changed.wire_stream_sec == 60.0);
    for (const char* bad : {"{", R"({"wire_antenna_stream_sec": -1})", R"({"links": {"voice": null}})", R"({"lamp_range_kyd": {"day": [[5, 1], [10, 2]]}})"}) {
        const auto [kept, why] = with(bad);
        CHECK(!why.empty() && kept.wire_stream_sec == s.wire_stream_sec);
    }
    { with(R"({"wire_antenna_stream_sec": 60})"); Game g(BURKE, SUBMARINE, 40, 0); CHECK(g.sim.comms.wire_stream_sec == 60.0); }
    std::filesystem::remove(own, ignored);
    // So do the rules of engagement of a side that sets none. The file says what the program would.
    const auto rules = player_folder::doctrines(root);
    CHECK(game_strategy::Catalog::load(root).defaults == Doctrine{});
    CHECK(!std::filesystem::exists(rules));
    std::ofstream(rules) << R"({"defaults": {"radio": "passive", "radio_interval": 5}, "doctrines": []})";
    {
        auto catalog = game_strategy::Catalog::load(root);
        CHECK(catalog.user_problem.empty() && catalog.defaults[DoctrineField::Radio] == 1 && catalog.defaults[DoctrineField::RadioInterval] == 5);
        catalog.save_user(root); // Saving a doctrine keeps them.
        CHECK(game_strategy::Catalog::load(root).defaults == catalog.defaults);
        Simulation sim; CHECK(sim.load_scenario((root / "tests/scenarios/norwegian_sea_large.json").string().c_str(), root));
        CHECK(sim.side_doctrine[Side::Blue][DoctrineField::RadioInterval] == 5);
    }
    std::filesystem::remove(rules, ignored);
    const Doctrine d{};
    CHECK(d[DoctrineField::Radio] == static_cast<uint8_t>(EmconMode::Intermittent) && d[DoctrineField::RadioInterval] == 3 && d[DoctrineField::UrgentReports] == 1);
}

// GR-124: a report gives a bearing to who listens; a jammer drowns reports; orders wait.
void radio_war() {
    const auto two_sides = [](Json blue, const Json& red, bool hold, const char* radio) {
        auto sim = std::make_unique<Simulation>();
        for (const auto& u : red) blue.push_back(u);
        const Json rules{{"radar", "passive"}, {"radio", radio}, {"radio_interval", 3}};
        const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 61.0}, {"center_lon", 2.0}}}, {"environment", {{"visibility_percent", 10}, {"hold_orders", hold}}},
            {"sides", Json::array({Json{{"id", "BLUE"}, {"relations", {{"RED", "hostile"}}}, {"rules_of_engagement", rules}}, Json{{"id", "RED"}, {"relations", {{"BLUE", "hostile"}}}, {"rules_of_engagement", rules}}})}, {"units", blue}};
        if (!sim->load_scenario_json(file, root)) { std::fprintf(stderr, "%s\n", sim->load_error.c_str()); CHECK(false); }
        return sim;
    };
    const auto find = [](Simulation& sim, uint32_t id) -> Entity& { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); return sim.entities[0]; };
    // Two BLUE ships talk, 15 nm from a RED one that only listens. Its receivers find them, though no radar is on. In silence they do not.
    const auto heard = [&](const char* radio) {
        auto sim = two_sides(Json::array({unit(1, BIDDLE, "BLUE", 0, 0), unit(2, BIDDLE, "BLUE", 0, 12)}), Json::array({unit(3, BURKE, "RED", 15, 0)}), false, radio);
        for (int i = 0; i < 1800; ++i) {
            sim->tick(1.0);
            for (const auto& [id, c] : sim->red_contacts) if (std::string(c.emitter.data()) == "Radio") { CHECK(!c.observed_radar_active); return i; }
        }
        return -1;
    };
    const int talking = heard("intermittent"), silent = heard("passive");
    std::printf("heard by its radio after %d s\n", talking);
    CHECK(talking > 100 && silent == -1);

    // A Prowler 20 nm from one ship, whose friend is 40 nm away: it hears nothing, reads no lamp, and its orders wait.
    Json prowler = unit(3, 999000453, "RED", 20, 0);
    prowler["altitude_m"] = 6000; prowler["navigation"]["speed_kts"] = 300.0;
    auto sim = two_sides(Json::array({unit(1, BIDDLE, "BLUE", 0, 0), unit(2, BIDDLE, "BLUE", -40, 0)}), Json::array({prowler}), true, "intermittent");
    sim->tick(1.0);
    CHECK(!find(*sim, 1).radio_drowned && !sim->cut_off(find(*sim, 1)));
    CommandPacket jam{}; jam.controlled_id = 3; jam.link_jammer_order = SwitchOrder::On; jam.target_speed_kts = 300;
    sim->queue_command(Side::Red, jam);
    for (int i = 0; i < 20; ++i) sim->tick(1.0);
    CHECK(find(*sim, 1).radio_drowned && sim->cut_off(find(*sim, 1)));
    CommandPacket turn{}; turn.controlled_id = 1; turn.new_course = 1; turn.target_heading_deg = 90; turn.target_speed_kts = 12;
    CHECK(sim->give_order(Side::Blue, turn));
    for (int i = 0; i < 20; ++i) sim->tick(1.0);
    CHECK(sim->held_orders.size() == 1 && find(*sim, 1).ordered_heading_deg.value_or(0.0) != 90.0);
    const auto view = sim->build_snapshot(Side::Blue);
    for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
        CHECK(view.tracks[i].radio == RadioState::Jammed && view.tracks[i].orders_waiting == 1 && link_presentation::status(view.tracks[i]).text.find("1 order waits") != std::string::npos);
    jam.link_jammer_order = SwitchOrder::Off; sim->queue_command(Side::Red, jam);
    for (int i = 0; i < 20; ++i) sim->tick(1.0);
    CHECK(sim->held_orders.empty() && find(*sim, 1).ordered_heading_deg == 90.0 && !find(*sim, 1).radio_drowned);
    // The only unit of a side is never cut off.
    auto alone = two_sides(Json::array({unit(1, SUBMARINE, "BLUE", 0, 0)}), Json::array({unit(3, BIDDLE, "RED", 60, 0)}), true, "intermittent");
    find(*alone, 1).vertical.domain = OperatingDomain::Submerged; find(*alone, 1).vertical.depth_m = 100;
    CHECK(!alone->cut_off(find(*alone, 1)));
}

void silence_and_lamp() {
    Game apart(BURKE, BIDDLE, 40, 1);
    apart.run(400);
    CHECK(apart.knows(1) && !apart.knows(2)); // It says nothing, for as long as it takes.
    CHECK(apart.target()->unshared && map_contact_short_name(*apart.target()).find("(not shared)") != std::string::npos);
    CHECK(apart.own(1).radio == RadioState::Silent);
    Game close(BURKE, BIDDLE, 5, 1); // Within reach of the lamp.
    close.run(60);
    CHECK(close.knows(1) && close.knows(2) && !close.target()->unshared);
    // By lamp a position is told, not measured.
    const auto& contact = close.sim.blue_contacts.at(3);
    CHECK(close.sim.told_of(close.at(2), 3, contact)->uncertainty_major_nm > close.sim.told_of(close.at(1), 3, contact)->uncertainty_major_nm + 1.5);
}

void intervals() {
    Game g(BURKE, BIDDLE, 40, 2);
    g.run(200);
    CHECK(g.knows(2)); // One report every three minutes.
    const double first = g.at(1).voice_sent_sec;
    g.run(100); CHECK(g.at(1).voice_sent_sec == first || g.at(1).voice_sent_sec - first >= 179.0);
    const auto age = [&] { return g.sim.sim_time - g.sim.told_of(g.at(2), 3, g.sim.blue_contacts.at(3))->last_evidence_sec; };
    CHECK(age() > 20.0); // And nothing newer in between.
    // Under attack it does not wait.
    g.at(1).return_fire_sec = g.sim.sim_time; g.run(5); CHECK(age() < 15.0);
    g.run(100); g.rule(1, DoctrineField::UrgentReports, 0); g.run(20);
    const double sent = g.at(1).voice_sent_sec;
    g.at(1).return_fire_sec = g.sim.sim_time; g.run(5); CHECK(g.at(1).voice_sent_sec == sent);
    // Passive stays silent whatever happens.
    Game quiet(BURKE, BIDDLE, 40, 1); quiet.at(1).return_fire_sec = 0.0; quiet.run(30); CHECK(!quiet.knows(2));
}

void kinds_of_link() {
    using game_comms::Link;
    const auto by = [](int seer, int hearer, const char* family = nullptr) {
        Game g(seer, hearer, 40, 0);
        if (family) g.at(2).data_link.family = family;
        g.run(60);
        return g.sim.heard_of(g.at(2), 3).link;
    };
    CHECK(by(BURKE, BURKE) == Link::RealTime);
    CHECK(by(BURKE, BIDDLE) == Link::NearRealTime && by(BIDDLE, BURKE) == Link::NearRealTime); // The older one decides.
    CHECK(by(BURKE, PERRY) == Link::Slow);
    CHECK(by(BURKE, BURKE, "Soviet") == Link::Voice); // Not the same net.
}

void submarine_and_orders() {
    Game g(BURKE, SUBMARINE, 40, 0);
    Entity& boat = g.at(2);
    CHECK(!boat.radio_up() && boat.wire.fitted());
    boat.wire = {}; boat.radio_heard_sec = boat.data_heard_sec = -1.0; // As if it had no wire.
    g.run(120); CHECK(g.knows(1) && !g.knows(2) && g.own(2).radio == RadioState::CutOff);
    CHECK(!g.target()->unshared); // Nobody who listens is left out.
    // It cannot fire at what it has not heard of.
    CommandPacket c{}; c.controlled_id = 2; c.fire_missile = 1; c.target_contact_handle = g.target()->id;
    c.weapon_slot = g.own(2).weapons[0].weapon_id;
    const auto told = [&] { return std::any_of(g.sim.event_log.begin(), g.sim.event_log.end(), [](const std::string& s) { return s.find("has had no report") != std::string::npos; }); };
    g.sim.queue_command(Side::Blue, c); g.sim.tick(0.05); CHECK(told());
    g.at(2).vertical.domain = OperatingDomain::Periscope; g.at(2).vertical.em_mast_deployed = true;
    g.run(30); CHECK(g.knows(2) && g.own(2).radio != RadioState::CutOff);
    // Down again: it remembers what it has heard, and that grows old.
    g.at(2).vertical.domain = OperatingDomain::Submerged; g.at(2).vertical.em_mast_deployed = false;
    g.run(120); CHECK(g.knows(2) && g.sim.sim_time - g.sim.told_of(g.at(2), 3, g.sim.blue_contacts.at(3))->last_evidence_sec > 100.0);
}

// A wire antenna hears, in the quality of teletype, and does not send.
void wire_antenna() {
    using game_comms::Link;
    Game g(BURKE, SUBMARINE, 40, 0);
    g.rule(2, DoctrineField::Radio, 0);
    CHECK(g.at(2).wire.streamed); // Slow and not too deep: it is out from the start.
    g.run(120);
    CHECK(g.knows(2) && g.own(2).radio == RadioState::Wire && g.sim.heard_of(g.at(2), 3).link == Link::Voice && g.at(2).voice_sent_sec < 0.0);
    const auto age = [&] { return g.sim.sim_time - g.sim.heard_of(g.at(2), 3).seen_sec; };
    CHECK(age() < 65.0);
    const double depth = g.at(2).vertical.depth_m;
    g.at(2).vertical.depth_m = g.at(2).wire.max_depth_m + 20.0; g.at(2).vertical.ordered_elevation_m = -g.at(2).vertical.depth_m;
    g.run(120); CHECK(age() > 110.0 && g.own(2).radio == RadioState::CutOff && g.at(2).wire.streamed); // Too deep.
    g.at(2).vertical.depth_m = depth; g.at(2).vertical.ordered_elevation_m = -depth;
    g.run(70); CHECK(age() < 65.0);
    // Too fast: it is reeled in, and refused until the boat slows down.
    const auto order = [&](float knots, MastOrder wire) { CommandPacket c{}; c.controlled_id = 2; c.target_speed_kts = knots; c.wire_order = wire; g.sim.queue_command(Side::Blue, c); g.sim.tick(0.05); };
    order(15.0f, MastOrder::Preserve); g.run(600); CHECK(!g.at(2).wire.streamed);
    order(15.0f, MastOrder::Raise); CHECK(!g.at(2).wire.streamed);
    order(0.0f, MastOrder::Preserve); g.run(600);
    order(0.0f, MastOrder::Raise); CHECK(g.at(2).wire.streamed && g.own(2).wire_ready_sec > 170.0f);
    g.run(150); CHECK(g.own(2).radio == RadioState::CutOff);
    g.run(100); CHECK(g.own(2).radio == RadioState::Wire && age() < 65.0);
}

// What the player is shown of all this.
void display() {
    using namespace link_presentation;
    CHECK(span(20) == "20 s" && span(100) == "1 min 40 s" && span(120) == "2 min" && span(720) == "12 min");
    Game g(BURKE, BIDDLE, 40, 0);
    g.run(30);
    auto shown = status(g.own(1)); CHECK(shown.state == State::Good && shown.text == "Link 16, reporting all the time");
    shown = status(g.own(2)); CHECK(shown.state == State::Listening && shown.text.find("Radio silence") == 0);
    const auto* t = g.target();
    CHECK(t->seen_by == 1 && t->report_age_sec < 5.0f && source(*t, "Burke").find("Seen by Burke, reported by ") == 0 && source(*t, "").empty());
    CHECK(g.own(1).linked_to == 2 && g.own(1).link_line == LinkLine::Net);
    CHECK(drawn(Lines::All, g.own(1), 0, 0) && !drawn(Lines::Selected, g.own(1), 1, 1) && !drawn(Lines::Off, g.own(1), 1, 1));
    g.rule(1, DoctrineField::Radio, 2); g.run(5);
    shown = status(g.own(1)); CHECK(shown.state == State::Timed && shown.text.find("Link 16, next report in ") == 0);
    Game silent(BURKE, BIDDLE, 40, 1); silent.run(60);
    CHECK(source(*silent.target(), "Burke") == "Seen by Burke, not reported");
    Game lamp(BURKE, BIDDLE, 5, 1); lamp.run(60);
    CHECK(source(*lamp.target(), "Burke").find("by signal lamp") != std::string::npos);
    // A boat that is cut off says what to do about it, and is marked on the map.
    Game deep(BURKE, SUBMARINE, 40, 0); deep.run(60);
    CHECK(status(deep.own(2)).state == State::Listening && !marked_cut_off(deep.own(2)));
    deep.at(2).wire.streamed = false; deep.run(130);
    shown = status(deep.own(2)); CHECK(shown.state == State::Lost && shown.text.find("No contact, last heard 2 min") == 0 && shown.text.find("Raise the mast") != std::string::npos && marked_cut_off(deep.own(2)));
    // A drone or guided weapon has a line to whoever controls it.
    TrackState weapon{}; weapon.id = 9; weapon.is_missile = 1; weapon.linked_to = 1; weapon.link_line = LinkLine::Control;
    CHECK(drawn(Lines::Selected, weapon, 1, 0) && drawn(Lines::Selected, weapon, 9, 0) && !drawn(Lines::Selected, weapon, 2, 2) && !marked_cut_off(weapon));
    TrackState drone{}; drone.unmanned_control = 4; CHECK(status(drone).state == State::Lost && marked_cut_off(drone));
}

// The computer commands every ship by what that ship knows.
void commander() {
    Game g(BURKE, BIDDLE, 40, 1);
    g.run(100);
    const auto* t = g.target(); CHECK(t);
    const auto knows = ComputerPlayers::knows(g.sim);
    CHECK(knows(1, t->id) && !knows(2, t->id));
}
}

int main() {
    // A folder of its own, so that nobody's settings are touched.
    player_folder::elsewhere() = std::filesystem::temp_directory_path() / "harpoon_comms_player";
    std::error_code ignored;
    std::filesystem::remove_all(player_folder::elsewhere(), ignored);
    tables(); silence_and_lamp(); intervals(); kinds_of_link(); submarine_and_orders(); wire_antenna(); display(); commander(); radio_war();
    std::puts("comms: ok");
}
