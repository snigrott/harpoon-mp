// GR-099: air routes, airliners in a scenario, and who is taken for one.
#include "miles.hpp"
#include "scenario_air_traffic.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
bool verbose = false;

const AirUse::Airport& field(const AirUse& use, const char* code) {
    for (const auto& a : use.airports) if (a.code == code) return a;
    CHECK(false); return use.airports.front();
}

void routes(const AirUse& use) {
    CHECK(use.airports.size() > 4000 && use.routes.size() > 15000);
    const auto &keflavik = field(use, "BIKF"), &oslo = field(use, "ENGM"), &kennedy = field(use, "KJFK"), &heathrow = field(use, "EGLL");
    CHECK(keflavik.traffic > 20 && keflavik.runways.size() == 2 && !keflavik.military && oslo.elevation_m > 150.0);
    // London to New York is 2,990 nm and sets out to the northwest, not along the parallel.
    CHECK(std::abs(AirUse::miles(heathrow.at, kennedy.at) - 2991.0) < 15.0 && std::abs(AirUse::bearing(heathrow.at, kennedy.at) - 288.0) < 2.0);
    const auto way = AirUse::great_circle(heathrow.at, kennedy.at);
    CHECK(way.size() > 20 && way[way.size() / 2].lat > 51.5);
    // Over the date line a line goes on instead of jumping.
    const auto pacific = AirUse::great_circle({140.4, 35.8}, {-122.4, 37.6});
    for (size_t i = 1; i < pacific.size(); ++i) CHECK(std::abs(pacific[i].lon - pacific[i - 1].lon) < 5.0);

    // Airways: London to Istanbul goes along them, at little more than the straight distance.
    const auto &istanbul = field(use, "LTBA");
    CHECK(use.airways.fixes.size() > 25000 && use.airways.segments.size() > 45000);
    const auto flown = [&](const AirUse::Airport& a, const AirUse::Airport& b) {
        const auto path = use.airways.way(a.at, b.at, Airways::High);
        double nm = 0.0, on = 0.0;
        for (size_t i = 1; i < path.size(); ++i) {
            const double leg = AirUse::miles(path[i - 1], path[i]);
            const AirUse::Point half{(path[i - 1].lon + path[i].lon) / 2.0, (path[i - 1].lat + path[i].lat) / 2.0};
            nm += leg;
            if (leg > 0.1 && use.airways.near(half, 2.0, Airways::High, AirUse::bearing(half, path[i]), 6.0)) on += leg;
        }
        const double straight = AirUse::miles(a.at, b.at);
        CHECK(AirUse::miles(path.front(), a.at) < 0.1 && AirUse::miles(path.back(), b.at) < 0.1);
        std::printf("%s to %s: %.0f nm, straight %.0f, on airways %.0f%%\n", a.city.c_str(), b.city.c_str(), nm, straight, 100.0 * on / nm);
        CHECK(nm >= straight - 1.0 && nm < straight * 1.10 + 1.0);
        return on / nm;
    };
    CHECK(flown(heathrow, istanbul) > 0.8 && flown(field(use, "OMDB"), field(use, "VTBS")) > 0.8);
    flown(heathrow, kennedy); // Over the ocean mostly straight.

    // On one of them, high, at the speed of an airliner.
    const auto& s = *std::find_if(use.airways.segments.begin(), use.airways.segments.end(), [&](const auto& x) {
        const auto &a = use.airways.fixes[x.a].at, &b = use.airways.fixes[x.b].at;
        return use.airways.names[x.name] == "UM609" && (x.level & Airways::High) && a.lat > 60.0 && AirUse::miles(a, b) > 40.0; });
    const auto &one = use.airways.fixes[s.a].at, &two = use.airways.fixes[s.b].at;
    const AirUse::Point middle{(one.lon + two.lon) / 2.0, (one.lat + two.lat) / 2.0};
    const double course = AirUse::bearing(middle, two);
    const auto route = [&](double turn, double kts, std::optional<double> m) { return use.flown_by(middle, course + turn, kts, m).airway; };
    CHECK(route(0, 450, 10700.0) && route(180, 450, 10700.0) && route(0, 450, {}));
    CHECK(!route(0, 600, 10700.0) && !route(0, 250, 10700.0) && !route(0, 450, 300.0));
    CHECK(!use.flown_by({-20.0, 71.0}, 45.0, 450.0, 10700.0)); // Nobody flies there.
    // Coming down to Bergen, or crossing below everybody.
    const AirUse::Point off_bergen{5.218, 60.293 + 20.0 / 60.0};
    CHECK(use.flown_by(off_bergen, 180.0, 250.0, 2000.0).airport && !use.flown_by(off_bergen, 90.0, 250.0, 2000.0) && !use.flown_by(off_bergen, 180.0, 250.0, 100.0) && !use.flown_by(off_bergen, 180.0, 250.0, {}));
}

