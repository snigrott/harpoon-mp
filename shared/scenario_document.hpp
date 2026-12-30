#pragma once

#include "game_doctrine.hpp"
#include "game_strategy.hpp"
#include "scenario_files.hpp"
#include "sim_core.hpp"
#include "units.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

// GR-038: a scenario being edited. It works on the file's own JSON, so everything
// the editor does not know stays as the author wrote it.
class ScenarioDocument {
public:
    using Json = nlohmann::ordered_json;
    static constexpr const char* SIDES[3] = {"BLUE", "RED", "NEUTRAL"};

    static ScenarioDocument blank(game_strategy::Catalog doctrines) {
        ScenarioDocument d;
        d.doctrines = std::move(doctrines);
        d.root_ = {{"schema_version", "1.1"},
            {"scenario", {{"id", "new"}, {"title", "New scenario"}, {"description", ""}}},
            {"environment", {{"sea_state", 2}, {"visibility_percent", 80}, {"thermal_layer", "moderate"},
                {"game_sensor_environment", {{"rain", "none"}, {"terrain_screens", Json::array()}}}, {"game_surface_horizon_scale_nm", 8.8}}},
            {"map", {{"coordinate_system", "WGS84"}, {"center_lat", 61.2847}, {"center_lon", 2.8618}, {"distance_unit", "nm"}}},
            {"sides", Json::array()}, {"units", Json::array()}};
        d.relations("BLUE") = {{"RED", "hostile"}, {"NEUTRAL", "neutral"}};
        d.relations("RED") = {{"BLUE", "hostile"}, {"NEUTRAL", "neutral"}};
        d.side("NEUTRAL");
        return d;
    }

    // Throws when the file cannot be read as a scenario at all.
    static ScenarioDocument open(const std::filesystem::path& path, game_strategy::Catalog doctrines) {
        std::ifstream input(path);
        if (!input) throw std::runtime_error("cannot open " + path.string());
        ScenarioDocument d;
        d.doctrines = std::move(doctrines);
        d.root_ = Json::parse(input);
        if (!d.root_.is_object()) throw std::runtime_error("this is not a scenario file");
        if (!d.root_.contains("units")) d.root_["units"] = Json::array();
        if (!d.root_["units"].is_array()) throw std::runtime_error("\"units\" must be a list");
        for (const auto& unit : d.root_["units"])
            if (!unit.is_object() || !(on_deck(unit) || (unit.contains("position") && unit["position"].is_object())) || !unit.contains("ship_id") || !unit["ship_id"].is_number_integer())
                throw std::runtime_error("every unit needs a ship_id and a position");
        for (const char* key : {"scenario", "environment", "map"})
            if (!d.root_.contains(key) || !d.root_[key].is_object()) d.root_[key] = Json::object();
        if (!d.root_.contains("sides") || !d.root_["sides"].is_array()) d.root_["sides"] = Json::array();
        // The same numbers as the game would give.
        std::set<uint32_t> used;
        for (const auto& unit : d.root_["units"]) if (unit.contains("unit_id")) used.insert(unit["unit_id"].get<uint32_t>());
        uint32_t next = 1;
        for (auto& unit : d.root_["units"])
            if (!unit.contains("unit_id")) { while (used.count(next)) ++next; used.insert(next); unit["unit_id"] = next; }
        return d;
    }

    // A failed save leaves the old file as it was.
    void save(const std::filesystem::path& path) const {
        std::filesystem::create_directories(path.parent_path());
        auto temporary = path;
        temporary += ".tmp";
        {
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            output << root_.dump(2, ' ', false, Json::error_handler_t::replace) << '\n';
            if (!output.flush()) throw std::runtime_error("cannot write " + path.string());
        }
        std::error_code error;
        std::filesystem::rename(temporary, path, error);
        if (error) { std::filesystem::remove(temporary); throw std::runtime_error("cannot write " + path.string() + ": " + error.message()); }
    }

    // A file name that works on every system.
    static std::string file_name(const std::string& title) {
        std::string name;
        for (const char c : title) {
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) name += c;
            else if (c >= 'A' && c <= 'Z') name += static_cast<char>(c + 32);
            else if (!name.empty() && name.back() != '_') name += '_';
        }
        while (!name.empty() && name.back() == '_') name.pop_back();
        name = name.substr(0, 60);
        // Windows reserves these.
        static const std::set<std::string> reserved{"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "lpt1", "lpt2", "lpt3"};
        return name.empty() || reserved.count(name) ? "scenario" + (name.empty() ? "" : "_" + name) : name;
    }

