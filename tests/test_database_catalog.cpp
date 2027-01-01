// The database editor's core: schema checks, copies, CSV, saving, and a game that
// goes on without a record that cannot be read.
#include "database_catalog.hpp"
#include "scenario_files.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace fs = std::filesystem;
using database::Catalog;
using database::Json;
using database::Pointer;
using database::Record;

namespace {
constexpr int SHIPS = 0, AIRCRAFT = 1, WEAPONS = 2, SENSORS = 3;

void known_keywords(const Json& schema) {
    if (schema.is_array()) for (const auto& part : schema) known_keywords(part);
    if (!schema.is_object()) return;
    for (const auto& [key, part] : schema.items()) {
        const auto& all = json_schema::KEYWORDS;
        if (std::find(all.begin(), all.end(), key) == all.end()) { std::fprintf(stderr, "json_schema.hpp does not know the keyword %s\n", key.c_str()); std::exit(1); }
        if (key == "properties" || key == "$defs") for (const auto& [name, field] : part.items()) known_keywords(field);
        else if (key != "enum" && key != "const") known_keywords(part);
    }
}
std::vector<const Record*> all_of(const Catalog& catalog, int kind) {
    std::vector<const Record*> rows;
    for (const auto& record : catalog.records()) if (record->kind == kind && record->exists()) rows.push_back(record.get());
    return rows;
}
void change(Catalog& catalog, Record& record, const char* where, const Json& value) {
    Json next = record.data;
    Catalog::set(next, catalog.schema(record.kind).root(), Pointer(where), value);
    catalog.edit({{&record, next}});
}
std::string replaced(std::string text, const std::string& from, const std::string& to) {
    const auto at = text.find(from);
    CHECK(at != std::string::npos);
    return text.replace(at, from.size(), to);
}
Json scenario(int ship) {
    return {{"schema_version", "1.1"}, {"map", {{"center_lat", 61.0}, {"center_lon", 2.0}}}, {"units", Json::array({Json{{"unit_id", 1}, {"ship_id", ship}, {"side", "BLUE"}, {"position", {{"x_nm", 0.0}, {"y_nm", 0.0}}}}})}};
}
std::string load(const fs::path& root, int ship, std::string* name = nullptr) {
    Simulation game;
    if (!game.load_scenario_json(nlohmann::json::parse(scenario(ship).dump()), root)) return game.load_error;
    if (name) *name = game.entities.front().name;
    return {};
}
}

