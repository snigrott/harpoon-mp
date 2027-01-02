// GR-049 flight and fuel, GR-050 aircraft aboard, GR-051 missile flight, GR-052 bases.
#include "miles.hpp"
#include "sim_core.hpp"
#include "doctrine/commander.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int EAGLE = 4674, ORION = 149, SEA_KING = 7, SEAHAWK = 7542, PERRY = 1769, SLAVA = 593, KEFLAVIK = 999000105, KILDINSTROY = 999000115, IOWA = 1169, IOWA_1943 = 999000170;

Json unit(int id, int record, const char* side, double x, double y, double course = 0.0, double speed = 0.0) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side},
        {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", course}, {"speed_kts", speed}}}};
}
Json flying(int id, int record, const char* side, double x, double y, double course, double speed, double altitude) {
    Json u = unit(id, record, side, x, y, course, speed);
    u["operating_domain"] = "AIR"; u["altitude_m"] = altitude;
    return u;
}
Json parked(int id, int record, const char* side, int host, const char* status = "parked") {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"based_on", host}, {"aircraft_status", status}};
}
Json scenario(Json units, int sea_state = 1) {
    return {{"schema_version", "1.1"}, {"scenario", {{"id", "test"}, {"title", "Test"}}}, {"environment", {{"sea_state", sea_state}}},
        {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}},
        {"sides", Json::array({ {{"id", "BLUE"}, {"relations", {{"RED", "hostile"}}}, {"rules_of_engagement", {{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"self_defense", "hold"}}}},
                                {{"id", "RED"}, {"relations", {{"BLUE", "hostile"}}}, {"rules_of_engagement", {{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"self_defense", "hold"}}}} })},
        {"units", std::move(units)}};
}
struct Game {
    Simulation sim;
    explicit Game(const Json& file) { if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); } }
    Entity* find(uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return &e; return nullptr; }
    Entity& at(uint32_t id) { Entity* e = find(id); CHECK(e); return *e; }
    Simulation::Stowed& aboard(uint32_t id) { auto* s = sim.find_aboard(id); CHECK(s); return *s; }
    void run(double seconds, double step = 0.25) { const double end = sim.sim_time + seconds; while (sim.sim_time < end - 1e-6) sim.tick(step); }
    void send(Side side, CommandPacket c) { CHECK(sim.queue_command(side, c)); sim.tick(0.25); }
    void air(Side side, uint32_t id, AirOrder order, bool risk = false, uint32_t base = 0) {
        CommandPacket c{};
        c.controlled_id = id; c.air_order = order; c.accept_risk = risk; c.base_id = base;
        send(side, c);
    }
    void steer(Side side, uint32_t id, float course, float speed, bool computer = false) {
        CommandPacket c{};
        c.controlled_id = id; c.new_course = 1; c.target_heading_deg = course; c.target_speed_kts = speed; c.by_computer = computer;
        send(side, c);
    }
    bool said(const char* text) const { for (const auto& line : sim.event_log) if (line.find(text) != std::string::npos) return true; return false; }
};
bool refused(const Json& file, const char* why) {
    Simulation sim; miles::map = {};
    if (miles::load_json(sim, file, root)) return false;
    if (sim.load_error.find(why) == std::string::npos) std::fprintf(stderr, "refused, but: %s\n", sim.load_error.c_str());
    return sim.load_error.find(why) != std::string::npos;
}

void flight_rules() {
    namespace f = game_flight;
    f::Spec jet;
    jet.engine = f::Engine::Jet; jet.maneuver = 4.0; jet.range_nm = 1000.0;
    for (auto& b : jet.bands) b = {400.0, 500.0, 1000.0};
    jet.minimum_kts = 100.0;
    // The rulebook's factors, exactly at its throttle settings.
    CHECK(f::burn_per_hour(jet, 400, 5000) == 400.0 && f::burn_per_hour(jet, 500, 5000) == 1500.0 && f::burn_per_hour(jet, 1000, 5000) == 10000.0);
    CHECK(f::burn_per_hour(jet, 300, 5000) == 320.0 && f::burn_per_hour(jet, 400, 1000) == 800.0);
    CHECK(f::throttle(jet, 400, 5000) == f::Throttle::Cruise && f::throttle(jet, 500, 5000) == f::Throttle::Military &&
          f::throttle(jet, 900, 5000) == f::Throttle::Afterburner && f::throttle(jet, 300, 5000) == f::Throttle::Loiter);
    double before = 0.0;
    for (double v = 300.0; v <= 1000.0; v += 10.0) { const double now = f::burn_per_hour(jet, v, 5000); CHECK(now >= before); before = now; }
    f::Spec helicopter = jet;
    helicopter.engine = f::Engine::Turboshaft;
    CHECK(f::burn_per_hour(helicopter, 0, 100) == 750.0 && f::throttle(helicopter, 0, 100) == f::Throttle::Hover); // Hovering takes full power.
    CHECK(f::top_speed_kts(jet, 10.0, false) < 661.0 && f::top_speed_kts(jet, 1000.0, true) == 650.0);
    CHECK(f::turn_rate_deg_per_sec(9.0, 150.0) == 6.0 && f::turn_rate_deg_per_sec(3.4, 800.0) < 6.0);
    CHECK(f::turn_towards(350.0, 10.0, 5.0) == 355.0 && f::turn_towards(8.0, 10.0, 5.0) == 10.0 && f::turn_towards(3.0, 300.0, 5.0) == 358.0);
}

// GR-093.
void turning() {
    namespace f = game_flight;
    constexpr int TOMCAT = 10;
    Game g(scenario(Json::array({flying(1, TOMCAT, "BLUE", 0, 0, 0, 480, 6000), flying(2, EAGLE, "BLUE", 5, 0, 0, 700, 6000), unit(3, PERRY, "RED", 900, 900)})));
    const auto& p = g.at(1).flight.spec.performance;
    CHECK(p.fitted());
    // Published for the F-14A at 10,000 ft and 53,873 lb: 3.9 g at Mach 0.5, 4.9 at 0.6 and 5.2 at 0.7.
    for (auto [m, published] : {std::pair{0.5, 3.9}, std::pair{0.6, 4.9}, std::pair{0.7, 5.2}}) {
        const double knots = 400.0 * m / f::mach(400.0, 3048.0);
        CHECK(std::abs(f::sustained_g(p, true, 24437.0, knots, 3048.0) - published) < 0.6);
    }
    CHECK(f::sustained_g(p, true, 24437.0, 400.0, 11000.0) < f::sustained_g(p, true, 24437.0, 400.0, 3000.0)); // Thin air.
    CHECK(f::hardest_g(p, 24437.0, 200.0, 3000.0) < 4.0 && f::hardest_g(p, 24437.0, 500.0, 3000.0) == 6.5);
    CHECK(f::sustained_g(p, true, 28000.0, 400.0, 6000.0) < f::sustained_g(p, true, 22000.0, 400.0, 6000.0)); // Heavy.
    // An ordinary turn costs no speed.
    auto& eagle = g.at(2);
    eagle.ordered_heading_deg = 180.0; eagle.ordered_speed_kts = 700.0;
    g.run(10.0);
    CHECK(g.at(2).heading_deg > 20.0 && g.at(2).heading_deg < 180.0 && std::abs(g.at(2).speed_kts - 700.0) < 1.0);
    // One to throw off a missile is harder, slows it down and takes full power.
    const auto turned = [](bool evades) {
        Game h(scenario(Json::array({flying(1, EAGLE, "BLUE", 0, 0, 0, 700, 6000), unit(3, PERRY, "RED", 900, 900)})));
        auto& e = h.at(1);
        e.ordered_heading_deg = 170.0; e.ordered_speed_kts = 700.0;
        if (evades) e.evading_missile_until_sec = 1.0e9;
        const double fuel = e.flight.fuel_nm;
        for (int i = 0; i < 80; ++i) h.sim.handle_aircraft(e, 0.1);
        return std::array{e.heading_deg, e.speed_kts, fuel - e.flight.fuel_nm};
    };
    const auto calm = turned(false), hard = turned(true);
    CHECK(hard[0] > calm[0] + 20.0 && hard[1] < 650.0 && calm[1] > 699.0 && hard[2] > calm[2]);
}

// GR-100: propellers and rotors.
void propellers_and_rotors() {
    namespace f = game_flight;
    constexpr int ORION = 149, SUNDERLAND = 999000232, WALRUS = 999000230, SEAHAWK = 7542, HELIX = 999000021;
    Game g(scenario(Json::array({flying(1, ORION, "BLUE", 0, 0, 0, 300, 3000), flying(2, SUNDERLAND, "BLUE", 40, 0, 0, 150, 1000), flying(3, WALRUS, "BLUE", 80, 0, 0, 80, 1000),
        flying(4, SEAHAWK, "BLUE", 120, 0, 0, 120, 300), flying(5, HELIX, "BLUE", 160, 0, 0, 100, 300), unit(6, PERRY, "RED", 900, 900)})));
    CHECK(!g.said("lacks flight performance data"));
    const auto spec = [&](uint32_t id) -> const f::Spec& { return g.at(id).flight.spec; };
    const auto p = [&](uint32_t id) -> const f::Performance& { return spec(id).performance; };
    // Drag worked out from the top speed: least for the airliner's shape, more for a flying boat, most for a biplane.
    CHECK(p(1).parasite > 0.012 && p(1).parasite < 0.03 && p(2).parasite > 0.03 && p(2).parasite < 0.05 && p(3).parasite > p(2).parasite && p(3).parasite < 0.08);
    // At that speed there is no power left to climb or turn; slower there is.
    CHECK(std::abs(f::speed_change_kts(p(2), false, 1.0, p(2).usual_kg(), 182.0, 2000.0)) < 0.01 && f::sustained_g(p(2), false, p(2).usual_kg(), 110.0, 1000.0) > 1.5);
    // A propeller pulls less the faster it flies, a supercharger keeps its power up to a height.
    CHECK(f::thrust_n(p(3), false, 110.0, 0.0) < 0.75 * f::thrust_n(p(3), false, 75.0, 0.0) && f::thrust_n(p(3), false, 100.0, 1400.0) == f::thrust_n(p(3), false, 100.0, 0.0) &&
          f::thrust_n(p(3), false, 100.0, 4000.0) < 0.8 * f::thrust_n(p(3), false, 100.0, 0.0));
    // A helicopter needs the least power at middling speed, more in hover and more when fast.
    for (const uint32_t id : {4u, 5u}) {
        const auto needs = [&](double knots) { return f::rotor_power_needed_w(p(id), 1.0, p(id).usual_kg(), knots, 0.0); };
        CHECK(p(id).least_power_kts > 45.0 && p(id).least_power_kts < 80.0 && needs(0.0) > 1.3 * needs(p(id).least_power_kts) && needs(130.0) > 1.3 * needs(p(id).least_power_kts));
        CHECK(needs(0.0) < f::rotor_power_available_w(p(id), 0.0)); // It can hover.
        // Hovering burns more than waiting at a low speed, but not what full power would.
        const double hover = f::burn_per_hour(spec(id), 0.0, 100.0);
        CHECK(hover > f::burn_per_hour(spec(id), 60.0, 100.0) && hover < f::full_power_nm_h(spec(id), false, 0.0, 100.0));
        // Nearly still it does not spin on the spot.
        CHECK(f::turn_deg_per_sec(p(id), 1.2, 1.0) == 20.0);
    }
    // To throw off a missile it turns harder than usual, and that costs speed only while it is fast.
    const auto turned = [](bool evades) {
        Game h(scenario(Json::array({flying(1, SEAHAWK, "BLUE", 0, 0, 0, 140, 300), unit(3, PERRY, "RED", 900, 900)})));
        auto& e = h.at(1);
        e.ordered_heading_deg = 170.0; e.ordered_speed_kts = 140.0;
        if (evades) e.evading_missile_until_sec = 1.0e9;
        for (int i = 0; i < 50; ++i) h.sim.handle_aircraft(e, 0.1);
        return std::array{e.heading_deg, e.speed_kts};
    };
    const auto calm = turned(false), hard = turned(true);
    CHECK(hard[0] > calm[0] + 30.0 && calm[1] > 139.0 && hard[1] < 135.0 && hard[1] > p(4).least_power_kts - 5.0);
}

