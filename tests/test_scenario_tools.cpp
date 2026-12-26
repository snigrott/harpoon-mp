// GR-038: doctrine strategies, scenario files and the document the editor works on.
#include "computer_commander.hpp"
#include "computer_players.hpp"
#include "scenario_document.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
const fs::path root = HARPOON_SOURCE_DIR;
constexpr std::array<int, 3> spectator{1, 0, 0};

const Entity& entity(const Simulation& sim, uint32_t id) {
    for (const auto& e : sim.entities) if (e.id == id) return e;
    CHECK(false); return sim.entities.front();
}
bool throws(Json object) { try { game_strategy::read(object); return false; } catch (const std::exception&) { return true; } }

Json unit(int id, int ship, const char* side, double x, double y, double course, double speed) {
    return {{"unit_id", id}, {"ship_id", ship}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"heading_deg", course}, {"speed_kts", speed}}}};
}
// Lists of one are written out: compilers disagree on what plain braces mean there.
Json scenario(Json orders, Json units) {
    const Json side{{"id", "BLUE"}, {"doctrine", orders}, {"rules_of_engagement", Json::object({{"weapons_surface", "tight"}})},
        {"relations", {{"RED", "hostile"}, {"NEUTRAL", "neutral"}}}};
    return {{"schema_version", "1.1"}, {"map", {{"center_lat", 61.0}, {"center_lon", 2.0}}}, {"environment", Json::object({{"visibility_percent", 100}})},
        {"sides", Json::array({side})},
        {"units", units}};
}
// Plays a scenario with the computer on both sides and looks at it every minute.
template<class Look> void play(const Json& file, int minutes, Look look) {
    Simulation sim;
    if (!sim.load_scenario_json(file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); CHECK(false); }
    ComputerPlayers computer(true);
    for (int step = 0; step < minutes * 240; ++step) {
        computer.update(sim, spectator);
        sim.tick(0.25);
        if (step % 240 == 239) look(sim, step / 240 + 1);
    }
}
}

