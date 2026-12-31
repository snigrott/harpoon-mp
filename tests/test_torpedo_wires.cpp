// GR-087: wires that break, what a seeker hears, torpedoes that home on each other, searches above and below the layer.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int BURKE = 999000244, SUBMARINE = 685;

Json unit(int id, int ship, const char* side, double x, double y) {
    return {{"unit_id", id}, {"ship_id", ship}, {"name", "Unit " + std::to_string(id)}, {"side", side},
            {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", 0.0}, {"speed_kts", 5.0}}}};
}
void load(Simulation& sim, const char* layer = "none") {
    const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}}, {"environment", {{"sea_state", 1}, {"thermal_layer", layer}}},
        {"units", Json::array({unit(1, SUBMARINE, "BLUE", 0, 0), unit(2, BURKE, "RED", 60, 0)})}};
    sim.use_seed(1);
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity torpedo(uint32_t id, double x, double y, double course) {
    Entity t{};
    t.id = id; t.is_missile = true; t.side = Side::Blue; t.missile_launcher_id = 1;
    std::snprintf(t.name, sizeof(t.name), "Test torpedo");
    to_east(t.lon) = x; to_north(t.lat) = y; t.heading_deg = course; t.speed_kts = 45; t.fuel_remaining_nm = 9;
    t.munition.kind = Munition::Torpedo; t.munition.target_domains = {"surface", "subsurface"}; t.munition.hit_probability = 0.7;
    t.munition.seeker_range_nm = 1.0; t.munition.wire_guided = true;
    t.missile_launch.bearing_deg = course; to_east(t.missile_launch.aim_lon) = 1000; t.missile_guidance = MissileGuidance::Search;
    Simulation::make_torpedo_body(t);
    return t;
}

void settings() {
    std::string problem;
    const auto s = torpedo_settings::load(root, problem);
    CHECK(problem.empty());
    CHECK(s.wire.breaks(10, false) == 0.0 && s.wire.breaks(10.1, false) == 0.25 && s.wire.breaks(20, true) == 0.8 && s.wire.breaks(30, false) == 1.0);
    // A noisy ship is heard as far as the torpedo pings; a quiet one is found by its echo.
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
    CHECK(near(s.seeker.reach_nm(1.0, 3, 3, false, false), 1.0) && near(s.seeker.reach_nm(1.0, 3, 0, false, false), 1.0));
    CHECK(near(s.seeker.reach_nm(1.0, 3, 0, true, false), 0.75) && near(s.seeker.reach_nm(1.0, 3, 3, true, true), 1.0));
    CHECK(near(s.seeker.reach_nm(1.0, 3, 0, true, true), 0.5) && near(s.seeker.reach_nm(1.0, 3, -6, true, true), 0.375) && near(s.seeker.reach_nm(1.0, 4, -6, false, true), 0.75));

    player_folder::elsewhere() = std::filesystem::temp_directory_path() / "harpoon_torpedo_player";
    std::filesystem::create_directories(player_folder::elsewhere());
    const auto own = player_folder::elsewhere() / "torpedoes.json";
    const auto with = [&](const char* text) { std::ofstream(own) << text; return torpedo_settings::load(root, problem); };
    CHECK(with(R"({"wire":{"breaks_at_launch_percent":0}})").wire.at_launch == 0.0 && problem.empty());
    CHECK(with(R"({"wire":{"speed_percent":[1,2]}})").wire.at_launch == 0.2 && !problem.empty());
    std::filesystem::remove_all(player_folder::elsewhere());
    player_folder::elsewhere().clear();
}

