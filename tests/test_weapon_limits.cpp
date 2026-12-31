// GR-088: heavy seas, friendly ships beside a low target, and land that draws seekers.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int BURKE = 999000244, PERRY = 1769;

int id_of(const char* file) { Json r; std::ifstream(root / "database" / "ships" / file) >> r; return r.at("ship_id"); }
Json unit(int id, int ship, const char* side, double x, double y) {
    return {{"unit_id", id}, {"ship_id", ship}, {"name", "Unit " + std::to_string(id)}, {"side", side},
            {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", 0.0}, {"speed_kts", 5.0}}}};
}
void load(Simulation& sim, Json units) {
    const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}}, {"environment", {{"sea_state", 1}}}, {"units", std::move(units)}};
    sim.use_seed(1);
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
WeaponInventoryItem& weapon(Entity& ship, const char* name) {
    for (auto& w : ship.weapon_inventory) if (w.name.find(name) != std::string::npos) return w;
    std::fprintf(stderr, "no %s\n", name); std::exit(1);
}

void settings() {
    std::string problem;
    const auto s = weapon_settings::load(root, problem);
    CHECK(problem.empty() && s.turning_sea == 7 && s.turning_sea_small == 5 && s.fixed_sea == 9);
    player_folder::elsewhere() = std::filesystem::temp_directory_path() / "harpoon_weapon_player";
    std::filesystem::create_directories(player_folder::elsewhere());
    const auto own = player_folder::elsewhere() / "weapons.json";
    const auto with = [&](const char* text) { std::ofstream(own) << text; return weapon_settings::load(root, problem); };
    CHECK(with(R"({"sea":{"fixed_launchers":10}})").fixed_sea == 10 && problem.empty());
    CHECK(with(R"({"sam":{"low_m":-1}})").sam_low_m == 30 && !problem.empty());
    std::filesystem::remove_all(player_folder::elsewhere());
    player_folder::elsewhere().clear();
}

void seas() {
    Simulation sim; miles::map = {};
    load(sim, Json::array({unit(1, PERRY, "BLUE", 0, 0), unit(2, BURKE, "BLUE", 5, 0), unit(3, id_of("nanuchka_iii_project_1234_1_osa_ma.json"), "RED", 50, 0),
        unit(4, id_of("krivak_i_project_1135.json"), "RED", 60, 0)}));
    const auto stops = [&](size_t ship, const char* name, int sea) { sim.sea_state = sea; return sim.sea_stops(sim.entities[ship], weapon(sim.entities[ship], name)); };
    CHECK(!stops(0, "SM-1", 6) && stops(0, "SM-1", 7) && stops(0, "Harpoon", 7)); // One launcher on the bow for both.
    CHECK(!stops(1, "SM-2", 8) && stops(1, "SM-2", 9) && !stops(1, "Harpoon", 8)); // Cells and fixed tubes.
    CHECK(!stops(2, "Malakhit", 8) && !stops(2, "Osa", 6 - 2));
    CHECK(sim.entities[2].visual_size() < weapon_settings::SMALL_CRAFT_SIZE || stops(2, "Osa", 5));
    CHECK(stops(2, "Osa", 7) && stops(3, "RGB-60", 7) && !stops(3, "RGB-60", 6));
    CHECK(!stops(0, "Mk46", 9)); // Tubes are no launchers.
}

void beside_friends() {
    Simulation sim; miles::map = {};
    load(sim, Json::array({unit(1, BURKE, "BLUE", 0, 0), unit(2, PERRY, "BLUE", 0.5, 10), unit(3, PERRY, "RED", 0, 60)}));
    Entity target{};
    target.id = 900; target.side = Side::Red; target.is_missile = true; target.vertical.domain = OperatingDomain::Air;
    to_east(target.lon) = 0; to_north(target.lat) = 15; target.vertical.altitude_m = 10;
    auto& sam = weapon(sim.entities[0], "SM-2");
    const auto beside = [&] { return sim.friendly_beside(sim.entities[0], sam, target) != nullptr; };
    CHECK(beside());
    target.vertical.altitude_m = 100; CHECK(!beside());
    target.vertical.altitude_m = 10; to_east(target.lon) = -1; CHECK(!beside()); // Seven degrees apart.
    to_east(target.lon) = 0; sim.entities[1].side = Side::Red; CHECK(!beside());
}

