// GR-113: mines.
#include "miles.hpp"
#include "computer_players.hpp"
#include "game_journal.hpp"
#include "mine_settings.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
namespace gm = game_mines;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int BURKE = 999000244, UDALOY = 999000089, KILO = 999000095, TANKER = 999000000, ORION = 149;
constexpr int MK52 = 999000300, MK6 = 999000301, AMD = 999000302, C1 = 999000304;

gm::Settings rules() { std::string problem; auto s = mine_settings::load(root, problem); CHECK(problem.empty()); return s; }
bool about(double a, double b, double within = 1.0e-6) { return std::abs(a - b) <= within; }
gm::Type type(int id) {
    for (const auto& entry : std::filesystem::directory_iterator(root / "database/weapons"))
        if (entry.path().filename().string().starts_with(std::to_string(id))) { std::ifstream in(entry.path()); return mine_settings::read_type(Json::parse(in)); }
    CHECK(false); std::abort();
}
gm::Field field(int mine, double length_nm, int lines, double spacing) {
    miles::map = {};
    gm::Field f;
    f.type = type(mine); f.from = miles::at(-length_nm / 2, 0); f.to = miles::at(length_nm / 2, 0); f.spacing_yd = spacing;
    f.in_line = gm::in_line(length_nm, spacing); f.left.assign(static_cast<size_t>(lines), f.in_line);
    return f;
}

void the_field() {
    const auto f = field(MK6, 2.0, 3, 100);
    CHECK(f.in_line == 41 && f.mines_laid() == 123);           // Length / distance + 1.
    CHECK(about(f.depth_nm(), gm::nm(1200), 1e-9));            // (Lines + 1) x distance between them.
    CHECK(about(f.stretch_nm(), gm::nm(400), 1e-9));
    CHECK(gm::inside(f, miles::at(0, 0.29)) && !gm::inside(f, miles::at(0, 0.31)) && !gm::inside(f, miles::at(1.1, 0)));
    const auto across = gm::crossing(f, miles::at(0, -1), miles::at(0, 1));
    CHECK(across && about((across->leaves - across->enters) * 2.0, f.depth_nm(), 1e-4));
    CHECK(!gm::crossing(f, miles::at(3, -1), miles::at(3, 1)) && !gm::crossing(f, miles::at(-1, 1), miles::at(1, 1)));
    CHECK(gm::line_at(f, miles::at(0, 0.25)) == 0 && gm::line_at(f, miles::at(0, 0)) == 1 && gm::line_at(f, miles::at(0, -0.25)) == 2);
}

void chances() {
    const auto s = rules();
    const gm::Victim merchant{'A', false}, warship{'C', true, false, 0, 10}, slow{'C', true, false, 0, 4};
    const auto contact = type(MK6), influence = type(AMD);
    CHECK(about(gm::chance(s, contact, 100, merchant), 0.30) && about(gm::chance(s, contact, 100, warship), 0.14));
    CHECK(about(gm::chance(s, influence, 100, merchant), 0.56));
    CHECK(about(gm::chance(s, influence, 100, warship), 0.15));                             // Degaussed: as D.
    CHECK(about(gm::chance(s, influence, 100, {'C', true, false, 0, 15}), 0.26));           // And loud: as C again.
    CHECK(about(gm::chance(s, influence, 100, {'A', false, false, 0, 20}), 0.56));          // Nothing is larger than A.
    CHECK(about(gm::chance(s, influence, 100, {'G', true, false, 0, 5}), 0.09));            // Nor smaller than G.
    CHECK(about(gm::chance(s, contact, 100, {'A', false, false, 0, 10, 200000}), 0.345));   // A supertanker.
    auto pressure = influence; pressure.fuzes = gm::PRESSURE;
    CHECK(about(gm::chance(s, pressure, 100, slow), 0.15) && about(gm::chance(s, pressure, 100, {'F', true, false, 0, 4}), 0.09));
    CHECK(gm::chance(s, influence, 10, merchant) == 1.0);
}