void aeroplane() {
    Game g(scenario(Json::array({flying(1, EAGLE, "BLUE", 0, 0, 90, 450, 6000), unit(2, KEFLAVIK, "BLUE", -100, 0), unit(3, PERRY, "RED", 900, 900)})));
    const auto spec = g.at(1).flight.spec;
    CHECK(g.at(1).flight.fuel_nm == spec.range_nm);
    // Turns and slows down over time, and never below its lowest speed.
    g.steer(Side::Blue, 1, 270.0f, 0.0f);
    CHECK(std::abs(std::remainder(g.at(1).heading_deg - 90.0, 360.0)) <= 1.5 && g.at(1).speed_kts > 440.0);
    g.run(120.0);
    CHECK(std::abs(g.at(1).heading_deg - 270.0) < 0.1 && std::abs(g.at(1).speed_kts - spec.minimum_kts) < 0.1 && g.said("flies no slower"));
    // An hour's flight at cruise speed takes that many miles of fuel.
    const double cruise = spec.bands[1].cruise;
    g.steer(Side::Blue, 1, 90.0f, static_cast<float>(cruise));
    g.run(120.0);
    const double fuel = g.at(1).flight.fuel_nm;
    g.run(600.0);
    CHECK(std::abs(fuel - g.at(1).flight.fuel_nm - cruise / 6.0) < 1.0);
    // Joker, then Bingo: it turns back by itself.
    auto& f = g.at(1).flight;
    f.fuel_nm = f.to_home_nm + f.reserve_nm() + 40.0;
    g.run(6.0);
    CHECK(g.said("joker") && !g.at(1).flight.returning_to);
    f.fuel_nm = f.to_home_nm + f.reserve_nm() - 5.0;
    g.run(6.0);
    CHECK(g.at(1).flight.returning_to == 2 && g.said("BINGO"));
    // The computer cannot call it off, its player can. It is not turned back again.
    g.steer(Side::Blue, 1, 90.0f, 500.0f, true);
    CHECK(g.at(1).flight.returning_to == 2);
    auto view = g.sim.build_snapshot(Side::Blue);
    const auto own = [&](uint32_t id) { for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == id && view.tracks[i].solution == ContactSolution::Exact) return view.tracks[i]; CHECK(false); return TrackState{}; };
    CHECK(own(1).has_flight && own(1).returning_to == 2 && own(1).home_id == 2 && own(1).fuel_pct > 0.0f && own(1).fuel_pct < 100.0f && own(1).endurance_min > 0.0f);
    CHECK(own(2).is_base && own(2).air_capacity == 40 && own(2).runway_m > 2000.0f);
    g.steer(Side::Blue, 1, 90.0f, static_cast<float>(cruise));
    CHECK(!g.at(1).flight.returning_to && g.at(1).flight.override_bingo);
    g.run(30.0);
    CHECK(!g.at(1).flight.returning_to);
    // Out of fuel is the end.
    g.at(1).flight.fuel_nm = 1.0;
    g.run(60.0);
    CHECK(!g.at(1).alive && g.said("out of fuel"));
}

void following() {
    // Too fast to stay beside a ship, it circles.
    Json plane = flying(1, ORION, "BLUE", -5, 0, 90, 200, 1000);
    plane["fuel_pct"] = 50;
    Game g(scenario(Json::array({plane, unit(2, PERRY, "BLUE", 0, 0, 90, 12), unit(3, PERRY, "RED", 900, 900)})));
    CHECK(std::abs(g.at(1).flight.fuel_nm / g.at(1).flight.capacity_nm() - 0.5) < 1e-6);
    CommandPacket c{};
    c.controlled_id = 1; c.set_follow = 1; c.follow_count = 1; c.follow[0] = 2; c.follow_nm = 3.0f;
    g.send(Side::Blue, c);
    g.run(600.0);
    for (int i = 0; i < 60; ++i) {
        g.run(20.0);
        CHECK(geo::distance(g.at(1), g.at(2)) < 6.0 && g.at(1).speed_kts > 100.0);
    }
}

void on_the_ground() {
    CHECK(refused(scenario(Json::array({unit(1, PERRY, "BLUE", 0, 0), parked(2, EAGLE, "BLUE", 1)})), "cannot operate from"));
    CHECK(refused(scenario(Json::array({unit(1, KEFLAVIK, "RED", 0, 0), parked(2, EAGLE, "BLUE", 1)})), "of its side"));
    CHECK(refused(scenario(Json::array({unit(1, KEFLAVIK, "BLUE", 0, 0), parked(2, PERRY, "BLUE", 1)})), "only an aircraft"));
    CHECK(refused(scenario(Json::array({unit(1, KILDINSTROY, "BLUE", 0, 0), parked(2, ORION, "BLUE", 1)})), "cannot operate from"));
    CHECK(refused(scenario(Json::array({unit(1, PERRY, "BLUE", 0, 0), parked(2, SEAHAWK, "BLUE", 1), parked(3, SEAHAWK, "BLUE", 1), parked(4, SEAHAWK, "BLUE", 1), parked(5, SEAHAWK, "BLUE", 1), parked(6, SEAHAWK, "BLUE", 1)})), "no room"));

    Json base = unit(1, KEFLAVIK, "BLUE", 0, 0);
    base["ready_aircraft"] = 0; // Only what is ordered here.
    Game g(scenario(Json::array({base, parked(2, EAGLE, "BLUE", 1), parked(3, EAGLE, "BLUE", 1, "ready"), unit(4, PERRY, "BLUE", 40, 0, 0, 10), parked(5, SEAHAWK, "BLUE", 4, "armed"), unit(6, PERRY, "RED", 300, 300)})));
    CHECK(g.sim.entities.size() == 3 && g.sim.aboard.size() == 3 && !g.find(2));
    // Unknown to the other side, listed for its own.
    CHECK(g.sim.build_snapshot(Side::Blue).aircraft.size() == 3 && g.sim.build_snapshot(Side::Red).aircraft.empty());
    g.air(Side::Red, 3, AirOrder::Launch);
    CHECK(!g.find(3));
    g.air(Side::Blue, 3, AirOrder::Launch);
    CHECK(g.find(3) && g.sim.aboard.size() == 2 && g.at(3).flight.fuel_nm > 100.0);
    // Arming, alert and five minutes more.
    g.air(Side::Blue, 2, AirOrder::Launch);
    const auto& size = g.aboard(2).unit.flight.spec.size;
    const double minutes = game_air_operations::arm_min(g.aboard(2).unit.load, size) + game_air_operations::alert_min(size, false) + 5.0;
    CHECK(g.aboard(2).unit.load == game_air_operations::Load::AirToAir && std::abs(g.aboard(2).work.minutes_left(g.sim.sim_time, g.aboard(2).unit.load, g.aboard(2).unit.flight.spec) - minutes) < 0.1);
    g.run(minutes * 60.0 - 30.0);
    CHECK(!g.find(2));
    g.run(60.0);
    CHECK(g.find(2));
    // Left alone it circles near its base, then lands, and is refuelled and armed anew.
    CHECK(std::hypot(east(g.at(3).lon), north(g.at(3).lat)) < 25.0);
    g.at(3).weapon_inventory.front().quantity = 0;
    g.air(Side::Blue, 3, AirOrder::Return);
    CHECK(g.at(3).flight.returning_to == 1);
    g.run(1200.0);
    CHECK(!g.find(3) && g.aboard(3).work.status == game_air_operations::Status::Turnaround && !g.aboard(3).work.armed);
    CHECK(g.aboard(3).unit.weapon_inventory.front().quantity > 0);
    g.run(3600.0);
    CHECK(g.aboard(3).work.status == game_air_operations::Status::Parked && g.aboard(3).unit.flight.fuel_nm >= g.aboard(3).unit.flight.spec.range_nm);
    // Ready for an hour, then it stands down.
    g.air(Side::Blue, 5, AirOrder::Prepare);
    g.run(3600.0);
    CHECK(g.aboard(5).work.status == game_air_operations::Status::Ready);
    g.run(3600.0);
    CHECK(g.aboard(5).work.status == game_air_operations::Status::Parked && g.said("stood down"));
    // Its ship takes it down with her.
    g.at(4).alive = false;
    g.sim.tick(0.25);
    CHECK(!g.sim.find_aboard(5) && g.said("lost aboard"));
}

void high_seas() {
    const auto file = scenario(Json::array({unit(1, PERRY, "BLUE", 0, 0, 0, 10), parked(2, SEAHAWK, "BLUE", 1, "ready"), unit(3, PERRY, "RED", 300, 300)}), 7);
    int crashes = 0;
    for (int i = 0; i < 12; ++i) {
        Game g(file);
        g.sim.damage_rolls += static_cast<uint32_t>(i) * 7919u;
        g.air(Side::Blue, 2, AirOrder::Launch);
        CHECK(!g.find(2) && g.said("the sea is too high"));
        g.air(Side::Blue, 2, AirOrder::Launch, true);
        CHECK(!g.sim.find_aboard(2));
        crashes += !g.find(2);
    }
    CHECK(crashes > 0 && crashes < 12);
}

void diversion() {
    // Home is gone while it is on its way: the next one will do.
    Game g(scenario(Json::array({unit(1, PERRY, "BLUE", 0, 0), unit(2, PERRY, "BLUE", 30, 0), flying(3, SEAHAWK, "BLUE", -10, 0, 270, 90, 300), unit(4, PERRY, "RED", 300, 300)})));
    g.air(Side::Blue, 3, AirOrder::Return);
    CHECK(g.at(3).flight.returning_to == 1);
    g.at(1).alive = false;
    g.run(1.0);
    CHECK(g.at(3).flight.returning_to == 2 && g.said("diverts to"));
    g.run(1800.0);
    CHECK(g.sim.find_aboard(3) && g.aboard(3).host_id == 2);
}

// GR-048: a missile comes before the way home, and does not end it.
void under_fire() {
    Game g(scenario(Json::array({unit(1, PERRY, "BLUE", 0, 0), flying(2, SEAHAWK, "BLUE", 30, 0, 270, 100, 300), unit(3, PERRY, "RED", 300, 300)})));
    g.air(Side::Blue, 2, AirOrder::Return);
    g.run(10.0);
    CHECK(std::abs(std::remainder(g.at(2).heading_deg - 270.0, 360.0)) < 5.0);
    ComputerCommander guard;
    CHECK(guard.protect(g.sim.build_snapshot(Side::Blue)).empty()); // Nothing to say while nobody fires.
    int ordered = 0;
    for (int i = 0; i < 120; ++i) { // Half a minute under a missile's radar.
        g.at(2).guided_on_until_sec = g.sim.sim_time + 1.0; g.at(2).guided_on_deg = 270.0;
        for (const auto& c : guard.protect(g.sim.build_snapshot(Side::Blue))) { CHECK(c.evading_missile); g.send(Side::Blue, c); ++ordered; }
        g.sim.tick(0.25);
    }
    CHECK(ordered >= 5 && g.at(2).throws_off_missile(g.sim.sim_time) && g.at(2).flight.returning_to == 1);
    CHECK(std::abs(std::abs(std::remainder(g.at(2).heading_deg - 270.0, 360.0)) - 90.0) < 5.0); // Across its path.
    g.run(1800.0);
    CHECK(g.sim.find_aboard(2) && g.aboard(2).host_id == 1);
}

