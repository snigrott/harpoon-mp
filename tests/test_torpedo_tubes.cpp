// GR-114: torpedo tubes, what is in them and how they are loaded again.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using namespace game_torpedo_tubes;
constexpr int HEAVY = 1, LIGHT = 2, MISSILE = 3;

static void rules() {
    Room room;
    for (int i = 0; i < 4; ++i) room.tubes.push_back({{HEAVY, LIGHT, MISSILE}});
    Stock stock{{HEAVY, 10}, {LIGHT, 4}, {MISSILE, 1}};
    room.fill(stock);
    CHECK(room.loaded(HEAVY) == 2 && room.loaded(LIGHT) == 1 && room.loaded(MISSILE) == 1 && room.racked(HEAVY, stock) == 8 && room.racked(MISSILE, stock) == 0);
    const auto shoot = [&](int weapon) { const bool done = room.fire(weapon, stock); if (done) --stock[weapon]; return done; };
    CHECK(shoot(HEAVY) && shoot(HEAVY) && !shoot(HEAVY) && shoot(MISSILE)); // Three empty tubes, two at a time.
    room.work(0.0, stock);
    CHECK(room.next_ready_sec(HEAVY) == RELOAD_SEC && room.loaded(HEAVY) == 0);
    room.work(179.0, stock); CHECK(room.loaded(HEAVY) == 0);
    room.work(180.0, stock); CHECK(room.loaded(HEAVY) == 2);     // The third begins now, and there is no missile left for it.
    room.work(360.0, stock); CHECK(room.loaded(HEAVY) == 3 && room.next_ready_sec(HEAVY) < 0.0);
    // Four at a time.
    room.at_once = 4;
    for (int i = 0; i < 3; ++i) CHECK(shoot(HEAVY));
    CHECK(shoot(LIGHT));
    room.work(1000.0, stock); room.work(1180.0, stock);
    CHECK(room.loaded(HEAVY) == 3 && room.loaded(LIGHT) == 1);
    // A change takes three times as long, and nothing else is loaded meanwhile.
    CHECK(room.change(9, LIGHT, stock) == "has no such tube" && !room.change(0, 77, stock).empty());
    const size_t heavy = static_cast<size_t>(std::find_if(room.tubes.begin(), room.tubes.end(), [](const Tube& t) { return t.loaded == HEAVY; }) - room.tubes.begin());
    CHECK(!room.change(heavy, HEAVY, stock).empty() && !room.change(heavy, MISSILE, stock).empty() && room.change(heavy, LIGHT, stock).empty());
    CHECK(room.loaded(HEAVY) == 3); // Until the crew begins it can still be fired.
    room.work(1200.0, stock); CHECK(room.loaded(HEAVY) == 2);
    CHECK(shoot(HEAVY)); room.work(1201.0, stock); CHECK(room.next_ready_sec(HEAVY) < 0.0);
    room.work(1200.0 + CHANGE_SEC, stock);
    CHECK(room.loaded(LIGHT) == 2 && room.next_ready_sec(HEAVY) == 1200.0 + CHANGE_SEC + RELOAD_SEC);
    // The last ones.
    stock = {{HEAVY, 1}}; room.work(5000.0, stock); room.work(5200.0, stock);
    CHECK(room.loaded(LIGHT) == 0 && room.loaded(HEAVY) == 1 && room.racked(HEAVY, stock) == 0);
}

static void in_the_game() {
    const std::filesystem::path root = HARPOON_SOURCE_DIR;
    const auto boat = [](int id, int ship, const char* side, double x) {
        return nlohmann::json{{"unit_id", id}, {"ship_id", ship}, {"name", "Unit " + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", 0}}}, {"navigation", {{"heading_deg", 0.0}, {"speed_kts", 5.0}}}};
    };
    nlohmann::json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}}, {"environment", {{"sea_state", 1}}}, {"units", nlohmann::json::array({boat(1, 685, "BLUE", 0), boat(2, 999000244, "RED", 60)})}};
    Simulation sim; miles::map = {};
    CHECK(miles::load_json(sim, file, root));
    Entity& los_angeles = sim.entities[0];
    const int mk48 = 999000025;
    CHECK(los_angeles.torpedo_room.tubes.size() == 4 && los_angeles.torpedo_room.at_once == 2 && los_angeles.torpedo_room.loaded(mk48) == 4);
    auto& item = *std::find_if(los_angeles.weapon_inventory.begin(), los_angeles.weapon_inventory.end(), [&](const auto& w) { return w.catalogue_id == mk48; });
    CHECK(sim.tube_refusal(los_angeles, item).empty());
    for (int i = 0; i < 4; ++i) { CHECK(los_angeles.torpedo_room.fire(mk48, los_angeles.tube_stock())); --item.quantity; }
    sim.tick(1.0);
    CHECK(sim.tube_refusal(sim.entities[0], item).find("loaded in") != std::string::npos);
    const auto shown = sim.build_snapshot(Side::Blue);
    const auto& own = shown.tracks[0];
    CHECK(own.tube_count == 4 && own.tubes[0].loaded == 255 && own.tubes[0].next != 255 && own.tubes[0].ready_sec > 100.0f && own.tubes[3].ready_sec == 0.0f);
    for (int i = 0; i < 185; ++i) sim.tick(1.0);
    CHECK(sim.entities[0].torpedo_room.loaded(mk48) == 2);
    file["units"][0]["tubes"] = {mk48, 0};
    Simulation set; miles::map = {};
    CHECK(miles::load_json(set, file, root) && set.entities[0].torpedo_room.loaded(mk48) == 1);
    file["units"][0]["tubes"] = {1234};
    Simulation wrong;
    CHECK(!miles::load_json(wrong, file, root));
}

int main() { rules(); in_the_game(); std::puts("GR-114 torpedo tubes: ok"); }
