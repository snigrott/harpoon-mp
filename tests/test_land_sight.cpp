// GR-022: land stops sound.
// GR-120: land hides what is behind it from radar, radar warning receivers, radio and eyes.
#include "miles.hpp"
#include "sim_core.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int SLAVA = 593, PERRY = 1769, ORION = 149;
constexpr double HORIZON_NM = 8.8;

std::shared_ptr<const Coastline> coast() {
    static const auto map = [] { auto m = std::make_shared<Coastline>(); std::string problem; CHECK(m->load(root / "maps/regional/ne_10m_land.geojson", problem)); return m; }();
    return map;
}
std::shared_ptr<const LandHeights> world() {
    static const auto map = [] { auto m = std::make_shared<LandHeights>(); std::string problem; CHECK(m->load(root / LandHeights::MAP_FILE, problem)); return m; }();
    return map;
}
// Sea everywhere, but for a ridge up to 600 m high from 40 to 45 nm east of the origin.
std::shared_ptr<LandHeights> ridge() {
    std::vector<char> bytes{'H', 'M', 'P', 'L', 'A', 'N', 'D', 'H'}, data;
    const auto number = [](std::vector<char>& out, uint32_t value, int size) { for (int i = 0; i < size; ++i) out.push_back(static_cast<char>(value >> (8 * i))); };
    number(bytes, 1, 2); number(bytes, 2, 2);
    for (const uint32_t edge : {400u, 600u}) number(bytes, edge, 2);
    const auto put = [&](int band, int cells) { for (; cells > 0; cells -= 255) { data.push_back(static_cast<char>(band)); data.push_back(static_cast<char>(std::min(cells, 255))); } };
    std::vector<uint32_t> offsets{0};
    for (int piece = 0; piece < SeaDepths::HEIGHT * 12; ++piece) {
        if (piece % 12 == 6) { put(0, 40); put(2, 5); put(0, 1755); } else put(0, 1800);
        offsets.push_back(static_cast<uint32_t>(data.size()));
    }
    for (const uint32_t offset : offsets) number(bytes, offset, 4);
    bytes.insert(bytes.end(), data.begin(), data.end());
    auto map = std::make_shared<LandHeights>();
    std::string problem;
    CHECK(map->read(bytes, problem) && map->at(0.0, 0.7).to_m == 600.0);
    return map;
}

void line() {
    miles::map = {};
    const LandSight sight(ridge(), nullptr);
    const auto at = [](double x) { return miles::at(x, 0.5); };
    CHECK(sight.ground_m(at(20)) == 0.0 && sight.ground_m(at(42)) == 500.0);
    // Two ships: hidden with the ridge between them, not on the same side of it.
    CHECK(sight.blocked(at(35), 25, at(50), 25, HORIZON_NM) && sight.blocked(at(50), 25, at(35), 25, HORIZON_NM));
    CHECK(!sight.blocked(at(10), 25, at(39), 25, HORIZON_NM) && !sight.blocked(at(46), 25, at(80), 25, HORIZON_NM));
    // An aircraft sees over it from high enough, and the ship close under it stays hidden longest.
    CHECK(sight.blocked(at(20), 1000, at(47), 25, HORIZON_NM) && !sight.blocked(at(20), 1000, at(100), 1000, HORIZON_NM));
    CHECK(!sight.blocked(at(20), 9000, at(60), 25, HORIZON_NM) && sight.blocked(at(20), 9000, at(45.6), 5, HORIZON_NM));
    CHECK(sight.blocked(at(20), 300, at(70), 300, HORIZON_NM) && !sight.blocked(at(20), 600, at(70), 600, 0.0)); // Over a flat Earth.
    CHECK(sight.blocked(at(20), 520, at(70), 520, HORIZON_NM) && !sight.blocked(at(20), 520, at(70), 520, 0.0)); // The Earth itself takes some of the height.
    CHECK(!sight.blocked(at(42), 0, at(42.1), 0, HORIZON_NM) && !sight.blocked(at(30), 25, at(30), 25, HORIZON_NM)); // Side by side, and in one place.
    const LandSight nothing(nullptr, nullptr);
    CHECK(!nothing.blocked(at(35), 25, at(50), 25, HORIZON_NM));
}

