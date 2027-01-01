// GR-127: missiles of ships against aircraft and missiles: the chance to hit, and how long a ship needs to fire the first.
// And missiles against ships that are steered, or follow a laser or heat.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int PERRY = 1769, BURKE = 999000244, SLAVA = 593, ORION = 149;
bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

// Sums that can be checked by hand against the rulebook's and the Jumpstart's worked examples.
void chances() {
    namespace air = game_air_combat;
    std::string problem;
    const auto s = air::load(root, problem);
    CHECK(problem.empty());
    air::Shot shot; shot.from_surface = true; shot.combat_generation = 4; shot.range_nm = 20.0; shot.low_capability = 0;
    air::Target kitchen; kitchen.missile = true; kitchen.speed_kts = 2003.0;
    shot.rating = 2.0;
    CHECK(near(s.chance(shot, kitchen), 0.35));
    air::Target malakhit; malakhit.missile = true; malakhit.speed_kts = 540.0;
    shot.rating = 2.5;
    CHECK(near(s.chance(shot, malakhit), 0.60));
    air::Target harpoon = malakhit; harpoon.size = 3; harpoon.low = true; shot.low_capability = 1;
    CHECK(near(s.chance(shot, harpoon), 0.30));
    // Each of the rest by itself.
    const auto with = [&](auto change) { auto other = shot; change(other); return s.sum(other, malakhit) - s.sum(shot, malakhit); };
    CHECK(near(with([](auto& o) { o.combat_generation = 1; }), -1.5) && near(with([](auto& o) { o.combat_generation = 5; }), 0.5));
    CHECK(near(with([](auto& o) { o.combat_generation = 5; o.automatic = true; }), 1.0) && near(with([](auto& o) { o.combat_generation = 0; }), -0.5));
    CHECK(near(with([](auto& o) { o.range_nm = 70.0; }), -1.0) && near(with([](auto& o) { o.bearing_shift_deg = 30.0; }), -2.0) && near(with([](auto& o) { o.bearing_shift_deg = 90.0; }), -4.0));
    CHECK(near(with([](auto& o) { o.radar_generation = 6; }), 0.0)); // That is for fighters.
}

void reaction() {
    std::string problem;
    const auto r = fire_control_settings::load(root, problem).reaction;
    CHECK(problem.empty() && near(r.seconds(1, false, 0.5), 240.0) && near(r.seconds(4, false, 0.5), 60.0) && near(r.seconds(5, true, 0.5), 0.0));
    CHECK(near(r.seconds(4, false, 0.0), 180.0) && near(r.seconds(4, false, 1.0), 0.0) && near(r.seconds(5, true, 1.0), 0.0));
    for (int g = 1; g < 6; ++g) for (double luck = 0.0; luck <= 1.0; luck += 0.1) CHECK(r.seconds(g, false, luck) >= r.seconds(g + 1, false, luck));
}

