#pragma once
// GR-097: makes a scenario by chance. A RED ship with a convoy, on a ferry run or on patrol near a shipping
// lane, which may hide among the merchants there, and a BLUE frigate that has to find it.
#include "geo.hpp"
#include "game_hailing.hpp"
#include "player_folder.hpp"
#include "scenario_shipping.hpp"
#include <filesystem>
#include <optional>
#include <random>

namespace scenario_hunt {

using Json = ScenarioDocument::Json;
enum class Task { Any, Convoy, Ferry, Patrol };
struct Order { Task task = Task::Any; uint32_t seed = 1; };

inline bool parse(const std::string& text, Task& task) {
    if (text == "any") task = Task::Any;
    else if (text == "convoy") task = Task::Convoy;
    else if (text == "ferry") task = Task::Ferry;
    else if (text == "patrol") task = Task::Patrol;
    else return false;
    return true;
}

struct Waters { const char* name; double lat, lon; }; // Near a lane, with room on both sides.
inline constexpr Waters WATERS[] = {{"the Gulf of Aden", 12.4, 47.5}, {"the Norwegian Sea", 61.6, 3.6}, {"the South China Sea", 11.5, 111.5}, {"the Gulf of Oman", 24.6, 58.8},
    {"the western Mediterranean", 37.3, 3.0}, {"the Bay of Biscay", 45.8, -7.5}, {"the Atlantic off North Carolina", 33.2, -75.8}, {"the sea south of Sri Lanka", 5.5, 81.5}, {"the Luzon Strait", 20.6, 120.6}};

// Throws std::runtime_error when nothing suitable is found, which needs a damaged database or map.
inline ScenarioDocument make(const std::map<int, scenario_files::Platform>& catalog, game_strategy::Catalog doctrines, const scenario_shipping::Sea& sea, const Order& order) {
    std::mt19937 dice(order.seed);
    const auto chance = [&](double low, double high) { return low + (high - low) * static_cast<double>(dice()) / 4294967296.0; };
    const auto platform = [&](const std::string& name) -> const scenario_files::Platform& {
        for (const auto& [id, p] : catalog) if (p.name.starts_with(name)) return p;
        throw std::runtime_error("the database has no " + name);
    };
    const Task task = order.task != Task::Any ? order.task : static_cast<Task>(1 + dice() % 3);
    for (int tries = 0; tries < 60; ++tries) {
        const Waters& where = WATERS[dice() % std::size(WATERS)];
        const auto lane = sea.use.nearest({where.lon + chance(-0.6, 0.6), where.lat + chance(-0.4, 0.4)});
        ScenarioDocument d = ScenarioDocument::blank(doctrines);
        d.section("map")["center_lat"] = std::round(lane.at.lat * 1000.0) / 1000.0;
        d.section("map")["center_lon"] = std::round(lane.at.lon * 1000.0) / 1000.0;
        const geo::Place center{d.center_lon(), d.center_lat()};
        const auto& line = sea.use.lanes[lane.lane].line;
        const double course = SeaUse::bearing(line[lane.leg], line[lane.leg + 1]) + (dice() & 1u ? 180.0 : 0.0);
        // A place so far along the lane and to the side of it.
        const auto beside = [&](double ahead, double side) {
            return geo::moved(center, geo::along(course, ahead) + geo::along(course + 90.0, side));
        };
        const auto wet = [&](ScenarioDocument::Place p, double nm) { return scenario_shipping::open_water(sea.coast, p, nm) && !sea.use.area_at(p, true); };
        const auto free = [&](ScenarioDocument::Place a, ScenarioDocument::Place b) { return scenario_shipping::clear(sea.coast, a, b); };

        const double side = chance(8.0, 16.0) * (dice() & 1u ? 1.0 : -1.0);
        const auto start = beside(task == Task::Patrol ? chance(-15.0, 15.0) : chance(-75.0, -45.0), side);
        const auto goal = beside(task == Task::Convoy ? chance(110.0, 160.0) : chance(50.0, 80.0), side * chance(0.6, 1.0));
        const auto hunter = beside(chance(-20.0, 40.0), -std::copysign(chance(50.0, 70.0), side));
        if (!wet(start, 6.0) || !wet(hunter, 5.0) || (task != Task::Patrol && (!wet(goal, 4.0) || !free(start, goal)))) continue;

        // Only where hiding is possible at all; whether it does is another matter.
        if (task != Task::Patrol && sea_way::through_lane(sea.use, &sea.coast, start, goal).empty()) continue;

        const char* const raiders[] = {"Krivak I", "Jiangkai II", "Luyang III", "Buyan-M"};
        const auto& raider = platform(raiders[dice() % std::size(raiders)]);
        const bool hides = dice() % 4 != 0;
        const auto point = [](ScenarioDocument::Place p, const RouteOrders& orders = {}) { return game_route::write<Json>(p.lon, p.lat, orders); };
        const auto put = [&](const scenario_files::Platform& kind, const char* name, const char* of, ScenarioDocument::Place at, double knots) -> uint32_t {
            const uint32_t id = d.add(kind, of, at);
            auto& unit = *d.unit(id);
            unit["name"] = name;
            ScenarioDocument::set_speed(unit, std::min(knots, kind.max_speed_kts));
            return id;
        };
        std::string told;
        RouteOrders stop{};
        stop.set_speed = 1; stop.hold_min = game_route::MAX_HOLD_MIN;
        if (task == Task::Convoy) {
            const uint32_t guide = put(platform("Generic Coastal Cargo Ship"), "Sokol", "RED", start, 12.0);
            auto& unit = *d.unit(guide);
            unit["route"].push_back(point(goal, stop));
            ScenarioDocument::set_course(unit, std::round(SeaUse::bearing(start, goal)));
            if (hides) unit["hides_in_traffic"] = true;
            for (const auto& [kind, name, nm] : {std::tuple{&platform("Generic Product Tanker"), "Iskra", 2.0}, std::tuple{&raider, "Grom", 4.0}}) {
                auto& other = *d.unit(put(*kind, name, "RED", geo::ahead(start, course + 180.0, nm), 12.0));
                ScenarioDocument::set_course(other, std::fmod(std::round(course) + 360.0, 360.0));
                other["follow"] = {{"units", Json::array({guide})}, {"distance_nm", nm}};
            }
            told = "RED is moving two cargo ships and a warship through here. Find them among the merchants and stop them.";
            d.side("RED")["briefing"] = "Bring Sokol and Iskra to their port. Grom escorts them. Do not start a fight.";
        } else if (task == Task::Ferry) {
            auto& unit = *d.unit(put(raider, "Grom", "RED", start, 14.0));
            unit["route"].push_back(point(goal));
            unit["route"].push_back(point(start));
            unit["route_repeat"] = true;
            ScenarioDocument::set_course(unit, std::round(SeaUse::bearing(start, goal)));
            if (hides) unit["hides_in_traffic"] = true;
            told = "A RED warship carries supplies back and forth between two places near here. Find it.";
            d.side("RED")["briefing"] = "Grom carries supplies between two anchorages. Do not be noticed.";
        } else {
            const auto* known = d.doctrines.find("surface_patrol");
            if (!known) throw std::runtime_error("there is no doctrine 'surface_patrol'");
            Mission mission;
            game_strategy::set_text(mission.name, "Patrol the lane");
            mission.orders.style = known->style;
            const auto middle = beside(0.0, side * 0.4);
            geo::put(mission.orders, middle);
            mission.orders.radius_nm = 35.0f; mission.orders.pursuit_nm = 15.0f;
            const std::string name = d.set_mission("RED", "", mission);
            auto& unit = *d.unit(put(raider, "Grom", "RED", start, 12.0));
            unit["mission"] = name;
            ScenarioDocument::set_course(unit, std::fmod(std::round(course) + 360.0, 360.0));
            if (hides) unit["hides_in_traffic"] = true;
            d.set_rule(d.side("RED"), DoctrineField::WeaponsSurface, static_cast<uint8_t>(WeaponControlStatus::Tight));
            told = "A RED warship patrols here and may attack. Find it before it finds you.";
            d.side("RED")["briefing"] = "Patrol the shipping lane. Attack BLUE warships that you have identified.";
        }
        // GR-103: a ship that hides sends a merchant's name, or the only one without would be it.
        if (hides) d.set_rule(d.side("RED"), DoctrineField::AnswerCalls, static_cast<uint8_t>(game_hailing::Answer::Lie));
        const uint32_t frigate = put(platform("FFG 7 Oliver Hazard Perry"), "USS Carter Hall", "BLUE", hunter, 14.0);
        ScenarioDocument::set_course(*d.unit(frigate), std::round(SeaUse::bearing(hunter, center)));
        d.add_aboard(platform("SH-60B Seahawk"), "BLUE", frigate);
        for (auto& unit : d.units()) if (ScenarioDocument::on_deck(unit)) unit["name"] = "Hall Seahawk";
        d.side("BLUE")["briefing"] = told + " It may sail in the shipping lane like everybody else, but it is not one of them: look for a ship without a radar or an AIS signal, for ships that keep company, "
            "and for one whose course does not fit its voyage. AIS can lie. Most ships here are neutral. Identify before you fire. F6 launches the Seahawk.";
        const auto added = scenario_shipping::add(d, catalog, sea, {-130.0, -110.0, 130.0, 110.0, 14, 5, static_cast<uint32_t>(dice())});
        if (added.merchants < 8) continue;
        auto& about = d.section("scenario");
        about["id"] = "random_hunt";
        about["title"] = std::string("Hunt in ") + where.name;
        about["description"] = std::string("Made by chance, number ") + std::to_string(order.seed) + ". One BLUE frigate looks for a RED ship among neutral shipping in " + where.name + ".";
        return d;
    }
    throw std::runtime_error("no suitable place was found");
}
inline constexpr const char* FILE_NAME = "random_hunt.json";

// Written among the player's own scenarios, to be played again or changed in the editor. Throws std::runtime_error.
inline std::filesystem::path write(const std::filesystem::path& root, Task task, std::optional<uint64_t> seed = {}) {
    SeaUse use;
    Coastline coast;
    SeaDepths depths;
    std::string problem;
    if (!use.load(root / SeaUse::MAP_FILE, problem) || !coast.load(root / "maps" / "regional" / "ne_10m_land.geojson", problem)) throw std::runtime_error(problem);
    const bool deep = depths.load(root / SeaDepths::MAP_FILE, problem);
    const uint32_t number = seed ? static_cast<uint32_t>(*seed) : std::random_device{}();
    auto made = make(scenario_files::platforms(root), game_strategy::Catalog::load(root), {use, coast, deep ? &depths : nullptr}, {task, number});
    const auto file = player_folder::scenarios(root) / FILE_NAME;
    std::filesystem::create_directories(file.parent_path());
    made.save(file);
    return file;
}

}
