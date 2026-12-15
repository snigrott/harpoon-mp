#include "sim_core.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

static void check(bool value) { if (!value) std::abort(); }

static void execute(sqlite3* db, const std::string& sql) {
    char* error = nullptr;
    const int rc = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        const std::string message = error ? error : sqlite3_errmsg(db);
        sqlite3_free(error);
        throw std::runtime_error(message);
    }
    sqlite3_free(error);
}

static void create_database(const std::filesystem::path& path, const char* schema_path) {
    std::ifstream file(schema_path);
    check(static_cast<bool>(file));
    const std::string schema((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
    sqlite3* db = nullptr;
    check(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
    execute(db, schema);
    sqlite3_close(db);
}

int main() {
    const auto dir = std::filesystem::temp_directory_path();
    const auto reference_path = dir / "harpoon_mp_22_scenario_loader_reference.db3";
    const auto scenario_path = dir / "harpoon_mp_22_scenario_loader_scenario.db3";
    std::filesystem::remove(reference_path);
    std::filesystem::remove(scenario_path);

    create_database(reference_path, HARPOON_REFERENCE_SCHEMA_PATH);
    create_database(scenario_path, HARPOON_SCENARIO_SCHEMA_PATH);

    sqlite3* db = nullptr;
    check(sqlite3_open(reference_path.string().c_str(), &db) == SQLITE_OK);
    execute(db, R"SQL(
        INSERT INTO ships(ship_id,name,max_speed_kts,damage_points)
            VALUES(7,'Loader Test Frigate',30,100);
        INSERT INTO ship_damage_effects(ship_id,damage_percent,speed_percent) VALUES
            (7,0,100),(7,25,90),(7,50,75),(7,75,50),(7,90,25),(7,100,0);
    )SQL");
    sqlite3_close(db);

    check(sqlite3_open(scenario_path.string().c_str(), &db) == SQLITE_OK);
    execute(db, R"SQL(
        INSERT INTO scenarios(id,slug,title) VALUES(1,'cpp-loader-test','C++ loader test');
        INSERT INTO sides(id,scenario_id,code,name) VALUES
            (1,1,'BLUE','Blue'),(2,1,'RED','Red');
        INSERT INTO scenario_ships
            (instance_id,scenario_id,side_id,reference_ship_id,name,x_nm,y_nm,
             heading_deg,speed_kts,current_dp,alive,ship_definition_json)
        VALUES
            (1,1,2,7,'Scenario Frigate',12.5,-4.0,225.0,15.0,73,1,
             '{"ship":{"ship_id":7,"name":"Loader Test Frigate","max_speed_kts":30,"damage_points":100},"maneuvering":null,"damage_effects":[],"normal_loadout":{}}');
    )SQL");
    sqlite3_close(db);

    Simulation sim;
    check(sim.load_scenario(scenario_path.c_str(), reference_path.c_str()));
    check(sim.entities.size() == 1);
    const Entity& ship = sim.entities.front();
    check(ship.platform_source_id == 7);
    check(ship.side == Side::Red);
    check(std::string(ship.name) == "Scenario Frigate");
    check(ship.x_nm == 12.5 && ship.y_nm == -4.0);
    check(ship.heading_deg == 225.0 && ship.speed_kts == 15.0);
    check(ship.dp == 73 && ship.max_dp == 100);
    check(ship.max_speed_kts == 30.0 && ship.base_max_speed_kts == 30.0);

    std::filesystem::remove(reference_path);
    std::filesystem::remove(scenario_path);
    return 0;
}
