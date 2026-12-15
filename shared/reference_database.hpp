#pragma once

// Harpoon MP 2.2 read-only master reference database loader.
// All nullable schema fields remain std::optional; NULL is never converted to zero.

#include <sqlite3.h>

#include <cmath>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace harpoon::reference {

struct Ship {
    int id{}; std::string name;
    std::optional<std::string> hull_number, class_name, ship_type, operator_country, propulsion, radar_target_class, notes;
    std::optional<int> commissioned_year, decommissioned_year, damage_points, belt_armor, deck_armor;
    std::optional<double> source_damage_points;
    std::optional<int> displacement_standard_t, displacement_full_t;
    std::optional<double> length_m, beam_m, draft_m, max_speed_kts;
};
struct Maneuvering {
    int ship_id{};
    std::optional<double> standard_turn_rate_deg_min, hard_turn_rate_deg_min, standard_turn_advance_yd,
        hard_turn_advance_yd, speed_loss_per_45_deg_kts, acceleration_to_75_percent_max_min,
        acceleration_over_75_percent_max_min, deceleration_kts_min;
    std::optional<int> restricted_turn, single_prop;
    std::optional<std::string> notes;
};
struct DamageEffect { int ship_id{}, damage_percent{}; std::optional<double> speed_percent; std::optional<std::string> notes, source_system, source_reference; };
struct Radar {
    int id{}; std::string name;
    std::optional<std::string> function, notes;
    std::optional<int> generation;
    std::optional<double> range_large_nm, range_medium_nm, range_small_nm, range_very_small_nm, range_stealthy_nm, source_max_range_nm;
};
struct ShipRadar { int id{}, ship_id{}, radar_id{}; std::optional<int> quantity; std::optional<std::string> notes, firing_arc; };
struct ESM {
    int id{}; std::string name;
    std::optional<int> generation;
    std::optional<std::string> frequency_bands, notes;
    std::optional<double> bearing_accuracy_deg;
};
struct ShipESM { int id{}, ship_id{}, esm_id{}; std::optional<int> quantity; std::optional<std::string> notes, firing_arc; };
struct Missile {
    int id{}; std::string name;
    std::optional<std::string> guidance_type, seeker_type, notes;
    std::optional<int> seeker_generation;
    std::optional<double> speed_kts, minimum_range_nm, maximum_range_nm, warhead_damage, armor_penetration;
};
struct Launcher {
    int id{}; std::string name;
    std::optional<std::string> launcher_type, notes;
    std::optional<int> capacity, reloadable;
};
struct LauncherMissile { int launcher_id{}, missile_id{}; };
struct ShipLauncherMissile { int ship_launcher_id{}, launcher_id{}, missile_id{}; std::optional<int> rounds; };
struct ShipLauncher {
    int id{}, ship_id{}, launcher_id{};
    std::optional<int> mount_count, cells_per_mount;
    std::optional<std::string> firing_arc, notes;
};
struct Gun {
    int id{}; std::string name;
    std::optional<double> caliber_mm, rate_of_fire_rpm;
    std::optional<int> barrels;
    std::optional<std::string> notes;
};
struct GunAmmunition {
    int id{}, gun_id{}; std::string name;
    std::optional<double> range_short_yd, range_medium_yd, range_long_yd,
        penetration_short, penetration_medium, penetration_long, damage;
    std::optional<std::string> notes;
};
struct ShipGun {
    int id{}, ship_id{}, gun_id{};
    std::optional<int> mount_count;
    std::optional<std::string> firing_arc, notes;
};
struct ShipGunAmmunition { int ship_gun_id{}, ammunition_id{}; std::optional<int> rounds, mount_rounds, ready_service_rounds; };
struct Torpedo {
    int id{}; std::string name;
    std::optional<double> diameter_mm, damage_vs_surface, armor_penetration;
    std::optional<std::string> guidance_type, notes;
    std::optional<int> generation;
};
struct TorpedoPerformance {
    int torpedo_id{}; std::string speed_mode;
    std::optional<double> speed_kts, range_kyd;
};
struct LauncherTorpedo { int launcher_id{}, torpedo_id{}; };
struct ShipLauncherTorpedo { int ship_launcher_id{}, launcher_id{}, torpedo_id{}; std::optional<int> rounds; };

