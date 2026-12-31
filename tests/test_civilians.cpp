// GR-105: civil flights keep out of a fight that their crews see or are warned about.
#include "miles.hpp"
#include "sim_core.hpp"
#include "air_use.hpp"
#include "scenario_air_traffic.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
using namespace doctrine;
const std::filesystem::path root = HARPOON_SOURCE_DIR;

void geometry() {
    const auto P = [](double x, double y) { return miles::at(x, y); };
    const std::vector<Danger> one{{P(100, 0), 60}};
    Detour d;
    CHECK(keep_clear(P(0, 100), {P(300, 100)}, one, d) == KeepClear::GoOn);
    CHECK(keep_clear(P(0, 0), {P(20, 0), P(90, 5), P(300, 0)}, one, d) == KeepClear::GoRound && d.first == 1 && d.resume == 2 && !d.around.empty());
    Spot at = P(20, 0);
    double nm = 0.0;
    d.around.push_back(P(300, 0));
    for (const Spot& p : d.around) { CHECK(passes(at, p, P(100, 0)) >= 60); nm += apart(at, p); at = p; }
    CHECK(nm < 330.0); // 280 straight.
    // Two fights with a gap too narrow: round both.
    const std::vector<Danger> two{{P(100, 50), 60}, {P(100, -40), 60}};
    CHECK(keep_clear(P(0, 0), {P(300, 0)}, two, d) == KeepClear::GoRound);
    at = P(0, 0);
    for (const Spot& p : d.around) { for (const auto& danger : two) CHECK(passes(at, p, danger.at) >= 60); at = p; }
    // Already inside: out of it, never closer.
    CHECK(keep_clear(P(70, 0), {P(300, 0)}, one, d) == KeepClear::GoRound && passes(P(70, 0), d.around.front(), P(100, 0)) > 28.0);
    CHECK(keep_clear(P(100, 30), {P(100, 300)}, one, d) == KeepClear::GoOn);
    CHECK(keep_clear(P(0, 0), {P(100, 20)}, one, d) == KeepClear::NotThere);
}