// GR-053: ground, low flight and hovering. East of the origin 40 nm of sea, then hills up to 600 m
// for 20 nm, a mountain up to 2,500 m for 10 nm, and lowland up to 50 m.
std::shared_ptr<LandHeights> hills() {
    std::vector<char> bytes{'H', 'M', 'P', 'L', 'A', 'N', 'D', 'H'}, data;
    const auto number = [](std::vector<char>& out, uint32_t value, int size) { for (int i = 0; i < size; ++i) out.push_back(static_cast<char>(value >> (8 * i))); };
    number(bytes, 1, 2); number(bytes, 3, 2);
    for (const uint32_t edge : {50u, 600u, 2500u}) number(bytes, edge, 2);
    const auto put = [&](int band, int cells) { for (; cells > 0; cells -= 255) { data.push_back(static_cast<char>(band)); data.push_back(static_cast<char>(std::min(cells, 255))); } };
    std::vector<uint32_t> offsets{0};
    for (int piece = 0; piece < SeaDepths::HEIGHT * 12; ++piece) {
        if (piece % 12 == 6) { put(0, 40); put(2, 20); put(3, 10); put(1, 1730); } else put(0, 1800);
        offsets.push_back(static_cast<uint32_t>(data.size()));
    }
    for (const uint32_t offset : offsets) number(bytes, offset, 4);
    bytes.insert(bytes.end(), data.begin(), data.end());
    auto map = std::make_shared<LandHeights>();
    std::string problem;
    CHECK(map->read(bytes, problem) && map->at(0.0, 0.1).to_m == 0.0 && map->at(0.0, 0.8).to_m == 600.0 && map->at(0.0, 1.1).from_m == 600.0);
    SeaDepths sea;
    CHECK(!sea.read(bytes, problem)); // Another kind of file.
    return map;
}
void low_flight() {
    namespace low = game_low_flight;
    CHECK(low::crash_pct(150, 0, true, true) == 0.0 && low::crash_pct(250, 0, false, false) == 1.0 && low::crash_pct(300, 0, false, false) == 2.0);
    CHECK(low::crash_pct(650, 0, false, true) == 10.0); // The example in 4.5.2.
    CHECK(low::crash_pct(500, 7, true, false) == 9.0 && low::crash_pct(500, 600, false, false) == 10.0);
    CHECK(std::abs(1.0 - std::pow(1.0 - low::chance_each_throw(8.0), 6.0) - 0.08) < 1e-9);

    const auto map = hills();
    const auto start = [&](int type, double x, double course, double speed, double altitude, const char* rain = "none", const char* light = "day") {
        auto file = scenario(Json::array({flying(1, type, "BLUE", x, 0, course, speed, altitude)}));
        file["map"] = {{"center_lat", 0.0}, {"center_lon", 0.0}};
        file["environment"]["light"] = light;
        file["environment"]["game_sensor_environment"] = {{"rain", rain}};
        auto g = std::make_unique<Game>(file);
        g->sim.use_land_heights(map);
        return g;
    };
    const auto lowest_clearance = [](Game& g, double seconds) {
        double least = 1e9;
        for (double t = 0; t < seconds && g.find(1) && g.at(1).alive; t += 0.25) {
            g.sim.tick(0.25);
            const auto ground = g.sim.ground_at(geo::place(g.at(1)));
            if (ground.to_m > 0.0) least = std::min(least, g.at(1).vertical.altitude_m.value() - ground.to_m);
        }
        return least;
    };
    // Ordered to 300 m it climbs in time, keeps clear and comes down again.
    for (const int type : {EAGLE, ORION, SEAHAWK}) {
        const double speed = type == EAGLE ? 480 : type == ORION ? 250 : 120;
        auto g = start(type, 0, 90, speed, 300);
        g->at(1).vertical.ordered_elevation_m = 300.0;
        const double least = lowest_clearance(*g, 85.0 / speed * 3600.0);
        CHECK(g->at(1).alive && least >= 100.0);
        CHECK(g->said("climbs over high ground") && g->at(1).low.where == low::Where::No && !g->said("% risk of a crash every"));
        lowest_clearance(*g, 600.0);
        CHECK(std::abs(g->at(1).vertical.altitude_m.value() - 300.0) < 5.0);
        CHECK(*g->at(1).vertical.ordered_elevation_m == 300.0); // The order stands.
    }
    // Between the hills by day. The helicopter takes no risk by it.
    {
        auto g = start(SEAHAWK, 45, 90, 120, 60);
        CHECK(g->said("the ground is higher there") && g->at(1).vertical.altitude_m == 660.0);
        g->at(1).vertical.ordered_elevation_m = 60.0;
        g->run(60.0);
        CHECK(g->at(1).low.where == low::Where::Hills && std::abs(g->at(1).vertical.altitude_m.value() - 660.0) < 5.0);
        const auto view = g->sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
            CHECK(view.tracks[i].low_flight == 2 && view.tracks[i].crash_risk_pct == 0.0f && view.tracks[i].ground_m == 600.0f && view.tracks[i].climbs_over_ground);
        for (const auto& weapon : g->at(1).weapon_inventory) CHECK(!Simulation::low_launch_refusal(g->at(1), weapon)); // Torpedoes may go.
    }
    // At night, without anything to see the ground by, it stays above them.
    {
        auto g = start(SEAHAWK, 45, 90, 120, 60, "none", "night");
        g->at(1).vertical.ordered_elevation_m = 60.0;
        g->run(60.0);
        CHECK(g->at(1).low.where == low::Where::No && g->at(1).vertical.altitude_m.value() >= 715.0 && g->said("cannot see the ground"));
    }
    // Very low over the sea: the risk, what it may fire, and the speed of sound.
    {
        auto g = start(EAGLE, -200, 0, 500, 25);
        g->at(1).vertical.ordered_elevation_m = 25.0;
        g->run(10.0);
        CHECK(g->at(1).low.where == low::Where::Sea && g->said("very low over the sea: 5% risk"));
        for (const auto& weapon : g->at(1).weapon_inventory)
            CHECK((Simulation::low_launch_refusal(g->at(1), weapon) == nullptr) == (weapon.name.find("AIM-9") != std::string::npos));
        g->at(1).vertical.ordered_elevation_m = 200.0;
        g->run(30.0);
        CHECK(g->at(1).low.where == low::Where::No && !Simulation::low_launch_refusal(g->at(1), g->at(1).weapon_inventory.front()));
    }
    // 5% in three minutes, and 1% more after each: 70 to 90 of 400 are lost in nine minutes.
    {
        Json many = Json::array();
        for (int i = 1; i <= 200; ++i) many.push_back(flying(i, EAGLE, "BLUE", -300, i, 270, 500, 25));
        Game g(scenario(many));
        for (auto& e : g.sim.entities) e.vertical.ordered_elevation_m = 25.0;
        g.run(540.0, 0.5);
        const auto lost = std::count_if(g.sim.entities.begin(), g.sim.entities.end(), [](const Entity& e) { return !e.alive; });
        CHECK(lost >= 20 && lost <= 53); // 17% expected, 34 of 200; three standard deviations each way are 18 and 50.
        CHECK(g.said("flew into the sea"));
    }
    // It lands at a base among the hills, and takes off again.
    {
        auto file = scenario(Json::array({flying(1, EAGLE, "BLUE", 5, 0, 90, 480, 6000), parked(3, SEAHAWK, "BLUE", 2, "ready")}));
        file["map"] = {{"center_lat", 0.0}, {"center_lon", 0.0}};
        file["units"].push_back({{"unit_id", 2}, {"ship_id", KEFLAVIK}, {"name", "Base"}, {"side", "BLUE"}, {"position", {{"x_nm", 50}, {"y_nm", 0}}}});
        Game g(file);
        g.sim.use_land_heights(map);
        g.air(Side::Blue, 1, AirOrder::Return); g.air(Side::Blue, 3, AirOrder::Launch);
        g.run(1500.0);
        CHECK(g.sim.find_aboard(1) && g.find(3) && g.at(3).alive);
        g.steer(Side::Blue, 3, 0, 120);
        g.run(600.0);
        CHECK(g.at(3).vertical.altitude_m.value() >= 600.0);
    }
}
void hovering() {
    auto file = scenario(Json::array({unit(1, PERRY, "BLUE", 0, 0), flying(2, SEA_KING, "RED", 12, 0, 0, 0, 15), unit(3, PERRY, "BLUE", 30, 30)}));
    Game g(file);
    auto& helicopter = g.at(2);
    helicopter.vertical.ordered_elevation_m = 15.0;
    g.run(2.0);
    CHECK(helicopter.hovers() && helicopter.low.where == game_low_flight::Where::Sea);
    auto& contact = g.sim.blue_contacts[2];
    contact.target_id = 2; contact.motion_known = true; contact.estimated_speed_kts = 0.0;
    for (const auto& weapon : g.at(1).weapon_inventory) if (weapon.name.find("Harpoon") != std::string::npos) {
        CHECK(g.sim.rated_against(g.at(1), weapon, helicopter));
        contact.estimated_speed_kts = 60.0; CHECK(!g.sim.rated_against(g.at(1), weapon, helicopter));
        contact.estimated_speed_kts = 0.0; contact.motion_known = false; CHECK(!g.sim.rated_against(g.at(1), weapon, helicopter));
    }
    // A Harpoon finds it only while it stands still.
    const auto harpoon = [&](bool leaves) {
        Game f(file);
        auto& c = f.sim.blue_contacts[2];
        c.target_id = 2; c.public_handle = 77; c.contact_type = "air"; c.classified = true; c.affiliation = ContactAffiliation::Hostile;
        c.kind = ContactKind::ActiveRadar; c.fcs_quality = FireControlQuality::Positional; c.motion_known = true;
        to_east(c.estimated_lon) = 12; c.uncertainty_major_nm = c.uncertainty_minor_nm = 0.2; c.last_update_sec = c.last_evidence_sec = f.sim.sim_time;
        f.at(2).vertical.ordered_elevation_m = 15.0; f.at(2).ordered_speed_kts = 0.0; f.at(2).doctrine[DoctrineField::AutoChaff] = 0;
        auto& ship = f.at(1);
        const auto weapon = std::find_if(ship.weapon_inventory.begin(), ship.weapon_inventory.end(), [](const auto& w) { return w.name.find("Harpoon") != std::string::npos; });
        CHECK(f.sim.launch_single_missile(ship, f.at(2), *weapon, false));
        if (leaves) { f.at(2).ordered_speed_kts = 100.0; f.at(2).vertical.ordered_elevation_m = 200.0; }
        f.run(150.0);
        return !f.find(2) || !f.at(2).alive;
    };
    CHECK(harpoon(false) && !harpoon(true));
    // Too high to hover.
    Game high(scenario(Json::array({flying(1, SEAHAWK, "BLUE", 0, 0, 0, 100, 2500)})));
    high.steer(Side::Blue, 1, 0, 0);
    high.run(120.0);
    CHECK(high.at(1).speed_kts > 40.0 && high.said("flies no slower than"));
    // Ships run into it when the dice say so: 18 or more of two ten-sided ones for these sizes, 6 times in 100.
    int struck = 0;
    for (uint32_t i = 0; i < 100; ++i) {
        const uint32_t ship = 10 + i, helicopter = 210 + i;
        Game c(scenario(Json::array({unit(static_cast<int>(ship), PERRY, "BLUE", 0, 0, 0, 0), flying(static_cast<int>(helicopter), SEA_KING, "BLUE", 0.02, 0, 0, 0, 15)})));
        c.at(helicopter).vertical.ordered_elevation_m = 15.0;
        c.run(1.0);
        if (c.at(helicopter).alive) continue;
        ++struck;
        CHECK(c.said("was run into while it hovered") && c.at(ship).alive && !c.at(ship).joined_id);
    }
    CHECK(struck >= 1 && struck <= 14);
}
// The shipped map: known heights, and every scenario's aircraft clear the ground.
void shipped_heights() {
    auto world = std::make_shared<LandHeights>();
    std::string problem;
    CHECK(world->load(root / LandHeights::MAP_FILE, problem));
    CHECK(world->at(66.0, 5.0).to_m == 0.0 && world->at(27.99, 86.93).to_m >= 6000.0 && world->at(61.64, 8.31).to_m >= 1500.0 && world->at(52.5, 13.4).to_m <= 100.0);
    auto file = scenario(Json::array({flying(1, EAGLE, "BLUE", 0, 0, 90, 480, 15)}));
    file["map"] = {{"center_lat", 61.5}, {"center_lon", 3.0}};
    Game g(file);
    g.sim.use_land_heights(world);
    g.at(1).vertical.ordered_elevation_m = 200.0;
    double highest = 0.0;
    for (int i = 0; i < 6000; ++i) {
        g.sim.tick(0.25);
        const double altitude = g.at(1).vertical.altitude_m.value();
        highest = std::max(highest, altitude);
        CHECK(g.at(1).alive && altitude >= g.sim.ground_at(geo::place(g.at(1))).to_m);
    }
    CHECK(highest > 1500.0);
}

