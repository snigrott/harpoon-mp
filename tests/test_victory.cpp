// GR-112: when a game is over and who has won.
#include "miles.hpp"
#include "game_victory.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

int main() {
    namespace v = game_victory;
    using naming::UnitType;
    const auto objective = [](Side side, const char* text) { return v::read_objective(nlohmann::json::parse(text), side); };
    std::vector<v::Unit> units{{1, Side::Blue, "Hood", "Hood", UnitType::Battleship, 60}, {2, Side::Blue, "Base", "Base", UnitType::Base, 50}, {3, Side::Red, "Bismarck", "Bismarck", UnitType::Battleship, 60},
        {4, Side::Red, "Eugen", "Hipper", UnitType::Cruiser, 40}, {5, Side::Neutral, "Ferry", "Ferry", UnitType::Merchant, 10}};
    { // Nothing to win.
        v::Rules none;
        CHECK(!none.any());
    }
    { // The time limit and points. The neutral counts for nobody.
        v::Rules rules{3600.0, {}};
        auto now = units;
        CHECK(!v::judge(rules, now, 3599.0, {}));
        auto r = v::judge(rules, now, 3600.0, {});
        CHECK(r && !r->winner && r->losses.empty() && v::headline(*r) == "A draw");
        now[3].alive = now[4].alive = false;
        r = v::judge(rules, now, 3600.0, {});
        CHECK(r && r->winner == Side::Blue && r->clear && r->points[size_t(Side::Blue)] == 40 && r->points[size_t(Side::Red)] == 0 && r->losses.size() == 2);
        now[0].alive = false; now[1].alive = false; now[0].points = 0; // 50 to 40.
        r = v::judge(rules, now, 3600.0, {});
        CHECK(r && r->winner == Side::Red && !r->clear && v::headline(*r) == "RED wins narrowly");
        now[1].points = 42;
        CHECK(!v::judge(rules, now, 3600.0, {})->winner); // Within a tenth.
    }
    { // Sink Bismarck, or keep her until the end.
        v::Rules rules{3600.0, {objective(Side::Blue, R"({"type":"destroy","units":[3],"decides":true})"), objective(Side::Red, R"({"type":"protect","units":[3],"decides":true})")}};
        auto now = units;
        now[0].alive = false; now[2].alive = true;
        units.push_back({6, Side::Blue, "Prince", "KGV", UnitType::Battleship, 60});
        now.push_back(units.back());
        CHECK(!v::judge(rules, now, 100.0, {0, 0})); // Protecting is not done before the end.
        auto late = rules;
        auto r = v::judge(late, now, 3600.0, {0, 0});
        CHECK(r && r->winner == Side::Red && r->reason.starts_with("RED has done"));
        now[2].alive = false;
        r = v::judge(rules, now, 200.0, {0, 0});
        CHECK(r && r->winner == Side::Blue && r->objectives[0].second && !r->objectives[1].second);
        const auto told = v::to_json(*r, {{3, "Bismarck"}});
        CHECK(told["winner"] == "BLUE" && told["objectives"][0]["text"] == "Destroy Bismarck" && told["losses"].size() == 2);
    }
    { // A place that was reached stays reached; one of two is enough.
        v::Rules rules{0.0, {objective(Side::Red, R"({"type":"reach","units":[3,4],"count":1,"points":30,"place":{"latitude":60,"longitude":-30,"radius_nm":5}})")}};
        CHECK(!v::judge(rules, units, 10.0, {0}) && !v::judge(rules, units, 20.0, {1}) && rules.objectives[0].done_sec == 20.0 && !v::judge(rules, units, 30.0, {0}));
        auto now = units;
        for (auto& u : now) if (u.side == Side::Blue && u.type != UnitType::Base) u.alive = false; // Only a base is left.
        const auto r = v::judge(rules, now, 40.0, {0});
        CHECK(r && r->winner == Side::Red && r->points[size_t(Side::Red)] == 60 + 60 + 30 && r->reason.starts_with("BLUE has no"));
        CHECK(v::describe(rules.objectives[0], {{3, "Bismarck"}, {4, "Eugen"}}) == "Bring 1 of Bismarck, Eugen to within 5 nm of 60.0N 30.0W");
    }
    for (const char* wrong : {R"({"type":"win","units":[1]})", R"({"type":"destroy","units":[]})", R"({"type":"destroy","units":[1],"count":2})", R"({"type":"reach","units":[1]})"}) {
        bool refused = false;
        try { objective(Side::Blue, wrong); } catch (const std::exception&) { refused = true; }
        CHECK(refused);
    }
    // In the simulation.
    const std::filesystem::path root = HARPOON_SOURCE_DIR;
    auto file = nlohmann::json::parse(std::ifstream(root / "scenarios/tutorial_1_ships.json"));
    {
        Simulation sim; miles::map = {};
        CHECK(miles::load_json(sim, file, root) && sim.victory.any() && sim.roster.size() == 5);
        for (int i = 0; i < 20; ++i) sim.tick(0.5);
        CHECK(!sim.outcome);
        for (Entity& e : sim.entities) if (e.side == Side::Red && !e.is_missile) sim.sink(e, "test");
        for (int i = 0; i < 4; ++i) sim.tick(0.5);
        CHECK(sim.outcome && sim.outcome->winner == Side::Blue && sim.outcome->points[size_t(Side::Blue)] == 25);
    }
    {
        auto timed = file;
        timed["time"]["duration_min"] = 1; timed["units"][1]["points"] = 7;
        Simulation sim; miles::map = {};
        CHECK(miles::load_json(sim, timed, root) && sim.roster[1].points == 7);
        for (int i = 0; i < 118; ++i) sim.tick(0.5);
        CHECK(!sim.outcome);
        for (int i = 0; i < 4; ++i) sim.tick(0.5);
        CHECK(sim.outcome && !sim.outcome->winner && sim.outcome->reason == "the time is up");
        auto wrong = file;
        wrong["sides"][0]["objectives"][0]["units"] = {1}; // Its own ship.
        Simulation refused;
        CHECK(!miles::load_json(refused, wrong, root));
        // To protect or bring in: neutral ships too, but never the enemy's.
        for (const auto& [unit, good] : {std::pair{1, true}, std::pair{11, true}, std::pair{2, false}}) {
            auto guarded = file;
            guarded["sides"][0]["objectives"][0] = {{"type", "protect"}, {"units", {unit}}};
            Simulation game;
            CHECK(miles::load_json(game, guarded, root) == good);
        }
    }
    std::puts("victory: ok");
}
