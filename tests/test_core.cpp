#include "sim_core.hpp"
#include <limits>
#include <cstdlib>
static void check(bool ok) { if (!ok) std::abort(); }
int main() {
    Simulation s;
    Entity e{}; e.side = Side::Blue; e.id = 1;
    s.entities.push_back(e);
    auto* original = &s.entities.front();
    for (int i=0;i<10000;++i) s.entities.push_back(Entity{});
    check(original == &s.entities.front());
    check(original->id == 1);
    CommandPacket c{}; c.target_heading_deg = std::numeric_limits<float>::quiet_NaN();
    s.apply_command(Side::Blue,c);
    check(std::isfinite(original->heading_deg));
    s.tick(-1); s.tick(std::numeric_limits<double>::quiet_NaN());
    check(s.sim_time == 0);
    auto snap = s.build_snapshot(Side::Blue);
    check(snap.track_count <= 16);

    // The standard test scenario is a three-ship engagement: Perry and the
    // first Krivak start 30 nm apart; the second Krivak is 60 nm from Perry.
    Simulation scenario;
    check(scenario.load_scenario(":memory:"));
    Entity* perry = nullptr;
    std::vector<Entity*> krivaks;
    for (auto& ship : scenario.entities) {
        if (ship.is_missile) continue;
        if (ship.side == Side::Blue) perry = &ship;
        if (ship.side == Side::Red) krivaks.push_back(&ship);
    }
    check(perry != nullptr);
    check(krivaks.size() == 2);
    check(std::abs(std::hypot(perry->x_nm - krivaks[0]->x_nm,
                              perry->y_nm - krivaks[0]->y_nm) - 30.0) < 0.001);
    check(std::abs(std::hypot(perry->x_nm - krivaks[1]->x_nm,
                              perry->y_nm - krivaks[1]->y_nm) - 60.0) < 0.001);
    check(perry->offense.wcs == WeaponControlStatus::Free);
    check(krivaks[0]->offense.wcs == WeaponControlStatus::Free);
    check(krivaks[1]->offense.wcs == WeaponControlStatus::Free);

    scenario.tick(1.0);
    int launched_missiles = 0;
    int harpoons = 0;
    int silex = 0;
    int bazalt = 0;
    for (const auto& entity : scenario.entities) {
        if (!entity.is_missile || !entity.alive) continue;
        ++launched_missiles;
        const std::string weapon_name(entity.name);
        if (weapon_name == "RGM-84 Harpoon") ++harpoons;
        if (weapon_name == "SS-N-14 Silex") ++silex;
        if (weapon_name == "P-500 Bazalt") ++bazalt;
    }
    check(launched_missiles >= 1);
    check(harpoons >= 1);
    check(silex >= 1);
    check(bazalt >= 1);
}