// GR-050: a base always has an aircraft at Ready 5, though none waits longer than an hour.
// GR-017: a passive position can be far off. The guidance radar then has nothing to guide on.
void nothing_to_guide_on() {
    const auto launches = [](double claimed_nm) {
        Game g(scenario(Json::array({unit(1, PERRY, "BLUE", 0, 0), flying(2, ORION, "RED", 0, 150, 90, 300, 6000)})));
        CommandPacket on{};
        on.controlled_id = 1; on.emcon_order = EmconModeOrder::Active;
        g.send(Side::Blue, on);
        auto& ship = g.at(1);
        auto& plane = g.at(2);
        to_north(plane.lat) = claimed_nm < 0.0 ? 15.0 : 150.0;
        auto& c = g.sim.blue_contacts[2];
        c.created_sec = -1.0e4; // Long enough ago for the combat system (GR-128).
        c.target_id = 2; c.contact_type = "air"; c.classified = true; c.kind = ContactKind::PassiveFix; c.fcs_quality = FireControlQuality::Positional;
        to_east(c.estimated_lon) = 0.0; to_north(c.estimated_lat) = 15.0; c.last_update_sec = c.last_evidence_sec = g.sim.sim_time; c.affiliation = ContactAffiliation::Hostile;
        for (const auto& w : ship.weapon_inventory)
            if (w.role == "surface_to_air") return g.sim.gr017_refusal(ship, plane, w, Munition::Sam, false);
        return std::string("no missile");
    };
    CHECK(launches(15.0).find("cannot find the target") != std::string::npos);
    CHECK(launches(-1.0).empty());
}

void ready_watch() {
    namespace air = game_air_operations;
    const auto file = [](Json base) {
        return scenario(Json::array({base, parked(2, EAGLE, "BLUE", 1, "ready"), parked(3, EAGLE, "BLUE", 1), parked(4, EAGLE, "BLUE", 1, "armed"), unit(5, PERRY, "RED", 300, 0)}));
    };
    const auto ready = [](Game& g) { int n = 0; for (const auto& s : g.sim.aboard) n += s.work.status == air::Status::Ready; return n; };
    Game g(file(unit(1, KEFLAVIK, "BLUE", 0, 0)));
    for (int minute = 0; minute < 300; ++minute) { g.run(60.0, 1.0); CHECK(ready(g) >= 1 && ready(g) <= 2); }
    CHECK(g.said("takes over Ready 5 on"));
    // An armed Eagle that has just been on watch is sooner back than an Orion that is still to be armed.
    Game m(scenario(Json::array({unit(1, KEFLAVIK, "BLUE", 0, 0), parked(2, EAGLE, "BLUE", 1, "ready"), parked(3, EAGLE, "BLUE", 1, "armed"), parked(4, ORION, "BLUE", 1), unit(5, PERRY, "RED", 300, 0)})));
    for (int minute = 0; minute < 300; ++minute) { m.run(60.0, 1.0); CHECK(ready(m) >= 1); }
    // Several leave on one order each, given together. The next is then made ready by itself.
    Game l(file(unit(1, KEFLAVIK, "BLUE", 0, 0)));
    for (const uint32_t id : {2u, 4u}) l.air(Side::Blue, id, AirOrder::Launch);
    l.run(60.0 * 50.0, 0.5);
    CHECK(l.find(2) && l.find(4) && l.aboard(3).work.prepare && !l.aboard(3).work.launch);
    // None, when the scenario says so, and the aircraft stands down as before.
    Json quiet = unit(1, KEFLAVIK, "BLUE", 0, 0);
    quiet["ready_aircraft"] = 0;
    Game q(file(quiet));
    q.run(3700.0, 1.0);
    CHECK(ready(q) == 0 && q.said("waited an hour at Ready 5"));
    quiet["ready_aircraft"] = 1000;
    CHECK(refused(file(quiet), "ready_aircraft"));
}

// GR-055: a helicopter takes fuel from a ship under way.
void refuelling() {
    const auto file = [](int helicopter, double knots) {
        Json one = flying(1, helicopter, "BLUE", 0, 3, 90, 100, 300), two = flying(4, SEAHAWK, "BLUE", 0, -2, 90, 100, 300);
        one["fuel_pct"] = 40; two["fuel_pct"] = 40;
        return scenario(Json::array({one, unit(2, SLAVA, "BLUE", 0, 0, 90, knots), unit(3, PERRY, "BLUE", 30, 0), two, unit(5, SLAVA, "RED", 200, 200)}));
    };
    for (const double knots : {0.0, 20.0}) {
        Game g(file(SEAHAWK, knots));
        const double full = g.at(1).flight.capacity_nm();
        g.air(Side::Blue, 1, AirOrder::Refuel, false, 5);
        CHECK(g.said("no fuel to be had there") && !g.at(1).flight.refuel_from);
        g.air(Side::Blue, 1, AirOrder::Refuel); // The nearest: a ship it could not land on.
        CHECK(g.at(1).flight.refuel_from == 2);
        for (int i = 0; i < 2400 && g.at(1).flight.refuel_since_sec < 0.0; ++i) g.sim.tick(0.25);
        CHECK(g.at(1).flight.refuel_since_sec > 0.0 && geo::distance(g.at(1), g.at(2)) < 0.12);
        g.air(Side::Blue, 4, AirOrder::Refuel, false, 2); // One at a time.
        const double before = g.at(1).flight.fuel_nm;
        g.run(445.0);
        CHECK(g.at(4).flight.refuel_since_sec < 0.0 && g.at(4).flight.refuel_from == 2);
        CHECK(std::abs(g.at(1).flight.fuel_nm - (before + full) / 2.0) < 3.0);
        const auto view = g.sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
            CHECK(view.tracks[i].can_refuel && view.tracks[i].refuel_from == 2 && std::abs(view.tracks[i].refuel_min - 7.5f) < 0.2f);
        g.run(460.0);
        CHECK(!g.at(1).flight.refuel_from && g.at(1).flight.fuel_nm > 0.99 * full && g.said("tanks full"));
        g.run(120.0);
        CHECK(g.at(4).flight.refuel_since_sec > 0.0);
        g.run(200.0);
        const double part = g.at(4).flight.fuel_nm;
        const double began = g.at(4).flight.refuel_began_nm, share = (g.sim.sim_time - g.at(4).flight.refuel_since_sec) / 900.0;
        CHECK(share > 0.2 && share < 0.4 && std::abs(part - began - (full - began) * share) < 1.0);
        g.steer(Side::Blue, 4, 0, 100); // A new course breaks it off; what it has taken stays.
        CHECK(!g.at(4).flight.refuel_from && std::abs(g.at(4).flight.fuel_nm - part) < 1.0 && g.said("broken off"));
        CHECK(!g.said("AIRCRAFT LOST"));
    }
    Game g(file(1808, 10.0)); // A Hormone has no gear for it.
    g.air(Side::Blue, 1, AirOrder::Refuel, false, 2);
    CHECK(g.said("cannot take fuel in the air") && !g.at(1).flight.refuel_from);
    Game lost(file(SEAHAWK, 10.0));
    lost.air(Side::Blue, 1, AirOrder::Refuel, false, 2);
    lost.at(2).alive = false;
    lost.run(2.0);
    CHECK(!lost.at(1).flight.refuel_from && lost.said("can no longer get fuel there"));
}

// GR-056: fuel from a tanker, by weight.
void tankers() {
    constexpr int TANKER = 999000117, TOMCAT = 10;
    namespace f = game_flight;
    CHECK(f::tanker_times(f::Size::Medium, f::BOOM) == std::pair(180.0, 180.0) && f::tanker_times(f::Size::Large, f::DROGUE) == std::pair(360.0, 1440.0));
    const auto file = [](int fighter, const char* gear, double tanker_pct = 60) {
        Json one = flying(1, fighter, "BLUE", 0, 40, 90, 420, 6000), two = flying(2, TANKER, "BLUE", 0, 0, 90, 460, 8000);
        one["fuel_pct"] = 50; two["fuel_pct"] = tanker_pct; two["refuelling_gear"] = gear;
        return scenario(Json::array({one, two, unit(3, KEFLAVIK, "BLUE", 0, 100), unit(5, SLAVA, "RED", 900, 900)}));
    };
    const auto refuel = [&](int fighter, const char* gear, bool circling) {
        Game g(file(fighter, gear));
        if (circling) {
            RoutePacket route{};
            route.controlled_id = 2; route.count = 1; to_east(route.lon[0]) = 20; to_north(route.lat[0]) = 0; route.orders[0].hold_min = 600;
            CHECK(g.sim.order_route(Side::Blue, route));
        }
        g.air(Side::Blue, 1, AirOrder::Refuel);
        CHECK(g.at(1).flight.refuel_from == 2);
        for (int i = 0; i < 8000 && g.at(1).flight.refuel_since_sec < 0.0; ++i) g.sim.tick(0.25);
        CHECK(g.at(1).flight.refuel_since_sec > 0.0);
        auto &a = g.at(1).flight, &b = g.at(2).flight;
        const double kilos = a.fuel_nm * a.spec.kg_per_nm + b.fuel_nm * b.spec.kg_per_nm, began = a.fuel_nm, seconds = a.refuel_hookup_sec + a.refuel_fill_sec;
        g.run(150.0);
        CHECK(a.fuel_nm < began); // Still connecting.
        g.run(seconds - 140.0);
        CHECK(!a.refuel_from && a.fuel_nm > 0.98 * a.capacity_nm() && g.said("tanks full") && !g.said("hose let go"));
        const double left = a.fuel_nm * a.spec.kg_per_nm + b.fuel_nm * b.spec.kg_per_nm;
        CHECK(left < kilos && left > kilos - 3000.0); // Only what both burned is gone.
        return seconds;
    };
    CHECK(refuel(EAGLE, "boom", false) == 360.0 && refuel(EAGLE, "boom", true) == 360.0);
    CHECK(refuel(TOMCAT, "drogue", false) == 540.0 && refuel(TOMCAT, "drogue", true) == 540.0);
    Game wrong(file(EAGLE, "drogue"));
    wrong.air(Side::Blue, 1, AirOrder::Refuel, false, 2);
    CHECK(wrong.said("no fuel to be had there"));
    wrong.air(Side::Blue, 1, AirOrder::Refuel);
    CHECK(wrong.said("no tanker in the air") && !wrong.at(1).flight.refuel_from);
    // It keeps what it needs to get home.
    Game low(file(EAGLE, "boom", 13.5));
    low.run(1.0);
    low.air(Side::Blue, 1, AirOrder::Refuel, false, 2);
    low.run(1500.0);
    CHECK(low.said("no more fuel to give") && low.at(2).alive && low.at(2).flight.fuel_nm > low.at(2).flight.to_home_nm);
    CHECK(refused(file(EAGLE, "hose"), "refuelling gear"));
    // A tanker does not stand watch.
    Json base = unit(3, KEFLAVIK, "BLUE", 0, 0);
    Game watch(scenario(Json::array({base, parked(2, TANKER, "BLUE", 3), unit(5, SLAVA, "RED", 900, 900)})));
    watch.run(5.0);
    CHECK(!watch.aboard(2).work.prepare);
}