int main() {
    const fs::path source = HARPOON_SOURCE_DIR, root = fs::temp_directory_path() / "harpoon_database_test";
    fs::remove_all(root);
    player_folder::elsewhere() = root / "player";
    fs::create_directories(root / "scenarios");
    for (const char* folder : {"database", "config"}) fs::copy(source / folder, root / folder, fs::copy_options::recursive);

    Catalog catalog(root, database::Scope::Game);
    for (int kind = 0; kind < 5; ++kind) known_keywords(catalog.schema(kind).root());
    // Every record that comes with the game follows its schema and names only what there is.
    for (const auto& record : catalog.records()) {
        for (const auto& problem : record->problems) std::fprintf(stderr, "%s: %s\n", record->name().c_str(), database::describe(problem).c_str());
        CHECK(record->broken.empty() && record->problems.empty() && !record->changed());
    }

    // GR-071: the era follows from the year, and pickers can show one era.
    {
        CHECK(game_era::of_year(1918) == "WWI" && game_era::of_year(1939) == "WWII" && game_era::of_year(1946) == "Cold War" && game_era::of_year(1992) == "Modern" && game_era::of_year(1800).empty());
        CHECK(game_era::of(Json{{"year", 1942}}) == "WWII" && game_era::of(Json{{"year", 1942}, {"era", "Modern"}}) == "Modern" && game_era::of(Json::object()).empty());
        CHECK(game_era::shows("", "WWII") && game_era::shows("WWII", "") && game_era::shows("WWII", "WWII") && !game_era::shows("WWII", "Modern"));
        const auto platforms = scenario_files::platforms(root);
        int wartime = 0, scouts = 0;
        for (const int kind : {SHIPS, AIRCRAFT}) for (const auto* record : all_of(catalog, kind)) {
            if (record->data.contains("year") || record->data.contains("era")) CHECK(record->data.at("era") == game_era::of_year(record->data.at("year")));
            else CHECK(record->data.at("operator_country") == "Civilian / Generic");
            CHECK(platforms.at(record->id()).era == game_era::of(record->data));
            if (game_era::of(record->data) != "WWII") continue;
            if (kind == AIRCRAFT) { ++scouts; CHECK(load(root, record->id()).empty()); continue; } // Wartime aircraft: load the complete platform.
            ++wartime; // Surface ships have guns and a way to aim them.
            const auto& ship = record->data;
            if (ship.value("contact_type", std::string{}) == "subsurface") {
                CHECK(ship.at("game_attributes").at("max_depth_m").get<double>() > 0 && ship.at("game_attributes").at("battery").at("charge_units").get<int>() > 0);
                CHECK(ship.at("torpedo_tubes").at("groups").size() >= 1 && !ship.at("weapons").empty() && load(root, record->id()).empty());
                continue;
            }
            CHECK(ship.at("weapons").size() >= 1 && ship.at("game_attributes").at("gunnery_standard") == 4 && ship.at("game_attributes").contains("armor") == (ship.at("ship_type") != "Destroyer"));
            bool aimed = false;
            for (const auto& s : ship.at("sensors")) aimed |= catalog.find(SENSORS, s.at("sensor_id").get<int>())->data.at("game_attributes").contains("optical_director");
            CHECK(aimed && load(root, record->id()).empty());
        }
        // The catalogue grows independently of this test. Check minimum coverage, and the new 1940 class records by ID.
        CHECK(wartime >= 65 && scouts >= 16);
        for (const int id : {999000500, 999000501, 999000502, 999000503, 999000504, 999000505,
                             999000506, 999000507, 999000508, 999000509, 999000510, 999000518, 999000529, 999000530, 999000531, 999000532, 999000533, 999000534, 999000535, 999000537, 999000538, 999000539, 999000540, 999000541, 999000542, 999000543, 999000544, 999000545, 999000546, 999000547, 999000548, 999000549, 999000550, 999000551})
            CHECK(platforms.at(id).era == "WWII");
    }

    // The rules of a field.
    const auto refused = [&](int kind, const char* where, const char* text) {
        const auto* rules = catalog.rules_at(kind, Pointer(where));
        CHECK(rules);
        return database::parse(catalog.schema(kind), *rules, text).problem;
    };
    CHECK(refused(SHIPS, "/game_attributes/max_speed_kts", "31.5").empty());
    CHECK(refused(SHIPS, "/game_attributes/max_speed_kts", "fast") == "must be a number");
    CHECK(refused(SHIPS, "/game_attributes/max_speed_kts", "0") == "must be more than 0");
    CHECK(refused(SHIPS, "/game_attributes/armor/basis", "guess") == "must be one of: published, estimated");
    CHECK(refused(WEAPONS, "/game_attributes/target_domains", "air; surface").empty() && !refused(WEAPONS, "/game_attributes/target_domains", "air; space").empty());
    CHECK(!refused(SENSORS, "/game_attributes/engagement_channels", "1.5").empty());
    CHECK(refused(SENSORS, "/game_attributes/active", "TRUE").empty());
    CHECK(refused(SENSORS, "/game_attributes/esm_generation", "enhanced").empty() && refused(SENSORS, "/game_attributes/esm_generation", "4").empty());

    Record& iowa = *catalog.find(SHIPS, 1169);
    // Groups of fields come and go with what is in them, and undo restores the record exactly.
    {
        const Json before = iowa.data;
        Record& tanker = *catalog.find(SHIPS, 999000000);
        const Json empty = tanker.data;
        change(catalog, tanker, "/game_attributes/armor/belt_cm", 5);
        CHECK(!tanker.problems.empty() && database::describe(tanker.problems.front()) == "game_attributes.armor.basis is required");
        CHECK(catalog.save().size() == 1 && tanker.changed()); // Kept back.
        change(catalog, tanker, "/game_attributes/armor/basis", "estimated");
        CHECK(tanker.problems.empty());
        Json next = tanker.data;
        for (const char* where : {"/game_attributes/armor/belt_cm", "/game_attributes/armor/basis"}) Catalog::set(next, catalog.schema(SHIPS).root(), Pointer(where), std::nullopt);
        catalog.edit({{&tanker, next}});
        CHECK(tanker.data == empty && !tanker.changed());
        catalog.undo(); catalog.undo(); catalog.undo();
        CHECK(!catalog.can_undo() && catalog.unsaved() == 0);
        catalog.redo();
        CHECK(tanker.changed());
        catalog.undo();
        change(catalog, iowa, "/sensors/0/sensor_id", 5);
        CHECK(iowa.problems.size() == 1);
        catalog.undo();
        CHECK(iowa.data == before);
    }

    // CSV: writing and reading back changes nothing, for every kind and every field.
    for (int kind = 0; kind < 5; ++kind) {
        const auto rows = all_of(catalog, kind);
        const auto text = catalog.export_csv(kind, rows);
        const auto result = catalog.import_csv(text);
        for (const auto& problem : result.problems) std::fprintf(stderr, "%s\n", problem.c_str());
        for (const auto& note : result.changes) std::fprintf(stderr, "%s\n", note.c_str());
        CHECK(result.kind == kind && result.problems.empty() && result.unchanged == static_cast<int>(rows.size()) && !result.changed && !result.added);
        CHECK(catalog.unsaved() == 0);
        // Every value of a new record comes through the file as well.
        const auto header = text.substr(0, text.find('\n') + 1);
        CHECK(header.find("name") != std::string::npos);
    }
    {
        // As a spreadsheet writes it: other separators, TRUE, 27 for 27.0, some columns only.
        auto result = catalog.import_csv("sensor_id;game_attributes.active;game_attributes.max_range_nm\r\n");
        CHECK(result.kind == SENSORS && result.changes.empty());
        result = catalog.import_csv("ship_id,name,game_attributes.max_speed_kts,game_attributes.single_shaft\n1169,BB 61 Iowa [1990 configuration],30,\n");
        CHECK(result.changed == 1 && iowa.data["game_attributes"]["max_speed_kts"] == 30 && iowa.data["weapons"] == iowa.saved["weapons"]);
        result = catalog.import_csv("ship_id,name,game_attributes.max_speed_kts\n1169,Iowa,quick\n1169,,\n7,Nobody,20\n999555555,Nobody,20\n,,5\nx,y,z\n");
        CHECK(result.changed == 0 && result.added == 0 && result.problems.size() >= 6);
        CHECK(result.problems[0] == "Line 2 (BB 61 Iowa [1990 configuration]): game_attributes.max_speed_kts must be a number");
        catalog.undo();
        CHECK(catalog.unsaved() == 0);
        for (const char* bad : {"", "name\nIowa\n", "ship_id,name\n1,\"open", "ship_id,name\n1,Caf\xE9\n"}) {
            bool thrown = false;
            try { catalog.import_csv(bad); } catch (const std::exception&) { thrown = true; }
            CHECK(thrown);
        }
        // Emptying a cell takes the field away, or leaves null where the field must be there.
        result = catalog.import_csv("ship_id,hull_number,operator_country,characteristics.crew\n1169,,,\n");
        CHECK(result.changed == 1 && !iowa.data.contains("hull_number") && iowa.data["operator_country"].is_null() && !iowa.data["characteristics"].contains("crew"));
        catalog.undo();
        // A copied line without its ID is a new ship.
        const auto text = catalog.export_csv(SHIPS, {&iowa});
        const auto line = text.substr(text.find('\n') + 1);
        result = catalog.import_csv(text + replaced(line, "1169,BB 61 Iowa [1990 configuration]", ",\"Copy, \"\"quoted\"\"\""));
        for (const auto& problem : result.problems) std::fprintf(stderr, "%s\n", problem.c_str());
        CHECK(result.added == 1 && result.unchanged == 1 && result.problems.empty());
        const auto& made = *catalog.records().back();
        CHECK(made.name() == "Copy, \"quoted\"" && made.id() >= database::FIRST_OWN_ID && made.data["source"]["system"] == "Harpoon-MP" && made.data["equipment_fit"] == iowa.data["equipment_fit"]);
        catalog.undo();
        CHECK(!catalog.records().back()->exists() && catalog.unsaved() == 0);
    }

    // The four ships of the class: the same ship under other names and years.
    const auto registry_before = Json::parse(database::read_file(root / "database/id_registry.json"));
    const int64_t first = catalog.next_id();
    for (const auto& entry : registry_before["allocated"]) CHECK(entry["id"].get<int64_t>() < first);
    std::vector<std::vector<std::pair<Pointer, Json>>> sisters;
    for (const auto& [name, hull, year] : {std::tuple{"BB 61 Iowa", "BB 61", 1943}, {"BB 62 New Jersey", "BB 62", 1943}, {"BB 63 Missouri", "BB 63", 1944}, {"BB 64 Wisconsin", "BB 64", 1944}})
        sisters.push_back({{Pointer("/name"), name}, {Pointer("/hull_number"), hull}, {Pointer("/game_attributes/in_service_year"), year}});
    const auto ships = catalog.copy(iowa, sisters);
    CHECK(ships.size() == 4 && ships[1]->id() == first + 1 && ships[1]->problems.empty());
    CHECK(catalog.save().empty() && catalog.unsaved() == 0);
    CHECK(fs::exists(root / "database/ships/bb_62_new_jersey.json"));
    const auto registry = Json::parse(database::read_file(root / "database/id_registry.json"));
    CHECK(registry["next_id"] == first + 4 && registry["allocated"].size() == registry_before["allocated"].size() + 4);
    CHECK(json_schema::Schema(Json::parse(database::read_file(root / "database/schemas/id_registry.schema.json"))).check(registry).empty());
    std::string name;
    CHECK(load(root, static_cast<int>(first + 1), &name).empty() && name == "BB 62 New Jersey");
    {
        Json twin = ships[1]->data, other = ships[2]->data;
        for (auto* data : {&twin, &other}) for (const char* key : {"ship_id", "name", "hull_number"}) data->erase(key);
        twin["game_attributes"].erase("in_service_year"); other["game_attributes"].erase("in_service_year");
        CHECK(twin == other);
    }

    // Saving one record writes one file, and only what was changed in it.
    {
        Catalog fresh(root, database::Scope::Game);
        Record& f14 = *fresh.find(AIRCRAFT, 10);
        const auto text = database::read_file(f14.file);
        change(fresh, f14, "/game_attributes/max_speed_kts", 1001);
        CHECK(fresh.save().empty());
        const auto now = database::read_file(f14.file);
        CHECK(now != text && std::count(now.begin(), now.end(), '\n') == std::count(text.begin(), text.end(), '\n'));
        fresh.undo();
        CHECK(fresh.save().empty() && database::read_file(f14.file) == text);
        // Somebody else changed the file in the meantime.
        change(fresh, f14, "/game_attributes/max_speed_kts", 1002);
        std::ofstream(f14.file, std::ios::app | std::ios::binary) << "\n";
        CHECK(fresh.save().size() == 1 && database::read_file(f14.file) == text + "\n");
        database::write_file(f14.file, text);
    }
    // Windows line ends stay as they are.
    {
        Catalog fresh(root, database::Scope::Game);
        const auto file = fresh.find(AIRCRAFT, 10)->file;
        std::string text;
        for (const char c : database::write(fresh.find(AIRCRAFT, 10)->data)) { if (c == '\n') text += '\r'; text += c; }
        database::write_file(file, text);
        fresh.reload();
        change(fresh, *fresh.find(AIRCRAFT, 10), "/game_attributes/max_speed_kts", 1003);
        CHECK(fresh.save().empty());
        const auto now = database::read_file(file);
        CHECK(std::count(now.begin(), now.end(), '\r') == std::count(text.begin(), text.end(), '\r') && now != text);
    }
    // A record from nothing asks for what it needs. Deleting frees the file, never the number.
    {
        Catalog fresh(root, database::Scope::Game);
        Record* gun = fresh.create(WEAPONS, "Test gun");
        CHECK(!gun->problems.empty() && fresh.save().size() == 1);
        change(fresh, *gun, "/category", "gun");
        CHECK(gun->problems.empty() && fresh.save().empty() && fs::exists(root / "database/weapons/test_gun.json"));
        const auto id = gun->id();
        fresh.edit({{gun, nullptr}});
        CHECK(fresh.save().empty() && !fs::exists(root / "database/weapons/test_gun.json") && fresh.next_id() == id + 1);
        CHECK(fresh.used_by(*fresh.find(SENSORS, iowa.data["sensors"][0]["sensor_id"].get<int64_t>())).size() >= 5);
        std::ofstream(root / "scenarios/test.json") << scenario(1169);
        CHECK(fresh.scenarios_with(*fresh.find(SHIPS, 1169)).size() == 1);
        // A record that uses one that cannot be saved waits with it.
        Record* sonar = fresh.create(SENSORS, "Half done");
        change(fresh, *fresh.find(SHIPS, 1169), "/sensors/0/sensor_id", sonar->id());
        CHECK(fresh.find(SHIPS, 1169)->problems.empty() && fresh.save().size() == 2);
    }

    // One bad file does not stop the game or the editor.
    {
        std::ofstream(root / "database/ships/bad.json") << "{ \"ship_id\": 55555, ";
        std::ofstream(root / "database/sensors/list.json") << "[1, 2]";
        fs::copy_file(root / "database/ships/bb_63_missouri.json", root / "database/ships/my_missouri.json");
        CHECK(load(root, 1169).empty() && load(root, static_cast<int>(first + 1)).empty());
        CHECK(load(root, static_cast<int>(first + 2)).find("have the same ID") != std::string::npos);
        CHECK(load(root, 55555).find("bad.json") != std::string::npos);
        Catalog fresh(root, database::Scope::Game);
        int broken = 0, doubled = 0;
        for (const auto& record : fresh.records()) { broken += !record->broken.empty(); doubled += !record->problems.empty(); }
        CHECK(broken == 2 && doubled == 2 && fresh.unsaved() == 0);
    }
    // A player changes nothing that comes with the game.
    {
        std::map<std::string, std::string> game;
        for (const auto& entry : fs::recursive_directory_iterator(root / "database")) if (entry.is_regular_file()) game[database::utf8(entry.path())] = database::read_file(entry.path());
        const auto untouched = [&] {
            size_t files = 0;
            for (const auto& entry : fs::recursive_directory_iterator(root / "database")) if (entry.is_regular_file()) { ++files; if (game[database::utf8(entry.path())] != database::read_file(entry.path())) return false; }
            return files == game.size();
        };
        Catalog own(root);
        Record& ship = *own.find(SHIPS, 1169);
        change(own, ship, "/name", "My Iowa");
        const auto copies = own.copy(ship, {{{Pointer("/name"), "Mine"}}, {{Pointer("/name"), "Mine"}}});
        CHECK(copies[0]->id() == database::FIRST_PLAYER_ID && ship.differs() && own.save().empty() && untouched());
        CHECK(fs::exists(root / "player/database/ships/iowa_class_1984.json") && fs::exists(root / "player/database/ships/mine.json"));
        std::string name;
        CHECK(load(root, 1169, &name).empty() && name == "My Iowa");
        CHECK(load(root, static_cast<int>(database::FIRST_PLAYER_ID), &name).empty() && name == "Mine");
        CHECK(scenario_files::platforms(root).at(1169).name == "My Iowa" && scenario_files::platforms(root).count(static_cast<int>(database::FIRST_PLAYER_ID)));
        // Those who maintain the game do not see it, and get other numbers.
        Catalog game_files(root, database::Scope::Game);
        CHECK(game_files.find(SHIPS, 1169)->name() != "My Iowa" && game_files.next_id() < database::FIRST_PLAYER_ID);

        Catalog again(root);
        Record& mine = *again.find(SHIPS, 1169);
        CHECK(mine.own && mine.differs() && mine.problems.empty() && !mine.changed() && again.unsaved() == 0);
        bool refused = false;
        try { again.edit({{&mine, nullptr}}); } catch (const std::exception&) { refused = true; }
        CHECK(refused);
        again.edit({{&mine, mine.original}});
        CHECK(mine.changed() && again.save().empty() && !mine.own && !fs::exists(root / "player/database/ships/iowa_class_1984.json"));
        change(again, mine, "/name", "Again"); // And once more, after going back.
        CHECK(again.save().empty() && mine.own && untouched());
        again.edit({{again.find(SHIPS, database::FIRST_PLAYER_ID + 1), nullptr}});
        CHECK(again.save().empty() && again.next_id() == database::FIRST_PLAYER_ID + 2);
        // A broken version of one's own leaves the game's.
        std::ofstream(root / "player/database/ships/iowa_class_1984.json") << "{";
        CHECK(load(root, 1169, &name).empty() && name != "Again");
        Catalog broken(root);
        CHECK(!broken.find(SHIPS, 1169)->own && broken.find(SHIPS, 1169)->problems.empty());
        change(broken, *broken.find(SHIPS, 1169), "/name", "Beside it");
        CHECK(broken.save().empty() && fs::exists(root / "player/database/ships/iowa_class_1984_1169.json"));
    }
    // What earlier versions kept elsewhere moves in, and never over anything.
    {
        for (const char* folder : {"scenarios/user", "games", "player/scenarios"}) fs::create_directories(root / folder);
        for (const char* file : {"scenarios/user/a.json", "scenarios/user/b.json", "player/scenarios/a.json", "games/g.hgame", "config/doctrines_user.json"}) std::ofstream(root / file) << file;
        CHECK(player_folder::gather(root) == 4 && player_folder::gather(root) == 0);
        CHECK(!fs::exists(root / "scenarios/user") && !fs::exists(root / "games"));
        CHECK(database::read_file(root / "player/scenarios/a.json") == "player/scenarios/a.json" && database::read_file(root / "player/scenarios/a_2.json") == "scenarios/user/a.json");
        CHECK(fs::exists(root / "player/scenarios/b.json") && fs::exists(root / "player/games/g.hgame") && fs::exists(root / "player/doctrines.json"));
    }
    fs::remove_all(root);
    std::printf("database catalog: ok\n");
}
