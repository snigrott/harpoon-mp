#pragma once
#include "protocol.hpp"
#include "platform_import.hpp"
#include <sqlite3.h>
#include <vector>
#include <deque>
#include <string>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <random>
#include <algorithm>
#include <limits>
#include <filesystem>
#include <stdexcept>

struct Entity {
    uint32_t id = 0;
    int platform_source_id = 0;
    Side side = Side::Neutral;
    bool is_missile = false;
    bool radar_active = false;
    bool alive = true;
    char name[32]{};

    double x_nm = 0.0;
    double y_nm = 0.0;
    double heading_deg = 0.0;
    double speed_kts = 0.0;
    double max_speed_kts = 30.0;
    double base_max_speed_kts = 30.0;
    double radar_range_nm = 20.0;
    double esm_range_nm = 45.0;

    // Minimal EMCON scheduler for periodic short radar transmissions.
    EmconMode emcon_mode = EmconMode::Continuous;
    double emcon_period_sec = 120.0;
    double emcon_duration_sec = 8.0;
    double emcon_elapsed_sec = 0.0;

    // Harpoon Damage Points (DP) & Critical Degradation
    int dp = 172;
    int max_dp = 172;
    bool radar_damaged = false;

    // Doctrines (Defensive + Offensive WRA)
    DefenseDoctrine defense{};
    OffenseDoctrine offense{};
    double salvo_cooldown_sec = 0.0; // Prevents rippling entire magazine on consecutive ticks

    // Terminal Defenses (Chaff + CIWS)
    int chaff_count = 6;
    double chaff_timer_sec = 0.0; // > 0 means chaff bloom active

    // Naval Gun Battery (short-range surface gunfire)
    char gun_name[32]{};
    double gun_range_nm = 8.5;
    int gun_damage_dp = 12;
    double gun_reload_sec = 6.0;
    double gun_cooldown_sec = 0.0;
    int gun_ammo = 120;

    // Primary weapon
    char weapon_name[32]{};
    double weapon_range_nm = 50.0;
    double weapon_speed_kts = 460.0;
    int weapon_damage_dp = 85;
    int ammo = 4;

    // Secondary weapon (heavy Russian anti-ship missile for Red)
    char alt_weapon_name[32]{};
    double alt_weapon_range_nm = 0.0;
    double alt_weapon_speed_kts = 0.0;
    int alt_weapon_damage_dp = 140;
    int alt_ammo = 0;

    // Missile flight attributes
    int missile_damage_dp = 85;
    double fuel_remaining_nm = 75.0;
    uint32_t target_id = 0;

    bool was_detected_by_blue = false;
    bool was_detected_by_red = false;
    double last_detected_range_by_blue_nm = 0.0;
    double last_detected_range_by_red_nm = 0.0;
};

class Simulation {
public:
    double sim_time = 0.0;
    std::deque<Entity> entities; // Appending preserves references to existing entities.
    std::vector<std::string> event_log;
    std::string last_event_line;
    uint32_t next_id = 1;

    // Imported source records remain available to later sensor/mount integration.
    std::vector<harpoon::data::PlatformDefinition> source_platforms;
    std::map<int, harpoon::data::SensorDefinition> source_sensors;
    std::map<int, harpoon::data::WeaponDefinition> source_weapons;

    void log_event(const char* fmt, ...) {
        char msg[256];
        va_list args;
        va_start(args, fmt);
        std::vsnprintf(msg, sizeof(msg), fmt, args);
        va_end(args);

        char full[300];
        std::snprintf(full, sizeof(full), "[T+%06.1fs] %s", sim_time, msg);
        event_log.emplace_back(full);
        last_event_line = full;
    }

    void apply_hull_damage(Entity& tgt, int dmg_dp, const char* source_name) {
        tgt.dp -= dmg_dp;
        if (tgt.dp <= 0) {
            tgt.dp = 0;
            tgt.alive = false;
            log_event("IMPACT: %s hit %s for %d DP — SHIP SUNK!",
                      source_name, tgt.name, dmg_dp);
            return;
        }

        double hp_ratio = static_cast<double>(tgt.dp) / tgt.max_dp;
        tgt.max_speed_kts = std::max(8.0, std::round(tgt.base_max_speed_kts * hp_ratio));
        if (tgt.speed_kts > tgt.max_speed_kts) {
            tgt.speed_kts = tgt.max_speed_kts;
        }
        if (hp_ratio <= 0.5 && !tgt.radar_damaged) {
            tgt.radar_damaged = true;
            tgt.radar_active = false;
            log_event("CRITICAL HIT: [%s] %s search radar knocked out! Max speed reduced to %.0f kts.",
                      side_str(tgt.side), tgt.name, tgt.max_speed_kts);
        }
        log_event("IMPACT: %s hit %s for %d DP (Remaining DP: %d/%d, Max SPD: %.0f kts)",
                  source_name, tgt.name, dmg_dp, tgt.dp, tgt.max_dp, tgt.max_speed_kts);
    }

    bool load_scenario(const char* db_path) {
        sqlite3* db = nullptr;
        if (sqlite3_open(db_path, &db) != SQLITE_OK) { sqlite3_close(db); return false; }


        // Load the selected normalized source fields into typed catalogs.
        source_platforms.clear();
        source_sensors.clear();
        source_weapons.clear();
        std::map<int, size_t> platform_index;
        sqlite3_stmt* stmt = nullptr;
        auto column_text = [](sqlite3_stmt* row, int column) -> std::string {
            const auto* value = sqlite3_column_text(row, column);
            return value ? reinterpret_cast<const char*>(value) : "";
        };

        if (sqlite3_prepare_v2(db,
            "SELECT ship_id, name, max_speed_source, damage_points FROM ships ORDER BY ship_id;",
            -1, &stmt, nullptr) != SQLITE_OK) { sqlite3_close(db); return false; }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            harpoon::data::PlatformDefinition platform;
            platform.source_id = sqlite3_column_int(stmt, 0);
            platform.name = column_text(stmt, 1);
            platform.max_speed = sqlite3_column_double(stmt, 2);
            platform.damage_points = sqlite3_column_double(stmt, 3);
            platform_index[platform.source_id] = source_platforms.size();
            source_platforms.push_back(std::move(platform));
        }
        sqlite3_finalize(stmt);