// GR-057: catapults, arresting gear and wind over the deck.
void carriers() {
    namespace air = game_air_operations;
    constexpr int NIMITZ = 999000118, KIEV = 999000119, TOMCAT = 10, INTRUDER = 999000125, FORGER = 999000126;
    CHECK(std::abs(air::deck_wind_kts(270, 20, 270, 15) - 35.0) < 1e-9 && std::abs(air::deck_wind_kts(90, 20, 270, 15) - 5.0) < 1e-9 && std::abs(air::deck_wind_kts(0, 20, 270, 15) - 20.0) < 1e-9);
    // Timing. A dual deck launches from its bow while others land; other decks do one thing at a time.
    air::Host dual;
    dual.capacity = 50; dual.spots = 4; dual.deck = air::Deck::Dual; dual.catapults = 4; dual.bow_catapults = 2; dual.arresting_gear = true;
    dual.leaves(air::Way::Catapult, 0.0);
    CHECK(!dual.may_leave(air::Way::Catapult, 29.0) && dual.may_leave(air::Way::Catapult, 30.0) && dual.may_land(air::Way::Wire, 0.0));
    dual.lands(air::Way::Wire, 30.0);
    CHECK(!dual.may_land(air::Way::Wire, 89.0) && dual.may_land(air::Way::Wire, 90.0) && dual.may_leave(air::Way::Catapult, 30.0));
    dual.leaves(air::Way::Catapult, 30.0);
    CHECK(!dual.may_leave(air::Way::Catapult, 89.0) && dual.may_leave(air::Way::Catapult, 90.0));
    air::Host angled = dual;
    angled = {}; angled.capacity = 30; angled.spots = 6; angled.deck = air::Deck::Angled; angled.catapults = 1; angled.arresting_gear = true;
    angled.lands(air::Way::Wire, 0.0);
    CHECK(!angled.may_leave(air::Way::Catapult, 59.0) && angled.may_leave(air::Way::Catapult, 60.0));
    angled.leaves(air::Way::FlyOff, 100.0);
    CHECK(!angled.may_leave(air::Way::Catapult, 129.0) && !angled.may_land(air::Way::Wire, 129.0) && !angled.may_land(air::Way::Pad, 129.0) && angled.may_leave(air::Way::FlyOff, 130.0));
    angled.landing_until_sec = 140.0;
    CHECK(!angled.may_leave(air::Way::FlyOff, 135.0)); // Whoever lands goes first.

    const auto file = [](Json extra, double course, double speed, Json wind = {}, int sea = 1) {
        Json units = Json::array({unit(1, NIMITZ, "BLUE", 0, 0, course, speed), unit(9, SLAVA, "RED", 900, 900)});
        for (auto& u : extra) units.push_back(u);
        Json s = scenario(units, sea);
        if (!wind.is_null()) s["environment"].update(wind);
        return s;
    };
    const Json west{{"wind_from_deg", 270}, {"wind_kts", 14}};
    // She turns into the wind for the launch and goes back to her course after it.
    Game g(file(Json::array({parked(2, TOMCAT, "BLUE", 1, "ready"), parked(3, INTRUDER, "BLUE", 1, "ready")}), 90, 12, west));
    g.air(Side::Blue, 2, AirOrder::Launch);
    CHECK(!g.find(2) && g.said("steers for flying: course 270"));
    g.run(20.0);
    auto view = g.sim.build_snapshot(Side::Blue);
    CHECK(view.wind_from_deg == 270.0f && view.wind_kts == 14.0f && view.aircraft.at(0).waits_for_wind);
    for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
        CHECK(view.tracks[i].steers_for_flying && view.tracks[i].catapults == 4 && view.tracks[i].arresting_gear && view.tracks[i].ordered_heading_deg == 90.0f && view.tracks[i].deck_wind_kts < 30.0f);
    const auto red = g.sim.build_snapshot(Side::Red);
    for (size_t i = 0; i < red.track_count; ++i) if (red.tracks[i].solution != ContactSolution::Exact) CHECK(!red.tracks[i].catapults && red.tracks[i].deck_wind_kts == 0.0f && !red.tracks[i].steers_for_flying);
    for (int i = 0; i < 4000 && !g.find(2); ++i) g.sim.tick(0.25);
    CHECK(g.find(2) && std::abs(std::remainder(g.at(1).heading_deg - 270.0, 360.0)) < 60.0 && g.sim.deck_wind(g.at(1)) >= 30.0);
    CHECK(std::abs(std::remainder(g.at(2).heading_deg - g.at(1).heading_deg, 360.0)) < 1.0);
    g.run(900.0);
    CHECK(g.said("back to the ordered course") && std::abs(g.at(1).heading_deg - 90.0) < 1.0 && std::abs(g.at(1).speed_kts - 12.0) < 0.5);
    // And again when it comes home.
    g.air(Side::Blue, 2, AirOrder::Return);
    CHECK(g.at(2).flight.returning_to == 1);
    for (int i = 0; i < 12000 && g.find(2); ++i) g.sim.tick(0.25);
    CHECK(!g.find(2) && g.sim.find_aboard(2) && g.said("landed on BLUE1") && g.sim.deck_wind(g.at(1)) >= 29.0);

    // A course and speed that will do are kept.
    Game steady(file(Json::array({parked(2, TOMCAT, "BLUE", 1, "ready"), parked(3, INTRUDER, "BLUE", 1, "ready")}), 280, 20, west));
    steady.air(Side::Blue, 2, AirOrder::Launch);
    steady.air(Side::Blue, 3, AirOrder::Launch);
    CHECK(steady.find(2) && !steady.find(3));
    steady.run(32.0);
    CHECK(steady.find(3) && std::abs(steady.at(1).heading_deg - 280.0) < 0.1);
    // In a calm she makes the wind herself.
    Game calm(file(Json::array({parked(2, TOMCAT, "BLUE", 1, "ready")}), 0, 10));
    calm.air(Side::Blue, 2, AirOrder::Launch);
    for (int i = 0; i < 4000 && !calm.find(2); ++i) calm.sim.tick(0.25);
    CHECK(calm.find(2) && calm.at(1).speed_kts >= 30.0 && std::abs(std::remainder(calm.at(1).heading_deg, 360.0)) < 0.1);
    // Too slow for it: nobody leaves, and nobody waits for her in the air.
    Game slow(file(Json::array({parked(2, TOMCAT, "BLUE", 1, "ready"), flying(3, TOMCAT, "BLUE", 0, 30, 0, 420, 6000), unit(4, KEFLAVIK, "BLUE", 0, 200)}), 0, 10));
    slow.at(1).max_speed_kts = 20.0;
    slow.air(Side::Blue, 2, AirOrder::Launch);
    slow.run(300.0);
    CHECK(!slow.find(2) && slow.said("cannot make 30 kt") && slow.at(1).speed_kts < 11.0);
    slow.air(Side::Blue, 3, AirOrder::Return);
    CHECK(slow.at(3).flight.returning_to == 4);

    // Forgers and helicopters need no wind. One Forger every half minute.
    const auto kiev = [](Json extra) {
        Json units = Json::array({unit(1, KIEV, "RED", 0, 0, 90, 12), unit(9, PERRY, "BLUE", 900, 900)});
        for (auto& u : extra) units.push_back(u);
        return scenario(units);
    };
    Game k(kiev(Json::array({parked(2, FORGER, "RED", 1, "ready"), parked(3, FORGER, "RED", 1, "ready"), parked(4, 999000021, "RED", 1, "ready")})));
    k.air(Side::Red, 2, AirOrder::Launch); k.air(Side::Red, 3, AirOrder::Launch); k.air(Side::Red, 4, AirOrder::Launch);
    CHECK(k.find(2) && !k.find(3) && k.find(4) && k.at(1).flying_course_deg < 0.0);
    k.run(31.0);
    CHECK(k.find(3));
    k.air(Side::Red, 2, AirOrder::Return);
    for (int i = 0; i < 8000 && k.find(2); ++i) k.sim.tick(0.25);
    CHECK(k.sim.find_aboard(2) && k.said("landed on RED1"));
    // Who can use which deck.
    CHECK(refused(kiev(Json::array({parked(2, 842, "RED", 1)})), "cannot operate from"));
    CHECK(refused(file(Json::array({parked(2, EAGLE, "BLUE", 1)}), 0, 10), "cannot operate from"));
    CHECK(refused(file(Json::array({}), 0, 10, {{"wind_kts", 12}}), "needs wind_from_deg"));
    CHECK(refused(file(Json::array({}), 0, 10, {{"wind_from_deg", 400}}), "wind_from_deg"));
    Game usual(file(Json::array({}), 0, 10, {{"wind_from_deg", 90}}, 4));
    CHECK(usual.sim.wind_kts == air::usual_wind_kts(4));
    // The example scenario loads and flies.
    Simulation two; miles::map = {};
    CHECK(miles::load(two, (root / "tests/scenarios/two_carriers.json").string().c_str(), root));
}

// GR-018: a missile starts at the height of whatever launches it.
void launch_height() {
    const auto fire = [](Json shooter, Json target, const char* missile) {
        auto g = std::make_unique<Game>(scenario(Json::array({std::move(shooter), std::move(target)})));
        CommandPacket c{};
        c.controlled_id = 1; c.emcon_order = EmconModeOrder::Active; c.target_speed_kts = static_cast<float>(g->at(1).speed_kts);
        g->send(Side::Blue, c);
        g->run(60.0);
        c.emcon_order = EmconModeOrder::Preserve; c.fire_missile = 1;
        c.target_contact_handle = g->sim.blue_contacts.at(2).public_handle;
        const auto view = g->sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
            for (size_t w = 0; w < view.tracks[i].weapon_count; ++w)
                if (std::string(view.tracks[i].weapons[w].name).find(missile) != std::string::npos) c.weapon_slot = view.tracks[i].weapons[w].weapon_id;
        CHECK(g->sim.queue_command(Side::Blue, c));
        g->sim.tick(0.01);
        return g;
    };
    const auto shot = [](Game& g) -> Entity* { for (auto& e : g.sim.entities) if (e.is_missile && e.side == Side::Blue) return &e; return nullptr; };

    auto phoenix = fire(flying(1, 10, "BLUE", 0, 0, 0, 500, 7000), flying(2, ORION, "RED", 0, 40, 180, 250, 3000), "AIM-54");
    CHECK(shot(*phoenix) && std::abs(*shot(*phoenix)->vertical.altitude_m - 7000.0) < 50.0);
    phoenix->run(20.0);
    CHECK(shot(*phoenix) && *shot(*phoenix)->vertical.altitude_m == 3000.0); // Then goes to its target's.

    auto harpoon = fire(flying(1, ORION, "BLUE", 0, 0, 0, 300, 5000), unit(2, SLAVA, "RED", 0, 40), "Harpoon");
    CHECK(shot(*harpoon) && std::abs(*shot(*harpoon)->vertical.altitude_m - 5000.0) < 50.0);
    harpoon->run(5.0);
    CHECK(shot(*harpoon) && *shot(*harpoon)->vertical.altitude_m > 3000.0 && *shot(*harpoon)->vertical.altitude_m < 4500.0);
    harpoon->run(45.0);
    CHECK(shot(*harpoon) && *shot(*harpoon)->vertical.altitude_m < 10.0);

    auto standard = fire(unit(1, PERRY, "BLUE", 0, 0), flying(2, ORION, "RED", 0, 15, 180, 250, 5000), "SM-1");
    CHECK(shot(*standard) && *shot(*standard)->vertical.altitude_m < 50.0);
    standard->run(12.0);
    CHECK(shot(*standard) && *shot(*standard)->vertical.altitude_m > 1000.0);
}

