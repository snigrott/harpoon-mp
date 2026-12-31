// GR-117: strikes on bases: parts, chances, runways that are cut and filled, air defences.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int KEFLAVIK = 999000105, KINLOSS = 999000107, EAGLE = 4674, INTRUDER = 999000125;

Json unit(int id, int ship, const char* side, double x, double y) {
    return {{"unit_id", id}, {"ship_id", ship}, {"name", "Unit " + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}}};
}
void load(Simulation& sim, Json units) {
    miles::map = {};
    const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}}, {"environment", {{"sea_state", 1}}}, {"units", std::move(units)}};
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}

void numbers() {
    std::string problem;
    const auto s = strikes::load(root, problem);
    CHECK(problem.empty());
    CHECK(s.chance(BasePart::Runway, 10) > 0.84 && s.chance(BasePart::Radar, 10) > 0.5 && s.chance(BasePart::Radar, 10) < s.chance(BasePart::Buildings, 10));
    CHECK(s.chance(BasePart::Runway, 150) < 0.15 && s.chance(BasePart::Radar, 150) < 0.02 && s.chance(BasePart::Radar, 0) == s.chance(BasePart::Radar, s.default_cep_m));
    CHECK(s.shelled(0.0) == BasePart::Runway && s.shelled(0.3) == BasePart::Shelters && s.shelled(0.58) == BasePart::Defences && s.shelled(0.7) == BasePart::Automatic);
    CHECK(strikes::longest_piece(0) == 1.0 && std::abs(strikes::longest_piece(1) - 0.75) < 1e-9 && strikes::longest_piece(8) < 0.33);
    strikes::Field field{{{3000}, {1000}}};
    field.cut(0, 100); field.cut(1, 100); field.cut(2, 100);
    CHECK(field.runways[0].cuts == 3 && field.longest_m() < 1700 && field.cuts() == 3);
    CHECK(!field.repair(99, 100) && field.repair(100, 100) && field.cuts() == 2 && !field.repair(150, 100) && field.repair(200, 100) && field.repair(300, 100));
    CHECK(field.longest_m() == 3000 && field.repaired_sec < 0.0);
}

void parts() {
    Json plane = unit(2, EAGLE, "BLUE", 0, 0), other = unit(3, EAGLE, "BLUE", 0, 0);
    for (Json* p : {&plane, &other}) { p->erase("position"); (*p)["based_on"] = 1; (*p)["aircraft_status"] = "parked"; }
    Simulation sim; load(sim, Json::array({unit(1, KINLOSS, "BLUE", 0, 0), plane, other}));
    Entity& base = sim.entities[0];
    CHECK(base.host.runway_m == 2375 && sim.aboard.size() == 2);
    const auto& f15 = sim.aboard[0].unit.flight.spec;
    CHECK(base.host.takes(f15));
    int cuts = 0;
    while (base.host.takes(f15) && cuts < 12) { sim.strike_part(base, sim.part_to_hit(base, BasePart::Automatic), 0, "test", {}); ++cuts; }
    CHECK(cuts >= 2 && cuts < 12 && base.field.cuts() == cuts); // By now it cannot leave.
    const auto view = sim.build_snapshot(Side::Blue);
    CHECK(view.tracks[0].runway_cuts == cuts && view.tracks[0].runway_repair_sec > 0.0f && view.tracks[0].runway_m < 2375.0f);
    for (int hours = 0; hours < 3 * cuts + 1; ++hours) { sim.sim_time += 3600; sim.repair_bases(); }
    CHECK(base.field.cuts() == 0 && base.host.runway_m == 2375);
    const int whole = base.dp;
    CHECK(!base.radars.empty());
    sim.strike_part(base, BasePart::Radar, 5, "test", {});
    CHECK(base.radars.empty() && base.dp == whole - 5);
    CHECK(sim.part_to_hit(base, BasePart::Radar) == BasePart::Buildings && sim.part_to_hit(base, BasePart::Defences) == BasePart::Buildings);
    for (int i = 0; i < 3 && !sim.aboard.empty(); ++i) sim.strike_part(base, BasePart::Shelters, 0, "test", {});
    CHECK(sim.aboard.empty());
}