    game_strategy::Catalog doctrines; // Those it may name without spelling them out.
    const Json& root() const { return root_; }
    Json& section(const char* key) { return root_[key]; }
    Json& units() { return root_["units"]; }

    // Undo. Quick changes to the same thing count as one.
    void begin(const std::string& what) {
        const bool same = !what.empty() && what == last_;
        last_ = what;
        redo_.clear();
        if (same) return;
        undo_.push_back(root_);
        if (undo_.size() > 100) undo_.erase(undo_.begin());
    }
    void pause() { last_.clear(); } // The next change is a new one.
    bool undo() { return swap(undo_, redo_); }
    bool redo() { return swap(redo_, undo_); }
    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }

    Json& side(const std::string& id) {
        for (auto& entry : root_["sides"]) if (entry.is_object() && entry.value("id", std::string{}) == id) return entry;
        root_["sides"].push_back({{"id", id}, {"name", id.substr(0, 1) + lower(id.substr(1))}});
        return root_["sides"].back();
    }
    Json& relations(const std::string& id) {
        auto& entry = side(id);
        if (!entry.contains("relations") || !entry["relations"].is_object()) entry["relations"] = Json::object();
        return entry["relations"];
    }
    Strategy strategy(const std::string& id) {
        auto& entry = side(id);
        if (!entry.contains("doctrine")) return {};
        auto copy = entry["doctrine"];
        return game_strategy::read(copy, doctrines);
    }
    void set_strategy(const std::string& id, const Strategy& strategy) {
        move_old_rules(side(id));
        if (game_strategy::nothing_ordered(strategy)) side(id).erase("doctrine");
        else side(id)["doctrine"] = game_strategy::write<Json>(strategy, doctrines);
    }
    // GR-044. Missions of a side, in the order of the file. Units name theirs.
    std::vector<Mission> missions(const std::string& id) {
        auto& entry = side(id);
        return entry.contains("missions") ? game_strategy::read_missions(entry["missions"], doctrines) : std::vector<Mission>{};
    }
    // Replaces the mission of that name, or adds one. Returns the name it got.
    std::string set_mission(const std::string& id, const std::string& before, Mission mission) {
        auto& entry = side(id);
        if (!entry.contains("missions") || !entry["missions"].is_array()) entry["missions"] = Json::array();
        auto& list = entry["missions"];
        size_t at = list.size();
        std::set<std::string> taken;
        for (size_t i = 0; i < list.size(); ++i) {
            const std::string name = list[i].value("name", std::string{});
            if (name == before && !before.empty()) at = i; else taken.insert(name);
        }
        if (at == list.size() && at >= MAX_MISSIONS) throw std::runtime_error("a side has at most " + std::to_string(MAX_MISSIONS) + " missions");
        if (!mission.name[0]) game_strategy::set_text(mission.name, "Mission");
        const std::string wanted = mission.name;
        for (int n = 2; taken.count(mission.name); ++n) game_strategy::number_name(mission.name, wanted, n);
        auto written = game_strategy::write_mission<Json>(mission, doctrines);
        if (at == list.size()) list.push_back(std::move(written)); else list[at] = std::move(written);
        if (!before.empty() && before != mission.name)
            for (auto& unit : root_["units"]) if (unit.value("side", std::string{}) == id && unit.value("mission", std::string{}) == before) unit["mission"] = std::string(mission.name);
        return mission.name;
    }
    void remove_mission(const std::string& id, const std::string& name) {
        auto& entry = side(id);
        if (!entry.contains("missions")) return;
        auto& list = entry["missions"];
        for (size_t i = 0; i < list.size(); ++i) if (list[i].value("name", std::string{}) == name) { list.erase(i); break; }
        if (list.empty()) entry.erase("missions");
        for (auto& unit : root_["units"]) if (unit.value("side", std::string{}) == id && unit.value("mission", std::string{}) == name) unit.erase("mission");
    }
    // What a side has where it sets nothing itself (GR-104).
    Doctrine side_rules(const std::string& id) const { return doctrines.side_rules(game_strategy::Catalog::style_of(nlohmann::json(root_), id), id == "NEUTRAL"); }
    // What a unit follows where it sets nothing itself.
    struct Above { std::string mission; Strategy orders; Doctrine side; };
    Above above(const Json& unit) {
        const std::string id = unit.value("side", std::string("NEUTRAL"));
        Above a;
        a.side = side_rules(id);
        a.orders = strategy(id);
        if (const std::string name = unit.value("mission", std::string{}); !name.empty())
            for (const auto& m : missions(id)) if (name == m.name) { a.mission = name; a.orders = m.orders; }
        read_rules(side(id), a.side);
        return a;
    }
    // A unit's rules of engagement in effect; returns which of them are its own.
    uint32_t unit_rules(const Json& unit, Doctrine& rules) {
        const Above a = above(unit);
        uint32_t own = read_rules(unit, rules);
        // As the game reads it: a starting state that differs from the orders is the unit's own.
        const auto emcon = unit.value("emcon", Json::object());
        for (const auto field : {DoctrineField::Radar, DoctrineField::Sonar}) {
            const char* key = game_doctrine::info(field).key;
            if ((own & doctrine_bit(field)) || !emcon.is_object() || !emcon.contains(key)) continue;
            Doctrine start;
            Json one = Json::object();
            one[key] = emcon[key];
            game_doctrine::read(one, start);
            if (start[field] == game_doctrine::inherited(field, a.orders, a.side)) continue;
            rules[field] = start[field];
            own |= doctrine_bit(field);
        }
        game_doctrine::inherit(rules, own, a.orders, a.side);
        return own;
    }
    // Settings a side or unit gives itself; the rest keep the value they have.
    uint32_t read_rules(const Json& entry, Doctrine& doctrine) const {
        uint32_t given = 0;
        if (entry.contains("doctrine")) { auto old = entry["doctrine"]; game_strategy::read(old, doctrines); given |= game_doctrine::read(old, doctrine); }
        if (entry.contains("rules_of_engagement")) given |= game_doctrine::read(entry["rules_of_engagement"], doctrine);
        return given;
    }
    void set_rule(Json& entry, DoctrineField field, uint8_t value) {
        move_old_rules(entry);
        forget_start(entry, field);
        entry["rules_of_engagement"][game_doctrine::info(field).key] = game_doctrine::written<Json>(field, value);
    }
    void clear_rule(Json& entry, DoctrineField field) {
        move_old_rules(entry);
        forget_start(entry, field);
        if (!entry.contains("rules_of_engagement")) return;
        entry["rules_of_engagement"].erase(game_doctrine::info(field).key);
        if (entry["rules_of_engagement"].empty()) entry.erase("rules_of_engagement");
    }

    Json* unit(uint32_t id) {
        for (auto& entry : root_["units"]) if (entry.value("unit_id", 0u) == id) return &entry;
        return nullptr;
    }
    struct Place { double x = 0.0, y = 0.0; };
    // GR-050: it starts aboard a ship or at a base, and is wherever that is.
    static bool on_deck(const Json& unit) {
        return unit.contains("based_on") && !unit.contains("altitude_m") && unit.value("operating_domain", std::string{}) != "AIR" && speed(unit) <= 0.0;
    }
    Place place(const Json& unit) const {
        if (on_deck(unit)) {
            for (const auto& host : root_["units"]) if (host.value("unit_id", 0u) == unit["based_on"].get<uint32_t>() && host.contains("position")) return place(host);
            return {};
        }
        const auto& p = unit["position"];
        if (p.contains("x_m")) return {units::m_to_nm(p["x_m"].get<double>()), units::m_to_nm(p.value("y_m", 0.0))};
        if (p.contains("x_nm")) return {p["x_nm"].get<double>(), p.value("y_nm", 0.0)};
        return {(p.value("longitude", 0.0) - center_lon()) * nm_per_degree(), (p.value("latitude", 0.0) - center_lat()) * 60.0};
    }
    void put_on_deck(Json& unit, uint32_t host, const std::string& status) {
        for (const char* key : {"altitude_m", "operating_domain", "position", "route", "route_repeat", "follow"}) unit.erase(key);
        nobody_follows(unit.value("unit_id", 0u));
        set_speed(unit, 0.0);
        unit["based_on"] = host;
        if (status == "parked") unit.erase("aircraft_status"); else unit["aircraft_status"] = status;
    }
    // Over the ship or base it was on.
    void put_in_air(Json& unit) {
        if (!on_deck(unit)) return;
        const Place at = place(unit);
        unit.erase("aircraft_status");
        unit["position"] = {{"x_nm", std::round(at.x * 100.0) / 100.0}, {"y_nm", std::round(at.y * 100.0) / 100.0}};
        set_elevation(unit, PlatformDomain::Air, 300.0);
        set_speed(unit, 90.0); // The game raises it to what the aircraft needs.
    }
    // Keeps to the kind of position the file uses.
    void set_place(Json& unit, double x, double y) {
        if (on_deck(unit)) return; // It goes where its ship goes.
        auto& p = unit["position"];
        const auto tidy = [](double value, double step) { return std::round(value / step) * step; };
        if (p.contains("x_m")) { p["x_m"] = std::round(units::nm_to_m(x)); p["y_m"] = std::round(units::nm_to_m(y)); }
        else if (p.contains("latitude")) {
            p["longitude"] = tidy(center_lon() + x / nm_per_degree(), 1e-5);
            p["latitude"] = tidy(center_lat() + y / 60.0, 1e-5);
        } else { p["x_nm"] = std::round(x * 100.0) / 100.0; p["y_nm"] = std::round(y * 100.0) / 100.0; }
    }
    static double course(const Json& unit) {
        const auto nav = unit.value("navigation", Json::object());
        return nav.value("heading_deg", nav.value("course_deg", 0.0));
    }
    // A scenario has courses from 0 to below 360. A bearing of 359.6 that was rounded is 360, which is north.
    static void set_course(Json& unit, double degrees) {
        degrees = std::fmod(std::fmod(degrees, 360.0) + 360.0, 360.0);
        auto& nav = unit["navigation"];
        if (nav.is_object() && nav.contains("course_deg")) nav["course_deg"] = degrees;
        nav["heading_deg"] = degrees;
    }
    static double speed(const Json& unit) {
        const auto nav = unit.value("navigation", Json::object());
        return nav.contains("speed_mps") ? units::mps_to_knots(nav["speed_mps"].get<double>()) : nav.value("speed_kts", 0.0);
    }
    static void set_speed(Json& unit, double knots) {
        auto& nav = unit["navigation"];
        if (nav.is_object()) nav.erase("speed_mps");
        nav["speed_kts"] = knots;
    }
    // Metres above (+) or below (-) the sea.
    static double elevation(const Json& unit, PlatformDomain domain) {
        if (domain == PlatformDomain::Air) return unit.value("altitude_m", 0.0);
        if (domain != PlatformDomain::Subsurface) return 0.0;
        if (unit.contains("depth_m")) return -unit["depth_m"].get<double>();
        const auto level = unit.value("operating_domain", std::string("SUBMERGED"));
        return level == "SURFACE" ? 0.0 : level == "PERISCOPE" ? -game_vertical_motion::PERISCOPE_DEPTH_M : -game_vertical_motion::DEFAULT_SUBMERGED_DEPTH_M;
    }
    static void set_elevation(Json& unit, PlatformDomain domain, double metres) {
        unit.erase("depth_m"); unit.erase("altitude_m"); unit.erase("operating_domain"); unit.erase("em_mast_deployed"); unit.erase("snorkeling");
        if (domain == PlatformDomain::Air) { unit["operating_domain"] = "AIR"; unit["altitude_m"] = metres; }
        if (domain != PlatformDomain::Subsurface) return;
        const double depth = std::max(0.0, -metres);
        const auto level = game_vertical_motion::domain_at_depth(depth);
        unit["operating_domain"] = level == OperatingDomain::Surface ? "SURFACE" : level == OperatingDomain::Periscope ? "PERISCOPE" : "SUBMERGED";
        unit["depth_m"] = depth;
    }

    uint32_t add(const scenario_files::Platform& platform, const std::string& side_id, double x, double y) {
        const uint32_t id = next_id();
        const bool civil = side_id == "NEUTRAL";
        Json unit{{"unit_id", id}, {"ship_id", platform.id}, {"name", short_name(platform.name.starts_with("Generic ") ? platform.name.substr(8) : platform.name, id)}, {"side", side_id},
            {"position", {{"x_nm", 0.0}, {"y_nm", 0.0}}},
            {"navigation", {{"heading_deg", 0.0}, {"speed_kts", std::min(platform.domain == PlatformDomain::Air ? 90.0 : platform.domain == PlatformDomain::Subsurface ? 6.0 : 14.0, platform.max_speed_kts)}}}};
        if (civil) unit["emcon"] = Json::object({{"radar", "active"}}); // Merchants do; everybody else follows orders.
        if (platform.domain == PlatformDomain::Land) { unit["name"] = platform.name.substr(0, 31); unit.erase("navigation"); }
        set_place(unit, x, y);
        set_elevation(unit, platform.domain, platform.domain == PlatformDomain::Air ? 300.0 : platform.domain == PlatformDomain::Subsurface ? -60.0 : 0.0);
        units().push_back(std::move(unit));
        return id;
    }
    // Whether an aircraft of this kind can be put aboard: GR-050.
    bool takes(uint32_t host, const scenario_files::Platform& aircraft, const std::string& side_id, const std::map<int, scenario_files::Platform>& catalog) const {
        const auto& all = root_["units"];
        const auto ship = std::find_if(all.begin(), all.end(), [host](const Json& u) { return u.value("unit_id", 0u) == host; });
        if (ship == all.end() || !aircraft.can_be_based || ship->value("side", std::string("NEUTRAL")) != side_id) return false;
        const auto kind = catalog.find(ship->value("ship_id", 0));
        return kind != catalog.end() && kind->second.takes_aircraft;
    }
    uint32_t add_aboard(const scenario_files::Platform& aircraft, const std::string& side_id, uint32_t host) {
        const uint32_t id = add(aircraft, side_id, 0.0, 0.0);
        put_on_deck(*unit(id), host, "ready");
        return id;
    }
    uint32_t copy(uint32_t from, double x, double y) {
        const Json* original = unit(from);
        if (!original) return 0;
        Json twin = *original;
        const uint32_t id = next_id();
        twin["unit_id"] = id;
        twin["name"] = twin.value("name", std::string("Unit")) + " " + std::to_string(id);
        if (has_station(twin)) twin.erase("follow"); // That place is taken.
        set_place(twin, x, y);
        units().push_back(std::move(twin));
        return id;
    }
    void remove(uint32_t id) {
        nobody_follows(id);
        auto& all = units();
        for (size_t i = all.size(); i-- > 0;) { // What is on its deck goes with it.
            if (all[i].value("unit_id", 0u) == id || (on_deck(all[i]) && all[i]["based_on"] == id)) all.erase(i);
            else if (all[i].value("based_on", 0u) == id) all[i].erase("based_on");
        }
    }

    // GR-045 and GR-089: whom a unit follows, and its station on a single guide. The game does not load
    // a scenario in which somebody follows a unit that is gone, aboard, or on another side.
    static std::vector<uint32_t> followed(const Json& unit) {
        std::vector<uint32_t> ids;
        if (unit.contains("follow") && unit["follow"].is_object() && unit["follow"].contains("units") && unit["follow"]["units"].is_array())
            for (const auto& id : unit["follow"]["units"]) if (id.is_number_integer()) ids.push_back(id.get<uint32_t>());
        return ids;
    }
    static bool has_station(const Json& unit) { return followed(unit).size() == 1 && unit["follow"].contains("bearing_deg"); }
    std::vector<uint32_t> followers(uint32_t id) const {
        std::vector<uint32_t> found;
        for (const auto& unit : root_["units"]) {
            const auto ids = followed(unit);
            if (std::find(ids.begin(), ids.end(), id) != ids.end()) found.push_back(unit.value("unit_id", 0u));
        }
        return found;
    }
    void nobody_follows(uint32_t id) {
        for (auto& unit : units()) {
            auto ids = followed(unit);
            if (std::erase(ids, id) == 0) continue;
            if (ids.empty()) unit.erase("follow"); else unit["follow"]["units"] = ids;
        }
    }
    bool follows(uint32_t who, uint32_t whom) {
        std::set<uint32_t> seen;
        std::vector<uint32_t> next{who};
        while (!next.empty()) {
            const uint32_t id = next.back();
            next.pop_back();
            if (!seen.insert(id).second) continue;
            const Json* entry = unit(id);
            if (!entry) continue;
            for (const uint32_t other : followed(*entry)) { if (other == whom) return true; next.push_back(other); }
        }
        return false;
    }
    // False where the game would refuse it.
    bool set_station(uint32_t id, uint32_t guide, double nm, double degrees, bool relative) {
        Json *entry = unit(id), *lead = unit(guide);
        if (!entry || !lead || id == guide || entry->value("side", std::string{}) != lead->value("side", std::string{}) ||
            on_deck(*entry) || on_deck(*lead) || follows(guide, id)) return false;
        for (const char* key : {"route", "route_repeat"}) entry->erase(key); // One or the other.
        Json follow{{"units", Json::array()}, {"distance_nm", std::round(nm * 10.0) / 10.0}, {"bearing_deg", std::fmod(std::round(degrees) + 360.0, 360.0)}};
        follow["units"].push_back(guide);
        if (!relative) follow["bearing_true"] = true;
        (*entry)["follow"] = std::move(follow);
        return true;
    }
    // It starts in its station, on the guide's course and, except for aircraft, at the guide's speed.
    void start_in_station(uint32_t id, const std::map<int, scenario_files::Platform>& catalog) {
        Json* entry = unit(id);
        if (!entry || !has_station(*entry)) return;
        const Json* lead = unit(followed(*entry).front());
        if (!lead) return;
        const Json& follow = (*entry)["follow"];
        const double heading = course(*lead);
        const double bearing = (follow["bearing_deg"].get<double>() + (follow.value("bearing_true", false) ? 0.0 : heading)) * 3.14159265358979323846 / 180.0;
        const double nm = follow.value("distance_nm", 2.0), knots = speed(*lead);
        const Place at = place(*lead);
        set_place(*entry, at.x + std::sin(bearing) * nm, at.y + std::cos(bearing) * nm);
        set_course(*entry, heading);
        if (domain(*entry, catalog) == PlatformDomain::Air) return;
        const auto platform = catalog.find((*entry)["ship_id"].get<int>());
        set_speed(*entry, platform == catalog.end() ? knots : std::min(knots, platform->second.max_speed_kts));
        if (speed(*entry) > 0.0) entry->erase("engine_readiness");
    }

    struct Check { bool error = false; std::string text; uint32_t unit = 0; };
    // Errors come from loading the scenario exactly as the game would. Warnings are
    // about what is allowed but probably not meant.
    std::vector<Check> check(const std::filesystem::path& project_root, const std::map<int, scenario_files::Platform>& catalog) const {
        std::vector<Check> found;
        if (root_["units"].empty()) return {{true, "There are no units yet. Drag one from the list on the left onto the map.", 0}};
        Simulation trial;
        if (!trial.load_scenario_json(nlohmann::json::parse(root_.dump(-1, ' ', false, Json::error_handler_t::replace)), project_root))
            found.push_back({true, trial.load_error, 0});
        std::map<std::string, int> count, armed_ships;
        for (const auto& unit : root_["units"]) {
            const std::string side_id = unit.value("side", std::string("NEUTRAL")), name = unit.value("name", std::string("Unit"));
            const uint32_t id = unit.value("unit_id", 0u);
            ++count[side_id];
            const auto platform = catalog.find(unit["ship_id"].get<int>());
            if (platform != catalog.end() && speed(unit) > platform->second.max_speed_kts + 0.5)
                found.push_back({false, name + " cannot go faster than " + std::to_string(std::lround(platform->second.max_speed_kts)) + " kt.", id});
            const Place at = place(unit);
            for (const auto& other : root_["units"]) {
                if (other.value("unit_id", 0u) <= id || domain(other, catalog) != domain(unit, catalog) || domain(unit, catalog) == PlatformDomain::Air) continue;
                const Place there = place(other);
                if (std::hypot(at.x - there.x, at.y - there.y) < 0.3)
                    found.push_back({false, name + " and " + other.value("name", std::string("Unit")) + " are so close that they may collide.", id});
            }
        }
        for (const char* id : {"BLUE", "RED"}) if (!count[id]) found.push_back({false, std::string(id) + " has no units.", 0});
        if (!found.empty() && found.front().error) return found;
        bool anybody_attacks = false;
        for (const Side which : {Side::Blue, Side::Red}) {
            const std::string id = player_side_name(which), enemy = which == Side::Blue ? "RED" : "BLUE";
            if (!count[id]) continue;
            bool attacks = false;
            for (const auto& e : trial.entities)
                attacks |= e.side == which && (e.doctrine[DoctrineField::WeaponsSurface] > 0 || e.doctrine[DoctrineField::WeaponsSubsurface] > 0);
            anybody_attacks |= attacks;
            const auto views = trial.relations.find(which);
            const bool knows = views != trial.relations.end() && views->second.count(which == Side::Blue ? Side::Red : Side::Blue) &&
                views->second.at(which == Side::Blue ? Side::Red : Side::Blue) == ContactAffiliation::Hostile;
            if (attacks && !knows) found.push_back({false, id + " may attack known enemies, but does not regard " + enemy + " as hostile. It will only answer attacks.", 0});
            std::vector<Mission> all = trial.missions[which];
            if (const auto orders = trial.side_strategy.find(which); orders != trial.side_strategy.end()) { Mission own; own.orders = orders->second; all.push_back(own); }
            for (const auto& mission : all) {
                size_t units = 0; bool may_attack = false;
                for (const auto& e : trial.entities) {
                    if (e.side != which || e.mission != mission.id) continue;
                    ++units;
                    may_attack |= e.doctrine[DoctrineField::WeaponsSurface] > 0 || e.doctrine[DoctrineField::WeaponsSubsurface] > 0;
                }
                const std::string name = mission.id ? "mission \"" + std::string(mission.name) + "\"" : "doctrine \"" + std::string(mission.orders.style.name) + "\"";
                if (!units && mission.id) found.push_back({false, "Nobody is assigned to " + id + "'s " + name + ".", 0});
                if (units && !may_attack && mission.orders.style.enemy == EnemyAction::Attack && mission.orders.style.look_first == LookFirst::Merchants)
                    found.push_back({false, id + "'s " + name + " is to attack, but its rules of engagement let it attack nobody.", 0});
            }
        }
        if (count["BLUE"] && count["RED"] && !anybody_attacks)
            found.push_back({false, "Neither side may attack first. With the computer on both sides nothing will happen.", 0});
        return found;
    }

    static PlatformDomain domain(const Json& unit, const std::map<int, scenario_files::Platform>& catalog) {
        const auto platform = catalog.find(unit["ship_id"].get<int>());
        return platform == catalog.end() ? PlatformDomain::Surface : platform->second.domain;
    }
    double center_lat() const { return root_["map"].value("center_lat", 0.0); }
    double center_lon() const { return root_["map"].value("center_lon", 0.0); }