// GR-017: who guides a missile to an aircraft, and how far any missile goes.
void guidance() {
    enum What { Straight, TurnAway, Evade };
    constexpr int TOMCAT = 10;
    const auto shoot = [](int fighter, const char* missile, double range, What what) {
        Game g(scenario(Json::array({flying(1, fighter, "BLUE", 0, 0, 0, 500, 6000), flying(2, ORION, "RED", 0, range, 180, 250, 6000)})));
        CommandPacket radar{};
        radar.controlled_id = 1; radar.emcon_order = EmconModeOrder::Active; radar.target_speed_kts = 500;
        g.send(Side::Blue, radar);
        g.run(30.0);
        CommandPacket c{};
        c.controlled_id = 1; c.fire_missile = 1; c.target_speed_kts = 500;
        c.target_contact_handle = g.sim.blue_contacts.at(2).public_handle;
        const auto view = g.sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
            for (size_t w = 0; w < view.tracks[i].weapon_count; ++w)
                if (std::string(view.tracks[i].weapons[w].name).find(missile) != std::string::npos) c.weapon_slot = view.tracks[i].weapons[w].weapon_id;
        g.send(Side::Blue, c);
        CHECK(g.said("LAUNCH: "));
        if (what == TurnAway) g.steer(Side::Blue, 1, 180, 500);
        for (int i = 0; i < 480; ++i) {
            if (what == Evade && i > 8 && i < 24) g.at(1).evading_missile_until_sec = g.sim.sim_time + 1.0;
            g.sim.tick(0.25);
        }
        CHECK(g.said("SAM HIT") || g.said("SAM MISS") || g.said("GUIDANCE LOST"));
        return !g.said("GUIDANCE LOST");
    };
    CHECK(shoot(EAGLE, "AIM-7", 18, Straight));
    CHECK(!shoot(EAGLE, "AIM-7", 18, TurnAway));  // Its radar looks 60 degrees to each side.
    CHECK(!shoot(EAGLE, "AIM-7", 18, Evade));     // 9.5.1.
    CHECK(shoot(EAGLE, "AIM-9", 12, Evade));      // Nobody guides it.
    CHECK(shoot(TOMCAT, "AIM-54", 40, Evade));    // It has a radar of its own.
    CHECK(!shoot(TOMCAT, "AIM-54", 60, TurnAway)); // That one does not reach so far.
    CHECK(shoot(TOMCAT, "AIM-54", 20, TurnAway));

    // GR-054: how the launch and the target's course change the range.
    namespace reach = game_missile_reach;
    const auto near = [](double a, double b) { return std::abs(a - b) < 0.05; };
    CHECK(reach::run_factor({0, 0, 500, 6000, true}) == 1.0 && reach::run_factor({0, 0, 500, 2000, true}) == 0.5);
    CHECK(reach::run_factor({0, 0, 300, 1000, true}) == 0.25 && reach::run_factor({0, 0, 900, 9000, true}) == 1.5);
    CHECK(reach::run_factor({0, 0, 900, 6000, true}) == 1.0 && reach::run_factor({}) == 1.0);
    const reach::Shooter fighter{0, 0, 500, 6000, true}, frigate{};
    const auto limit = [&](const reach::Shooter& from, double course, double kts, bool known = true) {
        return reach::launch_limit_nm(from, {0, 30, course, kts, known}, 40.0, 2000.0);
    };
    CHECK(near(limit(fighter, 180, 500), 50.0));  // Meets it after 40 nm: 40 x (1 + 500 / 2000).
    CHECK(near(limit(fighter, 180, 1500), 60.0) && near(limit(fighter, 180, 1600), 72.0) && near(limit(fighter, 180, 2500), 80.0)); // No more than twice.
    CHECK(near(limit(frigate, 180, 500), 40.0) && near(limit(frigate, 180, 600), 52.0) && near(limit(frigate, 180, 1900), 60.0));
    CHECK(near(limit(fighter, 0, 500), 20.0) && near(limit(frigate, 0, 500), 40.0)); // Tail chase.
    CHECK(near(limit(fighter, 90, 500), 40.0) && near(limit(fighter, 180, 500, false), 40.0) && near(limit(fighter, 0, 0), 40.0));
    CHECK(limit(fighter, 220, 500) > 40.0 && near(limit(frigate, 205, 600), 40.0)); // 45 degrees for aircraft, 20 for ships.
    const auto fired = [](double altitude, double course, double range) {
        Game g(scenario(Json::array({flying(1, EAGLE, "BLUE", 0, 0, 0, 500, altitude), flying(2, ORION, "RED", 0, range, course, 300, 6000)})));
        CommandPacket radar{};
        radar.controlled_id = 1; radar.emcon_order = EmconModeOrder::Active; radar.target_speed_kts = 500;
        g.send(Side::Blue, radar);
        g.run(30.0);
        auto& eagle = g.at(1);
        for (auto& weapon : eagle.weapon_inventory) if (weapon.name.find("AIM-7") != std::string::npos) {
            eagle.sam_cooldown_sec = 0.0;
            if (!g.sim.launch_single_missile(eagle, g.at(2), weapon, false)) return 0.0;
            return g.sim.entities.back().fuel_remaining_nm;
        }
        return -1.0;
    };
    CHECK(near(fired(6000, 180, 46), 38.0) && fired(6000, 180, 60) == 0.0);  // Listed: 38 nm.
    CHECK(near(fired(6000, 0, 18), 38.0) && fired(6000, 0, 30) == 0.0);
    CHECK(near(fired(1500, 180, 20), 19.0) && fired(1500, 180, 35) == 0.0);

    // Nothing is fired at what the radar cannot see.
    Game g(scenario(Json::array({flying(1, EAGLE, "BLUE", 0, 0, 180, 500, 6000), flying(2, ORION, "RED", 0, 18, 180, 480, 6000), unit(3, PERRY, "BLUE", 5, 0)})));
    CommandPacket radar{};
    for (uint32_t id : {1u, 3u}) { radar.controlled_id = id; radar.emcon_order = EmconModeOrder::Active; radar.target_speed_kts = id == 1 ? 500 : 0; radar.target_heading_deg = 180; g.send(Side::Blue, radar); }
    g.run(30.0);
    auto& eagle = g.at(1);
    for (const auto& weapon : eagle.weapon_inventory) if (weapon.director_required)
        CHECK(g.sim.gr017_refusal(eagle, g.at(2), weapon, Munition::Sam, false) == "needs the target inside the arc of its fire-control radar");

    // No missile flies farther than its range, and none is fired by itself at a target that will be gone.
    SideContact contact;
    to_east(contact.estimated_lon) = 0; to_north(contact.estimated_lat) = 58; contact.motion_known = true; contact.estimated_speed_kts = 30;
    Entity ship{};
    contact.estimated_heading_deg = 180; CHECK(Simulation::gets_there(ship, contact, 500, 60));
    contact.estimated_heading_deg = 0; CHECK(!Simulation::gets_there(ship, contact, 500, 60));
}

const Entity* missile_of(const Simulation& sim) { for (const auto& e : sim.entities) if (e.is_missile && e.alive) return &e; return nullptr; }
void missiles() {
    const auto file = scenario(Json::array({unit(1, PERRY, "BLUE", 0, 0, 0, 0), unit(2, 999000001, "RED", 40, 0, 0, 0)}));
    const auto slot = [](Game& g) {
        const auto view = g.sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
            for (size_t w = 0; w < view.tracks[i].weapon_count; ++w)
                if (view.tracks[i].weapons[w].path_points && view.tracks[i].weapons[w].popup == 1) return view.tracks[i].weapons[w].weapon_id;
        CHECK(false); return uint8_t{0};
    };
    const auto fire = [&](Game& g, std::vector<std::pair<float, float>> legs, bool popup) {
        auto& contact = g.sim.blue_contacts[2];
        contact.target_id = 2; contact.public_handle = 77; contact.contact_type = "surface"; contact.classified = true;
        contact.affiliation = ContactAffiliation::Hostile;
        contact.kind = ContactKind::ActiveRadar; contact.fcs_quality = FireControlQuality::Positional;
        to_east(contact.estimated_lon) = east(g.at(2).lon); to_north(contact.estimated_lat) = north(g.at(2).lat); contact.uncertainty_major_nm = contact.uncertainty_minor_nm = 0.2;
        contact.last_update_sec = contact.last_evidence_sec = g.sim.sim_time;
        CommandPacket c{};
        c.controlled_id = 1; c.fire_missile = 1; c.weapon_slot = slot(g); c.target_contact_handle = 77;
        for (const auto& [x, y] : legs) { to_east(c.path.lon[c.path.count]) = x; to_north(c.path.lat[c.path.count++]) = y; }
        c.path.popup = popup;
        g.send(Side::Blue, c);
    };
    // Around a corner, then up and down onto the target.
    Game g(file);
    fire(g, {{15.0f, 15.0f}, {30.0f, 12.0f}}, true);
    const Entity* m = missile_of(g.sim);
    CHECK(m && m->missile_launch.path.size() == 2 && m->popup);
    double nearest_one = 99, nearest_two = 99, highest = 0, most_turn = 0, last = m->heading_deg;
    bool hit = false;
    const int before = g.at(2).dp;
    for (int i = 0; i < 8000 && (m = missile_of(g.sim)); ++i) {
        nearest_one = std::min(nearest_one, std::hypot(east(m->lon) - 15, north(m->lat) - 15));
        nearest_two = std::min(nearest_two, std::hypot(east(m->lon) - 30, north(m->lat) - 12));
        highest = std::max(highest, m->vertical.altitude_m.value_or(0.0));
        if (!m->missile_launch.path.empty()) { CHECK(!m->radar_active); most_turn = std::max(most_turn, std::abs(std::remainder(m->heading_deg - last, 360.0))); }
        last = m->heading_deg;
        g.sim.tick(0.1);
    }
    hit = g.at(2).dp < before || !g.at(2).alive;
    CHECK(hit && nearest_one < 1.0 && nearest_two < 1.0 && highest > 200.0 && most_turn > 0.1 && most_turn < 2.1);
    // Points it cannot turn onto in time do not hold it: it goes on to its target.
    Game tight(file);
    fire(tight, {{20.0f, 0.0f}, {20.0f, 0.1f}, {20.1f, 0.1f}}, false);
    CHECK(missile_of(tight.sim));
    const int whole = tight.at(2).dp;
    tight.run(1200.0);
    CHECK(!missile_of(tight.sim) && (tight.at(2).dp < whole || !tight.at(2).alive));
    // Without a plan it flies as before.
    Game plain(file);
    fire(plain, {}, false);
    CHECK(missile_of(plain.sim) && missile_of(plain.sim)->missile_launch.path.empty() && !missile_of(plain.sim)->popup);
}

void bases() {
    Game g(scenario(Json::array({unit(1, KEFLAVIK, "BLUE", 0, 0), parked(2, EAGLE, "BLUE", 1, "ready"), unit(3, SLAVA, "RED", 30, 0, 270, 10), unit(4, PERRY, "BLUE", 500, 500)})));
    g.run(60.0);
    // On everybody's map from the start, exactly and with its name, and never a contact to hunt for.
    const auto& contact = g.sim.red_contacts.at(1);
    CHECK(contact.contact_type == "land" && contact.platform_identified && contact.affiliation == ContactAffiliation::Hostile && std::abs(east(contact.estimated_lon) - 0.0) < 1e-4);
    const auto view = g.sim.build_snapshot(Side::Red);
    const TrackState* seen = nullptr;
    for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].platform_domain == PlatformDomain::Land) seen = &view.tracks[i];
    CHECK(seen && seen->solution != ContactSolution::Exact && !seen->air_capacity && !seen->has_flight);
    // It does not move and the computer leaves it alone.
    ComputerCommander red;
    for (const auto& c : red.think(view)) CHECK(c.target_contact_handle != seen->id || !c.fire_missile);
    g.steer(Side::Blue, 1, 90.0f, 20.0f);
    g.run(60.0);
    CHECK(std::abs(east(g.at(1).lon) - 0.0) < 1e-4 && g.at(1).speed_kts == 0.0);
    // Half destroyed it stops flying; the rest destroys it.
    CHECK(!g.at(1).radars.empty());
    for (int i = 0; i < 8; ++i) g.sim.apply_hull_damage(g.at(1), 20, "test", {game_critical_hits::Cause::Missile, 20.0});
    CHECK(g.at(1).alive && g.at(1).runways_out() && g.said("no more flying"));
    g.air(Side::Blue, 2, AirOrder::Launch);
    CHECK(!g.find(2));
    g.sim.apply_hull_damage(g.at(1), 200, "test", {game_critical_hits::Cause::Missile, 200.0});
    CHECK(!g.at(1).alive);
    g.run(1.0);
    CHECK(!g.sim.find_aboard(2));
    // The seeker of an anti-ship missile finds nothing ashore.
    CHECK(g.said("BASE DESTROYED"));
}