void wires() {
    Simulation sim; miles::map = {}; load(sim);
    Entity& boat = sim.entities[0];
    const auto share = [&](double speed, double turn, double depth) {
        int broken = 0;
        for (int i = 0; i < 2000; ++i) {
            sim.sim_time = i * 7.0;
            boat.heading_deg = 0; boat.speed_kts = 5; boat.vertical.depth_m = 60;
            Entity t = torpedo(static_cast<uint32_t>(5000 + i), 0, 0, 0);
            t.missile_launch.launched_sec = sim.sim_time;
            sim.lay_wire(t, boat);
            t.munition.wire_guided = true; // Only what comes after the launch.
            boat.heading_deg = turn; boat.speed_kts = speed; boat.vertical.depth_m = depth;
            broken += !sim.wire_holds(t, &boat);
            if (t.munition.wire_guided) for (int n = 0; n < 5; ++n) { sim.sim_time += 1.0; CHECK(sim.wire_holds(t, &boat)); } // One throw for three minutes.
        }
        return broken / 2000.0;
    };
    const auto about = [](double a, double b) { return std::abs(a - b) < 0.04; };
    CHECK(share(8, 0, 60) == 0.0 && share(8, 40, 60) == 0.0);
    CHECK(about(share(8, 50, 60), 0.15) && about(share(8, 0, 250), 0.15));
    CHECK(about(share(14, 0, 60), 0.25) && about(share(14, 90, 60), 0.60) && about(share(18, 0, 60), 0.50));
    CHECK(share(25, 0, 60) == 1.0);
    int at_launch = 0;
    for (int i = 0; i < 2000; ++i) { sim.sim_time = i * 7.0; Entity t = torpedo(static_cast<uint32_t>(5000 + i), 0, 0, 0); sim.lay_wire(t, boat); at_launch += !t.munition.wire_guided; }
    CHECK(about(at_launch / 2000.0, 0.2));
    Entity t = torpedo(9000, 0, 0, 0);
    CHECK(!sim.wire_holds(t, nullptr));
}

// 10.2.7: after a miss, a wire that has held takes the torpedo back.
void after_a_miss() {
    Simulation sim; miles::map = {}; load(sim);
    int missed = 0, held = 0;
    for (int i = 0; i < 1500; ++i) {
        sim.sim_time = i * 7.0;
        Entity t = torpedo(static_cast<uint32_t>(9000 + i), 60, -0.1, 0);
        t.munition.hit_probability = 0.0; t.munition.wire_guided = false; t.munition.wire_trails = i % 10 != 0; // One in ten had lost it before.
        t.missile_guidance = MissileGuidance::Terminal; t.target_id = 2;
        const bool trailed = t.munition.wire_trails;
        sim.attack_with_torpedo(t, sim.entities[1]);
        CHECK(t.alive && !t.munition.wire_trails && (trailed || !t.munition.wire_guided) && t.missile_guidance == MissileGuidance::Search);
        if (trailed) { ++missed; held += t.munition.wire_guided; CHECK(!t.munition.wire_guided || t.munition.lost_target_id == 0); }
    }
    CHECK(std::abs(held / double(missed) - 0.6) < 0.05);
    // Homing by itself, it still loses the wire when the boat hurries away.
    Entity& boat = sim.entities[0];
    Entity t = torpedo(20000, 60, -5, 0);
    t.munition.wire_guided = false; t.munition.wire_trails = true;
    boat.speed_kts = 30;
    CHECK(!sim.wire_holds(t, &boat) && !t.munition.wire_trails && !t.munition.wire_guided);
}

void each_other() {
    Simulation sim; miles::map = {}; load(sim);
    const auto after = [&](Entity second, MissileGuidance first_does) {
        Entity first = torpedo(9001, 20, 20, 0); first.missile_guidance = first_does;
        sim.entities.resize(2); sim.entities.push_back(first); sim.entities.push_back(second);
        sim.meets_its_own_kind(sim.entities[3]);
        return std::pair{sim.entities[2].alive, sim.entities[3].alive};
    };
    using Alive = std::pair<bool, bool>;
    CHECK(after(torpedo(9002, 20, 19.2, 0), MissileGuidance::Search) == Alive(false, false));
    CHECK(after(torpedo(9002, 20, 19.2, 0), MissileGuidance::Terminal) == Alive(true, false)); // The first has its target.
    CHECK(after(torpedo(9002, 20, 19.2, 0), MissileGuidance::Midcourse) == Alive(true, true));
    CHECK(after(torpedo(9002, 20, 18.8, 0), MissileGuidance::Search) == Alive(true, true));    // Too far.
    CHECK(after(torpedo(9002, 20, 19.2, 20), MissileGuidance::Search) == Alive(true, true));   // Another course.
    CHECK(after(torpedo(9002, 20, 20.8, 0), MissileGuidance::Search) == Alive(true, true));    // Ahead of the other.
    Entity dropped = torpedo(9002, 20, 19.2, 20); dropped.munition.dropped = true;
    CHECK(after(dropped, MissileGuidance::Search) == Alive(false, false));
    Entity other = torpedo(9002, 20, 19.2, 0); std::snprintf(other.name, sizeof(other.name), "Another kind");
    CHECK(after(other, MissileGuidance::Search) == Alive(true, true));

    // The next one waits until the last is far enough away.
    sim.entities.resize(2);
    WeaponInventoryItem weapon; weapon.name = "Test torpedo"; weapon.acoustic_seeker_range_nm = 1.0;
    sim.entities.push_back(torpedo(9003, 0, 0.5, 0));
    const auto waits = [&](double course) { return !sim.torpedo_ahead(sim.entities[0], weapon, Munition::Torpedo, course, 0, 10).empty(); };
    CHECK(waits(0) && waits(350) && !waits(20));
    to_north(sim.entities[2].lat) = 1.1; CHECK(!waits(0));
    to_north(sim.entities[2].lat) = 0.5; weapon.wake_homing_only = true; CHECK(!waits(0));
}

