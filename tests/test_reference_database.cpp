#include "reference_database.hpp"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

static void check(bool value) { if (!value) std::abort(); }

int main() {
    const auto path = std::filesystem::temp_directory_path() / "harpoon_mp_22_reference_test.db3";
    std::filesystem::remove(path);

    std::ifstream schema_file(HARPOON_SCHEMA_PATH);
    check(static_cast<bool>(schema_file));
    const std::string schema((std::istreambuf_iterator<char>(schema_file)), std::istreambuf_iterator<char>());

    sqlite3* db = nullptr;
    check(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
    char* error = nullptr;
    check(sqlite3_exec(db, schema.c_str(), nullptr, nullptr, &error) == SQLITE_OK);
    sqlite3_free(error);

    const char* fixture = R"SQL(
      INSERT INTO ships(ship_id,name,max_speed_kts,damage_points,source_damage_points,belt_armor,deck_armor)
        VALUES(1,'Test frigate',30,120,240,0,0);
      INSERT INTO ship_maneuvering(ship_id,standard_turn_rate_deg_min,hard_turn_rate_deg_min)
        VALUES(1,2.0,4.0);
      INSERT INTO ship_damage_effects(ship_id,damage_percent,speed_percent,source_reference) VALUES
        (1,0,100,'test appendix'),(1,25,90,'test appendix'),(1,50,75,'test appendix'),
        (1,75,50,'test appendix'),(1,90,25,'test appendix'),(1,100,0,'test appendix');
      INSERT INTO radars(radar_id,name,range_large_nm,source_max_range_nm) VALUES(1,'Test radar',100,125);
      INSERT INTO ship_radars(ship_radar_id,ship_id,radar_id,quantity,firing_arc) VALUES(1,1,1,1,'360');
      INSERT INTO esm_systems(esm_id,name) VALUES(1,'Test ESM');
      INSERT INTO ship_esm(ship_esm_id,ship_id,esm_id,quantity,firing_arc) VALUES(1,1,1,1,'360');
      INSERT INTO missiles(missile_id,name,speed_kts,maximum_range_nm,warhead_damage) VALUES(1,'Test missile',500,50,80);
      INSERT INTO launchers(launcher_id,name,capacity) VALUES(1,'Test launcher',8);
      INSERT INTO launcher_missiles(launcher_id,missile_id) VALUES(1,1);
      INSERT INTO ship_launchers(ship_launcher_id,ship_id,launcher_id,mount_count,cells_per_mount) VALUES(1,1,1,1,8);
      INSERT INTO ship_launcher_missiles(ship_launcher_id,launcher_id,missile_id,rounds) VALUES(1,1,1,6);
      INSERT INTO guns(gun_id,name,caliber_mm,barrels) VALUES(1,'Test gun',76,1);
      INSERT INTO gun_ammunition(ammunition_id,gun_id,name,penetration_short,penetration_medium,penetration_long)
        VALUES(1,1,'Test round',10,8,6);
      INSERT INTO ship_guns(ship_gun_id,ship_id,gun_id,mount_count) VALUES(1,1,1,1);
      INSERT INTO ship_gun_ammunition(ship_gun_id,ammunition_id,rounds,mount_rounds,ready_service_rounds) VALUES(1,1,100,40,60);
      INSERT INTO torpedoes(torpedo_id,name,diameter_mm,damage_vs_surface) VALUES(1,'Test torpedo',533,60);
      INSERT INTO torpedo_performance(torpedo_id,speed_mode,speed_kts,range_kyd) VALUES(1,'single',45,10);
      INSERT INTO launcher_torpedoes(launcher_id,torpedo_id) VALUES(1,1);
      INSERT INTO ship_launcher_torpedoes(ship_launcher_id,launcher_id,torpedo_id,rounds) VALUES(1,1,1,2);
    )SQL";
    check(sqlite3_exec(db, fixture, nullptr, nullptr, &error) == SQLITE_OK);
    sqlite3_free(error);
    sqlite3_close(db);

    const auto catalog = harpoon::reference::load(path);
    check(catalog.ships.size()==1 && catalog.ships[0].name=="Test frigate");
    check(catalog.ships[0].max_speed_kts && *catalog.ships[0].max_speed_kts==30.0);
    check(catalog.ships[0].source_damage_points && *catalog.ships[0].source_damage_points==240.0);
    check(!catalog.ships[0].propulsion); // SQL NULL remains unknown, not an invented default.
    check(catalog.maneuvering.size()==1 && catalog.damage_effects.size()==6);
    check(catalog.damage_effects[0].source_system && *catalog.damage_effects[0].source_system=="Harpoon V");
    check(catalog.damage_effects[0].source_reference && *catalog.damage_effects[0].source_reference=="test appendix");
    check(catalog.radars.size()==1 && catalog.ship_radars.size()==1);
    check(catalog.radars[0].source_max_range_nm && *catalog.radars[0].source_max_range_nm==125.0);
    check(catalog.ship_radars[0].firing_arc && *catalog.ship_radars[0].firing_arc=="360");
    check(catalog.esm_systems.size()==1 && catalog.ship_esm.size()==1);
    check(catalog.ship_esm[0].firing_arc && *catalog.ship_esm[0].firing_arc=="360");
    check(catalog.missiles.size()==1 && catalog.launchers.size()==1 && catalog.launcher_missiles.size()==1);
    check(catalog.ship_launcher_missiles.size()==1 && catalog.ship_launcher_missiles[0].rounds && *catalog.ship_launcher_missiles[0].rounds==6);
    check(catalog.ship_launchers.size()==1 && catalog.guns.size()==1 && catalog.gun_ammunition.size()==1);
    check(catalog.ship_guns.size()==1 && catalog.ship_gun_ammunition.size()==1);
    check(catalog.ship_gun_ammunition[0].mount_rounds && *catalog.ship_gun_ammunition[0].mount_rounds==40);
    check(catalog.ship_gun_ammunition[0].ready_service_rounds && *catalog.ship_gun_ammunition[0].ready_service_rounds==60);
    check(catalog.torpedoes.size()==1 && catalog.torpedo_performance.size()==1);
    check(catalog.launcher_torpedoes.size()==1 && catalog.ship_launcher_torpedoes.size()==1);

    // An incomplete six-row damage curve is rejected instead of silently defaulted.
    check(sqlite3_open(path.string().c_str(), &db)==SQLITE_OK);
    check(sqlite3_exec(db,"DELETE FROM ship_damage_effects WHERE ship_id=1 AND damage_percent=90;",nullptr,nullptr,&error)==SQLITE_OK);
    sqlite3_free(error);
    sqlite3_close(db);
    bool rejected=false;
    try { (void)harpoon::reference::load(path); }
    catch (const std::runtime_error&) { rejected=true; }
    check(rejected);

    std::filesystem::remove(path);
    return 0;
}