struct Catalog {
    std::vector<Ship> ships;
    std::vector<Maneuvering> maneuvering;
    std::vector<DamageEffect> damage_effects;
    std::vector<Radar> radars;
    std::vector<ShipRadar> ship_radars;
    std::vector<ESM> esm_systems;
    std::vector<ShipESM> ship_esm;
    std::vector<Missile> missiles;
    std::vector<Launcher> launchers;
    std::vector<LauncherMissile> launcher_missiles;
    std::vector<ShipLauncherMissile> ship_launcher_missiles;
    std::vector<ShipLauncher> ship_launchers;
    std::vector<Gun> guns;
    std::vector<GunAmmunition> gun_ammunition;
    std::vector<ShipGun> ship_guns;
    std::vector<ShipGunAmmunition> ship_gun_ammunition;
    std::vector<Torpedo> torpedoes;
    std::vector<TorpedoPerformance> torpedo_performance;
    std::vector<LauncherTorpedo> launcher_torpedoes;
    std::vector<ShipLauncherTorpedo> ship_launcher_torpedoes;
};

namespace detail {
class Database {
public:
    explicit Database(const std::filesystem::path& path) {
        const auto rc = sqlite3_open_v2(path.string().c_str(), &db_,
            SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX, nullptr);
        if (rc != SQLITE_OK) {
            const std::string message = db_ ? sqlite3_errmsg(db_) : "unable to allocate SQLite handle";
            if (db_) sqlite3_close(db_);
            db_ = nullptr;
            throw std::runtime_error("Cannot open reference database read-only: " + message);
        }
        char* error = nullptr;
        if (sqlite3_exec(db_, "PRAGMA foreign_keys=ON;", nullptr, nullptr, &error) != SQLITE_OK) {
            const std::string message = error ? error : sqlite3_errmsg(db_);
            sqlite3_free(error);
            throw std::runtime_error("Cannot enable SQLite foreign keys: " + message);
        }
    }
    ~Database() { if (db_) sqlite3_close(db_); }
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    sqlite3* get() const { return db_; }
private:
    sqlite3* db_{};
};

class Statement {
public:
    Statement(sqlite3* db, const char* sql) {
        if (sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr) != SQLITE_OK)
            throw std::runtime_error(std::string("Reference database query failed: ") + sqlite3_errmsg(db) + " [" + sql + "]");
    }
    ~Statement() { if (stmt_) sqlite3_finalize(stmt_); }
    sqlite3_stmt* get() const { return stmt_; }
private:
    sqlite3_stmt* stmt_{};
};