int main() {
    using namespace game_strategy;
    // GR-043: who controls an unmanned vehicle.
    {
        const auto controller = [](int vehicles, int named) {
            Json units = Json::array({unit(1, 1769, "BLUE", 0, 0, 0, 10), unit(2, 1769, "BLUE", 30, 0, 0, 10), unit(3, 1769, "RED", 21, 0, 0, 10)});
            for (int i = 0; i < vehicles; ++i) {
                units.push_back(unit(10 + i, 999000096, "BLUE", 20, i, 0, 80));
                if (named) units.back()["controller_id"] = named;
            }
            Simulation sim;
            if (!sim.load_scenario_json(scenario(Json::object(), units), root)) return 0u;
            return entity(sim, 9 + static_cast<uint32_t>(vehicles)).unmanned.controller_id;
        };
        CHECK(controller(1, 0) == 2 && controller(4, 0) == 2 && controller(5, 0) == 1); // The nearest that has room.
        CHECK(controller(1, 1) == 1 && controller(4, 1) == 1 && controller(5, 1) == 0);
        CHECK(controller(1, 3) == 0 && controller(1, 99) == 0); // Not an enemy, not nobody.
        const auto loads = [](const Json& extra, int vehicle) {
            Json units = Json::array({unit(1, 1769, "BLUE", 0, 0, 0, 10), unit(2, vehicle, "BLUE", 20, 0, 0, 80)});
            units.back().update(extra);
            Simulation sim;
            return sim.load_scenario_json(scenario(Json::object(), units), root);
        };
        CHECK(loads(Json::object(), 999000098) && !loads({{"controller_id", 1}}, 999000098)); // Flown from ashore.
        CHECK(loads({{"link_jammer", {{"reach_ratio", 0.5}}}}, 1769) && !loads({{"link_jammer", {{"reach_ratio", 0}}}}, 1769));
        CHECK(!loads({{"link_jammer", {{"reach_ratio", 1}, {"navigation_nm", -1}}}}, 1769) && !loads({{"link_jammer", {{"on", true}}}}, 1769));
    }
    // GR-042: engines shut down in port.
    {
        const auto loads = [](int ship, const char* state, double speed) {
            Json one = unit(1, ship, "BLUE", 0, 0, 0, speed);
            one["engine_readiness"] = state;
            Simulation sim;
            const bool ok = sim.load_scenario_json(scenario(Json::object(), Json::array({one})), root);
            if (!ok) std::printf("refused: %s\n", sim.load_error.c_str());
            return ok &&
                sim.entities[0].readiness == game_underway::readiness_from_string(state);
        };
        CHECK(loads(1769, "cold_iron", 0) && loads(1769, "ready", 10) && loads(999000055, "inport_steaming", 0));
        CHECK(!loads(1769, "cold_iron", 10) && !loads(1769, "inport_steaming", 0) && !loads(1769, "asleep", 0));
        CHECK(!loads(130, "cold_iron", 0)); // Submerged.
        // The computer gets its ships out of port by itself.
        Json file = scenario(Json::object(), Json::array({unit(1, 999000055, "BLUE", 0, 0, 90, 0)}));
        file["units"][0]["engine_readiness"] = "cold_iron";
        file["units"][0]["route"] = Json::array({Json::object({{"x_nm", 40}, {"y_nm", 0}})});
        for (const int ship : {999000055, 999000001}) { // A warship and a merchant, each on its route.
            file["units"][0]["ship_id"] = ship;
            bool sailed = false;
            play(file, 180, [&](const Simulation& sim, int) { sailed |= sim.entities[0].x_nm > 10.0 && std::abs(sim.entities[0].y_nm) < 1.0; });
            CHECK(sailed);
        }
    }
    // Areas.
    Strategy defend; defend.type = StrategyType::Defend; defend.x_nm = 10; defend.radius_nm = 20; defend.pursuit_nm = 5;
    CHECK(outside_nm(defend, 10, 19) == 0.0 && std::abs(outside_nm(defend, 10, 23) - 3.0) < 1e-6);
    CHECK(concerns(defend, 10, 24.9) && !concerns(defend, 10, 25.1));
    CHECK(concerns(Strategy{}, 5000, 5000)); // Without orders everything matters.
    Strategy raid; raid.type = StrategyType::Raid; raid.to_x_nm = 100; raid.radius_nm = 10; raid.pursuit_nm = 0;
    CHECK(concerns(raid, 50, 9) && !concerns(raid, 50, 11) && concerns(raid, 108, 0) && !concerns(raid, 112, 0));
    Strategy blockade; blockade.type = StrategyType::Blockade; blockade.to_x_nm = 30;
    // Three ships share the line: always on it, on its side of the port, in order.
    for (unsigned leg : {0u, 1u, 2u}) {
        double last = 1e9;
        for (size_t i = 0; i < 3; ++i) {
            const auto at = station(blockade, i, 3, leg);
            CHECK(std::abs(std::hypot(at.x, at.y) - 30.0) < 1e-3 && at.x > 0.0 && at.y < last);
            last = at.y;
        }
    }
    CHECK(problem(blockade).empty());
    blockade.to_x_nm = 0; CHECK(!problem(blockade).empty());
    defend.radius_nm = std::nanf(""); CHECK(!problem(defend).empty());

    // Scenario form, both ways, and what must be refused.
    for (const Strategy& s : {raid, Strategy{StrategyType::Defend, 1.5f, -2.25f, 0, 0, 12, 4}, Strategy{StrategyType::Transit, 3, 4, 0, 0, 6, 9}, Strategy{StrategyType::Blockade, 1, 2, 30, 4, 15, 8}, Strategy{}}) {
        auto written = write<Json>(s);
        CHECK(read(written) == s && written.empty());
    }
    CHECK(throws(Json::object({{"strategy", "win"}})));
    CHECK(throws(Json::object({{"strategy", "defend"}})));
    CHECK(throws({{"strategy", "raid"}, {"point", {{"x_nm", 0}, {"y_nm", 0}}}}));
    CHECK(throws({{"strategy", "defend"}, {"point", {{"x_nm", "a"}, {"y_nm", 0}}}}));
    CHECK(throws({{"strategy", "defend"}, {"point", {{"x_nm", 0}, {"y_nm", 0}}}, {"radius_nm", 0}}));

    // Presets change when to fire and nothing else.
    for (size_t i = 0; i < game_doctrine::presets().size(); ++i) {
        Doctrine d; d[DoctrineField::RangeSurface] = 40;
        game_doctrine::apply(d, game_doctrine::presets()[i]);
        CHECK(game_doctrine::preset_of(d) == static_cast<int>(i) && d[DoctrineField::RangeSurface] == 40);
    }
    CHECK(game_doctrine::preset_of(Doctrine{}) == 1); // What a side starts with.

    // Loading: strategy, rules under the new and the old name, briefing and route.
    {
        auto file = scenario({{"strategy", "defend"}, {"point", {{"x_nm", 5}, {"y_nm", 6}}}, {"radius_nm", 12}}, Json::array({unit(1, 1769, "BLUE", 0, 0, 90, 12)}));
        file["sides"][0]["briefing"] = "Hold on.";
        file["units"][0]["route"] = {{{"x_nm", 3}, {"y_nm", 0}}, {{"x_nm", 3}, {"y_nm", 9}}};
        file["units"][0]["rules_of_engagement"] = Json::object({{"weapons_air", "free"}});
        Simulation sim; CHECK(sim.load_scenario_json(file, root));
        const auto view = sim.build_snapshot(Side::Blue);
        CHECK(view.side_strategy.type == StrategyType::Defend && view.side_strategy.radius_nm == 12.0f);
        CHECK(sim.build_snapshot(Side::Red).side_strategy.type == StrategyType::None); // The enemy is not told.
        CHECK(sim.build_debug_truth_snapshot().side_strategy.type == StrategyType::None);
        CHECK(view.side_doctrine[DoctrineField::WeaponsSurface] == 1 && view.tracks[0].doctrine[DoctrineField::WeaponsAir] == 2 && view.tracks[0].route_count == 2);
        CHECK(sim.briefings[Side::Blue] == "Hold on.");
        file["sides"][0]["doctrine"]["weapons_surface"] = "free"; // Old place; the new name wins.
        CHECK(sim.load_scenario_json(file, root) && sim.side_doctrine[Side::Blue][DoctrineField::WeaponsSurface] == 1);
        file["sides"][0].erase("rules_of_engagement");
        CHECK(sim.load_scenario_json(file, root) && sim.side_doctrine[Side::Blue][DoctrineField::WeaponsSurface] == 2);
        // Changing it in the game.
        StrategyPacket order; order.strategy = raid;
        CHECK(sim.order_strategy(Side::Blue, order) && sim.build_snapshot(Side::Blue).side_strategy == raid);
        order.strategy.to_x_nm = std::nanf(""); CHECK(!sim.order_strategy(Side::Blue, order));
        order.strategy = raid; order.protocol_version = 1; CHECK(!sim.order_strategy(Side::Blue, order));
        file["units"][0]["route"] = Json::array();
        for (size_t i = 0; i <= MAX_ROUTE_POINTS; ++i) file["units"][0]["route"].push_back({{"x_nm", i}, {"y_nm", 0}});
        CHECK(!sim.load_scenario_json(file, root));
    }

    // Defenders stay near their area and leave a passing enemy alone.
    {
        Json file = scenario({{"strategy", "defend"}, {"point", {{"x_nm", 0}, {"y_nm", 0}}}, {"radius_nm", 10}, {"pursuit_nm", 5}},
            {unit(1, 1769, "BLUE", 0, 25, 0, 12), unit(2, 1769, "BLUE", 3, 0, 0, 12), unit(3, 999000001, "RED", 60, 60, 90, 5)});
        play(file, 240, [](Simulation& sim, int minute) {
            for (const auto& e : sim.entities)
                if (e.side == Side::Blue && !e.is_missile && minute > 120) CHECK(std::hypot(e.x_nm, e.y_nm) < 11.0);
        });
    }
    // Ships of a blockade take up the line and keep to their own part of it.
    {
        Json file = scenario({{"strategy", "blockade"}, {"point", {{"x_nm", 0}, {"y_nm", 0}}}, {"to", {{"x_nm", -20}, {"y_nm", 0}}}},
            {unit(1, 1769, "BLUE", -30, 0, 0, 12), unit(2, 1769, "BLUE", -32, 5, 0, 12), unit(3, 999000001, "RED", 90, 60, 90, 5)});
        play(file, 240, [](Simulation& sim, int minute) {
            if (minute < 120) return;
            const auto& a = entity(sim, 1); const auto& b = entity(sim, 2);
            for (const auto* e : {&a, &b}) CHECK(std::abs(std::hypot(e->x_nm, e->y_nm) - 20.0) < 4.0 && e->x_nm < 0.0);
            CHECK(a.y_nm < b.y_nm - 1.0 || b.y_nm < a.y_nm - 1.0);
        });
    }
    // Everybody arrives, supply ships included. Raiders cover the whole route.
    {
        double nearest_end = 1e9, nearest_start = 1e9;
        bool arrived = false;
        Json file = scenario({{"strategy", "transit"}, {"point", {{"x_nm", 0}, {"y_nm", 40}}}, {"radius_nm", 5}},
            {unit(1, 1769, "BLUE", 0, 0, 0, 15), unit(2, 999000001, "BLUE", 4, 0, 180, 15), unit(3, 664, "RED", 200, 200, 90, 15)});
        file["sides"].push_back({{"id", "RED"}, {"doctrine", {{"strategy", "raid"}, {"point", {{"x_nm", 200}, {"y_nm", 200}}}, {"to", {{"x_nm", 230}, {"y_nm", 200}}}}}});
        play(file, 330, [&](Simulation& sim, int minute) {
            const auto& red = entity(sim, 3);
            nearest_end = std::min(nearest_end, std::hypot(red.x_nm - 230, red.y_nm - 200));
            if (nearest_end < 3.0) nearest_start = std::min(nearest_start, std::hypot(red.x_nm - 200, red.y_nm - 200));
            if (minute == 210) { arrived = true; for (uint32_t id : {1u, 2u}) { const auto& e = entity(sim, id); arrived &= std::hypot(e.x_nm, e.y_nm - 40) < 6.5; } }
        });
        CHECK(arrived && nearest_end < 3.0 && nearest_start < 3.0);
    }

    // The files that come with the game: listed, loadable, and nothing else can be asked for.
    const auto list = scenario_files::list(root);
    CHECK(list.size() >= 6);
    for (const auto& entry : list) {
        CHECK(!entry.contains("error") && !entry["title"].get<std::string>().empty());
        const auto path = scenario_files::find(root, entry["file"]);
        Simulation sim; CHECK(path && sim.load_scenario(path->string().c_str()));
    }
    for (const char* bad : {"../README.md", "schema/scenario.schema.json", "user/../default.json", "/etc/passwd", "", "user/", "default"})
        CHECK(!scenario_files::find(root, bad));

    // The editor's document.
    const auto catalog = scenario_files::platforms(root);
    CHECK(catalog.at(1769).domain == PlatformDomain::Surface && catalog.at(685).domain == PlatformDomain::Subsurface && catalog.at(7542).domain == PlatformDomain::Air);
    {
        auto d = ScenarioDocument::blank();
        CHECK(d.check(root, catalog).front().error);
        const uint32_t ship = d.add(catalog.at(1769), "BLUE", 1.234, 5), boat = d.add(catalog.at(130), "RED", 20, 5), plane = d.add(catalog.at(7542), "BLUE", 2, 5);
        d.add(catalog.at(999000001), "NEUTRAL", -20, 5);
        CHECK(!d.check(root, catalog).front().error);
        ScenarioDocument::set_elevation(*d.unit(boat), PlatformDomain::Subsurface, -15);
        CHECK((*d.unit(boat))["operating_domain"] == "PERISCOPE" && ScenarioDocument::elevation(*d.unit(boat), PlatformDomain::Subsurface) == -15.0);
        CHECK(!d.check(root, catalog).front().error);
        ScenarioDocument::set_elevation(*d.unit(boat), PlatformDomain::Subsurface, -5000);
        CHECK(d.check(root, catalog).front().error); // The game's own answer.
        d.set_strategy("RED", raid);
        ScenarioDocument::set_rule(d.side("RED"), DoctrineField::WeaponsSurface, 1);
        CHECK(d.strategy("RED") == raid);
        // Undo: quick changes to one thing count as one.
        const auto before = d.root();
        for (int speed : {1, 2, 3}) { d.begin("speed"); ScenarioDocument::set_speed(*d.unit(ship), speed); }
        d.begin("other"); d.remove(plane);
        CHECK(!d.unit(plane) && d.undo() && d.unit(plane) && d.undo() && d.root() == before && !d.undo() && d.redo() && ScenarioDocument::speed(*d.unit(ship)) == 3.0);
        const uint32_t twin = d.copy(ship, 9, 9);
        CHECK(twin != ship && d.place(*d.unit(twin)).x == 9.0 && d.place(*d.unit(ship)).x == 1.23);
    }
    // Every shipped scenario survives being opened and saved, and means the same.
    const fs::path folder = fs::temp_directory_path() / "harpoon_scenario_tools_test";
    fs::remove_all(folder);
    for (const auto& entry : list) {
        const auto path = *scenario_files::find(root, entry["file"]);
        auto d = ScenarioDocument::open(path);
        for (auto& u : d.units()) { const auto at = d.place(u); d.set_place(u, at.x, at.y); CHECK(std::hypot(d.place(u).x - at.x, d.place(u).y - at.y) < 0.02); }
        for (const auto& c : d.check(root, catalog)) CHECK(!c.error);
        d.save(folder / path.filename());
        Simulation one, two;
        CHECK(one.load_scenario(path.string().c_str(), root) && two.load_scenario((folder / path.filename()).string().c_str(), root));
        CHECK(one.entities.size() == two.entities.size());
        for (size_t i = 0; i < one.entities.size(); ++i) {
            const auto &a = one.entities[i], &b = two.entities[i];
            CHECK(a.id == b.id && a.side == b.side && std::hypot(a.x_nm - b.x_nm, a.y_nm - b.y_nm) < 0.02 && a.speed_kts == b.speed_kts &&
                  a.vertical.domain == b.vertical.domain && a.doctrine_own == b.doctrine_own &&
                  std::equal(std::begin(a.doctrine.value), std::end(a.doctrine.value), std::begin(b.doctrine.value)));
        }
    }
    // Rules of engagement of an older file move to their new name when changed.
    {
        fs::create_directories(folder);
        auto old = scenario(Json::object({{"weapons_air", "tight"}}), Json::array({unit(1, 1769, "BLUE", 0, 0, 0, 5)}));
        old["sides"][0].erase("rules_of_engagement"); old["note"] = "kept";
        std::ofstream(folder / "old.json") << old;
        auto d = ScenarioDocument::open(folder / "old.json");
        ScenarioDocument::set_rule(d.side("BLUE"), DoctrineField::Evade, 0);
        CHECK(!d.side("BLUE").contains("doctrine") && d.side("BLUE")["rules_of_engagement"]["weapons_air"] == "tight" && d.side("BLUE")["rules_of_engagement"]["evade"] == false);
        CHECK(d.root()["note"] == "kept");
        std::ofstream(folder / "bad.json") << "{\"units\": 5}";
        bool refused = false; try { ScenarioDocument::open(folder / "bad.json"); } catch (const std::exception&) { refused = true; }
        CHECK(refused);
    }
    fs::remove_all(folder);
    CHECK(ScenarioDocument::file_name("Convoy to Bergen!") == "convoy_to_bergen" && ScenarioDocument::file_name("../..") == "scenario" && ScenarioDocument::file_name("CON") == "scenario_con");

    // Text packets.
    std::string text;
    auto bytes = encode_text(PacketType::GameInfo, "{}");
    CHECK(decode_text(bytes.data(), bytes.size(), PacketType::GameInfo, text) && text == "{}" && !decode_text(bytes.data(), bytes.size(), PacketType::ScenarioList, text));
    CHECK(!decode_text(bytes.data(), 2, PacketType::GameInfo, text));
    bytes[1] ^= 1; CHECK(!decode_text(bytes.data(), bytes.size(), PacketType::GameInfo, text));
    std::printf("scenario tools: ok\n");
}
