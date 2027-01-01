// The four training scenarios: one place, the same merchants, and what each briefing promises.
#include "miles.hpp"
#include "computer_players.hpp"
#include "sea_use.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr uint32_t MILIUS = 1, KUNMING = 2, ANNAPOLIS = 3, KILO = 4, MERCHANTS[] = {11, 12, 13};
constexpr geo::Place HARBOUR{120.288, 22.567};

std::shared_ptr<const Coastline> coast() {
    static const auto map = [] { auto c = std::make_shared<Coastline>(); std::string problem; CHECK(c->load(root / "maps/regional/ne_10m_land.geojson", problem)); return c; }();
    return map;
}
std::shared_ptr<const SeaDepths> depths() {
    static const auto map = [] { auto d = std::make_shared<SeaDepths>(); std::string problem; CHECK(d->load(root / SeaDepths::MAP_FILE, problem)); return d; }();
    return map;
}
std::shared_ptr<const LandHeights> heights() {
    static const auto map = [] { auto h = std::make_shared<LandHeights>(); std::string problem; CHECK(h->load(root / LandHeights::MAP_FILE, problem)); return h; }();
    return map;
}
struct Game {
    Simulation sim;
    ComputerPlayers computer{true};
    std::array<int, 3> players;
    Game(const char* file, Side player) {
        players = {}; players[static_cast<size_t>(player)] = 1;
        sim.use_seed(1); miles::map = {};
        if (!miles::load(sim, (root / "scenarios" / file).string().c_str(), root)) { std::fprintf(stderr, "%s: %s\n", file, sim.load_error.c_str()); std::exit(1); }
        sim.coastline = coast(); sim.use_sea_depths(depths()); sim.use_land_heights(heights()); // Land hides ships (GR-120).
    }
    void step(double seconds = 1.0) { computer.update(sim, players); sim.tick(seconds); }
    void until(double minute) { while (sim.sim_time < minute * 60.0) step(); }
    const Entity& at(uint32_t id) const { for (const auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }
    int count(const char* text) const { int n = 0; for (const auto& l : sim.event_log) n += l.find(text) != std::string::npos; return n; }
    bool in_port(uint32_t id) const { return at(id).alive && geo::distance(at(id), HARBOUR) < 0.7; }
};

// They come up a lane of the map, start in the same places and have the same way to go.
void the_same_places() {
    SeaUse sea;
    std::string problem;
    CHECK(sea.load(root / SeaUse::MAP_FILE, problem));
    const Game first("tutorial_1_ships.json", Side::Blue);
    for (const uint32_t id : MERCHANTS) CHECK(sea.nearest(geo::place(first.at(id))).nm < 1.0 && first.at(id).side == Side::Neutral);
    CHECK(first.at(MILIUS).lon > first.at(11).lon && first.at(KUNMING).lon < first.at(11).lon); // On opposite sides of it.
    for (const char* file : {"tutorial_2_submarines.json", "tutorial_3_helicopters.json", "tutorial_4_mines.json"}) {
        const Game other(file, Side::Blue);
        for (const uint32_t id : MERCHANTS) {
            const auto &a = first.at(id), &b = other.at(id);
            CHECK(a.lon == b.lon && a.lat == b.lat && a.route.size() == b.route.size() && a.route.back().lon == b.route.back().lon && std::strcmp(a.name, b.name) == 0);
        }
        if (std::strstr(file, "mines")) continue;
        for (const uint32_t id : {MILIUS, KUNMING}) CHECK(first.at(id).lon == other.at(id).lon && first.at(id).lat == other.at(id).lat);
    }
}

void two_ships() {
    Game game("tutorial_1_ships.json", Side::Blue);
    game.until(5);
    const auto named = [&](uint32_t id, ContactAffiliation as) { const auto c = game.sim.blue_contacts.find(id); return c != game.sim.blue_contacts.end() && c->second.platform_identified && c->second.affiliation == as; };
    CHECK(named(KUNMING, ContactAffiliation::Hostile));
    for (const uint32_t id : MERCHANTS) CHECK(named(id, ContactAffiliation::Neutral));
    // Left alone the merchants pass between the warships and come into port.
    std::set<uint32_t> between;
    while (game.sim.sim_time < 230 * 60.0) {
        game.step(2.0);
        for (const uint32_t id : MERCHANTS)
            if (std::abs(north(game.at(id).lat)) < 0.1 && east(game.at(KUNMING).lon) < east(game.at(id).lon) && east(game.at(id).lon) < east(game.at(MILIUS).lon)) between.insert(id);
    }
    CHECK(between.size() == 3);
    for (const uint32_t id : MERCHANTS) { std::printf("%s: %.2f nm from the harbour, %d of %d points\n", game.at(id).name, geo::distance(game.at(id), HARBOUR), game.at(id).dp, game.at(id).max_dp); CHECK(game.in_port(id)); }
}

void submarines() {
    // Played as RED: slowly south to the way of the merchants, and two torpedoes at the first that comes near.
    Game red("tutorial_2_submarines.json", Side::Red);
    RoutePacket way;
    way.controlled_id = KILO; way.count = 1;
    const auto wait = miles::at(9.0, 8.6);
    way.lon[0] = static_cast<float>(wait.lon); way.lat[0] = static_cast<float>(wait.lat);
    way.orders[0].set_speed = 1; way.orders[0].speed_kts = 3.0f;
    red.until(1);
    CHECK(red.sim.order_route(Side::Red, way));
    int shots = 0;
    uint32_t prey = 0;
    double next = 0.0;
    while (red.sim.sim_time < 90 * 60.0) {
        red.step();
        if (shots == 2 || red.sim.sim_time < next) continue;
        const auto picture = red.sim.build_snapshot(Side::Red);
        const auto boat = std::find_if(picture.tracks.begin(), picture.tracks.end(), [](const auto& t) { return t.id == KILO; });
        if (boat == picture.tracks.end()) break;
        for (const uint32_t id : MERCHANTS) {
            const auto c = red.sim.red_contacts.find(id);
            if ((prey && id != prey) || c == red.sim.red_contacts.end() || !is_positional(c->second.kind) || geo::distance(red.at(KILO), geo::estimated(c->second)) > 3.0) continue;
            for (int w = 0; w < boat->weapon_count; ++w) if (std::strstr(boat->weapons[w].name, "53-65")) {
                CommandPacket fire{};
                fire.controlled_id = KILO; fire.fire_missile = 1; fire.weapon_slot = boat->weapons[w].weapon_id; fire.target_contact_handle = c->second.public_handle;
                fire.target_heading_deg = boat->ordered_heading_deg; fire.target_speed_kts = boat->ordered_speed_kts;
                if (red.sim.give_order(Side::Red, fire)) { ++shots; prey = id; next = red.sim.sim_time + 20.0; std::printf("torpedo %d at %s after %.0f min\n", shots, red.at(id).name, red.sim.sim_time / 60.0); }
                break;
            }
            break;
        }
    }
    CHECK(shots == 2 && (!red.at(prey).alive || red.at(prey).dp < red.at(prey).max_dp));
    // As the briefing says: heard within five minutes, then a torpedo every three until she is hit.
    Game fought("tutorial_2_submarines.json", Side::Blue);
    fought.until(5);
    const auto boat = fought.sim.blue_contacts.find(KILO);
    CHECK(boat != fought.sim.blue_contacts.end());
    const auto hit = [&] { return !fought.at(KILO).alive || fought.at(KILO).dp < fought.at(KILO).max_dp; };
    for (int shot = 1; shot <= 4 && !hit(); ++shot) {
        const auto picture = fought.sim.build_snapshot(Side::Blue);
        bool fired = false;
        for (size_t i = 0; i < picture.track_count; ++i) if (picture.tracks[i].id == ANNAPOLIS)
            for (int w = 0; w < picture.tracks[i].weapon_count && !fired; ++w) if (std::strstr(picture.tracks[i].weapons[w].name, "Mk 48") || std::strstr(picture.tracks[i].weapons[w].name, "Mk48")) {
                CommandPacket c{};
                c.controlled_id = ANNAPOLIS; c.fire_missile = 1; c.weapon_slot = picture.tracks[i].weapons[w].weapon_id; c.target_contact_handle = boat->second.public_handle;
                c.target_heading_deg = picture.tracks[i].ordered_heading_deg; c.target_speed_kts = picture.tracks[i].ordered_speed_kts;
                fired = fought.sim.give_order(Side::Blue, c);
            }
        CHECK(fired);
        fought.until(5 + shot * 3 + (shot == 4 ? 15 : 0));
    }
    std::printf("Yuan Zheng 68 hit after %.0f min\n", fought.sim.sim_time / 60.0);
    CHECK(hit());
}

void mines() {
    // Without mines all three come in, and BLUE has won.
    Game quiet("tutorial_4_mines.json", Side::Red);
    quiet.until(1);
    CommandPacket stay{};
    stay.controlled_id = KILO; stay.target_heading_deg = 75.0f;
    CHECK(quiet.sim.give_order(Side::Red, stay));
    quiet.until(230);
    CHECK(quiet.sim.outcome && quiet.sim.outcome->winner == Side::Blue);
    Game game("tutorial_4_mines.json", Side::Red);
    game.until(1);
    CommandPacket c{};
    c.controlled_id = KILO; c.lay_mines = 1; c.mine_type = 999000304; c.mine_spacing_yd = 75;
    c.mine_from_lon = 120.2700f; c.mine_from_lat = 22.5688f; c.mine_to_lon = 120.2760f; c.mine_to_lat = 22.5560f;
    CHECK(game.sim.give_order(Side::Red, c));
    double laid = 0.0;
    while (game.sim.sim_time < 240 * 60.0) { game.step(); if (laid == 0.0 && game.at(KILO).mines[0].count == 0) laid = game.sim.sim_time; }
    std::printf("mines laid after %.0f min; %d went off, %d passed over\n", laid / 60.0, game.count("MINE HIT"), game.count("MINE MISS"));
    if (std::getenv("TRAINING_LOG")) for (const auto& l : game.sim.event_log) if (l.find("MINE") != std::string::npos || l.find("IMPACT") != std::string::npos || l.find("HELM") != std::string::npos || l.find("LAUNCH") != std::string::npos || l.find("GAME") != std::string::npos) std::puts(l.c_str());
    CHECK(laid > 0.0 && laid < 140 * 60.0 && game.at(KILO).alive);
    CHECK(game.count("MINE HIT") >= 1 && !(game.sim.outcome && game.sim.outcome->winner == Side::Blue)); // Not all of them come in.
}

// GR-127, as its briefing says: mark the place, sweep a lane from the air and with the ship, and let the merchants follow it.
bool sweep_and_enter(int wait_sec) {
    constexpr uint32_t CHIEF = 20, DRAGON = 21, PIONEER = 22;
    Game game("tutorial_5_minesweeping.json", Side::Blue);
    game.until(wait_sec / 60.0); // The dice go by the time: every start is another game.
    const auto order = [&](uint32_t id, geo::Place from, geo::Place to, auto&& more) {
        CommandPacket c{};
        c.controlled_id = id; c.mine_from_lon = static_cast<float>(from.lon); c.mine_from_lat = static_cast<float>(from.lat); c.mine_to_lon = static_cast<float>(to.lon); c.mine_to_lat = static_cast<float>(to.lat);
        more(c);
        CHECK(game.sim.give_order(Side::Blue, c));
    };
    const geo::Place out{120.0 + 14.6 / 60, 22.0 + 33.2 / 60}, in{120.0 + 17.0 / 60, 22.0 + 34.0 / 60};
    order(CHIEF, {120.25, 22.6}, {120.28, 22.0 + 31.3 / 60}, [](CommandPacket& c) { c.mark_mines = 1; c.mine_spacing_yd = 4051; });
    order(DRAGON, out, in, [](CommandPacket& c) { c.sweep_mines = 1; c.sweep_gear = game_mines::WIRE; c.sweep_passes = 6; });
    const auto idle = [&](uint32_t id) { const Entity* e = nullptr; for (const auto& one : game.sim.entities) if (one.id == id) e = &one; return !e || !e->alive || e->sweeping.phase == game_mines::SweepPhase::None; }; // She may have landed.
    bool lost = false;
    for (const uint32_t ship : {CHIEF, PIONEER}) { // The second only if the first is lost.
        order(ship, out, in, [](CommandPacket& c) { c.sweep_mines = 1; c.sweep_gear = game_mines::INFLUENCE_SWEEPS; c.sweep_passes = 4; });
        const double began = game.sim.sim_time;
        while (!(idle(ship) && idle(DRAGON)) && game.sim.sim_time < began + 260 * 60.0) game.step();
        if (!(lost = !game.at(ship).alive)) break;
    }
    CHECK(!game.count("AIRCRAFT LOST") && game.sim.mine_lanes.size() == 1);
    if (lost) return false;
    CHECK(game.sim.mine_lanes[0].open);
    const double swept = game.sim.sim_time;
    float kts = 13.0f;
    for (const uint32_t id : MERCHANTS) {
        RoutePacket route{};
        route.controlled_id = id; route.count = 1; route.lon[0] = static_cast<float>(120.0 + 17.2 / 60); route.lat[0] = static_cast<float>(22.0 + 34.0 / 60 + (id == 12 ? 0.006 : id == 13 ? -0.006 : 0.0));
        route.orders[0].set_speed = 1; route.orders[0].speed_kts = 0.0f;
        CHECK(game.sim.give_route(Side::Blue, route));
        CommandPacket speed{}; speed.controlled_id = id; speed.target_speed_kts = kts--; speed.target_heading_deg = 70.0f;
        CHECK(game.sim.give_order(Side::Blue, speed));
    }
    bool strayed = false;
    while (!game.sim.outcome && game.sim.sim_time < swept + 120 * 60.0) {
        game.step();
        for (const uint32_t id : MERCHANTS) for (const auto& f : game.sim.minefields) strayed |= game_mines::inside(f, geo::place(game.at(id))) && !game_mines::inside(game.sim.mine_lanes[0], geo::place(game.at(id)));
    }
    std::printf("lane swept after %.0f min; all over after %.0f; %d went off\n", swept / 60.0, game.sim.sim_time / 60.0, game.count("MINE HIT"));
    CHECK(!strayed);
    return game.sim.outcome && game.sim.outcome->winner == Side::Blue;
}
void sweeping() {
    int won = 0;
    for (const int wait_sec : {60, 97, 145, 210}) won += sweep_and_enter(wait_sec);
    std::printf("Tutorial 5 won %d times in 4\n", won);
    CHECK(won >= 2); // The dice decide some of them: no sweep gets every mine.
}
}

int main() {
    the_same_places(); two_ships(); submarines(); mines(); sweeping();
    std::puts("training: all checks passed");
}
