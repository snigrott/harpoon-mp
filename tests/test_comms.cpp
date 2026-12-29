// GR-082: who knows of what, and how it reaches the other units.
#include "computer_players.hpp"
#include "contact_presentation.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>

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
        const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 61.0}, {"center_lon", 2.0}}}, {"environment", Json::object({{"visibility_percent", 100}})},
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
    CHECK(std::abs(lamp_kyd(100, false) - 16.0) < 1e-9 && std::abs(lamp_kyd(40, false) - 6.4) < 1e-9 && lamp_kyd(5, false) == 0.8 && lamp_kyd(2, false) == 0.3);
    CHECK(lamp_kyd(50, true) == 20.0 && lamp_kyd(10, true) == 10.0 && lamp_kyd(5, true) == 5.0 && lamp_kyd(2, true) == 2.0);
    CHECK(Link::Voice < Link::Slow && Link::Slow < Link::NearRealTime && Link::NearRealTime < Link::RealTime);
    CHECK(added_doubt_nm(Link::RealTime) == 0.0 && added_doubt_nm(Link::NearRealTime) < added_doubt_nm(Link::Voice));
    const Doctrine d{};
    CHECK(d[DoctrineField::Radio] == static_cast<uint8_t>(EmconMode::Intermittent) && d[DoctrineField::RadioInterval] == 3 && d[DoctrineField::UrgentReports] == 1);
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
    CHECK(!boat.radio_up());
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
    tables(); silence_and_lamp(); intervals(); kinds_of_link(); submarine_and_orders(); commander();
    std::puts("comms: ok");
}