void layers() {
    Simulation sim; miles::map = {}; load(sim, "moderate");
    Entity t = torpedo(9001, 20, 20, 0);
    t.munition.wire_guided = false; t.munition.dropped = true; t.munition.search_depth_m = 60; t.missile_launch.aim_reached = true;
    double low = 0, high = 1000, west = 100, east = 0;
    for (int i = 0; i < 400 && t.alive; ++i) {
        sim.sim_time += 1.0; sim.update_torpedo(t, 1.0);
        if (i > 20) { low = std::max(low, t.vertical.depth_m); high = std::min(high, t.vertical.depth_m); }
        west = std::min(west, miles::east(t.lon)); east = std::max(east, miles::east(t.lon));
    }
    CHECK(low > 55 && high < 30);
    CHECK(std::abs(east - west - 0.5) < 0.03); // Circles of half a mile.

    // As ordered, it stays on one side of the layer.
    for (const SearchLayer layer : {SearchLayer::Above, SearchLayer::Below}) {
        Entity ordered = torpedo(9002, 20, 20, 0);
        ordered.munition.wire_guided = false; ordered.munition.dropped = true; ordered.munition.search_depth_m = 60; ordered.missile_launch.aim_reached = true;
        sim.order_search_layer(ordered.munition, layer, 20, 20);
        for (int i = 0; i < 400; ++i) {
            sim.sim_time += 1.0; sim.update_torpedo(ordered, 1.0);
            if (i > 20) CHECK((ordered.vertical.depth_m > 50) == (layer == SearchLayer::Below));
        }
    }
    MunitionProfile shallow; shallow.search_depth_m = 60; shallow.max_target_depth_m = 40;
    sim.order_search_layer(shallow, SearchLayer::Below, 20, 20); CHECK(shallow.search_depth_m == 40); // No deeper than it can go.

    // On its wire it can be told later. Off it, it cannot.
    const auto told = [&](bool wire, Side side) {
        sim.entities.resize(2);
        Entity t = torpedo(9003, 20, 20, 0); t.munition.wire_guided = wire; t.munition.search_depth_m = 60;
        t.munition.wire_depth_level = game_acoustic_layer::depth_band(sim.entities[0].vertical.depth_m);
        sim.entities.push_back(t);
        CommandPacket order{}; order.controlled_id = 1; order.torpedo_id = 9003; order.path.search_layer = SearchLayer::Above;
        sim.queue_command(side, order); sim.tick(0.25);
        return sim.entities[2].munition.search_depth_m < 50;
    };
    CHECK(told(true, Side::Blue) && !told(false, Side::Blue) && !told(true, Side::Red));
    Simulation mixed; miles::map = {}; load(mixed, "none");
    MunitionProfile any; any.search_depth_m = 33; mixed.order_search_layer(any, SearchLayer::Above, 0, 0);
    CHECK(any.search_depth_m == 33 && !any.search_layer); // No layer, no difference.
    WeaponPath path; path.search_layer = static_cast<SearchLayer>(3); CHECK(!game_weapon_path::valid(path));
}
} // namespace

int main() {
    settings();
    wires();
    after_a_miss();
    each_other();
    layers();
    std::puts("GR-087 torpedo wires and searches: ok");
}
