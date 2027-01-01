// Harpoon V chapter 6: crossed bearings, gun directors, contacts and torpedoes a crew can follow, cueing.
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
using game_comms::Link;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int BURKE = 999000244, BIDDLE = 999000055, MERCHANT = 999000001, SUBMARINE = 685;

Json unit(int id, int ship, const char* side, double x, double y) {
    return {{"unit_id", id}, {"ship_id", ship}, {"name", "Unit " + std::to_string(id)}, {"side", side},
            {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", 0.0}, {"speed_kts", 0.0}}}};
}
void load(Simulation& sim, Json units) {
    if (sim.load_scenario_json({{"schema_version", "1.1"}, {"map", {{"center_lat", 61.0}, {"center_lon", 2.0}}}, {"environment", Json::object({{"visibility_percent", 100}})}, {"sides", Json::array({Json{{"id", "BLUE"}, {"rules_of_engagement", Json::object({{"radar", "passive"}})}}, Json{{"id", "RED"}, {"rules_of_engagement", Json::object({{"radar", "passive"}})}}})}, {"units", std::move(units)}}, root)) return;
    std::fprintf(stderr, "%s\n", sim.load_error.c_str()); CHECK(false);
}
Entity& ship(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); return sim.entities[0]; }
void radio(Simulation& sim, uint32_t id, EmconMode mode) { ship(sim, id).doctrine[DoctrineField::Radio] = static_cast<uint8_t>(mode); }

// 6.3.3: only over a fast data link do the bearings of two ships make a position to aim by.
void crossing() {
    Simulation sim; load(sim, Json::array({unit(1, BURKE, "BLUE", 0, 0), unit(2, BIDDLE, "BLUE", 40, 0)}));
    const auto linked = [&] { return sim.bearings_linked(1, 2); };
    for (const uint32_t id : {1u, 2u}) { ship(sim, id).data_sent_sec = -1.0; radio(sim, id, EmconMode::Passive); }
    sim.tick(0.25); CHECK(!linked());                                        // Both silent.
    ship(sim, 1).data_sent_sec = sim.sim_time; CHECK(linked());              // One tells, the other listens.
    ship(sim, 1).data_sent_sec = sim.sim_time - 60.0; CHECK(!linked());      // Old news.
    ship(sim, 1).data_sent_sec = sim.sim_time;
    ship(sim, 2).data_link.type = Link::Slow; CHECK(!linked());
    ship(sim, 2).data_link.type = Link::NearRealTime; CHECK(linked());
    ship(sim, 2).data_link.family = "Soviet"; CHECK(!linked());
    CHECK(sim.bearings_linked(1, 1));
    { // A helicopter is linked with its own ship, whatever that uses with the fleet.
        Json helicopter = unit(5, 7542, "BLUE", 5, 5);
        helicopter["operating_domain"] = "AIR"; helicopter["altitude_m"] = 300; helicopter["navigation"]["speed_kts"] = 90;
        Simulation pair; load(pair, Json::array({unit(1, BURKE, "BLUE", 0, 0), unit(2, BIDDLE, "BLUE", 9, 0), helicopter}));
        ship(pair, 1).data_link = {Link::Slow, "Link 14", "NATO"};
        ship(pair, 5).flight.home_id = 1; radio(pair, 5, EmconMode::Intermittent);
        CHECK(pair.bearings_linked(5, 1) && pair.bearings_linked(1, 5));
        ship(pair, 5).data_sent_sec = -1.0; ship(pair, 2).data_sent_sec = -1.0; CHECK(!pair.bearings_linked(5, 2));
        radio(pair, 5, EmconMode::Passive); CHECK(!pair.bearings_linked(5, 1));
    }

    // What that means for a contact.
    namespace track = game_track_management;
    for (const bool fast : {true, false}) {
        Json emitter = unit(3, BURKE, "RED", 20, 25);
        emitter["emcon"] = Json::object({{"radar", "active"}});
        Simulation game; load(game, Json::array({unit(1, BURKE, "BLUE", 0, 0), unit(2, BIDDLE, "BLUE", 40, 0), emitter}));
        for (const uint32_t id : {1u, 2u}) {
            radio(game, id, fast ? EmconMode::Active : EmconMode::Passive);
            ship(game, id).data_sent_sec = -1.0;
        }
        bool fixed = false, aimed = false;
        for (int i = 0; i < 1200; ++i) {
            game.tick(0.25);
            const auto c = game.blue_contacts.find(3);
            if (c == game.blue_contacts.end() || c->second.kind != ContactKind::PassiveFix || game.sim_time < 60.0) continue;
            fixed = true;
            aimed = aimed || c->second.fcs_quality >= FireControlQuality::Positional;
        }
        CHECK(fixed && aimed == fast); // The area is on the map either way.
    }
}

// 6.2.2: guns that share a director fire at one target; optical directors can be shot away.
void directors() {
    Simulation sim; load(sim, Json::array({unit(1, BURKE, "BLUE", 0, 0), unit(3, MERCHANT, "RED", 0, 4), unit(4, MERCHANT, "RED", 4, 0)}));
    Entity& own = ship(sim, 1);
    WeaponInventoryItem gun{}; gun.catalogue_id = 1; gun.director_required = true; gun.director_roles = {"gun"};
    WeaponInventoryItem other = gun; other.catalogue_id = 2;
    own.radars.clear();
    RadarSensorRuntime radar{}; radar.sensor_id = 1; radar.fire_control_director = true; radar.fire_control_roles = {"gun"}; radar.nominal_range_nm = 40.0;
    radar.operating_mode = EmconMode::Active; radar.active_emitting = true;
    own.radars.push_back(radar); own.radar_active = true; own.radar_damaged = false;
    CHECK(sim.free_gun_director(own, gun, 3, 4.0) && sim.free_gun_director(own, other, 4, 4.0));
    own.radars[0].gun_targets.push_back({3, 1, sim.sim_time});
    CHECK(sim.free_gun_director(own, gun, 4, 4.0));    // The same gun may turn to another.
    CHECK(sim.free_gun_director(own, other, 3, 4.0));  // Both at one target.
    CHECK(!sim.free_gun_director(own, other, 4, 4.0)); // Not at two.
    own.radars.push_back(radar);
    CHECK(sim.free_gun_director(own, other, 4, 4.0) == &own.radars[1]); // With two directors they can.
    own.radars.pop_back();
    own.radars[0].gun_targets[0].last_sec -= 60.0; CHECK(sim.free_gun_director(own, other, 4, 4.0));

    own.radars.clear(); own.sonars.clear(); own.esm_receivers.clear(); own.detectors.infrared.clear(); own.chaff_count = 0; own.countermeasure_inventory.clear();
    own.optical_director = 1; own.damage.sensors_fitted = Simulation::sensor_count(own);
    CHECK(own.damage.sensors_fitted == 1);
    double secondary = 0.0; std::vector<std::string> report;
    sim.apply_critical_hit(own, game_critical_hits::Hit::Sensor, 1.0, false, secondary, report);
    CHECK(own.optical_director == 0 && report.size() == 1 && report[0] == "optical gun director lost");
}

// 6.4: how many contacts the operators follow, and how many torpedoes on a wire.
void trackers() {
    Simulation sim; load(sim, Json::array({unit(1, SUBMARINE, "BLUE", 0, 0), unit(3, MERCHANT, "RED", 5, 0), unit(4, MERCHANT, "RED", 0, 3), unit(5, MERCHANT, "RED", 0, 9)}));
    CHECK(ship(sim, 1).wire_torpedoes == 2 && sim.tracking.wire_torpedoes_of(6) == 4 && sim.tracking.wire_torpedoes_of(1) == 0);
    Entity& boat = ship(sim, 1);
    boat.combat_generation = 1; boat.sonar_contacts.clear();
    CHECK(sim.tracking.sonar_contacts_of(1) == 1 && sim.tracking.sonar_contacts_of(2) == 2);
    const auto hears = [&](uint32_t id, double range, SonarObservationKind kind = SonarObservationKind::Bearing) {
        game_sensor_detection::PairDetections d; SonarObservation o{}; o.kind = kind; d.passive_sonar.push_back(o);
        sim.limit_sonar_contacts(boat, ship(sim, id), range, d);
        return !d.passive_sonar.empty();
    };
    CHECK(hears(3, 5.0) && hears(3, 5.0) && !hears(5, 9.0)); // The one it has.
    CHECK(!hears(4, 4.5) && hears(4, 3.0) && !hears(3, 5.0)); // Only a clearly nearer one takes its place.
    CHECK(hears(5, 9.0, SonarObservationKind::AcousticIntercept)); // Somebody's sonar is always heard.
    boat.combat_generation = 2; CHECK(hears(3, 5.0) && hears(4, 3.0) && !hears(5, 9.0));
    boat.sonar_contacts.clear(); boat.combat_generation = 6; CHECK(hears(3, 5.0) && hears(4, 3.0) && hears(5, 9.0));
}

// 6.3.9: a fast link tells the operators where to listen, any other report once.
void cueing() {
    Simulation sim; load(sim, Json::array({unit(1, BURKE, "BLUE", 0, 0), unit(2, BIDDLE, "BLUE", 40, 0), unit(3, MERCHANT, "RED", 0, 15)}));
    for (auto& r : ship(sim, 1).radars) r.operating_mode = EmconMode::Active;
    for (auto& r : ship(sim, 2).radars) r.operating_mode = EmconMode::Passive;
    ship(sim, 1).radar_active = true;
    radio(sim, 1, EmconMode::Active);
    for (int i = 0; i < 240; ++i) sim.tick(0.25);
    CHECK(sim.told_where_to_listen(ship(sim, 2), 3) && !sim.told_where_to_listen(ship(sim, 2), 1));
    for (int i = 0; i < 960; ++i) sim.tick(0.25);
    CHECK(sim.told_where_to_listen(ship(sim, 2), 3));   // As long as the link reports it.
    ship(sim, 2).data_link = {};
    CHECK(!sim.told_where_to_listen(ship(sim, 2), 3));  // By voice only once.
    sim.cued_sec[{2, 3}] = sim.sim_time - 100.0; CHECK(sim.told_where_to_listen(ship(sim, 2), 3));
}
}

int main() { crossing(); directors(); trackers(); cueing(); std::puts("fire control: ok"); }