void depths() {
    const auto contact = field(MK6, 1, 1, 100), bottom = field(AMD, 1, 1, 100);
    const gm::Victim ship{'C'}, small{'D'}, scope{'D', true, true, 18}, deep{'D', true, true, 80};
    CHECK(gm::in_danger(contact, 60, ship) && gm::in_danger(contact, 60, scope) && !gm::in_danger(contact, 60, deep));
    CHECK(!gm::in_danger(contact, 1000, ship) && gm::in_danger(contact, 0, ship)); // Too deep; not known.
    CHECK(gm::in_danger(bottom, 20, ship) && gm::in_danger(bottom, 20, small));
    CHECK(gm::in_danger(bottom, 40, ship) && !gm::in_danger(bottom, 40, small) && !gm::in_danger(bottom, 60, ship));
    auto low = contact; low.case_depth_m = 80;
    CHECK(!gm::in_danger(low, 100, ship) && gm::in_danger(low, 100, deep) && !gm::in_danger(low, 60, deep)); // Its cable would lie on the bottom.
    const auto s = rules();
    CHECK(gm::damage_share(s, contact, 60, ship, 0.99) == 1.0);
    CHECK(gm::damage_share(s, bottom, 20, ship, 0.0) == 1.0 && gm::damage_share(s, bottom, 20, ship, 0.5) == 0.6 && gm::damage_share(s, bottom, 20, ship, 0.8) == 0.3 && gm::damage_share(s, bottom, 20, ship, 0.95) == 0.15);
    CHECK(gm::damage_share(s, bottom, 40, ship, 0.0) == 0.3);
}

void bad_data() {
    std::ifstream in(root / "config/mines.json");
    const auto good = Json::parse(in);
    const auto refused = [&](const Json& change) { auto j = good; j.merge_patch(change); try { mine_settings::read(j); return false; } catch (const std::exception&) { return true; } };
    CHECK(!refused(Json::object()) && refused({{"scattered_factor", 2}}) && refused({{"hit_yards", {{"contact", {1, 2}}}}}) &&
        refused({{"damage_shares", Json::array({{{"to", 0.5}, {"share", 1}}})}}) && refused({{"arms_after_sec", nullptr}}));
    const auto broken = [](const Json& mine) {
        try { mine_settings::read_type({{"weapon_id", 1}, {"name", "x"}, {"game_attributes", {{"damage_dp", 10}, {"mine", mine}}}}); return false; } catch (const std::exception&) { return true; }
    };
    Json mine{{"fuzes", {"contact"}}, {"moored", true}, {"generation", 1}, {"max_water_m", 50}, {"laid_by", {"ship"}}};
    CHECK(!broken(mine));
    for (const auto& [key, value] : std::vector<std::pair<std::string, Json>>{{"fuzes", Json::array()}, {"fuzes", {"contact", "magnetic"}}, {"fuzes", {"smell"}}, {"moored", false}, {"generation", 9}, {"max_water_m", 0}, {"laid_by", {"train"}}}) {
        auto j = mine; j[key] = value; CHECK(broken(j));
    }
}