Json ship(int id, int record, const char* side, double x, double y) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side},
        {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", 0}, {"speed_kts", 10}}}};
}
void load(Simulation& sim, Json units, const char* air = "hold") {
    miles::map = {};
    const Json rules{{"weapons_air", air}, {"weapons_surface", "hold"}, {"weapons_subsurface", "hold"}, {"self_defense", "free"}, {"radar", "active"}};
    const Json file{{"schema_version", "1.1"}, {"time", {{"start_time_utc", "2026-06-09T12:00:00Z"}}}, {"environment", {{"sea_state", 1}, {"game_surface_horizon_scale_nm", 8.8}}},
        {"units", std::move(units)}, {"sides", Json::array({
            {{"id", "BLUE"}, {"relations", {{"RED", "hostile"}}}, {"rules_of_engagement", rules}}, {{"id", "RED"}, {"relations", {{"BLUE", "hostile"}}}, {"rules_of_engagement", rules}}})}};
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity& at(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }

// Near enough for any ship's missiles, so that only her combat system decides: seconds from the first plot of an aircraft
// to the first missile fired at it. None is fired before the system is ready.
double first_shot(int record, int aircraft_id) {
    Simulation sim;
    Json plane = ship(aircraft_id, ORION, "RED", 14, 0);
    plane["navigation"] = {{"heading_deg", 270}, {"speed_kts", 200}};
    plane["altitude_m"] = 3000.0;
    load(sim, Json::array({ship(1, record, "BLUE", 0, 0), plane}), "free");
    const auto& own = at(sim, 1);
    for (int i = 0; i < 400; ++i) {
        double wait = 0.0;
        for (const auto& w : own.weapon_inventory) if (w.surface_to_air) wait = std::max(wait, sim.reaction_left_sec(own, static_cast<uint32_t>(aircraft_id), w));
        sim.tick(1.0);
        for (const auto& e : sim.entities) if (e.is_missile && e.side == Side::Blue) {
            CHECK(wait <= 1.0 && e.munition.from_surface && e.munition.bearing_shift_deg < 20.0);
            return sim.sim_time - sim.blue_contacts.at(static_cast<uint32_t>(aircraft_id)).created_sec;
        }
    }
    CHECK(false);
    return 0.0;
}
void waits() {
    double perry = 0.0, burke = 0.0;
    for (int id = 10; id < 15; ++id) { perry += first_shot(PERRY, id); burke += first_shot(BURKE, id); }
    std::printf("first shot after %.0f s (generation 4), %.0f s (Aegis)\n", perry / 5, burke / 5);
    CHECK(burke + 5 * 20.0 < perry && perry < 5 * 150.0);

    Simulation sim;
    load(sim, Json::array({ship(1, PERRY, "BLUE", 0, 0), ship(2, SLAVA, "RED", 20, 0)}));
    auto& target = at(sim, 2);
    const auto shift = [&] { return Simulation::bearing_shift_deg(at(sim, 1), geo::place(target), target.heading_deg, target.speed_kts); };
    target.speed_kts = 600.0; target.heading_deg = 270.0;
    CHECK(shift() < 1.0);
    target.heading_deg = 0.0; // Straight across: 10 miles to the side in three minutes, 20 miles off.
    target.speed_kts = 200.0;
    CHECK(std::abs(shift() - 10.0 / 20.0 * 57.3) < 1.0);
    target.speed_kts = 2000.0;
    CHECK(std::abs(shift() - 90.0) < 1.0);
    target.heading_deg = 260.0; // On its way to a ship three miles beside: still easy.
    CHECK(shift() < 15.0);
}

// W27: how many of a thousand get home.
void steered() {
    Simulation sim;
    load(sim, Json::array({ship(1, PERRY, "BLUE", 0, 0), ship(2, SLAVA, "RED", 20, 0)}));
    auto& own = at(sim, 1);
    const auto hits = [&](bool heat, int generation, bool flares) {
        int count = 0;
        own.chaff_timer_sec = flares ? 20.0 : 0.0;
        for (uint32_t i = 0; i < 1000; ++i) {
            Entity m{}; m.id = 5000 + i; m.is_missile = true; m.missile_guidance = MissileGuidance::Direct;
            m.munition.kind = Munition::AntiShip; m.munition.infrared = heat; m.munition.guidance_generation = generation;
            count += sim.missile_hits(m, own);
        }
        return count;
    };
    CHECK(std::abs(hits(false, 1, false) - 650) < 50 && std::abs(hits(false, 4, false) - 850) < 50);
    CHECK(std::abs(hits(false, 1, true) - 650) < 50);                 // Chaff and flares do nothing to a man with a stick,
    CHECK(hits(true, 2, true) + 200 < hits(true, 2, false));          // but they draw a seeker of heat.
    Entity m{}; m.id = 9000; m.is_missile = m.alive = true; m.missile_guidance = MissileGuidance::Direct;
    sim.fly_past(m, own);
    CHECK(!m.alive); // It has nothing to search with.
}
}

int main() {
    chances();
    reaction();
    waits();
    steered();
    std::puts("air defence: ok");
}