// GR-118: bombs.
void bombs() {
    using strikes::BombKind;
    CHECK(std::abs(strikes::fall_sec(4905) - 31.6) < 0.1);
    CHECK(strikes::on_deck(150, 20, 2) > 0.99 && strikes::on_deck(150, 20, 60) < 0.2 && strikes::on_deck(270, 33, 60) > strikes::on_deck(150, 20, 60));
    const auto raid = [](const char* loadout, double height, Json target, Json environment = {{"sea_state", 1}}, BasePart part = BasePart::Automatic) {
        Json plane = unit(2, INTRUDER, "BLUE", 0, -25);
        plane["altitude_m"] = height; plane["loadout"] = loadout; plane["rules_of_engagement"] = {{"radar", "active"}}; plane["navigation"] = {{"heading_deg", 40.0}, {"speed_kts", 420.0}};
        auto sim = std::make_unique<Simulation>();
        miles::map = {};
        const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}}, {"environment", std::move(environment)}, {"units", {std::move(target), plane}}};
        if (!miles::load_json(*sim, file, root)) { std::fprintf(stderr, "%s\n", sim->load_error.c_str()); std::exit(1); }
        for (int i = 0; i < 60; ++i) sim->tick(1.0);
        Entity& a6 = sim->entities[1];
        auto& weapon = a6.weapon_inventory.front();
        const int all = weapon.quantity;
        WeaponPath path; path.aim_part = part;
        for (int i = 0; i < all; ++i) if (!sim->launch_single_missile(a6, sim->entities[0], weapon, false, TorpedoSpeed::Automatic, path)) { std::puts(sim->last_event_line.c_str()); break; }
        CHECK(weapon.quantity == all && a6.bomb_run.count == all);
        for (int i = 0; i < 600 && (sim->entities[1].bomb_run.active() || !sim->falling_bombs.empty()); ++i) sim->tick(1.0);
        CHECK(!sim->entities[1].bomb_run.active() && sim->falling_bombs.empty());
        return sim;
    };
    const Json base = unit(1, KINLOSS, "RED", 0, 0);
    { const auto sim = raid("gbu12", 5000, base);
      CHECK(sim->entities[1].weapon_inventory.front().quantity == 0 && sim->entities[0].field.cuts() >= 2 && sim->entities[0].dp < sim->entities[0].max_dp); }
    { const auto sim = raid("mk82", 1500, base, {{"sea_state", 1}}, BasePart::Buildings);
      CHECK(sim->entities[0].field.cuts() == 0 && sim->entities[0].dp < sim->entities[0].max_dp && sim->entities[1].weapon_inventory.front().quantity == 0); }
    { const auto sim = raid("gbu12", 5000, base, {{"sea_state", 1}, {"clouds", {{{"cover", "solid"}, {"base_m", 1000}, {"top_m", 2000}}}}});
      CHECK(sim->entities[1].weapon_inventory.front().quantity == 4); }    // The laser does not get through.
    { const auto sim = raid("mk82", 60, base); CHECK(sim->entities[1].weapon_inventory.front().quantity == 12); }
    { const auto sim = raid("gbu12", 5000, unit(1, 1169, "RED", 0, 0)); // Iowa.
      CHECK(sim->entities[0].length_m == 271 && sim->entities[0].dp < sim->entities[0].max_dp); }
}

// X3: a battery at a base fires at what comes near by itself.
void defences() {
    Json raid = unit(2, INTRUDER, "BLUE", 0, -30);
    raid["altitude_m"] = 6000; raid["navigation"] = {{"heading_deg", 0.0}, {"speed_kts", 420.0}};
    Json base = unit(1, KEFLAVIK, "RED", 0, 0);
    base["rules_of_engagement"] = {{"radar", "active"}, {"weapons_air", "free"}};
    { Simulation sim; load(sim, Json::array({base, raid})); CHECK(sim.entities[0].weapon_inventory.empty()); }
    base["loadout"] = "hawk";
    Simulation sim; load(sim, Json::array({base, raid}));
    CHECK(sim.entities[0].weapon_inventory.size() == 1 && sim.entities[0].weapon_inventory[0].quantity == 18);
    bool fired = false;
    for (int i = 0; i < 240 && !fired; ++i) { sim.tick(1.0); fired = sim.entities[0].weapon_inventory[0].quantity < 18; }
    CHECK(fired);
}
}

int main() { numbers(); parts(); bombs(); defences(); std::puts("GR-117 strikes: ok"); }