        if (sqlite3_prepare_v2(db,
            "SELECT weapon_id, name, type_id, max_range_air, max_range_surface, "
            "max_range_subsurface, max_speed_source, guidance, warhead_damage_points FROM weapons;",
            -1, &stmt, nullptr) != SQLITE_OK) { sqlite3_close(db); return false; }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            harpoon::data::WeaponDefinition weapon;
            weapon.source_id = sqlite3_column_int(stmt, 0);
            weapon.name = column_text(stmt, 1);
            weapon.type = sqlite3_column_int(stmt, 2);
            weapon.max_range_air = sqlite3_column_double(stmt, 3);
            weapon.max_range_surface = sqlite3_column_double(stmt, 4);
            weapon.max_range_subsurface = sqlite3_column_double(stmt, 5);
            weapon.max_speed = sqlite3_column_double(stmt, 6);
            weapon.guidance = column_text(stmt, 7);
            weapon.warhead_damage_dp = sqlite3_column_double(stmt, 8);
            source_weapons.emplace(weapon.source_id, std::move(weapon));
        }
        sqlite3_finalize(stmt);

        if (sqlite3_prepare_v2(db, "SELECT sensor_id, name, role FROM sensors ORDER BY sensor_id;",
                               -1, &stmt, nullptr) != SQLITE_OK) { sqlite3_close(db); return false; }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            harpoon::data::SensorDefinition sensor;
            sensor.source_id = sqlite3_column_int(stmt, 0);
            sensor.name = column_text(stmt, 1);
            sensor.role = column_text(stmt, 2);
            source_sensors.emplace(sensor.source_id, std::move(sensor));
        }
        sqlite3_finalize(stmt);

        if (sqlite3_prepare_v2(db,
            "SELECT ship_id, component_id, sensor_id, fit_name, fit_role, supplied_max_range, arc "
            "FROM ship_sensors ORDER BY ship_id, component_id;", -1, &stmt, nullptr) != SQLITE_OK) {
            sqlite3_close(db); return false;
        }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const auto platform = platform_index.find(sqlite3_column_int(stmt, 0));
            if (platform == platform_index.end()) continue;
            harpoon::data::SensorFit fit;
            fit.component_id = sqlite3_column_int(stmt, 1);
            fit.sensor_source_id = sqlite3_column_int(stmt, 2);
            fit.name = column_text(stmt, 3);
            fit.role = column_text(stmt, 4);
            fit.supplied_max_range = sqlite3_column_double(stmt, 5);
            fit.arc = column_text(stmt, 6);
            source_platforms[platform->second].sensors.push_back(std::move(fit));
        }
        sqlite3_finalize(stmt);

        if (sqlite3_prepare_v2(db,
            "SELECT ship_id, component_id, mount_id, name, arc FROM ship_mounts ORDER BY ship_id, component_id;",
            -1, &stmt, nullptr) != SQLITE_OK) { sqlite3_close(db); return false; }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const auto platform = platform_index.find(sqlite3_column_int(stmt, 0));
            if (platform == platform_index.end()) continue;
            harpoon::data::MountFit fit;
            fit.component_id = sqlite3_column_int(stmt, 1);
            fit.mount_source_id = sqlite3_column_int(stmt, 2);
            fit.name = column_text(stmt, 3);
            fit.arc = column_text(stmt, 4);
            source_platforms[platform->second].mounts.push_back(std::move(fit));
        }
        sqlite3_finalize(stmt);

        if (sqlite3_prepare_v2(db,
            "SELECT load.ship_id, load.component_id, load.weapon_id, weapon.name, load.quantity "
            "FROM mount_weapon_loads AS load JOIN weapons AS weapon ON weapon.weapon_id=load.weapon_id "
            "ORDER BY load.ship_id, load.component_id, load.weapon_id;", -1, &stmt, nullptr) != SQLITE_OK) {
            sqlite3_close(db); return false;
        }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const auto platform = platform_index.find(sqlite3_column_int(stmt, 0));
            if (platform == platform_index.end()) continue;
            auto& mounts = source_platforms[platform->second].mounts;
            const int component_id = sqlite3_column_int(stmt, 1);
            const auto mount = std::find_if(mounts.begin(), mounts.end(),
                [&](const auto& item) { return item.component_id == component_id; });
            if (mount == mounts.end()) continue;
            harpoon::data::WeaponLoad load;
            load.weapon_source_id = sqlite3_column_int(stmt, 2);
            load.name = column_text(stmt, 3);
            load.quantity = sqlite3_column_int(stmt, 4);
            mount->weapons.push_back(std::move(load));
        }
        sqlite3_finalize(stmt);

        if (sqlite3_prepare_v2(db,
            "SELECT ship_id, magazine_id, name FROM ship_magazines ORDER BY ship_id, magazine_id;",
            -1, &stmt, nullptr) != SQLITE_OK) { sqlite3_close(db); return false; }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const auto platform = platform_index.find(sqlite3_column_int(stmt, 0));
            if (platform == platform_index.end()) continue;
            harpoon::data::MagazineFit magazine;
            magazine.magazine_source_id = sqlite3_column_int(stmt, 1);
            magazine.name = column_text(stmt, 2);
            source_platforms[platform->second].magazines.push_back(std::move(magazine));
        }
        sqlite3_finalize(stmt);

        if (sqlite3_prepare_v2(db,
            "SELECT stock.ship_id, stock.magazine_id, stock.weapon_id, weapon.name, stock.quantity "
            "FROM magazine_weapon_stock AS stock JOIN weapons AS weapon ON weapon.weapon_id=stock.weapon_id "
            "ORDER BY stock.ship_id, stock.magazine_id, stock.weapon_id;", -1, &stmt, nullptr) != SQLITE_OK) {
            sqlite3_close(db); return false;
        }
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const auto platform = platform_index.find(sqlite3_column_int(stmt, 0));
            if (platform == platform_index.end()) continue;
            auto& magazines = source_platforms[platform->second].magazines;
            const int magazine_id = sqlite3_column_int(stmt, 1);
            const auto magazine = std::find_if(magazines.begin(), magazines.end(),
                [&](const auto& item) { return item.magazine_source_id == magazine_id; });
            if (magazine == magazines.end()) continue;
            harpoon::data::WeaponLoad load;
            load.weapon_source_id = sqlite3_column_int(stmt, 2);
            load.name = column_text(stmt, 3);
            load.quantity = sqlite3_column_int(stmt, 4);
            magazine->weapons.push_back(std::move(load));
        }
        sqlite3_finalize(stmt);
        if (source_platforms.size() < 2 || source_weapons.empty() || source_sensors.empty()) {
            sqlite3_close(db); return false;
        }

        const char* sql =
            "SELECT id, ship_id, name, max_speed_kts, radar_range_nm, esm_range_nm, "
            "weapon_name, weapon_range_nm, weapon_speed_kts, max_dp, weapon_damage_dp, ammo, "
            "alt_weapon_name, alt_weapon_range_nm, alt_weapon_speed_kts, alt_weapon_damage_dp, alt_ammo, "
            "gun_name, gun_range_nm, gun_damage_dp, gun_reload_sec, gun_ammo, chaff_count "
            "FROM scenario_runtime ORDER BY id;";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            sqlite3_close(db);
            return false;
        }

        std::mt19937 rng{std::random_device{}()};
        std::uniform_real_distribution<double> hdg_dist(0.0, 359.0);
        std::uniform_real_distribution<double> bearing_dist(0.0, 2.0 * 3.14159265358979323846);

        int step_rc;
        while ((step_rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            int db_id = sqlite3_column_int(stmt, 0);
            Entity e{};
            e.id = next_id++;
            e.platform_source_id = sqlite3_column_int(stmt, 1);
            const auto* platform_name = sqlite3_column_text(stmt, 2);
            std::snprintf(e.name, sizeof(e.name), "%s",
                          platform_name ? reinterpret_cast<const char*>(platform_name) : "Unknown ship");
            e.max_speed_kts = sqlite3_column_double(stmt, 3);
            e.base_max_speed_kts = e.max_speed_kts;
            e.radar_range_nm = sqlite3_column_double(stmt, 4);
            e.esm_range_nm = sqlite3_column_double(stmt, 5);
            const auto copy_column_text = [&](char* destination, size_t capacity, int column) {
                const auto* value = sqlite3_column_text(stmt, column);
                std::snprintf(destination, capacity, "%s",
                              value ? reinterpret_cast<const char*>(value) : "");
            };
            copy_column_text(e.weapon_name, sizeof(e.weapon_name), 6);
            e.weapon_range_nm = sqlite3_column_double(stmt, 7);
            e.weapon_speed_kts = sqlite3_column_double(stmt, 8);
            e.dp = e.max_dp = sqlite3_column_int(stmt, 9);
            e.weapon_damage_dp = sqlite3_column_int(stmt, 10);
            e.ammo = sqlite3_column_int(stmt, 11);
            copy_column_text(e.alt_weapon_name, sizeof(e.alt_weapon_name), 12);
            e.alt_weapon_range_nm = sqlite3_column_double(stmt, 13);
            e.alt_weapon_speed_kts = sqlite3_column_double(stmt, 14);
            e.alt_weapon_damage_dp = sqlite3_column_int(stmt, 15);
            e.alt_ammo = sqlite3_column_int(stmt, 16);
            copy_column_text(e.gun_name, sizeof(e.gun_name), 17);
            e.gun_range_nm = sqlite3_column_double(stmt, 18);
            e.gun_damage_dp = sqlite3_column_int(stmt, 19);
            e.gun_reload_sec = sqlite3_column_double(stmt, 20);
            e.gun_ammo = sqlite3_column_int(stmt, 21);
            e.chaff_count = sqlite3_column_int(stmt, 22);

            std::uniform_real_distribution<double> spd_dist(5.0, e.max_speed_kts);

            if (db_id == 1) {
                e.side = Side::Blue;
                e.x_nm = 0.0; e.y_nm = 0.0;
                e.heading_deg = std::round(hdg_dist(rng));
                e.speed_kts = std::round(spd_dist(rng));
                e.radar_active = true;
                // All current scenario weapon/gun values came from scenario_runtime in SQLite.
            } else if (db_id == 2) {
                e.side = Side::Red;
                const double bearing = bearing_dist(rng);
                e.x_nm = 30.0 * std::sin(bearing);
                e.y_nm = 30.0 * std::cos(bearing);
                e.heading_deg = std::round(hdg_dist(rng));
                e.speed_kts = std::round(spd_dist(rng));
                e.radar_active = true;
                // All current scenario weapon/gun values came from scenario_runtime in SQLite.
            }

            // This deliberately generous passive detection envelope is for the
            // repeatable weapons-range test scenario, not a claim about the
            // historical sensor fit of either class.
            e.esm_range_nm = std::max(e.esm_range_nm, 75.0);
            e.offense.wcs = WeaponControlStatus::Free;
            e.offense.max_range_pct = 100;
            e.offense.missile_salvo_size = 2;

            entities.push_back(e);
            log_event("SPAWN: [%s] %s at (%.1f, %.1f) HDG %03.0f SPD %.0fkts DP %d/%d Gun: %s (%.1f nm)",
                      side_str(e.side), e.name, e.x_nm, e.y_nm, e.heading_deg, e.speed_kts,
                      e.dp, e.max_dp, e.gun_name, e.gun_range_nm);
        }
        sqlite3_finalize(stmt);

        // Add a second Krivak at a randomized bearing, exactly 60 nm from
        // the Perry. It inherits the same test-fit weapons and Weapons Free ROE.
        Entity* blue = find_ship(Side::Blue);
        Entity* red = find_ship(Side::Red);
        if (step_rc == SQLITE_DONE && blue && red) {
            Entity second = *red;
            second.id = next_id++;
            std::snprintf(second.name, sizeof(second.name), "FFG Krivak-I (2)");
            const double bearing = bearing_dist(rng);
            second.x_nm = blue->x_nm + 60.0 * std::sin(bearing);
            second.y_nm = blue->y_nm + 60.0 * std::cos(bearing);
            second.heading_deg = std::round(hdg_dist(rng));
            // Long-range Krivak starts silent, then emits briefly every 120s.
            second.emcon_mode = EmconMode::Intermittent;
            second.emcon_period_sec = 120.0;
            second.emcon_duration_sec = 8.0;
            second.emcon_elapsed_sec = 0.0;
            second.radar_active = false;
            second.was_detected_by_blue = false;
            second.was_detected_by_red = false;
            entities.push_back(second);
            log_event("SPAWN: [RED] %s at (%.1f, %.1f), 60.0 nm from %s",
                      second.name, second.x_nm, second.y_nm, blue->name);
        }

        sqlite3_close(db);
        log_event("DATABASE: loaded %zu ships, %zu weapons, %zu sensors",
                  source_platforms.size(), source_weapons.size(), source_sensors.size());
        return step_rc == SQLITE_DONE && !entities.empty();
    }


    bool try_deploy_chaff(Entity& ship, bool respect_reserve, bool auto_triggered) {
        if (respect_reserve && ship.chaff_count <= static_cast<int>(ship.defense.chaff_reserve)) {
            return false;
        }
        if (ship.chaff_count > 0 && ship.chaff_timer_sec <= 0.0) {
            ship.chaff_count--;
            ship.chaff_timer_sec = 25.0;
            log_event("COUNTERMEASURES%s: [%s] %s deployed CHAFF SALVO (%d remaining)",
                      auto_triggered ? " [AUTO]" : "",
                      side_str(ship.side), ship.name, ship.chaff_count);
            return true;
        }
        return false;
    }

    void fire_gun_salvo(Entity& ship, Entity& enemy, double d, bool auto_triggered) {
        ship.gun_ammo = std::max(0, ship.gun_ammo - 10);
        ship.gun_cooldown_sec = ship.gun_reload_sec;

        double range_factor = 1.0 - (d / (ship.gun_range_nm * 1.25));
        double hit_prob = std::clamp(0.35 + range_factor * 0.50, 0.25, 0.85);
        static thread_local std::mt19937 gun_rng{std::random_device{}()};
        std::uniform_real_distribution<double> roll(0.0, 1.0);

        if (roll(gun_rng) <= hit_prob) {
            log_event("GUNFIRE HIT%s: [%s] %s scored direct hits on %s at %.1f nm (Ammo: %d)",
                      auto_triggered ? " [AUTO]" : "",
                      side_str(ship.side), ship.gun_name, enemy.name, d, ship.gun_ammo);
            apply_hull_damage(enemy, ship.gun_damage_dp, ship.gun_name);
        } else {
            log_event("GUNFIRE MISS%s: [%s] %s bracketed %s at %.1f nm (Ammo: %d)",
                      auto_triggered ? " [AUTO]" : "",
                      side_str(ship.side), ship.gun_name, enemy.name, d, ship.gun_ammo);
        }
    }

    bool launch_single_missile(Entity& ship, Entity& enemy, bool use_alt, bool auto_triggered) {
        int& ammo_ref = use_alt ? ship.alt_ammo : ship.ammo;
        const char* w_name = use_alt ? ship.alt_weapon_name : ship.weapon_name;
        double w_range = use_alt ? ship.alt_weapon_range_nm : ship.weapon_range_nm;
        double w_speed = use_alt ? ship.alt_weapon_speed_kts : ship.weapon_speed_kts;
        int w_dmg = use_alt ? ship.alt_weapon_damage_dp : ship.weapon_damage_dp;

        if (ammo_ref <= 0) return false;
        double d = distance(ship, enemy);
        // A radar track or an active-emitter ESM bearing can cue a launch.
        // Range remains an internal simulation check; the ESM operator does
        // not receive the target's range or exact position.
        const bool radar_solution = ship.radar_active && d <= ship.radar_range_nm;
        const bool esm_cue = enemy.radar_active && d <= ship.esm_range_nm;
        if ((!radar_solution && !esm_cue) || d > w_range + 0.01) return false;

        ammo_ref--;
        Entity m{};
        m.id = next_id++;
        m.side = ship.side;
        m.is_missile = true;
        m.radar_active = true;
        std::snprintf(m.name, sizeof(m.name), "%s", w_name);
        m.x_nm = ship.x_nm;
        m.y_nm = ship.y_nm;
        m.speed_kts = w_speed;
        m.missile_damage_dp = w_dmg;
        m.fuel_remaining_nm = w_range * 1.15;
        m.target_id = enemy.id;
        entities.push_back(m);
        log_event("LAUNCH%s: [%s] %s fired %s at %s (Range: %.1f nm, Ammo left: %d)",
                  auto_triggered ? " [AUTO]" : "",
                  side_str(ship.side), ship.name, m.name, enemy.name, d, ammo_ref);
        return true;
    }

    void evaluate_defense_doctrine(Entity& ship) {
        if (!ship.alive || ship.is_missile) return;
        if (ship.defense.posture == DoctrinePosture::Hold) return;

        if (ship.defense.auto_chaff && ship.chaff_timer_sec <= 0.0) {
            const double chaff_trigger_nm =
                (ship.defense.posture == DoctrinePosture::Free) ? 4.0 : 3.0;

            for (const auto& m : entities) {
                if (!m.alive || !m.is_missile || m.target_id != ship.id) continue;
                if (distance(ship, m) <= chaff_trigger_nm) {
                    if (try_deploy_chaff(ship, true, true)) {
                        break;
                    }
                }
            }
        }
    }

    void evaluate_offense_doctrine(Entity& ship) {
        if (!ship.alive || ship.is_missile ||
            ship.offense.wcs == WeaponControlStatus::Hold) return;

        struct Candidate {
            Entity* target;
            double range;
            bool under_attack;
        };
        std::vector<Candidate> candidates;

        for (auto& target : entities) {
            if (!target.alive || target.is_missile || target.side == ship.side ||
                target.side == Side::Neutral) continue;

            const double d = distance(ship, target);
            const bool radar_track = ship.radar_active && d <= ship.radar_range_nm;
            const bool esm_track = target.radar_active && d <= ship.esm_range_nm;
            // TIGHT requires a radar-quality track. FREE may also engage an
            // active ESM emitter on a bearing-only cue.
            const bool track_valid = radar_track ||
                (ship.offense.wcs == WeaponControlStatus::Free && esm_track);
            if (!track_valid) continue;

            bool threatening = false;
            for (const auto& missile : entities) {
                if (missile.alive && missile.is_missile &&
                    missile.side == target.side && missile.target_id == ship.id) {
                    threatening = true;
                    break;
                }
            }
            candidates.push_back({&target, d, threatening});
        }

        // Harpoon-style automatic prioritization: deal with the platform
        // currently attacking us first, then the closest valid hostile.
        std::sort(candidates.begin(), candidates.end(),
            [](const Candidate& a, const Candidate& b) {
                if (a.under_attack != b.under_attack) return a.under_attack > b.under_attack;
                return a.range < b.range;
            });

        if (candidates.empty()) return;

        if (ship.offense.auto_guns && ship.gun_cooldown_sec <= 0.0 &&
            ship.gun_ammo > 0) {
            for (const auto& candidate : candidates) {
                if (candidate.range <= ship.gun_range_nm) {
                    fire_gun_salvo(ship, *candidate.target, candidate.range, true);
                    break;
                }
            }
        }

        if (ship.salvo_cooldown_sec > 0.0) return;
        const double range_pct =
            std::clamp(static_cast<int>(ship.offense.max_range_pct), 20, 100) / 100.0;
        const int reserve = static_cast<int>(ship.offense.missile_reserve);
        const int salvo_size =
            std::clamp(static_cast<int>(ship.offense.missile_salvo_size), 1, 4);

        // Each target is evaluated against every missile system on the ship.
        // This lets a Krivak use Silex inside its envelope and Bazalt at longer
        // range, without hard-wiring doctrine to a single "primary" weapon.
        for (const auto& candidate : candidates) {
            Entity& target = *candidate.target;
            int fired = 0;

            auto employ_missile = [&](bool alternate, double weapon_range) {
                int& ammunition = alternate ? ship.alt_ammo : ship.ammo;
                const double release_range = weapon_range * range_pct;
                const int available = std::max(0, ammunition - reserve);
                const int rounds = std::min(salvo_size, available);
                if (candidate.range > release_range + 0.01 || rounds <= 0) return;
                for (int n = 0; n < rounds; ++n) {
                    if (launch_single_missile(ship, target, alternate, true)) ++fired;
                }
            };

            if (ship.weapon_name[0] != '\0')
                employ_missile(false, ship.weapon_range_nm);
            if (ship.alt_weapon_name[0] != '\0')
                employ_missile(true, ship.alt_weapon_range_nm);

            if (fired > 0) {
                ship.salvo_cooldown_sec = 20.0;
                break; // Allocate this salvo to one target; reassess next cycle.
            }
        }
    }

    void apply_command(Side side, const CommandPacket& cmd) {
        if (side != Side::Blue && side != Side::Red) return;
        if (cmd.type != PacketType::CommandOrder || !std::isfinite(cmd.target_heading_deg) ||
            !std::isfinite(cmd.target_speed_kts) || cmd.target_heading_deg < 0 ||
            cmd.target_heading_deg >= 360 || cmd.target_speed_kts < 0 ||
            cmd.radar_active > 1 || cmd.fire_missile > 1 || cmd.weapon_slot >= MAX_TRACK_WEAPONS ||
            cmd.deploy_chaff > 1 || cmd.fire_gun > 1 ||
            static_cast<unsigned>(cmd.defense.posture) > 2 ||
            static_cast<unsigned>(cmd.offense.wcs) > 2 ||
            cmd.defense.auto_chaff > 1 || cmd.defense.auto_ciws > 1 || cmd.offense.auto_guns > 1 ||
            cmd.defense.chaff_reserve > 5 || cmd.offense.missile_reserve > 3 ||
            cmd.offense.missile_salvo_size < 1 || cmd.offense.missile_salvo_size > 4 ||
            cmd.offense.max_range_pct < 25 || cmd.offense.max_range_pct > 100) return;
        Entity* ship = find_ship(side);
        if (!ship || !ship->alive) return;

        if (ship->defense.posture != cmd.defense.posture ||
            ship->defense.auto_chaff != cmd.defense.auto_chaff ||
            ship->defense.auto_ciws != cmd.defense.auto_ciws ||
            ship->defense.chaff_reserve != cmd.defense.chaff_reserve) {
            ship->defense = cmd.defense;
            log_event("DEFENSE DOCTRINE: [%s] %s Posture=%s AutoChaff=%s AutoCIWS=%s Reserve=%u",
                      side_str(side), ship->name,
                      posture_str(ship->defense.posture),
                      ship->defense.auto_chaff ? "ON" : "OFF",
                      ship->defense.auto_ciws ? "ON" : "OFF",
                      ship->defense.chaff_reserve);
        }

        if (ship->offense.wcs != cmd.offense.wcs ||
            ship->offense.missile_salvo_size != cmd.offense.missile_salvo_size ||
            ship->offense.max_range_pct != cmd.offense.max_range_pct ||
            ship->offense.missile_reserve != cmd.offense.missile_reserve ||
            ship->offense.auto_guns != cmd.offense.auto_guns) {
            ship->offense = cmd.offense;
            log_event("OFFENSE WRA: [%s] %s WCS=%s Salvo=%u Range=%u%% Reserve=%u AutoGuns=%s",
                      side_str(side), ship->name,
                      wcs_str(ship->offense.wcs),
                      ship->offense.missile_salvo_size,
                      ship->offense.max_range_pct,
                      ship->offense.missile_reserve,
                      ship->offense.auto_guns ? "ON" : "OFF");
        }

        bool req_radar = (cmd.radar_active != 0) && !ship->radar_damaged;
        if (ship->radar_active != req_radar) {
            log_event("EMCON: [%s] %s turned radar %s",
                      side_str(side), ship->name, req_radar ? "ON" : "OFF");
        } else if (cmd.radar_active != 0 && ship->radar_damaged) {
            log_event("SYSTEMS: [%s] %s search radar inoperable due to battle damage!",
                      side_str(side), ship->name);
        }

        ship->heading_deg = cmd.target_heading_deg;
        ship->speed_kts = std::fmin(std::fmax(0.0, cmd.target_speed_kts), ship->max_speed_kts);
        ship->radar_active = req_radar;

        if (cmd.deploy_chaff) {
            if (!try_deploy_chaff(*ship, false, false) && ship->chaff_count <= 0) {
                log_event("COUNTERMEASURES: [%s] %s out of chaff!",
                          side_str(side), ship->name);
            }
        }

        if (cmd.fire_gun) {
            if (ship->gun_cooldown_sec > 0.0) {
                log_event("GUNFIRE REJECTED: [%s] %s reloading (%.0fs left)",
                          side_str(side), ship->gun_name, std::ceil(ship->gun_cooldown_sec));
            } else if (ship->gun_ammo <= 0) {
                log_event("GUNFIRE REJECTED: [%s] %s out of shells!",
                          side_str(side), ship->gun_name);
            } else {
                Entity* enemy = find_enemy_ship(side);
                if (!enemy) {
                    log_event("GUNFIRE REJECTED: [%s] No valid surface target", side_str(side));
                } else {
                    double d = distance(*ship, *enemy);
                    bool can_see = (ship->radar_active && d <= ship->radar_range_nm) ||
                                   (d <= 4.0);
                    if (!can_see) {
                        log_event("GUNFIRE REJECTED: [%s] Target not acquired at %.1f nm",
                                  side_str(side), d);
                    } else if (d > ship->gun_range_nm) {
                        log_event("GUNFIRE REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                                  side_str(side), ship->gun_name, d, ship->gun_range_nm);
                    } else {
                        fire_gun_salvo(*ship, *enemy, d, false);
                    }
                }
            }
        }

        if (cmd.fire_missile) {
            Entity* target = find_by_id(cmd.target_id);
            if (!target || !target->alive || target->is_missile || target->side == side) {
                log_event("WEAPON RELEASE REJECTED: [%s] Invalid or unavailable assigned target #%u",
                          side_str(side), cmd.target_id);
            } else {
                const double d = distance(*ship, *target);
                const bool radar_solution = ship->radar_active && d <= ship->radar_range_nm;
                const bool esm_cue = target->radar_active && d <= ship->esm_range_nm;
                if (!radar_solution && !esm_cue) {
                    log_event("WEAPON RELEASE REJECTED: [%s] No radar track or active ESM cue on target #%u",
                              side_str(side), cmd.target_id);
                } else if (cmd.weapon_slot == 0) {
                    if (ship->ammo <= 0)
                        log_event("LAUNCH REJECTED: [%s] %s out of ammunition", side_str(side), ship->weapon_name);
                    else if (d > ship->weapon_range_nm)
                        log_event("LAUNCH REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                                  side_str(side), ship->weapon_name, d, ship->weapon_range_nm);
                    else
                        launch_single_missile(*ship, *target, false, false);
                } else if (cmd.weapon_slot == 1) {
                    if (ship->alt_weapon_name[0] == '\0' || ship->alt_ammo <= 0)
                        log_event("LAUNCH REJECTED: [%s] Secondary weapon unavailable or out of ammunition", side_str(side));
                    else if (d > ship->alt_weapon_range_nm)
                        log_event("LAUNCH REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                                  side_str(side), ship->alt_weapon_name, d, ship->alt_weapon_range_nm);
                    else
                        launch_single_missile(*ship, *target, true, false);
                } else if (cmd.weapon_slot == 2) {
                    if (ship->gun_ammo <= 0 || ship->gun_cooldown_sec > 0.0)
                        log_event("GUNFIRE REJECTED: [%s] %s unavailable or reloading", side_str(side), ship->gun_name);
                    else if (d > ship->gun_range_nm)
                        log_event("GUNFIRE REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                                  side_str(side), ship->gun_name, d, ship->gun_range_nm);
                    else
                        fire_gun_salvo(*ship, *target, d, false);
                } else {
                    log_event("WEAPON RELEASE REJECTED: [%s] Unsupported platform weapon index %u",
                              side_str(side), cmd.weapon_slot);
                }
            }
        }
    }

    void tick(double dt_sec) {
        if (!std::isfinite(dt_sec) || dt_sec <= 0.0) return;
        sim_time += dt_sec;

        // Intermittent EMCON transmissions occur during the final seconds
        // of each cycle. This scheduler is independent of player radar orders.
        for (auto& ship : entities) {
            if (!ship.alive || ship.is_missile ||
                ship.emcon_mode != EmconMode::Intermittent ||
                ship.emcon_period_sec <= 0.0 || ship.emcon_duration_sec <= 0.0) continue;
            ship.emcon_elapsed_sec += dt_sec;
            const double phase = std::fmod(ship.emcon_elapsed_sec, ship.emcon_period_sec);
            const bool emitting = phase >=
                std::max(0.0, ship.emcon_period_sec - ship.emcon_duration_sec);
            if (ship.radar_active != emitting) {
                ship.radar_active = emitting;
                log_event("EMCON: [%s] %s %s radar emission window",
                          side_str(ship.side), ship.name, emitting ? "BEGINS" : "ENDS");
            }
        }

        constexpr double DEG2RAD = 3.14159265358979323846 / 180.0;
        constexpr double RAD2DEG = 180.0 / 3.14159265358979323846;
        static thread_local std::mt19937 rng{std::random_device{}()};
        std::uniform_real_distribution<double> roll(0.0, 1.0);

        for (auto& e : entities) {
            if (!e.alive || e.is_missile) continue;
            if (e.chaff_timer_sec > 0.0) {
                e.chaff_timer_sec = std::max(0.0, e.chaff_timer_sec - dt_sec);
                if (e.chaff_timer_sec == 0.0) {
                    log_event("COUNTERMEASURES: [%s] %s chaff bloom dissipated",
                              side_str(e.side), e.name);
                }
            }
            if (e.gun_cooldown_sec > 0.0) {
                e.gun_cooldown_sec = std::max(0.0, e.gun_cooldown_sec - dt_sec);
            }
            if (e.salvo_cooldown_sec > 0.0) {
                e.salvo_cooldown_sec = std::max(0.0, e.salvo_cooldown_sec - dt_sec);
            }
        }

        const auto initial_count = entities.size();
        for (size_t i = 0; i < initial_count; ++i) {
            auto& e = entities[i];
            if (e.alive && !e.is_missile) {
                evaluate_defense_doctrine(e);
                evaluate_offense_doctrine(e);
            }
        }

        for (auto& e : entities) {
            if (!e.alive) continue;

            if (e.is_missile) {
                Entity* tgt = find_by_id(e.target_id);
                if (!tgt || !tgt->alive) {
                    log_event("MISSILE SELF-DESTRUCT: %s lost target", e.name);
                    e.alive = false;
                    continue;
                }

                double dx = tgt->x_nm - e.x_nm;
                double dy = tgt->y_nm - e.y_nm;
                double dist = std::hypot(dx, dy);

                if (dist <= 2.5 && tgt->chaff_timer_sec > 0.0) {
                    if (roll(rng) < 0.25) {
                        log_event("SOFT-KILL: [%s] %s chaff seduced %s at %.2f nm!",
                                  side_str(tgt->side), tgt->name, e.name, dist);
                        e.alive = false;
                        continue;
                    }
                }

                if (dist <= 1.5 &&
                    tgt->defense.auto_ciws &&
                    tgt->defense.posture != DoctrinePosture::Hold) {
                    double ciws_ph = tgt->radar_active ? 0.28 : 0.14;
                    if (tgt->defense.posture == DoctrinePosture::Free) {
                        ciws_ph += 0.05;
                    }
                    if (roll(rng) < ciws_ph) {
                        log_event("POINT DEFENSE [AUTO]: [%s] %s CIWS destroyed %s at %.2f nm!",
                                  side_str(tgt->side), tgt->name, e.name, dist);
                        e.alive = false;
                        continue;
                    }
                }

                if (dist < 0.25) {
                    e.alive = false;
                    apply_hull_damage(*tgt, e.missile_damage_dp, e.name);
                    continue;
                }

                e.heading_deg = std::fmod(std::atan2(dx, dy) * RAD2DEG + 360.0, 360.0);
            }

            double dist_nm = e.speed_kts * (dt_sec / 3600.0);
            e.x_nm += std::sin(e.heading_deg * DEG2RAD) * dist_nm;
            e.y_nm += std::cos(e.heading_deg * DEG2RAD) * dist_nm;

            if (e.is_missile) {
                e.fuel_remaining_nm -= dist_nm;
                if (e.fuel_remaining_nm <= 0.0) {
                    log_event("MISSILE SPLASH: %s ran out of fuel", e.name);
                    e.alive = false;
                }
            }
        }

        evaluate_sensors();
    }

    void print_debug_telemetry() const {
        std::printf("\n--- ENGINE TELEMETRY [T+%.1fs] ---\n", sim_time);
        const Entity* blue = find_ship(Side::Blue);
        const Entity* red  = find_ship(Side::Red);
        if (blue && red && blue->alive && red->alive) {
            std::printf("  Separation: %.2f nm\n", distance(*blue, *red));
        }
        for (const auto& e : entities) {
            if (!e.alive) continue;
            std::printf("  #%u [%-4s] %-26s Pos:(%6.2f,%6.2f) HDG:%03.0f SPD:%5.1f DP:%d/%d Radar:%s Def:%s WRA:%s\n",
                        e.id, side_str(e.side), e.name, e.x_nm, e.y_nm,
                        e.heading_deg, e.speed_kts, e.dp, e.max_dp,
                        e.radar_active ? "ON " : "OFF",
                        posture_str(e.defense.posture),
                        wcs_str(e.offense.wcs));
        }
        std::fflush(stdout);
    }

    SnapshotPacket build_snapshot(Side viewer_side) const {
        SnapshotPacket snap{};
        snap.sim_time_sec = sim_time;

        if (!last_event_line.empty()) {
            std::snprintf(snap.recent_event, sizeof(snap.recent_event), "%s", last_event_line.c_str());
        }

        for (const auto& e : entities) {
            if (!e.alive || snap.track_count >= 16) continue;

            bool friendly = (e.side == viewer_side);
            bool detected = friendly;
            bool classified = friendly;
            bool bearing_only = false;
            double bearing_deg = 0.0;
            double bearing_origin_x = 0.0;
            double bearing_origin_y = 0.0;

            if (!friendly) {
                for (const auto& sensor : entities) {
                    if (!sensor.alive || sensor.is_missile || sensor.side != viewer_side) continue;
                    const double d = distance(sensor, e);
                    if (sensor.radar_active && d <= sensor.radar_range_nm) {
                        detected = true;
                        classified = true;
                        bearing_only = false;
                        break;
                    }
                    // ESM detects an active emitter and provides a line of
                    // bearing, not range. For this prototype, the simulated
                    // emitter ID is in our simple nationality library: its
                    // platform side can therefore be classified friendly or
                    // hostile even though its position remains bearing-only.
                    if (e.radar_active && d <= sensor.esm_range_nm) {
                        detected = true;
                        if (!bearing_only) {
                            bearing_only = true;
                            bearing_deg = std::fmod(
                                std::atan2(e.x_nm - sensor.x_nm, e.y_nm - sensor.y_nm) *
                                180.0 / 3.14159265358979323846 + 360.0, 360.0);
                            bearing_origin_x = sensor.x_nm;
                            bearing_origin_y = sensor.y_nm;
                        }
                        if (e.side != Side::Neutral) classified = true;
                    }
                }
            }

            if (detected) {
                TrackState& t = snap.tracks[snap.track_count++];
                t.id = e.id;
                t.side = classified ? e.side : Side::Neutral;
                t.is_missile = e.is_missile ? 1 : 0;
                t.radar_active = e.radar_active ? 1 : 0;
                t.classified = classified ? 1 : 0;
                t.solution = bearing_only ? ContactSolution::BearingOnly : ContactSolution::Exact;
                t.bearing_deg = static_cast<float>(bearing_deg);
                t.uncertainty_major_nm = bearing_only ? 35.0f : 0.0f;
                t.uncertainty_minor_nm = bearing_only ? 1.5f : 0.0f;
                t.bearing_origin_x_nm = static_cast<float>(bearing_origin_x);
                t.bearing_origin_y_nm = static_cast<float>(bearing_origin_y);
                if (bearing_only) {
                    // Draw an estimated point 30 nm down the bearing with a
                    // long uncertainty ellipse; this is not the true position.
                    const double br = bearing_deg * 3.14159265358979323846 / 180.0;
                    t.x_nm = static_cast<float>(bearing_origin_x + 30.0 * std::sin(br));
                    t.y_nm = static_cast<float>(bearing_origin_y + 30.0 * std::cos(br));
                } else {
                    t.x_nm = static_cast<float>(e.x_nm);
                    t.y_nm = static_cast<float>(e.y_nm);
                }
                t.heading_deg = static_cast<float>(friendly || !bearing_only ? e.heading_deg : 0.0);
                t.speed_kts = static_cast<float>(friendly || !bearing_only ? e.speed_kts : 0.0);
                t.dp = static_cast<int16_t>(friendly ? e.dp : 0);
                t.max_dp = static_cast<int16_t>(friendly ? e.max_dp : 0);
                t.chaff_count = static_cast<uint8_t>(friendly ? e.chaff_count : 0);
                t.chaff_active = (friendly && e.chaff_timer_sec > 0.0) ? 1 : 0;
                t.gun_cooldown_sec = static_cast<uint8_t>(friendly ? std::ceil(e.gun_cooldown_sec) : 0);
                t.gun_range_nm = static_cast<float>(friendly ? e.gun_range_nm : 0.0);
                t.missile_ammo = static_cast<uint8_t>(friendly ? e.ammo : 0);
                t.alt_missile_ammo = static_cast<uint8_t>(friendly ? e.alt_ammo : 0);
                t.gun_ammo = static_cast<uint16_t>(friendly ? e.gun_ammo : 0);
                t.salvo_cooldown_sec = static_cast<uint8_t>(friendly ? std::ceil(e.salvo_cooldown_sec) : 0);
                t.weapon_range_nm = static_cast<float>(friendly ? e.weapon_range_nm : 0.0);
                if (friendly) {
                    std::snprintf(t.weapon_name, sizeof(t.weapon_name), "%s", e.weapon_name);
                    std::snprintf(t.alt_weapon_name, sizeof(t.alt_weapon_name), "%s", e.alt_weapon_name);
                    auto add_weapon = [&](uint8_t id, uint8_t type, const char* name, int ammo,
                                          int max_ammo, double range, double speed, int damage,
                                          double cooldown) {
                        if (!name || name[0] == '\0' || t.weapon_count >= MAX_TRACK_WEAPONS) return;
                        WeaponState& w = t.weapons[t.weapon_count++];
                        w.weapon_id = id;
                        w.weapon_type = type;
                        w.ammo = static_cast<uint8_t>(std::clamp(ammo, 0, 255));
                        w.ready = (ammo > 0 && cooldown <= 0.0) ? 1 : 0;
                        w.max_ammo = static_cast<uint16_t>(std::clamp(max_ammo, 0, 65535));
                        w.cooldown_sec = static_cast<uint8_t>(std::clamp(static_cast<int>(std::ceil(cooldown)), 0, 255));
                        w.range_nm = static_cast<float>(range);
                        w.speed_kts = static_cast<float>(speed);
                        w.damage_dp = static_cast<int16_t>(damage);
                        std::snprintf(w.name, sizeof(w.name), "%s", name);
                    };
                    add_weapon(0, 1, e.weapon_name, e.ammo, 4, e.weapon_range_nm,
                               e.weapon_speed_kts, e.weapon_damage_dp, 0.0);
                    add_weapon(1, 1, e.alt_weapon_name, e.alt_ammo, 4, e.alt_weapon_range_nm,
                               e.alt_weapon_speed_kts, e.alt_weapon_damage_dp, 0.0);
                    add_weapon(2, 2, e.gun_name, e.gun_ammo, e.side == Side::Blue ? 120 : 140,
                               e.gun_range_nm, 0.0, e.gun_damage_dp, e.gun_cooldown_sec);
                }
                t.defense = friendly ? e.defense : DefenseDoctrine{};
                t.offense = friendly ? e.offense : OffenseDoctrine{};
                std::snprintf(t.label, sizeof(t.label), "%s", classified ? e.name : "UNKNOWN EMITTER");
            }
        }
        return snap;
    }

private:
    void evaluate_sensors() {
        for (auto& target : entities) {
            if (!target.alive) continue;
            for (Side viewer_side : {Side::Blue, Side::Red}) {
                if (target.side == viewer_side) continue;
                bool now_detected = false;
                bool radar_detected = false;
                double detected_range = 0.0;

                for (const auto& sensor : entities) {
                    if (!sensor.alive || sensor.is_missile || sensor.side != viewer_side) continue;
                    const double d = distance(sensor, target);
                    const bool radar = sensor.radar_active && d <= sensor.radar_range_nm;
                    const bool esm = target.radar_active && d <= sensor.esm_range_nm;
                    if (radar || esm) {
                        now_detected = true;
                        radar_detected = radar_detected || radar;
                        detected_range = d;
                    }
                }

                bool& previous = viewer_side == Side::Blue
                    ? target.was_detected_by_blue : target.was_detected_by_red;
                double& last_range = viewer_side == Side::Blue
                    ? target.last_detected_range_by_blue_nm
                    : target.last_detected_range_by_red_nm;
                if (now_detected) last_range = detected_range;
                if (now_detected != previous) {
                    previous = now_detected;
                    log_event("SENSOR [%s]: %s %s via %s (Dist: %.2f nm)",
                              side_str(viewer_side), now_detected ? "ACQUIRED" : "LOST",
                              target.name, radar_detected ? "ACTIVE RADAR" : "PASSIVE ESM",
                              now_detected ? detected_range : last_range);
                }
            }
        }
    }

    static const char* posture_str(DoctrinePosture p) {
        if (p == DoctrinePosture::Hold)      return "HOLD";
        if (p == DoctrinePosture::Defensive) return "DEFENSIVE";
        return "FREE";
    }
    static const char* wcs_str(WeaponControlStatus w) {
        if (w == WeaponControlStatus::Hold)  return "HOLD";
        if (w == WeaponControlStatus::Tight) return "TIGHT";
        return "FREE";
    }
    static const char* side_str(Side s) {
        if (s == Side::Blue) return "BLUE";
        if (s == Side::Red)  return "RED";
        return "NEUT";
    }
    static double distance(const Entity& a, const Entity& b) {
        return std::hypot(a.x_nm - b.x_nm, a.y_nm - b.y_nm);
    }
    Entity* find_by_id(uint32_t id) {
        for (auto& e : entities) if (e.id == id) return &e;
        return nullptr;
    }
    Entity* find_ship(Side s) {
        for (auto& e : entities) if (!e.is_missile && e.side == s) return &e;
        return nullptr;
    }
    const Entity* find_ship(Side s) const {
        for (const auto& e : entities) if (!e.is_missile && e.side == s) return &e;
        return nullptr;
    }
    Entity* find_enemy_ship(Side s) {
        for (auto& e : entities) if (!e.is_missile && e.side != s && e.alive) return &e;
        return nullptr;
    }
};