// Every cell of a degree with fjords, one with islands and one across 180 degrees agrees with is_land.
void coastline_cells() {
    for (const auto& [south, west] : {std::pair{60, 5}, {57, -7}, {-17, 179}, {-17, -180}, {66, 12}}) {
        std::vector<uint8_t> cells;
        coast()->draw(south, west, 60, cells);
        int land = 0;
        for (int y = 0; y < 60; ++y) for (int x = 0; x < 60; ++x) {
            const bool drawn = cells[static_cast<size_t>(y * 60 + x)] != 0;
            CHECK(drawn == coast()->is_land(south + (y + 0.5) / 60, west + (x + 0.5) / 60));
            land += drawn;
        }
        CHECK(land > 0 && land < 3600);
    }
}

// Places in Norway that a chart shows.
void norway() {
    const LandSight sight(world(), coast());
    const geo::Place sognefjord{6.0, 61.13}, bergen_roads{4.6, 60.4}, open_sea{3.0, 61.1}, farther_out{2.5, 61.5}, geiranger{7.15, 62.12}, off_stad{4.6, 62.3};
    CHECK(sight.ground_m(open_sea) == 0.0 && sight.ground_m({7.0, 61.5}) > 800.0);
    CHECK(!sight.blocked(open_sea, 25, farther_out, 25, HORIZON_NM));
    CHECK(sight.blocked(open_sea, 25, geiranger, 25, HORIZON_NM) && sight.blocked(off_stad, 25, geiranger, 25, HORIZON_NM));
    CHECK(sight.blocked(off_stad, 3000, geiranger, 25, HORIZON_NM)); // Even from the air.
    CHECK(!sight.blocked({7.0, 62.13}, 9000, {7.16, 62.12}, 4000, HORIZON_NM));
    CHECK(sight.blocked(bergen_roads, 25, sognefjord, 25, HORIZON_NM));
}

// Andoya airfield lies at the sea with hills around it; its radars stand on them.
void bases() {
    const LandSight sight(world(), coast());
    const geo::Place andoya{16.1442, 69.2925};
    CHECK(sight.highest_near_m(andoya) > sight.ground_m(andoya) + 50.0 && sight.highest_near_m({3.0, 61.1}) == 0.0);
    int seen = 0;
    for (int course = 270; course <= 360; course += 10) seen += !sight.blocked(andoya, sight.highest_near_m(andoya) + 15.0, geo::ahead(andoya, course, 10.0), 25.0, HORIZON_NM);
    CHECK(seen >= 8);
}

