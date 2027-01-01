// GR-127: what a side knows of mines, safe lanes, sweeping and hunting.
#include "miles.hpp"
#include "game_journal.hpp"
#include "mine_settings.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
namespace gm = game_mines;
using gm::SweepPhase;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int UDALOY = 999000089, TANKER = 999000000, AVENGER = 999000306, NATYA = 999000307, DRAGON = 999000308;
constexpr int MK6 = 999000301, AMD = 999000302, M08 = 999000303;

bool about(double a, double b, double within = 1.0e-6) { return std::abs(a - b) <= within; }
gm::SweepRules rules() { std::string problem; gm::SweepRules s; mine_settings::load(root, problem, &s); CHECK(problem.empty()); return s; }

Json unit(int id, int record, const char* side, double x, double y, double kts, double course) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"course_deg", course}, {"heading_deg", course}, {"speed_kts", kts}}}};
}
Json line(int mine, double half_nm, int lines, double spacing, Json passages = Json::array()) {
    Json f{{"weapon_id", mine}, {"from", {{"x_nm", -half_nm}, {"y_nm", 0}}}, {"to", {{"x_nm", half_nm}, {"y_nm", 0}}}, {"lines", lines}, {"spacing_yd", spacing}};
    if (!passages.empty()) f["passages"] = std::move(passages);
    return f;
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
void sweep(Simulation& sim, Side side, uint32_t id, uint8_t gear, int passes, geo::Place from, geo::Place to) {
    auto c = between(from, to);
    c.controlled_id = id; c.sweep_mines = 1; c.sweep_gear = gear; c.sweep_passes = static_cast<uint8_t>(passes);
    CHECK(sim.queue_command(side, c));
    sim.tick(1.0);
}
void mark(Simulation& sim, Side side, uint8_t what, geo::Place from, geo::Place to, int width_yd, uint32_t id = 0) {
    auto c = between(from, to);
    c.mark_mines = what; c.mine_spacing_yd = static_cast<uint16_t>(width_yd); c.mine_mark_id = id;
    CHECK(sim.queue_command(side, c));
    sim.tick(1.0);
}
// Until the work is done; how long it took.
double work(Simulation& sim, uint32_t id, double most_sec) {
    const double began = sim.sim_time;
    while (at(sim, id).alive && at(sim, id).sweeping.phase != SweepPhase::None && sim.sim_time - began < most_sec) sim.tick(1.0);
    return sim.sim_time - began;
}

void the_rules() {
    const auto s = rules();
    gm::Type contact; contact.generation = 2;
    gm::Type both; both.fuzes = gm::MAGNETIC | gm::ACOUSTIC; both.moored = false; both.generation = 2;
    gm::Type pressure = both; pressure.fuzes = gm::PRESSURE;
    gm::Type newest = both; newest.generation = 4;
    gm::Type magnetic = both; magnetic.fuzes = gm::MAGNETIC;
    CHECK(gm::sweeps(gm::WIRE, contact) && !gm::sweeps(gm::INFLUENCE_SWEEPS, contact) && !gm::sweeps(gm::WIRE, both));
    CHECK(gm::sweeps(gm::INFLUENCE_SWEEPS, both) && !gm::sweeps(gm::MAGNETIC_SWEEP, both) && gm::sweeps(gm::MAGNETIC_SWEEP, magnetic) && gm::sweeps(gm::INFLUENCE_SWEEPS, magnetic));
    CHECK(!gm::sweeps(gm::INFLUENCE_SWEEPS, pressure) && !gm::sweeps(gm::INFLUENCE_SWEEPS, newest));
    auto hung = both; hung.moored = true;
    CHECK(gm::sweeps(gm::WIRE, hung)); // A wire cuts any cable.
    // The example of 13.8.4: four passes with a wire against mines of the second generation leave 0.40.
    gm::Lane lane; lane.width_nm = gm::nm(500); lane.points = {miles::at(0, -2), miles::at(0, 2)};
    CHECK(gm::swept_share(s, lane, contact) == 1.0);
    lane.passes[gm::WIRE] = 4;
    CHECK(about(gm::swept_share(s, lane, contact), 0.40) && gm::swept_share(s, lane, both) == 1.0);
    lane.passes[gm::WIRE] = 40;
    CHECK(about(gm::swept_share(s, lane, contact), 0.25)); // Never less.
    lane.passes[gm::MAGNETIC_SWEEP] = 9; lane.passes[gm::INFLUENCE_SWEEPS] = 1;
    CHECK(about(gm::swept_share(s, lane, both), 0.85) && about(gm::swept_share(s, lane, magnetic), 0.25));
    lane.passes[gm::INFLUENCE_SWEEPS] = 1.5; // Three of a helicopter.
    CHECK(about(gm::swept_share(s, lane, both), 0.85));
    for (const auto& table : {s.moored, s.influence}) for (const auto& row : table) CHECK(row.back() >= 0.25);
    CHECK(gm::can_tow(7, true, gm::INFLUENCE_SWEEPS) && !gm::can_tow(7, false, gm::INFLUENCE_SWEEPS) && !gm::can_tow(7, true, gm::HUNT) && !gm::can_tow(15, true, gm::WIRE | gm::MAGNETIC_SWEEP) && !gm::can_tow(15, true, 0));
    CHECK(gm::together(s, gm::INFLUENCE_SWEEPS).most_kts == 7 && gm::together(s, gm::INFLUENCE_SWEEPS).width_yd == 200);
}

void lanes() {
    gm::Lane bent; bent.width_nm = 0.25; bent.points = {miles::at(0, -2), miles::at(0, 0), miles::at(1, 2)};
    CHECK(gm::inside(bent, miles::at(0.1, -1)) && !gm::inside(bent, miles::at(0.2, -1)) && gm::inside(bent, miles::at(0.5, 1)) && !gm::inside(bent, miles::at(0, 1)) && !gm::inside(bent, miles::at(0, -2.1)));
    const auto there = miles::at(1, 8);
    const auto far = gm::through(bent, false, miles::at(4, -6), there);
    CHECK(!far.lined_up && about(far.course, geo::bearing(miles::at(4, -6), miles::at(0, -3)), 0.5));
    const auto in = gm::through(bent, false, miles::at(0, -2.5), there), turning = gm::through(bent, false, miles::at(0, -0.05), there), back = gm::through(bent, true, miles::at(0.5, 1), miles::at(0, -9));
    CHECK(in.lined_up && about(std::remainder(in.course, 360), 0, 0.5) && turning.course > 10 && turning.course < 30 && back.lined_up && about(back.course, 206.6, 1.0));
    CHECK(in.nm < far.nm);
}

void bad_data() {
    std::ifstream in(root / "config/mines.json");
    const auto good = Json::parse(in);
    const auto refused = [&](const Json& change) { auto j = good; j.merge_patch(Json{{"sweeping", change}}); try { mine_settings::read_sweeping(j); return false; } catch (const std::exception&) { return true; } };
    CHECK(!refused(Json::object()) && refused({{"moored_left", {{0.5}}}}) && refused({{"moored_left", {{0.5, 0.6}, {0.5}, {0.5}}}}) && refused({{"hours_for_one_mine", {3, 1}}}) && refused({{"gear", {{"wire", {{"most_kts", 0}}}}}}));
    for (const Json& wrong : {Json{{"points", Json::array({{{"x_nm", 0}, {"y_nm", 1}}})}}, Json{{"width_yd", -5}, {"points", Json::array({{{"x_nm", 0}, {"y_nm", -1}}, {{"x_nm", 0}, {"y_nm", 1}}})}}}) {
        Simulation sim;
        CHECK(!try_load(sim, Json::array({unit(1, TANKER, "BLUE", 0, -9, 12, 0)}), Json::array({line(MK6, 5, 1, 100, Json::array({wrong}))})) && !sim.load_error.empty());
    }
}

// Whoever strikes a mine marks the place for his side. Those who know of it go round; the others do not.
void after_a_hit() {
    int marked = 0;
    for (int seed = 1; seed <= 12 && !marked; ++seed) {
        Simulation sim;
        auto second = unit(50, UDALOY, "BLUE", 0, -9, 15, 0);
        second["computer"] = true; second["route"] = Json::array({{{"x_nm", 0}, {"y_nm", 9}}});
        load(sim, Json::array({unit(seed, TANKER, "BLUE", 0, -0.7, 12, 0), second}), Json::array({line(MK6, 0.4, 1, 50)}), seed);
        at(sim, static_cast<uint32_t>(seed)).ordered_speed_kts = 12.0;
        CHECK(sim.own_field_ahead_nm(at(sim, 50), 0.0, 12.0) == 12.0); // Nobody has found it yet.
        for (int t = 0; t < 420; ++t) sim.tick(1.0);
        if (!count(sim, "MINE HIT")) { CHECK(sim.mine_areas.empty()); continue; }
        ++marked;
        CHECK(sim.mine_areas.size() == 1 && sim.mine_areas[0].side == Side::Blue && !sim.mine_areas[0].only_unit && told(sim, Side::Blue, "reports mines"));
        const auto blue = sim.build_snapshot(Side::Blue), red = sim.build_snapshot(Side::Red);
        CHECK(blue.mines.size() == 1 && blue.mines[0].kind == MineMarkKind::Danger && red.mines.size() == 1 && red.mines[0].kind == MineMarkKind::Field);
        CHECK(sim.own_field_ahead_nm(at(sim, 50), 0.0, 12.0) < 12.0);
        for (int i = 0; i < 7200 && north(at(sim, 50).lat) < 4; ++i) { sim.tick(1.0); CHECK(!gm::inside(sim.mine_areas[0].box(), geo::place(at(sim, 50)))); }
        CHECK(north(at(sim, 50).lat) >= 4);
    }
    CHECK(marked == 1);
    // With her radio silent only she herself knows, until she speaks again.
    Simulation quiet;
    load(quiet, Json::array({unit(1, UDALOY, "BLUE", 0, 0, 10, 0), unit(2, UDALOY, "BLUE", 90, 0, 10, 0)}));
    at(quiet, 1).doctrine.value[static_cast<size_t>(DoctrineField::Radio)] = static_cast<uint8_t>(EmconMode::Passive);
    quiet.note_mine(at(quiet, 1), miles::at(0, 3));
    quiet.tick(1.0);
    CHECK(quiet.mine_areas.size() == 1 && quiet.mine_areas[0].only_unit == 1 && quiet.build_snapshot(Side::Blue).mines.empty());
    CHECK(quiet.mined_places(at(quiet, 1)).size() == 1 && quiet.mined_places(at(quiet, 2)).empty());
    at(quiet, 1).doctrine.value[static_cast<size_t>(DoctrineField::Radio)] = static_cast<uint8_t>(EmconMode::Active);
    quiet.tick(1.0);
    CHECK(!quiet.mine_areas[0].only_unit && quiet.build_snapshot(Side::Blue).mines.size() == 1 && quiet.mined_places(at(quiet, 2)).size() == 1);
}

void drawn_by_hand() {
    Simulation sim;
    auto ship = unit(1, UDALOY, "BLUE", 0, -6, 15, 0);
    ship["route"] = Json::array({{{"x_nm", 0}, {"y_nm", 8}}});
    load(sim, Json::array({ship, unit(2, UDALOY, "RED", 90, 90, 0, 0)}));
    mark(sim, Side::Blue, 1, miles::at(-2, 0), miles::at(2, 0), 2000);
    CHECK(sim.mine_areas.size() == 1 && sim.mine_areas[0].by_hand && sim.build_snapshot(Side::Blue).mines.size() == 1 && sim.build_snapshot(Side::Red).mines.empty());
    const auto bytes = encode_snapshot(sim.build_snapshot(Side::Blue));
    SnapshotPacket again;
    CHECK(decode_snapshot(bytes.data(), bytes.size(), again) && again.mines[0].kind == MineMarkKind::Danger && again.mines[0].id == sim.mine_areas[0].id);
    // A ship on a route goes round it by herself.
    for (int i = 0; i < 9000 && north(at(sim, 1).lat) < 5; ++i) { sim.tick(1.0); CHECK(!gm::inside(sim.mine_areas[0].box(), geo::place(at(sim, 1)))); }
    CHECK(north(at(sim, 1).lat) >= 5 && told(sim, Side::Blue, "keeps clear of mines"));
    mark(sim, Side::Red, 3, {}, {}, 0, sim.mine_areas[0].id);
    CHECK(sim.mine_areas.size() == 1); // Not theirs.
    mark(sim, Side::Blue, 3, {}, {}, 0, sim.mine_areas[0].id);
    CHECK(sim.mine_areas.empty());
    mark(sim, Side::Blue, 1, miles::at(0, 0), miles::at(0, 0), 500);
    CHECK(sim.mine_areas.empty() && told(sim, Side::Blue, "cannot mark"));
    // By hand a ship goes where she is told, with a warning.
    Simulation by_hand;
    load(by_hand, Json::array({unit(1, UDALOY, "BLUE", 0, -3, 15, 0)}));
    mark(by_hand, Side::Blue, 1, miles::at(-2, 0), miles::at(2, 0), 2000);
    at(by_hand, 1).ordered_speed_kts = 15.0;
    bool within = false;
    for (int i = 0; i < 1500; ++i) { by_hand.tick(1.0); within |= gm::inside(by_hand.mine_areas[0].box(), geo::place(at(by_hand, 1))); }
    CHECK(within && told(by_hand, Side::Blue, "mines ahead"));
}

// Through the field by the passage with its bend, without a scratch, whoever steers.
void passages() {
    const Json way{{"points", Json::array({{{"x_nm", 1}, {"y_nm", -2}}, {{"x_nm", 1}, {"y_nm", 0}}, {{"x_nm", 1.5}, {"y_nm", 2}}})}};
    for (const bool computer : {true, false}) {
        Simulation sim;
        auto ship = unit(1, UDALOY, "RED", -3, -6, 12, 0);
        if (computer) ship["computer"] = true;
        ship["route"] = Json::array({{{"x_nm", 0}, {"y_nm", 8}}});
        load(sim, Json::array({ship, unit(2, UDALOY, "BLUE", 90, 90, 0, 0)}), Json::array({line(MK6, 15, 8, 50, Json::array({way}))}));
        CHECK(sim.mine_lanes.size() == 1 && sim.mine_lanes[0].no_mines && sim.build_snapshot(Side::Red).mines.size() == 3 && sim.build_snapshot(Side::Blue).mines.empty());
        bool within = false;
        for (int i = 0; i < 9000 && north(at(sim, 1).lat) < 6; ++i) {
            sim.tick(1.0);
            if (!gm::inside(sim.minefields[0], geo::place(at(sim, 1)))) continue;
            within = true;
            CHECK(gm::inside(sim.mine_lanes[0], geo::place(at(sim, 1))));
        }
        CHECK(within && north(at(sim, 1).lat) >= 6 && count(sim, "MINE HIT") + count(sim, "MINE MISS") == 0);
    }
}

// One sweeper, a lane across a field of moored mines: out with the wire, four passes, in with it, and the lane is open.
void sweeping_with_a_wire() {
    for (int seed = 1; seed <= 20; ++seed) {
        Simulation sim;
        load(sim, Json::array({unit(seed, AVENGER, "BLUE", 0, -4, 10, 0)}), Json::array({line(M08, 3, 1, 1000)}), seed);
        const auto id = static_cast<uint32_t>(seed);
        sweep(sim, Side::Blue, id, gm::WIRE, 3, miles::at(0, -2), miles::at(0, 2));
        CHECK(at(sim, id).sweeping.phase == SweepPhase::Going && sim.mine_lanes.size() == 1 && !sim.mine_lanes[0].open);
        bool streamed = false; double fastest = 0.0, farthest = 0.0;
        while (at(sim, id).sweeping.phase != SweepPhase::None && sim.sim_time < 40000) {
            sim.tick(1.0);
            const auto& e = at(sim, id);
            if (e.sweeping.phase == SweepPhase::Streaming) { streamed = true; CHECK(e.speed_kts <= 5.5); }
            if (e.sweeping.phase == SweepPhase::Running) { fastest = std::max(fastest, e.speed_kts); if (std::abs(north(e.lat)) < 1.0) farthest = std::max(farthest, std::abs(east(e.lon))); }
        }
        if (count(sim, "MINE HIT")) { CHECK(seed < 20); continue; } // It is a risky trade.
        CHECK(streamed && fastest > 10 && fastest <= 14.1 && farthest < 0.12);
        CHECK(sim.mine_lanes[0].open && sim.mine_lanes[0].passes[gm::WIRE] == 3.0 && sim.sim_time > 2 * 3600 + 2 * 1440);
        CHECK(told(sim, Side::Blue, "mines cut") && told(sim, Side::Blue, "counts as safe") && sim.mine_areas.size() == 1 && !told(sim, Side::Red, "mine"));
        CHECK(about(sim.lane_share(sim.minefields[0], 0, miles::at(0, 0)), 0.35) && sim.lane_share(sim.minefields[0], 0, miles::at(1, 0)) == 1.0);
        const auto picture = sim.build_snapshot(Side::Blue);
        CHECK(picture.mines.size() == 2 && picture.mines[1].kind == MineMarkKind::Lane && picture.mines[1].open && picture.mines[1].passes == 3);
        return;
    }
}

void orders_and_limits() {
    Simulation sim;
    load(sim, Json::array({unit(1, NATYA, "RED", 0, -3, 10, 0), unit(2, UDALOY, "RED", 5, 0, 10, 0), unit(3, NATYA, "RED", 9, 0, 10, 0)}));
    sweep(sim, Side::Red, 2, gm::WIRE, 1, miles::at(0, -2), miles::at(0, 2));
    CHECK(at(sim, 2).sweeping.phase == SweepPhase::None && told(sim, Side::Red, "no such gear"));
    sweep(sim, Side::Red, 1, gm::HUNT, 1, miles::at(0, -2), miles::at(0, 2));
    CHECK(at(sim, 1).sweeping.phase == SweepPhase::None);
    sweep(sim, Side::Red, 1, gm::WIRE, 1, miles::at(0, -2), miles::at(0, -1.95));
    CHECK(told(sim, Side::Red, "too short"));
    sweep(sim, Side::Red, 1, gm::INFLUENCE_SWEEPS, 1, miles::at(0, -2), miles::at(0, 2));
    sweep(sim, Side::Red, 3, gm::INFLUENCE_SWEEPS, 1, miles::at(0.05, 2), miles::at(0, -2.05)); // The same lane, from the other end.
    CHECK(sim.mine_lanes.size() == 1 && at(sim, 3).sweeping.lane == at(sim, 1).sweeping.lane);
    while (at(sim, 1).sweeping.phase != SweepPhase::Running && sim.sim_time < 9000) sim.tick(1.0);
    for (int i = 0; i < 400; ++i) sim.tick(1.0);
    CHECK(at(sim, 1).sweeping.gear_out() && at(sim, 1).speed_kts <= 7.1);
    // A new course: the gear stays out, and holds her back until it is aboard.
    CommandPacket turn{}; turn.controlled_id = 1; turn.new_course = 1; turn.target_heading_deg = 270; turn.target_speed_kts = 17;
    CHECK(sim.queue_command(Side::Red, turn));
    for (int i = 0; i < 300; ++i) sim.tick(1.0);
    CHECK(at(sim, 1).sweeping.phase == SweepPhase::Towing && at(sim, 1).speed_kts <= 7.1 && told(sim, Side::Red, "still out"));
    CommandPacket stop{}; stop.controlled_id = 1; stop.sweep_mines = 2;
    CHECK(sim.queue_command(Side::Red, stop));
    sim.tick(1.0);
    CHECK(at(sim, 1).sweeping.phase == SweepPhase::Recovering);
    const double took = work(sim, 1, 9000);
    CHECK(took >= 1799 && took < 2300 && at(sim, 1).sweeping.phase == SweepPhase::None && told(sim, Side::Red, "gear aboard"));
    work(sim, 3, 20000);
    CHECK(sim.mine_lanes[0].open && sim.mine_lanes[0].passes[gm::INFLUENCE_SWEEPS] == 1.0); // Her own run was broken off.
    // Not in a rough sea.
    Simulation rough;
    load(rough, Json::array({unit(1, NATYA, "RED", 0, -3, 5, 0)}), Json::array(), 7, 6);
    sweep(rough, Side::Red, 1, gm::WIRE, 1, miles::at(0, -2), miles::at(0, 2));
    CHECK(told(rough, Side::Red, "too rough"));
}

// The hunter finds every mine of her lane, one after another, and is not in danger from them herself.
void hunting() {
    Simulation sim;
    load(sim, Json::array({unit(1, AVENGER, "BLUE", 0, -2, 5, 0)}), Json::array({line(AMD, 3, 2, 100)}));
    sweep(sim, Side::Blue, 1, gm::HUNT, 5, miles::at(0, -1), miles::at(0, 1));
    const double took = work(sim, 1, 60 * 3600.0);
    CHECK(count(sim, "MINE HIT") + count(sim, "MINE MISS") == 0 && at(sim, 1).sweeping.phase == SweepPhase::None);
    CHECK(count(sim, "has destroyed a mine") == 4 && took > 4 * 1800 && took < 4 * 10800 + 3600); // Two in each line in 200 yards.
    CHECK(sim.minefields[0].mines_left() == sim.minefields[0].mines_laid() - 4 && sim.mine_lanes[0].open && sim.mine_areas.size() == 1);
    CHECK(sim.lane_share(sim.minefields[0], 0, miles::at(0, 0)) == 0.0 && sim.lane_share(sim.minefields[0], 1, miles::at(0, 0)) == 0.0);
    // Ships of her side now take it.
    auto follows = at(sim, 1);
    follows.route.clear(); follows.route.push_back({miles::at(0, 9).lon, miles::at(0, 9).lat, {}});
    follows.lon = miles::at(0.3, -6).lon; follows.lat = miles::at(0.3, -6).lat;
    CHECK(sim.course_clear_of_mines(follows, 0.0).turns);
}

void from_the_air() {
    Simulation sim;
    auto helicopter = unit(1, DRAGON, "BLUE", 0, -5, 100, 0);
    helicopter["altitude_m"] = 60;
    load(sim, Json::array({helicopter, unit(2, AVENGER, "BLUE", 30, 0, 0, 0)}), Json::array({line(M08, 3, 1, 100)}));
    sweep(sim, Side::Blue, 1, gm::INFLUENCE_SWEEPS, 2, miles::at(0, -2), miles::at(0, 2));
    CHECK(at(sim, 1).sweeping.phase == SweepPhase::None); // Only one at a time.
    sweep(sim, Side::Blue, 1, gm::WIRE, 4, miles::at(0, -2), miles::at(0, 2));
    double fastest = 0.0;
    while (at(sim, 1).sweeping.phase != SweepPhase::None && sim.sim_time < 20000) { sim.tick(1.0); if (at(sim, 1).sweeping.phase == SweepPhase::Running && std::abs(north(at(sim, 1).lat)) < 1.5) fastest = std::max(fastest, at(sim, 1).speed_kts); }
    CHECK(at(sim, 1).alive && sim.mine_lanes[0].open && sim.mine_lanes[0].passes[gm::WIRE] == 2.0 && fastest > 15 && fastest <= 21 && sim.sim_time < 3 * 3600);
    CHECK(count(sim, "MINE HIT") + count(sim, "MINE MISS") == 0);
}

void repeatable() {
    uint64_t first = 0;
    std::vector<std::string> log;
    for (int game = 0; game < 2; ++game) {
        Simulation sim;
        load(sim, Json::array({unit(1, AVENGER, "BLUE", 0, -3, 10, 0)}), Json::array({line(AMD, 2, 2, 300)}));
        sweep(sim, Side::Blue, 1, gm::HUNT, 1, miles::at(0, -1), miles::at(0, 1));
        for (int i = 0; i < 9000; ++i) sim.tick(1.0);
        const auto digest = GameJournal::digest(sim);
        if (game) CHECK(digest == first && log == std::vector<std::string>(sim.event_log.begin(), sim.event_log.end()));
        first = digest; log.assign(sim.event_log.begin(), sim.event_log.end());
    }
}
}

int main() {
    the_rules(); lanes(); bad_data();
    after_a_hit(); drawn_by_hand(); passages(); sweeping_with_a_wire(); orders_and_limits(); hunting(); from_the_air(); repeatable();
    std::puts("minesweeping: all checks passed");
}
