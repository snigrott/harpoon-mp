// GR-038: doctrine strategies, scenario files and the document the editor works on.
#include "miles.hpp"
#include "doctrine/commander.hpp"
#include "computer_players.hpp"
#include "scenario_document.hpp"
#include "scenario_shipping.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
const fs::path root = HARPOON_SOURCE_DIR;
constexpr std::array<int, 3> spectator{1, 0, 0};

const Entity& entity(const Simulation& sim, uint32_t id) {
    for (const auto& e : sim.entities) if (e.id == id) return e;
    for (const auto& s : sim.aboard) if (s.unit.id == id) return s.unit; // GR-050.
    CHECK(false); return sim.entities.front();
}
const game_strategy::Catalog catalog_of_game = game_strategy::Catalog::load(root);
DoctrineStyle supplied(const char* key) { const auto* d = catalog_of_game.find(key); CHECK(d); return d->style; }
Strategy orders_for(const char* key, float x, float y, float to_x, float to_y, float radius, float pursuit) {
    const auto at = miles::at(x, y), to = miles::at(to_x, to_y);
    return {supplied(key), static_cast<float>(at.lon), static_cast<float>(at.lat), static_cast<float>(to.lon), static_cast<float>(to.lat), radius, pursuit};
}
bool throws(Json object) { try { game_strategy::read(object, catalog_of_game); return false; } catch (const std::exception&) { return true; } }

// But for the last digits that a file does not keep.
bool alike(Strategy a, const Strategy& b) {
    if (geo::distance(a, b) > 0.001 || std::abs(a.to_lon - b.to_lon) > 1e-5 || std::abs(a.to_lat - b.to_lat) > 1e-5) return false;
    a.lon = b.lon; a.lat = b.lat; a.to_lon = b.to_lon; a.to_lat = b.to_lat;
    return a == b;
}