template<class F> void rows(sqlite3* db, const char* sql, F&& consume) {
    Statement statement(db, sql);
    int rc;
    while ((rc = sqlite3_step(statement.get())) == SQLITE_ROW) consume(statement.get());
    if (rc != SQLITE_DONE)
        throw std::runtime_error(std::string("Reference database read failed: ") + sqlite3_errmsg(db) + " [" + sql + "]");
}
inline std::string required_text(sqlite3_stmt* s, int c, const char* field) {
    if (sqlite3_column_type(s,c) == SQLITE_NULL)
        throw std::runtime_error(std::string("Required reference field is NULL: ") + field);
    const auto* p = sqlite3_column_text(s,c);
    if (!p || !*p) throw std::runtime_error(std::string("Required reference field is empty: ") + field);
    return reinterpret_cast<const char*>(p);
}
inline std::optional<std::string> text(sqlite3_stmt* s,int c) {
    if (sqlite3_column_type(s,c)==SQLITE_NULL) return std::nullopt;
    const auto* p=sqlite3_column_text(s,c); return std::string(reinterpret_cast<const char*>(p));
}
inline std::optional<int> integer(sqlite3_stmt* s,int c) {
    if (sqlite3_column_type(s,c)==SQLITE_NULL) return std::nullopt;
    return sqlite3_column_int(s,c);
}
inline std::optional<double> real(sqlite3_stmt* s,int c) {
    if (sqlite3_column_type(s,c)==SQLITE_NULL) return std::nullopt;
    const double v=sqlite3_column_double(s,c);
    if (!std::isfinite(v)) throw std::runtime_error("Non-finite numeric value in reference database");
    return v;
}
inline int required_int(sqlite3_stmt* s,int c,const char* field) {
    if (sqlite3_column_type(s,c)==SQLITE_NULL) throw std::runtime_error(std::string("Required reference field is NULL: ")+field);
    return sqlite3_column_int(s,c);
}
inline double required_real(sqlite3_stmt* s,int c,const char* field) {
    if (sqlite3_column_type(s,c)==SQLITE_NULL) throw std::runtime_error(std::string("Required reference field is NULL: ")+field);
    const double v=sqlite3_column_double(s,c);
    if (!std::isfinite(v)) throw std::runtime_error(std::string("Non-finite reference field: ")+field);
    return v;
}
inline void validate_integrity(sqlite3* db) {
    rows(db,"PRAGMA quick_check;",[](sqlite3_stmt* s) {
        const auto result=required_text(s,0,"PRAGMA quick_check");
        if (result!="ok") throw std::runtime_error("SQLite quick_check failed: "+result);
    });
    rows(db,"PRAGMA foreign_key_check;",[](sqlite3_stmt* s) {
        throw std::runtime_error("Reference database has a foreign-key violation in table "+
            std::string(reinterpret_cast<const char*>(sqlite3_column_text(s,0)))+
            " at row "+std::to_string(sqlite3_column_int64(s,1)));
    });
}
} // namespace detail

