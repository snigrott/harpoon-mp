#include "sim_core.hpp"
#include <limits>
#include <cstdlib>
#include <cstdio>
static void check_impl(bool ok, const char* expr, int line) {
    if (!ok) {
        std::fprintf(stderr, "CHECK FAILED at test_core.cpp:%d: %s\n", line, expr);
        std::abort();
    }
}
#define check(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)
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
    check(scenario.load_scenario(HARPOON_TEST_DATABASE));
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

    // FREE doctrine may launch on an ESM-only bearing cue when the emitter
    // is active and within the weapon envelope, even beyond search-radar range.
    Simulation esmFireScenario;
    check(esmFireScenario.load_scenario(HARPOON_TEST_DATABASE));
    Entity esmReceiver{};
    esmReceiver.id = 9001;
    esmReceiver.side = Side::Blue;
    esmReceiver.alive = true;
    esmReceiver.x_nm = 1.0;
    esmReceiver.y_nm = 0.0;
    esmReceiver.esm_range_nm = 500.0;
    std::snprintf(esmReceiver.name, sizeof(esmReceiver.name), "Blue ESM Receiver");
    esmFireScenario.entities.push_back(esmReceiver);

    Entity* esmPerry = nullptr;
    Entity* esmLongKrivak = nullptr;
    for (auto& ship : esmFireScenario.entities) {
        if (ship.side == Side::Blue) {
            esmPerry = &ship;
            ship.radar_range_nm = 22.0;
            ship.offense.wcs = WeaponControlStatus::Free;
            ship.offense.missile_salvo_size = 1;
        } else {
            ship.offense.wcs = WeaponControlStatus::Hold;
            if (std::string(ship.name).find("(2)") == std::string::npos)
                ship.radar_active = false; // Isolate the intermittent ESM emitter.
        }
        if (std::string(ship.name).find("(2)") != std::string::npos)
            esmLongKrivak = &ship;
    }
    check(esmPerry != nullptr && esmLongKrivak != nullptr);
    check(std::hypot(esmPerry->x_nm - esmLongKrivak->x_nm,
                     esmPerry->y_nm - esmLongKrivak->y_nm) > esmPerry->radar_range_nm);
    esmFireScenario.tick(112.0);
    esmFireScenario.tick(0.1); // persisted passive fix is available to FCS on the next decision cycle
    int esmCueLaunches = 0;
    for (const auto& entity : esmFireScenario.entities) {
        if (entity.is_missile && std::string(entity.name) == "RGM-84 Harpoon" &&
            entity.target_id == esmLongKrivak->id)
            ++esmCueLaunches;
    }
    check(esmCueLaunches >= 1);

    // Manual release also accepts the currently emitting ESM-only contact.
    Simulation manualEsmFireScenario;
    check(manualEsmFireScenario.load_scenario(HARPOON_TEST_DATABASE));
    Entity manualReceiver{};
    manualReceiver.id = 9002;
    manualReceiver.side = Side::Blue;
    manualReceiver.alive = true;
    manualReceiver.x_nm = 1.0;
    manualReceiver.y_nm = 0.0;
    manualReceiver.esm_range_nm = 500.0;
    std::snprintf(manualReceiver.name, sizeof(manualReceiver.name), "Blue ESM Receiver");
    manualEsmFireScenario.entities.push_back(manualReceiver);

    Entity* manualPerry = nullptr;
    Entity* manualLongKrivak = nullptr;
    for (auto& ship : manualEsmFireScenario.entities) {
        if (ship.side == Side::Blue) {
            manualPerry = &ship;
            ship.offense.wcs = WeaponControlStatus::Hold;
        } else {
            ship.offense.wcs = WeaponControlStatus::Hold;
        }
        if (std::string(ship.name).find("(2)") != std::string::npos)
            manualLongKrivak = &ship;
    }
    check(manualPerry != nullptr && manualLongKrivak != nullptr);
    const int ammoBeforeEsmShot = manualPerry->ammo;
    manualEsmFireScenario.tick(112.0);
    CommandPacket esmFire{};
    esmFire.target_heading_deg = static_cast<float>(manualPerry->heading_deg);
    esmFire.target_speed_kts = static_cast<float>(manualPerry->speed_kts);
    esmFire.radar_active = 1;
    esmFire.fire_missile = 1;
    esmFire.weapon_slot = 0;
    esmFire.target_id = manualLongKrivak->id;
    esmFire.defense = manualPerry->defense;
    esmFire.offense = manualPerry->offense;
    manualEsmFireScenario.apply_command(Side::Blue, esmFire);
    check(manualPerry->ammo == ammoBeforeEsmShot - 1);

    // EMCON/ESM regression: the long-range Krivak starts silent, briefly
    // emits at the end of its first 120-second cycle, then returns to silence.
    Simulation emconScenario;
    check(emconScenario.load_scenario(HARPOON_TEST_DATABASE));
    Entity persistReceiver{};
    persistReceiver.id = 9003;
    persistReceiver.side = Side::Blue;
    persistReceiver.alive = true;
    persistReceiver.x_nm = 1.0;
    persistReceiver.y_nm = 0.0;
    persistReceiver.esm_range_nm = 500.0;
    std::snprintf(persistReceiver.name, sizeof(persistReceiver.name), "Blue ESM Receiver");
    emconScenario.entities.push_back(persistReceiver);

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
    check(esmTrack->solution == ContactSolution::Exact);
    check(esmTrack->esm_bearing_count == 2);
    // Sensor detection and passive geolocation do not reveal authoritative
    // affiliation or platform type.
    check(!esmTrack->classified);
    check(esmTrack->affiliation == ContactAffiliation::Unknown);
    check(esmTrack->is_missile == 0);
    check(esmTrack->uncertainty_major_nm >= esmTrack->uncertainty_minor_nm);
    const float initialMajor = esmTrack->uncertainty_major_nm;

    // Once established, the passive fix persists after the emitter stops.
    emconScenario.tick(8.0);
    check(!longKrivak->radar_active);
    const TrackState* staleTrack = hasLongContact(emconScenario.build_snapshot(Side::Blue));
    check(staleTrack != nullptr);
    check(staleTrack->uncertainty_major_nm >= initialMajor);

    // Prevent another intermittent refresh and verify stale-track expiry.
    longKrivak->emcon_mode = EmconMode::Silent;
    longKrivak->radar_active = false;
    emconScenario.tick(181.0);
    check(hasLongContact(emconScenario.build_snapshot(Side::Blue)) == nullptr);

    // Radar contacts begin as uncertain detections. They must not disclose
    // authoritative coordinates, affiliation, platform type, or motion, and
    // must not become positional/FCS solutions until track-building time passes.
    Simulation radarTrackScenario;
    Entity radarObserver{};
    radarObserver.id = 1;
    radarObserver.side = Side::Blue;
    radarObserver.alive = true;
    radarObserver.radar_active = true;
    RadarSensorRuntime testRadar{};
    testRadar.sensor_id = 17;
    std::snprintf(testRadar.name, sizeof(testRadar.name), "Test Surface Radar");
    for (double& range : testRadar.surface_detection_nm) range = 100.0;
    radarObserver.radars.push_back(testRadar);
    Entity radarTarget{};
    radarTarget.id = 2;
    radarTarget.side = Side::Red;
    radarTarget.alive = true;
    radarTarget.x_nm = 20.0;
    radarTarget.y_nm = 0.0;
    std::snprintf(radarTarget.name, sizeof(radarTarget.name), "Hidden Target Name");
    radarTrackScenario.entities.push_back(radarObserver);
    radarTrackScenario.entities.push_back(radarTarget);
    radarTrackScenario.tick(1.0);
    auto findRadarTrack = [&](const SnapshotPacket& packet) {
        for (uint8_t i = 0; i < packet.track_count; ++i)
            if (packet.tracks[i].id == radarTarget.id) return &packet.tracks[i];
        return static_cast<const TrackState*>(nullptr);
    };
    const auto initialRadarSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* initialRadarTrack = findRadarTrack(initialRadarSnapshot);
    check(initialRadarTrack != nullptr);
    check(initialRadarTrack->side == Side::Neutral); // wire-side carries no hostile truth
    check(initialRadarTrack->affiliation == ContactAffiliation::Unknown);
    check(initialRadarTrack->classified == 0);
    check(initialRadarTrack->platform_identified == 0);
    check(initialRadarTrack->is_missile == 0);
    check(initialRadarTrack->motion_known == 0);
    check(std::string(initialRadarTrack->label) == "CONTACT-001");
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).track_number == 1);
    // Operator affiliation overrides are side-owned assessments only.
    CommandPacket markHostile{};
    markHostile.controlled_id = radarObserver.id;
    markHostile.target_heading_deg = 0.0f;
    markHostile.target_speed_kts = 0.0f;
    markHostile.target_id = radarTarget.id;
    markHostile.set_contact_affiliation = 1;
    markHostile.contact_affiliation = ContactAffiliation::Hostile;
    markHostile.defense = DefenseDoctrine{};
    markHostile.offense = OffenseDoctrine{};
    radarTrackScenario.apply_command(Side::Blue, markHostile);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).affiliation == ContactAffiliation::Hostile);
    check(radarTrackScenario.entities[1].side == Side::Red);
    const auto manuallyHostileSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* manuallyHostileTrack = findRadarTrack(manuallyHostileSnapshot);
    check(manuallyHostileTrack != nullptr &&
          manuallyHostileTrack->affiliation == ContactAffiliation::Hostile);
    markHostile.contact_affiliation = ContactAffiliation::Unknown;
    radarTrackScenario.apply_command(Side::Blue, markHostile);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).affiliation == ContactAffiliation::Unknown);
    // Classification stages retain the current side-owned designator; no authoritative domain is inferred.
    radarTrackScenario.blue_contacts.at(radarTarget.id).classified = true;
    radarTrackScenario.tick(1.0); // A later sensor update must not erase classification.
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).classified);
    const auto classifiedSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* classifiedTrack = findRadarTrack(classifiedSnapshot);
    check(classifiedTrack != nullptr && std::string(classifiedTrack->label) == "CONTACT-001");
    // Only positive platform identification replaces the brevity designation.
    radarTrackScenario.blue_contacts.at(radarTarget.id).platform_identified = true;
    const auto identifiedSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* identifiedTrack = findRadarTrack(identifiedSnapshot);
    check(identifiedTrack != nullptr && std::string(identifiedTrack->label) == "Hidden Target Name");
    radarTrackScenario.blue_contacts.at(radarTarget.id).platform_identified = false;
    check(std::hypot(initialRadarTrack->x_nm - radarTarget.x_nm,
                     initialRadarTrack->y_nm - radarTarget.y_nm) > 0.01);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::BearingOnly);

    for (int turn_second = 0; turn_second < 180; ++turn_second)
        radarTrackScenario.tick(1.0);
    const auto positionalRadarSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* positionalRadarTrack = findRadarTrack(positionalRadarSnapshot);
    check(positionalRadarTrack != nullptr && positionalRadarTrack->motion_known == 1);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::Positional);
    for (int turn_second = 0; turn_second < 180; ++turn_second)
        radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::FireControl);
}
