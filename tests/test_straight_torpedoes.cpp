// GR-072: torpedoes without a seeker, fired in spreads.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
using game_collision::Aspect;
namespace straight = game_straight_torpedo;
const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);

int id_of(const char* file) { Json r; std::ifstream(root / "database" / "ships" / (std::string(file) + ".json")) >> r; return r.at("ship_id"); }
Json unit(int id, const char* ship, const char* side, double x, double y, double course, double speed) {
    return {{"unit_id", id}, {"ship_id", id_of(ship)}, {"name", std::string(side) + std::to_string(id)}, {"side", side},
            {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", course}, {"speed_kts", speed}}}};
}
Json side(const char* id, const char* other, const char* surface) {
    return {{"id", id}, {"relations", {{other, "hostile"}}}, {"rules_of_engagement", {{"radar", "passive"}, {"aggressiveness", "cautious"}, {"weapons_air", "hold"}, {"weapons_surface", surface}, {"self_defense", "hold"}, {"evade", false}, {"auto_guns", false}, {"return_fire", false}}}};
}
void load(Simulation& sim, Json units, const char* blue = "hold") {
    const Json file{{"schema_version", "1.1"}, {"scenario", {{"id", "t"}, {"title", "T"}}}, {"environment", {{"sea_state", 1}}}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}},
        {"time", {{"start_time_utc", "1942-06-15T14:00:00Z"}}}, {"sides", Json::array({side("BLUE", "RED", blue), side("RED", "BLUE", "hold")})}, {"units", std::move(units)}};
    sim.use_seed(1);
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
bool near(double value, double wanted, double by = 0.05) { return std::abs(value - wanted) <= by; }
int said(const Simulation& sim, const char* text) {
    return static_cast<int>(std::count_if(sim.event_log.begin(), sim.event_log.end(), [&](const std::string& l) { return l.find(text) != std::string::npos; }));
}
WeaponInventoryItem& tubes_of(Entity& ship) {
    for (auto& w : ship.weapon_inventory) if (w.payload.straight) return w;
    CHECK(false); std::abort();
}
Entity& ship(Simulation& sim, uint32_t id) {
    for (auto& e : sim.entities) if (e.id == id) return e;
    CHECK(false); std::abort();
}
// What the client is told about the torpedoes of entity 1.
WeaponState shown(const Simulation& sim) {
    const auto view = sim.build_snapshot(Side::Blue);
    for (int i = 0; i < view.track_count; ++i)
        for (int k = 0; view.tracks[i].id == 1 && k < view.tracks[i].weapon_count; ++k)
            if (view.tracks[i].weapons[k].weapon_type == 4) return view.tracks[i].weapons[k];
    CHECK(false); std::abort();
}
// BLUE follows entity 2 until it knows how she moves.
void track(Simulation& sim) {
    const auto known = [&] { const auto c = sim.blue_contacts.find(2); return c != sim.blue_contacts.end() && c->second.motion_known; };
    for (int i = 0; i < 3000 && !known(); ++i) sim.tick(0.1);
    CHECK(known());
}

void tables() {
    // The rulebook's example: four at a medium ship from the side after about a mile.
    CHECK(near(straight::chance_of(1, 4, 1.0, 1.0), 0.59) && near(straight::chance_of(2, 4, 1.0, 1.0), 0.15) && near(straight::chance_of(3, 4, 1.0, 1.0), 0.03) && straight::chance_of(4, 4, 1.0, 1.0) < 0.01);
    CHECK(straight::chance_of(1, 6, 0.25, 2.0) == straight::HIT_CAP && straight::chance_of(3, 2, 1.0, 1.0) == 0.0);
    CHECK(straight::hits(0.99, 4, 1.0, 1.0) == 0 && straight::hits(0.30, 4, 1.0, 1.0) == 1 && straight::hits(0.10, 4, 1.0, 1.0) == 2);
    for (int n = 1; n <= 6; ++n) for (int k = 1; k < n; ++k) for (double run = 0.25; run < 12.0; run += 0.5)
        CHECK(straight::chance_of(k, n, run, 1.0) >= straight::chance_of(k + 1, n, run, 1.0) && straight::chance_of(k, n, run, 1.0) >= straight::chance_of(k, n, run + 0.5, 1.0));
    CHECK(straight::effective_length(0, Aspect::Broad) == 2.0 && straight::effective_length(1, Aspect::Quarter) == 0.5 && straight::effective_length(0, Aspect::Narrow) == 0.5);
    CHECK(straight::effective_length(2, Aspect::Narrow) == straight::effective_length(6, Aspect::Broad));
    CHECK(straight::run_against(4.0, 0.0) == 2.0 && straight::run_against(8.0, 0.0) == 6.0 && straight::run_against(4.0, 10.0) == 4.0);
    CHECK(near(straight::danger_nm(4, 0.5) * 2025.4, 250.0, 1.0) && near(straight::danger_nm(4, 4.5) * 2025.4, 1250.0, 125.0) && near(straight::danger_nm(6, 14.5) * 2025.4, 6000.0, 250.0));
}

// One attack after another by a ready spread that is just about to draw level.
double hit_rate(const char* target, double target_course, int spread, double run) {
    Simulation sim; miles::map = {};
    load(sim, Json::array({unit(1, target, "BLUE", 0, 0, target_course, 15), unit(2, "fletcher_1942", "RED", 60, 0, 0, 0)}));
    const Entity fresh = ship(sim, 1);
    int hits = 0;
    constexpr int TRIALS = 1500;
    for (int i = 0; i < TRIALS; ++i) {
        ship(sim, 1) = fresh; sim.sim_time = i * 7.0;
        Entity t{};
        t.id = 9000 + i; t.is_missile = true; t.side = Side::Red; t.missile_launcher_id = 2; t.speed_kts = 45; t.fuel_remaining_nm = 9; t.missile_damage_dp = 5;
        to_north(t.lat) = -0.0005; t.missile_distance_travelled_nm = run;
        t.munition.kind = Munition::Torpedo; t.munition.straight = true; t.munition.spread = spread;
        sim.update_torpedo(t, 0.1);
        CHECK(t.munition.passed.size() == 1);
        hits += ship(sim, 1).dp < fresh.dp;
        const int left = t.munition.spread;
        sim.update_torpedo(t, 0.1); // Once only.
        CHECK(t.munition.spread == left);
    }
    return static_cast<double>(hits) / TRIALS;
}
void attacks() {
    CHECK(near(hit_rate("takao_1942", 90, 4, 1.0), straight::chance_of(1, 4, 1.0, 1.0)));
    CHECK(near(hit_rate("takao_1942", 0, 4, 1.0), straight::chance_of(1, 4, 1.0, 0.27)));
    CHECK(near(hit_rate("yamato_1942", 90, 4, 4.0), straight::chance_of(1, 4, 4.0, 2.0)));
}

void launches() {
    // A destroyer fires at a cruiser that crosses ahead of her beam.
    Simulation sim; miles::map = {};
    load(sim, Json::array({unit(1, "fletcher_1942", "BLUE", 0, 0, 0, 20), unit(2, "takao_1942", "RED", 2.0, -0.6, 0, 20), unit(3, "gleaves_1942", "BLUE", 0, -30, 0, 0)}));
    track(sim);
    auto& tubes = tubes_of(ship(sim, 1));
    CHECK(shown(sim).spread == 5 && shown(sim).spreads_ready == 2 && shown(sim).ready);
    CHECK(tubes.quantity == 10 && tubes.arcs.size() == 2 && tubes.arcs[0].tubes == 5);
    CHECK(sim.launch_single_missile(ship(sim, 1), ship(sim, 2), tubes, false));
    {
        const Entity& shot = sim.entities.back();
        CHECK(shot.munition.spread == 5 && shot.speed_kts == 45.0 && tubes_of(ship(sim, 1)).quantity == 5); // The fastest setting that gets there.
        const double bearing = Simulation::heading_to(ship(sim, 1), ship(sim, 2).lon, ship(sim, 2).lat);
        CHECK(std::remainder(shot.heading_deg - bearing, 360.0) < -10.0); // Ahead of her.
    }
    CHECK(sim.launch_single_missile(ship(sim, 1), ship(sim, 2), tubes_of(ship(sim, 1)), false)); // The other mount.
    CHECK(!sim.launch_single_missile(ship(sim, 1), ship(sim, 2), tubes_of(ship(sim, 1)), false) && said(sim, "is out of ammunition") == 1);
    CHECK(shown(sim).spread == 5 && shown(sim).spreads_ready == 0 && !shown(sim).ready);
    for (int i = 0; i < 3000 && said(sim, "TORPEDO SPREAD") < 2; ++i) sim.tick(0.1);
    CHECK(said(sim, "TORPEDO SPREAD") == 2 && said(sim, "passed #2") == 2); // She kept her course, so both met her.
}
void misses_who_turns_away() {
    Simulation sim; miles::map = {};
    load(sim, Json::array({unit(1, "fletcher_1942", "BLUE", 0, 0, 0, 20), unit(2, "takao_1942", "RED", 3.0, 0, 0, 30)}));
    track(sim);
    { // Her first course is only a guess (GR-083). Here it is right.
        auto& known = sim.blue_contacts.at(2);
        to_east(known.estimated_lon) = east(ship(sim, 2).lon); to_north(known.estimated_lat) = north(ship(sim, 2).lat); known.estimated_heading_deg = 0.0; known.estimated_speed_kts = 30.0;
    }
    // Too far for the fast setting, and too fast a target for the others.
    CHECK(!sim.launch_single_missile(ship(sim, 1), ship(sim, 2), tubes_of(ship(sim, 1)), false) && said(sim, "would stop before it meets the target") == 1);
    to_east(ship(sim, 2).lon) = 2.0; to_north(ship(sim, 2).lat) = north(ship(sim, 1).lat);
    for (int i = 0; i < 300; ++i) sim.tick(0.1);
    CHECK(sim.launch_single_missile(ship(sim, 1), ship(sim, 2), tubes_of(ship(sim, 1)), false));
    ship(sim, 2).ordered_speed_kts = 0.0; ship(sim, 2).speed_kts = 0.0;
    for (int i = 0; i < 6000; ++i) sim.tick(0.1);
    CHECK(said(sim, "TORPEDO SPREAD") == 0 && said(sim, "reached the end of its run") == 1);
}
void reloads_and_arcs() {
    Simulation sim; miles::map = {};
    load(sim, Json::array({unit(1, "kagero_1942", "BLUE", 0, 0, 0, 10), unit(2, "takao_1942", "RED", 3.0, 0, 0, 10), unit(3, "gridley_1942", "BLUE", 0, 6, 0, 10)}));
    track(sim);
    const auto fire = [&](uint32_t id) { return sim.launch_single_missile(ship(sim, id), ship(sim, 2), tubes_of(ship(sim, id)), false); };
    CHECK(fire(1) && fire(1) && !fire(1) && said(sim, "is being reloaded") == 1 && tubes_of(ship(sim, 1)).quantity == 8);
    sim.sim_time += 4 * straight::TUBE_RELOAD_SEC + 1.0; // Twelve minutes for four tubes.
    CHECK(tubes_of(ship(sim, 1)).loaded_tubes(90.0, sim.sim_time));
    // Two of four mounts look to each side, and none straight ahead or astern beyond their gyro angle.
    auto& gridley = tubes_of(ship(sim, 3));
    CHECK(gridley.arcs.size() == 4 && game_firing_arcs::covers(gridley.arcs[0].arc, 270.0) && !game_firing_arcs::covers(gridley.arcs[0].arc, 90.0) && game_firing_arcs::covers(gridley.arcs[1].arc, 90.0));
}
void nobody_in_the_lane() {
    for (const bool blocked : {false, true}) {
        Simulation sim; miles::map = {};
        Json units = Json::array({unit(1, "fletcher_1942", "BLUE", 0, 0, 0, 10), unit(2, "takao_1942", "RED", 2.0, 0, 0, 10)});
        if (blocked) units.push_back(unit(3, "gleaves_1942", "BLUE", 1.0, 0, 0, 10));
        load(sim, std::move(units), "tight");
        for (int i = 0; i < 1800 && said(sim, "x Mk 15") == 0; ++i) sim.tick(0.1);
        CHECK((said(sim, "BLUE1 fired") > 0) == !blocked);
    }
}
} // namespace

int main() {
    tables(); attacks(); launches(); misses_who_turns_away(); reloads_and_arcs(); nobody_in_the_lane();
    std::puts("straight torpedo tests passed");
}
