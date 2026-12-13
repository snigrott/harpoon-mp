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

    const auto blueSnapshot = scenario.build_snapshot(Side::Blue);
    const auto redSnapshot = scenario.build_snapshot(Side::Red);
    bool sawPerryInventory = false;
    bool sawKrivakInventory = false;
    for (uint8_t i = 0; i < blueSnapshot.track_count; ++i) {
        const auto& track = blueSnapshot.tracks[i];
        if (track.side == Side::Blue && !track.is_missile) {
            check(track.weapon_count == 2);
            sawPerryInventory = true;
        }
    }
    for (uint8_t i = 0; i < redSnapshot.track_count; ++i) {
        const auto& track = redSnapshot.tracks[i];
        if (track.side == Side::Red && !track.is_missile) {
            check(track.weapon_count == 3);
            sawKrivakInventory = true;
        }
    }
    check(sawPerryInventory && sawKrivakInventory);

    // Weapon-release regression is separate from ESM: give each ship a
    // radar-quality solution so this test exercises the missile systems.
    for (auto& ship : scenario.entities) ship.radar_range_nm = 100.0;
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

    // EMCON/ESM regression: the long-range Krivak starts silent, briefly
    // emits at the end of its first 120-second cycle, then returns to silence.
    Simulation emconScenario;
    check(emconScenario.load_scenario(":memory:"));
    Entity* longKrivak = nullptr;
    for (auto& ship : emconScenario.entities) {
        if (std::string(ship.name).find("(2)") != std::string::npos)
            longKrivak = &ship;
        ship.offense.wcs = WeaponControlStatus::Hold;
    }
    check(longKrivak != nullptr);
    const uint32_t longKrivakId = longKrivak->id;
    check(!longKrivak->radar_active);
    auto hasLongContact = [&](const SnapshotPacket& packet) {
        for (uint8_t i = 0; i < packet.track_count; ++i)
            if (packet.tracks[i].id == longKrivakId) return &packet.tracks[i];
        return static_cast<const TrackState*>(nullptr);
    };
    check(hasLongContact(emconScenario.build_snapshot(Side::Blue)) == nullptr);
    emconScenario.tick(112.0);
    const auto esmSnapshot = emconScenario.build_snapshot(Side::Blue);
    const TrackState* esmTrack = hasLongContact(esmSnapshot);
    check(esmTrack != nullptr);
    check(esmTrack->solution == ContactSolution::BearingOnly);
    check(!esmTrack->classified && esmTrack->side == Side::Neutral);
    check(esmTrack->uncertainty_major_nm > esmTrack->uncertainty_minor_nm);
    check(std::abs(esmTrack->x_nm) < 40.0f && std::abs(esmTrack->y_nm) < 40.0f);
    emconScenario.tick(8.0);
    check(!longKrivak->radar_active);
    check(hasLongContact(emconScenario.build_snapshot(Side::Blue)) == nullptr);
    emconScenario.tick(112.0);
    check(longKrivak->radar_active);
    check(hasLongContact(emconScenario.build_snapshot(Side::Blue)) != nullptr);
}
