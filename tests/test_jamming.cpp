// GR-123: jamming of search radars, lanes of chaff, chaff that distracts missiles.
#include "miles.hpp"
#include "sim_core.hpp"
#include "doctrine/jamming.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int PROWLER = 999000453, INTRUDER = 999000125, SOVREMENNY = 999000090, BADGER = 999000455;

Json unit(int id, int record, const char* side, double x, double y, double height = 0) {
    Json u{{"unit_id", id}, {"ship_id", record}, {"name", "Unit " + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}}};
    if (height > 0) { u["altitude_m"] = height; u["navigation"] = {{"heading_deg", 0.0}, {"speed_kts", 400.0}}; }
    return u;
}
void load(Simulation& sim, Json units) {
    miles::map = {};
    const Json rules{{"radar", "active"}, {"weapons_air", "hold"}};
    const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}}, {"environment", {{"sea_state", 1}}}, {"units", std::move(units)}, {"sides", Json::array({
        {{"id", "BLUE"}, {"relations", {{"RED", "hostile"}}}, {"rules_of_engagement", rules}}, {{"id", "RED"}, {"relations", {{"BLUE", "hostile"}}}, {"rules_of_engagement", rules}}})}};
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity& at(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }

void physics() {
    std::string problem;
    const auto s = game_jamming::load(root, problem);
    CHECK(problem.empty());
    using namespace game_jamming;
    CHECK(std::abs(range_left(s, noise(s, 40, 40, false), 3) - 0.5) < 1e-9 && range_left(s, 0, 3) == 1.0);
    CHECK(range_left(s, noise(s, 40, 40, true), 3) < 0.15);                     // Straight at it.
    CHECK(range_left(s, noise(s, 40, 40, false), 5) > 0.65 && range_left(s, noise(s, 40, 40, false), 1) < 0.4);
    CHECK(range_left(s, noise(s, 40, 160, false), 3) > 0.8 && range_left(s, noise(s, 40, 10, false), 3) < 0.3);
    CHECK(lure_chance(s, 1) == s.lure_share && lure_chance(s, 4) < 0.5 * s.lure_share);
    // A lane from west to east, 10 nm north at 6,000 m.
    const auto here = miles::at(0, 0);
    const auto p = [](double x, double y) { const auto q = miles::at(x, y); return geo::Place{q.lon, q.lat}; };
    const Lane lane{p(-5, 10), p(5, 10), 6000, 90, 0};
    const geo::Place me{here.lon, here.lat};
    CHECK(between(lane, me, 6000, p(0, 20), 6000, 6000, 1000) && !between(lane, me, 6000, p(0, 9), 6000, 6000, 1000));   // Behind it; before it.
    CHECK(!between(lane, me, 6000, p(20, 20), 6000, 6000, 1000) && !between(lane, me, 20, p(0, 20), 6000, 6000, 1000) && !between(lane, p(0, 5), 6000, p(5, 5), 6000, 6000, 1000));
    doctrine::JammerCrew crew; crew.works_nm = 200; crew.nearest_foe_nm = 150; crew.friends_near = true;
    CHECK(doctrine::should_jam(crew)); crew.friends_near = false; CHECK(!doctrine::should_jam(crew));
    crew.friends_near = true; crew.may_transmit = false; CHECK(!doctrine::should_jam(crew));
}

