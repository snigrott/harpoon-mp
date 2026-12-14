#include "sim_core.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

static void check(bool value) { if (!value) std::abort(); }

int main() {
    using namespace harpoon::data;

    const auto root = std::filesystem::temp_directory_path() / "harpoon_mp_import_test";
    std::filesystem::create_directories(root);
    const auto platform_path = root / "platform.json";
    const auto weapons_path = root / "weapons.json";

    {
        std::ofstream out(platform_path);
        out << R"({
          "ID": 2104,
          "Name": "Perry test",
          "MaxSpeed": 29.0,
          "DamagePoints": 345.0,
          "Sensors": [
            {"ComponentID":1,"SensorID":1410,"Name":"Search radar","Role":"Air search","MaxRange":250.0,"Arc":"360"}
          ],
          "Mounts": [
            {"ComponentID":1,"MountID":1105,"Name":"Launcher A","Arc":"360",
             "Weapons":[{"WeaponID":1912,"Name":"Harpoon","Quantity":8}]},
            {"ComponentID":2,"MountID":1105,"Name":"Launcher B","Arc":"PS1,PS2",
             "Weapons":[{"WeaponID":1912,"Name":"Harpoon","Quantity":4}]}
          ],
          "Magazines": [
            {"MagazineID":412,"Name":"Reloads","Weapons":[{"WeaponID":1912,"Name":"Harpoon","Quantity":12}]}
          ],
          "AircraftFacilities": []
        })";
    }
    {
        std::ofstream out(weapons_path);
        out << R"({
          "1912": {
            "ID":1912,"Name":"RGM-84D Harpoon IC","Type":2001,
            "MaxRangeAir":0.0,"MaxRangeSurface":75.0,"MaxRangeSubsurface":0.0,
            "MaxSpeed":500,"Guidance":"Inertial + Active Radar Homing",
            "Warheads":[{"DamagePoints":185.0,"NumberOfWarheads":1}]
          }
        })";
    }

    const auto result = import_files({platform_path}, weapons_path);
    check(result.ok());
    check(result.platforms.size() == 1);
    check(result.weapons.size() == 1);

    const auto& platform = result.platforms.front();
    check(platform.source_id == 2104);
    check(platform.name == "Perry test");
    check(platform.max_speed == 29.0);
    check(platform.damage_points == 345.0);
    check(platform.sensors.size() == 1);
    check(platform.mounts.size() == 2);
    check(platform.mounts[0].component_id != platform.mounts[1].component_id);
    check(platform.mounts[0].mount_source_id == platform.mounts[1].mount_source_id);
    check(platform.mounts[0].weapons.front().quantity == 8);
    check(platform.magazines.size() == 1);
    check(platform.magazines.front().weapons.front().quantity == 12);
    check(result.weapons.at(1912).max_range_surface == 75.0);
    check(result.weapons.at(1912).warhead_damage_dp == 185.0);

    // Unresolved references are reported rather than silently discarded.
    {
        std::ofstream out(platform_path);
        out << R"({"ID":1842,"Name":"Krivak test","MaxSpeed":32,"DamagePoints":295,
                   "Mounts":[{"ComponentID":1,"MountID":1,"Weapons":[
                     {"WeaponID":9999,"Name":"Missing","Quantity":1}]}]})";
    }
    const auto invalid = import_files({platform_path}, weapons_path);
    check(!invalid.ok());
    check(invalid.errors.size() == 1);
    check(invalid.errors.front().find("9999") != std::string::npos);


    // Runtime integration applies source identity and Harpoon DP only.
    // Source MaxSpeed is deliberately not mapped because its units are unverified.
    const auto runtime_blue_path = root / "runtime-blue.json";
    const auto runtime_red_path = root / "runtime-red.json";
    {
        std::ofstream out(runtime_blue_path);
        out << R"({"ID":2104,"Name":"Imported Perry","MaxSpeed":999,"DamagePoints":345})";
    }
    {
        std::ofstream out(runtime_red_path);
        out << R"({"ID":1842,"Name":"Imported Krivak","MaxSpeed":999,"DamagePoints":295})";
    }
    Simulation simulation;
    const auto db_path = (root / "scenario.db").string();
    check(simulation.load_scenario(db_path.c_str()));
    check(simulation.load_platform_data({runtime_blue_path, runtime_red_path}, weapons_path));
    const Entity* blue_entity = nullptr;
    const Entity* red_entity = nullptr;
    for (const auto& entity : simulation.entities) {
        if (entity.side == Side::Blue && !entity.is_missile) blue_entity = &entity;
        if (entity.side == Side::Red && !entity.is_missile && !red_entity) red_entity = &entity;
    }
    check(blue_entity && red_entity);
    check(std::string(blue_entity->name) == "Imported Perry");
    check(blue_entity->max_dp == 345);
    check(std::string(red_entity->name) == "Imported Krivak");
    check(red_entity->max_dp == 295);
    check(blue_entity->max_speed_kts != 999);
    check(simulation.source_platforms.size() == 2);
    check(simulation.source_weapons.size() == 1);

    std::filesystem::remove_all(root);
    return 0;
}
