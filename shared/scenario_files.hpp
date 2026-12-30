#pragma once

#include "game_air_operations.hpp"
#include "game_era.hpp"
#include "player_folder.hpp"
#include "game_map_symbol.hpp"
#include "protocol.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

// GR-038: finds scenario files and says what is in them, for the server's list and
// for the scenario editor. The scenarios that come with the game are in
// scenarios/, a player's own in player/scenarios/. Those are named "user/FILE".
namespace scenario_files {
using Json = nlohmann::json;
namespace fs = std::filesystem;

inline std::string utf8(const fs::path& path) { const auto text = path.generic_u8string(); return {text.begin(), text.end()}; }
inline fs::path from_utf8(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())); }
// Text files may hold anything; a packet must not fail over one bad letter.
inline std::string dump(const Json& value) { return value.dump(-1, ' ', false, Json::error_handler_t::replace); }

struct Platform {
    int id = 0;
    std::string name, type, country, era, symbol; // era: GR-071, symbol: GR-005.
    PlatformDomain domain = PlatformDomain::Surface;
    double max_speed_kts = 30.0;
    bool can_be_based = false, takes_aircraft = false; // GR-050.
    int drop_tanks = 0;
    std::vector<std::pair<std::string, std::string>> loadouts; // Id and name of those to choose from, besides the default.
};

inline std::map<int, Platform> platforms(const fs::path& root) {
    std::map<int, Platform> found;
    // A player's own version of a record takes the place of the game's.
    for (const auto& database : {root / "database", player_folder::database(root)})
    for (const std::string folder : {"ships", "aircraft", "facilities"}) {
        const bool aircraft = folder == "aircraft", base = folder == "facilities";
        std::error_code error;
        for (const auto& entry : fs::directory_iterator(database / folder, error)) {
            if (entry.path().extension() != ".json") continue;
            try {
                std::ifstream input(entry.path());
                const Json record = Json::parse(input);
                Platform p;
                p.id = record.at(aircraft ? "aircraft_id" : base ? "facility_id" : "ship_id").get<int>();
                p.name = record.value("name", "Unit " + std::to_string(p.id));
                p.type = record.value(aircraft ? "category" : "ship_type", std::string(aircraft ? "Aircraft" : base ? "Air base" : "Ship"));
                if (!p.type.empty()) p.type[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(p.type[0])));
                p.country = record.value("operator_country", std::string{});
                p.era = game_era::of(record);
                const std::string domain = record.value("contact_type", std::string{});
                p.domain = aircraft ? PlatformDomain::Air : base ? PlatformDomain::Land : domain == "subsurface" || domain == "submarine" ? PlatformDomain::Subsurface : PlatformDomain::Surface;
                const auto attributes = record.value("game_attributes", Json::object());
                p.symbol = record.value("map_symbol", std::string{});
                if (!game_map_symbol::valid(p.symbol))
                    p.symbol = game_map_symbol::from_type(record.value("category", std::string{}), aircraft ? "air" : base ? "land" : domain, attributes.contains("cargo"));
                if (base) p.max_speed_kts = 0.0;
                p.can_be_based = aircraft && attributes.contains("flight");
                if (p.can_be_based) p.drop_tanks = attributes.at("flight").value("drop_tanks", Json::object()).value("max", 0);
                p.takes_aircraft = base || (!aircraft && game_air_operations::read_ship(nlohmann::json::parse(dump(record))).fitted());
                if (attributes.contains("max_speed_kts") && attributes.at("max_speed_kts").is_number()) p.max_speed_kts = attributes.at("max_speed_kts").get<double>();
                for (const auto& loadout : record.value("loadouts", Json::array()))
                    p.loadouts.emplace_back(loadout.at("id").get<std::string>(), loadout.at("name").get<std::string>());
                found[p.id] = std::move(p);
            } catch (const std::exception&) {} // The loader reports a broken record when it is used.
        }
    }
    return found;
}

// What a player may know before the game: no ship names or classes of the enemy.
inline Json summary(const fs::path& path, const std::string& file, bool user, const std::map<int, Platform>& catalog) {
    Json result{{"file", file}, {"user", user}, {"title", utf8(path.stem())}, {"description", ""}, {"forces", Json::object()}};
    try {
        std::ifstream input(path);
        const Json root = Json::parse(input);
        const auto about = root.value("scenario", Json::object());
        result["title"] = about.value("title", about.value("id", utf8(path.stem())));
        result["description"] = about.value("description", std::string{});
        result["styles"] = Json::object(); // GR-104.
        if (root.contains("sides") && root.at("sides").is_array())
            for (const auto& side : root.at("sides"))
                if (side.is_object() && side.contains("play_style") && side.at("play_style").is_string()) result["styles"][side.value("id", std::string{})] = side.at("play_style");
        std::map<std::string, std::array<int, 4>> forces;
        for (const auto& unit : root.at("units")) {
            const auto platform = catalog.find(unit.at("ship_id").get<int>());
            const auto domain = platform == catalog.end() ? PlatformDomain::Surface : platform->second.domain;
            ++forces[unit.value("side", std::string("NEUTRAL"))][domain == PlatformDomain::Air ? 2 : domain == PlatformDomain::Land ? 3 : domain == PlatformDomain::Subsurface ? 1 : 0];
        }
        for (const auto& [side, counts] : forces) result["forces"][side] = {{"ships", counts[0]}, {"submarines", counts[1]}, {"aircraft", counts[2]}, {"bases", counts[3]}};
    } catch (const std::exception& problem) { result["error"] = problem.what(); }
    return result;
}

inline fs::path folder(const fs::path& root, bool user) { return user ? player_folder::scenarios(root) : root / "scenarios"; }

// Built-in scenarios first, then the player's own, each by title.
inline Json list(const fs::path& root) {
    const auto catalog = platforms(root);
    Json result = Json::array();
    for (const bool user : {false, true}) {
        std::vector<Json> found;
        std::error_code error;
        for (const auto& entry : fs::directory_iterator(folder(root, user), error))
            if (entry.is_regular_file(error) && entry.path().extension() == ".json")
                found.push_back(summary(entry.path(), (user ? "user/" : "") + utf8(entry.path().filename()), user, catalog));
        // The game's own tutorials come first, then everything by title.
        const auto rank = [](const Json& item) {
            return std::make_pair(item["file"].get<std::string>().rfind("tutorial_", 0) != 0, item["title"].get<std::string>());
        };
        std::sort(found.begin(), found.end(), [&](const Json& a, const Json& b) { return rank(a) < rank(b); });
        for (auto& item : found) result.push_back(std::move(item));
    }
    return result;
}

// Only a file directly in one of the two folders. A request can name nothing else.
inline std::optional<fs::path> find(const fs::path& root, const std::string& file) {
    const bool user = file.rfind("user/", 0) == 0;
    const std::string name = user ? file.substr(5) : file;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(folder(root, user), error))
        if (entry.is_regular_file(error) && entry.path().extension() == ".json" && utf8(entry.path().filename()) == name) return entry.path();
    return std::nullopt;
}

} // namespace scenario_files