void heights() {
    namespace air = scenario_air_traffic;
    const auto& jet = air::kind_of(AirUse::Size::Narrow);
    CHECK(air::cruise_ft(jet, 2000, 90) == 39000 && air::cruise_ft(jet, 2000, 270) == 38000 && air::cruise_ft(jet, 200, 90) == 21000);
    CHECK(air::cruise_ft(air::kind_of(AirUse::Size::Propeller), 600, 90) == 23000);
    AirUse::Airport a; a.runways = {{170.0, 2500.0}};
    CHECK(air::runway_course(a, 10.0, {}) == 350.0 && air::runway_course(a, 10.0, 180.0) == 170.0);
}

void traffic(const std::shared_ptr<const AirUse>& use, double lat, double lon, uint32_t seed) {
    namespace air = scenario_air_traffic;
    const auto catalog = scenario_files::platforms(root);
    const auto strategies = game_strategy::Catalog::load(root);
    const auto blank = [&] { auto d = ScenarioDocument::blank(strategies); d.section("map")["center_lat"] = lat; d.section("map")["center_lon"] = lon; return d; };
    const air::Order order{-250.0, -200.0, 250.0, 200.0, 20, 3.0, seed};
    auto d = blank(), again = blank();
    CHECK(air::add(d, catalog, *use, order) == 20 && air::add(again, catalog, *use, order) == 20 && d.root() == again.root());
    int later = 0;
    for (const auto& u : d.units()) {
        CHECK(u["route"].size() <= MAX_ROUTE_POINTS && !u["voyage"]["from"].get<std::string>().empty() && !u["voyage"]["to"].get<std::string>().empty());
        later += u["flight_plan"]["departs_min"].get<double>() > 0.0;
    }
    std::printf("%.1f %.1f: %d of 20 take off later\n", lat, lon, later);
    CHECK(later >= 5); // The others are in the air at the start, or enter within seconds.

    Simulation sim; miles::map = {};
    if (!miles::load_json(sim, Json::parse(d.root().dump()), root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); CHECK(false); }
    CHECK(sim.entities.size() == static_cast<size_t>(20 - later) && sim.departures.size() == static_cast<size_t>(later));
    miles::map = sim.chart();
    std::set<uint32_t> over; // Were in the area.
    std::map<uint32_t, Entity> last;
    int seen = 0, taken = 0, landings = 0, away = 0;
    for (int second = 0; second < 16 * 3600 && (!sim.entities.empty() || !sim.departures.empty()); ++second) {
        sim.tick(1.0);
        std::set<uint32_t> here;
        for (const Entity& e : sim.entities) {
            CHECK(e.alive);
            here.insert(e.id);
            const bool inside = std::abs(east(e.lon)) <= 250.0 && std::abs(north(e.lat)) <= 200.0;
            if (inside && second < 3 * 3600) over.insert(e.id);
            if (second % 60 == 0 && inside) {
                ++seen;
                taken += static_cast<bool>(use->flown_by(geo::place(e), e.heading_deg, e.speed_kts, e.vertical.altitude_m));
            }
            if (verbose && e.id == 1 && second % 120 == 0)
                std::printf("%5d s %-12s %s-%s (%7.1f, %7.1f) %3.0f deg %3.0f kt %6.0f ft, %zu points\n", second, e.name, e.voyage_from, e.voyage_to, east(e.lon), north(e.lat), e.heading_deg, e.speed_kts, *e.vertical.altitude_m / 0.3048, e.route.size());
        }
        for (const auto& [id, e] : last) {
            if (here.contains(id)) continue;
            const auto* a = use->airport_near(geo::place(e), 1.5);
            if (!a) { ++away; CHECK(std::abs(east(e.lon)) > 500.0 || std::abs(north(e.lat)) > 450.0); continue; }
            ++landings; // Slow, low, and in line with a runway.
            const auto lined_up = [&](const AirUse::Runway& r) { return std::abs(std::remainder(e.heading_deg - r.heading_deg, 180.0)) < 8.0; };
            if (verbose) std::printf("landed at %s: %.0f kt, %.0f m, %.0f deg\n", a->code.c_str(), e.speed_kts, *e.vertical.altitude_m - a->elevation_m, e.heading_deg);
            CHECK(e.speed_kts < 170.0 && *e.vertical.altitude_m < a->elevation_m + 300.0);
            CHECK(a->runways.empty() || std::any_of(a->runways.begin(), a->runways.end(), lined_up));
        }
        last.clear();
        for (const Entity& e : sim.entities) last.emplace(e.id, e);
    }
    std::printf("%.0f %.0f: %d later, %zu came over, %d landed, %d flew on, %d of %d looks taken for airliners\n", lat, lon, later, over.size(), landings, away, taken, seen);
    CHECK(sim.entities.empty() && sim.departures.empty() && landings + away == 20 && landings > 0);
    CHECK(over.size() >= 18 && taken > seen * 7 / 10);
}