void near_land() {
    Simulation sim; miles::map = {};
    load(sim, Json::array({unit(1, BURKE, "BLUE", 0, 0), unit(2, PERRY, "RED", 0, 30)}));
    // A small island four miles beyond the target.
    const auto file = std::filesystem::temp_directory_path() / "harpoon_island.geojson";
    const auto at = [](double x, double y) { return Json::array({x / 60.0, y / 60.0}); };
    std::ofstream(file) << Json{{"type", "FeatureCollection"}, {"features", Json::array({{{"type", "Feature"}, {"properties", Json::object()}, {"geometry",
        {{"type", "Polygon"}, {"coordinates", Json::array({Json::array({at(-2, 34), at(2, 34), at(2, 36), at(-2, 36), at(-2, 34)})})}}}}})}};
    auto island = std::make_shared<Coastline>();
    std::string problem;
    CHECK(island->load(file, problem));
    std::filesystem::remove(file);
    auto& harpoon = weapon(sim.entities[0], "Harpoon");
    auto seeker = game_missile_guidance::seeker_from_catalogue(harpoon.catalogue_attributes, harpoon.max_range_nm);
    const auto drawn = [&](double x, double y, double heading, double target_y) { return sim.land_draws(seeker, miles::at(x, y), heading, miles::at(0, target_y)); };
    CHECK(!drawn(0, 20, 0, 30)); // No coastline known.
    sim.coastline = island;
    CHECK(drawn(0, 20, 0, 30));
    CHECK(!drawn(0, 20, 0, 28));    // Six miles off.
    CHECK(drawn(10, 30, 270, 30) && !drawn(0, 33.5, 180, 30)); // From the side it is still in view, behind the missile it is not.
    seeker.generation = 4; CHECK(!drawn(0, 20, 0, 30));

    // In flight: the missile is lost. One that comes from the land is not.
    for (const bool behind : {true, false}) {
        Simulation game; miles::map = {};
        load(game, Json::array({unit(1, BURKE, "BLUE", 0, 0), unit(2, PERRY, "RED", 0, 30)}));
        game.coastline = island;
        Entity m{};
        m.id = 900; m.is_missile = true; m.side = Side::Blue; m.missile_launcher_id = 1; m.speed_kts = 500; m.fuel_remaining_nm = 40;
        m.vertical.domain = OperatingDomain::Air; m.vertical.altitude_m = 15;
        to_east(m.lon) = 0; to_north(m.lat) = behind ? 20 : 33.5; m.heading_deg = behind ? 0 : 180;
        m.missile_seeker = game_missile_guidance::seeker_from_catalogue(harpoon.catalogue_attributes, harpoon.max_range_nm);
        m.missile_seeker_emitting = true; m.missile_guidance = MissileGuidance::Search;
        to_east(m.missile_launch.origin_lon) = east(m.lon); to_north(m.missile_launch.origin_lat) = north(m.lat); to_north(m.missile_launch.aim_lat) = 30; m.missile_launch.bearing_deg = m.heading_deg;
        game.entities.push_back(m);
        bool locked = false;
        for (int i = 0; i < 30 && !locked; ++i) {
            game.tick(0.25);
            for (const auto& e : game.entities) locked |= e.id == 900 && e.alive && e.missile_guidance == MissileGuidance::Terminal;
        }
        const bool flies = std::any_of(game.entities.begin(), game.entities.end(), [](const Entity& e) { return e.id == 900 && e.alive; });
        CHECK(behind ? !locked && !flies : locked);
    }
}
} // namespace

int main() {
    settings();
    seas();
    beside_friends();
    near_land();
    std::puts("GR-088 weapon limits: ok");
}