// GR-052: a missile rated for land hits a base; one with a seeker for ships is refused, and so is a land missile at a ship.
void land_attack() {
    Game g(scenario(Json::array({unit(1, IOWA, "BLUE", 0, 0), unit(2, KILDINSTROY, "RED", 40, 0), unit(3, SLAVA, "RED", 0, 15)})));
    g.run(30.0);
    const auto fire = [&](const char* name, uint32_t target) {
        CommandPacket c{};
        c.controlled_id = 1; c.fire_missile = 1; c.target_contact_handle = g.sim.blue_contacts.at(target).public_handle;
        const auto view = g.sim.build_snapshot(Side::Blue);
        bool found = false;
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
            for (size_t w = 0; w < view.tracks[i].weapon_count; ++w)
                if (std::string(view.tracks[i].weapons[w].name).find(name) != std::string::npos) { c.weapon_slot = view.tracks[i].weapons[w].weapon_id; found = true; }
        CHECK(found);
        g.send(Side::Blue, c);
    };
    const auto left = [&](const char* name) { for (const auto& w : g.at(1).weapon_inventory) if (w.name.find(name) != std::string::npos) return w.quantity; return -1; };
    fire("TASM", 2); fire("Harpoon", 2);
    CHECK(left("TASM") == 16 && left("Harpoon") == 16);
    fire("TLAM", 3);
    CHECK(left("TLAM") == 16);
    const int before = g.at(2).dp;
    fire("TLAM", 2);
    CHECK(left("TLAM") == 15);
    g.run(600.0);
    CHECK(g.at(2).dp == before - 50 && left("TLAM") == 15);
}

// GR-047: a Tomahawk takes more points than a Harpoon, and one for land flies them without a seeker.
void land_attack_path() {
    Game g(scenario(Json::array({unit(1, IOWA, "BLUE", 0, 0), unit(2, KILDINSTROY, "RED", 40, 0)})));
    g.run(30.0);
    const auto view = g.sim.build_snapshot(Side::Blue);
    CommandPacket c{};
    c.controlled_id = 1; c.fire_missile = 1; c.target_contact_handle = g.sim.blue_contacts.at(2).public_handle;
    for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
        for (size_t w = 0; w < view.tracks[i].weapon_count; ++w) {
            const auto& weapon = view.tracks[i].weapons[w];
            const std::string name = weapon.name;
            if (name.find("TASM") != std::string::npos) CHECK(weapon.path_points == 15);
            if (name.find("Harpoon") != std::string::npos) CHECK(weapon.path_points == 3);
            if (name.find("TLAM") != std::string::npos) { CHECK(weapon.path_points == 15); c.weapon_slot = weapon.weapon_id; }
        }
    // Five points: over the base on the way, and back at it from the far side.
    const float xs[]{20, 40, 60, 60, 50}, ys[]{10, 0, 0, 12, 12};
    for (int i = 0; i < 5; ++i) { to_east(c.path.lon[i]) = xs[i]; to_north(c.path.lat[i]) = ys[i]; }
    c.path.count = 5;
    const int before = g.at(2).dp;
    g.send(Side::Blue, c);
    const auto flying = [&]() -> const Entity* { for (const auto& e : g.sim.entities) if (e.alive && e.is_missile) return &e; return nullptr; };
    CHECK(flying() && flying()->missile_launch.path.size() == 5);
    const uint32_t id = flying()->id;
    const auto shown = g.sim.build_snapshot(Side::Blue);
    for (size_t i = 0; i < shown.track_count; ++i) if (shown.tracks[i].id == id) CHECK(shown.tracks[i].route_count == 6);
    double nearest[]{99, 99, 99, 99, 99}, last = 0.0;
    for (int n = 0; n < 9000 && flying(); ++n) {
        const auto* m = flying();
        for (int i = 0; i < 5; ++i) nearest[i] = std::min(nearest[i], std::hypot(east(m->lon) - xs[i], north(m->lat) - ys[i]));
        if (!m->missile_launch.path.empty()) CHECK(g.at(2).dp == before); // Over the base, but not there yet.
        last = m->heading_deg;
        g.sim.tick(0.1);
    }
    for (const double miss : nearest) CHECK(miss < 0.3);
    CHECK(g.at(2).dp == before - 50 && std::abs(last - 219.8) < 5.0);
}

// GR-047: the Kalibr family, from a corvette and a submarine, over as many points as a path can hold.
void kalibr() {
    constexpr int BUYAN_M = 999000255, KILO_636 = 999000256, KILO_CLUB = 999000257;
    const auto weapon = [](const Entity& e, const char* name) -> const WeaponInventoryItem& {
        for (const auto& w : e.weapon_inventory) if (w.name.find(name) != std::string::npos) return w;
        std::fprintf(stderr, "no %s\n", name); std::exit(1);
    };
    const auto fire = [&](Game& g, const char* name, uint32_t target, const WeaponPath& path) {
        CommandPacket c{};
        c.controlled_id = 1; c.fire_missile = 1; c.path = path; c.target_contact_handle = g.sim.blue_contacts.at(target).public_handle;
        const auto view = g.sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
            for (size_t w = 0; w < view.tracks[i].weapon_count; ++w)
                if (std::string(view.tracks[i].weapons[w].name).find(name) != std::string::npos) c.weapon_slot = view.tracks[i].weapons[w].weapon_id;
        g.send(Side::Blue, c);
        for (const auto& e : g.sim.entities) if (e.alive && e.is_missile) return e.id;
        return 0u;
    };
    WeaponPath zigzag;
    for (int i = 0; i < 15; ++i) { to_east(zigzag.lon[i]) = 5.0f * static_cast<float>(i + 1); to_north(zigzag.lat[i]) = i % 2 ? 0.0f : 3.0f; }
    zigzag.count = 15;
    CHECK(game_weapon_path::valid(zigzag));
    { // At a base: all fifteen points, shown to its own side with the target as the sixteenth.
        Game g(scenario(Json::array({unit(1, BUYAN_M, "BLUE", 0, 0), unit(2, KILDINSTROY, "RED", 90, 0)})));
        g.run(30.0);
        CHECK(weapon(g.at(1), "3M-14").path_points == 15 && weapon(g.at(1), "3M-54").path_points == 15);
        const int before = g.at(2).dp;
        const uint32_t id = fire(g, "3M-14", 2, zigzag);
        CHECK(id && g.at(id).missile_launch.path.size() == 15);
        const auto view = g.sim.build_snapshot(Side::Blue);
        bool shown = false;
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == id) shown = view.tracks[i].route_count == MAX_ROUTE_POINTS && std::abs(east(view.tracks[i].route_lon[15]) - 90.0f) < 1e-4;
        CHECK(shown);
        for (int i = 0; i < 15000 && g.find(id) && g.at(id).alive; ++i) g.sim.tick(0.1);
        CHECK(g.at(2).dp == before - 50);
    }
    { // At a ship: it sprints for the last part.
        Game g(scenario(Json::array({unit(1, BUYAN_M, "BLUE", 0, 0), unit(2, PERRY, "RED", 20, 0)})));
        g.at(1).radar_active = true; g.at(1).emcon_mode = EmconMode::Active;
        for (auto& radar : g.at(1).radars) { radar.operating_mode = EmconMode::Active; radar.active_emitting = true; }
        for (int i = 0; i < 1200 && (!g.sim.blue_contacts.contains(2) || g.sim.blue_contacts.at(2).fcs_quality < FireControlQuality::Positional); ++i) g.run(0.25);
        const int before = g.at(2).dp;
        const uint32_t id = fire(g, "3M-54", 2, {});
        CHECK(id);
        double fastest = 0.0;
        for (int i = 0; i < 4000 && g.find(id) && g.at(id).alive; ++i) { fastest = std::max(fastest, g.at(id).speed_kts); g.sim.tick(0.1); }
        CHECK(fastest == 1361.0 && (g.at(2).dp < before || g.said("SEEKER MISS")));
    }
    // The boats carry it in the pool of their tubes.
    Game g(scenario(Json::array({unit(1, KILO_636, "BLUE", 0, 0), unit(3, KILO_CLUB, "BLUE", 20, 0), unit(2, PERRY, "RED", 900, 900)})));
    CHECK(weapon(g.at(1), "3M-54").quantity == 2 && weapon(g.at(1), "3M-14").quantity == 2 && weapon(g.at(1), "3M-54").supported_by_current_employment_model);
    CHECK(weapon(g.at(3), "3M-54E Club").quantity == 2 && weapon(g.at(3), "3M-54E1").quantity == 2 && weapon(g.at(3), "3M-14E").quantity == 2);
}

// GR-071: the Iowa of 1943 has guns only, and her light ones can be fired at an aircraft by order.
void iowa_1943() {
    Game g(scenario(Json::array({unit(1, IOWA_1943, "BLUE", 0, 0), flying(2, 1808, "RED", 1.5, 0, 0, 0, 150)})));
    for (const auto& w : g.at(1).weapon_inventory) CHECK(w.category == WeaponInventoryCategory::Gun);
    const auto has = [&](const char* name) { for (const auto& r : g.at(1).radars) if (std::string(r.name) == name) return true; return false; };
    CHECK(g.at(1).weapon_inventory.size() == 4 && has("SK") && has("SG") && !has("AN/SPS-49(V)5 NTU"));
    for (auto& r : g.at(1).radars) { r.mode_overridden = false; r.active_emitting = true; }
    g.at(1).emcon_mode = EmconMode::Active; g.at(1).radar_active = true;
    g.run(30.0);
    const auto left = [&](const char* name) { for (const auto& w : g.at(1).weapon_inventory) if (w.name.find(name) != std::string::npos) return w.quantity; return -1; };
    for (const char* name : {"Bofors", "Oerlikon"}) {
        if (!g.find(2) || !g.at(2).alive) break;
        const int before = left(name);
        CommandPacket c{};
        c.controlled_id = 1; c.fire_missile = 1; c.target_contact_handle = g.sim.blue_contacts.at(2).public_handle;
        const auto view = g.sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 1)
            for (size_t w = 0; w < view.tracks[i].weapon_count; ++w)
                if (std::string(view.tracks[i].weapons[w].name).find(name) != std::string::npos) c.weapon_slot = view.tracks[i].weapons[w].weapon_id;
        g.send(Side::Blue, c);
        CHECK(before > 0 && left(name) < before);
    }
}

// GR-076: floatplanes have no runway in their record. They leave their ship, look and come back to her.
void floatplanes() {
    for (const auto& [side, plane, ship] : {std::tuple{Side::Blue, 20u, 5u}, std::tuple{Side::Red, 27u, 4u}}) {
        Simulation sim; miles::map = {};
        CHECK(miles::load(sim, (root / "scenarios/denmark_strait_1941.json").string().c_str(), root));
        std::erase_if(sim.entities, [side = side](const Entity& e) { return e.side != side; }); // Nobody to fight.
        const auto run = [&](double minutes) { for (double t = 0.0; t < minutes * 60.0; t += 0.5) sim.tick(0.5); };
        const auto flying = [&, id = plane] { return std::any_of(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id && e.alive; }); };
        const auto order = [&, id = plane, whose = side](AirOrder what) { CommandPacket cmd{}; cmd.controlled_id = id; cmd.air_order = what; CHECK(sim.queue_command(whose, cmd)); };
        CHECK(sim.find_aboard(plane) && sim.find_aboard(plane)->host_id == ship && !flying());
        order(AirOrder::Launch); run(40.0); CHECK(!flying()); // 45 minutes to get ready.
        run(10.0); CHECK(flying());
        order(AirOrder::Return); run(30.0);
        CHECK(!flying() && sim.find_aboard(plane) && sim.find_aboard(plane)->host_id == ship);
    }
}