// An Intruder comes in with a Prowler behind it: found much later than without the noise. The jammer itself is heard.
void hides_the_raid() {
    const auto found_at = [](bool jams, double prowler_x) {
        Simulation sim; load(sim, Json::array({unit(1, SOVREMENNY, "RED", 0, 0), unit(2, INTRUDER, "BLUE", 0, -260, 6000), unit(3, PROWLER, "BLUE", prowler_x, -80, 9000)}));
        at(sim, 3).ordered_speed_kts = 130.0;
        if (jams) {
            CommandPacket order{}; order.controlled_id = 3; order.jam_radars = SwitchOrder::On;
            sim.queue_command(Side::Blue, order);
        }
        sim.tick(1.0);
        CHECK(at(sim, 3).radar_jammer.on == jams);
        for (int i = 0; i < 2200; ++i) {
            sim.tick(1.0);
            const auto known = sim.red_contacts.find(2);
            if (known != sim.red_contacts.end() && is_positional(known->second.kind)) return geo::distance(at(sim, 1), at(sim, 2));
        }
        return 0.0;
    };
    const double clear = found_at(false, 0), behind = found_at(true, 0), aside = found_at(true, 60);
    std::printf("an A-6E found at %.0f nm, %.0f with a Prowler in the same direction, %.0f with one 60 nm aside\n", clear, behind, aside);
    CHECK(clear > 60 && behind < 0.6 * clear && aside < clear && behind < aside);
    Simulation sim; load(sim, Json::array({unit(1, SOVREMENNY, "RED", 0, 0), unit(3, PROWLER, "BLUE", 0, -80, 9000)}));
    sim.tick(1.0);
    const auto view_of = [&](Side side, uint32_t id) { const auto view = sim.build_snapshot(side); for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == id) return view.tracks[i]; CHECK(false); std::abort(); };
    CHECK(view_of(Side::Blue, 3).radar_jammer == 1 && view_of(Side::Red, 1).sensors[0].range_left == 100);
    CommandPacket order{}; order.controlled_id = 3; order.jam_radars = SwitchOrder::On; sim.queue_command(Side::Blue, order);
    for (int i = 0; i < 30; ++i) sim.tick(1.0);
    CHECK(view_of(Side::Blue, 3).radar_jammer == 2);
    bool jammed = false;
    const auto ship = view_of(Side::Red, 1);
    for (size_t i = 0; i < ship.sensor_count; ++i) if (ship.sensors[i].family == SensorFamily::Radar) { CHECK(ship.sensors[i].range_left < 100); jammed = true; }
    CHECK(jammed && sim.red_contacts.contains(3)); // Heard, if not seen.
}

void lays_chaff() {
    Simulation sim; load(sim, Json::array({unit(1, SOVREMENNY, "RED", 0, 0), unit(2, BADGER, "BLUE", 0, -60, 6000)}));
    sim.tick(1.0);
    Entity& badger = at(sim, 2);
    CHECK(badger.chaff_dispenser.left_nm == 80 && badger.weapon_inventory.empty());
    CommandPacket order{}; order.controlled_id = 2; order.lay_chaff = SwitchOrder::On; sim.queue_command(Side::Blue, order);
    for (int i = 0; i < 180; ++i) sim.tick(1.0);
    CHECK(sim.chaff_lanes.size() == 1 && badger.chaff_dispenser.left_nm < 70 && geo::distance(sim.chaff_lanes[0].from, sim.chaff_lanes[0].to) > 15);
    badger.ordered_heading_deg = 90.0;
    for (int i = 0; i < 1500; ++i) sim.tick(1.0);
    CHECK(sim.chaff_lanes.size() > 1 && !badger.chaff_dispenser.on && badger.chaff_dispenser.left_nm == 0.0);
    for (int i = 0; i < 1900; ++i) sim.tick(1.0);
    CHECK(sim.chaff_lanes.empty());
}

// Beside each ship chaff: some missiles go for it, more of the old ones.
void distracts() {
    int lured[2]{};
    for (int old = 0; old < 2; ++old) for (int n = 0; n < 200; ++n) {
        Simulation sim;
        Entity ship{}, missile{};
        ship.id = 1; ship.side = Side::Red; missile.id = 100 + n; missile.side = Side::Blue; missile.missile_seeker.generation = old ? 1 : 4;
        sim.lures.push_back({ship.lon, ship.lat, 1000.0, 1});
        std::string problem; sim.jamming_rules = game_jamming::load(root, problem);
        if (sim.takes_the_lure(missile, ship)) { ++lured[old]; CHECK(missile.passed_ids.size() == 1); }
        missile.passed_ids = {1}; CHECK(!sim.takes_the_lure(missile, ship)); // Only once.
    }
    std::printf("of 200 missiles, chaff took %d with old and %d with modern seekers\n", lured[1], lured[0]);
    CHECK(lured[1] > 75 && lured[1] < 125 && lured[0] > 20 && lured[0] < 70);
}
}

int main() { physics(); hides_the_raid(); lays_chaff(); distracts(); std::puts("GR-123 jamming: ok"); }
