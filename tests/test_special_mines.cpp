// GR-129: antenna, rocket, torpedo and mobile mines, fields switched from the shore, and work on mines by the computer.
#include "miles.hpp"
#include "computer_players.hpp"
#include "game_coastline.hpp"
#include "game_journal.hpp"
#include "mine_settings.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
namespace gm = game_mines;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int UDALOY = 999000089, TANKER = 999000000, AVENGER = 999000306, KILO = 999000095, ANGELES = 685, ORION = 149;
constexpr int MK6 = 999000301, AMD = 999000302, CAPTOR = 999000310, SLMM = 999000311, PMR = 999000312;

bool about(double a, double b, double within = 1.0e-6) { return std::abs(a - b) <= within; }
gm::Settings rules() { std::string problem; const auto s = mine_settings::load(root, problem); CHECK(problem.empty()); return s; }

Json unit(int id, int record, const char* side, double x, double y, double kts, double course) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"course_deg", course}, {"heading_deg", course}, {"speed_kts", kts}}}};
}
Json line(int mine, double half_nm, int lines, double spacing, Json passages = Json::array()) {
    Json f{{"weapon_id", mine}, {"from", {{"x_nm", -half_nm}, {"y_nm", 0}}}, {"to", {{"x_nm", half_nm}, {"y_nm", 0}}}, {"lines", lines}, {"spacing_yd", spacing}};
    if (!passages.empty()) f["passages"] = std::move(passages);
    return f;
}
bool try_load(Simulation& sim, Json units, Json fields, int seed = 7, int sea = 1, Json hold = {{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"weapons_subsurface", "hold"}}) {
    miles::map = {};
    const Json file{{"schema_version", "1.1"}, {"environment", {{"sea_state", sea}}}, {"units", std::move(units)}, {"sides", Json::array({
        {{"id", "BLUE"}, {"rules_of_engagement", hold}}, {{"id", "RED"}, {"rules_of_engagement", hold}, {"minefields", std::move(fields)}}})}};
    sim.use_seed(static_cast<uint64_t>(seed));
    return miles::load_json(sim, file, root);
}
void load(Simulation& sim, Json units, Json fields = Json::array(), int seed = 7, int sea = 1) {
    if (!try_load(sim, std::move(units), std::move(fields), seed, sea)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity& at(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }
int count(const Simulation& sim, const std::string& text) { int n = 0; for (const auto& l : sim.event_log) n += l.find(text) != std::string::npos; return n; }
bool told(const Simulation& sim, Side side, const std::string& text) {
    const auto found = sim.client_event_history.find(side);
    return found != sim.client_event_history.end() && std::any_of(found->second.begin(), found->second.end(), [&](const auto& e) { return e.text.find(text) != std::string::npos; });
}
CommandPacket between(geo::Place from, geo::Place to) {
    CommandPacket c{};
    c.mine_from_lon = static_cast<float>(from.lon); c.mine_from_lat = static_cast<float>(from.lat); c.mine_to_lon = static_cast<float>(to.lon); c.mine_to_lat = static_cast<float>(to.lat);
    return c;
}

Json with_mines(Json u, int type, int n) { u["mines"] = Json::array({{{"weapon_id", type}, {"count", n}}}); return u; }
Json place(double x, double y) { return {{"x_nm", x}, {"y_nm", y}}; }
void order(Simulation& sim, Side side, uint32_t id, uint8_t what, int type = 0, geo::Place from = {}, geo::Place to = {}, int yards = 0) {
    auto c = between(from, to);
    c.controlled_id = id; c.lay_mines = what; c.mine_type = static_cast<uint32_t>(type); c.mine_spacing_yd = static_cast<uint16_t>(yards);
    CHECK(sim.queue_command(side, c));
    sim.tick(1.0);
}
// As on the server, with a player for one side, or for both.
struct Game {
    Simulation& sim;
    std::array<int, 3> players;
    ComputerPlayers computer{true};
    void tick() { computer.update(sim, players); sim.tick(1.0); }
};
std::array<int, 3> only(Side side) { std::array<int, 3> n{}; n[static_cast<size_t>(side)] = 1; return n; }
void run(Simulation& sim, int seconds) { for (int i = 0; i < seconds; ++i) sim.tick(1.0); }

void the_rules() {
    const auto s = rules();
    gm::Field f; f.type.antenna = true; f.type.max_water_m = 900; f.case_depth_m = 40; f.left = {5};
    const gm::Victim ship{'C'}, shallow{'E', true, true, 40}, periscope{'E', true, true, 18}, deep{'E', true, true, 90};
    CHECK(gm::in_danger(f, 200, ship) && gm::in_danger(f, 200, shallow) && !gm::in_danger(f, 200, deep));
    CHECK(gm::on_antenna(s, f, 200, ship) && !gm::on_antenna(s, f, 200, shallow));
    CHECK(about(gm::damage_share(s, f, 200, ship, 0.5), 0.3) && about(gm::damage_share(s, f, 200, shallow, 0.5), 1.0));
    f.case_depth_m = 90; // The wire still reaches boats, but no ship.
    CHECK(!gm::in_danger(f, 200, ship) && gm::in_danger(f, 200, shallow) && gm::in_danger(f, 200, deep) && about(gm::damage_share(s, f, 200, shallow, 0.5), 0.6) && !gm::in_danger(f, 200, periscope));
    f.type.antenna = false;
    CHECK(!gm::in_danger(f, 200, shallow));
    CHECK(gm::hull_penetration_pct(f.type, 'C', 0.6, 30) == 60 && gm::hull_penetration_pct(f.type, 'C', 0.6, 30, true) == 80);

    gm::Field rocket; rocket.type.fuzes = gm::ACOUSTIC; rocket.type.rocket = true; rocket.type.against_ships = false; rocket.type.max_water_m = 400; rocket.left = {5};
    CHECK(!gm::in_danger(rocket, 300, ship) && gm::in_danger(rocket, 300, deep) && gm::in_danger(rocket, 300, periscope) && !gm::in_danger(rocket, 500, deep));
    CHECK(gm::damage_share(s, rocket, 300, deep, 0.1) == 1.0 && about(gm::damage_share(s, rocket, 300, deep, 0.9), 0.6));

    gm::Type torpedo; torpedo.fuzes = gm::ACOUSTIC; torpedo.torpedo_reach_nm = 0.5;
    CHECK(gm::chance(s, torpedo, 1000, deep) == 1.0 && about(gm::chance(s, torpedo, 2 * gm::YARDS_IN_NM, deep), 0.5) && s.widest_yd(torpedo) > s.most_yd);
    CHECK(!gm::sweeps(gm::WIRE, torpedo) && !gm::sweeps(gm::INFLUENCE_SWEEPS, torpedo));
}

// A boat crosses a line of them: one lets its torpedo go, and from then on that is a torpedo like any other. Ships pass.
void a_torpedo_waits() {
    Simulation sim;
    auto boat = unit(1, KILO, "BLUE", 0, -2, 8, 0);
    boat["depth_m"] = 60; boat["navigation"]["speed_kts"] = 8;
    load(sim, Json::array({boat, unit(2, TANKER, "BLUE", 1, -2, 12, 0)}), Json::array({line(CAPTOR, 4, 1, 1000)}));
    at(sim, 1).ordered_speed_kts = 8.0; at(sim, 2).ordered_speed_kts = 12.0;
    bool swims = false;
    for (int i = 0; i < 2400; ++i) {
        sim.tick(1.0);
        for (const auto& e : sim.entities) if (e.is_missile) { swims = true; CHECK(e.munition.kind == Munition::Torpedo && e.side == Side::Red && e.munition.intended_target_id == 1); }
    }
    CHECK(swims && count(sim, "MINE TORPEDO") == 1 && at(sim, 2).alive && sim.minefields[0].mines_left() == sim.minefields[0].mines_laid() - 1);
}

// From four miles away, as many as she has tubes, and then again.
void mines_that_swim() {
    Simulation sim;
    auto boat = with_mines(unit(1, ANGELES, "RED", 0, -4, 4, 0), SLMM, 10);
    boat["depth_m"] = 60;
    load(sim, Json::array({boat, unit(2, UDALOY, "BLUE", 50, 50, 0, 0)}));
    const int tubes = static_cast<int>(at(sim, 1).torpedo_room.tubes.size());
    CHECK(tubes >= 2 && tubes < 8);
    order(sim, Side::Red, 1, 1, SLMM, miles::at(-0.2, 3), miles::at(0.2, 3), 100);
    CHECK(at(sim, 1).laying.type == 0 && told(sim, Side::Red, "nm away")); // Too far.
    order(sim, Side::Red, 1, 1, SLMM, miles::at(-0.2, 0), miles::at(0.2, 0), 100);
    CHECK(at(sim, 1).laying.type == SLMM && told(sim, Side::Red, "sends out"));
    run(sim, 5);
    CHECK(sim.minefields.size() == 1 && sim.minefields[0].mines_left() == tubes && at(sim, 1).route.empty());
    const auto& f = sim.minefields[0];
    CHECK(!gm::armed(sim.mine_rules, f, f.from, 50, sim.sim_time + 300) && gm::armed(sim.mine_rules, f, f.from, 50, sim.sim_time + 1000));
    run(sim, 2000);
    CHECK(sim.minefields[0].mines_laid() == 9 && at(sim, 1).laying.type == 0 && at(sim, 1).mines[0].count == 1 && about(sim.minefields[0].length_nm(), gm::nm(800), 0.01));
}

// On and off by order of her own side, and dead once the station is.
void from_the_shore() {
    auto f = line(MK6, 5, 1, 50);
    f["controlled_from"] = 2; f["switched_on"] = false;
    Simulation sim;
    load(sim, Json::array({unit(1, TANKER, "BLUE", 0, -2, 12, 0), unit(2, UDALOY, "RED", 90, 90, 0, 0)}), Json::array({f}));
    const auto set = [&](Side side, bool on) { CommandPacket c{}; c.controlled_id = side == Side::Red ? 2u : 1u; c.mark_mines = on ? 4 : 5; c.mine_mark_id = sim.minefields[0].id; CHECK(sim.queue_command(side, c)); sim.tick(1.0); };
    set(Side::Blue, true);
    CHECK(!sim.minefields[0].on);
    set(Side::Red, true);
    CHECK(sim.minefields[0].on && told(sim, Side::Red, "switched on") && !told(sim, Side::Blue, "switched"));
    set(Side::Red, false);
    const auto mark = sim.build_snapshot(Side::Red).mines.at(0);
    CHECK(mark.controlled && !mark.on);
    at(sim, 1).ordered_speed_kts = 12.0;
    run(sim, 1500);
    CHECK(north(at(sim, 1).lat) > 2 && count(sim, "MINE HIT") + count(sim, "MINE MISS") == 0);
    at(sim, 2).alive = false;
    set(Side::Red, true);
    CHECK(!sim.minefields[0].on && !sim.minefields[0].controlled && told(sim, Side::Red, "is lost"));
}

// One thing after another, and then the way she was to go.
void work_from_the_scenario() {
    const auto ship = [&](bool computer) {
        auto u = with_mines(unit(1, UDALOY, "RED", 0, -1, 15, 0), MK6, 30);
        u["mine_work"] = Json::array({{{"lay", MK6}, {"spacing_yd", 200}, {"from", place(0, 0)}, {"to", place(1, 0)}}, {{"lay", MK6}, {"spacing_yd", 200}, {"from", place(1, 1)}, {"to", place(0, 1)}}});
        u["route"] = Json::array({place(0, 30)}); u["computer"] = computer;
        return u;
    };
    for (const bool computer : {false, true}) {
        Simulation sim;
        load(sim, Json::array({ship(computer), unit(2, UDALOY, "BLUE", 190, 190, 0, 0)}));
        Game game{sim, {0, 1, 1}};
        game.tick();
        CHECK(at(sim, 1).laying.type == MK6 && at(sim, 1).mine_jobs.size() == 2 && sim.build_snapshot(Side::Red).tracks.at(0).mine_jobs == 2);
        for (int i = 0; i < 7200 && !at(sim, 1).mine_jobs.empty(); ++i) game.tick();
        CHECK(at(sim, 1).mine_jobs.empty() && sim.minefields.size() == 2 && about(sim.minefields[0].mines_laid(), 11, 1) && about(sim.minefields[1].mines_laid(), 11, 1));
        CHECK(at(sim, 1).route.size() == 1 && about(at(sim, 1).route[0].lat, miles::at(0, 30).lat, 1e-6));
    }
    // A player who wants her elsewhere gets her.
    Simulation sim;
    load(sim, Json::array({ship(false)}));
    while (at(sim, 1).laying.laid < 3 && sim.sim_time < 4000) sim.tick(1.0);
    CommandPacket turn{}; turn.controlled_id = 1; turn.new_course = 1; turn.target_heading_deg = 270; turn.target_speed_kts = 15;
    CHECK(sim.queue_command(Side::Red, turn));
    run(sim, 3);
    CHECK(at(sim, 1).mine_jobs.empty() && !at(sim, 1).laying.type);
    // The computer comes back to it behind the last mine, whether it has the ship or the side.
    for (const bool whole_side : {false, true}) {
        Simulation again;
        load(again, Json::array({ship(!whole_side), unit(2, UDALOY, "BLUE", 190, 190, 0, 0)}));
        Game game{again, whole_side ? only(Side::Blue) : std::array<int, 3>{0, 1, 1}};
        while (at(again, 1).laying.laid < 4 && again.sim_time < 4000) game.tick();
        turn.by_computer = true;
        CHECK(again.queue_command(Side::Red, turn));
        again.tick(1.0);
        CHECK(at(again, 1).mine_job_waits && at(again, 1).mine_jobs.size() == 2);
        for (int i = 0; i < 9000 && !at(again, 1).mine_jobs.empty(); ++i) game.tick();
        int all = 0; for (const auto& f : again.minefields) all += f.mines_laid();
        CHECK(at(again, 1).mine_jobs.empty() && again.minefields.size() == 3 && all >= 21 && all <= 24);
    }
}

// Mines were met where the convoy has to go: the sweeper clears a lane there by herself.
void the_computer_clears_the_way() {
    Simulation sim;
    auto tanker = unit(1, TANKER, "BLUE", 0, -12, 10, 0), sweeper = unit(2, AVENGER, "BLUE", 1, -6, 10, 0);
    tanker["route"] = Json::array({place(0, 12)});
    sweeper["computer"] = true;
    load(sim, Json::array({tanker, sweeper, unit(3, UDALOY, "RED", 190, 190, 0, 0)}), Json::array({line(MK6, 3, 1, 1000)}));
    auto c = between(miles::at(-1, 0), miles::at(1, 0));
    c.mark_mines = 1; c.mine_spacing_yd = 1000;
    CHECK(sim.queue_command(Side::Blue, c));
    Game game{sim, only(Side::Red)};
    for (int i = 0; i < 900 && at(sim, 2).sweeping.phase == gm::SweepPhase::None; ++i) game.tick();
    CHECK(at(sim, 2).sweeping.phase != gm::SweepPhase::None && sim.mine_lanes.size() == 1);
    CHECK(sim.mine_lanes[0].points.size() == 2 && std::abs(east(sim.mine_lanes[0].points[0].lon)) < 0.3);
}

// With land on both sides there is no way round: she waits outside, and goes on once it is clear.
void no_way_round() {
    Simulation sim;
    auto ship = unit(1, UDALOY, "BLUE", -8, 0, 12, 90);
    ship["route"] = Json::array({place(9, 0)});
    load(sim, Json::array({ship, unit(2, UDALOY, "RED", 190, 190, 0, 0)}));
    Json land{{"type", "FeatureCollection"}, {"features", Json::array()}};
    for (const double side : {1.0, -1.0}) {
        Json ring = Json::array();
        for (const auto& [x, y] : {std::pair{-1.0, 0.8}, {1.0, 0.8}, {1.0, 15.0}, {-1.0, 15.0}, {-1.0, 0.8}}) { const auto p = miles::at(x, side * y); ring.push_back({p.lon, p.lat}); }
        land["features"].push_back({{"type", "Feature"}, {"geometry", {{"type", "Polygon"}, {"coordinates", Json::array({ring})}}}});
    }
    const auto file = std::filesystem::temp_directory_path() / "harpoon_mp_strait.geojson";
    { std::ofstream out(file); out << land; }
    auto coast = std::make_shared<Coastline>();
    std::string problem;
    CHECK(coast->load(file, problem));
    std::filesystem::remove(file);
    sim.coastline = coast;
    auto c = between(miles::at(0, -0.5), miles::at(0, 0.5));
    c.mark_mines = 1; c.mine_spacing_yd = 1000;
    CHECK(sim.queue_command(Side::Blue, c));
    run(sim, 5400); // She has a player, and a route.
    CHECK(east(at(sim, 1).lon) > -4 && east(at(sim, 1).lon) < -1 && at(sim, 1).speed_kts < 1 && told(sim, Side::Blue, "waits: there is no way round"));
    c.mark_mines = 3; c.mine_mark_id = sim.mine_areas.at(0).id;
    CHECK(sim.queue_command(Side::Blue, c));
    run(sim, 3600);
    CHECK(east(at(sim, 1).lon) > 2);
}

// Off for its own ships and for those that may be neutral. On otherwise.
void the_computer_switches() {
    auto f = line(MK6, 3, 1, 100);
    f["controlled"] = true;
    const auto orders = [&](double own_y, double enemy_y, bool on, ContactAffiliation who) {
        Simulation sim;
        auto field = f;
        field["switched_on"] = on;
        load(sim, Json::array({unit(1, UDALOY, "RED", 0, own_y, 0, 0)}), Json::array({field}));
        auto picture = sim.build_snapshot(Side::Red);
        TrackState enemy{};
        enemy.id = 77; enemy.affiliation = who; enemy.solution = ContactSolution::RadarTrack; enemy.platform_domain = PlatformDomain::Surface;
        enemy.lon = miles::at(0, enemy_y).lon; enemy.lat = miles::at(0, enemy_y).lat;
        picture.tracks.insert(picture.tracks.begin() + picture.track_count++, enemy);
        ComputerCommander captain;
        int told = 0;
        for (const auto& c : captain.think(picture)) if (c.mark_mines) { told = c.mark_mines; CHECK(c.mine_mark_id == sim.minefields[0].id); }
        return told;
    };
    const auto enemy = ContactAffiliation::Hostile;
    CHECK(orders(9, -5, false, enemy) == 4 && orders(9, -5, true, enemy) == 0 && orders(9, -20, false, enemy) == 4);
    CHECK(orders(1, -5, true, enemy) == 5 && orders(1, -5, false, enemy) == 0);
    CHECK(orders(9, -1, true, ContactAffiliation::Unknown) == 5 && orders(9, -5, true, ContactAffiliation::Unknown) == 0);
}

void bad_data() {
    const auto refused = [](const Json& ship, const Json& f = {}) { Simulation sim; return !try_load(sim, Json::array({ship}), f.is_null() ? Json::array() : Json::array({f})) && !sim.load_error.empty(); };
    const auto plain = unit(1, UDALOY, "RED", 0, -9, 12, 0);
    CHECK(!refused(plain, line(CAPTOR, 5, 1, 4000)) && refused(plain, line(MK6, 5, 1, 4000)) && !refused(plain, line(PMR, 5, 1, 200)));
    auto f = line(MK6, 5, 1, 100);
    f["switched_on"] = false; CHECK(refused(plain, f));
    f["controlled_from"] = 9; CHECK(refused(plain, f));
    f["controlled_from"] = 1; CHECK(!refused(plain, f));
    auto work = plain;
    work["mine_work"] = Json::array({{{"lay", MK6}, {"spacing_yd", 200}, {"from", place(0, 0)}, {"to", place(1, 0)}}});
    CHECK(refused(work) && !refused(with_mines(work, MK6, 5)));
    work["mine_work"] = Json::array({{{"sweep", {"wire"}}, {"from", place(0, 0)}, {"to", place(1, 0)}}});
    CHECK(refused(work));
    std::ifstream in(root / "database/weapons/999000311_mk_67_slmm.json");
    const auto good = Json::parse(in);
    const auto bad = [&](const Json& change) { auto j = good; j.merge_patch(Json{{"game_attributes", {{"mine", change}}}}); try { mine_settings::read_type(j); return false; } catch (const std::exception&) { return true; } };
    CHECK(!bad(Json::object()) && bad({{"moored", true}}) && bad({{"laid_by", {"ship"}}}) && bad({{"antenna", true}}) && bad({{"torpedo_reach_nm", 0.5}}) && bad({{"mobile_nm", -1}}));
}

void repeatable() {
    uint64_t first = 0;
    for (int game = 0; game < 2; ++game) {
        Simulation sim;
        auto boat = unit(1, KILO, "BLUE", 0, -2, 8, 0);
        boat["depth_m"] = 60;
        load(sim, Json::array({boat}), Json::array({line(CAPTOR, 4, 1, 1000)}));
        at(sim, 1).ordered_speed_kts = 8.0;
        run(sim, 1500);
        const auto digest = GameJournal::digest(sim);
        CHECK(!game || digest == first);
        first = digest;
    }
}
}

int main() {
    the_rules(); a_torpedo_waits(); mines_that_swim(); from_the_shore(); work_from_the_scenario(); the_computer_clears_the_way(); no_way_round(); the_computer_switches(); bad_data(); repeatable();
    std::puts("special mines: all checks passed");
}
