// GR-074: lookouts who see the track of an unguided torpedo.
#include "miles.hpp"
#include "sim_core.hpp"
#include "doctrine/commander.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
namespace wake = game_torpedo_wake;
using Json = nlohmann::json;
const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);

int id_of(const char* file) { Json r; std::ifstream(root / "database" / "ships" / (std::string(file) + ".json")) >> r; return r.at("ship_id"); }
Json unit(int id, const char* ship, const char* side, double x, double y, double course, double speed) {
    return {{"unit_id", id}, {"ship_id", id_of(ship)}, {"name", std::string(side) + std::to_string(id)}, {"side", side},
            {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", course}, {"speed_kts", speed}}}};
}
Json side(const char* id, const char* other, bool evade) {
    return {{"id", id}, {"relations", {{other, "hostile"}}}, {"rules_of_engagement", {{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"self_defense", "hold"}, {"evade", evade}, {"auto_guns", false}, {"return_fire", false}}}};
}
void load(Simulation& sim, const char* start, bool evade = true) {
    const Json file{{"schema_version", "1.1"}, {"scenario", {{"id", "t"}, {"title", "T"}}}, {"environment", {{"sea_state", 1}}}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}},
        {"time", {{"start_time_utc", start}}}, {"sides", Json::array({side("BLUE", "RED", evade), side("RED", "BLUE", evade)})},
        {"units", Json::array({unit(1, "takao_1942", "BLUE", 0, 0, 0, 20), unit(2, "fletcher_1942", "RED", 20, 0, 0, 0)})}};
    sim.use_seed(1);
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
constexpr const char* DAY = "1942-06-15T14:00:00Z";
constexpr const char* NIGHT = "1942-06-15T02:00:00Z";
Entity spread(wake::Wake seen, double x, Side from = Side::Red) {
    Entity t{};
    t.id = 9000; t.is_missile = true; t.side = from; t.missile_launcher_id = 2; t.speed_kts = 45; t.fuel_remaining_nm = 9; t.missile_damage_dp = 5;
    to_east(t.lon) = x; t.heading_deg = 270.0; t.missile_distance_travelled_nm = 1.0;
    t.munition.kind = Munition::Torpedo; t.munition.straight = true; t.munition.spread = 4; t.munition.wake = seen;
    return t;
}
const TrackState& shown(const SnapshotPacket& view) {
    for (int i = 0; i < view.track_count; ++i) if (view.tracks[i].solution == ContactSolution::Exact) return view.tracks[i];
    CHECK(false); std::abort();
}
void figures() {
    CHECK(std::abs(wake::range_nm(wake::Wake::Visible, 100, 1) * 2025.4 - 2000.0) < 1.0);
    CHECK(wake::range_nm(wake::Wake::None, 100, 0) == 0.0 && wake::range_nm(wake::Wake::Visible, 100, 6) == 0.0);
    CHECK(wake::range_nm(wake::Wake::Faint, 100, 1) == 0.25 * wake::range_nm(wake::Wake::Visible, 100, 1));
    CHECK(wake::range_nm(wake::Wake::Visible, 20, 1) < wake::range_nm(wake::Wake::Visible, 40, 1) && wake::range_nm(wake::Wake::Visible, 60, 4) < wake::range_nm(wake::Wake::Visible, 60, 3));
    CHECK(wake::comb(10, 270) == 270.0 || wake::comb(10, 270) == 90.0);
    CHECK(wake::comb(80, 270) == 90.0 && wake::comb(280, 270) == 270.0 && wake::comb(350, 0) == 0.0);
}
// How far away the spread is when the ship first sees it; negative when she never does.
double seen_at(Simulation& sim, wake::Wake kind, Side from = Side::Red) {
    Entity t = spread(kind, 2.0, from);
    for (; east(t.lon) > 0.02; to_east(t.lon) -= 0.01) {
        sim.look_for_wake(t);
        if (sim.entities[0].wake_until_sec >= sim.sim_time) return east(t.lon);
    }
    return -1.0;
}
void sightings() {
    { Simulation sim; miles::map = {}; load(sim, DAY); const double d = seen_at(sim, wake::Wake::Visible); CHECK(d > 0.45 && d <= wake::CLEAR_NM); 
      const auto view = sim.build_snapshot(Side::Blue);
      CHECK(shown(view).wake_warning && std::abs(shown(view).wake_bearing_deg - 90.0) <= 5.1 && std::abs(shown(view).wake_track_deg - 270.0) <= 5.1);
      const auto& events = sim.events_for_side(Side::Blue);
      CHECK(events.size() == 1 && events.back().text.find("TORPEDO WAKE: [BLUE] BLUE1 sights torpedo tracks, bearing 0") != std::string::npos);
      CHECK(sim.blue_contacts.empty()); // A warning, and no contact.
      CHECK(sim.events_for_side(Side::Red).empty()); }
    { Simulation sim; miles::map = {}; load(sim, NIGHT); const double d = seen_at(sim, wake::Wake::Visible); CHECK(d > 0.05 && d < 0.85); }
    { Simulation sim; miles::map = {}; load(sim, DAY); const double d = seen_at(sim, wake::Wake::Faint); CHECK(d > 0.1 && d < 0.26); }
    { Simulation sim; miles::map = {}; load(sim, DAY); CHECK(seen_at(sim, wake::Wake::None) < 0.0); }
    { Simulation sim; miles::map = {}; load(sim, DAY); CHECK(seen_at(sim, wake::Wake::Visible, Side::Blue) < 0.0); }           // They know of their own.
    { Simulation sim; miles::map = {}; load(sim, DAY); Entity t = spread(wake::Wake::Visible, -0.2); sim.look_for_wake(t); CHECK(sim.entities[0].wake_until_sec < 0.0); } // It has passed.
}
void captains() {
    // A ship combs the tracks, unless her side says not to evade.
    for (const bool evade : {true, false}) {
        Simulation sim; miles::map = {}; load(sim, DAY, evade);
        CHECK(seen_at(sim, wake::Wake::Visible) > 0.0);
        ComputerCommander captain;
        double course = -1.0;
        for (const auto& order : captain.protect(sim.build_snapshot(Side::Blue))) if (order.new_course) course = order.target_heading_deg;
        if (evade) CHECK(std::min(std::abs(course - 90.0), std::abs(course - 270.0)) <= 5.1);
        else CHECK(course < 0.0);
        const auto notices = captain.take_notices();
        CHECK(notices.size() == (evade ? 1u : 0u) && (!evade || notices[0].find("combs torpedo tracks") != std::string::npos));
    }
}
void records() {
    // Only torpedoes that say so leave a track; no homing torpedo does.
    int visible = 0, faint = 0;
    for (const auto& file : std::filesystem::directory_iterator(root / "database" / "weapons")) {
        Json r; std::ifstream(file.path()) >> r;
        if (!r.contains("game_attributes") || !r["game_attributes"].is_object() || !r["game_attributes"].contains("wake")) continue;
        CHECK(r["game_attributes"]["fire_control"]["terminal_seeker"] == Json::array({"none"}));
        (r["game_attributes"]["wake"] == "faint" ? faint : visible)++;
    }
    CHECK(visible >= 10 && faint >= 1); // The catalogue may grow; every recorded wake must still be unguided.
}
} // namespace

int main() {
    figures(); sightings(); captains(); records();
    std::puts("torpedo wake tests passed");
}
