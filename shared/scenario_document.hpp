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
            if (!unit.is_object() || !unit.contains("position") || !unit["position"].is_object() || !unit.contains("ship_id") || !unit["ship_id"].is_number_integer())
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
    // Settings a side or unit gives itself; the rest keep the value they have.
    uint32_t read_rules(const Json& entry, Doctrine& doctrine) const {
        uint32_t given = 0;
        if (entry.contains("doctrine")) { auto old = entry["doctrine"]; game_strategy::read(old, doctrines); given |= game_doctrine::read(old, doctrine); }
        if (entry.contains("rules_of_engagement")) given |= game_doctrine::read(entry["rules_of_engagement"], doctrine);
        return given;
    }
    void set_rule(Json& entry, DoctrineField field, uint8_t value) {
        move_old_rules(entry);
        entry["rules_of_engagement"][game_doctrine::info(field).key] = game_doctrine::written<Json>(field, value);
    }
    void clear_rule(Json& entry, DoctrineField field) {
        move_old_rules(entry);
        if (!entry.contains("rules_of_engagement")) return;
        entry["rules_of_engagement"].erase(game_doctrine::info(field).key);
        if (entry["rules_of_engagement"].empty()) entry.erase("rules_of_engagement");
    }

    Json* unit(uint32_t id) {
        for (auto& entry : root_["units"]) if (entry.value("unit_id", 0u) == id) return &entry;
        return nullptr;
    }
    struct Place { double x = 0.0, y = 0.0; };
    Place place(const Json& unit) const {
        const auto& p = unit["position"];
        if (p.contains("x_m")) return {units::m_to_nm(p["x_m"].get<double>()), units::m_to_nm(p.value("y_m", 0.0))};
        if (p.contains("x_nm")) return {p["x_nm"].get<double>(), p.value("y_nm", 0.0)};
        return {(p.value("longitude", 0.0) - center_lon()) * nm_per_degree(), (p.value("latitude", 0.0) - center_lat()) * 60.0};
    }
    // Keeps to the kind of position the file uses.
    void set_place(Json& unit, double x, double y) {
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
    static void set_course(Json& unit, double degrees) {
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
        Json unit{{"unit_id", id}, {"ship_id", platform.id}, {"name", short_name(platform.name, id)}, {"side", side_id},
            {"position", {{"x_nm", 0.0}, {"y_nm", 0.0}}},
            {"navigation", {{"heading_deg", 0.0}, {"speed_kts", std::min(platform.domain == PlatformDomain::Air ? 90.0 : platform.domain == PlatformDomain::Subsurface ? 6.0 : 14.0, platform.max_speed_kts)}}},
            {"emcon", {{"radar", civil ? "active" : "passive"}, {"sonar", "passive"}}}};
        set_place(unit, x, y);
        set_elevation(unit, platform.domain, platform.domain == PlatformDomain::Air ? 300.0 : platform.domain == PlatformDomain::Subsurface ? -60.0 : 0.0);
        units().push_back(std::move(unit));
        return id;
    }
    uint32_t copy(uint32_t from, double x, double y) {
        const Json* original = unit(from);
        if (!original) return 0;
        Json twin = *original;
        const uint32_t id = next_id();
        twin["unit_id"] = id;
        twin["name"] = twin.value("name", std::string("Unit")) + " " + std::to_string(id);
        set_place(twin, x, y);
        units().push_back(std::move(twin));
        return id;
    }
    void remove(uint32_t id) {
        auto& all = units();
        for (size_t i = 0; i < all.size(); ++i) if (all[i].value("unit_id", 0u) == id) { all.erase(i); return; }
    }

    struct Check { bool error = false; std::string text; uint32_t unit = 0; };
    // Errors come from loading the scenario exactly as the game would. Warnings are
    // about what is allowed but probably not meant.
    std::vector<Check> check(const std::filesystem::path& project_root, const std::map<int, scenario_files::Platform>& catalog) const {
        std::vector<Check> found;
        if (root_["units"].empty()) return {{true, "There are no units yet. Use Add Unit, then click the map.", 0}};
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
            const auto orders = trial.side_strategy.find(which);
            if (orders != trial.side_strategy.end() && !attacks &&
                orders->second.style.enemy == EnemyAction::Attack && orders->second.style.look_first == LookFirst::Merchants)
                found.push_back({false, id + "'s doctrine \"" + orders->second.style.name + "\" is to attack, but its rules of engagement let it attack nobody.", 0});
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