Json unit(int id, int record, const char* side, double x, double y, double kts, double course) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"course_deg", course}, {"heading_deg", course}, {"speed_kts", kts}}}};
}
bool try_load(Simulation& sim, Json units, Json fields, int seed = 7, int sea = 1) {
    miles::map = {};
    const Json hold{{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"weapons_subsurface", "hold"}};
    const Json file{{"schema_version", "1.1"}, {"environment", {{"sea_state", sea}}}, {"units", std::move(units)}, {"sides", Json::array({
        {{"id", "BLUE"}, {"rules_of_engagement", hold}}, {{"id", "RED"}, {"rules_of_engagement", hold}, {"minefields", std::move(fields)}}})}};
    sim.use_seed(static_cast<uint64_t>(seed));
    return miles::load_json(sim, file, root);
}
void load(Simulation& sim, Json units, Json fields = Json::array(), int seed = 7, int sea = 1) {
    if (!try_load(sim, std::move(units), std::move(fields), seed, sea)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity& at(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }
Json line(int mine, double half_nm, int lines, double spacing) {
    return {{"weapon_id", mine}, {"from", {{"x_nm", -half_nm}, {"y_nm", 0}}}, {"to", {{"x_nm", half_nm}, {"y_nm", 0}}}, {"lines", lines}, {"spacing_yd", spacing}};
}
int count(const Simulation& sim, const std::string& text) { int n = 0; for (const auto& l : sim.event_log) n += l.find(text) != std::string::npos; return n; }
bool told(const Simulation& sim, Side side, const std::string& text) {
    const auto found = sim.client_event_history.find(side);
    return found != sim.client_event_history.end() && std::any_of(found->second.begin(), found->second.end(), [&](const auto& e) { return e.text.find(text) != std::string::npos; });
}

// A ship is attacked once by each line it crosses, however long the steps are.
void sailing_through() {
    for (const double step : {1.0, 7.0, 60.0}) {
        Simulation sim;
        load(sim, Json::array({unit(1, TANKER, "BLUE", 0, -1, 12, 0), unit(2, UDALOY, "RED", 200, 200, 0, 0)}), Json::array({line(MK6, 5, 4, 2000)}));
        at(sim, 1).ordered_speed_kts = 12.0;
        CHECK(sim.minefields.size() == 1 && sim.minefields[0].lines() == 4);
        for (double t = 0; t < 700; t += step) sim.tick(step);
        CHECK(count(sim, "MINE HIT") + count(sim, "MINE MISS") == 4);
    }
    // Hits come as often as they should, and each uses up a mine.
    int hits = 0, attacks = 0;
    for (int seed = 0; seed < 60; ++seed) {
        Simulation sim;
        load(sim, Json::array({unit(static_cast<int>(1 + seed), TANKER, "BLUE", 0, -0.7, 12, 0)}), Json::array({line(MK6, 5, 4, 100)}), seed);
        at(sim, static_cast<uint32_t>(1 + seed)).ordered_speed_kts = 12.0;
        for (int t = 0; t < 420 && at(sim, static_cast<uint32_t>(1 + seed)).alive; ++t) sim.tick(1.0);
        const int struck = count(sim, "MINE HIT");
        hits += struck; attacks += struck + count(sim, "MINE MISS");
        CHECK(sim.minefields[0].mines_left() == sim.minefields[0].mines_laid() - struck);
        if (!struck) continue;
        CHECK(told(sim, Side::Blue, "strikes a mine") && !told(sim, Side::Red, "mine"));
        CHECK(at(sim, static_cast<uint32_t>(1 + seed)).struck_sec < 0.0); // It looks for nobody who fired.
        CHECK(sim.build_snapshot(Side::Blue).mines.empty());              // It still does not know where the field is.
    }
    CHECK(attacks > 200 && std::abs(static_cast<double>(hits) / attacks - 0.30) < 0.08);
}

void the_picture() {
    Simulation sim;
    load(sim, Json::array({unit(1, TANKER, "BLUE", 0, -9, 12, 0)}), Json::array({line(MK6, 5, 2, 100), line(AMD, 3, 1, 200)}));
    const auto picture = sim.build_snapshot(Side::Red);
    CHECK(picture.mines.size() == 2 && picture.mines[0].lines == 2 && picture.mines[0].armed && std::string(picture.mines[1].name) == "AMD-2-500");
    CHECK(sim.build_snapshot(Side::Blue).mines.empty());
    const auto bytes = encode_snapshot(picture);
    SnapshotPacket again;
    CHECK(decode_snapshot(bytes.data(), bytes.size(), again) && again.mines.size() == 2 && again.mines[1].laid == picture.mines[1].laid && again.mines[0].to_lon == picture.mines[0].to_lon);
    CHECK(!decode_snapshot(bytes.data(), bytes.size() - 1, again));
    for (const Json& wrong : {line(BURKE, 5, 1, 100), line(MK6, 5, 1, 10), line(AMD, 5, 1, 60), line(MK6, 5, 0, 100), line(MK6, 5, 99, 100)}) {
        Simulation other;
        CHECK(!try_load(other, Json::array({unit(1, TANKER, "BLUE", 0, -9, 12, 0)}), Json::array({wrong})) && !other.load_error.empty());
    }
}

void order(Simulation& sim, uint32_t id, int mine, geo::Place from, geo::Place to, int spacing) {
    CommandPacket c{};
    c.controlled_id = id; c.lay_mines = 1; c.mine_type = static_cast<uint32_t>(mine); c.mine_spacing_yd = static_cast<uint16_t>(spacing);
    c.mine_from_lon = static_cast<float>(from.lon); c.mine_from_lat = static_cast<float>(from.lat); c.mine_to_lon = static_cast<float>(to.lon); c.mine_to_lat = static_cast<float>(to.lat);
    CHECK(sim.queue_command(Side::Red, c));
    sim.tick(1.0);
}
Json with_mines(Json u, int mine, int count) { u["mines"] = Json::array({{{"weapon_id", mine}, {"count", count}}}); return u; }

void laying() {
    Simulation sim;
    load(sim, Json::array({with_mines(unit(1, UDALOY, "RED", -2, 0, 20, 90), MK6, 30), unit(2, TANKER, "BLUE", 100, 100, 0, 0)}));
    CHECK(sim.build_snapshot(Side::Red).tracks[0].mine_kinds == 1 && sim.build_snapshot(Side::Red).tracks[0].mines[0].count == 30);
    order(sim, 1, MK6, miles::at(0, 0), miles::at(1.0, 0), 100);
    CHECK(at(sim, 1).laying.type == MK6 && at(sim, 1).route.size() == 2);
    int steps = 0;
    while (at(sim, 1).laying.type && ++steps < 3600) {
        sim.tick(1.0);
        if (!sim.minefields.empty()) CHECK(at(sim, 1).speed_kts <= 16.4); // 16 mines in three minutes, 100 yards apart, is 15.8 knots.
    }
    CHECK(steps < 3600 && sim.minefields.size() == 1);
    const auto& f = sim.minefields[0];
    CHECK(f.side == Side::Red && f.in_line >= 17 && f.in_line <= 23 && at(sim, 1).mines[0].count == 30 - f.in_line);
    CHECK(about(f.length_nm(), gm::nm(100) * (f.in_line - 1), 1e-6) && about(geo::bearing(f.from, f.to), 90, 3.0));
    CHECK(!gm::armed(sim.mine_rules, f, f.to, 0, f.last_sec + 100) && gm::armed(sim.mine_rules, f, f.to, 0, f.last_sec + 181));
    CHECK(count(sim, "MINE HIT") + count(sim, "MINE MISS") == 0); // Not into its own.
    // The rest goes further on, until there are none.
    order(sim, 1, MK6, miles::at(4, 0), miles::at(8, 0), 100);
    for (int i = 0; i < 3600 && at(sim, 1).laying.type; ++i) sim.tick(1.0);
    CHECK(at(sim, 1).mines[0].count == 0 && sim.minefields.size() == 2 && sim.minefields[1].in_line == 30 - f.in_line);
    CHECK(told(sim, Side::Red, "has laid the last of them") && !told(sim, Side::Blue, "mine"));
}

void refusals() {
    const auto refused = [](Json u, int mine, geo::Place to, int spacing, const char* why, int sea = 1) {
        Simulation sim;
        load(sim, Json::array({std::move(u)}), Json::array(), 7, sea);
        order(sim, 1, mine, miles::at(0, 1), to, spacing);
        CHECK(!at(sim, 1).laying.type && told(sim, Side::Red, why));
    };
    const auto ship = with_mines(unit(1, UDALOY, "RED", 0, 0, 10, 0), MK6, 30);
    refused(ship, AMD, miles::at(1, 1), 100, "none of that type");
    refused(ship, MK6, miles::at(1, 1), 20, "yards apart");
    refused(ship, MK6, miles::at(0, 1.01), 100, "too short");
    refused(ship, MK6, miles::at(90, 1), 100, "longer than");
    refused(ship, MK6, miles::at(1, 1), 100, "too rough", 6);
    Simulation sim;
    CHECK(!try_load(sim, Json::array({with_mines(unit(1, UDALOY, "RED", 0, 0, 10, 0), MK52, 5)}), Json::array()));   // Only from the air.
    CHECK(!try_load(sim, Json::array({with_mines(unit(1, KILO, "RED", 0, 0, 5, 0), C1, 25)}), Json::array()));        // Room for 24.
    // A new course ends it.
    load(sim, Json::array({ship}));
    order(sim, 1, MK6, miles::at(0, 3), miles::at(1, 3), 100);
    CHECK(at(sim, 1).laying.type);
    CommandPacket turn{}; turn.controlled_id = 1; turn.new_course = 1; turn.target_heading_deg = 180; turn.target_speed_kts = 10;
    CHECK(sim.queue_command(Side::Red, turn));
    sim.tick(1.0); sim.tick(1.0);
    CHECK(!at(sim, 1).laying.type && sim.minefields.empty());
}

void from_a_submarine_and_the_air() {
    Simulation sim;
    auto boat = with_mines(unit(1, KILO, "RED", -0.5, 0, 4, 90), C1, 6);
    boat["depth_m"] = 18;
    load(sim, Json::array({boat}));
    order(sim, 1, C1, miles::at(0, 0), miles::at(1, 0), 200);
    CHECK(at(sim, 1).laying.most_kts > 1.5 && at(sim, 1).laying.most_kts <= 5.0);
    for (int i = 0; i < 7200 && at(sim, 1).laying.type; ++i) sim.tick(1.0);
    CHECK(sim.minefields.size() == 1 && sim.minefields[0].in_line == 6 && !sim.minefields[0].scattered);

    Simulation air;
    auto plane = with_mines(unit(1, ORION, "RED", -5, 0, 210, 90), MK52, 8);
    plane["altitude_m"] = 200;
    load(air, Json::array({plane}));
    order(air, 1, MK52, miles::at(0, 0), miles::at(4, 0), 400);
    for (int i = 0; i < 600 && at(air, 1).laying.type; ++i) air.tick(1.0);
    CHECK(air.minefields.size() == 1 && air.minefields[0].in_line == 8 && air.minefields[0].scattered);
}

// The computer's ships keep out of their own fields and sail into the enemy's, which nobody has found.
void own_fields() {
    const auto cross = [](const char* side) {
        Simulation sim;
        auto ship = unit(1, UDALOY, side, 0, -6, 15, 0);
        ship["computer"] = true; ship["route"] = Json::array({{{"x_nm", 0}, {"y_nm", 8}}});
        load(sim, Json::array({ship}), Json::array({line(MK6, 3, 1, 2000)}));
        CHECK((sim.own_field_ahead_nm(at(sim, 1), 0.0, 8.0) < 8.0) == (std::string(side) == "RED"));
        bool within = false;
        for (int i = 0; i < 9000 && north(at(sim, 1).lat) < 5; ++i) { sim.tick(1.0); within |= gm::inside(sim.minefields[0], geo::place(at(sim, 1))); }
        CHECK(north(at(sim, 1).lat) >= 5);
        return within;
    };
    CHECK(!cross("RED"));
    CHECK(cross("BLUE"));
}

// The same orders and seed give the same field and the same hits.
void repeatable() {
    uint64_t first = 0;
    std::vector<std::string> log;
    for (int game = 0; game < 2; ++game) {
        Simulation sim;
        load(sim, Json::array({with_mines(unit(1, UDALOY, "RED", -1, 0, 15, 90), MK6, 25), unit(2, TANKER, "BLUE", 0.5, -8, 12, 0)}));
        at(sim, 2).ordered_speed_kts = 12.0;
        order(sim, 1, MK6, miles::at(0, 0), miles::at(1.0, 0), 50);
        for (int i = 0; i < 3000; ++i) sim.tick(1.0);
        const auto digest = GameJournal::digest(sim);
        CHECK(count(sim, "MINE HIT") + count(sim, "MINE MISS") == 1);
        if (game) CHECK(digest == first && log == std::vector<std::string>(sim.event_log.begin(), sim.event_log.end()));
        first = digest; log.assign(sim.event_log.begin(), sim.event_log.end());
    }
}

// The scenario: a Kilo lays its mines across the convoy's way before it comes.
void the_scenario() {
    const auto file = root / "scenarios/taichung_mines.json";
    auto coast = std::make_shared<Coastline>();
    auto depths = std::make_shared<SeaDepths>();
    std::string problem;
    CHECK(coast->load(root / "maps/regional/ne_10m_land.geojson", problem) && depths->load(root / SeaDepths::MAP_FILE, problem));
    int struck = 0, games = 0;
    for (const int seed : {1, 2, 3, 4}) {
        Simulation sim;
        sim.use_seed(static_cast<uint64_t>(seed));
        if (!miles::load(sim, file.string().c_str(), root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
        sim.coastline = coast; sim.use_sea_depths(depths);
        ComputerPlayers computer(true);
        const auto run = [&](int seconds) { for (int i = 0; i < seconds; i += 2) { computer.update(sim, {0, 0, 1}); sim.tick(2.0); } };
        run(10);
        order(sim, 1, C1, {120.4497, 24.2726}, {120.4643, 24.2874}, 100);
        CHECK(at(sim, 1).laying.type);
        run(3 * 3600 + 1200);
        CHECK(sim.minefields.size() >= 2 && at(sim, 1).mines[0].count == 0);
        run(2 * 3600);
        ++games;
        struck += count(sim, "MINE HIT") > 0;
        std::printf("seed %d: %d mines went off, %d passed over\n", seed, count(sim, "MINE HIT"), count(sim, "MINE MISS"));
        CHECK(count(sim, "MINE HIT") + count(sim, "MINE MISS") > 0);
        if (std::getenv("MINES_LOG")) for (const auto& l : sim.event_log) if (l.find("MINE") != std::string::npos || l.find("IMPACT") != std::string::npos || l.find("GAME OVER") != std::string::npos || l.find("VICTORY") != std::string::npos) std::puts(l.c_str());
    }
    CHECK(games == 4 && struck >= 1);
}
}

int main() {
    the_field(); chances(); depths(); bad_data();
    sailing_through(); the_picture(); laying(); refusals(); from_a_submarine_and_the_air(); own_fields(); repeatable();
    the_scenario();
    std::puts("mines: all checks passed");
}