private:
    static std::string lower(std::string text) { for (char& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32); return text; }
    double nm_per_degree() const { return std::max(0.5, 60.0 * std::cos(center_lat() * 3.14159265358979323846 / 180.0)); }
    uint32_t next_id() {
        uint32_t id = 0;
        for (const auto& unit : root_["units"]) id = std::max(id, unit.value("unit_id", 0u));
        return id + 1;
    }
    // "FFG 7 Oliver Hazard Perry [Short Hull]" becomes "FFG 7 Oliver Hazard Perry 4".
    static std::string short_name(std::string name, uint32_t id) {
        if (const auto cut = name.find(" ["); cut != std::string::npos) name.resize(cut);
        name.resize(std::min<size_t>(name.size(), 26));
        return name + " " + std::to_string(id);
    }
    // "emcon" is how a unit starts; a rule replaces it.
    static void forget_start(Json& entry, DoctrineField field) {
        if ((field != DoctrineField::Radar && field != DoctrineField::Sonar) || !entry.contains("emcon") || !entry["emcon"].is_object()) return;
        entry["emcon"].erase(game_doctrine::info(field).key);
        if (entry["emcon"].empty()) entry.erase("emcon");
    }
    // Files from before GR-038 keep rules of engagement under "doctrine".
    void move_old_rules(Json& entry) const {
        if (!entry.contains("doctrine")) return;
        auto rest = entry["doctrine"];
        const Strategy orders = game_strategy::read(rest, doctrines);
        for (auto& [key, value] : rest.items())
            if (!entry.contains("rules_of_engagement") || !entry["rules_of_engagement"].contains(key)) entry["rules_of_engagement"][key] = value;
        if (game_strategy::nothing_ordered(orders)) entry.erase("doctrine");
        else entry["doctrine"] = game_strategy::write<Json>(orders, doctrines);
    }
    bool swap(std::vector<Json>& from, std::vector<Json>& to) {
        if (from.empty()) return false;
        to.push_back(std::move(root_));
        root_ = std::move(from.back());
        from.pop_back();
        last_.clear();
        return true;
    }

    Json root_;
    std::vector<Json> undo_, redo_;
    std::string last_;
};