void over_the_network() {
    Game g(scenario(Json::array({unit(1, KEFLAVIK, "BLUE", 0, 0), parked(2, EAGLE, "BLUE", 1, "ready"), unit(3, PERRY, "RED", 300, 0)})));
    g.run(1.0);
    const auto sent = g.sim.build_snapshot(Side::Blue);
    const auto bytes = encode_snapshot(sent);
    SnapshotPacket got;
    CHECK(decode_snapshot(bytes.data(), bytes.size(), got) && got.aircraft.size() == 1 && got.aircraft[0].id == 2 && got.aircraft[0].host_id == 1);
    CHECK(std::string(got.aircraft[0].name) == "BLUE2" && got.aircraft[0].status == static_cast<uint8_t>(game_air_operations::Status::Ready) && got.aircraft[0].host_ready);
    CHECK(!decode_snapshot(bytes.data(), bytes.size() - 1, got));
}
// GR-054: a missile that its ship must steer reaches 90 nm at aircraft, but only 25 nm at another ship.
void standard_at_a_ship() {
    constexpr int BURKE = 999000244;
    const auto shoot = [](double distance) {
        Json file = scenario(Json::array({unit(1, BURKE, "BLUE", 0, 0, 0, 10), unit(2, 999000001, "RED", distance, 0, 0, 10)}));
        file["sides"][0]["rules_of_engagement"]["radar"] = "active";
        Game g(file);
        g.run(5);
        const auto view = g.sim.build_snapshot(Side::Blue);
        CommandPacket c{};
        c.controlled_id = 1; c.fire_missile = 1; c.target_speed_kts = 10;
        bool listed = false;
        for (size_t i = 0; i < view.track_count; ++i) {
            const auto& t = view.tracks[i];
            if (t.id != 1) { c.target_contact_handle = t.id; continue; }
            for (size_t w = 0; w < t.weapon_count; ++w)
                if (std::string(t.weapons[w].name).find("SM-2MR") != std::string::npos) {
                    listed = t.weapons[w].range_nm == 90.0f && t.weapons[w].surface_range_nm == 25.0f && t.weapons[w].air_run_nm == 90.0f;
                    c.weapon_slot = t.weapons[w].weapon_id;
                }
        }
        CHECK(listed && c.target_contact_handle);
        g.send(Side::Blue, c);
        for (const auto& e : g.sim.entities)
            if (e.is_missile) { CHECK(std::abs(e.missile_initial_fuel_nm - 25.0) < 0.01); return true; }
        CHECK(g.said("out of range"));
        return false;
    };
    CHECK(shoot(20.0) && !shoot(25.6));
}
} // namespace

// GR-092: aircraft take turns at a place around a ship.
void air_patrol() {
    const auto order = [](Game& g, uint32_t id, uint32_t guide, float nm, float deg, int count, Station station = Station::Relative) {
        CommandPacket c{};
        c.controlled_id = id; c.air_order = AirOrder::Patrol; c.follow_nm = nm; c.station = station; c.station_deg = deg; c.patrol_count = static_cast<uint8_t>(count);
        if (guide) { c.follow_count = 1; c.follow[0] = guide; }
        g.send(Side::Blue, c);
    };
    // How many are there, and how many are up at all.
    const auto there = [](Game& g, uint32_t guide_id, double nm, double deg) {
        const Entity& guide = g.at(guide_id);
        const auto place = game_follow::station({guide.lon, guide.lat, 0.0, 0.0, guide.heading_deg}, nm, deg, true);
        return std::count_if(g.sim.entities.begin(), g.sim.entities.end(), [&](const Entity& e) {
            return e.alive && e.patrol && !e.flight.returning_to && geo::distance(e, place) < 6.0; });
    };
    struct Case { int record, host; bool base; int planes, count; double nm; };
    for (const Case& c : {Case{SEAHAWK, PERRY, false, 2, 1, 15.0}, Case{EAGLE, KEFLAVIK, true, 4, 1, 40.0}, Case{EAGLE, KEFLAVIK, true, 8, 2, 40.0}}) {
        Json units = Json::array({unit(1, c.host, "BLUE", 0, 0), unit(2, PERRY, "BLUE", 5, 0, 0, 10), unit(3, PERRY, "RED", 900, 900)});
        if (c.base) units[0].erase("navigation");
        for (int i = 0; i < c.planes; ++i) units.push_back(parked(10 + i, c.record, "BLUE", 1));
        auto g = std::make_unique<Game>(scenario(units));
        for (int i = 0; i < c.planes; ++i) order(*g, static_cast<uint32_t>(10 + i), 1, static_cast<float>(c.nm), 90.0f, c.count);
        int covered = 0, minutes = 0, most = 0, started = -1;
        for (int minute = 0; minute < 600; ++minute) {
            g->run(60.0, 0.5);
            const int now = static_cast<int>(there(*g, 1, c.nm, 90.0));
            if (started < 0 && now >= c.count) started = minute;
            if (started < 0) continue;
            ++minutes; covered += now >= c.count; most = std::max(most, now);
        }
        std::printf("patrol: %d of record %d, %d up: begins after %d min, covered %d%% of %d min, at most %d there\n", c.planes, c.record, c.count, started, 100 * covered / std::max(1, minutes), minutes, most);
        CHECK(started >= 0 && covered >= 0.97 * minutes && most <= c.count + 1);
        for (int i = 0; i < c.planes; ++i) CHECK(g->find(static_cast<uint32_t>(10 + i)) || g->sim.find_aboard(static_cast<uint32_t>(10 + i))); // Nobody was lost.
        CHECK(g->said("relieved on patrol"));
    }
    // Orders.
    Json units = Json::array({unit(1, PERRY, "BLUE", 0, 0, 0, 10), unit(2, PERRY, "BLUE", 0, 6, 0, 10), unit(3, PERRY, "RED", 900, 900),
        parked(10, SEAHAWK, "BLUE", 1, "ready"), parked(11, SEAHAWK, "BLUE", 1), flying(12, SEAHAWK, "BLUE", 5, 5, 0, 90, 300)});
    Game g(scenario(units));
    order(g, 10, 3, 10, 0, 1); order(g, 10, 12, 10, 0, 1); order(g, 10, 1, 10, 0, 9); order(g, 10, 1, 10, 0, 1, Station::AnySide);
    CHECK(!g.aboard(10).unit.patrol); // Not around an enemy or an aircraft, not nine at a time, not without a place.
    order(g, 12, 1, 10, 0, 1); order(g, 11, 1, 10, 0, 1);
    CHECK(g.at(12).following == std::vector<uint32_t>{1} && g.at(12).patrol->count == 1 && !g.aboard(11).work.launch); // One is up already.
    order(g, 10, 1, 10, 0, 2);
    CHECK(g.at(12).patrol->count == 2 && g.aboard(11).unit.patrol->count == 2);
    g.run(10.0);
    CHECK(g.find(10) || g.aboard(10).work.launch); // The one that is ready goes first.
    g.run(300.0);
    CHECK(g.at(10).patrol && g.at(10).following == std::vector<uint32_t>{1});
    { // Dragged elsewhere in the Formation Editor: all of them.
        CommandPacket c{};
        c.controlled_id = 12; c.set_follow = 1; c.follow_count = 1; c.follow[0] = 1; c.follow_nm = 8; c.station = Station::Relative; c.station_deg = 90;
        g.send(Side::Blue, c);
        CHECK(g.at(10).follow_nm == 8.0 && g.at(10).station_deg == 90.0 && g.aboard(11).unit.patrol->deg == 90.0);
    }
    g.steer(Side::Blue, 12, 180, 90, true); CHECK(g.at(12).patrol); // The computer throws off a missile.
    g.steer(Side::Blue, 12, 180, 90); CHECK(!g.at(12).patrol);      // By hand.
    g.run(10.0); CHECK(g.aboard(11).work.launch);                    // Another takes its place.
    // The guide is lost: with an escort in station the patrol goes on around that one, else it ends.
    { CommandPacket c{}; c.controlled_id = 2; c.set_follow = 1; c.follow_count = 1; c.follow[0] = 1; c.follow_nm = 6; c.station = Station::Relative; g.send(Side::Blue, c); }
    const double heading = g.at(1).heading_deg;
    const auto moved = game_follow::recount({8.0, 90.0, true}, {6.0, 0.0, true}, heading);
    g.sim.aboard.clear(); g.at(1).alive = false; g.run(1.0);
    CHECK(g.at(10).patrol && g.at(10).patrol->guide == 2 && g.at(10).following == std::vector<uint32_t>{2} && std::abs(g.at(10).patrol->nm - moved.nm) < 0.01);
    g.at(2).alive = false; g.run(6.0);
    CHECK(!g.at(10).patrol && g.said("the ship it patrolled around is lost"));
    // Ended by order.
    Game end(scenario(units));
    order(end, 12, 1, 10, 0, 1); order(end, 11, 1, 10, 0, 1);
    order(end, 12, 0, 0, 0, 0); CHECK(!end.at(12).patrol && end.at(12).flight.returning_to);
    end.air(Side::Blue, 11, AirOrder::StandDown); CHECK(!end.aboard(11).unit.patrol);
    order(end, 10, 1, 10, 45, 1); const auto seen = end.sim.build_snapshot(Side::Blue);
    CHECK(std::any_of(seen.aircraft.begin(), seen.aircraft.end(), [](const AircraftAboard& a) { return a.id == 10 && a.patrol.guide == 1 && a.patrol.deg == 45.0f && a.patrol.count == 1; }));
}

// GR-017 (9.7.1): a homing torpedo is dropped at no more than half the aircraft's full speed.
void torpedo_drop() {
    constexpr int SWORDFISH = 999000537;
    const auto limit = [](int record, double speed, double altitude) {
        Game g(scenario(Json::array({flying(1, record, "BLUE", 0, 0, 0, speed, altitude), unit(3, PERRY, "RED", 1, 0)})));
        const auto snap = g.sim.build_snapshot(Side::Blue);
        for (const auto& t : snap.tracks) if (t.id == 1)
            for (size_t i = 0; i < t.weapon_count; ++i) if (t.weapons[i].weapon_type == 4) return t.weapons[i].limit;
        CHECK(false); return WeaponLimit::Damaged;
    };
    CHECK(limit(ORION, 200, 100) == WeaponLimit::TooFast && limit(ORION, 175, 100) == WeaponLimit::None && limit(ORION, 170, 300) == WeaponLimit::TooHigh);
    CHECK(limit(SEAHAWK, 120, 100) == WeaponLimit::TooFast && limit(SEAHAWK, 70, 100) == WeaponLimit::None && limit(SEAHAWK, 0, 100) == WeaponLimit::None);
    CHECK(limit(SWORDFISH, 90, 30) == WeaponLimit::None); // A straight runner, against ships.
    CHECK(game_flight::torpedo_drop_kts({}) > 1.0e6); // Nobody knows how fast it is.
    game_flight::Spec slow; slow.engine = game_flight::Engine::Propeller; slow.bands[0].military = 200.0; slow.minimum_kts = 110.0;
    CHECK(std::abs(game_flight::torpedo_drop_kts(slow) - 115.5) < 1e-9); // It has to stay in the air.
    // The order is refused, and says why.
    Game g(scenario(Json::array({flying(1, SEAHAWK, "BLUE", 0, 0, 0, 120, 100), unit(3, PERRY, "RED", 1, 0)})));
    CommandPacket fire{};
    fire.controlled_id = 1; fire.fire_missile = 1; fire.weapon_slot = 255;
    for (const auto& t : g.sim.build_snapshot(Side::Blue).tracks) if (t.id == 1)
        for (size_t i = 0; i < t.weapon_count; ++i) if (t.weapons[i].weapon_type == 4) fire.weapon_slot = t.weapons[i].weapon_id;
    CommandPacket radar{};
    radar.controlled_id = 1; radar.emcon_order = EmconModeOrder::Active; radar.target_speed_kts = fire.target_speed_kts = 120;
    g.send(Side::Blue, radar);
    g.run(15.0);
    fire.target_contact_handle = g.sim.blue_contacts.at(3).public_handle;
    g.send(Side::Blue, fire);
    CHECK(g.said("can only be dropped at 72 kt or slower"));
}

int main() {
    torpedo_drop();
    air_patrol();
    standard_at_a_ship();
    flight_rules();
    turning();
    propellers_and_rotors();
    aeroplane();
    following();
    on_the_ground();
    high_seas();
    diversion();
    under_fire();
    refuelling();
    tankers();
    carriers();
    launch_height();
    guidance();
    nothing_to_guide_on();
    ready_watch();
    low_flight();
    hovering();
    shipped_heights();
    missiles();
    bases();
    land_attack();
    land_attack_path();
    kalibr();
    iowa_1943();
    floatplanes();
    over_the_network();
    std::puts("air operations: ok");
}