Json plane(uint32_t id, double x, double y, double course, Json route, double departs = 0.0, double altitude = 10700.0) {
    return {{"unit_id", id}, {"ship_id", 999000281}, {"name", "Flight " + std::to_string(100 + id)}, {"side", "NEUTRAL"}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"heading_deg", course}, {"speed_kts", altitude < 1000 ? 160 : 450}}}, {"operating_domain", "AIR"}, {"altitude_m", altitude}, {"route", route}, {"flight_plan", {{"departs_min", departs}}}};
}
Json point(double x, double y) { return {{"x_nm", x}, {"y_nm", y}}; }
Json ship(uint32_t id, const char* side, double x, double y) {
    return {{"unit_id", id}, {"ship_id", 1769}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", 0}, {"speed_kts", 0}}}};
}
void load(Simulation& sim, Json units, double visibility = 100.0, double lat = 0.0, double lon = 0.0) {
    const Json hold{{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"weapons_subsurface", "hold"}};
    const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", lat}, {"center_lon", lon}}}, {"environment", {{"visibility_percent", visibility}}},
        {"sides", Json::array({{{"id", "BLUE"}, {"rules_of_engagement", hold}}, {{"id", "RED"}, {"rules_of_engagement", hold}}})}, {"units", units}};
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity* find(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return &e; return nullptr; }

// One that comes closer than 40 nm sees it, warns the others, and they go round; all of them get where they wanted.
void round_it() {
    Simulation sim; miles::map = {};
    load(sim, Json::array({ship(1, "BLUE", 0, 0), ship(2, "RED", 10, 0), plane(3, -30, 0, 90, Json::array({point(400, 0)})), plane(4, -250, 0, 90, Json::array({point(-200, 0), point(0, 0), point(400, 0)})),
        plane(5, 0, 350, 180, Json::array({point(0, -400)})), plane(6, 90, 300, 180, Json::array({point(90, -400)}))}));
    CHECK(sim.entities.size() == 6);
    for (int i = 0; i < 60; ++i) sim.tick(1.0);
    CHECK(find(sim, 3)->route.size() == 1 && find(sim, 4)->route.size() == 3); // Peace.
    sim.note_shot(*find(sim, 1), *find(sim, 2));
    for (int i = 0; i < 10; ++i) sim.tick(1.0);
    CHECK(find(sim, 3)->route.size() > 1 && find(sim, 4)->route.size() == 3); // Seen, and not heard of yet.
    std::map<uint32_t, double> near;
    std::map<uint32_t, Spot> last;
    double turned = -1.0;
    for (int i = 0; i < 6000; ++i) {
        if (i < 3000 && i % 60 == 0) sim.note_shot(*find(sim, 2), *find(sim, 1));
        sim.tick(1.0);
        if (turned < 0.0 && (find(sim, 4)->route.size() != 3 || std::abs(north(find(sim, 4)->route[1].lat) - 0.0) > 1e-4)) turned = i;
        for (const auto& e : sim.entities) if (e.id > 2) {
            const double nm = std::hypot(east(e.lon), north(e.lat)); // RED is 10 nm off: the same fight.
            near[e.id] = near.contains(e.id) ? std::min(near[e.id], nm) : nm;
            last[e.id] = {e.lon, e.lat};
        }
    }
    CHECK(turned >= 40.0 && turned <= 70.0);
    std::printf("nearest: %.1f %.1f %.1f %.1f\n", near[3], near[4], near[5], near[6]);
    CHECK(near[4] > 56.0 && near[5] > 56.0 && near[6] > 75.0 && near[3] > 15.0);
    CHECK(sim.entities.size() == 2); // At the end of their routes.
    CHECK(apart(last[4], miles::at(400, 0)) < 5.0 && apart(last[5], miles::at(0, -400)) < 5.0 && apart(last[3], miles::at(400, 0)) < 5.0);
}

// Nobody civil saw it: nobody knows. In thick weather one has to come closer.
void unseen() {
    for (const double visibility : {100.0, 40.0}) {
        Simulation sim; miles::map = {};
        load(sim, Json::array({ship(1, "BLUE", 0, 0), ship(2, "RED", 5, 0), plane(3, -200, 0, 90, Json::array({point(400, 0)}))}), visibility);
        double nearest = 1e9;
        sim.note_shot(*find(sim, 1), *find(sim, 2));
        for (int i = 0; i < 2400; ++i) {
            if (i % 5 == 0) sim.note_shot(*find(sim, 1), *find(sim, 2));
            sim.tick(1.0);
            const Entity* e = find(sim, 3);
            if (!e) break;
            if (e->route.size() > 1 && nearest > 1e8) nearest = std::hypot(east(e->lon), north(e->lat));
        }
        CHECK(nearest <= 40.0 * visibility / 100.0 && nearest > 40.0 * visibility / 100.0 - 3.0);
    }
}

// Bound for an airport beside a fight: down at another one, in line with its runway. Nobody takes off beside it either, until it is quiet.
void airports() {
    Simulation sim; miles::map = {};
    const auto chart_of_game = std::make_shared<AirUse>();
    std::string problem;
    CHECK(chart_of_game->load(root / AirUse::MAP_FILE, problem));
    const AirUse& use = *chart_of_game;
    const geo::Chart chart{61.0, 3.0};
    const auto field = [&](const char* code) { for (const auto& a : use.airports) if (a.code == code) return chart.miles(a.at); CHECK(false); return geo::Miles{}; };
    const auto bergen = field("ENBR");
    load(sim, Json::array({ship(1, "BLUE", bergen.x - 30, bergen.y), ship(2, "RED", bergen.x - 35, bergen.y), plane(3, -30, 200, 150, Json::array({point(bergen.x, bergen.y)})),
        plane(4, bergen.x, bergen.y, 0, Json::array({point(bergen.x, 400)}), 5.0, 200.0), plane(5, bergen.x - 60, bergen.y + 10, 0, Json::array({point(-100, 500)}))}), 100.0, 61.0, 3.0);
    sim.air_routes = chart_of_game; // As the server does.
    CHECK(sim.departures.size() == 1);
    sim.note_shot(*find(sim, 1), *find(sim, 2));
    Entity last;
    double left = -1.0;
    for (int i = 0; i < 6000; ++i) {
        sim.tick(1.0);
        if (const Entity* e = find(sim, 3)) last = *e;
        if (left < 0.0 && find(sim, 4)) left = sim.sim_time;
    }
    CHECK(!find(sim, 3));
    const auto* landed = use.airport_near(geo::place(last), 1.5);
    CHECK(landed && landed->code != "ENBR" && std::string(last.voyage_to) == landed->city.substr(0, 23));
    std::printf("lands at %s, %.0f kt, %.0f m above it\n", landed->city.c_str(), last.speed_kts, *last.vertical.altitude_m - landed->elevation_m);
    CHECK(last.speed_kts < 170.0 && *last.vertical.altitude_m < landed->elevation_m + 300.0);
    CHECK(left > 3600.0 && left < 3800.0);
}

// An order from a player counts, and the aircraft does not vanish for it.
void led_by_a_player() {
    Simulation sim; miles::map = {};
    load(sim, Json::array({ship(1, "BLUE", 0, 0), ship(2, "RED", 5, 0), plane(3, -30, 0, 90, Json::array({point(400, 0)}))}));
    RoutePacket way{};
    way.controlled_id = 3; way.count = 1; to_east(way.lon[0]) = 300; to_north(way.lat[0]) = 0;
    CHECK(sim.order_route(Side::Neutral, way));
    sim.note_shot(*find(sim, 1), *find(sim, 2));
    for (int i = 0; i < 120; ++i) sim.tick(1.0);
    CHECK(find(sim, 3) && find(sim, 3)->route.size() == 1);
    CommandPacket turn{};
    turn.controlled_id = 3; turn.new_course = 1; turn.target_heading_deg = 0; turn.target_speed_kts = 400;
    CHECK(sim.queue_command(Side::Neutral, turn));
    for (int i = 0; i < 120; ++i) sim.tick(1.0);
    CHECK(find(sim, 3) && find(sim, 3)->route.empty());
}

// It leaves the airway, and still is an airliner to a ship on weapons free. Towards the ship it is not.
void still_an_airliner() {
    Simulation sim; miles::map = {};
    load(sim, Json::array({ship(1, "BLUE", 0, 0), ship(2, "RED", 300, 300)}));
    SideContact c;
    c.motion_known = true;
    to_east(c.estimated_lon) = 0; to_north(c.estimated_lat) = 40; c.estimated_heading_deg = 90; c.estimated_speed_kts = 450;
    CHECK(sim.turned_away(Side::Blue, c));
    c.estimated_heading_deg = 170; CHECK(!sim.turned_away(Side::Blue, c));
    c.estimated_heading_deg = 90; c.estimated_speed_kts = 600; CHECK(!sim.turned_away(Side::Blue, c));
    c.estimated_speed_kts = 450; c.height_time_sec = sim.sim_time; c.height_m = 500; CHECK(!sim.turned_away(Side::Blue, c));
}

// Twenty real flights and a fight that moves about for two hours: all of them end somewhere, none near it.
void among_real_traffic() {
    namespace air = scenario_air_traffic;
    AirUse use;
    std::string problem;
    CHECK(use.load(root / AirUse::MAP_FILE, problem));
    const auto catalog = scenario_files::platforms(root);
    auto d = ScenarioDocument::blank(game_strategy::Catalog::load(root));
    d.section("map")["center_lat"] = 61.3; d.section("map")["center_lon"] = 3.5;
    CHECK(air::add(d, catalog, use, {-250.0, -200.0, 250.0, 200.0, 20, 3.0, 7}) == 20);
    Simulation sim; miles::map = {};
    if (!miles::load_json(sim, Json::parse(d.root().dump()), root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
    sim.air_routes = std::make_shared<const AirUse>(use);
    miles::map = sim.chart();
    const auto start = std::chrono::steady_clock::now();
    double longest = 0.0;
    std::map<uint32_t, Entity> last;
    std::map<uint32_t, double> near;
    int turned = 0, landed = 0, most = 0;
    for (int second = 0; second < 16 * 3600 && (!sim.entities.empty() || !sim.departures.empty()); ++second) {
        if (second >= 1800 && second < 9000 && second % 90 == 0) { const auto there = miles::at(-60 + (second - 1800) / 120.0, 20.0 * std::sin(second / 900.0)); sim.note_fight(there.lon, there.lat); }
        const auto before = std::chrono::steady_clock::now();
        sim.tick(1.0);
        longest = std::max(longest, std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count());
        std::set<uint32_t> here;
        for (const Entity& e : sim.entities) {
            here.insert(e.id);
            most = std::max(most, static_cast<int>(e.route.size()));
            for (const auto& f : sim.fights) {
                const double nm = geo::distance(e, f);
                near[e.id] = near.contains(e.id) ? std::min(near[e.id], nm) : nm;
            }
        }
        for (const auto& [id, e] : last) if (!here.contains(id)) {
            const auto* a = use.airport_near(geo::place(e), 1.5);
            if (a) { ++landed; CHECK(e.speed_kts < 170.0 && *e.vertical.altitude_m < a->elevation_m + 300.0); }
            else CHECK(std::abs(east(e.lon)) > 390.0 || std::abs(north(e.lat)) > 390.0);
        }
        last.clear();
        for (const Entity& e : sim.entities) last.emplace(e.id, e);
    }
    CHECK(sim.entities.empty() && sim.departures.empty());
    for (const auto& [id, nm] : near) turned += nm < 55.0;
    std::printf("real traffic: %d landed, %d of %zu came closer than 55 nm, at most %d points, longest tick %.0f ms, all %.1f s\n", landed, turned, near.size(), most, longest * 1000.0,
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    CHECK(most <= static_cast<int>(MAX_ROUTE_POINTS) && turned <= static_cast<int>(near.size()) / 3);
}

void settings() {
    const auto file = Json::parse(std::ifstream(root / "config/civilians.json"));
    CHECK(game_civilians::read(file).aircraft_keep_off_nm == 60.0);
    auto wrong = file; wrong["aircraft"]["keeps_off_nm"] = -1;
    bool refused = false;
    try { game_civilians::read(wrong); } catch (const std::exception&) { refused = true; }
    CHECK(refused);
}
}

int main() {
    settings();
    geometry();
    round_it();
    unseen();
    airports();
    led_by_a_player();
    still_an_airliner();
    among_real_traffic();
    std::puts("civilians: ok");
}
