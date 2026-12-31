// GR-104: how a side plays, and what counts more: the scenario, the player, a mission or a unit.
#include "miles.hpp"
#include "computer_players.hpp"
#include "scenario_document.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
using Catalog = game_strategy::Catalog;
const std::filesystem::path root = HARPOON_SOURCE_DIR;

Json unit(uint32_t id, const char* side, double x) {
    return {{"unit_id", id}, {"ship_id", 1769}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", 0}}}, {"navigation", {{"heading_deg", 0}, {"speed_kts", 12}}}};
}
Json scenario() {
    return {{"schema_version", "1.1"}, {"map", {{"center_lat", 60.0}, {"center_lon", 0.0}}}, {"environment", {{"sea_state", 1}}},
        {"units", Json::array({unit(1, "BLUE", 0), unit(2, "BLUE", 5), unit(3, "RED", 100), unit(4, "NEUTRAL", 50)})}};
}
void load(Simulation& sim, const Json& file) { if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); } }
int rule(const Simulation& sim, uint32_t id, DoctrineField field) { for (const auto& e : sim.entities) if (e.id == id) return e.doctrine[field]; CHECK(false); return -1; }

void catalog() {
    const auto c = Catalog::load(root);
    CHECK(c.user_problem.empty() && c.styles.size() == 4 && c.styles[0].key == "normal" && c.style("") == &c.styles[0] && c.style("sneaky") && !c.style("reckless"));
    CHECK(c.side_rules("", true) == c.defaults); // Neutrals have none.
    const auto normal = c.side_rules("", false), sneaky = c.side_rules("sneaky", false), bold = c.side_rules("bold", false), careful = c.side_rules("conservative", false);
    // Nobody has to set anything first: all of them defend themselves and fight known enemies, and fire at nobody else.
    for (const auto& rules : {normal, sneaky, bold, careful})
        for (const auto field : {DoctrineField::WeaponsAir, DoctrineField::WeaponsSurface, DoctrineField::WeaponsSubsurface})
            CHECK(rules[field] == static_cast<uint8_t>(WeaponControlStatus::Tight) && rules[DoctrineField::ReturnFire] && rules[DoctrineField::Evade] && rules[DoctrineField::SelfDefense]);
    CHECK(!(normal == sneaky) && !(normal == bold) && !(normal == careful) && !(sneaky == careful));
    CHECK(normal[DoctrineField::AnswerCalls] == 0 && sneaky[DoctrineField::AnswerCalls] == 2 && careful[DoctrineField::AnswerCalls] == 1);
    CHECK(bold[DoctrineField::WithdrawBelow] < normal[DoctrineField::WithdrawBelow] && normal[DoctrineField::WithdrawBelow] < careful[DoctrineField::WithdrawBelow]);
    CHECK(bold[DoctrineField::RangeSurface] > normal[DoctrineField::RangeSurface] && careful[DoctrineField::RangeSurface] < normal[DoctrineField::RangeSurface]);
    CHECK(sneaky[DoctrineField::HideAmongMerchants] && !normal[DoctrineField::HideAmongMerchants]);
}