inline Catalog load(const std::filesystem::path& path) {
    detail::Database connection(path);
    sqlite3* db=connection.get();
    detail::validate_integrity(db);
    Catalog c;
    using namespace detail;

    rows(db,"SELECT ship_id,name,hull_number,class_name,ship_type,operator_country,commissioned_year,decommissioned_year,displacement_standard_t,displacement_full_t,length_m,beam_m,draft_m,propulsion,max_speed_kts,damage_points,belt_armor,deck_armor,radar_target_class,notes,source_damage_points FROM ships ORDER BY ship_id;",[&](sqlite3_stmt*s){
        Ship x; x.id=required_int(s,0,"ships.ship_id"); x.name=required_text(s,1,"ships.name");
        x.hull_number=text(s,2); x.class_name=text(s,3); x.ship_type=text(s,4); x.operator_country=text(s,5);
        x.commissioned_year=integer(s,6); x.decommissioned_year=integer(s,7);
        x.displacement_standard_t=integer(s,8); x.displacement_full_t=integer(s,9);
        x.length_m=real(s,10); x.beam_m=real(s,11); x.draft_m=real(s,12); x.propulsion=text(s,13);
        x.max_speed_kts=real(s,14); x.damage_points=integer(s,15); x.belt_armor=integer(s,16);
        x.deck_armor=integer(s,17); x.radar_target_class=text(s,18); x.notes=text(s,19); x.source_damage_points=real(s,20);
        if (!x.max_speed_kts || *x.max_speed_kts<0) throw std::runtime_error("Ship "+x.name+" is missing a valid max_speed_kts");
        if (!x.damage_points || *x.damage_points<=0) throw std::runtime_error("Ship "+x.name+" is missing valid damage_points");
        c.ships.push_back(std::move(x));
    });
    rows(db,"SELECT ship_id,standard_turn_rate_deg_min,hard_turn_rate_deg_min,standard_turn_advance_yd,hard_turn_advance_yd,speed_loss_per_45_deg_kts,acceleration_to_75_percent_max_min,acceleration_over_75_percent_max_min,deceleration_kts_min,restricted_turn,single_prop,notes FROM ship_maneuvering ORDER BY ship_id;",[&](sqlite3_stmt*s){
        Maneuvering x; x.ship_id=required_int(s,0,"ship_maneuvering.ship_id");
        x.standard_turn_rate_deg_min=real(s,1); x.hard_turn_rate_deg_min=real(s,2);
        x.standard_turn_advance_yd=real(s,3); x.hard_turn_advance_yd=real(s,4);
        x.speed_loss_per_45_deg_kts=real(s,5); x.acceleration_to_75_percent_max_min=real(s,6);
        x.acceleration_over_75_percent_max_min=real(s,7); x.deceleration_kts_min=real(s,8);
        x.restricted_turn=integer(s,9); x.single_prop=integer(s,10); x.notes=text(s,11); c.maneuvering.push_back(std::move(x));
    });
    rows(db,"SELECT ship_id,damage_percent,speed_percent,notes,source_system,source_reference FROM ship_damage_effects ORDER BY ship_id,damage_percent;",[&](sqlite3_stmt*s){
        DamageEffect x; x.ship_id=required_int(s,0,"ship_damage_effects.ship_id"); x.damage_percent=required_int(s,1,"ship_damage_effects.damage_percent");
        x.speed_percent=real(s,2); x.notes=text(s,3); x.source_system=text(s,4); x.source_reference=text(s,5);
        if (!x.speed_percent || *x.speed_percent<0 || *x.speed_percent>100) throw std::runtime_error("Missing/invalid speed_percent for ship "+std::to_string(x.ship_id)+" at damage "+std::to_string(x.damage_percent)+"%");
        c.damage_effects.push_back(std::move(x));
    });
    rows(db,"SELECT radar_id,name,function,generation,range_large_nm,range_medium_nm,range_small_nm,range_very_small_nm,range_stealthy_nm,notes,source_max_range_nm FROM radars ORDER BY radar_id;",[&](sqlite3_stmt*s){
        Radar x; x.id=required_int(s,0,"radars.radar_id"); x.name=required_text(s,1,"radars.name"); x.function=text(s,2); x.generation=integer(s,3);
        x.range_large_nm=real(s,4); x.range_medium_nm=real(s,5); x.range_small_nm=real(s,6); x.range_very_small_nm=real(s,7); x.range_stealthy_nm=real(s,8); x.notes=text(s,9); x.source_max_range_nm=real(s,10); c.radars.push_back(std::move(x));
    });
    rows(db,"SELECT ship_radar_id,ship_id,radar_id,quantity,notes,firing_arc FROM ship_radars ORDER BY ship_radar_id;",[&](sqlite3_stmt*s){
        ShipRadar x; x.id=required_int(s,0,"ship_radars.ship_radar_id"); x.ship_id=required_int(s,1,"ship_radars.ship_id"); x.radar_id=required_int(s,2,"ship_radars.radar_id"); x.quantity=integer(s,3); x.notes=text(s,4); x.firing_arc=text(s,5); c.ship_radars.push_back(std::move(x));
    });
    rows(db,"SELECT esm_id,name,generation,frequency_bands,bearing_accuracy_deg,notes FROM esm_systems ORDER BY esm_id;",[&](sqlite3_stmt*s){
        ESM x; x.id=required_int(s,0,"esm_systems.esm_id"); x.name=required_text(s,1,"esm_systems.name"); x.generation=integer(s,2); x.frequency_bands=text(s,3); x.bearing_accuracy_deg=real(s,4); x.notes=text(s,5); c.esm_systems.push_back(std::move(x));
    });
    rows(db,"SELECT ship_esm_id,ship_id,esm_id,quantity,notes,firing_arc FROM ship_esm ORDER BY ship_esm_id;",[&](sqlite3_stmt*s){
        ShipESM x; x.id=required_int(s,0,"ship_esm.ship_esm_id"); x.ship_id=required_int(s,1,"ship_esm.ship_id"); x.esm_id=required_int(s,2,"ship_esm.esm_id"); x.quantity=integer(s,3); x.notes=text(s,4); x.firing_arc=text(s,5); c.ship_esm.push_back(std::move(x));
    });
    rows(db,"SELECT missile_id,name,guidance_type,seeker_type,seeker_generation,speed_kts,minimum_range_nm,maximum_range_nm,warhead_damage,armor_penetration,notes FROM missiles ORDER BY missile_id;",[&](sqlite3_stmt*s){
        Missile x; x.id=required_int(s,0,"missiles.missile_id"); x.name=required_text(s,1,"missiles.name"); x.guidance_type=text(s,2); x.seeker_type=text(s,3); x.seeker_generation=integer(s,4);
        x.speed_kts=real(s,5); x.minimum_range_nm=real(s,6); x.maximum_range_nm=real(s,7); x.warhead_damage=real(s,8); x.armor_penetration=real(s,9); x.notes=text(s,10); c.missiles.push_back(std::move(x));
    });
    rows(db,"SELECT launcher_id,name,launcher_type,capacity,reloadable,notes FROM launchers ORDER BY launcher_id;",[&](sqlite3_stmt*s){
        Launcher x; x.id=required_int(s,0,"launchers.launcher_id"); x.name=required_text(s,1,"launchers.name"); x.launcher_type=text(s,2); x.capacity=integer(s,3); x.reloadable=integer(s,4); x.notes=text(s,5); c.launchers.push_back(std::move(x));
    });
    rows(db,"SELECT launcher_id,missile_id FROM launcher_missiles ORDER BY launcher_id,missile_id;",[&](sqlite3_stmt*s){
        c.launcher_missiles.push_back({required_int(s,0,"launcher_missiles.launcher_id"),required_int(s,1,"launcher_missiles.missile_id")});
    });
    rows(db,"SELECT ship_launcher_id,launcher_id,missile_id,rounds FROM ship_launcher_missiles ORDER BY ship_launcher_id,missile_id;",[&](sqlite3_stmt*s){
        ShipLauncherMissile x; x.ship_launcher_id=required_int(s,0,"ship_launcher_missiles.ship_launcher_id");
        x.launcher_id=required_int(s,1,"ship_launcher_missiles.launcher_id");
        x.missile_id=required_int(s,2,"ship_launcher_missiles.missile_id"); x.rounds=integer(s,3);
        c.ship_launcher_missiles.push_back(std::move(x));
    });
    rows(db,"SELECT ship_launcher_id,ship_id,launcher_id,mount_count,firing_arc,cells_per_mount,notes FROM ship_launchers ORDER BY ship_launcher_id;",[&](sqlite3_stmt*s){
        ShipLauncher x; x.id=required_int(s,0,"ship_launchers.ship_launcher_id"); x.ship_id=required_int(s,1,"ship_launchers.ship_id"); x.launcher_id=required_int(s,2,"ship_launchers.launcher_id");
        x.mount_count=integer(s,3); x.firing_arc=text(s,4); x.cells_per_mount=integer(s,5); x.notes=text(s,6); c.ship_launchers.push_back(std::move(x));
    });
    rows(db,"SELECT gun_id,name,caliber_mm,barrels,rate_of_fire_rpm,notes FROM guns ORDER BY gun_id;",[&](sqlite3_stmt*s){
        Gun x; x.id=required_int(s,0,"guns.gun_id"); x.name=required_text(s,1,"guns.name"); x.caliber_mm=real(s,2); x.barrels=integer(s,3); x.rate_of_fire_rpm=real(s,4); x.notes=text(s,5); c.guns.push_back(std::move(x));
    });
    rows(db,"SELECT ammunition_id,gun_id,name,range_short_yd,range_medium_yd,range_long_yd,penetration_short,penetration_medium,penetration_long,damage,notes FROM gun_ammunition ORDER BY ammunition_id;",[&](sqlite3_stmt*s){
        GunAmmunition x; x.id=required_int(s,0,"gun_ammunition.ammunition_id"); x.gun_id=required_int(s,1,"gun_ammunition.gun_id"); x.name=required_text(s,2,"gun_ammunition.name");
        x.range_short_yd=real(s,3); x.range_medium_yd=real(s,4); x.range_long_yd=real(s,5); x.penetration_short=real(s,6); x.penetration_medium=real(s,7); x.penetration_long=real(s,8); x.damage=real(s,9); x.notes=text(s,10); c.gun_ammunition.push_back(std::move(x));
    });
    rows(db,"SELECT ship_gun_id,ship_id,gun_id,mount_count,firing_arc,notes FROM ship_guns ORDER BY ship_gun_id;",[&](sqlite3_stmt*s){
        ShipGun x; x.id=required_int(s,0,"ship_guns.ship_gun_id"); x.ship_id=required_int(s,1,"ship_guns.ship_id"); x.gun_id=required_int(s,2,"ship_guns.gun_id"); x.mount_count=integer(s,3); x.firing_arc=text(s,4); x.notes=text(s,5); c.ship_guns.push_back(std::move(x));
    });
    rows(db,"SELECT ship_gun_id,ammunition_id,rounds,mount_rounds,ready_service_rounds FROM ship_gun_ammunition ORDER BY ship_gun_id,ammunition_id;",[&](sqlite3_stmt*s){
        ShipGunAmmunition x; x.ship_gun_id=required_int(s,0,"ship_gun_ammunition.ship_gun_id"); x.ammunition_id=required_int(s,1,"ship_gun_ammunition.ammunition_id"); x.rounds=integer(s,2); x.mount_rounds=integer(s,3); x.ready_service_rounds=integer(s,4); c.ship_gun_ammunition.push_back(std::move(x));
    });
    rows(db,"SELECT torpedo_id,name,diameter_mm,guidance_type,generation,damage_vs_surface,armor_penetration,notes FROM torpedoes ORDER BY torpedo_id;",[&](sqlite3_stmt*s){
        Torpedo x; x.id=required_int(s,0,"torpedoes.torpedo_id"); x.name=required_text(s,1,"torpedoes.name"); x.diameter_mm=real(s,2); x.guidance_type=text(s,3); x.generation=integer(s,4); x.damage_vs_surface=real(s,5); x.armor_penetration=real(s,6); x.notes=text(s,7); c.torpedoes.push_back(std::move(x));
    });
    rows(db,"SELECT torpedo_id,speed_mode,speed_kts,range_kyd FROM torpedo_performance ORDER BY torpedo_id,speed_mode;",[&](sqlite3_stmt*s){
        TorpedoPerformance x; x.torpedo_id=required_int(s,0,"torpedo_performance.torpedo_id"); x.speed_mode=required_text(s,1,"torpedo_performance.speed_mode"); x.speed_kts=real(s,2); x.range_kyd=real(s,3); c.torpedo_performance.push_back(std::move(x));
    });
    rows(db,"SELECT launcher_id,torpedo_id FROM launcher_torpedoes ORDER BY launcher_id,torpedo_id;",[&](sqlite3_stmt*s){
        c.launcher_torpedoes.push_back({required_int(s,0,"launcher_torpedoes.launcher_id"),required_int(s,1,"launcher_torpedoes.torpedo_id")});
    });
    rows(db,"SELECT ship_launcher_id,launcher_id,torpedo_id,rounds FROM ship_launcher_torpedoes ORDER BY ship_launcher_id,torpedo_id;",[&](sqlite3_stmt*s){
        ShipLauncherTorpedo x; x.ship_launcher_id=required_int(s,0,"ship_launcher_torpedoes.ship_launcher_id"); x.launcher_id=required_int(s,1,"ship_launcher_torpedoes.launcher_id"); x.torpedo_id=required_int(s,2,"ship_launcher_torpedoes.torpedo_id"); x.rounds=integer(s,3); c.ship_launcher_torpedoes.push_back(std::move(x));
    });

    std::map<int,int> damage_rows;
    for (const auto& d:c.damage_effects) ++damage_rows[d.ship_id];
    for (const auto& ship:c.ships) {
        if (damage_rows[ship.id]!=6)
            throw std::runtime_error("Ship "+ship.name+" must have exactly six ship_damage_effects rows (0,25,50,75,90,100)");
        for (int threshold : {0,25,50,75,90,100}) {
            bool found=false;
            for (const auto& d:c.damage_effects) if (d.ship_id==ship.id && d.damage_percent==threshold) found=true;
            if (!found) throw std::runtime_error("Ship "+ship.name+" is missing damage threshold "+std::to_string(threshold));
        }
    }
    return c;
}

} // namespace harpoon::reference
