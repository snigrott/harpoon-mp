#include "sim_core.hpp"
#include <cstdlib>
#include <string>

static void check(bool ok) { if (!ok) std::abort(); }

int main() {
    Simulation sim;
    check(sim.load_scenario(HARPOON_TEST_DATABASE));
    check(sim.source_platforms.size() == 2);
    check(sim.source_weapons.size() == 14);
    check(sim.source_sensors.size() == 14);

    const harpoon::data::PlatformDefinition* perry = nullptr;
    const harpoon::data::PlatformDefinition* krivak = nullptr;
    for (const auto& platform : sim.source_platforms) {
        if (platform.source_id == 2104) perry = &platform;
        if (platform.source_id == 1842) krivak = &platform;
    }
    check(perry && krivak);
    check(perry->sensors.size() == 7);
    check(krivak->sensors.size() == 8);
    check(perry->mounts.size() == 6);
    check(krivak->mounts.size() == 10);
    check(perry->magazines.size() == 2);
    check(krivak->magazines.size() == 2);

    // Repeated definition IDs are distinct installed sensor/mount components.
    int krivak_pop_group_fits = 0;
    int krivak_osa_mounts = 0;
    for (const auto& sensor : krivak->sensors)
        if (sensor.sensor_source_id == 1240) ++krivak_pop_group_fits;
    for (const auto& mount : krivak->mounts)
        if (mount.mount_source_id == 1082) ++krivak_osa_mounts;
    check(krivak_pop_group_fits == 2);
    check(krivak_osa_mounts == 2);

    // Mount loads and magazine stock are retained independently.
    int perry_harpoon_mount_quantity = 0;
    for (const auto& mount : perry->mounts)
        for (const auto& load : mount.weapons)
            if (load.weapon_source_id == 1912) perry_harpoon_mount_quantity += load.quantity;
    check(perry_harpoon_mount_quantity == 8);

    int krivak_rbu_mount_quantity = 0;
    for (const auto& mount : krivak->mounts)
        for (const auto& load : mount.weapons)
            if (load.weapon_source_id == 2310) krivak_rbu_mount_quantity += load.quantity;
    check(krivak_rbu_mount_quantity == 2);
    int krivak_rbu_magazine_stock = 0;
    for (const auto& magazine : krivak->magazines)
        for (const auto& load : magazine.weapons)
            if (load.weapon_source_id == 2310) krivak_rbu_magazine_stock += load.quantity;
    check(krivak_rbu_magazine_stock == 6);

    const auto weapon = sim.source_weapons.find(1912);
    check(weapon != sim.source_weapons.end());
    check(weapon->second.name == "RGM-84D Harpoon IC");
    check(weapon->second.max_range_surface == 75.0);
    check(weapon->second.warhead_damage_dp == 185.0);

    const Entity* blue = nullptr;
    const Entity* red = nullptr;
    int red_count = 0;
    for (const auto& entity : sim.entities) {
        if (entity.is_missile) continue;
        if (entity.side == Side::Blue) blue = &entity;
        if (entity.side == Side::Red) { ++red_count; if (!red) red = &entity; }
    }
    check(blue && red && red_count == 2);
    check(blue->platform_source_id == 2104);
    check(red->platform_source_id == 1842);
    check(blue->max_dp == 345);
    check(red->max_dp == 295);
}
