// GR-075: captains of ships without missiles who stand and fight, on either side.
#include "miles.hpp"
#include "sim_core.hpp"
#include "computer_players.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
namespace t = game_surface_tactics;
using t::Aggressiveness;
const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);
bool near(double course, double wanted) { return std::abs(std::remainder(course - wanted, 360.0)) < 1e-6; }

void plans() {
    const t::Ship battleship{0.0, 20.0, false, 0.85}, destroyer{0.0, 9.0, true, 0.85}, empty{0.0, 9.0, false, 0.85}, disarmed{0.0, 0.0, false, 0.85};
    CHECK(t::plan(battleship, Aggressiveness::Cautious).distance_nm == 0.0 && t::plan(disarmed, Aggressiveness::Press).distance_nm == 0.0);
    CHECK(t::plan(battleship, Aggressiveness::Normal).distance_nm == 12.0 && t::plan(battleship, Aggressiveness::Press).distance_nm == 8.0);
    CHECK(t::plan(destroyer, Aggressiveness::Normal).torpedo_run && t::plan(destroyer, Aggressiveness::Press).distance_nm == t::TORPEDO_NM);
    CHECK(!t::plan(empty, Aggressiveness::Normal).torpedo_run && t::plan(empty, Aggressiveness::Normal).distance_nm > 5.0);
    const t::Ship held{0.0, 20.0, false, 0.25};
    CHECK(t::plan(held, Aggressiveness::Normal).distance_nm == 5.0); // The rules allow no more.
    // Enemy due east. Straight in from far away, at an angle in gun range, broadside at the right distance.
    const auto plan = t::plan(battleship, Aggressiveness::Normal);
    CHECK(near(t::course(battleship, plan, 90, 80, 25.0), 80) && near(t::course(battleship, plan, 90, 90, 15.0), 50) && near(t::course(battleship, plan, 90, 90, 12.0), 0) && near(t::course(battleship, plan, 90, 90, 5.0), 335));
    const t::Ship southward{180.0, 20.0, false, 0.85}; // Keeps to her own side.
    CHECK(near(t::course(southward, plan, 90, 90, 12.0), 180) && near(t::course(southward, plan, 90, 90, 15.0), 130));
    CHECK(near(t::course(destroyer, t::plan(destroyer, Aggressiveness::Normal), 90, 90, 8.0), 90));
}

void load(Simulation& sim, const char* how, int withdraw) {
    nlohmann::json file;
    std::ifstream(root / "scenarios" / "denmark_strait_1941.json") >> file;
    for (auto& side : file["sides"]) { side["rules_of_engagement"]["aggressiveness"] = how; side["rules_of_engagement"]["withdraw_below"] = withdraw; }
    sim.use_seed(1);
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
// Nearest distance between the fleets, and the last one, when the computer fights for both.
std::pair<double, double> fought(const char* how) {
    Simulation sim; miles::map = {};
    load(sim, how, 25);
    ComputerPlayers captains(true);
    double nearest = 1e9, now = 0.0;
    for (int i = 0; i < 2400; ++i) {
        captains.update(sim, {0, 0, 0});
        sim.tick(0.5);
        now = 1e9;
        for (const auto& a : sim.entities) for (const auto& b : sim.entities)
            if (a.alive && b.alive && !a.is_missile && !b.is_missile && a.side == Side::Blue && b.side == Side::Red) now = std::min(now, geo::distance(a, b));
        nearest = std::min(nearest, now);
    }
    return {nearest, now};
}
void battles() {
    const auto cautious = fought("cautious"), normal = fought("normal"), press = fought("press_the_attack");
    std::printf("nearest and last distance: cautious %.1f %.1f, normal %.1f %.1f, press %.1f %.1f nm\n", cautious.first, cautious.second, normal.first, normal.second, press.first, press.second);
    CHECK(cautious.second > normal.second && normal.second < 16.0 && press.second < 12.0);
}
// A ship that has just been hit. What her captain orders: the course, or -1.
double after_hit(Side side, const char* how, int withdraw, double hull) {
    Simulation sim; miles::map = {};
    load(sim, how, withdraw);
    for (int i = 0; i < 400; ++i) sim.tick(0.5);
    for (auto* contacts : {&sim.blue_contacts, &sim.red_contacts}) for (auto& [id, contact] : *contacts) contact.affiliation = ContactAffiliation::Hostile;
    ComputerCommander captain;
    (void)captain.protect(sim.build_snapshot(side));
    for (int i = 0; i < 12; ++i) sim.tick(0.5);
    Entity* ship = nullptr;
    for (auto& e : sim.entities) if (e.side == side && !ship) ship = &e;
    CHECK(ship);
    ship->dp = static_cast<int>(ship->max_dp * hull) - 1;
    double course = -1.0;
    for (const auto& order : captain.protect(sim.build_snapshot(side))) if (order.controlled_id == ship->id && order.new_course) course = order.target_heading_deg;
    return course;
}
void withdrawals() {
    for (const Side side : {Side::Blue, Side::Red}) { // The same for both.
        CHECK(after_hit(side, "cautious", 25, 0.8) >= 0.0);
        CHECK(after_hit(side, "normal", 25, 0.8) < 0.0 && after_hit(side, "press_the_attack", 25, 0.5) < 0.0);
        CHECK(after_hit(side, "normal", 25, 0.2) >= 0.0 && after_hit(side, "press_the_attack", 25, 0.2) >= 0.0);
        CHECK(after_hit(side, "press_the_attack", 0, 0.1) < 0.0); // Never.
    }
}
void settings() {
    CHECK(Doctrine{}[DoctrineField::Aggressiveness] == 0); // Everybody else goes on as before.
    Doctrine d;
    CHECK(game_doctrine::read(nlohmann::json{{"aggressiveness", "press_the_attack"}}, d) == doctrine_bit(DoctrineField::Aggressiveness) && d[DoctrineField::Aggressiveness] == 2);
    CHECK(game_doctrine::write<nlohmann::json>(d, doctrine_bit(DoctrineField::Aggressiveness)).at("aggressiveness") == "press_the_attack");
}
} // namespace

int main() {
    plans(); settings(); withdrawals(); battles();
    std::puts("surface tactics tests passed");
}
