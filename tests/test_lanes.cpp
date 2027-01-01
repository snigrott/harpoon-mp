// GR-097: merchants keep to the lanes, fishing boats out of them, and a warship may hide among them.
#include "miles.hpp"
#include "computer_players.hpp"
#include "scenario_hunt.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

// "voyages": how RED ships of every kind sail, for 7 hours each, which runs at night. Without it: one ferry, and the rest.
int main(int argc, char** argv) {
    const bool voyages = argc > 1 && std::string(argv[1]) == "voyages";
    const std::filesystem::path root(HARPOON_SOURCE_DIR);
    std::string problem;
    auto use = std::make_shared<SeaUse>();
    auto coast = std::make_shared<Coastline>();
    auto depths = std::make_shared<SeaDepths>();
    CHECK(use->load(root / SeaUse::MAP_FILE, problem) && coast->load(root / "maps" / "regional" / "ne_10m_land.geojson", problem) && depths->load(root / SeaDepths::MAP_FILE, problem));
    const auto catalog = scenario_files::platforms(root);
    const auto doctrines = game_strategy::Catalog::load(root);
    const scenario_shipping::Sea sea{*use, *coast, depths.get()};
    const std::array<int, 3> blue_player{0, 1, 0};
    const auto start = [&](Simulation& sim, const ScenarioDocument& d) {
        if (!miles::load_json(sim, nlohmann::json::parse(d.root().dump()), root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
        sim.coastline = coast; sim.sea_use = use; sim.use_sea_depths(depths);
    };
    const auto named = [](Simulation& sim, const std::string& name) -> Entity& {
        for (auto& e : sim.entities) if (name == e.name) return e;
        std::fprintf(stderr, "no %s\n", name.c_str()); std::exit(1);
    };

    // A lane as part of a way: near the plotted course, not much longer, never over land.
    {
        const SeaUse::Point a{46.2, 12.35}, b{49.8, 12.15}; // Beside the lane through the Gulf of Aden.
        const auto way = sea_way::through_lane(*use, coast.get(), a, b);
        CHECK(way.size() >= 2);
        double nm = SeaUse::miles(a, way.front()) + SeaUse::miles(way.back(), b);
        for (size_t i = 0; i < way.size(); ++i) {
            CHECK(sea_way::off_course(a, b, way[i]) <= 27.0 && use->nearest(way[i]).nm < 3.0);
            if (i) nm += SeaUse::miles(way[i - 1], way[i]);
        }
        CHECK(nm <= 1.2 * SeaUse::miles(a, b));
        CHECK(sea_way::through_lane(*use, coast.get(), a, {46.4, 12.4}).empty());         // Too short to be worth it.
        CHECK(sea_way::through_lane(*use, coast.get(), {47.5, 11.4}, {47.5, 13.9}).empty()); // Across the lane, not along it.
        sea_way::Limits strict; strict.aside_nm = 2.0;
        CHECK(sea_way::through_lane(*use, coast.get(), {46.2, 12.0}, {49.8, 11.8}, strict).empty()); // Too far off its course.
    }

    // The same number makes the same scenario. Every kind loads and has its reference: a route or an area.
    for (const auto task : {scenario_hunt::Task::Convoy, scenario_hunt::Task::Ferry, scenario_hunt::Task::Patrol})
        for (uint32_t seed = 1; seed <= 8; ++seed) {
            const auto d = scenario_hunt::make(catalog, doctrines, sea, {task, seed});
            if (seed == 1) CHECK(d.root() == scenario_hunt::make(catalog, doctrines, sea, {task, seed}).root());
            Simulation sim; miles::map = {};
            start(sim, d);
            for (const auto& e : sim.entities) {
                CHECK(!sim.ashore(e));
                if (e.side == Side::Red) CHECK(!e.route.empty() || e.mission || !e.following.empty());
            }
        }

    // Without BLUE: how a RED ship sails. "fight": it is hit after so many seconds.
    struct Sailed { double in_lane = 0.0, silent = 0.0, widest = 0.0, fastest = 0.0; bool grounded = false; int entered = 0, left = 0; double after = 0.0; bool plotted = false; };
    const auto sail = [&](scenario_hunt::Task task, uint32_t seed, bool hides, double hours, double fight) {
        auto d = scenario_hunt::make(catalog, doctrines, sea, {task, seed});
        auto& units = d.units();
        for (size_t i = units.size(); i-- > 0;) if (units[i]["side"] == "BLUE") units.erase(i);
        const char* name = task == scenario_hunt::Task::Convoy ? "Sokol" : "Grom";
        for (auto& u : units) if (u["name"] == name) u["hides_in_traffic"] = hides;
        Simulation sim; miles::map = {};
        start(sim, d);
        ComputerPlayers computer(true);
        const auto globe = [](double lon, double lat) { return SeaUse::Point{lon, lat}; };
        const Entity& ship = named(sim, name);
        const auto from = globe(ship.lon, ship.lat);
        const auto route = ship.route;
        const auto to = route.empty() ? from : globe(route.front().lon, route.front().lat);
        const bool patrol = task == scenario_hunt::Task::Patrol;
        Sailed r;
        int inside = 0, quiet = 0, all = 0, late = 0, late_inside = 0;
        for (double t = 0.0; t < hours * 3600.0; t += 1.0) {
            if (fight > 0.0 && t == fight) named(sim, name).dp -= 5;
            computer.update(sim, blue_player);
            sim.tick(1.0);
            if (std::fmod(t, 60.0) != 0.0) continue;
            const Entity& e = named(sim, name);
            const auto at = globe(e.lon, e.lat);
            const bool lane = use->nearest(at).nm < 3.0;
            if (!patrol) r.widest = std::max(r.widest, sea_way::off_course(from, to, at));
            r.fastest = std::max(r.fastest, e.speed_kts);
            r.grounded |= e.aground_until_sec >= 0.0;
            ++all; inside += lane;
            if (lane) quiet += std::none_of(e.radars.begin(), e.radars.end(), [](const auto& radar) { return radar.active_emitting; });
            if (fight > 0.0 && t > fight + 1800.0) { ++late; late_inside += lane; }
        }
        for (const auto& l : sim.event_log) {
            if (l.find(std::string("DECISION: ") + name) == std::string::npos) continue;
            r.entered += l.find("hides in a shipping lane") != std::string::npos;
            r.left += l.find("leaves the shipping lane") != std::string::npos;
        }
        r.in_lane = all ? static_cast<double>(inside) / all : 0.0;
        r.silent = inside ? static_cast<double>(quiet) / inside : 0.0;
        r.after = late ? static_cast<double>(late_inside) / late : 0.0;
        const Entity& e = named(sim, name);
        r.plotted = !e.route.empty() && geo::distance(e.route.front(), route.front()) < 0.01;
        std::printf("task %d seed %u hides %d fight %.0f: lane %.0f%% after %.0f%% silent %.0f%% widest %.1f nm fastest %.1f entered %d left %d plotted %d\n",
            static_cast<int>(task), seed, hides, fight, 100 * r.in_lane, 100 * r.after, 100 * r.silent, r.widest, r.fastest, r.entered, r.left, r.plotted);
        return r;
    };
    for (const auto task : {scenario_hunt::Task::Convoy, scenario_hunt::Task::Ferry, scenario_hunt::Task::Patrol})
        for (const uint32_t seed : {3u, 4u}) {
            if (voyages == (task == scenario_hunt::Task::Ferry && seed == 4u)) continue;
            const auto hidden = sail(task, seed, true, 7.0, 0.0);
            CHECK(!hidden.grounded && hidden.entered && hidden.in_lane > 0.4);
            CHECK(hidden.silent > 0.99 && hidden.widest <= 28.0 && hidden.fastest < 16.0);
            if (seed == 3u) continue; // Once is enough for the rest.
            const auto open = sail(task, seed, false, 7.0, 0.0);
            CHECK(!open.grounded && !open.entered && (task == scenario_hunt::Task::Patrol || hidden.in_lane > open.in_lane + 0.2));
            // Hit after two hours: out of the lane, back to the plotted course, and never again.
            const auto fought = sail(task, seed, true, 5.0, 7200.0);
            CHECK(fought.entered == 1 && fought.left == 1 && (task != scenario_hunt::Task::Convoy || fought.plotted));
            // Hit before it could begin: it does not start to hide.
            CHECK(!sail(task, seed, true, 2.0, 1.0).entered);
        }

    // Masters of ships that nobody has given a route.
    if (!voyages) {
        auto d = ScenarioDocument::blank(doctrines);
        d.section("map")["center_lat"] = 12.4; d.section("map")["center_lon"] = 47.5;
        const auto kind = [&](const char* name) -> const scenario_files::Platform& { for (const auto& [id, p] : catalog) if (p.name == name) return p; std::exit(1); };
        const auto put = [&](const char* type, const char* name, SeaUse::Point at, double course) {
            auto& u = *d.unit(d.add(kind(type), "NEUTRAL", at));
            u["name"] = name; ScenarioDocument::set_course(u, course);
            ScenarioDocument::set_speed(u, 12.0);
        };
        const auto lane = use->nearest({47.5, 12.4});
        put("Generic Bulk Carrier", "East", {lane.at.lon, lane.at.lat + 0.1}, 95.0);
        put("Generic Product Tanker", "West", {lane.at.lon + 0.5, lane.at.lat - 0.1}, 275.0);
        put("Generic Bulk Carrier", "North", {lane.at.lon - 0.5, lane.at.lat + 0.1}, 5.0);  // Crosses the lane: it has somewhere else to go.
        put("Generic Fishing Trawler", "Boat", {45.2, 10.9}, 0.0);
        put("Generic Fishing Trawler", "In the way", {44.6, 12.55}, 90.0);
        Simulation sim; miles::map = {};
        start(sim, d);
        ComputerPlayers computer(false); // Whether or not the computer plays a side.
        const auto at = [&](const char* name) { const Entity& e = named(sim, name); return geo::place(e); };
        const auto first = at("Boat");
        double lane_least = 1e9, strayed = 0.0;
        for (double t = 0.0; t < 20.0 * 3600.0; t += 1.0) {
            computer.update(sim, blue_player);
            sim.tick(1.0);
            if (std::fmod(t, 300.0) != 0.0) continue;
            for (const auto& e : sim.entities) CHECK(e.aground_until_sec < 0.0);
            if (t > 3.0 * 3600.0 && t < 12.0 * 3600.0) for (const char* ship : {"East", "West"}) CHECK(use->nearest(at(ship)).nm < 6.0);
            lane_least = std::min(lane_least, use->nearest(at("Boat")).nm);
            strayed = std::max(strayed, SeaUse::miles(first, at("Boat")));
            if (t > 8.0 * 3600.0) CHECK(use->nearest(at("In the way")).nm > 7.0);
        }
        CHECK(named(sim, "North").route.empty());
        CHECK(at("East").lon > 48.5 && at("West").lon < 46.5); // Each its own way.
        CHECK(lane_least > 8.0 && strayed > 2.0 && strayed < 90.0 && named(sim, "Boat").speed_kts < 9.0);
        // A player of the neutral side commands them alone.
        Simulation played; miles::map = {};
        start(played, d);
        ComputerPlayers nobody(false);
        for (int t = 0; t < 120; ++t) { nobody.update(played, {1, 1, 0}); played.tick(1.0); }
        CHECK(named(played, "East").route.empty());
    }
    std::puts("shipping lane behavior checks passed");
}