// Weapons free: the computer's ship lets the airliner pass, and still fires at the same aircraft where no airline flies.
void spared(const std::shared_ptr<const AirUse>& use) {
    const auto line = AirUse::great_circle(field(*use, "BIKF").at, field(*use, "ENGM").at);
    bool alarm = false;
    const auto fired = [&](double course_off, bool computer, double altitude_m = 10700.0, double from_nm = 60.0) {
        const auto middle = line[line.size() / 2], next = line[line.size() / 2 + 1];
        const double course = std::fmod(AirUse::bearing(middle, next) + course_off, 360.0), way = course * game_esm::rad;
        const Json rules{{"weapons_air", "free"}};
        Json blue{{"unit_id", 1}, {"ship_id", 1769}, {"name", "Ship"}, {"side", "BLUE"}, {"position", {{"x_nm", 0}, {"y_nm", 0}}}, {"navigation", {{"heading_deg", 0}, {"speed_kts", 10}}},
            {"emcon", Json::object({{"radar", "active"}})}, {"computer", computer}};
        Json plane{{"unit_id", 2}, {"ship_id", 999000281}, {"name", "Flight 1"}, {"side", "NEUTRAL"}, {"position", {{"x_nm", -std::sin(way) * from_nm}, {"y_nm", -std::cos(way) * from_nm}}},
            {"navigation", {{"heading_deg", course}, {"speed_kts", 450}}}, {"operating_domain", "AIR"}, {"altitude_m", altitude_m}};
        const Json side{{"id", "BLUE"}, {"rules_of_engagement", rules}, {"relations", {{"RED", "hostile"}, {"NEUTRAL", "neutral"}}}};
        Simulation sim; miles::map = {};
        const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", middle.lat}, {"center_lon", middle.lon}}}, {"environment", Json::object({{"visibility_percent", 100}})},
            {"sides", Json::array({side})}, {"units", Json::array({blue, plane})}};
        if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); CHECK(false); }
        sim.air_routes = use;
        for (int second = 0; second < 900; ++second) {
            sim.tick(1.0);
            for (const auto& [id, c] : sim.blue_contacts) alarm = alarm || game_auto_classification::is_vampire(c.contact_type);
            for (const Entity& e : sim.entities) if (e.is_missile) return true;
        }
        return false;
    };
    // On the route it is no missile attack either, whoever commands the ship.
    CHECK(!fired(0.0, true) && !alarm);
    CHECK(fired(0.0, false) && !alarm);
    CHECK(fired(55.0, true) && alarm);
    // Low, on the same line: seen only when it comes over the horizon, and that is alarming.
    alarm = false;
    CHECK(fired(0.0, true, 30.0) && alarm);
}
}

int main(int argc, char** argv) {
    verbose = argc > 1 && !std::strcmp(argv[1], "-v");
    auto use = std::make_shared<AirUse>();
    std::string problem;
    if (!use->load(root / AirUse::MAP_FILE, problem)) { std::fprintf(stderr, "%s\n", problem.c_str()); return 1; }
    routes(*use);
    heights();
    traffic(use, 61.3, 3.5, 7);
    traffic(use, 25.5, 56.5, 7);
    traffic(use, 33.0, -76.5, 7);
    spared(use);
    std::puts("air traffic: all checks passed");
}