Json unit(int id, int ship, const char* side, double x, double y, double course, double speed) {
    return {{"unit_id", id}, {"ship_id", ship}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"heading_deg", course}, {"speed_kts", speed}}}};
}
// Lists of one are written out: compilers disagree on what plain braces mean there.
Json scenario(Json orders, Json units) {
    const Json side{{"id", "BLUE"}, {"doctrine", orders}, {"rules_of_engagement", Json::object({{"weapons_surface", "tight"}, {"weapons_air", "hold"}, {"weapons_subsurface", "hold"}, {"aggressiveness", "cautious"}, {"radar", "passive"}})},
        {"relations", {{"RED", "hostile"}, {"NEUTRAL", "neutral"}}}};
    return {{"schema_version", "1.1"}, {"map", {{"center_lat", 61.0}, {"center_lon", 2.0}}}, {"environment", Json::object({{"visibility_percent", 100}})},
        {"sides", Json::array({side, Json{{"id", "RED"}, {"rules_of_engagement", Json::object({{"radar", "passive"}, {"radio", "passive"}})}}})}, // Nobody hears a radar or radio unless a test wants it.
        {"units", units}};
}
// Plays a scenario with the computer on both sides and looks at it every minute.
template<class Look> void play(const Json& file, int minutes, Look look) {
    Simulation sim; miles::map = {};
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); CHECK(false); }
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
            Simulation sim; miles::map = {};
            if (!miles::load_json(sim, scenario(Json::object(), units), root)) return 0u;
            return entity(sim, 9 + static_cast<uint32_t>(vehicles)).unmanned.controller_id;
        };
        CHECK(controller(1, 0) == 2 && controller(4, 0) == 2 && controller(5, 0) == 1); // The nearest that has room.
        CHECK(controller(1, 1) == 1 && controller(4, 1) == 1 && controller(5, 1) == 0);
        CHECK(controller(1, 3) == 0 && controller(1, 99) == 0); // Not an enemy, not nobody.
        const auto loads = [](const Json& extra, int vehicle) {
            Json units = Json::array({unit(1, 1769, "BLUE", 0, 0, 0, 10), unit(2, vehicle, "BLUE", 20, 0, 0, 80)});
            units.back().update(extra);
            Simulation sim; miles::map = {};
            return miles::load_json(sim, scenario(Json::object(), units), root);
        };
        for (const char* loadout : {"default", "radar", "rockets"}) CHECK(loads({{"loadout", loadout}, {"controller_id", 1}}, 999000096));
        CHECK(!loads({{"loadout", "torpedoes"}}, 999000096) && !loads({{"loadout", "radar"}}, 1769));
        CHECK(loads(Json::object(), 999000098) && !loads({{"controller_id", 1}}, 999000098)); // Flown from ashore.
        CHECK(loads({{"link_jammer", {{"reach_ratio", 0.5}}}}, 1769) && !loads({{"link_jammer", {{"reach_ratio", 0}}}}, 1769));
        CHECK(!loads({{"link_jammer", {{"reach_ratio", 1}, {"navigation_nm", -1}}}}, 1769) && !loads({{"link_jammer", {{"on", true}}}}, 1769));
    }
    // GR-042: engines shut down in port.
    {
        const auto loads = [](int ship, const char* state, double speed) {
            Json one = unit(1, ship, "BLUE", 0, 0, 0, speed);
            one["engine_readiness"] = state;
            Simulation sim; miles::map = {};
            const bool ok = miles::load_json(sim, scenario(Json::object(), Json::array({one})), root);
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
            play(file, 180, [&](const Simulation& sim, int) { sailed |= east(sim.entities[0].lon) > 10.0 && std::abs(north(sim.entities[0].lat)) < 1.0; });
            CHECK(sailed);
        }
    }
    // Areas.
    miles::map = {};
    Strategy defend = orders_for("defend", 10, 0, 0, 0, 20, 5);
    CHECK(outside_nm(defend, miles::at(10, 19).lon, miles::at(10, 19).lat) == 0.0 && std::abs(outside_nm(defend, miles::at(10, 23).lon, miles::at(10, 23).lat) - 3.0) < 1e-3);
    CHECK(concerns(defend, miles::at(10, 24.9).lon, miles::at(10, 24.9).lat) && !concerns(defend, miles::at(10, 25.1).lon, miles::at(10, 25.1).lat));
    CHECK(concerns(Strategy{}, miles::at(5000, 5000).lon, miles::at(5000, 5000).lat)); // Without orders everything matters.
    Strategy raid = orders_for("raid", 0, 0, 100, 0, 10, 0);
    CHECK(concerns(raid, miles::at(50, 9).lon, miles::at(50, 9).lat) && !concerns(raid, miles::at(50, 11).lon, miles::at(50, 11).lat) && concerns(raid, miles::at(108, 0).lon, miles::at(108, 0).lat) && !concerns(raid, miles::at(112, 0).lon, miles::at(112, 0).lat));
    Strategy blockade = orders_for("blockade", 0, 0, 30, 0, 15, 10);
    // Three ships share the line: always on it, on its side of the port, in order.
    for (unsigned leg : {0u, 1u, 2u}) {
        double last = 1e9;
        for (size_t i = 0; i < 3; ++i) {
            const auto at = station(blockade, i, 3, leg);
            CHECK(std::abs(std::hypot(east(at.x), north(at.y)) - 30.0) < 1e-3 && at.x > 0.0 && at.y < last);
            last = at.y;
        }
    }
    CHECK(problem(blockade).empty());
    to_east(blockade.to_lon) = 0; CHECK(!problem(blockade).empty());
    defend.radius_nm = std::nanf(""); CHECK(!problem(defend).empty());

    // Scenario form, both ways, and what must be refused.
    for (const Strategy& s : {raid, orders_for("defend", 1.5f, -2.25f, 0, 0, 12, 4), orders_for("transit", 3, 4, 0, 0, 6, 9), orders_for("blockade", 1, 2, 30, 4, 15, 8), Strategy{}}) {
        auto written = write<Json>(s, catalog_of_game);
        CHECK(!written.contains("definition")); // Everybody has these.
        CHECK(alike(read(written, catalog_of_game), s) && written.empty());
    }
    CHECK(throws(Json::object({{"strategy", "win"}})));
    CHECK(throws(Json::object({{"strategy", "defend"}})));
    CHECK(throws({{"strategy", "raid"}, {"point", {{"longitude", 0}, {"latitude", 0}}}}));
    CHECK(throws({{"strategy", "defend"}, {"point", {{"longitude", "a"}, {"latitude", 0}}}}));
    CHECK(throws({{"strategy", "defend"}, {"point", {{"longitude", 0}, {"latitude", 0}}}, {"radius_nm", 0}}));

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
        Simulation sim; miles::map = {}; CHECK(miles::load_json(sim, file, root));
        const auto view = sim.build_snapshot(Side::Blue);
        CHECK(view.side_strategy.style == supplied("defend") && view.side_strategy.radius_nm == 12.0f);
        CHECK(nothing_ordered(sim.build_snapshot(Side::Red).side_strategy)); // The enemy is not told.
        CHECK(nothing_ordered(sim.build_debug_truth_snapshot().side_strategy));
        CHECK(view.side_doctrine[DoctrineField::WeaponsSurface] == 1 && view.tracks[0].doctrine[DoctrineField::WeaponsAir] == 2 && view.tracks[0].route_count == 2);
        CHECK(sim.briefings[Side::Blue] == "Hold on.");
        file["sides"][0]["doctrine"]["weapons_surface"] = "free"; // Old place; the new name wins.
        CHECK(miles::load_json(sim, file, root) && sim.side_doctrine[Side::Blue][DoctrineField::WeaponsSurface] == 1);
        file["sides"][0].erase("rules_of_engagement");
        CHECK(miles::load_json(sim, file, root) && sim.side_doctrine[Side::Blue][DoctrineField::WeaponsSurface] == 2);
        // Changing it in the game.
        StrategyPacket order; order.strategy = raid;
        CHECK(sim.order_strategy(Side::Blue, order) && sim.build_snapshot(Side::Blue).side_strategy == raid);
        to_east(order.strategy.to_lon) = std::nanf(""); CHECK(!sim.order_strategy(Side::Blue, order));
        order.strategy = raid; order.protocol_version = 1; CHECK(!sim.order_strategy(Side::Blue, order));
        // GR-034: orders at a point, and a route that repeats.
        file["units"][0]["route"] = Json::array({Json{{"x_nm", 3}, {"y_nm", 0}, {"speed_kts", 8}, {"elevation_m", -40}, {"radar", "passive"}, {"sonar", "active"}, {"hold_min", 15}}, Json{{"x_nm", 3}, {"y_nm", 9}}});
        file["units"][0]["route_repeat"] = true;
        CHECK(miles::load_json(sim, file, root) && sim.build_snapshot(Side::Blue).tracks[0].route_loop == 1);
        file["units"][0].erase("route_repeat");
        for (const auto& [key, bad] : std::map<std::string, Json>{{"speed_kts", -1}, {"radar", "loud"}, {"hold_min", 5000}, {"elevation_m", 1e9}}) {
            auto broken = file; broken["units"][0]["route"][0][key] = bad;
            CHECK(!miles::load_json(sim, broken, root));
        }
        { auto broken = file; broken["units"][0]["route_repeat"] = true; broken["units"][0]["route"].erase(1); CHECK(!miles::load_json(sim, broken, root)); }
        {
            Json point = file["units"][0]["route"][0]; scenario_places::to_degrees(point, miles::map, true);
            CHECK(game_route::write<Json>(point["longitude"], point["latitude"], game_route::read(point)) == point);
        }
        file["units"][0]["route"] = Json::array();
        for (size_t i = 0; i <= MAX_ROUTE_POINTS; ++i) file["units"][0]["route"].push_back({{"x_nm", i}, {"y_nm", 0}});
        CHECK(!miles::load_json(sim, file, root));
    }

    // Defenders stay near their area and leave a passing enemy alone.
    {
        Json file = scenario({{"strategy", "defend"}, {"point", {{"x_nm", 0}, {"y_nm", 0}}}, {"radius_nm", 10}, {"pursuit_nm", 5}},
            {unit(1, 1769, "BLUE", 0, 25, 0, 12), unit(2, 1769, "BLUE", 3, 0, 0, 12), unit(3, 999000001, "RED", 60, 60, 90, 5)});
        play(file, 240, [](Simulation& sim, int minute) {
            for (const auto& e : sim.entities)
                if (e.side == Side::Blue && !e.is_missile && minute > 120) CHECK(std::hypot(east(e.lon), north(e.lat)) < 11.0);
        });
    }
    // Ships of a blockade take up the line and keep to their own part of it.
    {
        Json file = scenario({{"strategy", "blockade"}, {"point", {{"x_nm", 0}, {"y_nm", 0}}}, {"to", {{"x_nm", -20}, {"y_nm", 0}}}},
            {unit(1, 1769, "BLUE", -30, 0, 0, 12), unit(2, 1769, "BLUE", -32, 5, 0, 12), unit(3, 999000001, "RED", 90, 60, 90, 5)});
        play(file, 240, [](Simulation& sim, int minute) {
            if (minute < 120) return;
            const auto& a = entity(sim, 1); const auto& b = entity(sim, 2);
            for (const auto* e : {&a, &b}) CHECK(std::abs(std::hypot(east(e->lon), north(e->lat)) - 20.0) < 4.0 && east(e->lon) < 0.0);
            CHECK(north(a.lat) < north(b.lat) - 1.0 || north(b.lat) < north(a.lat) - 1.0);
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
            nearest_end = std::min(nearest_end, std::hypot(east(red.lon) - 230, north(red.lat) - 200));
            if (nearest_end < 3.0) nearest_start = std::min(nearest_start, std::hypot(east(red.lon) - 200, north(red.lat) - 200));
            if (minute == 210) { arrived = true; for (uint32_t id : {1u, 2u}) { const auto& e = entity(sim, id); arrived &= std::hypot(east(e.lon), north(e.lat) - 40) < 6.5; } }
        });
        CHECK(arrived && nearest_end < 3.0 && nearest_start < 3.0);
    }

    // Doctrines are data. One that nobody has ever heard of does what its settings say.
    {
        for (const auto& d : catalog_of_game.list) CHECK(problem(d.style).empty() && !d.summary.empty() && !explain(d.style).empty() && !d.user);
        CHECK(supplied("none") == DoctrineStyle{});
        const Json picket{{"key", "ice_picket"}, {"name", "Ice picket"}, {"shape", "circle"}, {"enemy", "shadow"}, {"keep_nm", 12}, {"look_first", "nobody"},
            {"patrol_kts", 9}, {"supply_ships", true}};
        const auto style = read_style(picket);
        CHECK(style.enemy == EnemyAction::Shadow && style.keep_nm == 12.0f && style.inspect_nm == 5.0f);
        CHECK(read_style(write_style<Json>(style)) == style);
        for (const auto& [key, value] : std::vector<std::pair<std::string, Json>>{{"shape", "square"}, {"keep_nm", -1}, {"keep_nm", "far"}, {"inspect_nm", 0}, {"targets", "whales"},
                {"supply_ships", 1}, {"key", "Ice Picket"}, {"key", "../x"}, {"name", ""}, {"name", std::string(60, 'x')}, {"arc_deg", 500}}) {
            Json bad = picket; bad[key] = value;
            bool refused = false; try { read_style(bad); } catch (const std::exception&) { refused = true; }
            CHECK(refused);
        }
        Json bad = picket; bad["shape"] = "anywhere"; bad["travel_first"] = true;
        bool refused = false; try { read_style(bad); } catch (const std::exception&) { refused = true; }
        CHECK(refused);

        // A scenario carries it along, so it can be sent to somebody who does not have it.
        Strategy orders{style, 5, 5, 0, 0, 12, 40}; // At 5 N 5 E.
        auto written = write<Json>(orders, catalog_of_game);
        CHECK(written.contains("definition"));
        auto copy = written; CHECK(read(copy, catalog_of_game) == orders && copy.empty());
        written.erase("definition"); CHECK(throws(written));
        // Changing a supplied one counts as another doctrine.
        Strategy changed = raid; changed.style.keep_nm = 30;
        CHECK(write<Json>(changed, catalog_of_game).contains("definition"));

        // It keeps its distance from a known enemy, at its own speed when there is none, and takes supply ships along.
        orders = orders_for("defend", 5, 5, 0, 0, 12, 40); orders.style = style;
        ComputerCommander commander;
        TrackState ship{}; ship.id = 1; ship.solution = ContactSolution::Exact; ship.affiliation = ContactAffiliation::Friendly; ship.dp = ship.max_dp = 100;
        to_east(ship.lon) = 5; to_north(ship.lat) = 5; ship.speed_kts = ship.ordered_speed_kts = 15; ship.weapon_range_nm = 60; ship.doctrine[DoctrineField::WeaponsSurface] = 1;
        ship.weapon_count = 1; ship.weapons[0].weapon_type = 1; ship.weapons[0].ammo = 8; ship.weapons[0].ready = 1; ship.weapons[0].range_nm = ship.weapons[0].reach_nm = 60;
        TrackState tanker = ship; tanker.id = 2; tanker.weapon_count = 0; to_east(tanker.lon) = 4;
        TrackState enemy{}; enemy.id = 900; enemy.solution = ContactSolution::RadarTrack; enemy.affiliation = ContactAffiliation::Hostile; enemy.platform_domain = PlatformDomain::Surface;
        enemy.platform_identified = 1; to_east(enemy.lon) = 5; to_north(enemy.lat) = 25; enemy.motion_known = 1; enemy.speed_kts = 10; enemy.heading_deg = 90;
        TrackState stranger = enemy; stranger.id = 901; stranger.affiliation = ContactAffiliation::Unknown; stranger.platform_identified = 0; to_east(stranger.lon) = 15; to_north(stranger.lat) = 5;
        SnapshotPacket picture; picture.side_strategy = orders; picture.side_doctrine.set_weapon_control(WeaponControlStatus::Tight);
        double now = 0;
        const auto ordered = [&](std::vector<TrackState> tracks, uint32_t id) {
            picture.sim_time_sec = now += 10; picture.tracks = std::move(tracks); picture.track_count = static_cast<uint16_t>(picture.tracks.size());
            for (auto& t : picture.tracks) if (t.solution == ContactSolution::Exact) game_doctrine::inherit(t.doctrine, t.doctrine_own, picture.side_strategy, picture.side_doctrine);
            CommandPacket found{}; found.controlled_id = 0;
            ComputerCommander fresh; // What it decides at first sight.
            for (const auto& o : fresh.think(picture)) if (o.controlled_id == id && o.doctrine_scope == DoctrineScope::None && o.fire_hold == SwitchOrder::Preserve) found = o;
            return found;
        };
        const auto heads_for = [](const CommandPacket& o, double course) { return o.controlled_id && std::abs(std::remainder(o.target_heading_deg - course, 360.0)) < 30.0; };
        CHECK(heads_for(ordered({ship, enemy}, 1), 0)); // 20 nm away: closer.
        TrackState near_enemy = enemy; to_north(near_enemy.lat) = 11;
        CHECK(heads_for(ordered({ship, near_enemy}, 1), 180)); // 6 nm away: further off.
        auto alone = ordered({ship, tanker, stranger}, 1);
        CHECK(alone.controlled_id && alone.target_speed_kts == 9.0f); // Nobody is looked at: that takes 18 kt.
        CHECK(ordered({ship, tanker}, 2).controlled_id == 2);
        picture.side_strategy.style.look_first = LookFirst::Nearest;
        CHECK(heads_for(ordered({ship, stranger}, 1), 90) && ordered({ship, stranger}, 1).target_speed_kts == 18.0f);
        picture.side_strategy.style.supply_ships = 0;
        CHECK(ordered({ship, tanker}, 2).controlled_id == 0);
        picture.side_strategy.style.enemy = EnemyAction::Ignore; picture.side_strategy.style.look_first = LookFirst::Nobody;
        CHECK(ordered({ship, enemy}, 1).target_speed_kts == 9.0f);
        // Under other rules of engagement nothing changes about who may fire.
        for (auto o : commander.think(picture)) CHECK(!o.fire_missile);
    }
    // Missions of one side with different EMCON and weapon use at the same time, and
    // above them the radar and sonar orders at the points of a route (GR-034, GR-044).
    {
        const auto radar = DoctrineField::Radar;
        Json file = scenario(Json::object({{"strategy", "none"}}), Json::array({unit(1, 1769, "BLUE", 0, 0, 0, 10), unit(2, 1769, "BLUE", 20, 0, 0, 10),
            unit(3, 1769, "BLUE", 40, 0, 0, 10), unit(4, 130, "BLUE", 60, 0, 0, 5)}));
        file["sides"][0]["rules_of_engagement"] = {{"radar", "intermittent"}, {"rounds_surface", 1}, {"range_surface", 50}};
        file["sides"][0]["missions"] = Json::array({
            {{"name", "Loud"}, {"strategy", "air_defense"}, {"point", {{"x_nm", 0}, {"y_nm", 0}}}, {"rules_of_engagement", {{"radar", "active"}, {"rounds_surface", 4}, {"range_surface", 100}}}},
            {{"name", "Quiet"}, {"strategy", "observe"}, {"point", {{"x_nm", 20}, {"y_nm", 0}}}, {"rules_of_engagement", {{"radar", "passive"}, {"range_surface", 25}}}}});
        file["units"][0]["mission"] = "Loud"; file["units"][1]["mission"] = "Quiet"; file["units"][3]["mission"] = "Loud";
        Simulation sim; miles::map = {}; CHECK(miles::load_json(sim, file, root));
        const auto value = [&](uint32_t id, DoctrineField field) { return int(entity(sim, id).doctrine[field]); };
        const auto mode = [&](uint32_t id) { return entity(sim, id).emcon_mode; };
        CHECK(mode(1) == EmconMode::Active && mode(2) == EmconMode::Passive && mode(3) == EmconMode::Intermittent && mode(4) == EmconMode::Active); // The submarine too.
        CHECK(value(1, DoctrineField::RoundsSurface) == 4 && value(2, DoctrineField::RoundsSurface) == 1 && value(3, DoctrineField::RoundsSurface) == 1);
        CHECK(value(1, DoctrineField::RangeSurface) == 100 && value(2, DoctrineField::RangeSurface) == 25 && value(3, DoctrineField::RangeSurface) == 50);

        const auto pass = [&](uint32_t id, EmconModeOrder order) { // A point where the unit is.
            RoutePacket route; route.controlled_id = id;
            game_route::insert(route, 0, entity(sim, id).lon, entity(sim, id).lat); miles::insert(route, 1, east(entity(sim, id).lon), 60);
            route.orders[0].radar = route.orders[0].sonar = order;
            CHECK(sim.order_route(Side::Blue, route)); sim.tick(0.1);
            CHECK(entity(sim, id).route.size() == 1);
        };
        const auto mission_rule = [&](uint8_t mission, int number) {
            CommandPacket c{}; c.controlled_id = mission; c.doctrine_scope = DoctrineScope::Mission; c.doctrine_set = doctrine_bit(radar); c.doctrine[radar] = static_cast<uint8_t>(number);
            sim.queue_command(Side::Blue, c); sim.tick(0.1);
        };
        pass(1, EmconModeOrder::Passive); pass(2, EmconModeOrder::Active);
        CHECK(mode(1) == EmconMode::Passive && mode(2) == EmconMode::Active && mode(3) == EmconMode::Intermittent); // Each ship for itself.
        CHECK(value(1, DoctrineField::RoundsSurface) == 4 && value(2, DoctrineField::RangeSurface) == 25); // The rest still comes from the mission.
        mission_rule(1, 2); mission_rule(1, 0); mission_rule(2, 2); mission_rule(2, 1); // The missions change their minds; the waypoints stand.
        CHECK(mode(1) == EmconMode::Passive && mode(2) == EmconMode::Active);
        const auto shown = sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < shown.track_count; ++i) if (shown.tracks[i].id == 1) CHECK(shown.tracks[i].doctrine_own & doctrine_bit(radar));
        pass(1, EmconModeOrder::Follow); pass(2, EmconModeOrder::Follow);
        CHECK(mode(1) == EmconMode::Active && mode(2) == EmconMode::Passive && entity(sim, 1).doctrine_own == 0 && entity(sim, 2).doctrine_own == 0);
        mission_rule(1, 1); CHECK(mode(1) == EmconMode::Passive); // Following again.
        // A submarine transmits when its own route says so, and is silent when handed back.
        pass(4, EmconModeOrder::Active); CHECK(mode(4) == EmconMode::Active);
        pass(4, EmconModeOrder::Follow); CHECK(mode(4) == EmconMode::Passive);
        for (const auto& sonar : entity(sim, 4).sonars) CHECK(!sonar.active_emitting);
        // In a file.
        const Json point{{"longitude", 1.0}, {"latitude", 2.0}, {"radar", "follow"}, {"sonar", "passive"}};
        CHECK(game_route::write<Json>(1, 2, game_route::read(point)) == point);
    }
    // Rules of engagement at a point of a route (GR-034, GR-044).
    {
        Json file = scenario(Json::object({{"strategy", "none"}}), Json::array({unit(1, 1769, "BLUE", 0, 0, 0, 12), unit(2, 1769, "BLUE", 5, 0, 0, 12), unit(3, 1769, "RED", 0, 20, 90, 5)}));
        file["sides"][0]["rules_of_engagement"] = {{"weapons_surface", "hold"}, {"return_fire", false}, {"radar", "active"}, {"rounds_surface", 1}, {"range_surface", 100}};
        file["sides"].push_back({{"id", "RED"}, {"rules_of_engagement", {{"weapons_surface", "hold"}, {"return_fire", false}, {"radar", "active"}}}});
        file["units"][0]["route"] = Json::array({Json{{"x_nm", 0}, {"y_nm", 2}, {"rules_of_engagement", {{"weapons_surface", "free"}, {"rounds_surface", 3}}}},
            Json{{"x_nm", 9}, {"y_nm", 2}, {"rules_follow", Json::array({"weapons_surface", "rounds_surface"})}}, Json{{"x_nm", 20}, {"y_nm", 2}}});
        Simulation sim; miles::map = {}; if (!miles::load_json(sim, file, root)) { std::printf("%s\n", sim.load_error.c_str()); CHECK(false); }
        const auto fired = [&](uint32_t by) { return std::count_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.is_missile && e.missile_launcher_id == by; }); };
        const uint32_t own = doctrine_bit(DoctrineField::WeaponsSurface) | doctrine_bit(DoctrineField::RoundsSurface);
        while (entity(sim, 1).route.size() == 3 && sim.sim_time < 3600) { sim.tick(0.25); CHECK(!fired(1) || entity(sim, 1).route.size() == 2); } // Holds until it is there.
        CHECK(entity(sim, 1).route.size() == 2 && entity(sim, 1).doctrine_own == own);
        CHECK(entity(sim, 1).doctrine[DoctrineField::RoundsSurface] == 3 && entity(sim, 1).doctrine[DoctrineField::RangeSurface] == 100 && entity(sim, 2).doctrine_own == 0);
        bool opened = fired(1) > 0;
        for (int i = 0; i < 4 * 600; ++i) { sim.tick(0.25); opened |= fired(1) > 0; CHECK(!fired(2)); } // The other ship was told nothing.
        CHECK(opened);
        CommandPacket free{}; free.doctrine_scope = DoctrineScope::Side; free.doctrine_set = doctrine_bit(DoctrineField::RoundsSurface); free.doctrine[DoctrineField::RoundsSurface] = 2;
        sim.queue_command(Side::Blue, free); sim.tick(0.25);
        CHECK(entity(sim, 1).doctrine[DoctrineField::RoundsSurface] == 3 && entity(sim, 2).doctrine[DoctrineField::RoundsSurface] == 2);
        while (entity(sim, 1).route.size() == 2 && sim.sim_time < 9000) sim.tick(0.25);
        CHECK(entity(sim, 1).route.size() == 1 && entity(sim, 1).doctrine_own == 0 && entity(sim, 1).doctrine[DoctrineField::RoundsSurface] == 2 && entity(sim, 1).doctrine[DoctrineField::WeaponsSurface] == 0);

        const auto shown = [&] { const auto s = sim.build_snapshot(Side::Blue); for (size_t i = 0; i < s.track_count; ++i) if (s.tracks[i].id == 2) return s.tracks[i]; return TrackState{}; };
        const auto points = file["units"][0]["route"];
        for (auto point : {points[0], points[1]}) { scenario_places::to_degrees(point, miles::map, true); CHECK(game_route::write<Json>(point["longitude"], point["latitude"], game_route::read(point)) == point); }
        RoutePacket route; route.controlled_id = 2; miles::insert(route, 0, 60, 60); route.orders[0] = game_route::read(points[0]);
        CHECK(sim.order_route(Side::Blue, route) && game_route::same(game_route::from_track(shown()).orders[0], route.orders[0]));
        CHECK(game_route::describe(route.orders[0], false) == "WRA against ships Free, rounds per ship 3");
        RouteOrders all; all.rules_set = game_route::WEAPON_CONTROL; all.rules.set_weapon_control(WeaponControlStatus::Free);
        CHECK(game_route::describe(all, false) == "WRA Free");
        // Refused: a value out of range, both at once, radar in the wrong place, no such rule.
        auto bad = route; bad.orders[0].rules[DoctrineField::RoundsSurface] = 9; CHECK(!sim.order_route(Side::Blue, bad));
        bad = route; bad.orders[0].rules_follow = bad.orders[0].rules_set; CHECK(!sim.order_route(Side::Blue, bad));
        bad = route; bad.orders[0].rules_set = doctrine_bit(DoctrineField::Radar); CHECK(!sim.order_route(Side::Blue, bad));
        for (const Json& wrong : {Json{{"rules_of_engagement", {{"radar", "active"}}}}, Json{{"rules_follow", Json::array({"morale"})}}, Json{{"rules_of_engagement", {{"rounds_surface", 9}}}}}) {
            auto broken = file; broken["units"][0]["route"][2].update(wrong); Simulation other; CHECK(!miles::load_json(other, broken, root));
        }
    }
    // GR-047: weapons on a plotted path.
    {
        const auto rules = Json{{"weapons_surface", "hold"}, {"weapons_subsurface", "hold"}, {"return_fire", false}, {"radar", "active"}, {"self_defense", "hold"}, {"evade", false}, {"auto_chaff", false}, {"auto_point_defense", false}};
        const auto start = [&](Simulation& sim, int shooter, double target_y) {
            Json file = scenario(Json::object({{"strategy", "none"}}), Json::array({unit(1, shooter, "BLUE", 0, 0, 0, 0), unit(2, 1769, "BLUE", -12, target_y - 6, 0, 0), unit(3, 1769, "RED", 0, target_y, 90, 0)}));
            file["sides"][0]["rules_of_engagement"] = rules; file["sides"].push_back({{"id", "RED"}, {"rules_of_engagement", rules}});
            if (!miles::load_json(sim, file, root)) { std::printf("%s\n", sim.load_error.c_str()); CHECK(false); }
            for (int i = 0; i < 480; ++i) sim.tick(0.25);
        };
        const auto shots = [](Simulation& sim) { std::vector<uint32_t> ids; for (const auto& e : sim.entities) if (e.is_missile && e.alive) ids.push_back(e.id); return ids; };
        const auto slot = [](Simulation& sim, uint32_t ship, const char* name) {
            const auto s = sim.build_snapshot(Side::Blue);
            for (size_t i = 0; i < s.track_count; ++i) if (s.tracks[i].id == ship)
                for (size_t w = 0; w < s.tracks[i].weapon_count; ++w) if (std::string(s.tracks[i].weapons[w].name).find(name) != std::string::npos) return s.tracks[i].weapons[w];
            CHECK(false); return WeaponState{};
        };
        const auto fire = [&](Simulation& sim, const char* name, const WeaponPath& path) {
            const auto picture = sim.build_snapshot(Side::Blue);
            CommandPacket c{}; c.controlled_id = 1; c.fire_missile = 1; c.weapon_slot = slot(sim, 1, name).weapon_id; c.path = path;
            for (size_t i = 0; i < picture.track_count; ++i) if (picture.tracks[i].solution != ContactSolution::Exact) c.target_contact_handle = picture.tracks[i].id;
            const size_t before = shots(sim).size();
            sim.queue_command(Side::Blue, c); sim.tick(0.05);
            const auto now = shots(sim);
            return now.size() > before ? now.back() : 0u;
        };
        const auto way = [](std::vector<std::pair<double, double>> points) { WeaponPath p; for (const auto& [x, y] : points) { to_east(p.lon[p.count]) = static_cast<float>(x); to_north(p.lat[p.count++]) = static_cast<float>(y); } return p; };
        const auto dogleg = way({{10, 10}, {10, 25}});

        Simulation sim; miles::map = {}; start(sim, 1769, 30);
        CHECK(slot(sim, 1, "Harpoon").path_points == 3 && slot(sim, 1, "SM-1").path_points == 0 && slot(sim, 1, "Mk46").path_points == 0);
        // Click and shoot stays as it was.
        const uint32_t straight = fire(sim, "Harpoon", {});
        CHECK(straight && std::abs(std::remainder(entity(sim, straight).heading_deg, 360.0)) < 2.0 && entity(sim, straight).missile_launch.path.empty());
        std::erase_if(sim.entities, [&](const Entity& e) { return e.id == straight; });

        // Over its points to the target, which it reaches from the last of them.
        const int loaded = slot(sim, 1, "Harpoon").ammo;
        uint32_t id = fire(sim, "Harpoon", dogleg);
        CHECK(id && slot(sim, 1, "Harpoon").ammo == loaded - 1 && std::abs(entity(sim, id).heading_deg - 45.0) < 1.0);
        const auto seen = [&](Side side) { const auto s = sim.build_snapshot(side); for (size_t i = 0; i < s.track_count; ++i) if (s.tracks[i].is_missile || side == Side::Red) if (s.tracks[i].route_count) return int(s.tracks[i].route_count); return 0; };
        CHECK(seen(Side::Blue) == 3 && seen(Side::Red) == 0); // Only its own side sees the path.
        double nearest[]{99, 99}, arrival = 0.0, switched = -1.0; bool hit = false; int wedges = 0;
        const double due = [&] { const auto s = sim.build_snapshot(Side::Blue); for (size_t i = 0; i < s.track_count; ++i) if (s.tracks[i].id == id) return double(s.tracks[i].missile_estimated_impact_sec); return 0.0; }();
        CHECK(std::abs(due - 40.3 / 561.0 * 3600.0) < 12.0);
        const int hull = entity(sim, 3).dp;
        for (double t = 0; t < 400 && entity(sim, id).alive; t += 0.1) {
            const auto& m = entity(sim, id);
            const double left = game_missile_guidance::remaining_nm(m.missile_launch, m.lon, m.lat);
            if (m.missile_seeker_emitting && switched < 0) switched = left;
            // The map shows its own side when it searches and where, and the other side nothing.
            if (const auto own = sim.build_snapshot(Side::Blue), other = sim.build_snapshot(Side::Red); true) {
                for (size_t i = 0; i < own.track_count; ++i) if (own.tracks[i].id == id) {
                    const auto& t = own.tracks[i];
                    CHECK((t.seeker == SeekerState::Searching) == (m.missile_guidance == MissileGuidance::Search) &&
                        (t.seeker == SeekerState::Locked) == (m.missile_guidance == MissileGuidance::Terminal));
                    if (t.seeker != SeekerState::Silent) { CHECK(t.seeker_half_deg == 45.0f && t.seeker_nm == 25.0f); wedges |= 1 << static_cast<int>(t.seeker); }
                }
                for (size_t i = 0; i < other.track_count; ++i) CHECK(other.tracks[i].seeker == SeekerState::Silent);
            }
            nearest[0] = std::min(nearest[0], std::hypot(east(m.lon) - 10, north(m.lat) - 10)); nearest[1] = std::min(nearest[1], std::hypot(east(m.lon) - 10, north(m.lat) - 25));
            arrival = m.heading_deg;
            sim.tick(0.1);
        }
        hit = entity(sim, 3).dp < hull;
        CHECK(wedges == 6); // It searched, then locked on.
        CHECK(std::abs(switched - 11.2) < 0.3); // On the last leg, or it would cut the corner.
        CHECK(nearest[0] < 0.1 && nearest[1] < 0.1 && hit && arrival > 285.0 && arrival < 310.0); // From the southeast.

        // When it starts to search is up to the player.
        const auto searches_after = [&](WeaponPath path) {
            Simulation s; miles::map = {}; start(s, 1769, 30);
            const uint32_t m = fire(s, "Harpoon", path); CHECK(m);
            while (entity(s, m).alive && !entity(s, m).missile_seeker_emitting) s.tick(0.1);
            return entity(s, m).missile_distance_travelled_nm;
        };
        auto early = dogleg; early.seeker_at = 1; CHECK(std::abs(searches_after(early) - 14.14) < 0.1);
        auto late = dogleg; late.seeker_at = SEEKER_AT_DISTANCE; late.seeker_nm = 6.0f; CHECK(std::abs(searches_after(late) - 34.3) < 0.5);
        auto direct = WeaponPath{}; direct.seeker_at = SEEKER_AT_DISTANCE; direct.seeker_nm = 8.0f; CHECK(std::abs(searches_after(direct) - 22.0) < 0.5);
        CHECK(std::abs(searches_after(dogleg) - 29.1) < 0.3 && std::abs(searches_after({}) - 10.0) < 0.5); // Left alone: a quarter of its range before the target, but not before the last leg.

        // Refused, and nothing is spent.
        const auto refused = [&](const char* name, const WeaponPath& path) { const int before = slot(sim, 1, name).ammo; return !fire(sim, name, path) && slot(sim, 1, name).ammo == before; };
        CHECK(refused("Harpoon", way({{0, 20}, {10, 10}}))); // Back on itself.
        CHECK(refused("Harpoon", way({{5, 5}, {5, 10}, {5, 15}, {5, 20}}))); // One too many.
        CHECK(refused("Harpoon", way({{30, 5}, {30, 40}}))); // 97 miles.
        CHECK(refused("Mk46", way({{1, 1}})));
        auto wrong = dogleg; to_east(wrong.lon[0]) = std::nanf(""); CHECK(refused("Harpoon", wrong));
        wrong = dogleg; wrong.seeker_at = 3; CHECK(refused("Harpoon", wrong));
        wrong = dogleg; wrong.count = MAX_WEAPON_POINTS + 1; CHECK(refused("Harpoon", wrong));

        // A torpedo on its wire, and a new path for it on the way.
        Simulation deep; miles::map = {}; start(deep, 685, 12);
        deep.torpedo_rules.wire = {}; // GR-087: a wire that never breaks.
        // GR-082: the frigate sees the target. The boat has to put up its mast to be told, now that it has no wire antenna out.
        for (auto& e : deep.entities) if (e.id == 1) { e.wire.streamed = false; e.radio_heard_sec = e.data_heard_sec = -1.0; }
        CHECK(!fire(deep, "48", way({{4, 4}, {4, 10}})));
        for (auto& e : deep.entities) if (e.id == 1) { e.vertical.domain = OperatingDomain::Periscope; e.vertical.em_mast_deployed = true; }
        for (int i = 0; i < 1000; ++i) deep.tick(0.25);
        CHECK(slot(deep, 1, "48").path_points == game_weapon_path::WIRE_POINTS);
        id = fire(deep, "48", way({{4, 4}, {4, 10}}));
        CHECK(id && std::abs(entity(deep, id).heading_deg - 45.0) < 1.0);
        while (entity(deep, id).missile_launch.path.size() == 2 && deep.sim_time < 3000) deep.tick(0.25);
        CHECK(std::hypot(east(entity(deep, id).lon) - 4, north(entity(deep, id).lat) - 4) < 0.1 && entity(deep, id).missile_guidance == MissileGuidance::Midcourse);
        CommandPacket turn{}; turn.controlled_id = 1; turn.torpedo_id = id; turn.set_path = 1; turn.path = way({{-3, 8}});
        deep.queue_command(Side::Red, turn); deep.tick(0.25); CHECK(entity(deep, id).missile_launch.path.size() == 1 && entity(deep, id).missile_launch.path[0].first == static_cast<float>(miles::at(4, 10).lon));
        deep.queue_command(Side::Blue, turn); deep.tick(0.25); CHECK(entity(deep, id).missile_launch.path[0].first == static_cast<float>(miles::at(-3, 8).lon));
        turn.path = way({{60, 60}}); deep.queue_command(Side::Blue, turn); deep.tick(0.25); CHECK(entity(deep, id).missile_launch.path[0].first == static_cast<float>(miles::at(-3, 8).lon)); // Too far.
        while (!entity(deep, id).missile_launch.path.empty() && deep.sim_time < 5000) deep.tick(0.25);
        CHECK(std::hypot(east(entity(deep, id).lon) + 3, north(entity(deep, id).lat) - 8) < 0.1);
        for (auto& e : deep.entities) if (e.id == id) e.munition.wire_guided = false;
        turn.path = way({{5, 9}});
        deep.queue_command(Side::Blue, turn); deep.tick(0.25); CHECK(entity(deep, id).missile_launch.path.empty());
    }
    // GR-044: unit, then mission, then side, for each setting on its own.
    {
        const uint32_t ships = doctrine_bit(DoctrineField::WeaponsSurface), radar = doctrine_bit(DoctrineField::Radar);
        Json file = scenario(Json::object({{"strategy", "none"}}), Json::array({unit(1, 1769, "BLUE", 0, 0, 0, 10), unit(2, 1769, "BLUE", 5, 0, 0, 10), unit(3, 130, "BLUE", 9, 0, 0, 5),
            unit(4, 1769, "BLUE", 14, 0, 0, 10), unit(5, 1769, "RED", 150, 0, 0, 10)}));
        file["sides"][0]["missions"] = Json::array({
            {{"name", "Screen"}, {"strategy", "asw_patrol"}, {"point", {{"x_nm", 10}, {"y_nm", 0}}}},
            {{"name", "Picket"}, {"strategy", "air_defense"}, {"point", {{"x_nm", 40}, {"y_nm", 0}}}, {"rules_of_engagement", {{"radar", "active"}, {"weapons_surface", "hold"}}}}});
        file["units"][0]["mission"] = "Picket"; file["units"][1]["mission"] = "Picket"; file["units"][2]["mission"] = "Picket"; file["units"][3]["mission"] = "Screen";
        file["units"][1]["rules_of_engagement"] = Json::object({{"weapons_surface", "free"}});
        file["units"][1]["emcon"] = Json::object({{"radar", "passive"}}); // Not what the mission says: its own.
        file["units"][4]["emcon"] = Json::object({{"radar", "passive"}}); // What it is told anyway.
        Simulation sim; miles::map = {};
        const bool loads = miles::load_json(sim, file, root);
        if (!loads) std::printf("%s\n", sim.load_error.c_str());
        CHECK(loads);
        const auto value = [&](uint32_t id, DoctrineField field) { return int(entity(sim, id).doctrine[field]); };
        const auto on = [&](uint32_t id) { return entity(sim, id).radar_active; };
        CHECK(value(1, DoctrineField::WeaponsSurface) == 0 && value(2, DoctrineField::WeaponsSurface) == 2 && value(4, DoctrineField::WeaponsSurface) == 1);
        CHECK(value(4, DoctrineField::WeaponsSubsurface) == 2 && value(1, DoctrineField::WeaponsSubsurface) == 0); // From the doctrine itself.
        CHECK(on(1) && !on(2) && on(3) && !on(4)); // Unit 3 is a submarine: the same rules for all.
        CHECK(entity(sim, 1).doctrine_own == 0 && entity(sim, 2).doctrine_own == (ships | radar) && entity(sim, 5).doctrine_own == 0);

        const auto rule = [&](DoctrineScope scope, uint32_t id, uint32_t set, uint32_t reset, DoctrineField field, int number, Side from = Side::Blue) {
            CommandPacket c{}; c.controlled_id = id; c.doctrine_scope = scope; c.doctrine_set = set; c.doctrine_reset = reset; c.doctrine[field] = static_cast<uint8_t>(number);
            sim.queue_command(from, c); sim.tick(0.1);
        };
        rule(DoctrineScope::Side, 0, radar, 0, DoctrineField::Radar, 0); // The side goes active.
        CHECK(on(4) && !on(2) && on(3) && !on(5));
        rule(DoctrineScope::Mission, 2, radar, 0, DoctrineField::Radar, 1); // The picket does not.
        CHECK(!on(1) && !on(3) && on(4));
        rule(DoctrineScope::Mission, 2, 0, radar, DoctrineField::Radar, 0); // Nor sets it any more.
        CHECK(on(1) && !on(2));
        rule(DoctrineScope::Unit, 2, 0, radar, DoctrineField::Radar, 0);
        CHECK(on(2) && entity(sim, 2).doctrine_own == ships);
        rule(DoctrineScope::Unit, 3, radar, 0, DoctrineField::Radar, 0); CHECK(entity(sim, 3).emcon_mode == EmconMode::Active); // Its own word counts.
        rule(DoctrineScope::Mission, 9, radar, 0, DoctrineField::Radar, 1); rule(DoctrineScope::Mission, 1, radar, 0, DoctrineField::Radar, 1, Side::Red);
        CHECK(on(1) && on(4)); // No such mission; not theirs.
        { // The old order for the whole unit makes it the unit's own.
            CommandPacket c{}; c.controlled_id = 4; c.target_heading_deg = 0; c.target_speed_kts = 10; c.emcon_order = EmconModeOrder::Passive;
            sim.queue_command(Side::Blue, c); sim.tick(0.1);
            CHECK(!on(4) && (entity(sim, 4).doctrine_own & radar));
            rule(DoctrineScope::Side, 0, radar, 0, DoctrineField::Radar, 1); rule(DoctrineScope::Side, 0, radar, 0, DoctrineField::Radar, 0);
            CHECK(!on(4) && on(1));
        }

        // Missions come and go during the game.
        StrategyPacket order; order.mission = NEW_MISSION; order.strategy = raid; set_text(order.name, "Picket");
        order.strategy.rules[DoctrineField::RoundsSurface] = 4; order.strategy.rules_set = doctrine_bit(DoctrineField::RoundsSurface);
        CHECK(sim.order_strategy(Side::Blue, order) && sim.missions[Side::Blue].size() == 3 && std::string(sim.missions[Side::Blue][2].name) == "Picket 2");
        StrategyPacket join; join.order = MissionOrder::Assign; join.mission = 3; join.unit = 1;
        CHECK(!sim.order_strategy(Side::Red, join) && sim.order_strategy(Side::Blue, join) && value(1, DoctrineField::RoundsSurface) == 4 && value(1, DoctrineField::WeaponsSurface) == 1);
        join.mission = 7; CHECK(!sim.order_strategy(Side::Blue, join));
        order.strategy.rules[DoctrineField::RoundsSurface] = 9; CHECK(!sim.order_strategy(Side::Blue, order));
        const auto mine = sim.build_snapshot(Side::Blue), theirs = sim.build_snapshot(Side::Red);
        SnapshotPacket received;
        const auto bytes = encode_snapshot(mine);
        CHECK(decode_snapshot(bytes.data(), bytes.size(), received) && received.missions.size() == 3 && received.missions[2].orders == sim.missions[Side::Blue][2].orders);
        CHECK(!decode_snapshot(bytes.data(), bytes.size() - 1, received) && theirs.missions.empty() && sim.build_debug_truth_snapshot().missions.empty());
        for (size_t i = 0; i < theirs.track_count; ++i) CHECK(theirs.tracks[i].mission == 0);
        StrategyPacket end; end.order = MissionOrder::Delete; end.mission = 3;
        CHECK(sim.order_strategy(Side::Blue, end) && sim.missions[Side::Blue].size() == 2 && entity(sim, 1).mission == 0 && value(1, DoctrineField::RoundsSurface) == 2);
        CHECK(!sim.order_strategy(Side::Blue, end));

        // Each mission is carried out by its own ships.
        bool screen = false, picket = false, late = false;
        file["sides"][0]["missions"][0]["point"]["y_nm"] = -40;
        play(file, 200, [&](const Simulation& game, int minute) {
            if (minute < 190) return;
            late = true;
            screen = std::hypot(east(entity(game, 4).lon) - 10, north(entity(game, 4).lat) + 40) < 20.5;
            picket = std::hypot(east(entity(game, 1).lon) - 40, north(entity(game, 1).lat)) < 10.5 && std::hypot(east(entity(game, 2).lon) - 40, north(entity(game, 2).lat)) < 10.5;
        });
        CHECK(late && screen && picket);

        // What a file must not say.
        const auto refuses = [&](auto change) { Json bad = file; change(bad); Simulation s; return !miles::load_json(s, bad, root); };
        CHECK(refuses([](Json& f) { f["units"][0]["mission"] = "Nobody knows"; }) && refuses([](Json& f) { f["units"][4]["mission"] = "Picket"; }));
        CHECK(refuses([](Json& f) { f["sides"][0]["missions"][1]["name"] = "Screen"; }) && refuses([](Json& f) { f["sides"][0]["missions"][0].erase("name"); }));
        CHECK(refuses([](Json& f) { f["sides"][0]["missions"][0].erase("point"); }) && refuses([](Json& f) { f["sides"][0]["missions"] = "Screen"; }));

        // The editor's side of it.
        const fs::path place = fs::temp_directory_path() / "harpoon_mission_test.json";
        std::ofstream(place) << file;
        auto d = ScenarioDocument::open(place, catalog_of_game);
        fs::remove(place);
        auto list = d.missions("BLUE");
        CHECK(list.size() == 2 && list[1].orders.rules_set == (radar | ships));
        set_text(list[1].name, "Radar picket"); list[1].orders.radius_nm = 6;
        CHECK(d.set_mission("BLUE", "Picket", list[1]) == "Radar picket" && (*d.unit(1))["mission"] == "Radar picket" && d.missions("BLUE")[1].orders.radius_nm == 6.0f);
        CHECK(d.set_mission("BLUE", "", list[1]) == "Radar picket 2" && d.missions("BLUE").size() == 3);
        Doctrine rules; CHECK(d.unit_rules(*d.unit(2), rules) == (ships | radar) && rules[DoctrineField::Radar] == 1 && rules[DoctrineField::WeaponsSurface] == 2);
        d.clear_rule(*d.unit(2), DoctrineField::Radar);
        rules = {}; CHECK(d.unit_rules(*d.unit(2), rules) == ships && rules[DoctrineField::Radar] == 0 && !d.unit(2)->contains("emcon"));
        d.remove_mission("BLUE", "Radar picket"); CHECK(!d.unit(1)->contains("mission") && d.missions("BLUE").size() == 2);
        CHECK(miles::load_json(sim, Json::parse(d.root().dump()), root));
    }
    // Every platform in the database follows its side and its mission in every setting,
    // whatever it is: ships, submarines, aircraft, drones.
    {
        const auto platforms = scenario_files::platforms(root);
        CHECK(platforms.size() > 20);
        Json file = scenario(Json::object({{"strategy", "none"}}), Json::array());
        file["map"] = {{"center_lat", 0.0}, {"center_lon", 0.0}}; // Open ocean.
        file["sides"][0]["rules_of_engagement"] = {{"weapons_air", "free"}, {"radar", "active"}, {"sonar", "active"}, {"rounds_surface", 3}, {"range_subsurface", 60}, {"withdraw_below", 20}};
        file["sides"][0]["missions"] = Json::array({ {{"name", "All"}, {"strategy", "none"}, {"rules_of_engagement", {{"radar", "intermittent"}, {"rounds_air", 1}}}} });
        uint32_t id = 0;
        for (const auto& [number, platform] : platforms) {
            ++id;
            Json one = unit(static_cast<int>(id), number, "BLUE", 30.0 * (id % 6), 30.0 * (id / 6), 0, 0);
            if (platform.domain == PlatformDomain::Air) { one["operating_domain"] = "AIR"; one["altitude_m"] = 300; one["navigation"]["speed_kts"] = std::min(60.0, platform.max_speed_kts); }
            file["units"].push_back(one);
        }
        Simulation sim; miles::map = {};
        const bool loads = miles::load_json(sim, file, root);
        if (!loads) std::printf("%s\n", sim.load_error.c_str());
        CHECK(loads && sim.entities.size() == platforms.size());
        int radars = 0, sonars = 0;
        const auto all_follow = [&](uint8_t mission) {
            const Doctrine wanted = game_doctrine::of_mission(sim.orders_for(Side::Blue, mission), sim.side_doctrine[Side::Blue]);
            for (const auto& e : sim.entities) {
                if (!(e.doctrine == wanted) || e.doctrine_own) std::printf("%s does not follow\n", e.name);
                CHECK(e.doctrine == wanted && e.doctrine_own == 0 && e.emcon_mode == static_cast<EmconMode>(wanted[DoctrineField::Radar]));
                for (const auto& r : e.radars) { CHECK(r.operating_mode == e.emcon_mode); ++radars; }
                for (const auto& s : e.sonars) if (s.active_capable) { CHECK(s.operating_mode == static_cast<EmconMode>(wanted[DoctrineField::Sonar])); ++sonars; }
            }
        };
        all_follow(0);
        for (uint32_t n = 1; n <= id; ++n) { StrategyPacket join; join.order = MissionOrder::Assign; join.mission = 1; join.unit = n; CHECK(sim.order_strategy(Side::Blue, join)); }
        all_follow(1);
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) { // One after the other, for the side and then for the mission.
            const auto& f = game_doctrine::fields()[i];
            for (const auto scope : {DoctrineScope::Side, DoctrineScope::Mission}) {
                CommandPacket c{}; c.controlled_id = scope == DoctrineScope::Mission ? 1 : 0; c.doctrine_scope = scope; c.doctrine_set = 1u << i;
                c.doctrine.value[i] = static_cast<uint8_t>(scope == DoctrineScope::Side ? f.max : f.min);
                sim.queue_command(Side::Blue, c); sim.tick(0.05);
                all_follow(1);
            }
        }
        CHECK(radars > 100 && sonars > 100);
    }
    // The computer holds back a shot without touching anybody's rules, which the player can
    // change at any time while it commands the unit.
    {
        Json file = scenario(Json::object({{"strategy", "none"}}), Json::array({unit(1, 1769, "BLUE", 0, 0, 0, 10), unit(2, 130, "BLUE", 5, 0, 0, 5)}));
        Simulation sim; miles::map = {}; CHECK(miles::load_json(sim, file, root));
        CommandPacket hold{}; hold.controlled_id = 1; hold.target_heading_deg = 0; hold.target_speed_kts = 10; hold.fire_hold = SwitchOrder::On;
        sim.queue_command(Side::Blue, hold); sim.tick(0.1);
        CHECK(!entity(sim, 1).fire_held); // Not an order for players.
        hold.by_computer = 1;
        sim.queue_command(Side::Blue, hold); sim.tick(0.1);
        CHECK(entity(sim, 1).fire_held && entity(sim, 1).doctrine_own == 0 && entity(sim, 1).doctrine[DoctrineField::WeaponsSurface] == 1);
        CommandPacket free{}; free.doctrine_scope = DoctrineScope::Side; free.doctrine_set = doctrine_bit(DoctrineField::WeaponsSurface); free.doctrine[DoctrineField::WeaponsSurface] = 2;
        sim.queue_command(Side::Blue, free); sim.tick(0.1);
        CHECK(entity(sim, 1).doctrine[DoctrineField::WeaponsSurface] == 2 && entity(sim, 2).doctrine[DoctrineField::WeaponsSurface] == 2);
    }
    // In every scenario, a side's units differ from it only where the file says so.
    for (const auto& folder : {root / "scenarios", root / "tests" / "scenarios"})
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.path().extension() != ".json") continue;
        std::ifstream input(entry.path());
        const Json file = Json::parse(input);
        Simulation sim; miles::map = {};
        CHECK(miles::load_json(sim, file, root));
        for (const auto& u : file["units"]) {
            const auto& e = entity(sim, u["unit_id"].get<uint32_t>());
            const bool says_so = u.contains("rules_of_engagement") || u.contains("emcon");
            if (e.doctrine_own && !says_so) std::printf("%s: %s\n", entry.path().filename().string().c_str(), e.name);
            CHECK(says_so || e.doctrine_own == 0);
            CHECK(u.value("emcon", Json::object()).count("inherit") == 0);
        }
    }
    // Orders that say whom they are about; and the older settings for radar and withdrawal.
    {
        DoctrineStyle s; CHECK(about(s, PlatformDomain::Surface) && about(s, PlatformDomain::Subsurface) && !about(s, PlatformDomain::Air));
        s.targets = TargetChoice::Submarines; CHECK(!about(s, PlatformDomain::Surface) && about(s, PlatformDomain::Subsurface) && about(s, PlatformDomain::Unknown));
        s.targets = TargetChoice::Ships; CHECK(about(s, PlatformDomain::Surface) && !about(s, PlatformDomain::Subsurface));
        s.targets = TargetChoice::Aircraft; CHECK(!about(s, PlatformDomain::Surface) && !about(s, PlatformDomain::Unknown));
        Json older = Json::object({{"definition", {{"key", "older"}, {"name", "Older"}, {"radar", "silent"}, {"withdraw_pct", 33}}}});
        const auto read_back = read(older, catalog_of_game);
        CHECK(read_back.rules[DoctrineField::WithdrawBelow] == 35 && read_back.rules[DoctrineField::Radar] == 1 && read_back.rules_set == (doctrine_bit(DoctrineField::WithdrawBelow) | doctrine_bit(DoctrineField::Radar)));
        auto written = write<Json>(read_back, catalog_of_game);
        CHECK(read(written, catalog_of_game) == read_back);
        CHECK(throws(Json::object({{"definition", {{"key", "older"}, {"name", "Older"}, {"withdraw_pct", 101}}}})));
        // Changing the doctrine takes its rules along and leaves the player's.
        Strategy orders; const auto *asw = catalog_of_game.find("asw_patrol"), *observe = catalog_of_game.find("observe");
        Catalog::choose(orders, nullptr, *asw);
        orders.rules[DoctrineField::ChaffReserve] = 3; orders.rules_set |= doctrine_bit(DoctrineField::ChaffReserve);
        Catalog::choose(orders, asw, *observe);
        CHECK(orders.rules_set == (observe->rules_set | doctrine_bit(DoctrineField::ChaffReserve)) && orders.rules[DoctrineField::WeaponsSubsurface] == 0 && orders.rules[DoctrineField::WithdrawBelow] == 70);
    }
    // The player's own file: kept beside the supplied one, checked, and never in the way of the game.
    {
        const fs::path place = fs::temp_directory_path() / "harpoon_doctrine_test";
        fs::remove_all(place); fs::create_directories(place / "config");
        const auto usual = std::exchange(player_folder::elsewhere(), place / "player");
        fs::copy_file(root / "config" / "doctrines.json", place / "config" / "doctrines.json");
        auto mine = Catalog::load(place);
        const size_t before = mine.list.size();
        Definition d; d.style = supplied("defend"); set_text(d.style.key, "strait"); set_text(d.style.name, "Hold the strait"); d.summary = "Mine."; d.radius_nm = 8; d.user = true;
        d.rules[DoctrineField::WithdrawBelow] = 0; d.rules_set = doctrine_bit(DoctrineField::WithdrawBelow);
        mine.list.push_back(d);
        mine.save_user(place);
        const auto again = Catalog::load(place);
        CHECK(again.list.size() == before + 1 && again.find("strait")->style == d.style && again.find("strait")->summary == "Mine." && again.find("strait")->radius_nm == 8.0f && again.find("strait")->user);
        CHECK(again.find("strait")->rules_set == d.rules_set && again.find("strait")->rules == d.rules);
        CHECK(!again.supplied(d.style) && again.supplied(supplied("raid")));
        std::ofstream(player_folder::doctrines(place)) << "{ broken";
        const auto broken = Catalog::load(place);
        CHECK(broken.list.size() == before && !broken.user_problem.empty());
        std::ofstream(player_folder::doctrines(place)) << R"({"doctrines":[{"key":"raid","name":"Mine"}]})"; // Would change what a scenario means.
        CHECK(!Catalog::load(place).user_problem.empty());
        fs::remove_all(place);
        player_folder::elsewhere() = usual;
        char field[8]; set_text(field, "\u00e9\u00e9\u00e9\u00e9"); CHECK(std::string(field).size() == 6); // Cut between letters.
    }

    // The files that come with the game: listed, loadable, and nothing else can be asked for.
    const auto list = scenario_files::list(root);
    // Players see these thirteen. Scenarios made for tests belong in tests/scenarios/.
    std::vector<std::string> listed;
    for (const auto& entry : list) if (!entry["user"].get<bool>()) listed.push_back(entry["file"]);
    CHECK(listed.size() == 13 && !scenario_files::find(root, "twoship.json"));
    CHECK(list[0]["file"] == "tutorial_1_ships.json" && list[1]["file"] == "tutorial_2_submarines.json" && list[2]["file"] == "tutorial_3_helicopters.json" && list[3]["file"] == "tutorial_4_mines.json" && list[4]["file"] == "tutorial_5_minesweeping.json");
    for (const auto& entry : list) {
        CHECK(!entry.contains("error") && !entry["title"].get<std::string>().empty());
        const auto path = scenario_files::find(root, entry["file"]);
        Simulation sim; miles::map = {}; CHECK(path && miles::load(sim, path->string().c_str()));
    }
    for (const char* bad : {"../README.md", "schema/scenario.schema.json", "user/../default.json", "/etc/passwd", "", "user/", "default"})
        CHECK(!scenario_files::find(root, bad));

    // The editor's document.
    const auto catalog = scenario_files::platforms(root);
    miles::map = ScenarioDocument::blank(catalog_of_game).chart();
    { // Units dropped from the palette: an aircraft goes aboard a ship of its side that takes it.
        auto d = ScenarioDocument::blank(catalog_of_game);
        const uint32_t frigate = d.add(catalog.at(1769), "BLUE", miles::at(1, 5)), enemy = d.add(catalog.at(1769), "RED", miles::at(30, 5)), boat = d.add(catalog.at(130), "BLUE", miles::at(20, 5));
        CHECK(d.takes(frigate, catalog.at(7542), "BLUE", catalog) && !d.takes(enemy, catalog.at(7542), "BLUE", catalog));
        CHECK(!d.takes(boat, catalog.at(7542), "BLUE", catalog) && !d.takes(frigate, catalog.at(1769), "BLUE", catalog) && !d.takes(999, catalog.at(7542), "BLUE", catalog));
        const uint32_t plane = d.add_aboard(catalog.at(7542), "BLUE", frigate);
        CHECK(ScenarioDocument::on_deck(*d.unit(plane)) && (*d.unit(plane))["based_on"] == frigate && (*d.unit(plane))["aircraft_status"] == "ready");
        for (const auto& found : d.check(root, catalog)) CHECK(!found.error);
    }
    { // Merchants sailing as real ships did keep clear of the coast of the game's own map for eight hours.
        std::ifstream input(root / "tests/scenarios/norwegian_sea_large.json");
        auto file = nlohmann::json::parse(input);
        auto& units = file["units"];
        for (size_t i = units.size(); i-- > 0;) if (units[i]["side"] != "NEUTRAL" || units[i]["unit_id"] < 300) units.erase(i);
        CHECK(units.size() == 36);
        auto coastline = std::make_shared<Coastline>();
        std::string problem;
        CHECK(coastline->load(root / "maps" / "regional" / "ne_10m_land.geojson", problem));
        Simulation sim; miles::map = {};
        CHECK(miles::load_json(sim, file, root));
        sim.coastline = coastline;
        while (sim.sim_time < 8 * 3600.0) sim.tick(0.5);
        for (const auto& ship : sim.entities) CHECK(ship.alive && ship.aground_until_sec < 0.0);
    }
    { // Real shipping (GR-091): neutral, moving as recorded, and without anything to know the real ship by.
        std::ifstream input(root / "scenarios" / "norwegian_sea_shipping.json");
        const auto file = nlohmann::json::parse(input);
        int merchants = 0, sailing = 0;
        for (const auto& u : file["units"]) {
            if (u["side"] != "NEUTRAL") continue;
            ++merchants;
            sailing += u.contains("route");
            const auto from = u["voyage"]["from"].get<std::string>(), to = u["voyage"]["to"].get<std::string>();
            CHECK(!from.empty() && !to.empty() && from != to); // A reason to be there.
            CHECK(catalog.at(u["ship_id"].get<int>()).country.starts_with("Civilian") && !u.contains("mmsi") && !u.contains("imo"));
        }
        CHECK(merchants == 20 && sailing == 11);
        CHECK(file["scenario"]["description"].get<std::string>().find("NLOD") != std::string::npos);
    }
    CHECK(catalog.at(1769).domain == PlatformDomain::Surface && catalog.at(685).domain == PlatformDomain::Subsurface && catalog.at(7542).domain == PlatformDomain::Air);
    {
        auto d = ScenarioDocument::blank(catalog_of_game);
        CHECK(d.check(root, catalog).front().error);
        const uint32_t ship = d.add(catalog.at(1769), "BLUE", miles::at(1.234, 5)), boat = d.add(catalog.at(130), "RED", miles::at(20, 5)), plane = d.add(catalog.at(7542), "BLUE", miles::at(2, 5));
        d.add(catalog.at(999000001), "NEUTRAL", miles::at(-20, 5));
        for (const auto& found : d.check(root, catalog)) CHECK(!found.error);
        ScenarioDocument::set_elevation(*d.unit(boat), PlatformDomain::Subsurface, -15);
        CHECK((*d.unit(boat))["operating_domain"] == "PERISCOPE" && ScenarioDocument::elevation(*d.unit(boat), PlatformDomain::Subsurface) == -15.0);
        for (const auto& found : d.check(root, catalog)) CHECK(!found.error);
        ScenarioDocument::set_elevation(*d.unit(boat), PlatformDomain::Subsurface, -5000);
        CHECK(d.check(root, catalog).front().error); // The game's own answer.
        d.set_strategy("RED", raid);
        d.set_rule(d.side("RED"), DoctrineField::WeaponsSurface, 1);
        CHECK(alike(d.strategy("RED"), raid));
        // Undo: quick changes to one thing count as one.
        const auto before = d.root();
        for (int speed : {1, 2, 3}) { d.begin("speed"); ScenarioDocument::set_speed(*d.unit(ship), speed); }
        d.begin("other"); d.remove(plane);
        CHECK(!d.unit(plane) && d.undo() && d.unit(plane) && d.undo() && d.root() == before && !d.undo() && d.redo() && ScenarioDocument::speed(*d.unit(ship)) == 3.0);
        // GR-050: on deck an aircraft is where its ship is, and leaves with her.
        {
            const auto rest = d.root();
            const uint32_t helicopter = d.add(catalog.at(7542), "BLUE", miles::at(3, 4));
            CHECK(catalog.at(7542).can_be_based && catalog.at(1769).takes_aircraft && !catalog.at(130).takes_aircraft && catalog.at(999000105).domain == PlatformDomain::Land);
            d.put_on_deck(*d.unit(helicopter), ship, "ready");
            CHECK(ScenarioDocument::on_deck(*d.unit(helicopter)) && d.place(*d.unit(helicopter)) == d.place(*d.unit(ship)));
            d.put_in_air(*d.unit(helicopter));
            CHECK(!ScenarioDocument::on_deck(*d.unit(helicopter)) && (*d.unit(helicopter))["altitude_m"] == 300.0 && (*d.unit(helicopter))["based_on"] == ship);
            const uint32_t other = d.copy(ship, miles::at(5, 5));
            d.put_on_deck(*d.unit(helicopter), other, "parked");
            d.remove(other);
            CHECK(!d.unit(helicopter) && d.root() == rest);
        }
        const uint32_t twin = d.copy(ship, miles::at(9, 9));
        CHECK(twin != ship && std::abs(east(d.place(*d.unit(twin)).lon) - 9.0) < 0.01 && std::abs(east(d.place(*d.unit(ship)).lon) - 1.23) < 0.01);
    }
    // A bearing just short of north, rounded, is a course that the game takes.
    {
        auto d = ScenarioDocument::blank(catalog_of_game);
        const uint32_t ship = d.add(catalog.at(1769), "BLUE", miles::at(0, 0));
        for (const auto& [given, kept] : {std::pair{360.0, 0.0}, {-90.0, 270.0}, {365.0, 5.0}, {359.0, 359.0}, {0.0, 0.0}}) {
            ScenarioDocument::set_course(*d.unit(ship), given);
            CHECK(ScenarioDocument::course(*d.unit(ship)) == kept);
        }
    }
    // GR-089: stations around a guide.
    {
        auto d = ScenarioDocument::blank(catalog_of_game);
        const uint32_t guide = d.add(catalog.at(1769), "BLUE", miles::at(10, 20)), escort = d.add(catalog.at(1769), "BLUE", miles::at(0, 0)), third = d.add(catalog.at(1769), "BLUE", miles::at(0, 5));
        const uint32_t enemy = d.add(catalog.at(1769), "RED", miles::at(90, 0)), aircraft = d.add(catalog.at(7542), "BLUE", miles::at(2, 5));
        ScenarioDocument::set_course(*d.unit(guide), 90.0); ScenarioDocument::set_speed(*d.unit(guide), 18.0);
        (*d.unit(escort))["route"] = Json::array({Json::object({{"x_nm", 40}, {"y_nm", 0}})});
        const auto plays = [&] { for (const auto& found : d.check(root, catalog)) if (found.error) return false; return true; };
        CHECK(d.set_station(escort, guide, 4.0, 90.0, true) && !d.unit(escort)->contains("route"));
        CHECK(std::abs(east(d.place(*d.unit(escort)).lon) - 0.0) < 0.01); // Stays where it is, unless told.
        d.start_in_station(escort, catalog); // Off the starboard beam of a guide steering east: south.
        CHECK(std::abs(east(d.place(*d.unit(escort)).lon) - 10.0) < 0.01 && std::abs(north(d.place(*d.unit(escort)).lat) - 16.0) < 0.01);
        CHECK(ScenarioDocument::course(*d.unit(escort)) == 90.0 && ScenarioDocument::speed(*d.unit(escort)) == 18.0);
        CHECK(d.set_station(third, escort, 3.0, 359.7, false)); // North of the escort, and never 360.
        CHECK((*d.unit(third))["follow"]["bearing_deg"] == 0.0 && (*d.unit(third))["follow"]["bearing_true"] == true);
        CHECK(d.set_station(aircraft, guide, 5.0, 0.0, true)); d.start_in_station(aircraft, catalog);
        CHECK(std::abs(east(d.place(*d.unit(aircraft)).lon) - 15.0) < 0.1 && ScenarioDocument::speed(*d.unit(aircraft)) == 90.0);
        CHECK(!d.set_station(guide, third, 3.0, 0.0, true) && !d.set_station(guide, guide, 3.0, 0.0, true) && !d.set_station(enemy, guide, 3.0, 0.0, true));
        CHECK(plays());
        Simulation sim; miles::map = {};
        CHECK(miles::load_json(sim, nlohmann::json::parse(d.root().dump()), root));
        CHECK(entity(sim, escort).following == std::vector<uint32_t>{guide} && entity(sim, escort).station == Station::Relative && entity(sim, third).station == Station::True);
        // A copy does not take the same place, and nobody follows a unit that is gone.
        CHECK(!d.unit(d.copy(escort, miles::at(0, 40)))->contains("follow"));
        d.put_on_deck(*d.unit(aircraft), guide, "parked");
        CHECK(d.followers(guide) == std::vector<uint32_t>{escort} && d.followers(enemy).empty());
        d.remove(guide);
        CHECK(!d.unit(escort)->contains("follow") && ScenarioDocument::has_station(*d.unit(third)) && plays());
        (*d.unit(third))["follow"] = {{"units", Json::array({escort, enemy})}, {"distance_nm", 2.0}};
        d.nobody_follows(enemy);
        CHECK(ScenarioDocument::followed(*d.unit(third)) == std::vector<uint32_t>{escort} && plays());
    }
    // Every shipped scenario survives being opened and saved, and means the same.
    const fs::path folder = fs::temp_directory_path() / "harpoon_scenario_tools_test";
    fs::remove_all(folder);
    for (const auto& entry : list) {
        const auto path = *scenario_files::find(root, entry["file"]);
        auto d = ScenarioDocument::open(path, catalog_of_game);
        for (auto& u : d.units()) { const auto at = d.place(u); d.set_place(u, at); CHECK(d.place(u) == at); }
        for (const auto& c : d.check(root, catalog)) CHECK(!c.error);
        d.save(folder / path.filename());
        Simulation one, two; miles::map = {};
        CHECK(miles::load(one, path.string().c_str(), root) && miles::load(two, (folder / path.filename()).string().c_str(), root));
        CHECK(one.entities.size() == two.entities.size());
        for (size_t i = 0; i < one.entities.size(); ++i) {
            const auto &a = one.entities[i], &b = two.entities[i];
            CHECK(a.id == b.id && a.side == b.side && geo::distance(a, b) < 0.02 && a.speed_kts == b.speed_kts &&
                  a.vertical.domain == b.vertical.domain && a.doctrine_own == b.doctrine_own &&
                  std::equal(std::begin(a.doctrine.value), std::end(a.doctrine.value), std::begin(b.doctrine.value)));
        }
    }
    // GR-095: lanes, military areas, and merchants that keep to the one and out of the other.
    {
        SeaUse use;
        std::string problem;
        CHECK(use.load(root / "maps" / "regional" / "sea_use.json", problem));
        CHECK(use.lanes.size() > 150 && use.areas.size() > 400 && use.traffic.size() > 200 && use.ports.size() > 900);
        // Andfjord is a Norwegian range, W-122 off North Carolina only an exercise area, the middle of the Atlantic neither.
        CHECK(use.area_at({16.8, 69.4}, true) && use.area_at({-75.0, 33.5}) && !use.area_at({-75.0, 33.5})->strong && !use.area_at({-75.0, 33.5}, true) && !use.area_at({-40.0, 45.0}));
        CHECK(use.nearest({4.1, 61.5}).nm < 3.0 && use.lanes[use.nearest({4.1, 61.5}).lane].kind == SeaUse::LaneKind::Recommended);
        CHECK(std::abs(SeaUse::miles({179.5, 0.0}, {-179.5, 0.0}) - 60.0) < 0.1 && std::abs(SeaUse::bearing({179.5, 0.0}, {-179.5, 0.0}) - 90.0) < 0.1);
        auto coastline = std::make_shared<Coastline>();
        CHECK(coastline->load(root / "maps" / "regional" / "ne_10m_land.geojson", problem));
        SeaDepths depths;
        CHECK(depths.load(root / SeaDepths::MAP_FILE, problem));
        const scenario_shipping::Sea sea{use, *coastline, &depths};
        for (const auto& [lat, lon] : {std::pair{61.3, 3.5}, std::pair{12.5, 47.0}, std::pair{33.0, -76.5}, std::pair{25.5, 56.5}}) {
            auto d = ScenarioDocument::blank(catalog_of_game);
            d.section("map")["center_lat"] = lat; d.section("map")["center_lon"] = lon;
            scenario_shipping::Order order{-180.0, -150.0, 180.0, 150.0, 14, 5, 7};
            const auto added = scenario_shipping::add(d, catalog, sea, order);
            CHECK(added.merchants >= 12 && added.fishing >= 4 && d.units().size() == static_cast<size_t>(added.merchants + added.fishing));
            miles::map = d.chart();
            int voyages = 0;
            for (const auto& u : d.units()) {
                const auto at = d.place(u);
                const auto p = at;
                const bool boat = catalog.at(u["ship_id"].get<int>()).name == "Generic Fishing Trawler";
                CHECK(std::abs(east(at.lon)) <= 180.0 && std::abs(north(at.lat)) <= 150.0 && !use.area_at(p, true) && !coastline->is_land(p.lat, p.lon));
                const double off = use.nearest(p).nm;
                CHECK(boat ? off >= scenario_shipping::FISHING_LANE_NM : off < 8.0);
                CHECK(u["route"].size() <= MAX_ROUTE_POINTS && boat == u.contains("route_repeat"));
                voyages += u.contains("voyage") && u["voyage"].contains("to");
            }
            CHECK(voyages > added.fishing + added.merchants / 2);
            // The same again with the same number; other ships with another.
            auto again = ScenarioDocument::blank(catalog_of_game), other = again;
            for (auto* e : {&again, &other}) { e->section("map")["center_lat"] = lat; e->section("map")["center_lon"] = lon; }
            scenario_shipping::add(again, catalog, sea, order);
            order.seed = 8;
            scenario_shipping::add(other, catalog, sea, order);
            CHECK(again.root() == d.root() && other.root() != d.root());
            Simulation sim; miles::map = {};
            CHECK(miles::load_json(sim, nlohmann::json::parse(d.root().dump()), root));
            sim.coastline = coastline;
            for (int second = 0; second < 6 * 3600; ++second) sim.tick(1.0);
            for (const auto& e : sim.entities) {
                CHECK(e.alive && e.aground_until_sec < 0.0);
                const auto p = geo::place(e);
                if (std::string(e.name).starts_with("M")) CHECK(use.nearest(p).nm < 12.0);
            }
        }
        // Where there is no lane there are no merchants, only boats.
        auto far = ScenarioDocument::blank(catalog_of_game);
        far.section("map")["center_lat"] = 57.0; far.section("map")["center_lon"] = -14.0;
        const auto none = scenario_shipping::add(far, catalog, sea, {-60.0, -60.0, 60.0, 60.0, 5, 2, 1});
        CHECK(none.merchants == 0 && none.fishing == 2);
        // A convoy joins the lane through the Gulf of Aden and follows it, either way.
        const SeaUse::Point ship{47.0, 12.6};
        const auto lane = use.nearest(ship);
        for (const bool forward : {true, false}) {
            const auto way = scenario_shipping::along(sea, ship, lane, forward, 3);
            CHECK(way.size() >= 3 && way.size() <= MAX_ROUTE_POINTS + 1 && way.front().lon == ship.lon);
            double nm = 0.0;
            for (size_t i = 1; i < way.size(); ++i) { nm += SeaUse::miles(way[i - 1], way[i]); CHECK(scenario_shipping::clear(*coastline, way[i - 1], way[i]) && use.nearest(way[i]).nm < 5.0); }
            CHECK(nm > 200.0);
        }
    }
    // Rules of engagement of an older file move to their new name when changed.
    {
        fs::create_directories(folder);
        auto old = scenario(Json::object({{"weapons_air", "tight"}}), Json::array({unit(1, 1769, "BLUE", 0, 0, 0, 5)}));
        old["sides"][0].erase("rules_of_engagement"); old["note"] = "kept";
        std::ofstream(folder / "old.json") << old;
        auto d = ScenarioDocument::open(folder / "old.json", catalog_of_game);
        d.set_rule(d.side("BLUE"), DoctrineField::Evade, 0);
        CHECK(!d.side("BLUE").contains("doctrine") && d.side("BLUE")["rules_of_engagement"]["weapons_air"] == "tight" && d.side("BLUE")["rules_of_engagement"]["evade"] == false);
        CHECK(d.root()["note"] == "kept");
        std::ofstream(folder / "bad.json") << "{\"units\": 5}";
        bool refused = false; try { ScenarioDocument::open(folder / "bad.json", catalog_of_game); } catch (const std::exception&) { refused = true; }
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
