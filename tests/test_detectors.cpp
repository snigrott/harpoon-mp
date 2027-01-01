// GR-108, GR-109 and GR-121: magnetic detectors, infrared sensors, and the scanners and cameras of ships.
#include "miles.hpp"
#include "computer_players.hpp"
#include "sensors/detectors.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
constexpr const char* root = HARPOON_SOURCE_DIR;
constexpr int ORION = 149, FLANKER = 2156, EAGLE = 4674, SLAVA = 593, LUYANG = 999000092, BURKE = 999000244;

detectors::Settings settings() { std::string problem; auto s = detectors::load(root, problem); CHECK(problem.empty()); return s; }

Json flying(int id, int record, const char* side, double x, double y, double heading, double kts, double altitude) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"heading_deg", heading}, {"speed_kts", kts}}}, {"altitude_m", altitude}};
}
Json ship(int id, int record, const char* side, double x, double y, double heading, double kts) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"course_deg", heading}, {"heading_deg", heading}, {"speed_kts", kts}}}};
}
void load(Simulation& sim, Json units, const char* rain = "none", const char* start = "2026-12-09T23:00:00Z") {
    miles::map = {};
    const Json rules{{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"weapons_subsurface", "hold"}, {"radar", "passive"}};
    const Json file{{"schema_version", "1.1"}, {"time", {{"start_time_utc", start}}}, // Night, and a new moon.
        {"environment", {{"sea_state", 1}, {"game_sensor_environment", {{"rain", rain}}}}}, {"units", std::move(units)}, {"sides", Json::array({
        {{"id", "BLUE"}, {"relations", {{"RED", "hostile"}}}, {"rules_of_engagement", rules}}, {{"id", "RED"}, {"relations", {{"BLUE", "hostile"}}}, {"rules_of_engagement", rules}}})}};
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity& at(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }
int submarine() { // Any boat of the catalogue.
    for (const auto& entry : std::filesystem::directory_iterator(std::string(root) + "/database/ships")) {
        std::ifstream input(entry.path());
        const auto j = Json::parse(input, nullptr, false);
        if (j.is_object() && entry.path().filename().string().find("victor_iii_project_671rtmk.json") != std::string::npos) return j.at("ship_id").get<int>();
    }
    CHECK(false); std::abort();
}

void formulas() {
    const auto s = settings();
    CHECK(std::abs(detectors::magnetic_reach_m(s, 7000) - 600.0) < 1e-6 && detectors::magnetic_reach_m(s, 875) < 301.0); // Half as far for an eighth of the steel.
    CHECK(detectors::magnetic_chance(s, 100, 600) == 1.0 && detectors::magnetic_chance(s, 590, 600) < 0.2 && detectors::magnetic_chance(s, 601, 600) == 0.0);
    CHECK(detectors::ship_heat_nm(s, 0, 90) == 17.5 && detectors::ship_heat_nm(s, 0, 0) < 11.0 && detectors::ship_heat_nm(s, 6, 90) == 3.0);
    CHECK(detectors::aircraft_heat_nm(s, 0, true, false) == 27.0 && detectors::aircraft_heat_nm(s, 180, true, false) < 9.0 &&
        detectors::aircraft_heat_nm(s, 0, true, true) > 40.0 && detectors::aircraft_heat_nm(s, 0, false, false) < 12.0);
}

void steel() {
    const int boat = submarine();
    // Low over the boat, and the same high up or half a mile to the side.
    const auto pass = [&](double altitude, double aside) {
        Simulation sim;
        load(sim, Json::array({flying(1, ORION, "BLUE", aside, -3, 0, 210, altitude), ship(2, boat, "RED", 0, 0, 90, 4)}));
        CHECK(at(sim, 1).detectors.magnetic == "AN/ASQ-81(V)1" && at(sim, 1).detectors.infrared.size() == 1);
        at(sim, 1).ordered_heading_deg = 0.0;
        for (int i = 0; i < 120; ++i) { sim.tick(1.0); at(sim, 1).vertical.altitude_m = altitude; at(sim, 1).sonars.clear(); }
        const auto log = sim.platform_contacts.find(Side::Blue);
        bool found = false;
        if (log != sim.platform_contacts.end()) for (const auto& [observer, targets] : log->second) if (const auto t = targets.find(2); t != targets.end())
            for (const auto& o : t->second.active_sonar_observations) if (o.sensor_id == detectors::MAGNETIC_ID) found = true;
        if (found) {
            const auto& c = sim.blue_contacts.at(2);
            CHECK(is_positional(c.kind) && geo::distance(geo::estimated(c), at(sim, 2)) < 0.5);
        }
        return found;
    };
    CHECK(pass(100, 0) && !pass(1500, 0) && !pass(100, 0.6));
}

void heat() {
    // At night a cruiser without radar or lights: the camera sees and names it, the eyes do not. Rain hides it.
    const auto sees = [](bool camera, const char* rain, double nm) {
        Simulation sim;
        load(sim, Json::array({flying(1, ORION, "BLUE", 0, -nm, 90, 210, 1500), ship(2, SLAVA, "RED", 0, 0, 90, 15)}), rain);
        if (!camera) at(sim, 1).detectors.infrared.clear();
        at(sim, 1).esm_receivers.clear();
        for (int i = 0; i < 60; ++i) sim.tick(1.0);
        const auto c = sim.blue_contacts.find(2);
        return c == sim.blue_contacts.end() ? 0 : c->second.platform_identified ? 2 : 1;
    };
    CHECK(sees(true, "none", 9.0) >= 1 && sees(false, "none", 9.0) == 0 && sees(true, "torrential", 9.0) == 0 && sees(true, "none", 5.0) == 2);
    // A fighter behind another follows its exhaust on a dark night, with the radar off; not from the side of its nose.
    const auto follows = [](double heading) {
        Simulation sim;
        load(sim, Json::array({flying(1, FLANKER, "RED", 0, 0, heading, 480, 6000), flying(2, EAGLE, "BLUE", 0, 14, 0, 480, 6000)}));
        at(sim, 1).esm_receivers.clear();
        for (int i = 0; i < 30; ++i) sim.tick(1.0);
        return sim.red_contacts.count(2) != 0;
    };
    CHECK(follows(0) && !follows(90));
}

// GR-121: what a destroyer with radar off notices of a missile that comes in at 5 m.
bool warned(bool scanner, double nm, double kts, const char* rain = "none") {
    Simulation sim;
    load(sim, Json::array({ship(1, LUYANG, "BLUE", 0, 0, 0, 15), ship(2, SLAVA, "RED", 60, 0, 270, 15)}), rain);
    auto& own = at(sim, 1);
    CHECK(own.detectors.infrared.size() == 1 && own.detectors.infrared.front().scanner);
    if (!scanner) own.detectors.infrared.clear();
    own.esm_receivers.clear(); own.sonars.clear();
    Entity missile{};
    missile.id = 77; missile.side = Side::Red; missile.is_missile = true; missile.heading_deg = 270.0; missile.speed_kts = kts;
    missile.vertical.domain = OperatingDomain::Air; missile.vertical.altitude_m = 5.0; missile.radar_signature = RadarSignature::VerySmall;
    const auto place = geo::ahead(geo::place(own), 90.0, nm);
    missile.lon = place.lon; missile.lat = place.lat;
    sim.entities.push_back(missile);
    sim.tick(1.0);
    return sim.blue_contacts.count(77) != 0;
}
void scanners() {
    CHECK(warned(true, 3.5, 550) && !warned(false, 3.5, 550));         // At night the lookouts see nothing of it.
    CHECK(!warned(true, 7, 550) && warned(true, 7, 1600));             // A fast one is hotter.
    CHECK(!warned(true, 7, 1600, "heavy") && !warned(true, 13, 1600)); // Rain, and too far.
}

void cameras() {
    const auto named = [](int record, double nm, bool held, const char* start) {
        Simulation sim;
        load(sim, Json::array({ship(1, record, "BLUE", 0, 0, 0, 15), ship(2, SLAVA, "RED", nm, 0, 0, 15)}), "none", start);
        auto& own = at(sim, 1);
        own.esm_receivers.clear(); own.sonars.clear();
        at(sim, 2).esm_receivers.clear(); at(sim, 2).sonars.clear();
        std::erase_if(own.visual_sensors, [](const auto& eyes) { return eyes.lookout; }); // Only the camera looks.
        own.detectors.infrared.empty() ? void() : own.visual_sensors.push_back({});       // It looks as often as the crew.
        if (held) { sim.tick(1.0); auto& c = sim.blue_contacts[2]; c.target_id = 2; c.last_evidence_sec = sim.sim_time; c.platform_identified = false; }
        for (int i = 0; i < 30; ++i) { sim.tick(1.0); if (held && sim.blue_contacts.count(2)) sim.blue_contacts.at(2).last_evidence_sec = sim.sim_time; }
        const auto c = sim.blue_contacts.find(2);
        return c != sim.blue_contacts.end() && c->second.platform_identified;
    };
    constexpr const char* NIGHT = "2026-12-09T23:00:00Z", *DAY = "2026-12-09T12:00:00Z";
    CHECK(!named(SLAVA, 9, false, DAY)); // It does not search.
    CHECK(named(SLAVA, 9, true, DAY) && !named(SLAVA, 9, true, NIGHT)); // Television by daylight,
    CHECK(named(BURKE, 5, true, NIGHT) && named(BURKE, 5, true, DAY));  // heat at any hour.
}

void damage() {
    Simulation sim;
    load(sim, Json::array({ship(1, SLAVA, "RED", 0, 0, 0, 15), ship(2, BURKE, "BLUE", 30, 0, 0, 15)}));
    const auto& slava = at(sim, 1); const auto& burke = at(sim, 2);
    CHECK(Simulation::has_cameras(slava) && !Simulation::has_cameras(burke) && burke.detectors.infrared.size() == 1);
}
} // namespace

int main() {
    formulas();
    steel();
    heat();
    scanners();
    cameras();
    damage();
    std::puts("GR-108, GR-109 detectors: ok");
}