void order_of_precedence() {
    const auto c = Catalog::load(root);
    Simulation sim; miles::map = {};
    load(sim, scenario());
    CHECK(sim.play_styles[Side::Blue] == "Normal" && sim.play_styles[Side::Red] == "Normal" && sim.play_styles[Side::Neutral].empty());
    CHECK(rule(sim, 1, DoctrineField::WeaponsSurface) == 1 && rule(sim, 4, DoctrineField::WeaponsSurface) == 0);
    // The scenario's own style, its rules over it, and a unit's over those.
    auto file = scenario();
    file["sides"] = Json::array({{{"id", "BLUE"}, {"play_style", "bold"}, {"rules_of_engagement", {{"withdraw_below", 30}, {"weapons_air", "hold"}}}}});
    file["units"][1]["rules_of_engagement"] = {{"withdraw_below", 90}};
    load(sim, file);
    CHECK(sim.play_styles[Side::Blue] == "Bold" && rule(sim, 1, DoctrineField::Aggressiveness) == 2 && rule(sim, 1, DoctrineField::WithdrawBelow) == 30 && rule(sim, 1, DoctrineField::WeaponsAir) == 0);
    CHECK(rule(sim, 2, DoctrineField::WithdrawBelow) == 90 && rule(sim, 3, DoctrineField::Aggressiveness) == 1);
    // A player who chooses what the scenario says changes nothing; another style counts more than the side's rules, not than a unit's.
    auto same = file;
    c.choose_style(same, "BLUE", "bold"); c.choose_style(same, "RED", ""); c.choose_style(same, "RED", "normal");
    CHECK(same == file);
    c.choose_style(file, "BLUE", "conservative"); c.choose_style(file, "RED", "sneaky");
    load(sim, file);
    CHECK(sim.play_styles[Side::Blue] == "Conservative" && sim.play_styles[Side::Red] == "Sneaky");
    CHECK(rule(sim, 1, DoctrineField::WithdrawBelow) == 60 && rule(sim, 1, DoctrineField::WeaponsAir) == 1 && rule(sim, 2, DoctrineField::WithdrawBelow) == 90 && rule(sim, 3, DoctrineField::AnswerCalls) == 2);
    // Back to normal over a scenario that says otherwise.
    auto back = file; c.choose_style(back, "RED", "normal"); load(sim, back);
    CHECK(sim.play_styles[Side::Red] == "Normal" && rule(sim, 3, DoctrineField::AnswerCalls) == 0);
    for (const auto& wrong : {"reckless", "Bold"}) {
        file["sides"][0]["play_style"] = wrong;
        CHECK(!miles::load_json(sim, file, root));
        bool refused = false;
        try { auto other = scenario(); c.choose_style(other, "BLUE", wrong); } catch (const std::exception&) { refused = true; }
        CHECK(refused);
    }
    // Missile defense has the words of WRA; files with the older one are still read.
    for (const auto* word : {"tight", "defensive"}) {
        file = scenario();
        file["units"][0]["rules_of_engagement"] = {{"self_defense", word}};
        load(sim, file);
        CHECK(rule(sim, 1, DoctrineField::SelfDefense) == 1 && game_doctrine::text(DoctrineField::SelfDefense, 1) == std::string("Tight"));
    }
    // The older way to let one ship hide, and to keep one from it.
    file = scenario();
    file["sides"] = Json::array({{{"id", "RED"}, {"play_style", "sneaky"}}});
    file["units"][0]["hides_in_traffic"] = true; file["units"][2]["hides_in_traffic"] = false;
    load(sim, file);
    CHECK(rule(sim, 1, DoctrineField::HideAmongMerchants) == 1 && rule(sim, 2, DoctrineField::HideAmongMerchants) == 0 && rule(sim, 3, DoctrineField::HideAmongMerchants) == 0);
}

void of_the_player() {
    const auto own = player_folder::doctrines(root);
    std::error_code ignored;
    CHECK(!std::filesystem::exists(own));
    std::filesystem::create_directories(own.parent_path());
    std::ofstream(own) << R"({"doctrines": [], "defaults": {"withdraw_below": 5, "radar": "active"},
        "play_styles": [{"key": "bold", "name": "Bolder", "rules_of_engagement": {"withdraw_below": 0}}, {"key": "mine", "name": "Mine", "rules_of_engagement": {"weapons_air": "free"}}]})";
    auto c = Catalog::load(root);
    CHECK(c.user_problem.empty() && c.styles.size() == 5 && c.style("bold")->name == "Bolder" && c.styles[2].key == "bold");
    CHECK(c.side_rules("", false)[DoctrineField::WithdrawBelow] == 5 && c.side_rules("bold", false)[DoctrineField::WithdrawBelow] == 0 && c.side_rules("mine", false)[DoctrineField::WeaponsAir] == 2);
    CHECK(c.side_rules("mine", false)[DoctrineField::Radar] == static_cast<uint8_t>(EmconMode::Active));
    c.save_user(root); // Saving a doctrine keeps them.
    CHECK(Catalog::load(root).styles.size() == 5);
    std::filesystem::remove(own, ignored);
}