Json unit(int id, int record, const char* side, double x, double altitude = -1.0) {
    Json j{{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", 0.5}}},
        {"navigation", {{"heading_deg", 0}, {"speed_kts", altitude < 0.0 ? 10 : 200}}}};
    if (altitude >= 0.0) j["altitude_m"] = altitude;
    return j;
}
void load(Simulation& sim, Json units, bool land = true, bool deaf = true) {
    miles::map = {};
    const Json rules{{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"weapons_subsurface", "hold"}, {"radar", "active"}};
    const Json file{{"schema_version", "1.1"}, {"time", {{"start_time_utc", "2026-06-09T12:00:00Z"}}},
        {"environment", {{"sea_state", 1}, {"game_surface_horizon_scale_nm", HORIZON_NM}}}, {"units", std::move(units)}, {"sides", Json::array({
        {{"id", "BLUE"}, {"relations", {{"RED", "hostile"}}}, {"rules_of_engagement", rules}}, {{"id", "RED"}, {"relations", {{"BLUE", "hostile"}}}, {"rules_of_engagement", rules}}})}};
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
    if (deaf) for (auto& e : sim.entities) e.sonars.clear(); // Sound is not what this is about.
    if (land) sim.use_land_heights(ridge());
}
const Entity& at(const Simulation& sim, uint32_t id) { for (const auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }
bool found(Simulation& sim, int seconds) {
    for (int i = 0; i < seconds; ++i) sim.tick(1.0);
    return !sim.blue_contacts.empty();
}

void ships() {
    // 12 nm apart: well inside the horizon. The ridge is all that differs.
    for (const bool land : {false, true}) {
        Simulation sim;
        load(sim, Json::array({unit(1, PERRY, "BLUE", 37), unit(2, SLAVA, "RED", 49)}), land);
        const auto path = sim.evaluate_detection_environment(at(sim, 1), at(sim, 2));
        CHECK(path.land_between == land && (path.radar_terrain == 0.0) == land && (path.esm_terrain == 0.0) == land && path.visual_path == !land);
        CHECK((path.horizon_nm == 0.0) == land); // Neither radio nor steering.
        CHECK(found(sim, 600) == !land);
    }
    // On the same side of the ridge it changes nothing.
    Simulation sim;
    load(sim, Json::array({unit(1, PERRY, "BLUE", 27), unit(2, SLAVA, "RED", 39)}));
    CHECK(!sim.evaluate_detection_environment(at(sim, 1), at(sim, 2)).land_between && found(sim, 600));
}
void aircraft() {
    // Low behind the ridge, and high over it.
    for (const double altitude : {60.0, 5000.0}) {
        Simulation sim;
        load(sim, Json::array({unit(1, PERRY, "BLUE", 30), unit(2, ORION, "RED", 48, altitude)}));
        CHECK(sim.evaluate_detection_environment(at(sim, 1), at(sim, 2)).land_between == (altitude < 100.0));
    }
}

// GR-022: sound goes round nothing wider than half a mile, however high it is or deep the boat.
void sound() {
    miles::map = {};
    const LandSight sight(ridge(), nullptr);
    const auto at = [](double x, double y = 0.5) { return miles::at(x, y); };
    CHECK(sight.stops_sound(at(35), at(50)) && sight.stops_sound(at(50), at(35)) && sight.stops_sound(at(0), at(200)));
    CHECK(!sight.stops_sound(at(10), at(39)) && !sight.stops_sound(at(46), at(80)) && !sight.stops_sound(at(30), at(30)));
    CHECK(!LandSight(nullptr, nullptr).stops_sound(at(35), at(50)));
    const LandSight norway(world(), coast());
    CHECK(norway.stops_sound({3.0, 61.1}, {7.15, 62.12}) && !norway.stops_sound({3.0, 61.1}, {2.5, 61.5}));
    CHECK(!norway.stops_sound({6.0, 61.13}, {6.2, 61.12})); // Along the Sognefjord.
    for (const bool land : {false, true}) {
        Simulation sim;
        load(sim, Json::array({unit(1, PERRY, "BLUE", 39), unit(2, SLAVA, "RED", 46)}), land, false);
        auto& hunter = const_cast<Entity&>(::at(sim, 1)); auto& cruiser = const_cast<Entity&>(::at(sim, 2));
        cruiser.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Noisy;
        CHECK(!hunter.sonars.empty());
        const auto water = sim.evaluate_detection_environment(hunter, cruiser);
        CHECK(water.sonar.land_between == land);
        double heard = 0.0, echo = 0.0;
        for (auto sonar : hunter.sonars) {
            sonar.mounting = game_sonar::Mounting::AllRound;
            if (sonar.passive_capable) { const auto look = sonar_sensor::passive_look(hunter, cruiser, sonar, 7.0, 0.0, water, {}); heard = std::max({heard, look.direct, look.zone}); }
            if (sonar.active_capable) echo = std::max(echo, sonar_sensor::active_chance(hunter, cruiser, sonar, 7.0, water));
        }
        CHECK((heard > 0.0) == !land && (echo > 0.0) == !land);
    }
}

void speed() {
    const LandSight sight(world(), coast());
    const auto run = [&](int count) {
        const auto begin = std::chrono::steady_clock::now();
        int hidden = 0;
        for (int i = 0; i < count; ++i) hidden += sight.blocked({2.0 + (i % 37) * 0.1, 60.0 + (i % 53) * 0.05}, 25, {4.0 + (i % 41) * 0.05, 60.5 + (i % 29) * 0.05}, 3000, HORIZON_NM);
        CHECK(hidden > 0);
        return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count() / count;
    };
    const double first = run(2000), later = run(20000);
    std::printf("a look: %.1f us, the first ones %.1f us\n", later, first);
    CHECK(later < 500.0);
    const auto begin = std::chrono::steady_clock::now();
    int stopped = 0;
    for (int i = 0; i < 20000; ++i) stopped += sight.stops_sound({2.0 + (i % 37) * 0.1, 60.0 + (i % 53) * 0.05}, {4.0 + (i % 41) * 0.05, 60.5 + (i % 29) * 0.05});
    const double sound_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count() / 20000;
    std::printf("sound: %.1f us, %d stopped\n", sound_us, stopped);
    CHECK(stopped > 0 && sound_us < 500.0);
}
}

int main() {
    line();
    coastline_cells();
    norway();
    bases();
    ships();
    aircraft();
    sound();
    speed();
    std::puts("land sight: ok");
}