// What the computer makes of each style: only to read, but none of them may stand still or break anything.
void battle(const char* red, double minutes) {
    const auto c = Catalog::load(root);
    int won = 0, lost = 0; double first = 0.0, blue_hull = 0.0, red_hull = 0.0, blue_fired = 0.0, red_fired = 0.0;
    constexpr int GAMES = 6;
    for (int game = 0; game < GAMES; ++game) {
        const auto ship = [](uint32_t id, int record, const char* side, double x, double y, double course) {
            return Json{{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", course}, {"speed_kts", 15}}}}; };
        const auto side = [](const char* id, const char* other) { return Json{{"id", id}, {"relations", {{other, "hostile"}}},
            {"doctrine", {{"strategy", "surface_patrol"}, {"point", {{"x_nm", 40}, {"y_nm", 0}}}, {"radius_nm", 45}, {"pursuit_nm", 30}}}}; };
        // The same ships on both sides: a Perry and a Krivak, and a helicopter in the air for each.
        Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 60.0}, {"center_lon", -20.0}}}, {"environment", {{"sea_state", 2}}}, {"sides", Json::array({side("BLUE", "RED"), side("RED", "BLUE")})},
            {"units", Json::array({ship(1, 1769, "BLUE", 0, 0, 90), ship(2, 1769, "BLUE", 0, 6, 90), ship(3, 1769, "RED", 80, 0, 270), ship(4, 1769, "RED", 80, 6, 270)})}};
        for (const auto& [id, name, x] : {std::tuple{5u, "BLUE", 5.0}, std::tuple{6u, "RED", 75.0}}) {
            auto air = ship(id, 7542, name, x, 3, x < 40 ? 90 : 270);
            air["operating_domain"] = "AIR"; air["altitude_m"] = 600; air["navigation"]["speed_kts"] = 90;
            file["units"].push_back(air);
        }
        c.choose_style(file, "RED", red);
        Simulation sim; miles::map = {};
        sim.use_seed(static_cast<uint64_t>(game) + 1);
        load(sim, file);
        ComputerPlayers computer(true);
        const auto rounds = [&](Side s) { int n = 0; for (const auto& e : sim.entities) if (e.side == s && !e.is_missile && !e.flight.fitted()) for (const auto& w : e.weapon_inventory) if (w.role == "anti_ship" || w.name.find("Harpoon") != std::string::npos) n += w.quantity; return n; };
        const int blue = rounds(Side::Blue), other = rounds(Side::Red);
        double shot = -1.0; int last = other;
        for (double t = 0.0; t < minutes * 60.0; t += 0.5) {
            computer.update(sim, {0, 0, 0}); sim.tick(0.5);
            if (std::getenv("SHOW") && game == 0 && rounds(Side::Red) != last) {
                last = rounds(Side::Red); double near = 1e9;
                for (const auto& e : sim.entities) for (const auto& o : sim.entities) if (e.side == Side::Red && o.side == Side::Blue && e.id < 5 && o.id < 5) near = std::min(near, geo::distance(e, o));
                std::printf("  %5.0f s: RED fires, %d left, %.1f nm apart\n", sim.sim_time, last, near);
            }
            if (shot < 0.0 && !sim.shots.empty()) shot = sim.sim_time;
        }
        const auto hull = [&](Side s) { double now = 0, most = 0; for (const auto& e : sim.entities) if (e.side == s && !e.is_missile && !e.flight.fitted()) { now += e.alive ? e.dp : 0; most += e.max_dp; } return most > 0 ? 100.0 * now / 286.0 : 0.0; };
        const double b = hull(Side::Blue), r = hull(Side::Red);
        won += r > b + 5; lost += b > r + 5; first += shot; blue_hull += b; red_hull += r; blue_fired += blue - rounds(Side::Blue); red_fired += other - rounds(Side::Red);
    }
    std::printf("RED %-12s better %d, worse %d of %d; first shot after %4.0f min, Harpoons fired BLUE %4.1f RED %4.1f, hull left BLUE %3.0f%% RED %3.0f%%\n", red, won, lost, GAMES, first / GAMES / 60.0,
        blue_fired / GAMES, red_fired / GAMES, blue_hull / GAMES, red_hull / GAMES);
}
}

int main(int argc, char** argv) {
    catalog();
    order_of_precedence();
    of_the_player();
    // By hand: how long, in minutes of game time.
    if (argc > 1) for (const char* style : {"normal", "sneaky", "bold", "conservative"}) battle(style, std::atof(argv[1]));
    std::puts("play styles: ok");
}
