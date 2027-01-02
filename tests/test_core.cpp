#include "miles.hpp"
#include "sim_core.hpp"
#include "contact_presentation.hpp"
#include "range_presentation.hpp"
#include "database_maintenance.hpp"
#include "snapshot_diagnostics.hpp"
#include <limits>
#include <cstdlib>
#include <cstdio>
#include <functional>
static void check_impl(bool ok, const char* expr, int line) {
    if (!ok) {
        std::fprintf(stderr, "CHECK FAILED at test_core.cpp:%d: %s\n", line, expr);
        std::abort();
    }
}
#define check(expr) check_impl(static_cast<bool>(expr), #expr, __LINE__)
static double angular_error_deg(double a, double b) {
    return std::abs(std::remainder(a - b, 360.0));
}

int main() {
    {
        check(game_damage::grounded_damage(100.0, true) == 60.0);
        check(game_damage::grounded_damage(100.0, false) == 100.0);
        double credit = 0.0;
        check(game_damage::fragment_credit(credit, 0.5) == 0);
        check(game_damage::fragment_credit(credit, 0.5) == 1 && credit == 0.0);
        Simulation sim; Entity ship{};
        ship.dp = ship.max_dp = 100; ship.vertical.domain = OperatingDomain::Surface;
        sim.check_equipment_breakdown(ship); check(ship.damage.next_breakdown_sec == 0.0);
        sim.equipment_breakdowns = true; sim.check_equipment_breakdown(ship);
        check(ship.damage.next_breakdown_sec == 86400.0 && ship.dp == 100);
    }
    {
        Simulation sim;
        Entity a{}; a.id = 701; a.side = Side::Blue; a.dp = a.max_dp = 100;
        a.vertical.domain = OperatingDomain::Surface;
        check(sim.radio_works(a));
        double secondary = 0.0; std::vector<std::string> report;
        const int sensors = Simulation::sensor_count(a);
        sim.apply_critical_hit(a, game_critical_hits::Hit::Communications, 1.0, false, secondary, report);
        check(!sim.radio_works(a) && !sim.hears_broadcasts(a));
        check(Simulation::sensor_count(a) == sensors && report.size() == 1);
        a.damage.fire_pct = 5.0;
        Entity b{}; b.id = 702; b.side = Side::Blue; b.dp = b.max_dp = 100;
        b.vertical.domain = OperatingDomain::Surface;
        sim.entities.push_back(b);
        sim.update_damage_assistance(a);
        check(a.damage.damage_helper_id == 702 && a.damage.assistance_since_sec == 0.0);
        sim.entities.front().speed_kts = 10.0;
        sim.update_damage_assistance(a);
        check(a.damage.damage_helper_id == 0 && a.damage.assistance_since_sec < 0.0);
    }
    {
        Simulation sim;
        sim.search_and_rescue = true;
        Entity lost{}; lost.id = 801; lost.side = Side::Blue; lost.alive = false;
        lost.vertical.domain = OperatingDomain::Surface;
        sim.record_survivors(lost); sim.record_survivors(lost);
        check(sim.survivors.size() == 1);
        Entity helper{}; helper.id = 802; helper.side = Side::Blue;
        helper.vertical.domain = OperatingDomain::Surface;
        helper.dp = helper.max_dp = 100;
        sim.entities.push_back(helper);
        sim.recover_survivors(); check(!sim.survivors.front().recovered);
        sim.sim_time = 120.0; sim.recover_survivors(); check(sim.survivors.front().recovered);
        sim.scripted_special_damage.push_back({130.0, 802, 10.0});
        sim.run_scripted_damage(); check(sim.entities.front().dp == 100);
        sim.sim_time = 130.0; sim.run_scripted_damage(); sim.run_scripted_damage();
        check(sim.entities.front().dp == 90);
    }
    {
        Simulation sim; Entity ship{};
        ship.dp = ship.max_dp = 100;
        ship.vertical.domain = OperatingDomain::Surface;
        sim.apply_hull_damage(ship, 100, "test collision", {game_critical_hits::Cause::Collision});
        check(ship.alive && ship.dp == 0 && ship.damage.abandoned() && ship.weapons_out());
        const double until = ship.damage.sinking_at_sec;
        sim.sim_time = until - 1.0; sim.update_damage(ship, 1.0); check(ship.alive);
        sim.sim_time = until; sim.update_damage(ship, 1.0); check(!ship.alive);
        check(game_damage::small_craft(15.0, false) && !game_damage::small_craft(15.0, true));
        check(game_damage::small_craft_flood_limit(15.0) < game_damage::small_craft_flood_limit(80.0));
    }
    {
        double next = -1.0;
        check(!game_damage::repair_ready(0.0, next, true, true, 1.0));
        check(!game_damage::repair_ready(7199.0, next, true, true, 1.0));
        check(game_damage::repair_ready(7200.0, next, true, true, 1.0));
        check(!game_damage::repair_ready(7201.0, next, false, true, 1.0) && next < 0.0);
        Simulation sim;
        Entity ship{};
        ship.dp = ship.max_dp = 100;
        ship.damage.bridge_degraded = true;
        ship.damage.engineering = 1;
        sim.repair_equipment(ship);
        sim.sim_time = 7200.0;
        sim.repair_equipment(ship);
        check(ship.damage.engineering == 0 && ship.damage.bridge_degraded && ship.dp == 100);
        sim.sim_time = 14400.0;
        sim.repair_equipment(ship);
        check(!ship.damage.bridge_degraded && ship.dp == 100);
    }
    // Damage: real-time degraded helm, damaged low-observable hull and shared airburst protection.
    {
        game_damage::HelmDelay helm;
        check(helm.course(350.0, 30.0, 10.0) == 350.0);
        check(helm.course(350.0, 50.0, 129.0) == 350.0);
        check(helm.course(350.0, 50.0, 130.0) == 50.0);
        check(helm.course(20.0, 50.0, 131.0) == 50.0);
        check(game_damage::damaged_signature_step(true, 99, 100) == 1);
        check(game_damage::damaged_signature_step(true, 100, 100) == 0);
        check(game_damage::damaged_signature_step(false, 99, 100) == 0);

        Simulation sim;
        Entity ship{};
        ship.id = 901;
        ship.max_dp = ship.dp = 100;
        ship.armor.belt_cm = ship.armor.deck_cm = 5.0;
        WeaponInventoryItem weapon{};
        weapon.mounts = weapon.mounts_left = weapon.quantity = 1;
        ship.weapon_inventory.push_back(weapon);
        sim.fragments(ship, 200, {});
        check(ship.alive && ship.dp == 100);
        check(ship.weapon_inventory.front().mounts_left == 1);
        check(ship.damage.engineering == 0);
        check(ship.damage.fire_pct == 0.0 && ship.damage.flood_pct == 0.0);
    }
    {
        TrackState goblin{};
        std::snprintf(goblin.label, sizeof(goblin.label), "GOBLIN-001");
        goblin.platform_domain = PlatformDomain::Air; // stale/incorrect domain must not override the designator
        check(map_contact_domain(goblin) == PlatformDomain::Subsurface);

        TrackState aircraft{};
        aircraft.platform_domain = PlatformDomain::Air;
        check(map_contact_domain(aircraft) == PlatformDomain::Air);

        TrackState submarine{};
        submarine.is_submarine = 1;
        check(map_contact_domain(submarine) == PlatformDomain::Subsurface);
    }
    // Server lineage diagnostics are read-only and side-scoped. They show
    // only a platform name after the side's PID flag is already established.
    {
        Simulation lineage; miles::map = {};
        Entity target{};
        target.id = 42;
        std::snprintf(target.name, sizeof(target.name), "Sink Me");
        lineage.entities.push_back(target);
        SideContact contact{};
        contact.target_id = 42;
        contact.track_number = 81;
        lineage.blue_contacts.emplace(42, contact);
        auto lines = lineage.contact_lineage_diagnostics();
        check(lines.size() == 1);
        check(lines[0].find("CONTACT-081") != std::string::npos);
        check(lines[0].find("Sink Me") == std::string::npos);

        auto& assessed = lineage.blue_contacts.at(42);
        assessed.classified = true;
        assessed.contact_type = "surface";
        assessed.affiliation = ContactAffiliation::Hostile;
        assessed.affiliation_manually_assigned = true;
        assessed.platform_identified = true;
        RadarObservation observation{};
        observation.observer_id = 7;
        observation.sensor_id = 3;
        lineage.platform_contacts[Side::Blue][7][42].radar_observations.push_back(observation);
        lines = lineage.contact_lineage_diagnostics();
        check(lines[0].find("CONTACT-081 > SKUNK-081 > HOSTILE[operator] > Sink Me") != std::string::npos);
        check(lines[0].find("RADAR#3@7") != std::string::npos);
        const auto progress = lineage.contact_progress();
        check(progress.size() == 1 && progress[0].evidence == "radar");
        check(progress[0].text == "CONTACT 81 > SKUNK 81 > Sink Me (HOSTILE)");
        assessed.platform_identified = false;
        assessed.affiliation = ContactAffiliation::Unknown;
        check(lineage.contact_progress()[0].text ==
              "CONTACT 81 > SKUNK 81 > not identified (UNKNOWN)");
        assessed.classified = false;
        check(lineage.contact_progress()[0].text ==
              "CONTACT 81 > unclassified > not identified (UNKNOWN)");
        check(lineage.red_contacts.empty() && lineage.neutral_contacts.empty());
    }


    // GR-014 Block 3D: domain classification is based only on an observer's
    // recorded detections and exclusive installed sensor search roles.
    {
        ContactDesignationCatalog catalog;
        std::string error;
        check(catalog.load(std::filesystem::path(HARPOON_SOURCE_DIR) / "config/contact_designators.json", error));
        Entity observer{};
        observer.id = 701; observer.side = Side::Blue;
        RadarSensorRuntime surface{}; surface.sensor_id = 11; surface.surface_search = true;
        RadarSensorRuntime air{}; air.sensor_id = 12; air.air_search = true;
        RadarSensorRuntime dual{}; dual.sensor_id = 13; dual.air_search = true; dual.surface_search = true;
        observer.radars = {surface, air, dual};
        SonarSensorRuntime submarine{}; submarine.sensor_id = 21; submarine.passive_capable = true;
        submarine.submarine_search = true;
        observer.sonars = {submarine};
        std::vector<Entity> platforms{observer};

        PlatformContactRecord local{}; local.observer_id = observer.id;
        RadarObservation radar{}; radar.observer_id = observer.id; radar.sensor_id = 11;
        local.radar_observations.push_back(radar);
        game_platform_knowledge::assess(local, catalog, platforms, 10.0);
        check(!local.classified && local.contact_type == "unknown");
        // A single bearing observation is not enough to promote a contact.
        local.radar_observation_counts[11] = 2;
        game_platform_knowledge::assess(local, catalog, platforms, 10.0);
        check(local.classified && local.contact_type == "surface");
        check(local.classification_reason.find("RADAR#11 surface-search") != std::string::npos);
        check(local.affiliation == ContactAffiliation::Unknown && !local.platform_identified);

        local.radar_observations.clear(); local.radar_observation_counts.clear();
        radar.sensor_id = 12;
        local.radar_observations.push_back(radar);
        local.radar_observation_counts[12] = 2;
        game_platform_knowledge::assess(local, catalog, platforms, 11.0);
        check(local.contact_type == "air");
        check(local.classification_history.size() == 2);

        local.radar_observations.clear(); local.radar_observation_counts.clear();
        radar.sensor_id = 13;
        local.radar_observations.push_back(radar);
        local.radar_observation_counts[13] = 2;
        game_platform_knowledge::assess(local, catalog, platforms, 12.0);
        check(!local.classified && local.contact_type == "unknown");
        check(local.classification_reason.empty());

        // Conflicting exclusive-domain observations remain ambiguous, and
        // classification never overwrites independent operator/IFF or PID state.
        local.radar_observations.clear(); local.radar_observation_counts.clear();
        radar.sensor_id = 11; local.radar_observations.push_back(radar);
        radar.sensor_id = 12; local.radar_observations.push_back(radar);
        local.radar_observation_counts[11] = 2;
        local.radar_observation_counts[12] = 2;
        local.affiliation = ContactAffiliation::Hostile;
        local.platform_identified = true;
        game_platform_knowledge::assess(local, catalog, platforms, 12.5);
        check(!local.classified && local.contact_type == "unknown");
        check(local.affiliation == ContactAffiliation::Hostile && local.platform_identified);
        local.platform_identified = false;
        local.affiliation = ContactAffiliation::Unknown;

        local.radar_observations.clear(); local.esm_observations.push_back(game_esm::Bearing{});
        game_platform_knowledge::assess(local, catalog, platforms, 13.0);
        check(local.classified && local.contact_type == "emitter");
        check(!local.platform_identified && local.affiliation == ContactAffiliation::Unknown);

        local.esm_observations.clear(); local.sonar_observations.push_back(SonarObservation{
            .observer_id = observer.id, .sensor_id = 21});
        // Hearing a contact is not enough to classify it, whatever the array's role.
        game_platform_knowledge::assess(local, catalog, platforms, 14.0);
        check(!local.classified && local.contact_type == "unknown");
        auto& sound = local.best_sonar_classification;
        sound.sensor_id = 21; sound.classification_level = 1; sound.nature = game_sonar::Nature::Submarine;
        game_platform_knowledge::assess(local, catalog, platforms, 29.0);
        check(local.classified && local.contact_type == "subsurface" && !local.platform_identified);
        check(local.classification_reason == "SONAR-P#21 signature");
        // A surfaced submarine still sounds like one.
        radar.sensor_id = 11; local.radar_observations = {radar}; local.radar_observation_counts[11] = 2;
        sound.classification_level = 2; sound.propulsion = AcousticPropulsionType::Nuclear;
        game_platform_knowledge::assess(local, catalog, platforms, 30.0);
        check(local.contact_type == "subsurface" && local.classification_reason == "SONAR-P#21 signature, nuclear");
        sound.classification_level = 3;
        game_platform_knowledge::assess(local, catalog, platforms, 31.0);
        check(local.platform_identified && local.affiliation == ContactAffiliation::Unknown);
        sound.nature = game_sonar::Nature::Torpedo;
        local.radar_observations.clear();
        game_platform_knowledge::assess(local, catalog, platforms, 32.0);
        check(local.contact_type == "torpedo");
    }

    Simulation s; miles::map = {};
    Entity e{}; e.side = Side::Blue; e.id = 1;
    s.entities.push_back(e);
    auto* original = &s.entities.front();
    for (int i=0;i<10000;++i) s.entities.push_back(Entity{});
    check(original == &s.entities.front());
    check(original->id == 1);
    s.tick(-1); s.tick(std::numeric_limits<double>::quiet_NaN());
    check(s.sim_time == 0);
    auto snap = s.build_snapshot(Side::Blue);
    check(snap.track_count <= MAX_SNAPSHOT_TRACKS);

    // Snapshot diagnostics must tolerate an exact own-unit track that has
    // no range overlays (legacy or partially populated sensor state).
    {
        SnapshotPacket picture{};
        picture.track_count = 1;
        picture.total_visible_tracks = 1;
        picture.tracks[0].id = 42;
        picture.tracks[0].solution = ContactSolution::Exact;
        std::snprintf(picture.tracks[0].label,
                      sizeof(picture.tracks[0].label), "Own ship");
        const auto summary = snapshot_picture_summary(picture);
        check(summary.find("radar=unavailable") != std::string::npos);
        picture.tracks[0].is_missile = 1;
        to_east(picture.tracks[0].lon) = 12.25f;
        to_north(picture.tracks[0].lat) = -3.5f;
        picture.tracks[0].speed_kts = 600.0f;
        picture.tracks[0].missile_estimated_impact_sec = 42.5f;
        const auto missileSummary = snapshot_picture_summary(picture);
        check(missileSummary.find("pos=(0.2042,-0.0583)") != std::string::npos);
        check(missileSummary.find("speed=600.0kt") != std::string::npos);
        check(missileSummary.find("impact=42.5s") != std::string::npos);
    }

    // Friendly missile snapshots publish a side-safe straight-line impact
    // estimate for diagnostics; foreign snapshots do not expose that truth.
    {
        Simulation etaSimulation; miles::map = {};
        Entity missile{};
        missile.id = 800;
        missile.side = Side::Blue;
        missile.is_missile = true;
        missile.alive = true;
        to_east(missile.lon) = 0.0;
        to_north(missile.lat) = 0.0;
        missile.speed_kts = 600.0;
        missile.target_id = 801;
        Entity target{};
        target.id = 801;
        target.side = Side::Neutral;
        target.alive = true;
        to_east(target.lon) = 10.0;
        to_north(target.lat) = 0.0;
        etaSimulation.entities = {missile, target};
        const auto etaPicture = etaSimulation.build_snapshot(Side::Blue);
        const auto missileTrack = std::find_if(etaPicture.tracks.begin(), etaPicture.tracks.end(),
            [](const TrackState& track) { return track.id == 800; });
        check(missileTrack != etaPicture.tracks.end());
        check(std::abs(missileTrack->missile_estimated_impact_sec - 60.0f) < 0.01f);
    }

    // Weapon-specific FCR matching is independent of search-radar/ESM/sonar
    // positional detection. A director must be fitted, active, in range, and
    // provide every explicitly requested role.
    {
        Entity platform{};
        platform.id = 700;
        platform.radar_active = true;
        RadarSensorRuntime director{};
        director.sensor_id = 701;
        director.nominal_range_nm = 40.0;
        director.fire_control_director = true;
        director.fire_control_roles = {"surface_tracking", "command_guidance"};
        platform.radars.push_back(director);
        check(game_fire_control::has_compatible_director(
            platform, {"surface_tracking", "command_guidance"}, 25.0));
        check(!game_fire_control::has_compatible_director(
            platform, {"surface_tracking", "radar_illumination"}, 25.0));
        check(!game_fire_control::has_compatible_director(
            platform, {"surface_tracking"}, 45.0));
        platform.radar_active = false;
        check(!game_fire_control::has_compatible_director(
            platform, {"surface_tracking"}, 25.0));

        // A search radar remains a valid positional-solution source, but it
        // must not be mistaken for a weapon director merely because it has
        // range/bearing and a coincidentally matching role label.
        Entity search_only{};
        search_only.radar_active = true;
        RadarSensorRuntime search_radar{};
        search_radar.surface_search = true;
        search_radar.nominal_range_nm = 100.0;
        search_radar.fire_control_roles = {"surface_tracking"};
        search_only.radars.push_back(search_radar);
        check(!game_fire_control::has_compatible_director(
            search_only, {"surface_tracking"}, 20.0));
    }

    // GR-014 Stage 2: independently exercise availability without detection,
    // contacts, random rolls, or a viewing-side loop.
    {
        Entity platform{};
        platform.id = 501;
        platform.side = Side::Blue;
        platform.radar_active = true;
        RadarSensorRuntime inherited{}, overridden{};
        inherited.sensor_id = 1;
        inherited.surface_search = true;
        inherited.scan_interval_sec = 4.0;
        overridden.sensor_id = 2;
        overridden.air_search = true;
        overridden.mode_overridden = true;
        overridden.active_emitting = false;
        overridden.scan_interval_sec = 2.0;
        ESMReceiverRuntime receiver{};
        receiver.sensor_id = 3;
        receiver.scan_interval_sec = 3.0;
        SonarSensorRuntime dual{};
        dual.sensor_id = 4;
        dual.active_capable = true;
        dual.passive_capable = true;
        dual.active_emitting = true;
        dual.active_range_nm = 1.0; // Synthetic game fixture only.
        dual.submarine_search = true;
        dual.scan_interval_sec = 5.0;
        platform.radars = {inherited, overridden};
        platform.esm_receivers = {receiver};
        platform.sonars = {dual};
        std::deque<Entity> platforms{platform};
        auto phase_at = [&](double time) {
            std::vector<GamePlatformEnvironment> environment;
            for (const auto& p : platforms)
                environment.push_back(evaluate_platform_environment(p.vertical));
            return game_sensor_availability::prepare(platforms, environment, time);
        };
        auto& p = platforms.front();
        auto phase = phase_at(1.0);
        check(p.radars[0].scan_due && !p.radars[1].scan_due);
        check(p.radars[0].next_scan_sec == 5.0);
        check(p.radars[1].next_scan_sec == -1.0);
        check(phase.radar_emissions.at(p.id).size() == 1);
        check(phase.radar_emissions.at(p.id).front().transmitter_sensor_id == inherited.sensor_id);
        check(phase.receivers_for(p.id).size() == 1);
        check(p.sonars.front().scan_due && phase.sonar_emissions.size() == 1);
        phase = phase_at(2.0);
        check(!p.radars[0].scan_due && phase.radar_emissions.at(p.id).size() == 1);
        check(phase.receivers_for(p.id).empty());
        check(!p.sonars.front().scan_due && phase.sonar_emissions.size() == 1);

        // An independent override can transmit while the platform radar is off.
        p.radar_active = false;
        p.radars[1].active_emitting = true;
        phase = phase_at(3.0);
        check(!p.radars[0].scan_due && p.radars[1].scan_due);
        check(phase.radar_emissions.at(p.id).front().transmitter_sensor_id == overridden.sensor_id);
        // Radar damage must not disable ESM or independently active sonar.
        p.radar_damaged = true;
        phase = phase_at(4.0);
        check(phase.radar_emissions.empty() && !p.radars[1].scan_due);
        check(phase.receivers_for(p.id).size() == 1);
        check(phase.sonar_emissions.size() == 1);

        // Operating domain and mast exposure are environment inputs, not EMCON.
        // Unavailability skips due scans without resetting the cadence phase,
        // so recovery does not grant an immediate extra scan.
        p.radar_damaged = false;
        p.vertical.domain = OperatingDomain::Periscope;
        phase = phase_at(5.0);
        check(phase.radar_emissions.empty() && phase.receivers_for(p.id).empty());
        check(!p.radars[0].scan_due && !p.radars[1].scan_due);
        check(p.radars[0].next_scan_sec == 9.0 && p.radars[1].next_scan_sec == 7.0);
        check(p.esm_receivers[0].next_scan_sec == 7.0);
        check(phase.sonar_emissions.size() == 1);
        p.vertical.em_mast_deployed = true;
        phase = phase_at(6.0);
        check(!p.radars[0].scan_due && !p.radars[1].scan_due);
        check(phase.radar_emissions.size() == 1); // Emission is not the scan.
        check(phase.receivers_for(p.id).empty());
        check(p.sonars.front().scan_due);
        p.vertical.domain = OperatingDomain::Submerged;
        phase = phase_at(7.0);
        check(phase.radar_emissions.empty() && phase.receivers_for(p.id).empty());
        check(p.esm_receivers[0].next_scan_sec == 10.0);
        check(phase.sonar_emissions.size() == 1); // Even if not due to scan.

        // A passive-capable array continues listening after emission ceases.
        p.sonars.front().active_emitting = false;
        phase = phase_at(21.0);
        check(p.sonars.front().scan_due && p.sonars.front().next_scan_sec == 26.0);
        check(phase.sonar_emissions.empty());
        p.sonars.front().scan_interval_sec = std::numeric_limits<double>::quiet_NaN();
        phase = phase_at(22.0);
        check(!p.sonars.front().scan_due && p.sonars.front().next_scan_sec == -1.0);
        p.alive = false;
        phase = phase_at(23.0);
        check(phase.radar_emissions.empty() && phase.sonar_emissions.empty());
        check(phase.receivers_for(p.id).empty());

        // Pair-specific restrictions precede detection; they never gate
        // the independently eligible acoustic sensor.
        GameDetectionEnvironment blocked{OperatingDomain::Surface, OperatingDomain::Submerged,
            false, 0.0, 0.0, 0.0};
        auto pair = game_sensor_availability::evaluate_pair(blocked, true);
        inherited.scan_due = true;
        dual.scan_due = true;
        dual.active_scan_due = true; // Pings keep their own cadence.
        check(!radar_sensor::due(pair, inherited) && !pair.esm_path);
        check(sonar_sensor::passive_due(pair, dual) && sonar_sensor::active_due(pair, dual));
        GameDetectionEnvironment air{OperatingDomain::Surface, OperatingDomain::Air,
            true, 1.0, 1.0, 10.0};
        pair = game_sensor_availability::evaluate_pair(air, false);
        overridden.scan_due = true;
        check(radar_sensor::due(pair, overridden) && !radar_sensor::due(pair, inherited) && pair.esm_path);
        check(!sonar_sensor::passive_due(pair, dual));
        air.esm_terrain = 0.0;
        air.radar_terrain = 0.0;
        pair = game_sensor_availability::evaluate_pair(air, false);
        check(!radar_sensor::due(pair, overridden) && !pair.esm_path);
    }

    // #7: intermittent/unavailable gaps preserve each sensor's configured
    // scan cadence. Recovery never scans early, and a boundary missed while
    // unavailable is skipped rather than creating extra or catch-up scans.
    {
        RadarSensorRuntime intermittent{};
        intermittent.scan_interval_sec = 20.0;
        int scans = 0;
        double last_boundary = -1.0;
        auto step = [&](double time, bool available) {
            sensor_common::schedule_scan(intermittent, available, time);
            if (intermittent.scan_due) {
                ++scans;
                last_boundary = intermittent.scheduled_scan_sec;
            }
        };
        step(1.0, true); // First availability starts the scan clock.
        check(scans == 1 && intermittent.scan_due);
        check(last_boundary == 1.0 && intermittent.next_scan_sec == 21.0);
        step(5.0, false); // Off window does not reset the schedule.
        step(11.0, true); // On window does not trigger an immediate scan.
        check(scans == 1 && !intermittent.scan_due);
        check(intermittent.next_scan_sec == 21.0);
        step(21.0, false); // Boundary skipped while unavailable.
        check(scans == 1 && !intermittent.scan_due);
        check(intermittent.next_scan_sec == 41.0);
        step(25.0, true); // Recovery after a missed boundary does not catch up.
        check(scans == 1 && !intermittent.scan_due);
        check(intermittent.next_scan_sec == 41.0);
        step(41.0, true);
        check(scans == 2 && intermittent.scan_due);
        check(last_boundary == 41.0 && intermittent.next_scan_sec == 61.0);
        step(61.0, false);
        step(62.0, true);
        check(scans == 2 && !intermittent.scan_due);
        check(intermittent.next_scan_sec == 81.0);
        step(81.0, true);
        check(scans == 3 && intermittent.scan_due);
        check(last_boundary == 81.0 && intermittent.next_scan_sec == 101.0);
    }

    // GR-014 Stage 3: the detector consumes read-only prepared availability
    // and environment inputs, returns independent measurements, and does not
    // require (or mutate) a Simulation or any contact history.
    {
        Entity observer{}, target{};
        observer.id = 601;
        observer.side = Side::Blue;
        observer.radar_active = true;
        target.id = 602;
        target.side = Side::Red;
        to_east(target.lon) = 0.25;
        target.radar_active = true;
        target.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Loud;
        target.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Large;

        // Deliberately synthetic game equipment, not catalog performance data.
        RadarSensorRuntime radar{};
        radar.sensor_id = 11;
        radar.surface_search = true;
        for (auto& value : radar.surface_detection_nm) value = 10.0;
        observer.radars.push_back(radar);
        radar.sensor_id = 12;
        observer.radars.push_back(radar);
        radar.sensor_id = 21;
        target.radars.push_back(radar);
        radar.sensor_id = 22;
        target.radars.push_back(radar);

        ESMReceiverRuntime receiver{};
        receiver.sensor_id = 31;
        receiver.nominal_range_nm = 10.0;
        observer.esm_receivers.push_back(receiver);
        receiver.sensor_id = 32;
        observer.esm_receivers.push_back(receiver);

        SonarSensorRuntime sonar{};
        sonar.sensor_id = 41;
        sonar.surface_search = true;
        sonar.active_capable = true;
        sonar.passive_capable = true;
        sonar.active_emitting = true;
        sonar.active_range_nm = 10.0;
        sonar.passive_range_nm = 10.0;
        observer.sonars.push_back(sonar);

        std::deque<Entity> platforms{observer, target};
        std::vector<GamePlatformEnvironment> platform_env;
        for (const auto& platform : platforms)
            platform_env.push_back(evaluate_platform_environment(platform.vertical));
        const auto prepared = game_sensor_availability::prepare(platforms, platform_env, 1.0);
        const auto& source = platforms.front();
        const auto& object = platforms.back();
        const double radar_next = source.radars.front().next_scan_sec;
        const double esm_next = source.esm_receivers.front().next_scan_sec;
        const double sonar_next = source.sonars.front().next_scan_sec;
        GameDetectionEnvironment path{OperatingDomain::Surface, OperatingDomain::Surface,
            true, 1.0, 1.0, 10.0};
        auto detect = [&](const GameDetectionEnvironment& environment) {
            return game_sensor_detection::evaluate_pair(source, object, 0.25, 1.0,
                environment, game_sensor_availability::evaluate_pair(environment, false), prepared);
        };
        const auto observations = detect(path);
        const auto repeated = detect(path);
        check(observations.radar.size() == 2 && repeated.radar.size() == 2);
        check(observations.radar[0].radar_index == 0 && observations.radar[1].radar_index == 1);
        check(observations.radar[0].observation.observer_id == source.id);
        check(observations.radar[0].observation.sensor_id == 11);
        check(observations.radar[1].observation.sensor_id == 12);
        check(observations.radar[0].observation.time_sec == 1.0);
        check(observations.radar[0].observation.detection_roll == repeated.radar[0].observation.detection_roll);
        check(observations.radar[0].observation.measured_bearing_deg == repeated.radar[0].observation.measured_bearing_deg);
        check(observations.radar[0].observation.measured_range_nm == repeated.radar[0].observation.measured_range_nm);

        // Two current emitters do not manufacture extra bearing sources.
        check(prepared.radar_emissions.at(object.id).size() == 2);
        check(observations.esm.size() == 2 && repeated.esm.size() == 2);
        check(observations.esm[0].receiver_sensor_id == 31);
        check(observations.esm[1].receiver_sensor_id == 32);
        check(observations.esm[0].degrees == repeated.esm[0].degrees);
        check(observations.passive_sonar.size() == 1 && observations.active_sonar.size() == 1);
        check(observations.passive_sonar[0].kind == SonarObservationKind::Bearing);
        check(observations.passive_sonar[0].measured_range_nm == 0.0);
        check(observations.active_sonar[0].kind == SonarObservationKind::ActiveEcho);
        check(observations.active_sonar[0].measured_range_nm == repeated.active_sonar[0].measured_range_nm);

        // Environmental gates only restrict their existing sensor families.
        path.electromagnetic_path = false;
        const auto blocked = detect(path);
        check(blocked.radar.empty() && blocked.esm.empty());
        check(blocked.passive_sonar.size() == 1 && blocked.active_sonar.size() == 1);
        path.electromagnetic_path = true;
        path.esm_terrain = 0.0;
        const auto weather_blocked = detect(path);
        check(weather_blocked.radar.size() == 2 && weather_blocked.esm.empty());
        check(weather_blocked.passive_sonar.size() == 1 && weather_blocked.active_sonar.size() == 1);
        path.esm_terrain = 1.0;
        path.radar_visibility_limit_nm = 0.0;
        const auto visibility_blocked = detect(path);
        check(visibility_blocked.radar.empty() && visibility_blocked.esm.size() == 2);
        check(source.radars.front().scan_due && source.radars.front().next_scan_sec == radar_next);
        check(source.esm_receivers.front().scan_due && source.esm_receivers.front().next_scan_sec == esm_next);
        check(source.sonars.front().scan_due && source.sonars.front().next_scan_sec == sonar_next);
    }

    // GR-014 Stage 4: test platform-local evidence without contact fusion.
    {
        PlatformEvidenceLogs logs;
        game_sensor_evidence::FreshObservations batch;
        constexpr uint32_t observer_a = 701, observer_b = 702, target_id = 703;
        game_sensor_evidence::record_target(logs, target_id, batch);
        check(logs.empty() && !batch.has_fresh_evidence());

        // A first ESM observation at time zero has a real creation time,
        // distinct from the uninitialized sentinel. Other platforms receive nothing.
        game_sensor_detection::PairDetections detections;
        game_esm::Bearing bearing{};
        bearing.observer = observer_a;
        bearing.receiver_sensor_id = 9;
        bearing.time_sec = 0.0;
        detections.esm.push_back(bearing);
        batch.append(detections);
        check(batch.has_fresh_evidence());
        game_sensor_evidence::record_target(logs, target_id, batch);
        check(logs.size() == 1 && logs.count(observer_b) == 0);
        const auto& local = logs.at(observer_a).at(target_id);
        check(local.target_id == target_id && local.observer_id == observer_a);
        check(local.created_sec == 0.0 && local.last_evidence_sec == 0.0);
        check(!local.classified && !local.platform_identified);
        check(local.affiliation == ContactAffiliation::Unknown && local.contact_type == "unknown");

        // Every family has its own sample slot even when identifiers match.
        RadarObservation radar{};
        radar.observer_id = observer_a;
        radar.sensor_id = 9;
        radar.time_sec = 1.0;
        SonarObservation sonar{};
        sonar.observer_id = observer_a;
        sonar.sensor_id = 9;
        sonar.time_sec = 1.0;
        sonar.kind = SonarObservationKind::Bearing;
        SonarObservation echo = sonar;
        echo.kind = SonarObservationKind::ActiveEcho;
        bearing.time_sec = 1.0;
        batch = {};
        batch.radar.push_back(radar);
        batch.passive_sonar.push_back(sonar);
        batch.active_sonar.push_back(echo);
        batch.esm.push_back(bearing);
        game_sensor_evidence::record_target(logs, target_id, batch);
        check(local.created_sec == 0.0 && local.last_evidence_sec == 1.0);
        check(local.radar_observations.size() == 1);
        check(local.sonar_observations.size() == 1);
        check(local.active_sonar_observations.size() == 1);
        check(local.esm_observations.size() == 1);
        check(local.esm_observations[0].time_sec == 1.0);

        // Retained ESM can be supplied for contact processing but must never
        // update the stored sample, creation time or last-evidence clock.
        Entity receiver_platform{};
        receiver_platform.id = observer_a;
        ESMReceiverRuntime receiver{};
        receiver.sensor_id = 9;
        receiver.next_scan_sec = 5.0;
        receiver.scan_due = false;
        receiver_platform.esm_receivers.push_back(receiver);
        std::deque<Entity> platforms{receiver_platform};
        batch = {};
        game_sensor_evidence::record_target(logs, target_id, batch);
        game_sensor_evidence::invalidate_missed_esm(logs, target_id, batch.esm, platforms, 2.0);
        const auto held = game_sensor_evidence::esm_for_contact_processing(
            logs, target_id, batch.esm, platforms, 2.0);
        check(held.size() == 1 && held[0].time_sec == 2.0);
        check(!batch.has_fresh_evidence());
        check(local.esm_observations[0].time_sec == 1.0 && local.last_evidence_sec == 1.0);
        check(game_sensor_evidence::esm_for_contact_processing(
            logs, target_id, batch.esm, platforms, 6.0).empty());
        platforms[0].esm_receivers[0].scan_due = true;
        game_sensor_evidence::invalidate_missed_esm(logs, target_id, batch.esm, platforms, 5.0);
        check(local.esm_observations.empty());
        check(local.radar_observations.size() == 1 && local.last_evidence_sec == 1.0);
        check(game_sensor_evidence::esm_for_contact_processing(
            logs, target_id, batch.esm, platforms, 6.0).empty());

        // Bound history per family and observer; a second observer's evidence
        // does not refresh the first record or fabricate another target.
        batch = {};
        radar.observer_id = observer_b;
        radar.time_sec = 10.0;
        batch.radar.push_back(radar);
        for (size_t i = 1; i <= game_sensor_evidence::max_samples_per_family + 2; ++i) {
            radar.sensor_id = static_cast<int>(100 + i);
            radar.time_sec = 10.0 + i;
            batch.radar.push_back(radar);
        }
        game_sensor_evidence::record_target(logs, target_id, batch);
        const auto& second = logs.at(observer_b).at(target_id);
        check(second.radar_observations.size() == game_sensor_evidence::max_samples_per_family);
        check(second.created_sec == 10.0);
        check(second.last_evidence_sec == 10.0 + game_sensor_evidence::max_samples_per_family + 2);
        check(std::none_of(second.radar_observations.begin(), second.radar_observations.end(),
            [](const RadarObservation& sample) { return sample.sensor_id == 9; }));
        check(local.last_evidence_sec == 1.0 && logs.at(observer_a).size() == 1);
        game_sensor_evidence::expire(logs, 181.0, 180.0);
        check(logs.count(observer_a) == 1);
        game_sensor_evidence::expire(logs, 182.0, 180.0);
        check(logs.count(observer_a) == 0 && logs.count(observer_b) == 1);
        game_sensor_evidence::expire(logs, 225.0, 180.0);
        check(logs.empty());
    }

    // GR-014 Block 3A: an observer's private interpretation must never
    // inherit another platform's knowledge, or alter recorded evidence.
    {
        ContactDesignationCatalog catalog;
        std::string error;
        check(catalog.load(std::filesystem::path(HARPOON_SOURCE_DIR) /
            "config" / "contact_designators.json", error));
        check(catalog.contains("surface"));
        PlatformEvidenceStore custody;
        auto& known = custody[Side::Blue][701][703];
        known.contact_type = "surface";
        known.platform_identified = true;
        known.affiliation = ContactAffiliation::Hostile;
        known.last_evidence_sec = 12.0;
        known.created_sec = 4.0;
        RadarObservation observation{};
        observation.time_sec = 12.0;
        known.radar_observations.push_back(observation);
        auto& unknown = custody[Side::Blue][702][703];
        unknown.platform_identified = true;
        auto& invalid = custody[Side::Red][704][703];
        invalid.contact_type = "invalid test designation";
        invalid.classified = true;
        invalid.platform_identified = true;
        game_platform_knowledge::process(custody, catalog);
        check(known.classified && known.platform_identified);
        check(known.affiliation == ContactAffiliation::Hostile);
        check(known.last_evidence_sec == 12.0 && known.created_sec == 4.0);
        check(known.radar_observations.size() == 1 &&
            known.radar_observations.front().time_sec == 12.0);
        check(!unknown.classified && !unknown.platform_identified);
        check(unknown.contact_type == "unknown");
        check(unknown.affiliation == ContactAffiliation::Unknown);
        check(!invalid.classified && !invalid.platform_identified);
        check(invalid.contact_type == "unknown");
        check(custody.size() == 2 && custody.at(Side::Blue).size() == 2);
        check(custody.at(Side::Blue).at(701).size() == 1);
        check(custody.at(Side::Blue).at(702).size() == 1);
    }

    // GR-014 Block 3B: side report preparation is read-only, preserves
    // independent sensor samples and does not create or update a tactical track.
    {
        Entity a{}, b{}, target{};
        a.id = 801; b.id = 802; target.id = 803;
        RadarSensorRuntime ar{}, br{};
        ar.sensor_id = 1; br.sensor_id = 2;
        game_side_knowledge::TargetEvidenceReport<Entity> report{&target, {}, {}};
        // Supply equal-probability synthetic reports in reverse observer order.
        report.radar_sources = {{&b, &br, 1.0, 0.5}, {&a, &ar, 1.0, 0.5}};
        RadarObservation oa{}, ob{};
        oa.observer_id = a.id; oa.sensor_id = ar.sensor_id;
        to_east(oa.observer_lon) = 2.0; oa.measured_range_nm = 1.0;
        oa.measured_bearing_deg = 0.0; oa.time_sec = 200.0;
        ob = oa; ob.observer_id = b.id; ob.sensor_id = br.sensor_id;
        to_east(ob.observer_lon) = 4.0;
        report.fresh.radar = {oa, ob};
        // Step 5: only time/geometry-compatible LOBs may be attached to the
        // radar plot. Both observations remain in platform evidence, but the
        // side report must reject the unrelated bearing.
        game_esm::Bearing compatible{};
        compatible.observer = a.id;
        compatible.x = 0.0; compatible.y = 0.0;
        compatible.degrees = std::atan2(3.0, 1.0) / game_esm::rad;
        compatible.error = 1.0; compatible.limit = 100.0;
        compatible.time_sec = 200.0; compatible.measurement_time_sec = 200.0;
        compatible.receiver_sensor_id = 31;
        game_esm::Bearing unrelated = compatible;
        unrelated.observer = b.id;
        unrelated.degrees = 180.0;
        unrelated.receiver_sensor_id = 32;
        report.fresh.esm = {unrelated, compatible};
        std::vector<game_side_knowledge::TargetEvidenceReport<Entity>> reports{report};
        PlatformEvidenceStore custody;
        auto& earlier = custody[Side::Blue][a.id][target.id];
        earlier.classified = true; earlier.contact_type = "surface";
        auto& later = custody[Side::Blue][b.id][target.id];
        later.classified = true; later.contact_type = "air"; later.platform_identified = true;
        custody[Side::Blue][b.id][999].classified = true;
        auto& other = custody[Side::Red][b.id][target.id];
        other.contact_type = "unknown";
        std::map<uint32_t, SideContact> tracks;
        auto& old = tracks[target.id];
        to_east(old.estimated_lon) = 50.0;
        old.last_evidence_sec = 20.0; // Exactly at retention boundary.
        old.affiliation = ContactAffiliation::Neutral;
        old.affiliation_manually_assigned = true;
        RadarObservation retained = oa;
        retained.sensor_id = 9; retained.time_sec = 20.0;
        old.radar_observations.push_back(retained);
        std::deque<Entity> platforms{a,b,target};
        const auto shared = game_side_knowledge::prepare(reports, custody.at(Side::Blue),
            tracks, platforms, 200.0, 180.0);
        check(shared.targets.size() == 1);
        const auto& update = shared.targets.front();
        check(update.primary && update.primary->observer->id == a.id);
        check(std::abs(east(update.radar.x) - 3.0) < 1e-6);
        check(std::abs(north(update.radar.y) - 1.0) < 1e-6);
        check(update.radar_esm.candidates == 2);
        check(update.radar_esm.matched == 1);
        check(update.radar_esm.qualified());
        check(update.esm.count == 1);
        check(update.esm.first.receiver_sensor_id == compatible.receiver_sensor_id);
        check(std::abs(east(update.radar.primary_x) - 2.0) < 1e-6 && update.radar.primary_range == 1.0);
        check(update.retained_radar.size() == 3);
        check(std::abs(east(old.estimated_lon) - 50.0) < 1e-3 && old.radar_observations.size() == 1);
        check(!old.classified && !old.platform_identified);
        check(!game_side_knowledge::assess(custody.at(Side::Red)).at(target.id).classified);
        check(shared.knowledge.at(target.id).contact_type == "surface");
        check(shared.knowledge.at(target.id).platform_identified);
        game_side_knowledge::apply(shared.knowledge, tracks);
        check(old.classified && old.platform_identified && old.contact_type == "surface");
        check(old.affiliation == ContactAffiliation::Neutral && old.affiliation_manually_assigned);
        check(std::abs(east(old.estimated_lon) - 50.0) < 1e-3 && tracks.size() == 1);
        check(later.contact_type == "air" && !earlier.platform_identified);
        const auto expired = game_side_knowledge::prepare(reports, custody.at(Side::Blue),
            tracks, platforms, 201.0, 180.0);
        check(expired.targets.front().retained_radar.size() == 2);

        // Original measurement time, not a held LOB's phase-local carry time,
        // governs correlation with a new radar plot.
        auto stale = compatible;
        stale.time_sec = 215.0;
        stale.measurement_time_sec = 180.0;
        const auto stale_result = game_side_knowledge::correlate_radar_esm(
            {stale}, 3.0, 1.0, 215.0, 215.0);
        check(stale_result.first.empty());
        check(!stale_result.second.qualified());
    }

    // GR-014 Block 3C: direct track manager, with only prepared synthetic
    // measurements, explicit clock, contact numbering and event callbacks.
    {
        ContactDesignationCatalog catalog;
        std::string error;
        check(catalog.load(std::filesystem::path(HARPOON_SOURCE_DIR) /
            "config" / "contact_designators.json", error));
        Entity a{}, b{}, target{};
        a.id = 901; a.side = Side::Blue;
        b.id = 902; b.side = Side::Blue;
        target.id = 903; target.side = Side::Red; target.contact_type = "air";
        RadarSensorRuntime ar{}, br{};
        ar.sensor_id = 1; br.sensor_id = 2;
        std::deque<Entity> platforms{a, b, target};
        game_side_knowledge::TargetEvidenceReport<Entity> report{&platforms.back(), {}, {}};
        report.radar_sources = {{&platforms[0], &ar, 1.0, 0.5}, {&platforms[1], &br, 1.0, 0.5}};
        RadarObservation oa{}, ob{};
        oa.observer_id = a.id; oa.sensor_id = ar.sensor_id;
        oa.measured_range_nm = 1.0; oa.time_sec = 1.0;
        ob = oa; ob.observer_id = b.id; ob.sensor_id = br.sensor_id;
        report.fresh.radar = {oa, ob};
        std::vector<game_side_knowledge::TargetEvidenceReport<Entity>> reports{report};
        std::map<uint32_t, SideContact> tracks;
        const auto prepared = game_side_knowledge::prepare(reports, PlatformEvidenceLogs{},
            tracks, platforms, 1.0, game_track_management::contact_retention_sec);
        unsigned events = 0, handles = 0;
        uint32_t number = 1;
        auto log = [&](Side side, const char*, const char*) {
            check(side == Side::Blue);
            ++events;
        };
        auto allocate = [&]() -> uint64_t { ++handles; return 12345; };
        game_track_management::process(Side::Blue, "BLUE", tracks, prepared, platforms,
            1.0, game_track_management::contact_retention_sec, number, catalog, log, allocate);
        check(tracks.size() == 1 && handles == 1 && number == 2);
        check(events == 3); // Two independent observations, one acquisition.
        auto& contact = tracks.at(target.id);
        check(contact.kind == ContactKind::ActiveRadar);
        check(contact.public_handle == 12345 && contact.track_number == 1);
        check(contact.radar_sensor_tracks.size() == 2);
        check(contact.radar_track_started_sec == 1.0);
        check(contact.previous_radar_observer_id == a.id);
        check(contact.last_evidence_sec == 1.0 && contact.track_state_sec == 1.0);
        check(!contact.classified && contact.contact_type == "unknown");
        check(contact.affiliation == ContactAffiliation::Unknown);

        // Receiver bearings are smoothed for display before any geometry.
        SideContact polar_filter_test{};
        const auto bearing_first = game_track_management::smooth_sensor_polar(
            polar_filter_test, SensorFilterFamily::Esm, 10, 1, 1.0,
            359.0, 0.0, false);
        const auto bearing_next = game_track_management::smooth_sensor_polar(
            polar_filter_test, SensorFilterFamily::Esm, 10, 1, 7.0,
            1.0, 0.0, false);
        check(std::abs(bearing_first.first - 359.0) < 1e-9);
        check(bearing_next.first < 1.0 || bearing_next.first > 359.0);
        const auto independent_bearing = game_track_management::smooth_sensor_polar(
            polar_filter_test, SensorFilterFamily::Esm, 11, 1, 7.0,
            180.0, 0.0, false);
        check(std::abs(independent_bearing.first - 180.0) < 1e-9);
        const auto active_echo_first = game_track_management::smooth_sensor_polar(
            polar_filter_test, SensorFilterFamily::ActiveSonar, 10, 3, 1.0,
            45.0, 20.0, true);
        const auto active_echo_next = game_track_management::smooth_sensor_polar(
            polar_filter_test, SensorFilterFamily::ActiveSonar, 10, 3, 7.0,
            45.0, 26.0, true);
        check(std::abs(active_echo_first.second - 20.0) < 1e-9);
        check(std::abs(active_echo_next.second - 23.0) < 1e-9);
        SideContact filter_test{};
        filter_test.kind = ContactKind::ActiveRadar;
        filter_test.track_state_sec = 1.0;
        to_east(filter_test.estimated_lon) = 0.0;
        to_north(filter_test.estimated_lat) = 0.0;
        filter_test.uncertainty_major_nm = 1.0;
        filter_test.uncertainty_minor_nm = 1.0;
        // Equal prior and measurement variance: meet in the middle.
        game_track_management::correct_position(
            filter_test, miles::at(3.0, 0.0).lon, 0.0, 1.0, 2.0);
        check(std::abs(east(filter_test.estimated_lon) - 1.5) < 1e-6);
        // A far outlier means the prediction was wrong, so follow it.
        SideContact manoeuvre_test = filter_test;
        game_track_management::correct_position(
            manoeuvre_test, miles::at(30.0, 0.0).lon, 0.0, 1.0, 7.0);
        check(east(manoeuvre_test.estimated_lon) > 25.0);
        check(manoeuvre_test.velocity_x > 0.0);
        // A bearing-only plot anchor is not a position: start afresh from it.
        SideContact anchor_test = filter_test;
        anchor_test.kind = ContactKind::SonarBearing;
        game_track_management::correct_position(
            anchor_test, miles::at(30.0, 0.0).lon, 0.0, 1.0, 7.0);
        check(std::abs(east(anchor_test.estimated_lon) - 30.0) < 1e-6 && !anchor_test.motion_known);
        check(filter_test.track_state_sec == 2.0);
        check(filter_test.uncertainty_major_nm < 1.0);

        const double uncertainty = contact.uncertainty_major_nm;
        contact.fcs_quality = FireControlQuality::FireControl;
        contact.radar_only_quality = FireControlQuality::FireControl;
        contact.motion_known = true;
        auto age = [&](double now) {
            game_track_management::predict(tracks, now);
            game_track_management::age_tracks(Side::Blue, "BLUE", tracks, platforms,
                now, game_track_management::contact_retention_sec, catalog, log);
        };
        age(62.0);
        check(contact.fcs_quality == FireControlQuality::Positional);
        check(!contact.motion_known);
        // One minute at an unknown speed: honest growth, but not runaway.
        check(contact.uncertainty_major_nm > uncertainty + 0.1);
        check(contact.uncertainty_major_nm < uncertainty + 1.0);
        const double aged = contact.uncertainty_major_nm;
        age(62.0);
        check(contact.uncertainty_major_nm == aged);
        age(122.0);
        check(contact.fcs_quality == FireControlQuality::BearingOnly);
        age(181.0);
        check(tracks.size() == 1);
        age(182.0);
        check(tracks.empty() && events == 4 && handles == 1);
    }

    // A held ESM geometry fix must not roll back a fresh radar solution's
    // observation clock when both arrive in the same processing phase.
    {
        ContactDesignationCatalog catalog;
        std::string error;
        check(catalog.load(std::filesystem::path(HARPOON_SOURCE_DIR) /
            "config" / "contact_designators.json", error));
        Entity observer_a{}, observer_b{}, target{};
        observer_a.id = 911; observer_a.side = Side::Blue;
        observer_b.id = 912; observer_b.side = Side::Blue;
        to_north(observer_b.lat) = 10.0;
        target.id = 913; target.side = Side::Red; target.contact_type = "surface";
        to_east(target.lon) = 20.0; to_north(target.lat) = 0.0;
        RadarSensorRuntime radar{};
        radar.sensor_id = 5; radar.surface_search = true;
        std::deque<Entity> platforms{observer_a, observer_b, target};
        std::map<uint32_t, SideContact> tracks;
        auto& prior = tracks[target.id];
        prior.kind = ContactKind::ActiveRadar;
        prior.esm_live_bearing_count = 2;
        prior.esm_bearing_count = 2;
        prior.last_valid_esm_fix_sec = 5.0;
        prior.last_update_sec = 5.0;
        prior.last_evidence_sec = 5.0;
        prior.public_handle = 777;
        prior.track_number = 1;

        game_side_knowledge::TargetEvidenceReport<Entity> report{&platforms.back(), {}, {}};
        report.radar_sources = {{&platforms[0], &radar, 20.0, 0.5}};
        RadarObservation radar_obs{};
        radar_obs.observer_id = observer_a.id;
        radar_obs.sensor_id = radar.sensor_id;
        radar_obs.measured_bearing_deg = 90.0;
        radar_obs.measured_range_nm = 20.0;
        radar_obs.bearing_sigma_deg = 1.0;
        radar_obs.range_sigma_nm = 0.5;
        radar_obs.time_sec = 6.0;
        report.fresh.radar = {radar_obs};
        game_esm::Bearing first{};
        first.observer = observer_a.id;
        first.x = east(observer_a.lon); first.y = north(observer_a.lat);
        first.degrees = 85.0; first.error = 1.0;
        first.nominal = 30.0; first.limit = 50.0;
        first.time_sec = 6.0; first.measurement_time_sec = 6.0;
        first.receiver_sensor_id = 11;
        // Almost parallel bearings keep two eligible observers but fail the
        // geometric fix cut, triggering the six-second held-fix debounce.
        game_esm::Bearing second = first;
        second.observer = observer_b.id;
        second.x = east(observer_b.lon); second.y = north(observer_b.lat);
        second.degrees = 88.0; second.limit = 80.0;
        second.receiver_sensor_id = 12;
        report.fresh.esm = {first, second};
        std::vector<game_side_knowledge::TargetEvidenceReport<Entity>> reports{report};
        const auto prepared = game_side_knowledge::prepare(reports, PlatformEvidenceLogs{},
            tracks, platforms, 6.0, game_track_management::contact_retention_sec);
        uint32_t number = 2;
        auto log = [](Side, const char*, const char*) {};
        auto allocate = []() -> uint64_t { return 777; };
        game_track_management::process(Side::Blue, "BLUE", tracks, prepared, platforms,
            6.0, game_track_management::contact_retention_sec, number, catalog, log, allocate);
        const auto& refreshed = tracks.at(target.id);
        check(refreshed.kind == ContactKind::ActiveRadar);
        check(refreshed.last_update_sec == 6.0);
    }

    // Publish actual side-owned quality, not an inference from the radar symbol.
    {
        Simulation publication; miles::map = {};
        Entity observer{}, target{};
        observer.id = 601; observer.side = Side::Blue;
        target.id = 602; target.side = Side::Red;
        publication.entities = {observer, target};
        auto& contact = publication.blue_contacts[target.id];
        contact.target_id = target.id; contact.public_handle = 123456;
        contact.kind = ContactKind::ActiveRadar;
        contact.fcs_quality = FireControlQuality::BearingOnly;
        for (auto quality : {FireControlQuality::BearingOnly, FireControlQuality::Positional}) {
            contact.fcs_quality = quality;
            auto snapshot = publication.build_snapshot(Side::Blue);
            bool found = false;
            for (size_t i = 0; i < snapshot.track_count; ++i) {
                const auto& track = snapshot.tracks[i];
                if (track.id != contact.public_handle) continue;
                found = true;
                check(track.solution == ContactSolution::RadarTrack);
                check(track.fcs_quality == quality);
                check(contact_quality_allows_engagement(&track) ==
                      (quality == FireControlQuality::Positional));
            }
            check(found);
        }
    }

    // Acceptance trace is server-only and does not manufacture evidence.
    {
        Simulation trace; miles::map = {};
        trace.trace_contact_pipeline = true;
        Entity blue{}, red{};
        blue.id = 1; blue.side = Side::Blue;
        red.id = 2; red.side = Side::Red;
        trace.entities = {blue, red};
        trace.tick(15.0);
        bool saw = false;
        for (const auto& line : trace.event_log)
            if (line.find("CONTACT TRACE [BLUE] target #2 fresh15s radar=0 esm=0") != std::string::npos)
                saw = true;
        check(saw);
        check(trace.events_for_side(Side::Blue).empty());
        check(trace.blue_contacts.empty());
    }

    // GR-014 Block 5 is read-only: building/publishing a plot snapshot must
    // never mutate simulation knowledge or tactical track state.
    SideContact publishOnly{};
    publishOnly.target_id = 999;
    publishOnly.public_handle = 12345;
    to_east(publishOnly.estimated_lon) = 12.5;
    to_north(publishOnly.estimated_lat) = -3.25;
    publishOnly.last_update_sec = 7.0;
    publishOnly.track_state_sec = 7.0;
    s.blue_contacts[publishOnly.target_id] = publishOnly;
    const SideContact beforePublish = s.blue_contacts.at(publishOnly.target_id);
    const double timeBeforePublish = s.sim_time;
    (void)s.build_snapshot(Side::Blue);
    (void)s.build_snapshot(Side::Blue);
    const auto& afterPublish = s.blue_contacts.at(publishOnly.target_id);
    check(s.sim_time == timeBeforePublish);
    check(east(afterPublish.estimated_lon) == east(beforePublish.estimated_lon));
    check(north(afterPublish.estimated_lat) == north(beforePublish.estimated_lat));
    check(afterPublish.last_update_sec == beforePublish.last_update_sec);
    check(afterPublish.track_state_sec == beforePublish.track_state_sec);
    check(afterPublish.kind == beforePublish.kind);

    // #13: a real-time tick is an ordered sequence, not immediate network
    // mutation. Use a synthetic moving observer and range boundary so this
    // test proves movement-before-observation without catalog dependencies.
    Simulation ordered; miles::map = {};
    Entity moving{};
    moving.id = 101;
    moving.side = Side::Blue;
    moving.max_speed_kts = 36.0;
    RadarSensorRuntime syntheticRadar{};
    syntheticRadar.surface_search = true;
    for (auto& range : syntheticRadar.surface_detection_nm) range = 1.0;
    moving.radars.push_back(syntheticRadar);
    Entity object{};
    object.id = 102;
    object.side = Side::Red;
    to_east(object.lon) = 1.005;
    ordered.entities.push_back(moving);
    ordered.entities.push_back(object);

    CommandPacket first{};
    first.controlled_id = moving.id;
    first.target_heading_deg = 180.0f;
    first.emcon_order = EmconModeOrder::Active;
    CommandPacket next = first;
    next.target_heading_deg = 90.0f;
    next.target_speed_kts = 36.0f;
    // Exercise the existing rejection path, not any weapon model: the order
    // refers to an unavailable contact and must be processed before detection.
    next.fire_missile = 1;
    next.target_contact_handle = 0;
    ordered.queue_command(Side::Blue, first);
    ordered.queue_command(Side::Blue, next);
    CommandPacket invalid = next;
    invalid.target_heading_deg = std::numeric_limits<float>::quiet_NaN();
    ordered.queue_command(Side::Blue, invalid);
    check(ordered.entities.front().heading_deg == 0.0);
    check(!ordered.entities.front().radar_active);
    ordered.tick(0.0);
    check(ordered.last_tick_phases.empty());
    check(ordered.last_contact_phases.empty());
    check(ordered.blue_contacts.empty());
    ordered.tick(1.0);
    const std::vector<TickPhase> expectedPhases{
        TickPhase::Clock, TickPhase::Orders, TickPhase::PlatformMovement,
        TickPhase::PlannedActions, TickPhase::DetectionAndContacts,
        TickPhase::ReactionActions, TickPhase::WeaponResolution
    };
    const std::vector<ContactProcessingPhase> expectedContactPhases{
        ContactProcessingPhase::DetectionAndEvidence,
        ContactProcessingPhase::IndividualPlatformKnowledge,
        ContactProcessingPhase::SideKnowledgeAndFusion,
        ContactProcessingPhase::TrackManagement
    };
    check(ordered.last_contact_phases == expectedContactPhases);
    check(ordered.last_tick_phases == expectedPhases);
    check(ordered.entities.front().heading_deg == 90.0);
    check(std::abs(east(ordered.entities.front().lon) - 0.01) < 1e-9);
    check(ordered.blue_contacts.count(object.id) == 1);
    check(ordered.blue_contacts.at(object.id).last_update_sec == 1.0);
    size_t rejected = ordered.event_log.size(), acquired = ordered.event_log.size();
    for (size_t i = 0; i < ordered.event_log.size(); ++i) {
        if (ordered.event_log[i].find("WEAPON RELEASE REJECTED: [BLUE] unavailable contact") != std::string::npos)
            rejected = i;
        if (ordered.event_log[i].find("ACQUIRED") != std::string::npos)
            acquired = i;
    }
    check(rejected < acquired && acquired < ordered.event_log.size());
    const size_t oldEventCount = ordered.event_log.size();
    ordered.tick(1.0);
    check(std::abs(east(ordered.entities.front().lon) - 0.02) < 1e-9);
    check(ordered.last_tick_phases == expectedPhases);
    check(ordered.last_contact_phases == expectedContactPhases);
    for (size_t i = oldEventCount; i < ordered.event_log.size(); ++i)
        check(ordered.event_log[i].find("WEAPON RELEASE REJECTED") == std::string::npos);

    // #7: commanded mode and actual emission are independent game state.
    {
        Simulation emcon; miles::map = {};
        Entity emitter{};
        emitter.id = 150;
        emitter.side = Side::Blue;
        emitter.emcon_mode = EmconMode::Intermittent;
        emitter.emcon_period_sec = 10.0;
        emitter.emcon_duration_sec = 3.0;
        emcon.entities.push_back(emitter);
        auto& unit = emcon.entities.front();
        CommandPacket order{};
        order.controlled_id = unit.id;
        auto stepOrder = [&](EmconModeOrder mode, double dt) {
            order.emcon_order = mode;
            emcon.queue_command(Side::Blue, order);
            emcon.tick(dt);
        };
        stepOrder(EmconModeOrder::Preserve, 6.0);
        check(!unit.radar_active && unit.emcon_mode == EmconMode::Intermittent);
        stepOrder(EmconModeOrder::Preserve, 1.0);
        check(unit.radar_active && unit.emcon_elapsed_sec == 7.0);
        stepOrder(EmconModeOrder::Intermittent, 1.0);
        check(unit.radar_active && unit.emcon_elapsed_sec == 8.0);
        stepOrder(EmconModeOrder::Preserve, 2.0);
        check(!unit.radar_active && unit.emcon_elapsed_sec == 10.0);
        stepOrder(EmconModeOrder::Active, 1.0);
        check(unit.radar_active && unit.emcon_mode == EmconMode::Active);
        stepOrder(EmconModeOrder::Preserve, 10.0);
        check(unit.radar_active);
        stepOrder(EmconModeOrder::Passive, 10.0);
        check(!unit.radar_active && unit.emcon_mode == EmconMode::Passive);
        stepOrder(EmconModeOrder::Intermittent, 1.0);
        check(!unit.radar_active && unit.emcon_elapsed_sec == 1.0);
        order.emcon_order = EmconModeOrder::Active;
        emcon.queue_command(Side::Red, order);
        order.emcon_order = static_cast<EmconModeOrder>(255);
        emcon.queue_command(Side::Blue, order);
        emcon.tick(6.0);
        check(unit.radar_active && unit.emcon_mode == EmconMode::Intermittent);
        unit.radar_damaged = true;
        unit.radar_active = false;
        stepOrder(EmconModeOrder::Preserve, 1.0);
        check(!unit.radar_active);
        stepOrder(EmconModeOrder::Active, 1.0);
        check(!unit.radar_active && unit.emcon_mode == EmconMode::Active);
        const auto damagedSnapshot = emcon.build_snapshot(Side::Blue);
        check(damagedSnapshot.track_count == 1);
        check(damagedSnapshot.tracks[0].radar_damaged == 1);
        check(damagedSnapshot.tracks[0].radar_active == 0);
        check(damagedSnapshot.tracks[0].radar_emcon == EmconMode::Active);
        stepOrder(EmconModeOrder::Intermittent, 8.0);
        check(!unit.radar_active && unit.emcon_mode == EmconMode::Intermittent);
    }

    // #7: generic observation cadence, capability gating, and independently
    // configured gameplay limits. No real equipment characteristics are used.
    Simulation scheduled; miles::map = {};
    Entity scanObserver{};
    scanObserver.id = 201;
    scanObserver.side = Side::Blue;
    // Platform EMCON is authoritative at the pre-detection phase. Command
    // Active explicitly; radar_active alone is only the current emission state.
    scanObserver.emcon_mode = EmconMode::Active;
    scanObserver.radar_active = true;
    RadarSensorRuntime scan{};
    scan.surface_search = true;
    scan.scan_interval_sec = 5.0;
    for (auto& value : scan.surface_detection_nm) value = 2.0;
    scanObserver.radars.push_back(scan);
    RadarSensorRuntime unrelated = scan;
    unrelated.sensor_id = 12;
    unrelated.surface_search = false;
    unrelated.air_search = true;
    for (auto& value : unrelated.surface_detection_nm) value = 100.0;
    scanObserver.radars.push_back(unrelated);
    Entity scanObject{};
    scanObject.id = 202;
    scanObject.side = Side::Red;
    to_east(scanObject.lon) = 3.0;
    scheduled.entities.push_back(scanObserver);
    scheduled.entities.push_back(scanObject);
    scheduled.tick(1.0);
    check(scheduled.blue_contacts.empty()); // Wrong-domain radar cannot acquire.
    to_east(scheduled.entities[1].lon) = 1.0;
    scheduled.tick(1.0);
    check(scheduled.blue_contacts.empty()); // Between scans.
    scheduled.tick(4.0);
    check(scheduled.blue_contacts.count(202) == 1);
    const auto& initialScan = scheduled.blue_contacts.at(202);
    check(initialScan.previous_radar_update_sec == 6.0);
    check(!initialScan.motion_known);
    check(initialScan.fcs_quality == FireControlQuality::BearingOnly);
    check(initialScan.affiliation == ContactAffiliation::Unknown);
    scheduled.tick(1.0);
    check(initialScan.previous_radar_update_sec == 6.0);
    check(initialScan.last_update_sec == 6.0);
    check(!initialScan.motion_known);
    scheduled.tick(4.0);
    check(initialScan.previous_radar_update_sec == 11.0);
    // One pair of noisy plots cannot resolve course and speed.
    check(!initialScan.motion_known);
    // The second continuous radar plot upgrades the initial bearing-only
    // detection to positional immediately; no 180-second wait is required.
    check(initialScan.radar_only_quality == FireControlQuality::Positional);
    check(initialScan.fcs_quality == FireControlQuality::Positional);
    // Exercise an actual EMCON interruption. radar_active is derived state
    // and must not be used as a surrogate command.
    scheduled.entities[0].emcon_mode = EmconMode::Passive;
    scheduled.entities[0].radar_active = false;
    scheduled.tick(1.0);
    check(initialScan.previous_radar_update_sec == 11.0);
    scheduled.entities[0].emcon_mode = EmconMode::Active;
    scheduled.entities[0].radar_active = true;
    scheduled.tick(1.0);
    // The radar returns between scan boundaries at 11 s and 16 s; reactivation
    // preserves its cadence rather than scanning immediately at 13 s.
    check(initialScan.previous_radar_update_sec == 11.0);
    scheduled.tick(3.0);
    check(initialScan.previous_radar_update_sec == 16.0);

    Simulation visibility; miles::map = {};
    visibility.game_radar_visibility_limit_nm = 0.5;
    visibility.entities.push_back(scanObserver);
    to_east(scanObject.lon) = 1.0;
    visibility.entities.push_back(scanObject);
    visibility.tick(1.0);
    check(visibility.blue_contacts.empty());
    visibility.game_radar_visibility_limit_nm = 10.0;
    visibility.game_radar_visibility_scale = 0.25;
    visibility.tick(5.0);
    check(visibility.blue_contacts.empty());
    visibility.game_radar_visibility_scale = 1.0;
    visibility.tick(5.0);
    check(visibility.blue_contacts.count(202) == 1);
    // A fire-control-only or unspecified-role sensor cannot initiate searches.
    Simulation directedOnly; miles::map = {};
    scanObserver.radars.clear();
    scan.surface_search = false;
    scanObserver.radars.push_back(scan);
    directedOnly.entities.push_back(scanObserver);
    directedOnly.entities.push_back(scanObject);
    directedOnly.tick(1.0);
    check(directedOnly.blue_contacts.empty());

    // Multiple radars on one platform make independent detection attempts.
    // Successful observations remain sensor-specific while the target still
    // owns exactly one fused side contact.
    Simulation multiRadar; miles::map = {};
    Entity multiRadarObserver = scanObserver;
    multiRadarObserver.id = 211;
    multiRadarObserver.radar_active = true;
    multiRadarObserver.radars.clear();
    RadarSensorRuntime surfaceA{};
    surfaceA.sensor_id = 31;
    surfaceA.surface_search = true;
    for (auto& value : surfaceA.surface_detection_nm) value = 20.0;
    RadarSensorRuntime surfaceB = surfaceA;
    surfaceB.sensor_id = 32;
    for (auto& value : surfaceB.surface_detection_nm) value = 10.0;
    multiRadarObserver.radars = {surfaceA, surfaceB};
    Entity multiRadarTarget = scanObject;
    multiRadarTarget.id = 212;
    to_east(multiRadarTarget.lon) = 2.0;
    multiRadar.entities = {multiRadarObserver, multiRadarTarget};
    multiRadar.tick(1.0);
    check(multiRadar.blue_contacts.size() == 1);
    const auto& multiRadarContact = multiRadar.blue_contacts.at(multiRadarTarget.id);
    check(multiRadarContact.radar_observations.size() == 2);
    check(multiRadarContact.radar_observations[0].sensor_id !=
          multiRadarContact.radar_observations[1].sensor_id);
    const auto& radarLocalCustody = multiRadar.platform_contacts.at(Side::Blue)
        .at(multiRadarObserver.id).at(multiRadarTarget.id);
    check(radarLocalCustody.radar_observations.size() == 2);
    check(radarLocalCustody.esm_observations.empty());
    check(game_radar_detection_probability(2.0, 20.0) >
          game_radar_detection_probability(2.0, 10.0));
    check(game_radar_detection_roll(212, 211, 31, 1.0) ==
          game_radar_detection_roll(212, 211, 31, 1.0));
    check(game_radar_detection_roll(212, 211, 31, 1.0) !=
          game_radar_detection_roll(212, 211, 32, 1.0));
    check(multiRadarContact.radar_sensor_tracks.size() == 2);
    check(multiRadarContact.uncertainty_major_nm < 0.25); // Independent co-timed measurements improve the fused estimate.
    check(game_radar_detection_probability(0.0, 20.0) == 1.0);
    check(game_radar_detection_probability(20.0, 20.0) == 0.75);
    check(game_radar_detection_probability(20.01, 20.0) == 0.0);
    check(game_radar_detection_probability(3.0, 4.0) * 0.5 <
          game_radar_detection_probability(3.0, 4.0));

    // One radar can be out of range while another succeeds on the same target. Reversing
    // iteration order must not change either sensor's independent result.
    Simulation partialSuccess; miles::map = {};
    Entity partialObserver = multiRadarObserver;
    RadarSensorRuntime marginalRadar = surfaceA;
    marginalRadar.sensor_id = 62;
    for (auto& value : marginalRadar.surface_detection_nm) value = 1.9;
    RadarSensorRuntime strongRadar = surfaceB;
    strongRadar.sensor_id = 61;
    for (auto& value : strongRadar.surface_detection_nm) value = 20.0;
    partialObserver.radars = {marginalRadar, strongRadar};
    Entity partialTarget = multiRadarTarget;
    partialTarget.id = 215;
    to_east(partialTarget.lon) = 2.0;
    partialSuccess.entities = {partialObserver, partialTarget};
    partialSuccess.tick(1.0);
    check(partialSuccess.blue_contacts.at(215).radar_observations.size() == 1);
    check(partialSuccess.blue_contacts.at(215).radar_observations.front().sensor_id == 61);
    Simulation reverseOrder; miles::map = {};
    std::reverse(partialObserver.radars.begin(), partialObserver.radars.end());
    reverseOrder.entities = {partialObserver, partialTarget};
    reverseOrder.tick(1.0);
    check(reverseOrder.blue_contacts.at(215).radar_observations.size() == 1);
    check(reverseOrder.blue_contacts.at(215).radar_observations.front().sensor_id == 61);

    // Statistical sanity check of the deterministic per-sensor roll. The
    // larger envelope must produce a higher observed detection fraction.
    int short_envelope_hits = 0, long_envelope_hits = 0;
    constexpr int RADAR_MONTE_CARLO_SAMPLES = 50000;
    for (uint32_t target_id = 1; target_id <= RADAR_MONTE_CARLO_SAMPLES; ++target_id) {
        const double roll = game_radar_detection_roll(target_id, 991, 77, 12.0);
        short_envelope_hits += roll < game_radar_detection_probability(5.0, 10.0);
        long_envelope_hits += roll < game_radar_detection_probability(5.0, 20.0);
    }
    check(long_envelope_hits > short_envelope_hits);
    check(std::abs(static_cast<double>(short_envelope_hits) / RADAR_MONTE_CARLO_SAMPLES - 0.9375) < 0.01);
    check(std::abs(static_cast<double>(long_envelope_hits) / RADAR_MONTE_CARLO_SAMPLES - 0.984375) < 0.01);

    // Independent scan cadences retain each sensor's own track history. When
    // one radar is removed, the other continues the same side-owned contact.
    Simulation staggeredRadars; miles::map = {};
    Entity staggeredObserver = multiRadarObserver;
    RadarSensorRuntime slowA = surfaceA;
    slowA.sensor_id = 41;
    slowA.scan_interval_sec = 2.0;
    RadarSensorRuntime slowB = surfaceB;
    slowB.sensor_id = 42;
    slowB.scan_interval_sec = 3.0;
    staggeredObserver.radars = {slowA, slowB};
    Entity staggeredTarget = multiRadarTarget;
    staggeredTarget.id = 213;
    to_east(staggeredTarget.lon) = 2.0;
    staggeredRadars.entities = {staggeredObserver, staggeredTarget};
    staggeredRadars.tick(1.0);
    to_east(staggeredRadars.entities[1].lon) += 0.02;
    staggeredRadars.tick(2.0);
    check(staggeredRadars.blue_contacts.at(213).radar_sensor_tracks.size() == 2);
    staggeredRadars.entities[0].radars.erase(staggeredRadars.entities[0].radars.begin());
    to_east(staggeredRadars.entities[1].lon) += 0.02;
    staggeredRadars.tick(1.0);
    check(staggeredRadars.blue_contacts.size() == 1);
    check(staggeredRadars.blue_contacts.at(213).radar_sensor_tracks.size() == 2);
    check(staggeredRadars.blue_contacts.at(213).previous_radar_sensor_id == 42);

    // Mixed search fits use only the matching domain envelope. A very long
    // surface-search envelope cannot leak into an air-search detection.
    Simulation mixedSearch; miles::map = {};
    Entity mixedObserver = multiRadarObserver;
    RadarSensorRuntime surfaceOnly = surfaceA;
    surfaceOnly.sensor_id = 51;
    for (auto& value : surfaceOnly.surface_detection_nm) value = 200.0;
    surfaceOnly.air_search = false;
    RadarSensorRuntime airOnly = surfaceA;
    airOnly.sensor_id = 52;
    airOnly.surface_search = false;
    airOnly.air_search = true;
    for (auto& value : airOnly.air_detection_nm) value = 20.0;
    mixedObserver.radars = {surfaceOnly, airOnly};
    Entity airTarget = multiRadarTarget;
    airTarget.id = 214;
    airTarget.contact_type = "air";
    airTarget.vertical.domain = OperatingDomain::Air;
    to_east(airTarget.lon) = 2.0;
    mixedSearch.entities = {mixedObserver, airTarget};
    mixedSearch.tick(1.0);
    check(mixedSearch.blue_contacts.count(214) == 1);
    check(mixedSearch.blue_contacts.at(214).radar_observations.size() == 1);
    check(mixedSearch.blue_contacts.at(214).radar_observations.front().sensor_id == 52);

    // GR-014 original Step 3: an airborne missile body is an ordinary radar
    // target. It is not a radar platform and does not need to radiate; the
    // sensor's air-search envelope, target signature, environment and normal
    // deterministic probability roll govern acquisition.
    Simulation missileBodyRadar; miles::map = {};
    Entity missileObserver = mixedObserver;
    missileObserver.id = 2160;
    missileObserver.emcon_mode = EmconMode::Active;
    missileObserver.radar_active = true;
    missileObserver.radars = {surfaceOnly, airOnly};
    Entity radarDetectedMissile{};
    radarDetectedMissile.id = 2161;
    radarDetectedMissile.side = Side::Red;
    radarDetectedMissile.alive = true;
    radarDetectedMissile.is_missile = true;
    radarDetectedMissile.contact_type = "unknown_missile";
    radarDetectedMissile.vertical.domain = OperatingDomain::Air;
    radarDetectedMissile.radar_signature = RadarSignature::VerySmall;
    to_east(radarDetectedMissile.lon) = 1.0;
    radarDetectedMissile.radar_active = false;
    radarDetectedMissile.missile_seeker_emitting = false;
    // Keep this synthetic contact alive through the complete tick so the
    // snapshot assertions exercise publication rather than entity removal.
    radarDetectedMissile.target_id = missileObserver.id;
    radarDetectedMissile.fuel_remaining_nm = 1.0;
    missileBodyRadar.entities = {missileObserver, radarDetectedMissile};
    missileBodyRadar.tick(1.0);
    check(missileBodyRadar.entities[1].alive);
    check(missileBodyRadar.blue_contacts.count(radarDetectedMissile.id) == 1);
    const auto& missileBodyContact =
        missileBodyRadar.blue_contacts.at(radarDetectedMissile.id);
    check(missileBodyContact.radar_observations.size() == 1);
    check(missileBodyContact.radar_observations.front().sensor_id == 52);
    check(std::abs(missileBodyContact.radar_observations.front().detection_probability -
        game_radar_detection_probability(1.0, 20.0)) < 1e-9);
    check(!missileBodyContact.classified);
    check(missileBodyContact.contact_type == "unknown");
    check(!missileBodyRadar.entities[1].radar_active);
    check(!missileBodyRadar.entities[1].missile_seeker_emitting);
    const auto missileBodySnapshot = missileBodyRadar.build_snapshot(Side::Blue);
    // The hostile track must be present in the observer's snapshot, but its
    // protocol identity must remain opaque and its hidden missile/aircraft
    // truth must not cross the side boundary.
    bool foundMissileBodyTrack = false;
    for (size_t i = 0; i < missileBodySnapshot.track_count; ++i) {
        const auto& track = missileBodySnapshot.tracks[i];
        if (track.side != Side::Neutral) continue;
        foundMissileBodyTrack = true;
        check(track.id != static_cast<uint64_t>(radarDetectedMissile.id));
        check(track.is_missile == 0);
        check(track.is_aircraft == 0);
        check(track.classified == 0);
        check(track.solution == ContactSolution::RadarTrack);
    }
    check(foundMissileBodyTrack);

    // A surface-search-only radar cannot borrow its larger surface envelope
    // to detect the airborne missile; the air-search radar above is the sole
    // contributor despite the surface sensor's 200 nm configured range.
    Simulation missileWrongDomain; miles::map = {};
    Entity wrongDomainObserver = missileObserver;
    wrongDomainObserver.radars = {surfaceOnly};
    missileWrongDomain.entities = {wrongDomainObserver, radarDetectedMissile};
    missileWrongDomain.tick(1.0);
    check(missileWrongDomain.blue_contacts.empty());

    Simulation multiTarget; miles::map = {};
    scanObserver.radars.clear();
    scan.surface_search = true;
    scanObserver.radars.push_back(scan);
    to_east(scanObject.lon) = 1.0;
    Entity secondObject = scanObject;
    secondObject.id = 203;
    to_north(secondObject.lat) = 0.5;
    multiTarget.entities.push_back(scanObserver);
    multiTarget.entities.push_back(scanObject);
    multiTarget.entities.push_back(secondObject);
    multiTarget.tick(1.0);
    check(multiTarget.blue_contacts.size() == 2); // Same due scan sees both.
    check(multiTarget.blue_contacts.at(202).last_update_sec == 1.0);
    check(multiTarget.blue_contacts.at(203).last_update_sec == 1.0);
    multiTarget.tick(20.0); // Coalesce skipped intervals: no historical observations.
    check(multiTarget.blue_contacts.at(202).last_update_sec == 21.0);
    check(multiTarget.entities.front().radars.front().next_scan_sec == 26.0);
    check(std::abs(multiTarget.blue_contacts.at(202).radar_observations.front().detection_roll -
          game_radar_detection_roll(202, 201, 0, 21.0)) < 1e-12);
    multiTarget.tick(1.0);
    check(multiTarget.blue_contacts.at(202).last_update_sec == 21.0);

    // Real-time tick jitter must not change a due scan's deterministic roll.
    // Both simulations observe the same scheduled boundary (6 s) even though
    // one processes it exactly at 6 s and the other on a 0.1 s-late tick.
    Simulation tickJitterExact, tickJitterLate; miles::map = {};
    Entity jitterObserver{};
    jitterObserver.id = 221;
    jitterObserver.side = Side::Blue;
    jitterObserver.emcon_mode = EmconMode::Active;
    jitterObserver.radar_active = true;
    RadarSensorRuntime jitterRadar{};
    jitterRadar.sensor_id = 71;
    jitterRadar.surface_search = true;
    jitterRadar.scan_interval_sec = 5.0;
    for (double& range : jitterRadar.surface_detection_nm) range = 10.0;
    jitterObserver.radars.push_back(jitterRadar);
    Entity jitterTarget{};
    jitterTarget.id = 222;
    jitterTarget.side = Side::Red;
    tickJitterExact.entities = {jitterObserver, jitterTarget};
    tickJitterLate.entities = {jitterObserver, jitterTarget};
    tickJitterExact.tick(1.0);
    tickJitterLate.tick(1.0);
    tickJitterExact.tick(5.0); // Scheduled scan boundary at 6 s.
    tickJitterLate.tick(4.9);
    check(tickJitterLate.blue_contacts.at(222).radar_observations.front().time_sec < 6.0);
    tickJitterLate.tick(0.2); // Actual processing time 6.1 s; boundary still 6 s.
    const auto& exactScan = tickJitterExact.blue_contacts.at(222).radar_observations.front();
    const auto& lateScan = tickJitterLate.blue_contacts.at(222).radar_observations.front();
    const double expectedBoundaryRoll = game_radar_detection_roll(222, 221, 71, 6.0);
    check(std::abs(exactScan.detection_roll - expectedBoundaryRoll) < 1e-12);
    check(std::abs(lateScan.detection_roll - expectedBoundaryRoll) < 1e-12);
    check(exactScan.detection_roll == lateScan.detection_roll);
    check(exactScan.measured_range_nm == lateScan.measured_range_nm);
    check(exactScan.measured_bearing_deg == lateScan.measured_bearing_deg);
    check(std::abs(exactScan.time_sec - 6.0) < 1e-9);
    check(std::abs(lateScan.time_sec - 6.1) < 1e-9);

    // GR-001 category parsing and override precedence are independent of
    // signature or hardware source values.
    const nlohmann::json gameAttrs = {{"game_horizon_category", "low"}, {"radar_signature", "large"}};
    check(resolve_game_horizon_category(gameAttrs, nlohmann::json::object()) == GameHorizonCategory::Low);
    check(resolve_game_horizon_category(gameAttrs, {{"game_horizon_category", "high"}}) == GameHorizonCategory::High);
    check(resolve_game_horizon_category({{"radar_signature", "small"}}, nlohmann::json::object()) ==
          GameHorizonCategory::Standard);
    bool badHorizonCategory = false, oldElevationRejected = false;
    try { (void)parse_game_horizon_category("invalid"); }
    catch (const std::runtime_error&) { badHorizonCategory = true; }
    try { (void)resolve_game_horizon_category(gameAttrs, {{"game_horizon_elevation", 1.0}}); }
    catch (const std::runtime_error&) { oldElevationRejected = true; }
    check(badHorizonCategory && oldElevationRejected);
    const auto horizonCatalogPath = std::filesystem::path(HARPOON_SOURCE_DIR) / "database" / "game_horizon_classes.json";
    GameHorizonCatalog catalog;
    catalog.load(horizonCatalogPath);
    std::ifstream horizonCatalogInput(horizonCatalogPath);
    nlohmann::json horizonCatalogJson;
    horizonCatalogInput >> horizonCatalogJson;
    check(catalog.height_m(GameHorizonCategory::Waterline) == 0.0);
    check(catalog.height_m(GameHorizonCategory::Low) == 9.0);
    check(catalog.height_m(GameHorizonCategory::Standard) == 16.0);
    check(catalog.height_m(GameHorizonCategory::High) == 25.0);
    for (const auto& entry : GAME_HORIZON_CLASSES) {
        check(parse_game_horizon_category(entry.name) == entry.category);
        check(catalog.height_m(entry.category) == horizonCatalogJson.at("heights_m").at(entry.name).get<double>());
    }
    check(catalog.height_m(GameHorizonCategory::PatrolCraft) == 9.0);
    check(catalog.height_m(GameHorizonCategory::Frigate) == 26.0);
    check(catalog.height_m(GameHorizonCategory::Cruiser) ==
          catalog.height_m(GameHorizonCategory::Destroyer));
    check(catalog.height_m(GameHorizonCategory::LargeContainerShip) == 36.0);
    check(catalog.height_m(GameHorizonCategory::Destroyer) == 30.0);
    check(catalog.height_m(GameHorizonCategory::Battleship) == 35.0);
    check(catalog.height_m(GameHorizonCategory::AmphibiousAssault) == 40.0);
    check(catalog.height_m(GameHorizonCategory::AircraftCarrier) == 46.0);
    auto rejectsCatalog = [&](const nlohmann::json& invalid) {
        try { catalog.assign(invalid); }
        catch (const std::exception&) { return true; }
        return false;
    };
    auto invalidCatalog = horizonCatalogJson;
    invalidCatalog["heights_m"].erase("frigate");
    check(rejectsCatalog(invalidCatalog));
    invalidCatalog = horizonCatalogJson;
    invalidCatalog["heights_m"]["frigate"] = -1;
    check(rejectsCatalog(invalidCatalog));
    invalidCatalog = horizonCatalogJson;
    invalidCatalog["heights_m"]["unknown"] = 10;
    check(rejectsCatalog(invalidCatalog));
    invalidCatalog = horizonCatalogJson;
    invalidCatalog["heights_m"]["frigate"] = "26";
    check(rejectsCatalog(invalidCatalog));
    invalidCatalog = horizonCatalogJson;
    invalidCatalog["heights_m"]["standard"] = 17;
    check(rejectsCatalog(invalidCatalog));
    check(catalog.height_m(GameHorizonCategory::Frigate) == 26.0);

    // Preserve the previous game contribution at each category while deriving
    // it from representative height rather than storing a separate multiplier.
    check(catalog.contribution(GameHorizonCategory::Low) == 0.75);
    check(catalog.contribution(GameHorizonCategory::Standard) == 1.0);
    check(catalog.contribution(GameHorizonCategory::High) == 1.25);
    check(catalog.contribution(GameHorizonCategory::Waterline) == 0.0);
    check(catalog.contribution(GameHorizonCategory::Low) <
          catalog.contribution(GameHorizonCategory::Standard));
    check(catalog.contribution(GameHorizonCategory::High) >
          catalog.contribution(GameHorizonCategory::Standard));

    // GR-014 stage 1: operating domain is separate from classification;
    // use synthetic game profiles and leave legacy unspecified altitude uncapped.
    check(parse_operating_domain("AIR") == OperatingDomain::Air);
    check(parse_operating_domain("SURFACE") == OperatingDomain::Surface);
    check(parse_operating_domain("PERISCOPE") == OperatingDomain::Periscope);
    check(parse_operating_domain("SUBMERGED") == OperatingDomain::Submerged);
    bool invalidDomainRejected = false;
    try { (void)parse_operating_domain("invalid"); }
    catch (const std::runtime_error&) { invalidDomainRejected = true; }
    check(invalidDomainRejected);
    check(catalog.height_m(GameHorizonCategory::VeryLow) > 0);
    check(catalog.height_m(GameHorizonCategory::VeryLow) < catalog.height_m(GameHorizonCategory::Low));
    GameVerticalState surfaceVertical, airVertical, periscopeVertical, submergedVertical;
    airVertical.domain = OperatingDomain::Air;
    periscopeVertical.domain = OperatingDomain::Periscope;
    submergedVertical.domain = OperatingDomain::Submerged;
    auto path = [&](const GameVerticalState& a, const GameVerticalState& b, double scale = 1.0) {
        return GameSensorEnvironment::evaluate_horizon(a, GameHorizonCategory::Standard,
            b, GameHorizonCategory::Standard, catalog, scale);
    };
    check(path(surfaceVertical, surfaceVertical).applicable);
    check(path(surfaceVertical, surfaceVertical).limit_nm == 2.0);
    check(!path(surfaceVertical, submergedVertical).applicable);
    check(!path(submergedVertical, surfaceVertical, 0.0).applicable);
    check(!path(submergedVertical, submergedVertical).applicable);
    check(!path(periscopeVertical, surfaceVertical).applicable);
    check(!path(surfaceVertical, periscopeVertical).applicable);
    periscopeVertical.em_mast_deployed = true;
    check(path(periscopeVertical, surfaceVertical).applicable);
    check(path(surfaceVertical, periscopeVertical).near_surface_pair);
    check(path(periscopeVertical, surfaceVertical).limit_nm ==
          path(surfaceVertical, periscopeVertical).limit_nm);
    check(path(surfaceVertical, periscopeVertical).limit_nm ==
          1.0 + catalog.contribution(GameHorizonCategory::VeryLow));
    check(std::isinf(path(surfaceVertical, airVertical).limit_nm));
    check(!path(surfaceVertical, airVertical).near_surface_pair);
    airVertical.altitude_m = GAME_HORIZON_REFERENCE_HEIGHT_M;
    check(path(surfaceVertical, airVertical).limit_nm == 2.0);
    check(path(airVertical, surfaceVertical).limit_nm == 2.0);
    check(std::isinf(path(surfaceVertical, airVertical, 0.0).limit_nm));
    check(!path(airVertical, submergedVertical).applicable);
    check(!path(submergedVertical, periscopeVertical).applicable);
    Entity testMast{};
    testMast.radar_active = true;
    testMast.vertical = submergedVertical;
    check(!testMast.has_current_radar_emission());
    testMast.vertical = periscopeVertical;
    check(testMast.has_current_radar_emission());
    testMast.vertical.em_mast_deployed = false;
    check(!testMast.has_current_radar_emission());

    // #7: categorical surface horizon. Use only synthetic game categories,
    // not equipment measurements. Detection must still obey scan cadence.
    Simulation horizon; miles::map = {};
    horizon.game_surface_horizon_scale_nm = 1.0;
    Entity horizonObserver = scanObserver;
    horizonObserver.game_horizon_category = GameHorizonCategory::Standard;
    for (auto& value : horizonObserver.radars.front().surface_detection_nm) value = 10.0;
    Entity horizonObject = scanObject;
    horizonObject.game_horizon_category = GameHorizonCategory::Standard;
    to_east(horizonObject.lon) = 2.1;
    horizon.entities.push_back(horizonObserver);
    horizon.entities.push_back(horizonObject);
    horizon.tick(1.0);
    check(horizon.blue_contacts.empty());
    to_east(horizon.entities[1].lon) = 2.0; // Exactly at the synthetic boundary.
    horizon.tick(1.0);
    check(horizon.blue_contacts.empty());
    horizon.tick(4.0);
    check(horizon.blue_contacts.count(horizonObject.id) == 1);
    const auto horizonHandle = horizon.blue_contacts.at(horizonObject.id).public_handle;
    to_east(horizon.entities[1].lon) = 2.1;
    horizon.tick(5.0);
    check(horizon.blue_contacts.at(horizonObject.id).last_update_sec == 6.0);
    // Both game categories contribute; the other gates still apply.
    horizon.entities[1].game_horizon_category = GameHorizonCategory::High;
    horizon.tick(5.0);
    check(horizon.blue_contacts.at(horizonObject.id).last_update_sec == 16.0);
    horizon.entities[1].game_horizon_category = GameHorizonCategory::Standard;
    horizon.entities[0].game_horizon_category = GameHorizonCategory::High;
    horizon.tick(5.0);
    check(horizon.blue_contacts.at(horizonObject.id).last_update_sec == 21.0);
    horizon.game_radar_visibility_limit_nm = 1.0;
    horizon.tick(5.0);
    check(horizon.blue_contacts.at(horizonObject.id).last_update_sec == 21.0);
    horizon.game_radar_visibility_limit_nm = 10.0;
    horizon.entities[0].game_horizon_category = GameHorizonCategory::Waterline;
    horizon.entities[1].game_horizon_category = GameHorizonCategory::Waterline;
    horizon.tick(5.0);
    check(horizon.blue_contacts.at(horizonObject.id).last_update_sec == 21.0);
    horizon.game_surface_horizon_scale_nm = 0.0; // Legacy scenario opt-out.
    horizon.tick(5.0);
    check(horizon.blue_contacts.at(horizonObject.id).last_update_sec == 36.0);
    check(horizon.blue_contacts.at(horizonObject.id).public_handle == horizonHandle);

    // Runtime gating uses operating state, not contact_type. A submerged
    // synthetic target cannot produce fresh electromagnetic observations.
    Simulation verticalGate; miles::map = {};
    Entity verticalObserver = scanObserver;
    Entity verticalTarget = scanObject;
    to_east(verticalTarget.lon) = 1.0;
    verticalTarget.vertical.domain = OperatingDomain::Submerged;
    verticalGate.entities = {verticalObserver, verticalTarget};
    verticalGate.tick(1.0);
    check(verticalGate.blue_contacts.empty());
    verticalGate.entities[1].vertical.domain = OperatingDomain::Periscope;
    verticalGate.entities[1].vertical.em_mast_deployed = false;
    verticalGate.tick(5.0);
    check(verticalGate.blue_contacts.empty());
    verticalGate.entities[1].vertical.em_mast_deployed = true;
    verticalGate.entities[1].vertical.mast_exposed_sec = 180.0; // Up for a whole Tactical Turn.
    verticalGate.tick(5.0);
    check(verticalGate.blue_contacts.count(verticalTarget.id) == 1);

    // A legacy airborne entity without a scenario altitude keeps its old
    // search envelope until an explicit altitude is available.
    Simulation horizonAir; miles::map = {};
    horizonAir.game_surface_horizon_scale_nm = 1.0;
    horizonObserver.radars.front().surface_search = false;
    horizonObserver.radars.front().air_search = true;
    for (auto& value : horizonObserver.radars.front().air_detection_nm) value = 10.0;
    horizonObject.contact_type = "air";
    horizonObject.vertical.domain = OperatingDomain::Air;
    to_east(horizonObject.lon) = 3.0;
    horizonAir.entities.push_back(horizonObserver);
    horizonAir.entities.push_back(horizonObject);
    horizonAir.tick(1.0);
    check(horizonAir.blue_contacts.count(horizonObject.id) == 1);

    // GR-004: fictional weather and map screens independently restrict
    // observations, without changing the sensor schedule or contact lifetime.
    const nlohmann::json screenJson = {
        {"min_longitude", miles::at(1.0, 0.0).lon}, {"max_longitude", miles::at(2.0, 0.0).lon},
        {"min_latitude", miles::at(0.0, -1.0).lat}, {"max_latitude", miles::at(0.0, 1.0).lat},
        {"radar_scale", 0.0}, {"esm_scale", 0.0}
    };
    auto environmentConfigFor = [&](const char* rain, const nlohmann::json& screens) {
        return nlohmann::json{{"rain", rain}, {"terrain_screens", screens}};
    };
    auto screens = nlohmann::json::array({screenJson});
    const std::vector<std::string> rainNames{"none", "light", "moderate", "heavy", "torrential"};
    for (const auto& expected : rainNames) {
        const auto condition = GameSensorEnvironment::parse({{"rain", expected}});
        check(condition.rain == expected);
    }
    const auto screened = GameSensorEnvironment::parse(environmentConfigFor("none", screens));
    check(screened.terrain_factors(miles::at(0, 0), miles::at(3, 0), true).radar == 0.0);
    check(screened.terrain_factors(miles::at(3, 0), miles::at(0, 0), true).esm == 0.0);
    check(screened.terrain_factors(miles::at(0, 1), miles::at(3, 1), true).radar == 0.0); // Inclusive edge.
    check(screened.terrain_factors(miles::at(0, 2), miles::at(3, 2), true).radar == 1.0);
    check(screened.terrain_factors(miles::at(0, 0), miles::at(3, 0), false).radar == 1.0);
    auto partial = screenJson;
    partial["radar_scale"] = 0.5;
    partial["esm_scale"] = 0.8;
    const auto overlapping = GameSensorEnvironment::parse(
        environmentConfigFor("light", nlohmann::json::array({partial, partial})));
    check(overlapping.terrain_factors(miles::at(0, 0), miles::at(3, 0), true).radar == 0.5);

    // A partial terrain screen reduces the eligible envelope; clearing that
    // path restores the radar's opportunity without changing its scan model.
    Simulation terrainEligibility; miles::map = {};
    Entity terrainObserver{};
    terrainObserver.id = 411;
    terrainObserver.side = Side::Blue;
    terrainObserver.emcon_mode = EmconMode::Active;
    terrainObserver.radar_active = true;
    RadarSensorRuntime terrainRadar{};
    terrainRadar.sensor_id = 2;
    terrainRadar.surface_search = true;
    for (auto& value : terrainRadar.surface_detection_nm) value = 4.0;
    terrainObserver.radars.push_back(terrainRadar);
    Entity terrainTarget{};
    terrainTarget.id = 412;
    terrainTarget.side = Side::Red;
    to_east(terrainTarget.lon) = 3.0;
    terrainEligibility.entities = {terrainObserver, terrainTarget};
    auto partialTerrainScreen = screenJson;
    partialTerrainScreen["radar_scale"] = 0.5;
    partialTerrainScreen["esm_scale"] = 1.0;
    terrainEligibility.game_sensor_environment = GameSensorEnvironment::parse(
        environmentConfigFor("none", nlohmann::json::array({partialTerrainScreen})));
    terrainEligibility.tick(1.0);
    check(terrainEligibility.blue_contacts.empty()); // 3 nm target is beyond the terrain-reduced 2 nm envelope.
    partialTerrainScreen["radar_scale"] = 1.0;
    terrainEligibility.game_sensor_environment = GameSensorEnvironment::parse(
        environmentConfigFor("none", nlohmann::json::array({partialTerrainScreen})));
    terrainEligibility.tick(1.0);
    check(terrainEligibility.blue_contacts.count(412) == 1);

    auto rejectsEnvironment = [](const nlohmann::json& invalid) {
        try { (void)GameSensorEnvironment::parse(invalid); }
        catch (const std::exception&) { return true; }
        return false;
    };
    check(rejectsEnvironment(environmentConfigFor("typo", screens)));
    auto badScreen = screenJson;
    badScreen["esm_scale"] = 1.1;
    check(rejectsEnvironment(environmentConfigFor("none", nlohmann::json::array({badScreen}))));
    badScreen = screenJson;
    badScreen["max_longitude"] = 0;
    check(rejectsEnvironment(environmentConfigFor("none", nlohmann::json::array({badScreen}))));
    check(rejectsEnvironment(environmentConfigFor("none", nlohmann::json::object())));

    // ESM reception is independent of the receiving ship's own radar mode.
    // A passive receiver can detect an emitting target; it cannot detect one
    // after that target stops transmitting.
    {
        Simulation passiveReceiver; miles::map = {};
        Entity receiver{};
        receiver.id = 399;
        receiver.side = Side::Blue;
        receiver.emcon_mode = EmconMode::Passive;
        receiver.radar_active = false;
        receiver.esm_range_nm = 5.0;
        receiver.esm_error_deg = 1.0;
        Entity emitter{};
        emitter.id = 400;
        emitter.side = Side::Red;
        to_east(emitter.lon) = 2.0;
        emitter.emcon_mode = EmconMode::Active;
        emitter.radar_active = true;
        passiveReceiver.entities.push_back(receiver);
        passiveReceiver.entities.push_back(emitter);
        passiveReceiver.tick(1.0);
        check(passiveReceiver.blue_contacts.count(emitter.id) == 1);
        check(passiveReceiver.blue_contacts.at(emitter.id).kind == ContactKind::EsmLob);
        passiveReceiver.entities[1].emcon_mode = EmconMode::Passive;
        passiveReceiver.entities[1].radar_active = false;
        passiveReceiver.tick(1.0);
        check(passiveReceiver.blue_contacts.at(emitter.id).esm_live_bearing_count == 0);
    }

    Simulation gameWeather; miles::map = {};
    Entity weatherObserver{};
    weatherObserver.id = 401;
    weatherObserver.side = Side::Blue;
    weatherObserver.emcon_mode = EmconMode::Active;
    weatherObserver.radar_active = true;
    weatherObserver.esm_range_nm = 4;
    RadarSensorRuntime weatherRadar{};
    weatherRadar.surface_search = true;
    weatherRadar.air_search = true;
    weatherRadar.sensor_id = 2;
    weatherRadar.generation = 1; // Heavy rain cuts this set to 35% of its range.
    for (auto& value : weatherRadar.surface_detection_nm) value = 4;
    for (auto& value : weatherRadar.air_detection_nm) value = 4;
    weatherObserver.radars.push_back(weatherRadar);
    Entity weatherTarget{};
    weatherTarget.id = 402;
    weatherTarget.side = Side::Red;
    to_east(weatherTarget.lon) = 3;
    weatherTarget.emcon_mode = EmconMode::Active;
    weatherTarget.radar_active = true;
    gameWeather.entities.push_back(weatherObserver);
    gameWeather.entities.push_back(weatherTarget);

    Simulation heavyRain; miles::map = {};
    heavyRain.entities = gameWeather.entities;
    heavyRain.game_sensor_environment = GameSensorEnvironment::parse({{"rain", "heavy"}});
    heavyRain.tick(1.0);
    check(!heavyRain.blue_contacts.count(402) ||
          heavyRain.blue_contacts.at(402).radar_observations.empty());

    // A third-generation radar resists the same rain completely.
    Simulation rainDegradedButDetected; miles::map = {};
    Entity rainObserver = weatherObserver;
    rainObserver.radars.front().generation = 3;
    rainDegradedButDetected.entities = {rainObserver, weatherTarget};
    rainDegradedButDetected.game_sensor_environment =
        GameSensorEnvironment::parse({{"rain", "heavy"}});
    rainDegradedButDetected.tick(1.0);
    check(rainDegradedButDetected.blue_contacts.at(402).radar_observations.size() == 1);

    const auto weatherSnapshot = heavyRain.build_snapshot(Side::Blue);
    check(weatherSnapshot.track_count >= 1);
    check(std::abs(weatherSnapshot.tracks[0].esm_range_nm - 4.0) < 1e-5);
    check(weatherSnapshot.tracks[0].surface_radar_range_nm[0] < 4.0); // GR-023: rain shortens the ring too.
    gameWeather.game_sensor_environment = screened;
    gameWeather.tick(1.0);
    check(gameWeather.blue_contacts.empty());
    auto radarOnlyScreen = screenJson;
    radarOnlyScreen["esm_scale"] = 1.0;
    gameWeather.game_sensor_environment = GameSensorEnvironment::parse(
        environmentConfigFor("none", nlohmann::json::array({radarOnlyScreen})));
    gameWeather.tick(1.0);
    check(gameWeather.blue_contacts.at(402).kind == ContactKind::EsmLob);
    check(gameWeather.blue_contacts.at(402).esm_live_bearing_count == 1);
    const auto weatherHandle = gameWeather.blue_contacts.at(402).public_handle;
    auto esmOnlyScreen = screenJson;
    esmOnlyScreen["radar_scale"] = 1.0;
    gameWeather.game_sensor_environment = GameSensorEnvironment::parse(
        environmentConfigFor("none", nlohmann::json::array({esmOnlyScreen})));
    gameWeather.tick(1.0);
    check(gameWeather.blue_contacts.at(402).kind == ContactKind::ActiveRadar);
    check(gameWeather.blue_contacts.at(402).esm_live_bearing_count == 0);
    check(gameWeather.blue_contacts.at(402).public_handle == weatherHandle);
    const auto weatherRadarAge = gameWeather.blue_contacts.at(402).previous_radar_update_sec;
    gameWeather.game_sensor_environment = screened;
    gameWeather.tick(1.0);
    check(gameWeather.blue_contacts.at(402).previous_radar_update_sec == weatherRadarAge);
    check(gameWeather.blue_contacts.at(402).esm_live_bearing_count == 0);
    // The surface-only screen must not become an implicit air-altitude model.
    gameWeather.entities[1].contact_type = "air";
    gameWeather.entities[1].vertical.domain = OperatingDomain::Air;
    gameWeather.tick(1.0);
    check(gameWeather.blue_contacts.at(402).previous_radar_update_sec > weatherRadarAge);

    // Scenario loading is data-driven. Tests must not require particular
    // coordinates, affiliations, platform names, force counts, or doctrine
    // from the repository's default scenario.
    Simulation scenario; miles::map = {};
    if (!miles::load(scenario, HARPOON_TEST_DATABASE, std::filesystem::path(HARPOON_SOURCE_DIR)))
        std::fprintf(stderr, "scenario load error: %s\n", scenario.load_error.c_str());
    check(!scenario.load_error.size());
    check(!scenario.entities.empty());
    const auto petrov = std::find_if(scenario.entities.begin(), scenario.entities.end(),
        [](const Entity& entity) { return entity.id == 3; });
    check(petrov != scenario.entities.end());
    check(std::string(petrov->weapon_name).find("SS-N-14 Silex") != std::string::npos);
    check(petrov->weapon_speed_kts == 560.0);
    check(std::any_of(petrov->weapon_inventory.begin(), petrov->weapon_inventory.end(),
        [](const WeaponInventoryItem& item) {
            return item.category == WeaponInventoryCategory::Missile &&
                   item.name.find("Silex") != std::string::npos;
        }));
    check(scenario.game_horizon_catalog.height_m(GameHorizonCategory::Frigate) == 26.0);
    check(scenario.game_horizon_catalog.height_m(GameHorizonCategory::Cruiser) == 30.0);
    // Verify scenario-owned settings reach the runtime without catalog data.
    std::ifstream scenarioInput(HARPOON_TEST_DATABASE);
    nlohmann::json scenarioConfig;
    scenarioInput >> scenarioConfig;
    scenario_units::adapt_scenario(scenarioConfig);
    const auto environmentConfig = scenarioConfig.value("environment", nlohmann::json::object());
    const auto expectedEnvironment = GameSensorEnvironment::parse(
        environmentConfig.value("game_sensor_environment", nlohmann::json::object()));
    check(scenario.game_sensor_environment.rain == expectedEnvironment.rain);
    check(scenario.game_sensor_environment.rain == expectedEnvironment.rain);
    bool sawWeatherDiagnostic = false;
    for (const auto& event : scenario.event_log)
        if (event.find("ENVIRONMENT: scenario-wide game rain=" +
                       expectedEnvironment.rain) != std::string::npos)
            sawWeatherDiagnostic = true;
    check(sawWeatherDiagnostic);
    const auto scale = environmentConfig.find("game_surface_horizon_scale_nm");
    check(scenario.game_surface_horizon_scale_nm ==
          (scale == environmentConfig.end() || scale->is_null() ? 0.0 : scale->get<double>()));

    Simulation categoryFixture; miles::map = {};
    const auto projectRoot = std::filesystem::path(HARPOON_SOURCE_DIR);
    // GR-013 Step 2: target acoustic properties load independently of
    // sonar ranges; unknown anechoic fit remains explicitly unknown.
    Simulation sonarAcoustic; miles::map = {};
    const bool sonarScenarioLoaded = miles::load(sonarAcoustic, (projectRoot / "tests" / "scenarios" / "twoship_sonar.json").string().c_str());
    if (!sonarScenarioLoaded) std::fprintf(stderr, "sonar scenario load error: %s\n", sonarAcoustic.load_error.c_str());
    check(sonarScenarioLoaded);
    check(sonarAcoustic.entities.size() == 2);
    const Entity* krivakAcoustic = nullptr;
    const Entity* victorAcoustic = nullptr;
    for (const auto& entity : sonarAcoustic.entities) {
        if (entity.platform_source_id == 664) krivakAcoustic = &entity;
        if (entity.platform_source_id == 130) victorAcoustic = &entity;
    }
    check(krivakAcoustic && victorAcoustic);
    // Positive sonar catalog-to-runtime coverage belongs to the fixture
    // with a declared sonar fit, rather than to the changed Slava record.
    const SonarSensorRuntime* catalogHullSonar = nullptr;
    for (const auto& sonar : krivakAcoustic->sonars)
        if (sonar.sensor_id == 1363) catalogHullSonar = &sonar;
    check(catalogHullSonar != nullptr);
    check(catalogHullSonar->active_capable && catalogHullSonar->passive_capable);
    check(catalogHullSonar->array_type == SonarArrayType::Hull);
    std::ifstream hullSonarInput(projectRoot / "database" / "sensors" / "mg_332_titan_2t.json");
    nlohmann::json hullSonarRecord;
    hullSonarInput >> hullSonarRecord;
    const auto& declaredSonar = hullSonarRecord.at("game_attributes").at("sonar");
    check(catalogHullSonar->active_range_nm == declaredSonar.at("active_range_nm").get<double>());
    check(catalogHullSonar->passive_range_nm == declaredSonar.at("passive_range_nm").at("MF").get<double>());
    check(catalogHullSonar->generation == 3 && catalogHullSonar->band == AcousticBand::MF);
    check(catalogHullSonar->mounting == game_sonar::Mounting::Bow);
    const auto sonarCatalogSnapshot = sonarAcoustic.build_snapshot(krivakAcoustic->side);
    bool foundSonarTrack = false;
    for (size_t i = 0; i < sonarCatalogSnapshot.track_count; ++i) {
        const auto& track = sonarCatalogSnapshot.tracks[i];
        if (track.id != krivakAcoustic->id) continue;
        check(std::abs(track.active_sonar_range_nm -
                       static_cast<float>(krivakAcoustic->active_sonar_range_nm)) < 1e-5f);
        foundSonarTrack = true;
    }
    check(foundSonarTrack);

    check(krivakAcoustic->vertical.domain == OperatingDomain::Surface);
    check(victorAcoustic->vertical.domain == OperatingDomain::Submerged);
    check(!victorAcoustic->vertical.em_mast_deployed);
    check(!victorAcoustic->has_current_radar_emission());
    check(krivakAcoustic->passive_acoustic_noise_class == PassiveAcousticNoiseClass::Noisy);
    check(krivakAcoustic->active_acoustic_target_strength_class == ActiveAcousticTargetStrengthClass::Small);
    check(krivakAcoustic->acoustic_propulsion_type == AcousticPropulsionType::GasTurbine);
    check(krivakAcoustic->acoustic_data_quality == AcousticDataQuality::Estimated);
    check(!krivakAcoustic->anechoic_coating_known);
    check(victorAcoustic->passive_acoustic_noise_class == PassiveAcousticNoiseClass::Quiet);
    check(victorAcoustic->active_acoustic_target_strength_class == ActiveAcousticTargetStrengthClass::Medium);
    check(victorAcoustic->acoustic_propulsion_type == AcousticPropulsionType::Nuclear);
    check(victorAcoustic->anechoic_coating_known && victorAcoustic->anechoic_coating);
    check(harpoon_v_passive_noise_modifier(PassiveAcousticNoiseClass::VeryQuiet) == -3);
    check(harpoon_v_passive_noise_modifier(PassiveAcousticNoiseClass::Noisy) == 3);
    check(harpoon_v_active_target_strength_modifier(ActiveAcousticTargetStrengthClass::Large) == 3);
    check(harpoon_v_active_target_strength_modifier(ActiveAcousticTargetStrengthClass::VerySmall) == -1);
    check(harpoon_v_passive_noise_modifier(PassiveAcousticNoiseClass::Unknown) == 127);
    check(harpoon_v_active_target_strength_modifier(ActiveAcousticTargetStrengthClass::Unknown) == 127);

    // GR-013 Step 5: active transmission and echo are separate from passive sonar.
    {
        Simulation activeSonar; miles::map = {};
        Entity listener{};
        listener.id = 8891; listener.side = Side::Blue; listener.contact_type = "surface";
        SonarSensorRuntime array{};
        array.sensor_id = 889; array.active_capable = true; array.active_range_nm = 10.0;
        array.surface_search = true; array.scan_interval_sec = 5.0; array.bearing_error_deg = 0.5;
        array.operating_mode = EmconMode::Active; array.active_emitting = true; listener.sonars = {array};
        Entity target{};
        target.id = 8892; target.side = Side::Red; target.contact_type = "surface";
        target.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Large;
        to_north(target.lat) = 1.0;
        activeSonar.entities = {listener, target}; activeSonar.tick(1.0);
        check(activeSonar.active_sonar_emissions.size() == 1);
        check(activeSonar.active_sonar_emissions.front().emitter_id == listener.id);
        check(activeSonar.active_sonar_emissions.front().transmitter_sensor_id == array.sensor_id);
        check(activeSonar.blue_contacts.count(target.id) == 1);
        const auto& echo = activeSonar.blue_contacts.at(target.id);
        check(echo.kind == ContactKind::ActiveSonarEcho);
        check(echo.fcs_quality == FireControlQuality::Positional);
        check(echo.active_sonar_observations.size() == 1);
        check(echo.active_sonar_observations.front().kind == SonarObservationKind::ActiveEcho);
        check(echo.last_evidence_sec == activeSonar.sim_time);
        check(echo.active_sonar_observations.front().measured_range_nm > 0.0);
        const auto& localEcho = activeSonar.platform_contacts.at(Side::Blue).at(listener.id).at(target.id);
        check(localEcho.active_sonar_observations.size() == 1);
        check(localEcho.sonar_observations.empty());
        check(localEcho.created_sec == activeSonar.sim_time && localEcho.last_evidence_sec == activeSonar.sim_time);
        Entity unknown = target; unknown.id = 8893;
        unknown.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Unknown;
        Simulation noStrength; miles::map = {}; noStrength.entities = {listener, unknown}; noStrength.tick(1.0);
        check(noStrength.blue_contacts.count(unknown.id) == 0);
    }

    // GR-013 Step 3: each passive sonar independently evaluates target noise,
    // creates its own bearing observation, and contributes to one side contact.
    {
        Simulation passiveSonar; miles::map = {};
        Entity listener{};
        listener.id = 8801;
        listener.side = Side::Blue;
        SonarSensorRuntime sonarA{};
        sonarA.sensor_id = 887;
        sonarA.passive_capable = true;
        sonarA.passive_range_nm = 20.0;
        sonarA.surface_search = true;
        sonarA.bearing_error_deg = 1.0;
        sonarA.scan_interval_sec = 5.0;
        SonarSensorRuntime sonarB = sonarA;
        sonarB.sensor_id = 882;
        sonarB.passive_range_nm = 15.0;
        sonarB.scan_interval_sec = 10.0;
        listener.sonars = {sonarA, sonarB};
        Entity noisyTarget{};
        noisyTarget.id = 8802;
        noisyTarget.side = Side::Red;
        noisyTarget.contact_type = "surface";
        noisyTarget.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Noisy;
        noisyTarget.acoustic_data_quality = AcousticDataQuality::Estimated;
        noisyTarget.speed_kts = 10.0;
        to_east(noisyTarget.lon) = 5.0;
        passiveSonar.entities = {listener, noisyTarget};
        passiveSonar.tick(1.0);
        check(passiveSonar.blue_contacts.count(noisyTarget.id) == 1);
        const auto& sonarContact = passiveSonar.blue_contacts.at(noisyTarget.id);
        check(sonarContact.kind == ContactKind::SonarBearing);
        check(sonarContact.fcs_quality == FireControlQuality::BearingOnly);
        check(sonarContact.sonar_observations.size() == 2);
        check(sonarContact.radar_observations.empty());
        check(sonarContact.esm_bearing_count == 0);
        const auto& sonarCustody = passiveSonar.platform_contacts.at(Side::Blue)
            .at(listener.id).at(noisyTarget.id);
        check(sonarCustody.sonar_observations.size() == 2);
        check(sonarCustody.esm_observations.empty());
        check(sonarContact.motion_known == false);
        check(east(passiveSonar.blue_contacts.at(noisyTarget.id).estimated_lon) != east(noisyTarget.lon));

        // The slower array is not rescanned before its own cadence is due.
        passiveSonar.tick(4.0);
        check(passiveSonar.blue_contacts.at(noisyTarget.id).sonar_observations.size() == 2);

        Entity unknownTarget = noisyTarget;
        unknownTarget.id = 8803;
        unknownTarget.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Unknown;
        Simulation unknownSignature; miles::map = {};
        unknownSignature.entities = {listener, unknownTarget};
        unknownSignature.tick(1.0);
        check(unknownSignature.blue_contacts.count(unknownTarget.id) == 0);

        check(game_sonar_detection_roll(8802, 8801, 881, 1.0) ==
              game_sonar_detection_roll(8802, 8801, 881, 1.0));
        check(game_sonar_detection_roll(8802, 8801, 881, 1.0) !=
              game_sonar_detection_roll(8802, 8801, 882, 1.0));
    }

    // GR-013: acoustic sensors only engage surface/subsurface targets. Air
    // targets (aircraft and missiles) are never passive-sonar noise sources
    // or active-echo targets, even when the array declares surface_search.
    {
        Simulation acousticAir; miles::map = {};
        Entity listener{};
        listener.id = 8801;
        listener.side = Side::Blue;
        SonarSensorRuntime sonar{};
        sonar.sensor_id = 883;
        sonar.passive_capable = true;
        sonar.active_capable = true;
        sonar.passive_range_nm = 20.0;
        sonar.active_range_nm = 20.0;
        sonar.surface_search = true;
        sonar.submarine_search = true;
        sonar.active_emitting = true;
        sonar.operating_mode = EmconMode::Active;
        listener.sonars = {sonar};
        Entity aircraft{};
        aircraft.id = 8804;
        aircraft.side = Side::Red;
        aircraft.contact_type = "air";
        aircraft.vertical.domain = OperatingDomain::Air;
        aircraft.vertical.altitude_m = 1000.0;
        to_east(aircraft.lon) = 5.0;
        aircraft.speed_kts = 300.0;
        aircraft.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Loud;
        aircraft.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Large;
        acousticAir.entities = {listener, aircraft};
        acousticAir.tick(1.0);
        check(acousticAir.blue_contacts.count(aircraft.id) == 0);

        sonar.scan_due = true;
        sonar.active_scan_due = true;
        const GameDetectionEnvironment airEnvironment{OperatingDomain::Surface,
            OperatingDomain::Air, true, 1.0, 1.0, 100.0};
        const auto airPair = game_sensor_availability::evaluate_pair(airEnvironment, false);
        check(!sonar_sensor::passive_due(airPair, sonar) && !sonar_sensor::active_due(airPair, sonar));
        const GameDetectionEnvironment surfaceEnvironment{OperatingDomain::Surface,
            OperatingDomain::Surface, true, 1.0, 1.0, 100.0};
        const auto surfacePair = game_sensor_availability::evaluate_pair(surfaceEnvironment, false);
        check(sonar_sensor::passive_due(surfacePair, sonar) && sonar_sensor::active_due(surfacePair, sonar));
    }

    // GR-013 Step 4: passive sonar fix needs two fresh, forward-intersecting
    // bearings from distinct observer platforms. Extra arrays on one hull do
    // not create a second triangulation baseline.
    {
        SonarObservation a{};
        a.observer_id = 9101; a.sensor_id = 91; a.time_sec = 100.0;
        a.kind = SonarObservationKind::Bearing; to_east(a.observer_lon) = 0.0;
        to_north(a.observer_lat) = 0.0; a.measured_bearing_deg = 90.0;
        a.bearing_sigma_deg = 1.0; a.sharing_eligible = true;
        SonarObservation b = a;
        b.observer_id = 9102; b.sensor_id = 92;
        to_east(b.observer_lon) = 10.0; to_north(b.observer_lat) = -10.0;
        b.measured_bearing_deg = 0.0;
        SonarObservation samePlatform = b;
        samePlatform.observer_id = 9101; samePlatform.sensor_id = 93;
        check(!Simulation::select_sonar_bearing_fix({a, samePlatform}, 100.0).valid);
        const auto fix = Simulation::select_sonar_bearing_fix({a, b}, 100.0);
        check(fix.valid);
        check(std::abs(east(fix.lon) - 10.0) < 1e-6);
        check(std::abs(north(fix.lat)) < 1e-6);
        check(fix.first.observer_id != fix.second.observer_id);
        check(fix.uncertainty_major_nm > 0.0);
        SonarObservation stale = b; stale.time_sec = 60.0;
        check(!Simulation::select_sonar_bearing_fix({a, stale}, 100.0).valid);
        SonarObservation badGeometry = b; badGeometry.measured_bearing_deg = 95.0;
        check(!Simulation::select_sonar_bearing_fix({a, badGeometry}, 100.0).valid);
        SonarObservation backward = b; backward.measured_bearing_deg = 180.0;
        check(!Simulation::select_sonar_bearing_fix({a, backward}, 100.0).valid);
    }

    // Public CMO DB3000 values in Slava's catalog record must flow through
    // the ordinary loader and snapshot path. This dedicated fixture keeps the
    // playable default scenario free to change independently of the test.
    Simulation slavaCatalog; miles::map = {};
    check(miles::load(slavaCatalog, (projectRoot / "tests" / "slava_cmo_catalog.json").string().c_str()));
    check(slavaCatalog.entities.size() == 1);
    const auto& slava = slavaCatalog.entities.front();
    // The fixture now selects catalog record 593, not the retired 87.
    check(slava.platform_source_id == 593);
    check(slava.radars.size() == 7); // Includes the added Top Dome director and four non-search radar records.
    check(std::count_if(slava.radars.begin(), slava.radars.end(),
        [](const RadarSensorRuntime& radar) { return radar.surface_search || radar.air_search; }) == 3);
    const RadarSensorRuntime* palmFrond = nullptr;
    for (const auto& radar : slava.radars)
        if (radar.sensor_id == 1581) palmFrond = &radar;
    check(palmFrond != nullptr);
    check(palmFrond->surface_search);
    check(std::abs(palmFrond->scan_interval_sec - 3.0) < 1e-9);
    check(std::abs(palmFrond->surface_maximum_nm - 30.0) < 1e-9);
    check(std::abs(palmFrond->surface_detection_nm[0] - 1.78 * 25.0) < 1e-9); // The echo carries farther than the set shows.
    check(std::abs(palmFrond->surface_detection_nm[1] - 25.0) < 1e-9);
    { // GR-020: what weakens the echo comes first, then the set's maximum, then the horizon.
        const auto near = [](double a, double b) { return std::abs(a - b) < 1e-6; };
        GameDetectionEnvironment clear{}; clear.radar_terrain = 1.0; clear.horizon_nm = 1000.0; clear.radar_visibility_scale = 1.0; clear.radar_visibility_limit_nm = 1000.0;
        const auto reach = [&](const RadarSensorRuntime& radar, size_t size, bool air, const GameDetectionEnvironment& e) { return radar_sensor::reach_in(radar, size, air, e).envelope_nm; };
        check(near(reach(*palmFrond, 0, false, clear), 30.0) && near(reach(*palmFrond, 1, false, clear), 25.0)); // As in the table.
        auto weak = clear; weak.radar_terrain = 0.8;
        check(near(reach(*palmFrond, 0, false, weak), 30.0) && near(reach(*palmFrond, 1, false, weak), 20.0)); // Echo to spare.
        weak.radar_terrain = 0.5;
        check(near(reach(*palmFrond, 0, false, weak), 0.5 * 1.78 * 25.0)); // None left.
        auto jammed = clear; jammed.jamming_noise = 15.0; jammed.noise_per_generation = 1.0; // Half the range.
        check(near(reach(*palmFrond, 0, false, jammed), 0.5 * 1.78 * 25.0) && near(reach(*palmFrond, 1, false, jammed), 12.5));
        check(radar_sensor::reach_in(*palmFrond, 0, false, clear).ground_nm(0.0) <= 30.0);
        // A table whose large target was not cut stays as it is; one whose medium target was cut too gets it back from the small one.
        double whole[5]{56.0, 25.0, 14.0, 8.0, 4.5}, cut[5]{40.0, 40.0, 31.35, 14.0, 7.9}, air[5]{260.0, 210.0, 150.0, 60.0, 18.0};
        const double none = std::numeric_limits<double>::infinity();
        check(separate_maximum(whole, false, none) == none && whole[0] == 56.0);
        check(separate_maximum(cut, false, none) == 40.0 && near(cut[1], 55.0) && near(cut[0], 1.78 * 55.0) && cut[2] == 31.35);
        check(separate_maximum(air, true, none) == 260.0 && near(air[0], 1.43 * 210.0) && air[1] == 210.0);
    }
    // CMO platform 593 lists the MGK-335 Platina hull sonar and Rum Tub ESM.
    check(slava.sonars.size() == 1 && slava.sonars.front().sensor_id == 1362);
    check(slava.active_sonar_range_nm == 4.3);
    check(slava.esm_receivers.size() == 1);
    check(std::abs(slava.gun_range_nm - 11.0) < 1e-9);
    check(std::abs(slava.gun_reload_sec - 2.0) < 1e-9);
    check(slava.gun_rounds_per_salvo == 2);
    check(slava.gun_ammo == 90 && slava.gun_max_ammo == 90);
    check(std::any_of(slava.weapon_inventory.begin(), slava.weapon_inventory.end(),
        [](const WeaponInventoryItem& item) {
            return item.category == WeaponInventoryCategory::Gun &&
                   item.name.find("AK-130") != std::string::npos;
        }));
    const auto slavaGun = std::find_if(slava.weapon_inventory.begin(), slava.weapon_inventory.end(),
        [](const WeaponInventoryItem& item) {
            return item.category == WeaponInventoryCategory::Gun &&
                   item.name.find("AK-130") != std::string::npos;
        });
    check(slavaGun != slava.weapon_inventory.end());
    check(std::abs(slavaGun->reload_sec - 2.0) < 1e-9);
    check(slavaGun->rounds_per_salvo == 2);
    const auto slavaSnapshot = slavaCatalog.build_snapshot(Side::Red);
    check(slavaSnapshot.track_count == 1);
    const auto& slavaTrack = slavaSnapshot.tracks[0];
    check(std::abs(slavaTrack.surface_radar_range_nm[1] - 25.0f) < 1e-5f);
    check(slavaTrack.active_sonar_range_nm == 4.3f);
    check(std::abs(slavaTrack.gun_range_nm - 11.0f) < 1e-5f);
    const auto slavaRings = selected_range_rings(slavaTrack);
    check(std::count_if(slavaRings.begin(), slavaRings.end(),
        [](const RangeRing& ring) { return ring.kind == RangeRingKind::Radar; }) == slava.radars.size());
    check(std::count_if(slavaRings.begin(), slavaRings.end(),
        [](const RangeRing& ring) { return ring.kind == RangeRingKind::Sonar && ring.listening; }) == 1); // A silent sonar still listens.
    check(std::count_if(slavaRings.begin(), slavaRings.end(),
        [](const RangeRing& ring) { return ring.kind == RangeRingKind::Gun; }) == 1);
    check(std::count_if(slavaRings.begin(), slavaRings.end(),
        [](const RangeRing& ring) { return ring.kind == RangeRingKind::WeaponLimit; }) == 1);
    check(unavailable_range_categories(slavaTrack).empty());

    // Fixed legacy and SI fixtures are equivalent independently of edits to
    // the playable default scenario.
    Simulation legacyUnits; miles::map = {};
    check(miles::load(legacyUnits, (projectRoot / "tests" / "legacy_default_scenario.json").string().c_str()));
    Simulation metricUnits; miles::map = {};
    check(miles::load(metricUnits, (projectRoot / "tests" / "si_default_scenario.json").string().c_str()));
    check(metricUnits.entities.size() == legacyUnits.entities.size());
    for (size_t i = 0; i < legacyUnits.entities.size(); ++i) {
        const auto& a = legacyUnits.entities[i];
        const auto& b = metricUnits.entities[i];
        check(a.id == b.id);
        check(std::abs(east(a.lon) - east(b.lon)) < 1e-10);
        check(std::abs(north(a.lat) - north(b.lat)) < 1e-10);
        check(std::abs(a.speed_kts - b.speed_kts) < 1e-10);
    }
    check(metricUnits.game_surface_horizon_scale_nm == legacyUnits.game_surface_horizon_scale_nm);
    Simulation identityFixture; miles::map = {};
    check(miles::load(identityFixture, (projectRoot / "tests" / "scenario_ids.json").string().c_str()));
    check(identityFixture.entities.size() == 3);
    check(identityFixture.entities[0].id == 2);
    check(identityFixture.entities[1].id == 1);
    check(identityFixture.entities[2].id == 3);
    check(identityFixture.next_id == 4);
    const auto categoryFixturePath = projectRoot / "tests" / "horizon_categories.json";
    check(miles::load(categoryFixture, categoryFixturePath.string().c_str()));
    check(categoryFixture.entities.size() == 3);
    check(categoryFixture.entities[0].game_horizon_category == GameHorizonCategory::Low);
    check(categoryFixture.entities[1].game_horizon_category == GameHorizonCategory::High);
    // The third unit inherits its owning ship's class category; both earlier
    // units use their explicit overrides despite sharing the same sensor fit.
    check(categoryFixture.entities[2].game_horizon_category == GameHorizonCategory::LargeContainerShip);
    check(categoryFixture.game_horizon_catalog.height_m(categoryFixture.entities[0].game_horizon_category) == 9.0);
    check(categoryFixture.game_horizon_catalog.height_m(categoryFixture.entities[1].game_horizon_category) == 25.0);
    check(categoryFixture.game_horizon_catalog.height_m(categoryFixture.entities[2].game_horizon_category) == 36.0);
    for (const auto& entity : categoryFixture.entities)
        check(!entity.radars.empty());
    std::ifstream categoryShip(projectRoot / "database" / "ships" / "generic_large_container_ship.json");
    nlohmann::json categoryShipConfig;
    categoryShip >> categoryShipConfig;
    check(categoryFixture.entities[2].game_horizon_category ==
          resolve_game_horizon_category(categoryShipConfig.at("game_attributes"), nlohmann::json::object()));

    const auto environmentFixturePath = projectRoot / "tests" / "environment_conditions.json";
    Simulation environmentFixture; miles::map = {};
    check(miles::load(environmentFixture, environmentFixturePath.string().c_str()));
    check(environmentFixture.game_sensor_environment.rain == "moderate");
    check(environmentFixture.game_sensor_environment.terrain_screens.size() == 1);
    check(miles::load(environmentFixture, categoryFixturePath.string().c_str()));
    check(environmentFixture.game_sensor_environment.rain == "none");
    check(environmentFixture.game_sensor_environment.terrain_screens.empty());

    // ESM inspector status follows evidence, while the primary selected
    // solution controls map geometry and labeling.
    TrackState rendered{};
    rendered.solution = ContactSolution::RadarTrack;
    rendered.affiliation = ContactAffiliation::Neutral;
    rendered.esm_bearing_count = 2;
    rendered.esm_live_bearing_count = 2;
    rendered.uncertainty_major_nm = 1;
    rendered.uncertainty_minor_nm = 0.5f;
    check(esm_presentation_state(rendered) == EsmPresentationState::FixLive);
    check(!show_esm_geometry(rendered));
    // GOBLIN platform-domain mapping is covered above; its affiliation frame
    // is rendered by the common MIL-STD-2525 symbol path, not a special shape.
    // Map names do not repeat affiliation encoded by the graphic.
    std::snprintf(rendered.label, sizeof(rendered.label), "CONTACT-TEST");
    for (const auto affiliation : {ContactAffiliation::Unknown, ContactAffiliation::Friendly,
                                  ContactAffiliation::Neutral, ContactAffiliation::Hostile}) {
        rendered.affiliation = affiliation;
        check(map_contact_name(rendered) == "CONTACT-TEST");
    }
    check(map_range_ring_label("RING", 12.0) == "RING 12 nm");
    check(map_range_ring_label("RING", 3.5) == "RING 3.5 nm");
    check(map_range_ring_label("RING", 0.0).empty());
    check(map_range_ring_label("RING", std::numeric_limits<double>::quiet_NaN()).empty());
    check(std::string(map_esm_suffix(rendered)).empty());
    // GR-083: a radar track shows its area while it settles or when it is large, not once it is good.
    rendered.uncertainty_major_nm = 2.0f; rendered.uncertainty_minor_nm = 0.1f;
    check(show_position_uncertainty(rendered));
    rendered.uncertainty_major_nm = 0.2f; rendered.settling_sec = 60.0f;
    check(show_position_uncertainty(rendered));
    rendered.settling_sec = 0.0f;
    check(!show_position_uncertainty(rendered));
    check(std::string(esm_inspector_status(esm_presentation_state(rendered))) == "LIVE PASSIVE FIX");
    rendered.solution_age_sec = 61;
    rendered.lost = 1;
    check(map_contact_name(rendered) == "CONTACT-TEST  [lost 61 s]");
    check(show_position_uncertainty(rendered));
    check(!show_esm_geometry(rendered));
    rendered.solution_age_sec = 0;
    rendered.lost = 0;
    check(!show_position_uncertainty(rendered));
    check(std::string(esm_presentation_suffix(esm_presentation_state(rendered))) ==
          " [ESM FIX LIVE]");
    rendered.esm_live_bearing_count = 0;
    check(esm_presentation_state(rendered) == EsmPresentationState::FixHeld);
    check(std::string(esm_presentation_suffix(esm_presentation_state(rendered))) ==
          " [ESM FIX HELD]");
    check(std::string(map_esm_suffix(rendered)).empty());
    check(std::string(esm_inspector_status(esm_presentation_state(rendered))) == "HELD PASSIVE FIX");
    rendered.solution = ContactSolution::PassiveFix;
    check(esm_presentation_state(rendered) == EsmPresentationState::FixHeld);
    ContactDisplayOptions displayOptions;
    check(show_historical_contact(false));
    check(!show_historical_contact(true));
    displayOptions.lost_contacts = false;
    check(!show_historical_contact(false, displayOptions));
    check(!show_esm_geometry(rendered));
    check(show_position_uncertainty(rendered));
    displayOptions.contributing_bearings = true;
    check(show_esm_geometry(rendered, displayOptions));
    check(!show_bearing_error_boundaries(rendered, displayOptions));
    displayOptions.bearing_error_boundaries = true;
    check(show_bearing_error_boundaries(rendered, displayOptions));
    displayOptions.uncertainty_areas = false;
    check(!show_position_uncertainty(rendered, displayOptions));
    displayOptions.uncertainty_areas = true;
    check(std::string(map_esm_suffix(rendered)) == " [ESM FIX HELD]");
    check(map_contact_name(rendered) == "CONTACT-TEST [ESM FIX HELD]");
    rendered.solution = ContactSolution::BearingOnly;
    rendered.esm_bearing_count = 1;
    rendered.esm_live_bearing_count = 1;
    check(esm_presentation_state(rendered) == EsmPresentationState::BearingLive);
    check(map_contact_name(rendered) == "CONTACT-TEST [ESM / BEARING]");
    rendered.esm_live_bearing_count = 0;
    check(esm_presentation_state(rendered) == EsmPresentationState::BearingLost);
    rendered.esm_bearing_count = 0;
    check(esm_presentation_state(rendered) == EsmPresentationState::None);
    // Mixed observations must not hide a held positional contact or make
    // the bearing placeholder appear to be a positional symbol.
    rendered.solution = ContactSolution::PassiveFix;
    rendered.esm_bearing_count = 1;
    rendered.esm_live_bearing_count = 1;
    check(esm_presentation_state(rendered) == EsmPresentationState::FixHeld);
    check(contact_visible(rendered, true, false, false));
    check(!contact_visible(rendered, false, false, true));
    rendered.solution = ContactSolution::RadarTrack;
    check(contact_visible(rendered, true, false, false));
    rendered.esm_bearing_count = 2;
    check(!contact_visible(rendered, false, false, true));
    rendered.solution = ContactSolution::Exact;
    check(!contact_visible(rendered, false, true, true));
    check(!show_esm_geometry(rendered));
    check(!show_position_uncertainty(rendered));
    rendered.solution = ContactSolution::PassiveFix;
    check(!contact_visible(rendered, false, false, true));
    check(contact_visible(rendered, false, false, true, displayOptions));
    rendered.esm_live_bearing_count = 2;
    check(!show_esm_geometry(rendered)); // even live passive fixes are decluttered
    check(show_esm_geometry(rendered, displayOptions));
    check(map_contact_name(rendered) == "CONTACT-TEST [ESM FIX LIVE]");
    rendered.motion_known = 1;
    rendered.speed_kts = 12;
    check(show_course_vector(rendered));
    displayOptions.course_vectors = false;
    check(!show_course_vector(rendered, displayOptions));
    rendered.solution = ContactSolution::RadarTrack;
    check(!show_esm_geometry(rendered, displayOptions));
    check(!show_bearing_error_boundaries(rendered, displayOptions));
    rendered.solution = ContactSolution::Exact;
    check(!show_esm_geometry(rendered, displayOptions));
    rendered.solution = ContactSolution::BearingOnly;
    rendered.esm_bearing_count = 1;
    check(!contact_visible(rendered, true, false, false));
    check(contact_visible(rendered, false, true, false));
    check(show_esm_geometry(rendered));
    check(!show_bearing_error_boundaries(rendered));
    check(!show_course_vector(rendered));
    displayOptions.bearing_only_contacts = false;
    check(!show_esm_geometry(rendered, displayOptions));
    check(!contact_visible(rendered, false, true, true, displayOptions));

    // Generic range-overlay tests use synthetic display records only.
    TrackState ringTrack{};
    ringTrack.solution = ContactSolution::Exact;
    ringTrack.sensor_count = 1;
    ringTrack.sensors[0].family = SensorFamily::Radar;
    std::snprintf(ringTrack.sensors[0].name, sizeof(ringTrack.sensors[0].name), "Test Radar");
    ringTrack.sensors[0].range_nm = 10;
    ringTrack.sensors[0].range_requires_emission = 1;
    ringTrack.sensors[0].emitting = 0;
    ringTrack.active_sonar_range_nm = 0;
    ringTrack.gun_range_nm = 0;
    ringTrack.weapon_range_nm = 20;
    ringTrack.doctrine[DoctrineField::RangeSurface] = 50;
    ringTrack.doctrine.set_weapon_control(WeaponControlStatus::Hold);
    ringTrack.id = 1;
    TrackState secondOwn = ringTrack;
    secondOwn.id = 2;
    check(own_range_ring_eligible(ringTrack));
    check(own_range_ring_eligible(secondOwn));
    check(!own_range_ring_eligible(secondOwn, true));
    secondOwn.is_missile = 1;
    check(!own_range_ring_eligible(secondOwn));
    secondOwn.is_missile = 0;
    secondOwn.solution = ContactSolution::RadarTrack;
    check(!own_range_ring_eligible(secondOwn));
    auto rings = selected_range_rings(ringTrack);
    check(rings.size() == 3);
    check(rings[0].kind == RangeRingKind::Radar && rings[0].state == RangeRingState::Inactive);
    check(!range_ring_should_draw(rings[0]));
    check(rings[0].radius_nm == 10);
    check(rings[1].kind == RangeRingKind::Gun && rings[1].state == RangeRingState::Unavailable);
    check(rings[2].kind == RangeRingKind::WeaponLimit && rings[2].state == RangeRingState::Available);
    check(rings[2].radius_nm == 10);
    check(unavailable_range_categories(ringTrack) == "GUN");
    ringTrack.sensors[0].emitting = 1;
    check(selected_range_rings(ringTrack)[0].state == RangeRingState::Available);
    check(range_ring_should_draw(selected_range_rings(ringTrack)[0]));
    ringTrack.sensors[0].emitting = 0;
    check(selected_range_rings(ringTrack)[0].state == RangeRingState::Inactive);
    RangeDisplayOptions ringOptions;
    ringOptions.weapon_limit = false;
    check(selected_range_rings(ringTrack, ringOptions)[2].state == RangeRingState::Hidden);
    ringTrack.solution = ContactSolution::RadarTrack;
    check(selected_range_rings(ringTrack).empty());
    check(unavailable_range_categories(ringTrack).empty());
    check(ring_intersects_viewport(50, 50, 10, 0, 0, 100, 100));
    check(!ring_intersects_viewport(50, 50, 100, 0, 0, 100, 100));
    check(ring_intersects_viewport(-10, 50, 20, 0, 0, 100, 100));
    check(!ring_intersects_viewport(-10, 50, 2, 0, 0, 100, 100));
    check(!ring_intersects_viewport(50, 50, 0, 0, 0, 100, 100));

    // Own-ship database inventory must include every carried weapon. The default FFG-7
    // carries 32 SM-1MR Standard missiles in its Mk 13 launcher.
    const auto blueInventory = scenario.build_snapshot(Side::Blue);
    const TrackState* frigate = nullptr;
    for (size_t i = 0; i < blueInventory.track_count; ++i) {
        if (blueInventory.tracks[i].side == Side::Blue &&
            !blueInventory.tracks[i].is_missile) {
            frigate = &blueInventory.tracks[i];
            break;
        }
    }
    check(frigate != nullptr);
    bool foundStandard = false, foundHarpoon = false;
    for (uint8_t i = 0; i < frigate->weapon_count; ++i) {
        const WeaponState& weapon = frigate->weapons[i];
        if (std::string(weapon.name).find("SM-1MR") != std::string::npos) {
            foundStandard = true;
            check(weapon.ammo == 32);
            check(weapon.max_ammo == 32);
            check(weapon.weapon_type == 1 && weapon.ready == 1); // GR-017 employment.
            check(weapon.weapon_id >= 3);
        }
        if (std::string(weapon.name).find("Harpoon") != std::string::npos) {
            foundHarpoon = true;
            check(weapon.weapon_type == 1);
            check(weapon.ammo == 8);
            check(weapon.ready == 1);
        }
    }
    check(foundStandard && foundHarpoon);

    // Radar contacts begin as bearing-only detections. They must not disclose
    // authoritative coordinates, affiliation, platform type, or motion. A
    // second continuous observation from a contributing radar establishes
    // positional quality immediately; no elapsed-time threshold is used.
    Simulation radarTrackScenario; miles::map = {};
    Entity radarObserver{};
    radarObserver.id = 1;
    radarObserver.side = Side::Blue;
    radarObserver.alive = true;
    radarObserver.emcon_mode = EmconMode::Active;
    radarObserver.radar_active = true;
    RadarSensorRuntime testRadar{};
    testRadar.surface_search = true;
    testRadar.sensor_id = 17;
    std::snprintf(testRadar.name, sizeof(testRadar.name), "Test Surface Radar");
    for (double& range : testRadar.surface_detection_nm) range = 100.0;
    radarObserver.radars.push_back(testRadar);
    Entity radarTarget{};
    radarTarget.id = 2;
    radarTarget.side = Side::Red;
    radarTarget.alive = true;
    to_east(radarTarget.lon) = 20.0;
    to_north(radarTarget.lat) = 0.0;
    radarTarget.heading_deg = 90.0;
    radarTarget.speed_kts = 18.0;
    std::snprintf(radarTarget.name, sizeof(radarTarget.name), "Hidden Target Name");
    radarTrackScenario.entities.push_back(radarObserver);
    radarTrackScenario.entities.push_back(radarTarget);
    radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::BearingOnly);

    // Every successful contributing radar participates in continuity.
    // Radar 102 establishes the first LOB. On the next phase, radar 101
    // becomes active and wins primary selection, but radar 102's continuing
    // observation must still promote the shared contact to positional.
    Simulation multiRadarContinuity; miles::map = {};
    Entity continuingRadar = radarObserver;
    continuingRadar.id = 102;
    continuingRadar.radars.front().scan_interval_sec = 1.0;
    Entity newlyActiveRadar = radarObserver;
    newlyActiveRadar.id = 101; // Wins the equal-probability primary tie.
    newlyActiveRadar.radars.front().scan_interval_sec = 1.0;
    newlyActiveRadar.emcon_mode = EmconMode::Passive;
    newlyActiveRadar.radar_active = false;
    Entity continuityTarget = radarTarget;
    multiRadarContinuity.entities = {
        continuingRadar, newlyActiveRadar, continuityTarget
    };
    multiRadarContinuity.tick(1.0);
    const auto& firstMultiRadar =
        multiRadarContinuity.blue_contacts.at(continuityTarget.id);
    check(firstMultiRadar.fcs_quality == FireControlQuality::BearingOnly);
    check(firstMultiRadar.radar_sensor_tracks.size() == 1);
    multiRadarContinuity.entities[1].emcon_mode = EmconMode::Active;
    multiRadarContinuity.entities[1].radar_active = true;
    multiRadarContinuity.tick(1.0);
    const auto& fusedMultiRadar =
        multiRadarContinuity.blue_contacts.at(continuityTarget.id);
    check(fusedMultiRadar.previous_radar_observer_id == newlyActiveRadar.id);
    check(fusedMultiRadar.radar_sensor_tracks.size() == 2);
    check(fusedMultiRadar.radar_only_quality == FireControlQuality::Positional);
    check(fusedMultiRadar.fcs_quality == FireControlQuality::Positional);
    bool continuingRadarRetained = false;
    bool newRadarStartsBearingOnly = false;
    for (const auto& sensorTrack : fusedMultiRadar.radar_sensor_tracks) {
        if (sensorTrack.observer_id == continuingRadar.id) {
            continuingRadarRetained = sensorTrack.track_started_sec == 1.0 &&
                sensorTrack.last_update_sec == 2.0;
        }
        if (sensorTrack.observer_id == newlyActiveRadar.id) {
            newRadarStartsBearingOnly = sensorTrack.track_started_sec == 2.0 &&
                sensorTrack.last_update_sec == 2.0;
        }
    }
    check(continuingRadarRetained && newRadarStartsBearingOnly);

    auto findRadarTrack = [&](const SnapshotPacket& packet) {
        for (size_t i = 0; i < packet.track_count; ++i)
            if (packet.tracks[i].id == radarTrackScenario.blue_contacts.at(radarTarget.id).public_handle) return &packet.tracks[i];
        return static_cast<const TrackState*>(nullptr);
    };
    const auto initialRadarSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* initialRadarTrack = findRadarTrack(initialRadarSnapshot);
    check(initialRadarTrack != nullptr);
    const uint64_t originalContactHandle = initialRadarTrack->id;
    check(originalContactHandle > std::numeric_limits<uint32_t>::max());
    check(originalContactHandle != radarTarget.id);
    check(initialRadarTrack->side == Side::Neutral); // wire-side carries no hostile truth
    check(initialRadarTrack->affiliation == ContactAffiliation::Unknown);
    check(initialRadarTrack->classified == 0);
    check(initialRadarTrack->platform_identified == 0);
    check(initialRadarTrack->is_missile == 0);
    check(initialRadarTrack->motion_known == 0);
    check(initialRadarTrack->solution_age_sec == 0.0f);
    check(!initialRadarTrack->lost);
    check(std::string(initialRadarTrack->label) == "CONTACT-001");
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).track_number == 1);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).public_handle == originalContactHandle);
    const auto reconnectSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    check(findRadarTrack(reconnectSnapshot)->id == originalContactHandle);
    // The same neutral entity receives independent random public handles
    // for BLUE and RED. Neither handle is an Entity.id, and reconnecting to
    // the same side reuses that side's existing handle.
    Simulation crossSidePrivacy; miles::map = {};
    Entity blueObserver = radarObserver;
    blueObserver.id = 31;
    Entity redObserver = radarObserver;
    redObserver.id = 32;
    redObserver.side = Side::Red;
    to_north(redObserver.lat) = 10.0;
    Entity neutralContact = radarTarget;
    neutralContact.id = 33;
    neutralContact.side = Side::Neutral;
    to_east(neutralContact.lon) = 20.0;
    to_north(neutralContact.lat) = 5.0;
    crossSidePrivacy.entities.push_back(blueObserver);
    crossSidePrivacy.entities.push_back(redObserver);
    crossSidePrivacy.entities.push_back(neutralContact);
    crossSidePrivacy.tick(1.0);
    const auto bluePrivacySnapshot = crossSidePrivacy.build_snapshot(Side::Blue);
    const auto redPrivacySnapshot = crossSidePrivacy.build_snapshot(Side::Red);
    const uint64_t bluePublicHandle =
        crossSidePrivacy.blue_contacts.at(neutralContact.id).public_handle;
    const uint64_t redPublicHandle =
        crossSidePrivacy.red_contacts.at(neutralContact.id).public_handle;
    check(bluePublicHandle > std::numeric_limits<uint32_t>::max());
    check(redPublicHandle > std::numeric_limits<uint32_t>::max());
    check(bluePublicHandle != redPublicHandle);
    check(bluePublicHandle != neutralContact.id && redPublicHandle != neutralContact.id);
    bool blueHasOpaque = false, redHasOpaque = false;
    for (size_t i = 0; i < bluePrivacySnapshot.track_count; ++i)
        if (bluePrivacySnapshot.tracks[i].id == bluePublicHandle) blueHasOpaque = true;
    for (size_t i = 0; i < redPrivacySnapshot.track_count; ++i)
        if (redPrivacySnapshot.tracks[i].id == redPublicHandle) redHasOpaque = true;
    check(blueHasOpaque && redHasOpaque);

    // A handle from BLUE is not valid in RED's namespace, even for the same
    // neutral contact. The RED assessment remains unchanged.
    CommandPacket crossSideSpoof{};
    crossSideSpoof.controlled_id = redObserver.id;
    crossSideSpoof.target_heading_deg = 0.0f;
    crossSideSpoof.target_speed_kts = 0.0f;
    crossSideSpoof.target_contact_handle = bluePublicHandle;
    crossSideSpoof.set_contact_affiliation = 1;
    crossSideSpoof.contact_affiliation = ContactAffiliation::Hostile;
    crossSidePrivacy.queue_command(Side::Red, crossSideSpoof);
    crossSidePrivacy.tick(1.0);
    check(crossSidePrivacy.red_contacts.at(neutralContact.id).affiliation ==
          ContactAffiliation::Unknown);
    crossSideSpoof.target_contact_handle = redPublicHandle;
    crossSidePrivacy.queue_command(Side::Red, crossSideSpoof);
    crossSidePrivacy.tick(1.0);
    check(crossSidePrivacy.red_contacts.at(neutralContact.id).affiliation ==
          ContactAffiliation::Hostile);

    // Operator affiliation overrides are side-owned assessments only.
    CommandPacket markHostile{};
    markHostile.controlled_id = radarObserver.id;
    markHostile.target_heading_deg = 0.0f;
    markHostile.target_speed_kts = 0.0f;
    markHostile.target_contact_handle = originalContactHandle;
    markHostile.set_contact_affiliation = 1;
    markHostile.contact_affiliation = ContactAffiliation::Hostile;
    // A client cannot substitute a raw Entity.id for a public contact handle.
    CommandPacket rawIdSpoof = markHostile;
    rawIdSpoof.target_contact_handle = radarTarget.id;
    rawIdSpoof.contact_affiliation = ContactAffiliation::Hostile;
    radarTrackScenario.queue_command(Side::Blue, rawIdSpoof);
    radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).affiliation ==
          ContactAffiliation::Unknown);
    CommandPacket oldProtocolSpoof = markHostile;
    oldProtocolSpoof.protocol_version = NETWORK_PROTOCOL_VERSION - 1;
    radarTrackScenario.queue_command(Side::Blue, oldProtocolSpoof);
    radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).affiliation ==
          ContactAffiliation::Unknown);
    rawIdSpoof.set_contact_affiliation = 0;
    rawIdSpoof.fire_missile = 1;
    rawIdSpoof.weapon_slot = 0;
    rawIdSpoof.emcon_order = EmconModeOrder::Active;
    const size_t entityCountBeforeSpoofedFire = radarTrackScenario.entities.size();
    radarTrackScenario.queue_command(Side::Blue, rawIdSpoof);
    radarTrackScenario.tick(1.0);
    check(radarTrackScenario.entities.size() == entityCountBeforeSpoofedFire);

    radarTrackScenario.queue_command(Side::Blue, markHostile);
    radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).affiliation == ContactAffiliation::Hostile);
    check(radarTrackScenario.entities[1].side == Side::Red);
    const auto manuallyHostileSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* manuallyHostileTrack = findRadarTrack(manuallyHostileSnapshot);
    check(manuallyHostileTrack != nullptr &&
          manuallyHostileTrack->affiliation == ContactAffiliation::Hostile);
    markHostile.contact_affiliation = ContactAffiliation::Unknown;
    radarTrackScenario.queue_command(Side::Blue, markHostile);
    radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).affiliation == ContactAffiliation::Unknown);
    // Two independent observations from this exclusive surface-search radar
    // support a surface-domain classification. The side-owned designator
    // advances from CONTACT to SKUNK without revealing platform identity.
    radarTrackScenario.tick(1.0);
    const auto& classifiedContact =
        radarTrackScenario.blue_contacts.at(radarTarget.id);
    check(classifiedContact.classified);
    check(classifiedContact.contact_type == "surface");
    const auto classifiedSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* classifiedTrack = findRadarTrack(classifiedSnapshot);
    check(classifiedTrack != nullptr && classifiedTrack->classified == 1 &&
          std::string(classifiedTrack->label) == "SKUNK-001");
    // Only positive platform identification replaces the brevity designation.
    radarTrackScenario.blue_contacts.at(radarTarget.id).platform_identified = true;
    const auto identifiedSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* identifiedTrack = findRadarTrack(identifiedSnapshot);
    check(identifiedTrack != nullptr && std::string(identifiedTrack->label) == "Hidden Target Name");
    radarTrackScenario.blue_contacts.at(radarTarget.id).platform_identified = false;
    check(geo::distance(*initialRadarTrack, radarTarget) > 0.01);
    // The second continuous observation from the radar establishes
    // positional quality immediately, independent of elapsed track age.
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::Positional);

    // Repeated radar observations establish motion without changing the
    // already-positional contact quality.
    for (int i = 0; i < 60; ++i) radarTrackScenario.tick(1.0);
    const auto motionRadarSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* motionRadarTrack = findRadarTrack(motionRadarSnapshot);
    check(motionRadarTrack != nullptr && motionRadarTrack->motion_known == 1);
    check(motionRadarTrack->speed_kts > 14.0f && motionRadarTrack->speed_kts < 22.0f);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::Positional);

    // Repeated search-radar detections do not manufacture FireControl quality
    // merely by waiting; that stage needs actual fire-control evidence.
    for (int turn_second = 0; turn_second < 360; ++turn_second)
        radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::Positional);

    // Natural contact expiry invalidates the old handle. Reacquisition
    // receives a fresh value, and the old handle cannot mutate the new track.
    radarTrackScenario.entities[0].emcon_mode = EmconMode::Passive;
    radarTrackScenario.entities[0].radar_active = false;
    for (int second = 0; second < 61; ++second)
        radarTrackScenario.tick(1.0);
    const auto heldRadarSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const auto* heldRadarTrack = findRadarTrack(heldRadarSnapshot);
    check(heldRadarTrack && heldRadarTrack->solution_age_sec == 61.0f);
    // GR-078: lost a minute after the radar should have looked again, not a minute after its last look.
    const int next_look = static_cast<int>(radarTrackScenario.blue_contacts.at(radarTarget.id).look_interval_sec);
    check(next_look >= 1 && !heldRadarTrack->lost);
    for (int second = 0; second < next_look; ++second)
        radarTrackScenario.tick(1.0);
    const auto lostRadarSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const auto* lostRadarTrack = findRadarTrack(lostRadarSnapshot);
    check(lostRadarTrack && lostRadarTrack->lost);
    check(show_position_uncertainty(*lostRadarTrack));
    {   // The same silence means more for what is faster. Gone from the picture, it is no target either.
        auto& held = radarTrackScenario.blue_contacts.at(radarTarget.id);
        const std::string was = held.contact_type;
        held.contact_type = "air";
        const auto airSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
        const auto* airTrack = findRadarTrack(airSnapshot);
        check(airTrack && airTrack->lost && contact_aging::opacity(*airTrack) < contact_aging::opacity(*lostRadarTrack));
        held.contact_type = "hostile_anti_ship_missile";
        const auto missileSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
        check(findRadarTrack(missileSnapshot) == nullptr);
        held.contact_type = was;
    }
    {   // GR-078: a missile. Counted from the next look; still heard, it stays and moves on.
        SideContact m{};
        m.classified = true; m.contact_type = "hostile_anti_ship_missile";
        m.kind = ContactKind::ActiveRadar; m.last_update_sec = m.last_position_sec = 100.0; m.look_interval_sec = 20.0;
        check(!contact_aging::lost(m, 125.0) && contact_aging::lost(m, 126.0) && !contact_aging::gone(m, 140.0) && contact_aging::gone(m, 141.0));
        m.esm_live_bearing_count = 2;
        check(!contact_aging::gone(m, 141.0));
        m.motion_known = false;
        check(!contact_aging::outrun(m, 125.0) && contact_aging::outrun(m, 126.0)); // No course to follow: the bearing is better.
        m.motion_known = true;
        check(!contact_aging::outrun(m, 160.0) && contact_aging::outrun(m, 161.0));
        m.contact_type = "surface";
        check(!contact_aging::outrun(m, 1000.0)); // A ship is still near where it was.
    }
    for (int second = 61 + next_look; second < 181; ++second)
        radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.find(radarTarget.id) ==
          radarTrackScenario.blue_contacts.end());
    radarTrackScenario.entities[0].emcon_mode = EmconMode::Active;
    radarTrackScenario.entities[0].radar_active = true;
    radarTrackScenario.tick(1.0);
    const uint64_t reacquiredHandle =
        radarTrackScenario.blue_contacts.at(radarTarget.id).public_handle;
    check(reacquiredHandle != originalContactHandle);
    markHostile.target_contact_handle = originalContactHandle;
    markHostile.contact_affiliation = ContactAffiliation::Hostile;
    radarTrackScenario.queue_command(Side::Blue, markHostile);
    radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).affiliation ==
          ContactAffiliation::Unknown);
    markHostile.target_contact_handle = reacquiredHandle;
    radarTrackScenario.queue_command(Side::Blue, markHostile);
    radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).affiliation ==
          ContactAffiliation::Hostile);


    // Regression for Issue #4: elapsed tracking time, server-side target type,
    // assigned missile target, and true affiliation cannot classify a contact
    // or silently promote it to HOSTILE without side-owned sensor evidence.
    // The same radar observation must not expose an enemy ship or missile.
    for (bool actualMissile : {false, true}) {
        Simulation classificationScenario; miles::map = {};
        Entity observer = radarObserver;
        // Synthetic air envelope tests privacy independently of catalog data.
        observer.radars.front().air_search = true;
        for (auto& value : observer.radars.front().air_detection_nm) value = 100.0;
        Entity unknown = radarTarget;
        unknown.is_missile = actualMissile;
        unknown.target_id = observer.id; // Hidden server truth: inbound on Blue.
        unknown.speed_kts = 0.0; // Stay safely beyond point-defense range.
        // Missiles consume fuel on every simulation tick, even at zero speed.
        // Give the synthetic missile fuel so it survives the observation window;
        // the classification test must not accidentally become a fuel test.
        unknown.fuel_remaining_nm = 1000.0;
        classificationScenario.entities.push_back(observer);
        classificationScenario.entities.push_back(unknown);
        for (int second = 0; second < 35; ++second)
            classificationScenario.tick(1.0);
        const auto observed = classificationScenario.build_snapshot(Side::Blue);
        const TrackState* unknownTrack = nullptr;
        for (size_t i = 0; i < observed.track_count; ++i) {
            if (observed.tracks[i].id == classificationScenario.blue_contacts.at(unknown.id).public_handle)
                unknownTrack = &observed.tracks[i];
        }
        check(unknownTrack != nullptr);
        check(unknownTrack->id > std::numeric_limits<uint32_t>::max());
        check(unknownTrack->id != unknown.id);
        check(unknownTrack->affiliation == ContactAffiliation::Unknown);
        check(unknownTrack->classified == 0);
        check(unknownTrack->platform_identified == 0);
        check(unknownTrack->is_missile == 0);
        check(std::string(unknownTrack->label) == "CONTACT-001");
        check(classificationScenario.blue_contacts.at(unknown.id).contact_type == "unknown");
    }

    // Issue #4: passive-only information must never create a firing range from
    // one bearing. A valid two-receiver fix may establish positional FCS, but
    // losing the second receiver must not instantly erase the prior fix.
    Simulation passiveScenario; miles::map = {};
    Entity esmOne{};
    esmOne.id = 11;
    esmOne.side = Side::Blue;
    esmOne.alive = true;
    esmOne.esm_range_nm = 100.0;
    esmOne.data_link = {game_comms::Link::NearRealTime, "Link 11", "NATO"}; // 6.3.3: a voice report would not do.
    esmOne.doctrine[DoctrineField::Radio] = static_cast<uint8_t>(EmconMode::Active);
    esmOne.data_sent_sec = 0.0; // The link was up before the first look.
    Entity esmTwo = esmOne;
    esmTwo.id = 12;
    to_north(esmTwo.lat) = 10.0;
    Entity emitter{};
    emitter.id = 13;
    emitter.doctrine.value[static_cast<size_t>(DoctrineField::Radio)] = static_cast<uint8_t>(EmconMode::Passive); // This is about radars; reports are heard too (GR-124).
    emitter.doctrine_own |= doctrine_bit(DoctrineField::Radio);
    emitter.side = Side::Red;
    emitter.alive = true;
    emitter.emcon_mode = EmconMode::Active;
    emitter.radar_active = true;
    to_east(emitter.lon) = 20.0;
    to_north(emitter.lat) = 5.0;
    emitter.speed_kts = 0.0;
    passiveScenario.entities.push_back(esmOne);
    passiveScenario.entities.push_back(esmTwo);
    passiveScenario.entities.push_back(emitter);

    // A single observed LOB is bearing-only, with no positional FCS.
    passiveScenario.entities[1].alive = false;
    passiveScenario.tick(1.0);
    check(passiveScenario.blue_contacts.at(emitter.id).kind == ContactKind::EsmLob);
    check(passiveScenario.blue_contacts.at(emitter.id).fcs_quality ==
          FireControlQuality::BearingOnly);
    check(passiveScenario.blue_contacts.at(emitter.id).esm_bearing_count == 1);
    check(passiveScenario.blue_contacts.at(emitter.id).esm_live_bearing_count == 1);
    const auto& initialPassiveSnap = passiveScenario.build_snapshot(Side::Blue);
    bool foundInitial = false;
    for (unsigned i = 0; i < initialPassiveSnap.track_count; ++i) {
        if (initialPassiveSnap.tracks[i].id == passiveScenario.blue_contacts.at(emitter.id).public_handle) {
            check(initialPassiveSnap.tracks[i].esm_live_bearing_count == 1);
            foundInitial = true;
        }
    }
    check(foundInitial);

    // Reintroducing the second, geometrically independent observer gives a fix.
    passiveScenario.entities[1].alive = true;
    passiveScenario.tick(1.0);
    check(passiveScenario.blue_contacts.at(emitter.id).kind == ContactKind::PassiveFix);
    check(passiveScenario.blue_contacts.at(emitter.id).fcs_quality ==
          FireControlQuality::Positional);
    check(passiveScenario.blue_contacts.at(emitter.id).esm_bearing_count == 2);
    check(passiveScenario.blue_contacts.at(emitter.id).esm_live_bearing_count == 2);
    const auto& establishedEvents = passiveScenario.events_for_side(Side::Blue);
    check(establishedEvents.size() == 2);
    check(establishedEvents.back().text.find("PASSIVE FIX ESTABLISHED") != std::string::npos);
    const double fixTime = passiveScenario.blue_contacts.at(emitter.id).last_update_sec;

    // Regression for build 8c5d8d2: two fresh LOBs with a transient
    // geometry rejection must not flap PASSIVE FIX ESTABLISHED / FIX NO
    // LONGER VALID every observation phase. Hold the last accepted fix for
    // six seconds; persistent invalid geometry then demotes normally.
    Simulation jitterHold; miles::map = {};
    jitterHold.entities = {esmOne, esmTwo, emitter};
    jitterHold.tick(1.0);
    const auto& jitterContact = jitterHold.blue_contacts.at(emitter.id);
    check(jitterContact.kind == ContactKind::PassiveFix);
    const double jitterX = east(jitterContact.estimated_lon);
    const double jitterFixTime = jitterContact.last_update_sec;
    const size_t jitterEvents = jitterHold.events_for_side(Side::Blue).size();
    to_east(jitterHold.entities[1].lon) = 0.1;
    to_north(jitterHold.entities[1].lat) = 0.0; // two current LOBs, unusably shallow cut
    for (int second = 0; second < 6; ++second) {
        jitterHold.tick(1.0);
        check(jitterContact.kind == ContactKind::PassiveFix);
        check(jitterContact.esm_live_bearing_count == 2);
        check(std::abs(east(jitterContact.estimated_lon) - jitterX) < 1e-3);
        check(jitterContact.last_update_sec == jitterFixTime);
        check(jitterContact.last_evidence_sec == jitterHold.sim_time);
        check(jitterHold.events_for_side(Side::Blue).size() == jitterEvents);
    }
    jitterHold.tick(1.0);
    check(jitterContact.esm_live_bearing_count == 1);
    check(jitterHold.events_for_side(Side::Blue).back().text.find("FIX NO LONGER VALID") !=
          std::string::npos);

    // A single remaining LOB must not replace a better persisted position.
    passiveScenario.entities[1].alive = false;
    passiveScenario.tick(1.0);
    check(passiveScenario.blue_contacts.at(emitter.id).kind == ContactKind::PassiveFix);
    check(passiveScenario.blue_contacts.at(emitter.id).last_update_sec == fixTime);
    check(passiveScenario.blue_contacts.at(emitter.id).fcs_quality ==
          FireControlQuality::Positional);
    check(passiveScenario.blue_contacts.at(emitter.id).esm_live_bearing_count == 1);
    check(passiveScenario.blue_contacts.at(emitter.id).esm_bearing_count == 1);
    const auto heldSnapshot = passiveScenario.build_snapshot(Side::Blue);
    bool foundHeld = false;
    for (unsigned i = 0; i < heldSnapshot.track_count; ++i) {
        const auto& track = heldSnapshot.tracks[i];
        if (track.id != passiveScenario.blue_contacts.at(emitter.id).public_handle) continue;
        check(esm_presentation_state(track) == EsmPresentationState::FixHeld);
        check(track.esm_bearing2_deg == 0.0f);
        check(std::abs(east(track.esm_bearing2_origin_lon) - 0.0f) < 1e-3);
        check(std::abs(north(track.esm_bearing2_origin_lat) - 0.0f) < 1e-3);
        check(contact_visible(track, true, false, false));
        foundHeld = true;
    }
    check(foundHeld);
    check(passiveScenario.events_for_side(Side::Blue).back().text.find("FIX NO LONGER VALID") !=
          std::string::npos);
    passiveScenario.entities[2].emcon_mode = EmconMode::Passive;
    passiveScenario.entities[2].radar_active = false;
    passiveScenario.tick(1.0);
    check(passiveScenario.blue_contacts.at(emitter.id).esm_live_bearing_count == 0);
    check(passiveScenario.events_for_side(Side::Blue).back().text.find("EMISSION LOST") !=
          std::string::npos);

    // Stale positional information loses firing eligibility as it ages.
    for (int second = 0; second < 121; ++second)
        passiveScenario.tick(1.0);
    check(passiveScenario.blue_contacts.at(emitter.id).kind == ContactKind::PassiveFix);
    check(passiveScenario.blue_contacts.at(emitter.id).fcs_quality ==
          FireControlQuality::BearingOnly);

    // A fresh bearing keeps contact identity alive but cannot refresh an old
    // positional estimate. After the existing hold window, fall back to the
    // current bearing without issuing a new contact number or handle.
    Simulation heldIdentity; miles::map = {};
    heldIdentity.entities.push_back(esmOne);
    heldIdentity.entities.push_back(esmTwo);
    heldIdentity.entities.push_back(emitter);
    heldIdentity.tick(1.0);
    const auto handle = heldIdentity.blue_contacts.at(emitter.id).public_handle;
    const auto trackNumber = heldIdentity.blue_contacts.at(emitter.id).track_number;
    check(heldIdentity.blue_contacts.at(emitter.id).kind == ContactKind::PassiveFix);
    heldIdentity.entities[1].alive = false;
    for (int second = 0; second < 180; ++second) heldIdentity.tick(1.0);
    const auto& held = heldIdentity.blue_contacts.at(emitter.id);
    check(held.last_update_sec == 1.0);
    check(held.last_evidence_sec == 181.0);
    check(held.last_esm_observation_sec == 181.0);
    check(held.created_sec == 1.0);
    check(held.public_handle == handle);
    check(held.fcs_quality == FireControlQuality::BearingOnly);
    heldIdentity.tick(1.0);
    const auto& downgraded = heldIdentity.blue_contacts.at(emitter.id);
    check(downgraded.kind == ContactKind::EsmLob);
    check(downgraded.public_handle == handle);
    check(downgraded.track_number == trackNumber);
    check(downgraded.last_evidence_sec == 182.0);
    check(downgraded.last_update_sec == 182.0);
    for (const auto& event : heldIdentity.events_for_side(Side::Blue))
        check(event.text.find("TRACK [BLUE]: LOST") == std::string::npos);
    heldIdentity.entities[2].emcon_mode = EmconMode::Passive;
    heldIdentity.entities[2].radar_active = false;
    for (int second = 0; second < 181; ++second) heldIdentity.tick(1.0);
    check(heldIdentity.blue_contacts.count(emitter.id) == 0);

    // Regression: two current, valid ESM LOBs remain a positional solution
    // even when an active radar also observes the same contact. A stale
    // stored pair of LOBs must not grant the same quality.
    Simulation fusionScenario; miles::map = {};
    Entity fusionRadar = esmOne;
    RadarSensorRuntime fusionSensor{};
    fusionSensor.surface_search = true;
    fusionSensor.sensor_id = 21;
    fusionSensor.scan_interval_sec = 5.0;
    for (double& range : fusionSensor.surface_detection_nm) range = 100.0;
    fusionRadar.radars.push_back(fusionSensor);
    fusionRadar.emcon_mode = EmconMode::Active;
    fusionRadar.radar_active = true;
    fusionScenario.entities.push_back(fusionRadar);
    fusionScenario.entities.push_back(esmTwo);
    fusionScenario.entities.push_back(emitter);
    fusionScenario.tick(1.0);
    const auto& fused = fusionScenario.blue_contacts.at(emitter.id);
    check(fused.kind == ContactKind::ActiveRadar);
    check(fused.esm_bearing_count == 2);
    check(fused.esm_live_bearing_count == 2);
    check(fused.fcs_quality == FireControlQuality::Positional);

    // The radar is still young: once the emitter goes silent, the cached
    // ESM bearings must not authorize positional FCS.
    fusionScenario.entities[2].emcon_mode = EmconMode::Passive;
    fusionScenario.entities[2].radar_active = false;
    fusionScenario.tick(1.0);
    const auto& radarOnly = fusionScenario.blue_contacts.at(emitter.id);
    check(radarOnly.kind == ContactKind::ActiveRadar);
    check(radarOnly.esm_bearing_count == 2); // Retained for plot/history.
    check(radarOnly.esm_live_bearing_count == 0);
    check(radarOnly.fcs_quality == FireControlQuality::BearingOnly);
    check(radarOnly.previous_radar_update_sec == 1.0);
    check(radarOnly.last_update_sec == 1.0);
    check(radarOnly.last_evidence_sec == 1.0);
    check(!radarOnly.observed_radar_active);
    const auto fusedSnap = fusionScenario.build_snapshot(Side::Blue);
    bool foundFused = false;
    for (unsigned i = 0; i < fusedSnap.track_count; ++i) {
        if (fusedSnap.tracks[i].id == fusionScenario.blue_contacts.at(emitter.id).public_handle) {
            check(fusedSnap.tracks[i].esm_bearing_count == 2);
            check(fusedSnap.tracks[i].esm_live_bearing_count == 0);
            foundFused = true;
        }
    }
    check(foundFused);

    // GR-011. A close, parallel pair must not hide a usable third observer.
    Entity parallel = esmOne;
    parallel.id = 14;
    to_east(parallel.lon) = 0.5;
    Simulation trio; miles::map = {};
    trio.entities = {esmOne, parallel, esmTwo, emitter};
    trio.tick(1.0);
    const auto selected = trio.blue_contacts.at(emitter.id);
    check(selected.kind == ContactKind::PassiveFix);
    check(selected.esm_sensor1_id == esmTwo.id || selected.esm_sensor2_id == esmTwo.id);
    check(geo::distance(geo::estimated(selected), emitter) > 1e-6);
    check(selected.uncertainty_major_nm >= selected.uncertainty_minor_nm);
    check(!selected.platform_identified && selected.affiliation == ContactAffiliation::Unknown);
    Simulation reversed; miles::map = {};
    reversed.entities = {emitter, esmTwo, parallel, esmOne};
    reversed.tick(1.0);
    const auto& repeat = reversed.blue_contacts.at(emitter.id);
    check(east(repeat.estimated_lon) == east(selected.estimated_lon) && north(repeat.estimated_lat) == north(selected.estimated_lat));
    check(repeat.esm_sensor1_id == selected.esm_sensor1_id && repeat.esm_sensor2_id == selected.esm_sensor2_id);
    // N-receiver fusion: the engine must evaluate every eligible source,
    // while protocol v6 publishes only the best selected pair. Removing a
    // selected receiver must immediately allow an alternate pair to take over.
    Entity fourth = esmTwo;
    fourth.id = 15;
    // Deliberately place a second independent north/south baseline receiver.
    // Whichever member of the initially selected pair is removed, at least
    // one alternate pair remains geometrically usable.
    to_east(fourth.lon) = 10.0;
    to_north(fourth.lat) = -10.0;
    Simulation multi; miles::map = {};
    multi.entities = {esmOne, parallel, esmTwo, fourth, emitter};
    multi.tick(1.0);
    const auto& multiContact = multi.blue_contacts.at(emitter.id);
    check(multiContact.kind == ContactKind::PassiveFix);
    const auto initialSensor1 = multiContact.esm_sensor1_id;
    const auto initialSensor2 = multiContact.esm_sensor2_id;
    check(initialSensor1 != 0 && initialSensor2 != 0 && initialSensor1 != initialSensor2);
    for (auto& entity : multi.entities) {
        if (entity.id == initialSensor1) {
            entity.esm_share = false;
            break;
        }
    }
    multi.tick(1.0);
    check(multiContact.kind == ContactKind::PassiveFix);
    check(multiContact.esm_live_bearing_count == 2);
    check(multiContact.esm_sensor1_id != initialSensor1 &&
          multiContact.esm_sensor2_id != initialSensor1);

    // Selector metadata reports all eligible fusion sources, not merely the
    // two contributors carried by protocol v6.
    std::vector<game_esm::Bearing> manyRays{
        {21, miles::at(0, 0).lon, 0, 45, 1, 100, 100, true, 5},
        {22, miles::at(0, 0).lon, miles::at(0, 10).lat, 135, 1, 100, 100, true, 5},
        {23, miles::at(-10, 0).lon, miles::at(0, 0).lat, 60, 1, 100, 100, true, 5},
        {24, miles::at(10, 0).lon, miles::at(0, 0).lat, 300, 1, 100, 100, true, 5}};
    const auto manySolution = game_esm::select(manyRays, 5);
    auto samePlatformReceivers = manyRays;
    for (auto& bearing : samePlatformReceivers) {
        bearing.observer = 77;
        bearing.receiver_sensor_id = bearing.receiver_sensor_id == 0
            ? 700 : bearing.receiver_sensor_id + 700;
    }
    const auto samePlatformSolution = game_esm::select(samePlatformReceivers, 5);
    check(samePlatformSolution.count == 1);
    check(samePlatformSolution.eligible_observation_count == 1);
    check(manySolution.eligible_observation_count == 4);
    check(manySolution.count == 2);

    // A high-quality but non-shareable observation can remain locally visible,
    // but must never be published as a contributor to a shared two-LOB fix.
    manyRays[0].share = false;
    manyRays[0].error = 0.01;
    const auto sharedSolution = game_esm::select(manyRays, 5);
    check(sharedSolution.eligible_observation_count == 3);
    check(sharedSolution.count == 2);
    check(sharedSolution.first.observer != manyRays[0].observer &&
          sharedSolution.second.observer != manyRays[0].observer);

    // Here the only two remaining shareable receivers are the deliberately
    // close/parallel pair, so there is no valid alternate cut. The geometry
    // debounce must retain the prior fix briefly rather than fabricate a new
    // pair. Alternate-pair takeover is covered independently by 'multi' above.
    const double trioLastValidUpdate = trio.blue_contacts.at(emitter.id).last_update_sec;
    trio.entities[2].esm_share = false;
    trio.tick(1.0);
    check(trio.blue_contacts.at(emitter.id).esm_live_bearing_count == 2);
    check(trio.blue_contacts.at(emitter.id).last_update_sec == trioLastValidUpdate);
    check(trio.blue_contacts.at(emitter.id).esm_sensor1_id == esmTwo.id ||
          trio.blue_contacts.at(emitter.id).esm_sensor2_id == esmTwo.id);
    check(trio.blue_contacts.at(emitter.id).last_valid_esm_fix_sec < trio.sim_time);
    // Remove the emitter next; with no fresh observations the retained
    // positional solution must age and eventually fall back normally.
    trio.entities[3].emcon_mode = EmconMode::Passive;
    trio.entities[3].radar_active = false;
    for (int i = 0; i < 180; ++i) trio.tick(1.0);
    const auto& staleFix = trio.blue_contacts.at(emitter.id);
    // With no fresh emitter evidence there is no current single LOB from which
    // to fabricate an EsmLob. Retain the last passive position through the
    // stale boundary, keep its original solution timestamp, and mark live
    // contributors gone.
    check(staleFix.kind == ContactKind::PassiveFix);
    check(staleFix.last_update_sec == trioLastValidUpdate);
    check(staleFix.esm_live_bearing_count == 0 &&
          staleFix.public_handle == selected.public_handle);
    // Once evidence age exceeds CONTACT_DROP_SEC the stale contact is removed.
    trio.tick(1.0);
    check(!trio.blue_contacts.contains(emitter.id));

    std::vector<game_esm::Bearing> rays{
        {1, 0, 0, 90, 1, 100, 4}, {2, miles::at(5, 0).lon, miles::at(0, -5).lat, 0, 1, 100, 100}};
    check(game_esm::select(rays).count == 1); // Short receiver cannot borrow reach.
    rays[0].limit = 5;
    check(game_esm::select(rays).count == 2);
    rays[1].degrees = 180;
    check(game_esm::select(rays).count == 1); // Behind receiver.
    rays[1].degrees = 90;
    check(game_esm::select(rays).count == 1);
    check(game_esm::measure(0, 1, 11, 1.1) == game_esm::measure(0, 1, 11, 1.9));

    // Eligibility is phase-local. A retained ray cannot supply a new cut.
    rays[1].degrees = 0;
    rays[1].time_sec = 1;
    check(game_esm::select(rays, 1).count == 1);
    check(std::abs(game_esm::screen_angle(30, 150) + 90) < 1e-8);
    check(std::abs(game_esm::screen_angle(60, 120)) < 1e-8);
    using game_esm::Emission;
    using game_esm::Generation;
    check(game_esm::generation("basic") == Generation::Basic);
    check(game_esm::emission("reduced") == Emission::Reduced);
    bool invalidProfile = false;
    try { (void)game_esm::emission("guess"); }
    catch (const std::runtime_error&) { invalidProfile = true; }
    check(invalidProfile);
    bool invalidReceiver = false;
    try { (void)game_esm::generation("guess"); }
    catch (const std::runtime_error&) { invalidReceiver = true; }
    check(invalidReceiver);
    Simulation intercept; miles::map = {};
    intercept.game_surface_horizon_scale_nm = 10;
    intercept.entities = {esmOne, emitter};
    auto& listener = intercept.entities[0];
    auto& source = intercept.entities[1];
    source.platform_source_id = 123;
    to_north(source.lat) = 0;
    to_east(source.lon) = 5.0;
    intercept.tick(1.0);
    check(intercept.blue_contacts.empty()); // no fitted transmitter
    source.radars.emplace_back();
    source.radars.front().emission = Emission::Reduced;
    intercept.tick(1.0);
    check(intercept.blue_contacts.empty()); // LPI: (1.2 - 1.0) x 20 nm
    listener.esm_generation = Generation::Enhanced; // (1.3 - 1.0) x 20 nm
    intercept.tick(1.0);
    const auto& report = intercept.blue_contacts.at(source.id);
    check(report.esm_live_bearing_count == 1 && report.kind == ContactKind::EsmLob);
    listener.esm_generation = Generation::Standard;
    source.radars.emplace_back(); // strongest emitting profile wins
    to_east(source.lon) = 24.0; // 1.2 x 20 nm surface horizon
    intercept.tick(1.0);
    check(report.esm_live_bearing_count == 1);
    to_east(source.lon) = 24.01;
    intercept.tick(1.0);
    check(report.esm_live_bearing_count == 0);
    to_east(source.lon) = 38.1; // (1.2 + 0.7) x 20 nm
    source.radars.back().emission = Emission::LongRangeAirSearch;
    intercept.tick(1.0);
    check(report.esm_live_bearing_count == 0);
    to_east(source.lon) = 37.9;
    intercept.tick(1.0);
    check(report.esm_live_bearing_count == 1);
    source.radar_damaged = true;
    intercept.tick(1.0);
    check(!source.radar_active); // damage suppresses emission before detection
    check(!source.radars.front().scan_due);
    check(report.esm_live_bearing_count == 0);

    // Receiver generation extends only the surface ESM horizon. It does not
    // change the active-radar horizon or the receiver's nominal equipment range.
    check(std::abs(game_esm::horizon_factor(Generation::Basic) - 1.10) < 1e-9);
    check(std::abs(game_esm::horizon_factor(Generation::Standard) - 1.20) < 1e-9);
    check(std::abs(game_esm::horizon_factor(Generation::Sixth) - 1.60) < 1e-9);
    check(std::abs(game_esm::horizon_factor(Generation::Enhanced) - 1.30) < 1e-9);
    Simulation generationRange; miles::map = {};
    generationRange.game_surface_horizon_scale_nm = 10.0;
    Entity generationListener = esmOne;
    generationListener.id = 21;
    generationListener.esm_range_nm = 100.0;
    generationListener.esm_generation = Generation::Basic;
    Entity generationEmitter = emitter;
    generationEmitter.id = 22;
    generationEmitter.platform_source_id = 123;
    generationEmitter.emcon_mode = EmconMode::Active;
    generationEmitter.radar_active = true;
    to_east(generationEmitter.lon) = 23.0;
    to_north(generationEmitter.lat) = 0.0;
    generationEmitter.radars.emplace_back();
    generationEmitter.radars.back().emission = Emission::Standard;
    generationRange.entities = {generationListener, generationEmitter};
    generationRange.tick(1.0);
    check(generationRange.blue_contacts.empty()); // Basic: 1.1 x 20 = 22 nm
    generationRange.entities[0].esm_generation = Generation::Standard;
    generationRange.tick(1.0);
    check(generationRange.blue_contacts.at(generationEmitter.id).esm_live_bearing_count == 1);
    to_east(generationRange.entities[1].lon) = 25.0;
    generationRange.entities[0].esm_generation = Generation::Enhanced;
    // Detection is probabilistic at the extended envelope. Advance independent
    // receiver scans until the deterministic per-scan roll produces a hit.
    generationRange.tick(1.0);
    for (int attempt = 0; attempt < 24 &&
         generationRange.blue_contacts.at(generationEmitter.id).esm_live_bearing_count != 1;
         ++attempt)
        generationRange.tick(1.0);
    check(generationRange.blue_contacts.at(generationEmitter.id).esm_live_bearing_count == 1);
    generationRange.entities[0].esm_generation = Generation::Standard;
    generationRange.tick(1.0);
    check(generationRange.blue_contacts.at(generationEmitter.id).esm_live_bearing_count == 0);

    // Every fitted receiver is evaluated independently against the phase's
    // active-emitter list. The short receiver is out of range; the long one
    // contributes the single platform bearing with its own sensor identity.
    Simulation individualReceivers; miles::map = {};
    Entity multiReceiver = esmOne;
    multiReceiver.id = 31;
    multiReceiver.esm_receivers.clear();
    ESMReceiverRuntime shortReceiver{};
    shortReceiver.sensor_id = 301;
    shortReceiver.nominal_range_nm = 10.0;
    shortReceiver.bearing_error_deg = 0.5;
    ESMReceiverRuntime longReceiver{};
    longReceiver.sensor_id = 302;
    longReceiver.nominal_range_nm = 100.0;
    longReceiver.bearing_error_deg = 1.0;
    multiReceiver.esm_receivers = {shortReceiver, longReceiver};
    Entity activeEmitter = emitter;
    activeEmitter.id = 32;
    activeEmitter.emcon_mode = EmconMode::Active;
    activeEmitter.radar_active = true;
    activeEmitter.platform_source_id = 123;
    activeEmitter.radars.clear();
    activeEmitter.radars.emplace_back();
    activeEmitter.radars.back().emission = Emission::Standard;
    to_east(activeEmitter.lon) = 20.0;
    to_north(activeEmitter.lat) = 0.0;
    individualReceivers.entities = {multiReceiver, activeEmitter};
    individualReceivers.tick(1.0);
    check(individualReceivers.blue_contacts.at(activeEmitter.id).esm_live_bearing_count == 1);
    check(individualReceivers.blue_contacts.at(activeEmitter.id).esm_receiver1_id == 302);
    check(individualReceivers.platform_contacts.at(Side::Blue).at(multiReceiver.id)
        .at(activeEmitter.id).esm_observations.size() == 1);
    check(individualReceivers.platform_contacts.at(Side::Blue).at(multiReceiver.id)
        .at(activeEmitter.id).esm_observations.front().receiver_sensor_id == 302);

    // ESM cadence is receiver-owned rather than tick-owned. A receiver that
    // is between observation boundaries must not refresh its evidence time.
    Simulation esmCadence; miles::map = {};
    Entity cadenceReceiver = multiReceiver;
    cadenceReceiver.id = 33;
    cadenceReceiver.esm_receivers = {longReceiver};
    cadenceReceiver.esm_receivers.front().scan_interval_sec = 3.0;
    Entity cadenceEmitter = activeEmitter;
    cadenceEmitter.id = 34;
    esmCadence.entities = {cadenceReceiver, cadenceEmitter};
    esmCadence.tick(1.0);
    check(esmCadence.blue_contacts.at(cadenceEmitter.id).last_evidence_sec == 1.0);
    check(esmCadence.entities[0].esm_receivers.front().scan_due);
    esmCadence.tick(1.0);
    check(!esmCadence.entities[0].esm_receivers.front().scan_due);
    check(esmCadence.blue_contacts.at(cadenceEmitter.id).last_evidence_sec == 1.0);
    esmCadence.tick(2.0);
    check(esmCadence.entities[0].esm_receivers.front().scan_due);
    check(esmCadence.blue_contacts.at(cadenceEmitter.id).last_evidence_sec == 4.0);

    // Between scheduled ESM scans, retained evidence remains current rather
    // than being interpreted as an emission loss. A failed due scan is the
    // point at which the live bearing is allowed to disappear.
    Simulation esmHoldBetweenScans; miles::map = {};
    Entity holdReceiver = cadenceReceiver;
    holdReceiver.id = 36;
    holdReceiver.esm_receivers.front().scan_interval_sec = 3.0;
    Entity holdEmitter = cadenceEmitter;
    holdEmitter.id = 37;
    esmHoldBetweenScans.entities = {holdReceiver, holdEmitter};
    esmHoldBetweenScans.tick(1.0);
    check(esmHoldBetweenScans.blue_contacts.at(holdEmitter.id).esm_live_bearing_count == 1);
    const size_t holdEventCount = esmHoldBetweenScans.events_for_side(Side::Blue).size();
    esmHoldBetweenScans.tick(1.0);
    check(esmHoldBetweenScans.blue_contacts.at(holdEmitter.id).esm_live_bearing_count == 1);
    check(esmHoldBetweenScans.events_for_side(Side::Blue).size() == holdEventCount);
    esmHoldBetweenScans.tick(1.0);
    check(esmHoldBetweenScans.blue_contacts.at(holdEmitter.id).esm_live_bearing_count == 1);
    check(esmHoldBetweenScans.events_for_side(Side::Blue).size() == holdEventCount);
    esmHoldBetweenScans.entities[1].emcon_mode = EmconMode::Passive;
    esmHoldBetweenScans.entities[1].radar_active = false;
    esmHoldBetweenScans.tick(1.0);
    check(esmHoldBetweenScans.blue_contacts.at(holdEmitter.id).esm_live_bearing_count == 0);
    // The old local sample must not resurrect on the following non-scan tick.
    const size_t lostEventCount = esmHoldBetweenScans.events_for_side(Side::Blue).size();
    esmHoldBetweenScans.tick(1.0);
    check(!esmHoldBetweenScans.entities[0].esm_receivers.front().scan_due);
    check(esmHoldBetweenScans.blue_contacts.at(holdEmitter.id).esm_live_bearing_count == 0);
    check(esmHoldBetweenScans.events_for_side(Side::Blue).size() == lostEventCount);

    // GR-014 platform knowledge remains organic. Detection alone must not copy
    // authoritative target classification, affiliation, or identity into the
    // observing platform's private record or the shared side picture.
    const auto& holdPlatformKnowledge = esmHoldBetweenScans.platform_contacts.at(Side::Blue)
        .at(holdReceiver.id).at(holdEmitter.id);
    check(!holdPlatformKnowledge.classified);
    check(holdPlatformKnowledge.contact_type == "unknown");
    check(holdPlatformKnowledge.affiliation == ContactAffiliation::Unknown);
    check(!holdPlatformKnowledge.platform_identified);
    check(!esmHoldBetweenScans.blue_contacts.at(holdEmitter.id).classified);
    check(esmHoldBetweenScans.blue_contacts.at(holdEmitter.id).contact_type == "unknown");

    // SONAR uses the same independent scheduling architecture even before
    // detailed acoustic detection/fusion is enabled.
    Simulation sonarCadence; miles::map = {};
    Entity sonarObserver{};
    sonarObserver.id = 35;
    sonarObserver.side = Side::Blue;
    SonarSensorRuntime cadenceSonar{};
    cadenceSonar.sensor_id = 401;
    cadenceSonar.passive_capable = true;
    cadenceSonar.scan_interval_sec = 4.0;
    sonarObserver.sonars.push_back(cadenceSonar);
    sonarCadence.entities.push_back(sonarObserver);
    sonarCadence.tick(1.0);
    check(sonarCadence.entities[0].sonars.front().scan_due);
    check(std::abs(sonarCadence.entities[0].sonars.front().next_scan_sec - 5.0) < 1e-9);
    sonarCadence.tick(1.0);
    check(!sonarCadence.entities[0].sonars.front().scan_due);
    sonarCadence.tick(3.0);
    check(sonarCadence.entities[0].sonars.front().scan_due);
    check(std::abs(sonarCadence.entities[0].sonars.front().next_scan_sec - 9.0) < 1e-9);

    // Sonar EMCON is per physical array and independent of radar EMCON.
    // Passive-capable arrays keep listening in active/intermittent modes;
    // active-only arrays transmit only when their own mode permits it.
    Simulation sonarModes; miles::map = {};
    Entity sonarPlatform{};
    sonarPlatform.id = 38;
    sonarPlatform.side = Side::Blue;
    sonarPlatform.emcon_mode = EmconMode::Passive; // Radar remains silent.
    SonarSensorRuntime passiveArray{};
    passiveArray.sensor_id = 410;
    passiveArray.passive_capable = true;
    passiveArray.operating_mode = EmconMode::Active;
    SonarSensorRuntime activeSilentArray{};
    activeSilentArray.sensor_id = 411;
    activeSilentArray.active_capable = true;
    activeSilentArray.operating_mode = EmconMode::Passive;
    SonarSensorRuntime activeArray{};
    activeArray.sensor_id = 413;
    activeArray.active_capable = true;
    activeArray.operating_mode = EmconMode::Active;
    SonarSensorRuntime dualArray{};
    dualArray.sensor_id = 412;
    dualArray.active_capable = true;
    dualArray.passive_capable = true;
    dualArray.operating_mode = EmconMode::Intermittent;
    dualArray.emcon_period_sec = 4.0;
    dualArray.emcon_duration_sec = 1.0;
    sonarPlatform.sonars = {passiveArray, activeSilentArray, activeArray, dualArray};
    sonarModes.entities.push_back(sonarPlatform);
    sonarModes.tick(1.0);
    const auto& modeSensors = sonarModes.entities[0].sonars;
    check(modeSensors[0].scan_due && !modeSensors[0].active_emitting);
    check(!modeSensors[1].scan_due && !modeSensors[1].active_emitting);
    check(modeSensors[2].scan_due && modeSensors[2].active_emitting);
    check(modeSensors[3].scan_due && !modeSensors[3].active_emitting);
    sonarModes.tick(2.0);
    check(sonarModes.entities[0].sonars[0].scan_due);
    check(sonarModes.entities[0].sonars[2].active_emitting);
    check(sonarModes.entities[0].sonars[2].scan_due);
    check(sonarModes.entities[0].sonars[3].active_emitting);
    check(sonarModes.entities[0].sonars[3].scan_due);
    check(!sonarModes.entities[0].sonars[1].scan_due);
    check(sonarModes.entities[0].sonars[2].operating_mode == EmconMode::Active);
    sonarModes.tick(1.0);
    check(!sonarModes.entities[0].sonars[3].active_emitting);
    check(sonarModes.entities[0].emcon_mode == EmconMode::Passive);

    // Radar EMCON is independently controllable per physical transmitter.
    Simulation radarModes; miles::map = {};
    Entity radarPlatform{};
    radarPlatform.id = 39;
    radarPlatform.side = Side::Blue;
    radarPlatform.emcon_mode = EmconMode::Passive;
    radarPlatform.radar_active = false;
    RadarSensorRuntime activeRadar{};
    activeRadar.sensor_id = 501;
    activeRadar.mode_overridden = true;
    activeRadar.operating_mode = EmconMode::Active;
    RadarSensorRuntime silentRadar{};
    silentRadar.sensor_id = 502;
    silentRadar.mode_overridden = true;
    silentRadar.operating_mode = EmconMode::Passive;
    RadarSensorRuntime intermittentRadar{};
    intermittentRadar.sensor_id = 503;
    intermittentRadar.mode_overridden = true;
    intermittentRadar.operating_mode = EmconMode::Intermittent;
    intermittentRadar.emcon_period_sec = 4.0;
    intermittentRadar.emcon_duration_sec = 1.0;
    radarPlatform.radars = {activeRadar, silentRadar, intermittentRadar};
    radarModes.entities.push_back(radarPlatform);
    radarModes.tick(1.0);
    check(radarModes.entities[0].radars[0].scan_due);
    check(radarModes.entities[0].radars[0].active_emitting);
    check(!radarModes.entities[0].radars[1].scan_due);
    check(!radarModes.entities[0].radars[1].active_emitting);
    check(!radarModes.entities[0].radars[2].scan_due);
    check(!radarModes.entities[0].radars[2].active_emitting);
    check(radarModes.entities[0].has_current_radar_emission());
    radarModes.tick(2.0);
    check(radarModes.entities[0].radars[2].active_emitting);
    check(radarModes.entities[0].radars[2].scan_due);
    check(radarModes.entities[0].radars[0].scan_due);
    check(!radarModes.entities[0].radars[1].scan_due);
    check(radarModes.entities[0].emcon_mode == EmconMode::Passive);

    // Operator EMCON commands address one physical sensor by stable ID.
    Simulation sensorOrders; miles::map = {};
    Entity sensorShip{};
    sensorShip.id = 390;
    sensorShip.side = Side::Blue;
    sensorShip.emcon_mode = EmconMode::Passive;
    RadarSensorRuntime commandRadar{};
    commandRadar.sensor_id = 65001;
    SonarSensorRuntime commandSonar{};
    commandSonar.sensor_id = 65002;
    commandSonar.active_capable = true;
    commandSonar.passive_capable = true;
    sensorShip.radars.push_back(commandRadar);
    sensorShip.sonars.push_back(commandSonar);
    sensorOrders.entities.push_back(sensorShip);
    CommandPacket radarSensorOrder{};
    radarSensorOrder.controlled_id = sensorShip.id;
    radarSensorOrder.set_sensor_emcon = 1;
    radarSensorOrder.sensor_family = SensorFamily::Radar;
    radarSensorOrder.sensor_id = 65001;
    radarSensorOrder.sensor_emcon = EmconMode::Active;
    sensorOrders.queue_command(Side::Blue, radarSensorOrder);
    CommandPacket sonarSensorOrder = radarSensorOrder;
    sonarSensorOrder.sensor_family = SensorFamily::Sonar;
    sonarSensorOrder.sensor_id = 65002;
    sonarSensorOrder.sensor_emcon = EmconMode::Intermittent;
    sensorOrders.queue_command(Side::Blue, sonarSensorOrder);
    sensorOrders.tick(1.0);
    check(sensorOrders.entities[0].radars[0].mode_overridden);
    check(sensorOrders.entities[0].radars[0].operating_mode == EmconMode::Active);
    check(sensorOrders.entities[0].radars[0].active_emitting);
    check(sensorOrders.entities[0].sonars[0].operating_mode == EmconMode::Intermittent);
    const auto sensorSnapshot = sensorOrders.build_snapshot(Side::Blue);
    check(sensorSnapshot.tracks[0].sensor_count == 2);
    check(sensorSnapshot.tracks[0].sensors[0].sensor_id == 65001);
    check(sensorSnapshot.tracks[0].sensors[1].sensor_id == 65002);

    // Issue #18: ship-level EMCON replaces applicable individual modes while
    // preserving passive-only receivers, scan cadence and other ships.
    Simulation shipEmcon; miles::map = {};
    auto makeEmconShip = [](uint32_t id, Side side) {
        Entity ship{}; ship.id = id; ship.side = side;
        ship.emcon_mode = EmconMode::Passive;
        RadarSensorRuntime radarA{}; radarA.sensor_id = id * 10 + 1;
        radarA.mode_overridden = true; radarA.operating_mode = EmconMode::Active;
        radarA.scan_interval_sec = 7.0;
        RadarSensorRuntime radarB{}; radarB.sensor_id = id * 10 + 2;
        radarB.mode_overridden = true; radarB.operating_mode = EmconMode::Intermittent;
        radarB.emcon_period_sec = 8.0; radarB.emcon_duration_sec = 2.0; radarB.scan_interval_sec = 11.0;
        ship.radars = {radarA, radarB};
        SonarSensorRuntime activeSonar{}; activeSonar.sensor_id = id * 10 + 3;
        activeSonar.active_capable = true; activeSonar.passive_capable = true;
        activeSonar.operating_mode = EmconMode::Intermittent;
        activeSonar.emcon_period_sec = 6.0; activeSonar.emcon_duration_sec = 1.5; activeSonar.scan_interval_sec = 4.0;
        SonarSensorRuntime passiveOnly{}; passiveOnly.sensor_id = id * 10 + 4;
        passiveOnly.passive_capable = true; passiveOnly.operating_mode = EmconMode::Passive; passiveOnly.scan_interval_sec = 9.0;
        ship.sonars = {activeSonar, passiveOnly};
        ESMReceiverRuntime passiveEsm{};
        passiveEsm.sensor_id = id * 10 + 5;
        passiveEsm.scan_interval_sec = 5.0;
        ship.esm_receivers.push_back(passiveEsm);
        return ship;
    };
    shipEmcon.entities = {makeEmconShip(700, Side::Blue), makeEmconShip(701, Side::Blue),
                          makeEmconShip(702, Side::Red), makeEmconShip(703, Side::Neutral)};
    CommandPacket shipEmconOrder{}; shipEmconOrder.controlled_id = 700;
    shipEmconOrder.emcon_order = emcon_order_for_mode(EmconMode::Active);
    shipEmcon.queue_command(Side::Blue, shipEmconOrder);
    CommandPacket redEmconOrder{}; redEmconOrder.controlled_id = 702;
    redEmconOrder.emcon_order = emcon_order_for_mode(EmconMode::Active);
    shipEmcon.queue_command(Side::Red, redEmconOrder);
    CommandPacket neutralEmconOrder{}; neutralEmconOrder.controlled_id = 703;
    neutralEmconOrder.emcon_order = emcon_order_for_mode(EmconMode::Intermittent);
    shipEmcon.queue_command(Side::Neutral, neutralEmconOrder);
    shipEmcon.tick(1.0);
    const Entity& activeShip = shipEmcon.entities[0];
    check(activeShip.emcon_mode == EmconMode::Active);
    check(!activeShip.radars[0].mode_overridden && !activeShip.radars[1].mode_overridden);
    check(activeShip.radars[0].operating_mode == EmconMode::Active && activeShip.radars[1].operating_mode == EmconMode::Active);
    check(activeShip.radars[0].active_emitting && activeShip.radars[1].active_emitting);
    check(activeShip.radars[0].scan_interval_sec == 7.0 && activeShip.radars[1].scan_interval_sec == 11.0);
    check(activeShip.radars[1].emcon_period_sec == 8.0 && activeShip.radars[1].emcon_duration_sec == 2.0);
    check(activeShip.sonars[0].operating_mode == EmconMode::Active && activeShip.sonars[0].active_emitting);
    check(activeShip.sonars[0].scan_interval_sec == 4.0 && activeShip.sonars[0].emcon_period_sec == 6.0 && activeShip.sonars[0].emcon_duration_sec == 1.5);
    check(activeShip.sonars[1].operating_mode == EmconMode::Passive && !activeShip.sonars[1].active_emitting);
    check(activeShip.sonars[1].scan_interval_sec == 9.0);
    check(shipEmcon.entities[1].emcon_mode == EmconMode::Passive && shipEmcon.entities[1].radars[0].mode_overridden);
    check(shipEmcon.entities[2].emcon_mode == EmconMode::Active && shipEmcon.entities[3].emcon_mode == EmconMode::Intermittent);

    auto findOwnEmconTrack = [](const SnapshotPacket& snapshot, uint64_t id) -> const TrackState* {
        for (size_t i = 0; i < snapshot.track_count; ++i) if (snapshot.tracks[i].id == id) return &snapshot.tracks[i];
        return nullptr;
    };
    auto activePicture = shipEmcon.build_snapshot(Side::Blue);
    const TrackState* activeTrack = findOwnEmconTrack(activePicture, 700);
    check(activeTrack != nullptr);
    check(summarize_ship_emcon(activeTrack->sensors, activeTrack->sensor_count) == EmconDisplayMode::Active);
    bool passiveEsmRetained = false;
    for (uint8_t i = 0; i < activeTrack->sensor_count; ++i) {
        const auto& sensor = activeTrack->sensors[i];
        if (sensor.family != SensorFamily::ESM) continue;
        passiveEsmRetained = true;
        check(sensor.mode == EmconMode::Passive && !sensor.controllable);
        check(sensor.sensor_id == 7005);
    }
    check(passiveEsmRetained);

    // An individual order remains independent and yields a derived Mixed state.
    CommandPacket oneSensorOff{}; oneSensorOff.controlled_id = 700; oneSensorOff.set_sensor_emcon = 1;
    oneSensorOff.sensor_family = SensorFamily::Radar; oneSensorOff.sensor_id = 7001;
    oneSensorOff.sensor_emcon = EmconMode::Passive;
    shipEmcon.queue_command(Side::Blue, oneSensorOff); shipEmcon.tick(0.1);
    auto mixedPicture = shipEmcon.build_snapshot(Side::Blue);
    const TrackState* mixedTrack = findOwnEmconTrack(mixedPicture, 700);
    check(mixedTrack != nullptr);
    check(summarize_ship_emcon(mixedTrack->sensors, mixedTrack->sensor_count) == EmconDisplayMode::Mixed);
    check(shipEmcon.entities[1].emcon_mode == EmconMode::Passive);

    // A subsequent master selection clears the override and synchronizes
    // applicable sensors; RED and NEUTRAL remain untouched.
    shipEmconOrder.emcon_order = emcon_order_for_mode(EmconMode::Passive);
    shipEmcon.queue_command(Side::Blue, shipEmconOrder); shipEmcon.tick(0.1);
    const Entity& passiveShip = shipEmcon.entities[0];
    check(passiveShip.emcon_mode == EmconMode::Passive);
    check(!passiveShip.radars[0].mode_overridden && !passiveShip.radars[1].mode_overridden);
    check(passiveShip.radars[0].operating_mode == EmconMode::Passive && passiveShip.radars[1].operating_mode == EmconMode::Passive);
    check(passiveShip.sonars[0].operating_mode == EmconMode::Passive && passiveShip.sonars[1].operating_mode == EmconMode::Passive);
    auto passivePicture = shipEmcon.build_snapshot(Side::Blue);
    const TrackState* passiveTrack = findOwnEmconTrack(passivePicture, 700);
    check(passiveTrack != nullptr);
    check(summarize_ship_emcon(passiveTrack->sensors, passiveTrack->sensor_count) == EmconDisplayMode::Passive);
    check(shipEmcon.entities[2].emcon_mode == EmconMode::Active && shipEmcon.entities[3].emcon_mode == EmconMode::Intermittent);

    // Intermittent applies the configured platform/sonar cycles without
    // changing equipment scan intervals or individual cycle settings.
    shipEmconOrder.emcon_order = emcon_order_for_mode(EmconMode::Intermittent);
    shipEmcon.queue_command(Side::Blue, shipEmconOrder);
    shipEmcon.tick(0.1);
    const Entity& intermittentShip = shipEmcon.entities[0];
    check(intermittentShip.emcon_mode == EmconMode::Intermittent);
    check(!intermittentShip.radars[0].mode_overridden && !intermittentShip.radars[1].mode_overridden);
    check(intermittentShip.radars[0].operating_mode == EmconMode::Intermittent &&
          intermittentShip.radars[1].operating_mode == EmconMode::Intermittent);
    check(intermittentShip.sonars[0].operating_mode == EmconMode::Intermittent);
    auto intermittentPicture = shipEmcon.build_snapshot(Side::Blue);
    const TrackState* intermittentTrack = findOwnEmconTrack(intermittentPicture, 700);
    check(intermittentTrack != nullptr);
    check(summarize_ship_emcon(intermittentTrack->sensors, intermittentTrack->sensor_count) == EmconDisplayMode::Intermittent);
    check(std::abs(intermittentShip.sonars[0].emcon_elapsed_sec - 0.1) < 1e-9);
    check(intermittentShip.radars[1].scan_interval_sec == 11.0 &&
          intermittentShip.radars[1].emcon_period_sec == 8.0 &&
          intermittentShip.radars[1].emcon_duration_sec == 2.0);
    check(intermittentShip.sonars[0].scan_interval_sec == 4.0 &&
          intermittentShip.sonars[0].emcon_period_sec == 6.0 &&
          intermittentShip.sonars[0].emcon_duration_sec == 1.5);

    // Exercise the actual merchant catalog, including IDs that cannot fit
    // in uint16_t. Use the exact ID published by the side snapshot, as the
    // client does, to issue independent neutral sensor orders.
    Simulation merchantOrders; miles::map = {};
    check(miles::load(merchantOrders, HARPOON_TEST_DATABASE, std::filesystem::path(HARPOON_SOURCE_DIR)));
    const auto merchantPicture = merchantOrders.build_snapshot(Side::Neutral);
    std::vector<uint32_t> merchantIds;
    for (size_t i = 0; i < merchantPicture.track_count; ++i) {
        const auto& own = merchantPicture.tracks[i];
        if (own.solution != ContactSolution::Exact || own.is_missile) continue;
        check(own.side == Side::Neutral);
        check(own.radar_active);
        check(own.sensor_count > 0);
        check(own.sensors[0].family == SensorFamily::Radar);
        check(own.sensors[0].sensor_id == 999000019u);
        check(own.sensors[0].controllable);
        merchantIds.push_back(static_cast<uint32_t>(own.id));
    }
    check(merchantIds.size() == 38);
    auto merchantEmitting = [&](uint32_t id) {
        for (const auto& e : merchantOrders.entities)
            if (e.id == id) return e.has_current_radar_emission();
        check(false);
        return false;
    };
    // The wire codec must preserve the entire 32-bit ID as well.
    const auto merchantBytes = encode_snapshot(merchantPicture);
    SnapshotPacket merchantDecoded;
    check(decode_snapshot(merchantBytes.data(), merchantBytes.size(), merchantDecoded));
    check(merchantDecoded.tracks[0].sensors[0].sensor_id == 999000019u);
    CommandPacket merchantOrder{};
    merchantOrder.controlled_id = merchantIds.front();
    merchantOrder.target_heading_deg = merchantDecoded.tracks[0].heading_deg;
    merchantOrder.target_speed_kts = merchantDecoded.tracks[0].speed_kts;
    merchantOrder.set_sensor_emcon = 1;
    merchantOrder.sensor_family = SensorFamily::Radar;
    merchantOrder.sensor_id = merchantDecoded.tracks[0].sensors[0].sensor_id;
    merchantOrder.sensor_emcon = EmconMode::Passive;
    merchantOrders.queue_command(Side::Blue, merchantOrder);
    merchantOrders.tick(0.1);
    check(merchantEmitting(merchantIds.front()));
    merchantOrders.queue_command(Side::Neutral, merchantOrder);
    merchantOrders.tick(0.1);
    check(!merchantEmitting(merchantIds.front()));
    check(merchantEmitting(merchantIds.back()));
    const auto merchantOffPicture = merchantOrders.build_snapshot(Side::Neutral);
    check(!merchantOffPicture.tracks[0].radar_active);
    check(merchantOffPicture.tracks[0].sensors[0].mode == EmconMode::Passive);
    check(!merchantOffPicture.tracks[0].sensors[0].emitting);
    merchantOrder.sensor_emcon = EmconMode::Active;
    merchantOrders.queue_command(Side::Neutral, merchantOrder);
    merchantOrders.tick(0.1);
    check(merchantEmitting(merchantIds.front()));
    const auto merchantOnPicture = merchantOrders.build_snapshot(Side::Neutral);
    check(merchantOnPicture.tracks[0].radar_active);
    check(merchantOnPicture.tracks[0].sensors[0].mode == EmconMode::Active);
    check(merchantOnPicture.tracks[0].sensors[0].emitting);

    // Each observing platform owns a separate custody log. Detection by the
    // second ship contributes to the fused side picture without fabricating a
    // local detection record for the first ship (or vice versa).
    Simulation platformCustody; miles::map = {};
    Entity custodyA = multiReceiver;
    custodyA.id = 44; // This pair hears the emitter in its first Tactical Turn.
    to_east(custodyA.lon) = -10.0;
    Entity custodyB = multiReceiver;
    custodyB.id = 42;
    to_east(custodyB.lon) = 10.0;
    Entity custodyTarget = activeEmitter;
    custodyTarget.id = 43;
    to_east(custodyTarget.lon) = 20.0;
    custodyTarget.emcon_mode = EmconMode::Active;
    custodyTarget.radar_active = true;
    platformCustody.entities = {custodyA, custodyB, custodyTarget};
    platformCustody.tick(1.0);
    const auto& blueLogs = platformCustody.platform_contacts.at(Side::Blue);
    check(blueLogs.count(custodyA.id) == 1);
    check(blueLogs.count(custodyB.id) == 1);
    check(blueLogs.at(custodyA.id).count(custodyTarget.id) == 1);
    check(blueLogs.at(custodyB.id).count(custodyTarget.id) == 1);
    check(platformCustody.blue_contacts.count(custodyTarget.id) == 1);
    // Silence ship A's receiver. Ship B continues to refresh the shared side
    // contact; ship A's own evidence timestamp is not falsely refreshed.
    const double custodyAEvidence =
        blueLogs.at(custodyA.id).at(custodyTarget.id).last_evidence_sec;
    platformCustody.entities[0].esm_receivers.clear();
    platformCustody.entities[0].esm_range_nm = 0.0;
    platformCustody.tick(1.0);
    check(platformCustody.blue_contacts.count(custodyTarget.id) == 1);
    check(platformCustody.platform_contacts.at(Side::Blue).at(custodyA.id)
        .at(custodyTarget.id).last_evidence_sec == custodyAEvidence);
    check(platformCustody.platform_contacts.at(Side::Blue).at(custodyB.id)
        .at(custodyTarget.id).last_evidence_sec == platformCustody.sim_time);

    // An intermittent transmitter in its off interval is absent from the
    // phase-local emission list, so no ESM receiver is evaluated against it.
    individualReceivers.entities[1].emcon_mode = EmconMode::Passive;
    individualReceivers.entities[1].radar_active = false;
    individualReceivers.tick(1.0);
    check(individualReceivers.blue_contacts.at(activeEmitter.id).last_evidence_sec == 1.0);
    Simulation basic; miles::map = {};
    basic.entities = {esmOne, esmTwo, emitter};
    basic.entities[0].esm_generation = Generation::Basic;
    basic.tick(1.0);
    check(basic.blue_contacts.at(emitter.id).kind == ContactKind::EsmLob);
    basic.entities[0].esm_generation = Generation::Standard;
    basic.tick(1.0);
    check(basic.blue_contacts.at(emitter.id).kind == ContactKind::PassiveFix);

    Simulation cadence; miles::map = {};
    cadence.entities = {fusionRadar, esmTwo, emitter};
    cadence.tick(1.0);
    const auto& primary = cadence.blue_contacts.at(emitter.id);
    const double firstX = east(primary.estimated_lon);
    for (int i = 0; i < 4; ++i) {
        cadence.tick(1.0);
        check(primary.kind == ContactKind::ActiveRadar && primary.last_update_sec == 1.0);
        check(std::abs(east(primary.estimated_lon) - firstX) < 1e-3 && primary.esm_live_bearing_count == 2);
        check(primary.last_evidence_sec == cadence.sim_time);
    }
    for (double& r : cadence.entities[0].radars[0].surface_detection_nm) r = 0;
    cadence.tick(1.0);
    // A missed scan preserves the existing radar solution during its
    // configured grace period, while fresh passive evidence keeps arriving.
    check(primary.kind == ContactKind::ActiveRadar && primary.last_update_sec == 1.0);
    check(primary.last_evidence_sec == 6.0);
    cadence.tick(55.0);
    check(primary.kind == ContactKind::ActiveRadar && primary.last_update_sec == 1.0);
    check(primary.last_evidence_sec == 61.0);
    cadence.tick(1.0);
    check(primary.kind == ContactKind::PassiveFix && primary.last_update_sec == 62.0);
    cadence.tick(1.0);
    check(primary.kind == ContactKind::PassiveFix);
    for (int i = 0; i < 181; ++i) fusionScenario.tick(1.0);
    check(radarOnly.kind == ContactKind::ActiveRadar && radarOnly.esm_bearing_count == 0);
    check(radarOnly.esm_sensor1_id == 0 && radarOnly.esm_lob_max_range_nm == 0);

    // Expiry still emits a side-local loss event if the underlying entity
    // has been removed. No authoritative identity is sent to the client.
    Simulation removedContact; miles::map = {};
    removedContact.entities.push_back(esmOne);
    removedContact.entities.push_back(emitter);
    removedContact.tick(1.0);
    check(removedContact.blue_contacts.count(emitter.id) == 1);
    removedContact.entities.pop_back();
    removedContact.tick(1.0);
    check(removedContact.blue_contacts.at(emitter.id).esm_live_bearing_count == 0);
    check(removedContact.blue_contacts.at(emitter.id).classified);
    check(removedContact.blue_contacts.at(emitter.id).contact_type == "emitter");
    removedContact.tick(180.0);
    check(removedContact.blue_contacts.empty());
    const auto& removedEvents = removedContact.events_for_side(Side::Blue);
    check(removedEvents.back().text.find("LOST EMITTER-001") != std::string::npos);
    check(removedEvents.back().text.find("ENTITY #") == std::string::npos);

    // The client event stream must be complete, ordered, side-isolated and
    // bounded. The server diagnostic stream remains authoritative and may
    // include hidden truth; no such text is forwarded to opponents.
    Simulation eventScenario; miles::map = {};
    eventScenario.log_side_sensor_event(
        Side::Blue, "BLUE: CONTACT-001 acquired", "TRUE: hidden red name");
    eventScenario.log_side_sensor_event(
        Side::Red, "RED: CONTACT-001 acquired", "TRUE: hidden blue name");
    eventScenario.log_side_sensor_event(
        Side::Blue, "BLUE: CONTACT-002 acquired", "TRUE: second hidden name");
    const auto& blueEvents = eventScenario.events_for_side(Side::Blue);
    const auto& redEvents = eventScenario.events_for_side(Side::Red);
    check(blueEvents.size() == 2);
    check(redEvents.size() == 1);
    check(blueEvents[0].sequence == 1 && blueEvents[1].sequence == 2);
    check(redEvents[0].sequence == 1);
    check(blueEvents[0].text.find("CONTACT-001") != std::string::npos);
    check(blueEvents[1].text.find("CONTACT-002") != std::string::npos);
    check(blueEvents[0].text.find("hidden red name") == std::string::npos);
    check(redEvents[0].text.find("hidden blue name") == std::string::npos);
    eventScenario.log_event("EMCON: [BLUE] Own ship turned radar ON");
    check(eventScenario.events_for_side(Side::Blue).size() == 3);
    check(eventScenario.events_for_side(Side::Red).size() == 1);
    eventScenario.log_event("LAUNCH: [RED] True attacker fired at hidden ship name");
    check(eventScenario.events_for_side(Side::Red).size() == 1);

    // Authoritative entity IDs must not be displayed as target numbers in
    // client-facing rejection diagnostics. Use side-local track designators.
    SideContact identified{};
    identified.target_id = 5;
    identified.track_number = 3;
    identified.contact_type = "unknown";
    eventScenario.blue_contacts[5] = identified;
    eventScenario.log_event(
        "WEAPON RELEASE REJECTED: [BLUE] No positional track on target #5");
    check(eventScenario.events_for_side(Side::Blue).back().text.find("CONTACT-003") !=
          std::string::npos);
    check(eventScenario.events_for_side(Side::Blue).back().text.find("target #5") ==
          std::string::npos);
    eventScenario.log_event(
        "WEAPON RELEASE REJECTED: [BLUE] Invalid or unavailable assigned target #99");
    check(eventScenario.events_for_side(Side::Blue).back().text.find("unavailable contact") !=
          std::string::npos);
    check(eventScenario.events_for_side(Side::Blue).back().text.find("target #99") ==
          std::string::npos);

    // Actual scenario sensor acquisition messages must not publish the
    // authoritative scenario entity ID before the contact designation.
    for (const auto& event : scenario.events_for_side(Side::Blue)) {
        check(event.text.find("ACQUIRED #") == std::string::npos);
        check(event.text.find("ESM [BLUE]: #") == std::string::npos);
    }
    for (const auto& event : scenario.events_for_side(Side::Red)) {
        check(event.text.find("ACQUIRED #") == std::string::npos);
        check(event.text.find("ESM [RED]: #") == std::string::npos);
    }
    for (size_t i = 0; i < Simulation::CLIENT_EVENT_HISTORY_LIMIT + 10; ++i)
        eventScenario.queue_side_event(Side::Blue, "safe event");
    const auto& bounded = eventScenario.events_for_side(Side::Blue);
    check(bounded.size() == Simulation::CLIENT_EVENT_HISTORY_LIMIT);
    for (size_t i = 1; i < bounded.size(); ++i)
        check(bounded[i].sequence == bounded[i - 1].sequence + 1);

    // Missile-borne active-radar seekers emit only at their catalogue phase.
    // The seeker emission enters the same ESM signal path as platform radar,
    // but does not turn on the missile's platform-radar state.
    {
        Entity missile{};
        missile.id = 9901;
        missile.is_missile = true;
        missile.alive = true;
        missile.vertical.domain = OperatingDomain::Air;
        missile.missile_seeker.active_radar = true;
        missile.missile_seeker.activation_phase =
            MissileSeekerActivationPhase::TerminalAcquisition;
        missile.missile_seeker.terminal_activation_range_nm = 5.0;
        missile.update_missile_seeker_emission(12.0);
        check(!missile.missile_seeker_emitting);
        check(!missile.radar_active);
        missile.update_missile_seeker_emission(4.9);
        check(missile.missile_seeker_emitting);
        check(!missile.radar_active);

        std::vector<Entity> seekers{missile};
        std::vector<GamePlatformEnvironment> environment{
            evaluate_platform_environment(seekers.front().vertical)};
        const auto emitting = game_sensor_availability::prepare(seekers, environment, 1.0);
        check(emitting.radar_emissions.count(missile.id) == 1);
        check(emitting.radar_emissions.at(missile.id).size() == 1);

        seekers.front().missile_seeker_emitting = false;
        const auto silent = game_sensor_availability::prepare(seekers, environment, 2.0);
        check(silent.radar_emissions.count(missile.id) == 0);

        // Non-radiating seekers never create an ESM emitter, even in terminal range.
        seekers.front().missile_seeker.active_radar = false;
        seekers.front().missile_seeker_emitting = false;
        seekers.front().update_missile_seeker_emission(0.1);
        check(!seekers.front().missile_seeker_emitting);
        const auto non_radiating = game_sensor_availability::prepare(
            seekers, environment, 3.0);
        check(non_radiating.radar_emissions.count(missile.id) == 0);

        // Launch and midcourse activation phases are supported independently.
        seekers.front().missile_seeker.active_radar = true;
        seekers.front().missile_seeker.activation_phase =
            MissileSeekerActivationPhase::Launch;
        seekers.front().update_missile_seeker_emission(30.0);
        check(seekers.front().missile_seeker_emitting);
        seekers.front().missile_seeker_emitting = false;
        seekers.front().missile_seeker.activation_phase =
            MissileSeekerActivationPhase::Midcourse;
        seekers.front().missile_seeker.midcourse_activation_distance_nm = 10.0;
        seekers.front().missile_distance_travelled_nm = 9.0;
        seekers.front().update_missile_seeker_emission(30.0);
        check(!seekers.front().missile_seeker_emitting);
        seekers.front().missile_distance_travelled_nm = 10.0;
        seekers.front().update_missile_seeker_emission(30.0);
        check(seekers.front().missile_seeker_emitting);
        seekers.front().alive = false;
        seekers.front().update_missile_seeker_emission(1.0);
        check(!seekers.front().missile_seeker_emitting);
    }

    // GR-014 Step 3: missile seeker emissions use the complete ESM receiver
    // path, including receiver cadence, terrain/horizon/range and the same
    // probabilistic detection curve as radar. ESM remains bearing-only.
    {
        Entity observer{};
        observer.id = 9910;
        observer.side = Side::Blue;
        observer.alive = true;
        observer.vertical.domain = OperatingDomain::Surface;
        ESMReceiverRuntime receiver{};
        receiver.sensor_id = 77;
        receiver.nominal_range_nm = 100.0;
        receiver.bearing_error_deg = 1.0;
        receiver.scan_interval_sec = 1.0;
        receiver.generation = game_esm::Generation::Standard;
        observer.esm_receivers.push_back(receiver);

        Entity missile{};
        missile.id = 9911;
        missile.side = Side::Red;
        missile.is_missile = true;
        missile.alive = true;
        missile.vertical.domain = OperatingDomain::Air;
        to_east(missile.lon) = 10.0;
        missile.missile_seeker_emitting = true;
        check(!missile.radar_active);

        std::vector<Entity> platforms{observer, missile};
        std::vector<GamePlatformEnvironment> platform_conditions;
        for (const auto& platform : platforms)
            platform_conditions.push_back(evaluate_platform_environment(platform.vertical));
        const auto availability = game_sensor_availability::prepare(
            platforms, platform_conditions, 1.0);
        check(availability.radar_emissions.count(missile.id) == 1);
        check(availability.receivers_for(observer.id).size() == 1);

        const GameDetectionEnvironment esm_environment{
            OperatingDomain::Surface, OperatingDomain::Air, true,
            1.0, 1.0, 1000.0};
        const auto pair_availability = game_sensor_availability::evaluate_pair(
            esm_environment, false);
        const auto detected = game_sensor_detection::evaluate_pair(
            platforms[0], platforms[1], 10.0, 1.0, esm_environment,
            pair_availability, availability);
        check(detected.esm.size() == 1);
        check(detected.radar.empty());
        check(detected.esm.front().observer == observer.id);
        check(detected.esm.front().receiver_sensor_id == receiver.sensor_id);
        check(detected.esm.front().detection_probability > 0.9);
        check(detected.esm.front().detection_roll <
            detected.esm.front().detection_probability);
        check(detected.esm.front().time_sec == 1.0);

        // GR-020: a weapon radar is heard on every scan, even at the outer edge.
        ESMReceiverRuntime edge_receiver = receiver;
        edge_receiver.scan_due = true;
        for (const double edge_time : {2.0, 200.0, 2000.0}) {
            const auto edge = esm_sensor::detect(
            observer, missile, edge_receiver, availability.radar_emissions.at(missile.id),
                100.0, edge_time, esm_environment, pair_availability);
            check(edge.has_value() && edge->detection_probability == 1.0);
        }

        // Without an active seeker emission, the same receiver cannot detect
        // the missile. No launcher radar or hidden missile identity is inferred.
        auto silent_platforms = platforms;
        silent_platforms[1].missile_seeker_emitting = false;
        const auto silent_availability = game_sensor_availability::prepare(
            silent_platforms, platform_conditions, 2.0);
        check(silent_availability.radar_emissions.count(missile.id) == 0);
        const auto silent_detection = game_sensor_detection::evaluate_pair(
            silent_platforms[0], silent_platforms[1], 10.0, 2.0,
            esm_environment, pair_availability, silent_availability);
        check(silent_detection.esm.empty());

        // Step 5 end-to-end: an emitting missile body observed by both sensor
        // families goes through the ordinary Simulation sensor phase. The
        // side track keeps the radar position and only the geometrically
        // compatible seeker LOB; no missile-specific tracker is invoked.
        Simulation correlatedMissile; miles::map = {};
        Entity combinedObserver = observer;
        combinedObserver.emcon_mode = EmconMode::Active;
        combinedObserver.radar_active = true;
        RadarSensorRuntime airSearch{};
        airSearch.sensor_id = 78;
        airSearch.air_search = true;
        airSearch.scan_interval_sec = 1.0;
        for (double& range : airSearch.air_detection_nm) range = 100.0;
        combinedObserver.radars = {airSearch};
        Entity combinedMissile = missile;
        combinedMissile.target_id = combinedObserver.id;
        combinedMissile.fuel_remaining_nm = 100.0;
        combinedMissile.missile_seeker.active_radar = true;
        combinedMissile.missile_seeker.activation_phase =
            MissileSeekerActivationPhase::Launch;
        correlatedMissile.entities = {combinedObserver, combinedMissile};
        correlatedMissile.tick(1.0);
        check(correlatedMissile.last_contact_phases == std::vector<ContactProcessingPhase>({
            ContactProcessingPhase::DetectionAndEvidence,
            ContactProcessingPhase::IndividualPlatformKnowledge,
            ContactProcessingPhase::SideKnowledgeAndFusion,
            ContactProcessingPhase::TrackManagement}));
        const auto& correlated = correlatedMissile.blue_contacts.at(combinedMissile.id);
        check(correlated.kind == ContactKind::ActiveRadar);
        check(correlated.esm_live_bearing_count == 1);
        const auto& local = correlatedMissile.platform_contacts.at(Side::Blue)
            .at(combinedObserver.id).at(combinedMissile.id);
        check(local.radar_observations.size() == 1);
        check(local.esm_observations.size() == 1);
    }

    // ---- Sensor-to-track regressions (GR-008, GR-011 to GR-014) ----

    // Bearing-only sonar evidence never replaces a held active-echo position.
    {
        Simulation echoes; miles::map = {};
        Entity listener{};
        listener.id = 9950; listener.side = Side::Blue;
        SonarSensorRuntime array{};
        array.sensor_id = 95; array.active_capable = array.passive_capable = true;
        array.active_range_nm = 12.0; array.passive_range_nm = 40.0; // Echoes come and go at 30 nm.
        array.surface_search = true; array.scan_interval_sec = 15.0;
        array.operating_mode = EmconMode::Active;
        listener.sonars = {array};
        Entity target{};
        target.id = 9951; target.side = Side::Red; to_east(target.lon) = 30.0; target.speed_kts = 5.0;
        target.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Noisy;
        target.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Medium;
        echoes.entities = {listener, target};
        bool located = false;
        int bearing_only_scans = 0;
        for (int i = 0; i < 1800; ++i) {
            echoes.tick(1.0);
            const auto it = echoes.blue_contacts.find(target.id);
            if (it == echoes.blue_contacts.end()) continue;
            located = located || it->second.kind == ContactKind::ActiveSonarEcho;
            if (!located) continue;
            check(it->second.kind == ContactKind::ActiveSonarEcho);
            check(geo::distance(geo::estimated(it->second), echoes.entities[1]) < 3.0);
            const auto& c = it->second;
            if (c.last_evidence_sec == echoes.sim_time && c.last_update_sec < echoes.sim_time)
                ++bearing_only_scans;
        }
        check(located && bearing_only_scans > 0); // The missed-echo case really occurred.
    }

    // Established radar tracks are predicted, so a fast target does not trail.
    {
        Simulation fast; miles::map = {};
        Entity observer{};
        observer.id = 9960; observer.side = Side::Blue; observer.emcon_mode = EmconMode::Active;
        RadarSensorRuntime radar{};
        radar.sensor_id = 96; radar.air_search = true; radar.scan_interval_sec = 5.0;
        for (auto& value : radar.air_detection_nm) value = 100.0;
        observer.radars = {radar};
        Entity target{};
        target.id = 9961; target.side = Side::Red; target.vertical.domain = OperatingDomain::Air;
        to_east(target.lon) = 60.0; target.heading_deg = 270.0; target.speed_kts = 1500.0;
        fast.entities = {observer, target};
        double between_x = 0.0;
        for (int i = 0; i < 1000; ++i) {
            fast.tick(0.1);
            const auto it = fast.blue_contacts.find(target.id);
            if (i < 300 || it == fast.blue_contacts.end()) continue;
            check(geo::distance(geo::estimated(it->second), fast.entities[1]) < 1.0);
            if (i > 300) check(east(it->second.estimated_lon) != between_x); // Advances every tick.
            between_x = east(it->second.estimated_lon);
        }
        check(fast.blue_contacts.count(target.id) == 1);
    }

    // Two ESM ships on a steady emitter: the fix does not flap, held
    // bearings are applied once, and real silence still ends it at once.
    {
        Simulation esm; miles::map = {};
        auto listener = [](uint32_t id, double x) {
            Entity e{};
            e.id = id; e.side = Side::Blue; to_east(e.lon) = x;
            ESMReceiverRuntime receiver{};
            receiver.sensor_id = 106; receiver.nominal_range_nm = 30.0;
            e.esm_receivers = {receiver};
            return e;
        };
        Entity emitter{};
        emitter.id = 9972; emitter.side = Side::Red; to_north(emitter.lat) = 25.0;
        emitter.emcon_mode = EmconMode::Active;
        esm.entities = {listener(9970, -10.0), listener(9971, 10.0), emitter};
        for (int i = 0; i < 3000; ++i) {
            esm.tick(0.1);
            if (i < 100) continue;
            const auto& c = esm.blue_contacts.at(emitter.id);
            check(c.kind == ContactKind::PassiveFix && c.esm_live_bearing_count == 2);
            check(c.uncertainty_major_nm > 0.06); // Held geometry adds no accuracy.
            check(std::hypot(east(c.estimated_lon), north(c.estimated_lat) - 25.0) < 3.0 * c.uncertainty_major_nm);
        }
        esm.entities[2].emcon_mode = EmconMode::Passive;
        esm.tick(1.0);
        check(esm.blue_contacts.at(emitter.id).esm_live_bearing_count == 0);
    }

    // An active echo is used even while two ESM bearings are held, and the
    // published kind does not alternate between the two sources.
    {
        Simulation both; miles::map = {};
        auto listener = [](uint32_t id, double x) {
            Entity e{};
            e.id = id; e.side = Side::Blue; to_east(e.lon) = x;
            ESMReceiverRuntime receiver{};
            receiver.sensor_id = 97; receiver.nominal_range_nm = 40.0;
            receiver.scan_interval_sec = 20.0;
            e.esm_receivers = {receiver};
            return e;
        };
        Entity pinger = listener(9980, -10.0);
        SonarSensorRuntime array{};
        array.sensor_id = 98; array.active_capable = true; array.active_range_nm = 60.0;
        array.surface_search = true; array.scan_interval_sec = 5.0;
        array.operating_mode = EmconMode::Active;
        pinger.sonars = {array};
        Entity emitter{};
        emitter.id = 9982; emitter.side = Side::Red; to_north(emitter.lat) = 15.0;
        emitter.speed_kts = 25.0; emitter.heading_deg = 90.0;
        emitter.emcon_mode = EmconMode::Active;
        emitter.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Large;
        both.entities = {pinger, listener(9981, 10.0), emitter};
        int echoes_used = 0, echoes_ignored = 0, kind_changes = 0;
        ContactKind previous = ContactKind::None;
        for (int i = 0; i < 600; ++i) {
            both.tick(1.0);
            const auto it = both.blue_contacts.find(emitter.id);
            if (it == both.blue_contacts.end() || i < 60) continue;
            const auto& c = it->second;
            if (previous != ContactKind::None && c.kind != previous) ++kind_changes;
            previous = c.kind;
            const bool pinged = std::any_of(c.active_sonar_observations.begin(),
                c.active_sonar_observations.end(), [&](const SonarObservation& echo) {
                    return echo.time_sec == both.sim_time;
                });
            if (pinged) ++(c.last_position_sec == both.sim_time ? echoes_used : echoes_ignored);
        }
        check(echoes_used > 50 && echoes_ignored == 0);
        check(kind_changes <= 3); // Not once per ping.
        // Motion comes from echoes and passive fixes too, not only from radar.
        const auto& c = both.blue_contacts.at(emitter.id);
        check(c.motion_known && std::abs(c.estimated_speed_kts - 25.0) < 6.0);
        check(std::abs(std::remainder(c.estimated_heading_deg - 90.0, 360.0)) < 20.0);
    }

    // A sonar bearing is published as its own line of bearing. It never
    // borrows ESM provenance, and expiry of old ESM bearings leaves it intact.
    {
        Simulation sonar_only; miles::map = {};
        Entity listener{};
        listener.id = 9985; listener.side = Side::Blue;
        ESMReceiverRuntime receiver{};
        receiver.sensor_id = 97; receiver.nominal_range_nm = 40.0;
        listener.esm_receivers = {receiver};
        SonarSensorRuntime array{};
        array.sensor_id = 98; array.passive_capable = true; array.passive_range_nm = 40.0;
        array.surface_search = true; array.scan_interval_sec = 5.0;
        listener.sonars = {array};
        Entity target{};
        target.id = 9986; target.side = Side::Red; to_east(target.lon) = 15.0;
        target.doctrine.value[static_cast<size_t>(DoctrineField::Radio)] = static_cast<uint8_t>(EmconMode::Passive); target.doctrine_own |= doctrine_bit(DoctrineField::Radio); // GR-124.
        target.emcon_mode = EmconMode::Active;
        target.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Loud;
        sonar_only.entities = {listener, target};
        for (int i = 0; i < 30; ++i) sonar_only.tick(1.0);
        const auto& c = sonar_only.blue_contacts.at(target.id);
        check(c.kind == ContactKind::EsmLob && c.esm_bearing_count == 1);
        sonar_only.entities[1].emcon_mode = EmconMode::Passive;
        for (int i = 0; i < 400; ++i) {
            sonar_only.tick(1.0);
            if (c.kind != ContactKind::SonarBearing) continue;
            check(angular_error_deg(c.lob_bearing_deg, 90.0) < 5.0);
            const auto packet = sonar_only.build_snapshot(Side::Blue);
            for (size_t t = 0; t < packet.track_count; ++t) {
                if (packet.tracks[t].id != c.public_handle) continue;
                check(packet.tracks[t].solution == ContactSolution::BearingOnly);
                check(packet.tracks[t].esm_bearing_count == 0);
                check(packet.tracks[t].esm_receiver1_id == 0);
                check(angular_error_deg(packet.tracks[t].bearing_deg, 90.0) < 5.0);
            }
        }
        check(c.kind == ContactKind::SonarBearing && c.esm_bearing_count == 0);
    }

    // Radar errors vary between scans, average out, and are reproducible.
    {
        Entity observer{}, target{};
        observer.id = 9990; target.id = 9991; to_east(target.lon) = 20.0;
        observer.radar_active = true;
        RadarSensorRuntime radar{};
        radar.sensor_id = 99; radar.surface_search = true;
        for (auto& value : radar.surface_detection_nm) value = 200.0;
        radar.scan_due = true;
        observer.radars = {radar};
        const GameDetectionEnvironment open{OperatingDomain::Surface, OperatingDomain::Surface,
            true, 1.0, 1.0, 1000.0};
        const auto pair = game_sensor_availability::evaluate_pair(open, false);
        double sum = 0.0, low = 1.0, high = -1.0;
        int hits = 0;
        for (int scan = 1; scan <= 400; ++scan) {
            radar.scheduled_scan_sec = scan * 5.0;
            const auto look = [&](double now) {
                return radar_sensor::detect(
                    observer, target, radar, 20.0, now, open, pair);
            };
            const auto first = look(scan * 5.0), again = look(scan * 5.0 + 0.3);
            check(first.has_value() == again.has_value());
            if (!first) continue;
            check(first->measured_range_nm == again->measured_range_nm);
            const double error = first->measured_range_nm - 20.0;
            sum += error; ++hits;
            low = std::min(low, error); high = std::max(high, error);
        }
        check(hits > 200 && std::abs(sum / hits) < 0.03);
        check(low < -0.15 && low >= -0.2 && high > 0.15 && high <= 0.2);
    }

    // An acoustic intercept receiver hears a ping beyond the sonar's own reach.
    // It gives a bearing on an emitter, never range, domain or identity.
    {
        Simulation intercept; miles::map = {};
        Entity listener{};
        listener.id = 9700; listener.side = Side::Blue;
        SonarSensorRuntime receiver{};
        receiver.sensor_id = 60; receiver.passive_capable = true;
        receiver.passive_range_nm = 15.0; receiver.acoustic_intercept = true;
        receiver.scan_interval_sec = 5.0;
        listener.sonars = {receiver};
        Entity pinger{};
        pinger.id = 9701; pinger.side = Side::Red; to_east(pinger.lon) = 12.0;
        SonarSensorRuntime active{};
        active.sensor_id = 61; active.active_capable = true; active.active_range_nm = 8.0;
        active.surface_search = true; active.operating_mode = EmconMode::Passive;
        pinger.sonars = {active};
        intercept.entities = {listener, pinger};
        for (int i = 0; i < 60; ++i) intercept.tick(1.0);
        check(intercept.blue_contacts.empty()); // Silent sonar.
        intercept.entities[1].sonars[0].operating_mode = EmconMode::Active;
        for (int i = 0; i < 60; ++i) intercept.tick(1.0);
        check(intercept.blue_contacts.count(pinger.id) == 1);
        const auto& c = intercept.blue_contacts.at(pinger.id);
        check(c.kind == ContactKind::SonarBearing);
        check(c.fcs_quality == FireControlQuality::BearingOnly);
        check(angular_error_deg(c.lob_bearing_deg, 90.0) <= 1.0);
        check(c.contact_type == "emitter" && !c.platform_identified);
        check(c.affiliation == ContactAffiliation::Unknown);
        check(intercept.red_contacts.empty()); // 12 nm is beyond an 8 nm sonar.
        check(intercept.contact_progress()[0].evidence == "intercept");
        // Beyond twice the sonar's reach there is nothing to hear.
        Simulation far = Simulation{};
        to_east(intercept.entities[1].lon) = 14.0;
        intercept.entities[1].sonars[0].active_range_nm = 6.0;
        far.entities = intercept.entities;
        for (int i = 0; i < 60; ++i) far.tick(1.0);
        check(far.blue_contacts.empty());
    }

    // Visual detection: sighting classifies, recognition identifies, and
    // affiliation stays with the operator (GR-016).
    {
        const auto lookout_at = [](double target_x, OperatingDomain domain, bool missile = false) {
            Simulation sim; miles::map = {};
            Entity watcher{};
            watcher.id = 9710; watcher.side = Side::Blue;
            watcher.visual_sensors = {VisualSensorRuntime{}};
            Entity target{};
            target.id = 9711; target.side = Side::Red; to_east(target.lon) = target_x;
            target.vertical.domain = domain;
            target.is_submarine = domain == OperatingDomain::Submerged;
            target.is_missile = missile;
            target.radar_signature = RadarSignature::Large;
            std::snprintf(target.name, sizeof(target.name), "SS Neverskink");
            sim.entities = {watcher, target};
            return sim;
        };
        auto run = [](Simulation& sim, int seconds) {
            for (int i = 0; i < seconds; ++i) sim.tick(1.0);
        };
        auto far = lookout_at(14.0, OperatingDomain::Surface);
        run(far, 60);
        check(far.blue_contacts.count(9711) == 1);
        const auto& c = far.blue_contacts.at(9711);
        check(c.kind == ContactKind::VisualSighting && c.contact_type == "surface");
        check(!c.platform_identified && c.affiliation == ContactAffiliation::Unknown);
        check(std::hypot(east(c.estimated_lon) - 14.0, north(c.estimated_lat)) < 5.0);
        check(far.contact_progress()[0].text ==
              "CONTACT 01 > SKUNK 01 > not identified (UNKNOWN)");
        const auto before = far.build_snapshot(Side::Blue);
        for (size_t i = 0; i < before.track_count; ++i)
            check(std::string(before.tracks[i].label).find("Neverskink") == std::string::npos);
        for (const auto& event : far.events_for_side(Side::Blue))
            check(event.text.find("Neverskink") == std::string::npos);
        // Close in: identified, still not assigned to a side.
        to_east(far.entities[1].lon) = 3.0;
        run(far, 400);
        check(c.platform_identified && c.affiliation == ContactAffiliation::Unknown);
        check(far.contact_progress()[0].text ==
              "CONTACT 01 > SKUNK 01 > SS Neverskink (UNKNOWN)");
        int announced = 0;
        for (const auto& event : far.events_for_side(Side::Blue))
            announced += event.text.find("IDENTIFIED [BLUE]: SKUNK-001 is SS Neverskink") != std::string::npos;
        check(announced == 1);
        // Identification survives the target opening the range again.
        to_east(far.entities[1].lon) = 14.0;
        run(far, 60);
        check(c.platform_identified);

        auto beyond = lookout_at(19.0, OperatingDomain::Surface);
        run(beyond, 120);
        check(beyond.blue_contacts.empty());
        auto rain = lookout_at(9.0, OperatingDomain::Surface);
        rain.game_sensor_environment.rain = "moderate";
        run(rain, 120);
        check(rain.blue_contacts.empty());
        auto dived = lookout_at(1.0, OperatingDomain::Submerged);
        run(dived, 120);
        check(dived.blue_contacts.empty());
        auto aircraft = lookout_at(2.0, OperatingDomain::Air);
        run(aircraft, 60);
        check(aircraft.blue_contacts.count(9711) == 1);
        check(aircraft.blue_contacts.at(9711).contact_type == "air");

        // At periscope depth only the optic sees; submerged, nothing does.
        for (const bool optic : {false, true}) {
            auto periscope = lookout_at(5.0, OperatingDomain::Surface);
            periscope.entities[0].is_submarine = true;
            periscope.entities[0].vertical.domain = OperatingDomain::Periscope;
            periscope.entities[0].visual_sensors[0].lookout = !optic;
            run(periscope, 60);
            check(periscope.blue_contacts.empty() == !optic);
        }
    }

    // GR-021: rulebook visual detection.
    {
        namespace sight = game_visual;
        // Continuous ranges match the rounded tables to half a unit.
        struct Row { double calculated, table; };
        for (const Row& row : {Row{sight::surface_to_surface_kyd(0, 1, 60), 23.0},  // Battleship sees a cruiser.
                Row{sight::surface_to_surface_kyd(3, 4, 70), 14.5}, Row{sight::surface_to_surface_kyd(6, 0, 30), 6.5},
                Row{sight::surface_to_surface_kyd(5, 5, 10), 1.5}, Row{sight::air_to_surface_kyd(0, 70), 36.0},
                Row{sight::air_to_surface_kyd(5, 40), 11.0}, Row{sight::to_aircraft_kyd(true, 60), 5.0},
                Row{sight::to_aircraft_kyd(false, 50), 2.0}})
            check(std::abs(row.calculated - row.table) <= 0.5);
        check(sight::surface_to_surface_kyd(2, sight::PERISCOPE, 80) == 3.0);
        check(sight::surface_to_surface_kyd(sight::PERISCOPE, sight::PERISCOPE, 80) == 1.5);
        check(sight::air_to_surface_kyd(sight::PERISCOPE, 100) == 6.0);
        // At 23 kyd visibility a throw of 58 sees 17 kyd, short of 19.8.
        check(std::abs(sight::detection_chance(17.0, 23.0) - 0.75) < 1e-9);
        check(sight::detection_chance(19.8, 23.0) < 0.58 && sight::detection_chance(15.5, 23.0) == 1.0);
        check(std::abs(sight::detection_chance(23.0, 23.0) - 0.10) < 1e-9 && sight::detection_chance(23.1, 23.0) == 0.0);
        check(std::abs(sight::detection_chance(23.0, 23.0, 0.20) - 0.30) < 1e-9); // Cued.
        double last = 1.0;
        for (double d = 0.0; d < 60.0; d += 0.05) {
            const double now = sight::detection_chance(d, 47.0);
            check(now <= last + 1e-12); last = now;
        }
        // Size classes, and the modifiers that move along the visibility rows.
        check(sight::size_class(57000) == 0 && sight::size_class(9500) == 1 && sight::size_class(3200) == 2);
        check(sight::shift_visibility(30, 2, 70) == 50.0 && sight::shift_visibility(60, 3, 70) == 70.0);
        check(sight::shift_visibility(80, 3, 70) == 80.0 && sight::shift_visibility(100, -2) == 80.0);
        check(sight::shift_visibility(2, -1) == 2.0);
        check(sight::periscope_chance(3, false, false) == 0.25 && std::abs(sight::periscope_chance(3, true, true) - 0.50) < 1e-9);
        check(sight::periscope_chance(7, true, true) == 0.0);
        // Classification example: a six at 16.2 kyd in 60% visibility gives type, not class.
        check(!sight::class_identified(0.75, 16.2, 20.5, true, 60, false)); // GR-025: needs a 9.
        check(sight::class_identified(0.85, 16.2, 20.5, true, 60, false));
        check(!sight::class_identified(0.99, 16.2, 20.5, false, 60, false)); // Hull down.
        // A helicopter identifies every ship in visual range by day, and alongside even at night.
        check(sight::identified_from_air(12.9, 19.2, true) && !sight::identified_from_air(13.5, 19.2, true));
        check(!sight::identified_from_air(4.0, 19.2, false) && sight::identified_from_air(2.0, 19.2, false));
        check(!sight::identified_from_air(2.0, 1.5, true)); // Not what it cannot see.
        for (const bool night : {false, true}) for (const uint32_t ship_id : {5u, 3u}) for (const double nm : {0.5, 4.0}) for (const uint32_t helicopter_id : {100u, 101u, 102u, 103u}) {
            Simulation sim; miles::map = {};
            const std::filesystem::path root = HARPOON_SOURCE_DIR;
            check(miles::load(sim, (root / "tests/scenarios/norwegian_sea_large.json").string().c_str(), root));
            sim.sighting.night = night;
            if (night) sim.sighting.visibility_percent = 30.0;
            Entity helicopter, ship;
            for (const auto& e : sim.entities) { if (e.id == 7) helicopter = e; if (e.id == ship_id) ship = e; }
            helicopter.id = helicopter_id; helicopter.side = Side::Blue;
            to_east(helicopter.lon) = to_north(helicopter.lat) = to_north(ship.lat) = 0.0; to_east(ship.lon) = nm;
            for (Entity* e : {&helicopter, &ship}) { e->speed_kts = 0.0; e->ordered_speed_kts = 0.0; e->route.clear(); }
            ship.weapon_inventory.clear();
            sim.entities = {helicopter, ship};
            for (int i = 0; i < 60; ++i) sim.tick(0.5);
            const auto view = sim.build_snapshot(Side::Blue);
            const auto track = std::find_if(view.tracks.begin(), view.tracks.begin() + view.track_count, [&](const TrackState& t) { return t.side != Side::Blue || t.id != helicopter_id; });
            check(track != view.tracks.begin() + view.track_count);
            const bool close = !night || nm < 1.0;
            check((track->platform_identified != 0) == close);
            check(!close || track->affiliation == (ship_id == 5 ? ContactAffiliation::Neutral : ContactAffiliation::Hostile));
        }

        // Sun and moon against published events.
        check(std::abs(sight::sun_altitude_deg(sight::parse_utc("2024-03-20T12:07:00Z"), 0, 0) - 90.0) < 1.0);
        check(std::abs(sight::sun_altitude_deg(sight::parse_utc("2024-06-20T12:02:00Z"), 60, 0) - 53.4) < 0.5);
        check(sight::sun_altitude_deg(sight::parse_utc("2024-12-21T18:00:00Z"), 61.3, 2.9) < -6.0);
        check(sight::moon_lit_fraction(sight::parse_utc("2024-04-08T18:21:00Z")) < 0.03); // Solar eclipse.
        check(sight::moon_lit_fraction(sight::parse_utc("2025-03-14T06:55:00Z")) > 0.97); // Lunar eclipse.
        for (const char* wrong : {"yesterday", "2024-13-01T00:00Z", "2024-01-01T00:00:00+02:00"}) {
            bool refused = false;
            try { sight::parse_utc(wrong); } catch (const std::exception&) { refused = true; }
            check(refused);
        }
        // Light and weather give the rulebook visibility.
        using nlohmann::json;
        const auto visibility = [](const json& environment, const json& time, const char* rain) {
            const auto c = game_visual::Conditions::parse(environment, time);
            return c.visibility(c.is_night(0, 61.3, 2.9), rain, 0);
        };
        const json none = json::object();
        check(visibility(none, none, "none") == 100 && visibility(none, none, "moderate") == 10);
        check(visibility({{"light", "night"}}, none, "none") == 30 && visibility({{"light", "night"}}, none, "light") == 5);
        check(visibility({{"light", "night"}, {"moon", "full"}}, none, "none") == 50);
        check(visibility({{"visibility_percent", 60}}, none, "heavy") == 60);
        check(visibility(none, {{"start_time_utc", "2025-03-14T00:00:00Z"}}, "none") == 50); // Full moon, midnight.
        check(visibility(none, {{"start_time_utc", "2025-03-14T12:00:00Z"}}, "none") == 100);

        // Clouds: broken cover, steep, slanting and shallow lines of sight.
        const auto sky = game_visual::Conditions::parse({{"clouds", {{{"cover", "broken"}, {"base_m", 1000.0}, {"top_m", 2000.0}}}}}, none);
        check(sky.gap_chance(3000, 0, 1000) == 0.25 && sky.gap_chance(3000, 0, 2000) == 0.125);
        check(std::abs(sky.gap_chance(3000, 0, 9000) - 0.25 / 3) < 1e-12);
        check(sky.gap_chance(1500, 0, 100) == 0.0 && sky.gap_chance(500, 0, 9000) == 1.0);

        // Whole simulation: how many of many lookouts see the target in one turn.
        const auto share = [](double x, auto adjust) {
            int seen = 0;
            constexpr int trials = 300;
            for (int i = 0; i < trials; ++i) {
                Simulation sim; miles::map = {};
                Entity watcher{}, target{};
                watcher.id = 20000 + 2 * i; watcher.side = Side::Blue;
                watcher.visual_sensors = {VisualSensorRuntime{}};
                target.id = watcher.id + 1; target.side = Side::Red; to_east(target.lon) = x; target.speed_kts = 0.0;
                target.radar_signature = RadarSignature::Large;
                adjust(sim, watcher, target);
                sim.entities = {watcher, target};
                sim.tick(0.01);
                seen += !sim.blue_contacts.empty();
            }
            return seen / static_cast<double>(trials);
        };
        const double nm = game_visual::NM_PER_KYD;
        const auto moving = [](Simulation&, Entity&, Entity& target) { target.speed_kts = 12.0; };
        check(share(25.0 * nm, moving) == 1.0);                         // Class A from class B: 38 kyd.
        check(std::abs(share(32.5 * nm, moving) - 0.5) < 0.1);
        check(share(39.0 * nm, moving) == 0.0);
        const auto still = [](Simulation&, Entity&, Entity&) {};
        check(share(35.0 * nm, still) == 0.0 && share(35.0 * nm, moving) > 0.1); // Barely moving: one row down.
        const auto night = [](bool flash) { return [flash](Simulation& sim, Entity&, Entity& target) {
            sim.sighting.night = true; target.speed_kts = 12.0; if (flash) target.show_flash(3, 0.0); }; };
        check(share(15.0 * nm, night(false)) == 0.0 && share(15.0 * nm, night(true)) == 1.0);
        const auto mast = [](int sea) { return [sea](Simulation& sim, Entity&, Entity& target) {
            sim.sea_state = sea; target.vertical.domain = OperatingDomain::Periscope; target.is_submarine = true; }; };
        check(std::abs(share(1.0, mast(1)) - 0.5) < 0.1 && share(1.0, mast(7)) == 0.0);
        check(share(3.0, mast(0)) == 0.0);
        const auto formation = [](Simulation&, Entity& watcher, Entity& target) {
            watcher.vertical.domain = target.vertical.domain = OperatingDomain::Air;
            watcher.vertical.altitude_m = target.vertical.altitude_m = 2000.0;
        };
        check(share(3.5, formation) > 0.1 && share(4.5, formation) == 0.0); // 8 kyd is 3.95 nm.
        const auto overcast = [&](Simulation& sim, Entity& watcher, Entity& target) {
            formation(sim, watcher, target);
            watcher.vertical.altitude_m = 5000.0;
            sim.sighting.clouds = {{1.0, 3000.0, 4000.0}};
        };
        check(share(1.0, overcast) == 0.0);

        // At night nobody can name a ship without night vision; contact is then
        // kept for as long as the target stays in sight.
        for (const bool low_light : {false, true}) {
            Simulation sim; miles::map = {};
            sim.sighting.night = true; sim.sighting.moon_lit = 1.0;
            Entity watcher{}, target{};
            watcher.id = 21000; watcher.side = Side::Blue;
            watcher.visual_sensors = {VisualSensorRuntime{}};
            watcher.visual_sensors[0].night_vision = low_light;
            target.id = 21001; target.side = Side::Red; to_east(target.lon) = 3.0;
            target.radar_signature = RadarSignature::Large;
            sim.entities = {watcher, target};
            for (int i = 0; i < 1800; ++i) {
                sim.tick(1.0);
                if (i > 10) check(sim.sim_time - sim.blue_contacts.at(21001).last_evidence_sec <= 10.0);
            }
            check(sim.blue_contacts.at(21001).platform_identified == low_light);
        }
    }

    // Catalogue roles reach the runtime: HF/DF never hears radar, intercept
    // receivers are recognized, and every crewed platform has a lookout.
    {
        const std::filesystem::path root(HARPOON_SOURCE_DIR);
        Simulation loaded; miles::map = {};
        const auto scenario = root / "tests/scenarios/norwegian_sea_large.json";
        check(miles::load(loaded, scenario.string().c_str(), std::filesystem::path(HARPOON_SOURCE_DIR)));
        int hf_only = 0, intercept_receivers = 0, optics = 0;
        for (const auto& entity : loaded.entities) {
            check(!entity.visual_sensors.empty() && entity.visual_sensors[0].lookout);
            if (entity.id > 10 && !entity.land_base) continue; // Counts are for the first group; the others came later.
            for (const auto& receiver : entity.esm_receivers) hf_only += !receiver.radar_band;
            for (const auto& sonar : entity.sonars) intercept_receivers += sonar.acoustic_intercept;
            for (const auto& visual : entity.visual_sensors) optics += !visual.lookout && !visual.needs_a_cue;
        }
        check(hf_only == 1 && intercept_receivers == 2 && optics == 3);

        Simulation listening; miles::map = {};
        Entity listener{};
        listener.id = 9720; listener.side = Side::Blue;
        ESMReceiverRuntime receiver{};
        receiver.sensor_id = 1502; receiver.nominal_range_nm = 500.0;
        receiver.radar_band = false;
        listener.esm_receivers = {receiver};
        Entity emitter{};
        emitter.id = 9721; emitter.side = Side::Red; to_east(emitter.lon) = 5.0;
        emitter.emcon_mode = EmconMode::Active;
        listening.entities = {listener, emitter};
        for (int i = 0; i < 60; ++i) listening.tick(1.0);
        check(listening.blue_contacts.empty());
        listening.entities[0].esm_receivers[0].radar_band = true;
        for (int i = 0; i < 60; ++i) listening.tick(1.0);
        check(listening.blue_contacts.count(emitter.id) == 1);
    }

    // GR-018: climb and dive follow physical limits and level off as ordered.
    {
        namespace vm = game_vertical_motion;
        const auto settle = [](GameVerticalState& state, const vm::Limits& limits,
                               double speed_mps, double dt, double limit_sec) {
            double fastest = 0.0, previous = vm::elevation_m(state);
            for (double t = 0.0; t < limit_sec; t += dt) {
                vm::advance(state, limits, speed_mps, dt);
                const double now = vm::elevation_m(state);
                fastest = std::max(fastest, std::abs(now - previous) / dt);
                previous = now;
                if (now == *state.ordered_elevation_m) return std::pair{t + dt, fastest};
            }
            return std::pair{-1.0, fastest};
        };
        const auto boat = vm::submarine_limits(400.0);
        double slow_time = 0.0;
        for (const double knots : {5.0, 20.0}) {
            GameVerticalState state{};
            state.domain = OperatingDomain::Periscope;
            state.depth_m = vm::PERISCOPE_DEPTH_M;
            state.em_mast_deployed = true;
            state.ordered_elevation_m = -200.0;
            const auto [seconds, fastest] = settle(state, boat, units::knots_to_mps(knots), 0.1, 2000.0);
            check(seconds > 0.0 && state.depth_m == 200.0 && state.vertical_rate_mps == 0.0);
            check(fastest <= units::knots_to_mps(knots) * 0.208 + 1e-6);
            check(state.domain == OperatingDomain::Submerged && !state.em_mast_deployed);
            if (slow_time > 0.0) check(seconds < slow_time / 2.0); // Speed drives the planes.
            slow_time = seconds;
        }
        // Tick length does not change the outcome, and neither overshoots.
        for (const double dt : {0.05, 1.0}) {
            GameVerticalState state{};
            state.domain = OperatingDomain::Air;
            state.altitude_m = 150.0;
            state.ordered_elevation_m = 1000.0;
            const auto limits = vm::aircraft_limits(3000.0, 7.0);
            const auto [seconds, fastest] = settle(state, limits, 40.0, dt, 400.0);
            check(std::abs(seconds - 850.0 / 7.0) < 10.0 && fastest <= 7.0 + 1e-6);
            check(*state.altitude_m == 1000.0);
        }
        // No order, no motion: scenario states are left exactly as authored.
        GameVerticalState idle{};
        idle.domain = OperatingDomain::Submerged;
        vm::advance(idle, boat, 5.0, 1.0);
        check(idle.domain == OperatingDomain::Submerged && idle.depth_m == 0.0);
    }

    // GR-018 through player orders: limits, masts, and privacy.
    {
        Simulation dive; miles::map = {};
        Entity boat{};
        boat.id = 9800; boat.side = Side::Blue; boat.is_submarine = true;
        boat.max_speed_kts = 30.0; boat.speed_kts = 10.0;
        boat.vertical.domain = OperatingDomain::Submerged; boat.vertical.depth_m = 60.0;
        boat.vertical_limits = game_vertical_motion::submarine_limits(300.0);
        Entity watcher{};
        watcher.id = 9801; watcher.side = Side::Red; to_east(watcher.lon) = 3.0;
        watcher.visual_sensors = {VisualSensorRuntime{}};
        dive.entities = {boat, watcher};
        const auto order = [&](std::optional<float> elevation, MastOrder mast, uint32_t id = 9800) {
            CommandPacket command{};
            command.controlled_id = id;
            command.target_heading_deg = 0.0f; command.target_speed_kts = 10.0f;
            command.set_elevation = elevation ? 1 : 0;
            command.target_elevation_m = elevation.value_or(0.0f);
            command.mast_order = mast;
            dive.queue_command(Side::Blue, command);
            dive.tick(1.0);
        };
        const auto run = [&](int seconds) { for (int i = 0; i < seconds; ++i) dive.tick(1.0); };
        auto& state = dive.entities[0].vertical;
        order(std::nullopt, MastOrder::Raise);
        check(!state.em_mast_deployed); // Too deep.
        order(-18.0f, MastOrder::Preserve);
        check(state.domain == OperatingDomain::Submerged); // Takes time.
        run(240);
        check(state.depth_m == 18.0 && state.domain == OperatingDomain::Periscope);
        order(std::nullopt, MastOrder::Raise);
        check(state.em_mast_deployed && state.electromagnetic_exposed());
        {
            CommandPacket fast{};
            fast.controlled_id = 9800; fast.target_speed_kts = 20.0f;
            dive.queue_command(Side::Blue, fast);
            dive.tick(1.0);
            check(!state.em_mast_deployed && dive.entities[0].speed_kts == 20.0);
            fast.mast_order = MastOrder::Raise;
            dive.queue_command(Side::Blue, fast);
            dive.tick(1.0);
            check(!state.em_mast_deployed);
        }
        check(dive.red_contacts.empty());
        order(0.0f, MastOrder::Preserve);
        run(240);
        check(state.domain == OperatingDomain::Surface && dive.red_contacts.count(9800) == 1);
        order(-9000.0f, MastOrder::Preserve); // Held at the limit.
        run(900);
        check(state.depth_m == 300.0 && !state.em_mast_deployed);
        order(std::numeric_limits<float>::quiet_NaN(), MastOrder::Preserve); // Rejected.
        check(state.ordered_elevation_m == -300.0);
        // The owner sees depth; an opponent never does.
        const auto own = dive.build_snapshot(Side::Blue);
        check(own.tracks[0].elevation_controllable == 1 && own.tracks[0].elevation_m == -300.0f);
        order(0.0f, MastOrder::Preserve);
        run(1200);
        const auto theirs = dive.build_snapshot(Side::Red);
        for (size_t i = 0; i < theirs.track_count; ++i) {
            if (theirs.tracks[i].id == watcher.id) continue;
            check(theirs.tracks[i].elevation_controllable == 0 && theirs.tracks[i].max_elevation_m == 0.0f);
            check(theirs.tracks[i].elevation_m == 0.0f && theirs.tracks[i].min_elevation_m == 0.0f);
        }
    }

    // GR-018 stage 2: physical horizon, clutter, height finding, masts.
    {
        namespace alt = game_radar_altitude;
        // The formula reproduces the Harpoon V 5.2.8 table to within 6%.
        const auto horizon = [](double a, double b) {
            return 8.8 * (std::sqrt(a / GAME_HORIZON_REFERENCE_HEIGHT_M) +
                          std::sqrt(b / GAME_HORIZON_REFERENCE_HEIGHT_M));
        };
        struct Row { double a, b, table; };
        for (const Row& row : {Row{40, 500, 65}, Row{30, 5000, 170}, Row{40, 30, 26}, Row{20, 20, 19},
                               Row{30, 500, 60}, Row{10000, 10000, 445}, Row{10, 30, 19}})
            check(std::abs(horizon(row.a, row.b) / row.table - 1.0) < 0.06);
        // Sea state 3, doubled for a ship: 10 against second-generation 5.
        check(alt::very_low_air_search_factor(3, 2, false) == 0.40);
        check(alt::very_low_air_search_factor(3, 2, true) == 1.0);
        check(alt::very_low_air_search_factor(9, 1, false) == 0.0);
        check(alt::generation_from_text("Early 1960s") == 2 && alt::generation_from_text("Late 1970s") == 3);
        check(alt::generation_from_text("unknown") == 3);

        const auto look = [&](double altitude, double range, int sea, bool air, bool surface, bool height) {
            Simulation sim; miles::map = {};
            sim.game_surface_horizon_scale_nm = 8.8;
            sim.sea_state = sea;
            Entity ship{};
            ship.id = 9900; ship.side = Side::Blue; ship.radar_active = true;
            ship.emcon_mode = EmconMode::Active;
            RadarSensorRuntime radar{};
            radar.sensor_id = 77; radar.air_search = air; radar.surface_search = surface;
            radar.height_finding = height; radar.generation = 2;
            for (auto& value : radar.air_detection_nm) value = 100.0;
            for (auto& value : radar.surface_detection_nm) value = 50.0;
            ship.radars = {radar};
            Entity plane{};
            plane.id = 9901; plane.side = Side::Red; to_east(plane.lon) = range;
            plane.contact_type = "air";
            plane.vertical.domain = OperatingDomain::Air; plane.vertical.altitude_m = altitude;
            sim.entities = {ship, plane};
            for (int i = 0; i < 40; ++i) sim.tick(1.0);
            return sim;
        };
        check(look(3000, 60, 3, true, false, false).blue_contacts.size() == 1);
        check(look(25, 60, 3, true, false, false).blue_contacts.empty());  // Below the horizon.
        check(look(25, 10, 3, true, false, false).blue_contacts.size() == 1);
        check(look(25, 10, 7, true, false, false).blue_contacts.empty());  // Lost in sea clutter.
        check(look(3000, 10, 7, true, false, false).blue_contacts.size() == 1);
        check(look(25, 4, 3, false, true, false).blue_contacts.size() == 1); // One tenth of 50 nm.
        check(look(25, 6, 3, false, true, false).blue_contacts.empty());
        check(look(3000, 4, 3, false, true, false).blue_contacts.empty());
        // Overhead at 100 nm slant range is out of reach even at zero ground range.
        check(look(200000, 0.5, 0, true, false, false).blue_contacts.empty());

        // Only a 3D radar reports height, and it reports a measurement.
        const auto flat = look(3000, 40, 3, true, false, false).build_snapshot(Side::Blue);
        const auto tall = look(3000, 40, 3, true, false, true).build_snapshot(Side::Blue);
        for (const auto* shot : {&flat, &tall}) {
            check(shot->track_count == 2);
            const auto& track = shot->tracks[0].solution == ContactSolution::Exact ? shot->tracks[1] : shot->tracks[0];
            const bool measured = shot == &tall;
            check(track.elevation_known == (measured ? 1 : 0));
            if (measured) {
                check(track.elevation_m != 3000.0f);
                check(std::abs(track.elevation_m - 3000.0) <= alt::height_error_limit_m(41.0));
            } else check(track.elevation_m == 0.0f);
        }

        // A mast is a stealthy target, and disappears above sea state 4.
        for (const int sea : {4, 5}) {
            Simulation sim; miles::map = {};
            sim.sea_state = sea;
            Entity ship{};
            ship.id = 9910; ship.side = Side::Blue; ship.radar_active = true;
            ship.emcon_mode = EmconMode::Active;
            RadarSensorRuntime radar{};
            radar.sensor_id = 78; radar.surface_search = true;
            for (auto& value : radar.surface_detection_nm) value = 50.0;
            radar.surface_detection_nm[4] = 5.0;
            ship.radars = {radar};
            Entity boat{};
            boat.id = 9911; boat.side = Side::Red; boat.is_submarine = true; to_east(boat.lon) = 4.0;
            boat.vertical.domain = OperatingDomain::Periscope;
            boat.vertical.em_mast_deployed = true;
            boat.vertical.mast_exposed_sec = 180.0;
            sim.entities = {ship, boat};
            for (int i = 0; i < 40; ++i) sim.tick(1.0);
            check(sim.blue_contacts.size() == (sea == 4 ? 1u : 0u));
        }
    }

    // GR-020: radar clutter, ducting and electronic support.
    {
        namespace alt = game_radar_altitude;
        // Worked example: second-generation SPS-10, sea state 3, jungle behind
        // the target: 9 - 5 = 4, half range.
        check(alt::clutter_factor(alt::surface_search_sea_clutter(3), 0, alt::land_clutter("heavy_woods"), 2) == 0.50);
        // Only the strongest source counts.
        check(alt::clutter_factor(4, 8, 6, 1) == alt::clutter_factor(0, 8, 0, 1));
        check(alt::rain_clutter("light") == 2 && alt::rain_clutter("torrential") == 11);
        // Duct tables: Small observer against Medium, and the periscope corner.
        using Duct = alt::RadarDuct;
        check(std::abs(alt::ducted_line_of_sight_nm(Duct::Evaporative, 20, 30) - 55.0) < 1e-9);
        check(std::abs(alt::ducted_line_of_sight_nm(Duct::Surface, 20, 30) - 115.0) < 1e-9);
        check(std::abs(alt::ducted_line_of_sight_nm(Duct::Surface, 1, 1) - 17.0) < 1e-9);
        check(std::abs(alt::ducted_line_of_sight_nm(Duct::Surface, 90, 90) - 145.0) < 1e-9);

        // Worked ES examples through the detector.
        using game_esm::Emission; using game_esm::Generation;
        const auto heard = [](double range, double horizon, double duct, Generation generation, Emission emission) {
            Entity observer{}, target{};
            observer.id = 1; target.id = 2; to_east(target.lon) = range;
            ESMReceiverRuntime receiver{};
            receiver.sensor_id = 5; receiver.nominal_range_nm = 500.0; receiver.generation = generation;
            receiver.scan_due = true;
            GameDetectionEnvironment air{OperatingDomain::Surface, OperatingDomain::Surface, true, 1.0, 1.0, horizon};
            air.ducted_horizon_nm = duct;
            const auto pair = game_sensor_availability::evaluate_pair(air, false);
            // A weapon radar is heard every time, which isolates range.
            return esm_sensor::detect(observer, target, receiver,
                {{2, 9, emission, true, "Test Radar"}}, range, 1.0, air, pair);
        };
        // Tarantul III and an Arleigh Burke: 42 nm, or 110 nm in an evaporative duct.
        check(heard(41.9, 21, 0, Generation::Enhanced, Emission::LongRangeAirSearch));
        check(!heard(42.1, 21, 0, Generation::Enhanced, Emission::LongRangeAirSearch));
        check(heard(109.9, 21, 55, Generation::Enhanced, Emission::LongRangeAirSearch));
        check(!heard(110.1, 21, 55, Generation::Enhanced, Emission::LongRangeAirSearch));
        // Bear D at high altitude: 288 nm against large ships, 282 nm against others.
        check(heard(287.9, 240, 0, Generation::Standard, Emission::Standard));
        check(!heard(288.1, 240, 0, Generation::Standard, Emission::Standard));
        check(!heard(282.1, 235, 0, Generation::Standard, Emission::Standard));
        // An LPI radar reaches a third-generation receiver at 0.3 of the horizon.
        check(heard(5.9, 20, 0, Generation::Enhanced, Emission::Reduced));
        check(!heard(6.1, 20, 0, Generation::Enhanced, Emission::Reduced));
        check(std::string(heard(5, 20, 0, Generation::Standard, Emission::Standard)->emitter.data()) == "Test Radar");

        // Search radars: 90% each Tactical Turn, one roll for the whole turn.
        {
            GameDetectionEnvironment air{OperatingDomain::Surface, OperatingDomain::Surface, true, 1.0, 1.0, 20.0};
            const auto pair = game_sensor_availability::evaluate_pair(air, false);
            Entity observer{}, target{};
            observer.id = 1; to_east(target.lon) = 5.0;
            ESMReceiverRuntime receiver{};
            receiver.sensor_id = 5; receiver.nominal_range_nm = 500.0; receiver.scan_due = true;
            int hits = 0, changes = 0;
            constexpr int pairs = 4000;
            for (int id = 2; id < pairs + 2; ++id) {
                target.id = id;
                bool last = false;
                for (const double time : {1.0, 6.0, 11.0}) {
                    receiver.scheduled_scan_sec = time;
                    const bool found = esm_sensor::detect(observer, target, receiver,
                        {{target.id, 9, Emission::Standard, false, "Search"}}, 5.0, time, air, pair).has_value();
                    if (time == 1.0) hits += found; else changes += found != last;
                    last = found;
                }
            }
            check(std::abs(hits / static_cast<double>(pairs) - 0.90) < 0.02);
            check(changes < pairs / 50); // Only at a turn boundary (10 s of 180 s, 18% of the time).
            // A warning receiver ignores search radars and cannot name early weapon radars.
            receiver.warning_only = true; receiver.generation = Generation::Basic;
            const auto warn = [&](bool weapon) {
                return esm_sensor::detect(observer, target, receiver,
                    {{target.id, 9, Emission::Standard, weapon, "Director"}}, 5.0, 1.0, air, pair);
            };
            check(!warn(false) && warn(true) && !warn(true)->emitter[0]);
            receiver.generation = Generation::Standard;
            check(std::string(warn(true)->emitter.data()) == "Director");
        }

        // A director is silent until it controls a weapon.
        {
            Entity ship{};
            ship.id = 3; ship.radar_active = true;
            RadarSensorRuntime director{};
            director.sensor_id = 4; director.fire_control_director = true;
            ship.radars = {director};
            std::deque<Entity> ships{ship};
            const std::vector<GamePlatformEnvironment> sea{evaluate_platform_environment(ship.vertical)};
            check(game_sensor_availability::prepare(ships, sea, 100.0).radar_emissions[3].empty());
            ships[0].radars[0].guiding_until_sec = 120.0;
            const auto guiding = game_sensor_availability::prepare(ships, sea, 101.0).radar_emissions[3];
            check(guiding.size() == 1 && guiding[0].weapon_radar);
        }

        // Whole-simulation checks: clutter, ducts, arcs, formations and masts.
        const auto seen = [](const nlohmann::json& air, double range, int sea, auto adjust) {
            Simulation sim; miles::map = {};
            sim.game_surface_horizon_scale_nm = 8.8;
            sim.game_horizon_catalog = GameHorizonCatalog{};
            sim.sea_state = sea;
            sim.game_sensor_environment = GameSensorEnvironment::parse(air);
            Entity ship{};
            ship.id = 9950; ship.side = Side::Blue; ship.radar_active = true; ship.emcon_mode = EmconMode::Active;
            RadarSensorRuntime radar{};
            radar.sensor_id = 90; radar.surface_search = true; radar.generation = 2;
            for (auto& value : radar.surface_detection_nm) value = 40.0;
            ship.radars = {radar};
            Entity target{};
            target.id = 9951; target.side = Side::Red; to_east(target.lon) = range;
            adjust(ship, target);
            sim.entities = {ship, target};
            sim.tick(1.0);
            return !sim.blue_contacts.empty();
        };
        const auto plain = [](Entity&, Entity&) {};
        check(seen({{"rain", "none"}}, 15.0, 3, plain) && !seen({{"rain", "none"}}, 30.0, 3, plain));
        check(seen({{"radar_duct", "surface"}}, 30.0, 3, plain));   // Over the horizon through a duct.
        check(!seen({{"radar_duct", "surface"}}, 45.0, 3, plain));  // Still no farther than the radar reaches.
        check(!seen({{"rain", "none"}}, 15.0, 9, plain));           // 18 - 5 = 13: a tenth of 40 nm.
        check(!seen({{"rain", "torrential"}}, 15.0, 0, plain));      // 11 - 5 = 6: 14 nm.
        const auto coast = [](double x) { return nlohmann::json{{"terrain_screens", {{
            {"min_longitude", miles::at(x, 0.0).lon}, {"max_longitude", miles::at(x + 1, 0.0).lon}, {"min_latitude", miles::at(0.0, -5.0).lat}, {"max_latitude", miles::at(0.0, 5.0).lat},
            {"radar_scale", 1.0}, {"esm_scale", 1.0}, {"land_clutter", "mountains"}}}}}; };
        check(!seen(coast(16.0), 15.0, 0, plain));  // Hidden against mountains: 14 - 5 = 9, 8 nm.
        check(seen(coast(-9.0), 15.0, 0, plain));   // Land on another bearing does not matter.
        const auto astern = [](Entity& ship, Entity&) { ship.heading_deg = 270.0; ship.radars[0].arc_deg = 120.0; };
        check(!seen({{"rain", "none"}}, 15.0, 0, astern));

        // The emitter's name and the bearing error reach the owner's picture only.
        {
            Simulation sim; miles::map = {};
            Entity listener{}, target{};
            listener.id = 9970; listener.side = Side::Blue;
            ESMReceiverRuntime receiver{};
            receiver.sensor_id = 106; receiver.nominal_range_nm = 100.0; receiver.bearing_error_deg = 13.0;
            listener.esm_receivers = {receiver};
            target.id = 9972; target.side = Side::Red; to_east(target.lon) = 10.0;
            target.radar_active = true; target.emcon_mode = EmconMode::Active;
            RadarSensorRuntime radar{};
            radar.sensor_id = 92; radar.surface_search = true;
            std::snprintf(radar.name, sizeof(radar.name), "Don-2");
            target.radars = {radar};
            sim.entities = {listener, target};
            for (int i = 0; i < 400; ++i) sim.tick(1.0);
            const auto picture = sim.build_snapshot(Side::Blue);
            bool named = false;
            for (size_t i = 0; i < picture.track_count; ++i) {
                const auto& track = picture.tracks[i];
                if (track.solution != ContactSolution::BearingOnly) continue;
                named = std::string(track.emitter) == "Don-2" && track.esm_bearing_error_deg == 13.0f;
                check(angular_error_deg(track.bearing_deg, 90.0) <= 13.0);
            }
            check(named);
            for (const auto& track : sim.build_snapshot(Side::Red).tracks) check(!track.emitter[0]);
        }

        // An evaporative duct serves only antennas low enough to be inside it.
        check(seen({{"radar_duct", "evaporative"}, {"radar_duct_size", "small"}}, 35.0, 3, plain));
        check(!seen({{"radar_duct", "evaporative"}, {"radar_duct_size", "periscope"}}, 35.0, 3, plain));

        // The Jumpstart's own figures, from the ships of its example.
        {
            Simulation sim; miles::map = {};
            check(miles::load(sim, (std::filesystem::path(HARPOON_SOURCE_DIR) / "tests" / "scenarios" / "guardian.json").string().c_str()));
            const auto named = [&](const char* name) -> Entity& {
                for (auto& e : sim.entities) if (std::string(e.name).find(name) != std::string::npos) return e;
                check(false); return sim.entities[0];
            };
            Entity doyle = named("Doyle"), rassvet = named("Rassvet"), biddle = named("Biddle");
            const auto set = [](const Entity& e, const char* name) -> const RadarSensorRuntime& {
                for (const auto& radar : e.radars) if (std::string(radar.name).find(name) != std::string::npos) return radar;
                check(false); return e.radars[0];
            };
            const auto near_to = [](double a, double b) { return std::abs(a - b) < 0.6; };
            const auto pair = [&](const Entity& a, const Entity& b) { return sim.evaluate_detection_environment(a, b); };
            check(near_to(pair(rassvet, doyle).ducted_horizon_nm, 50.0) && near_to(pair(rassvet, biddle).ducted_horizon_nm, 55.0));
            check(pair(biddle, doyle).ducted_horizon_nm == 0.0);
            Entity flyer{};
            flyer.id = 4000; flyer.is_missile = true; flyer.vertical.domain = OperatingDomain::Air; flyer.vertical.altitude_m = 4.0;
            to_east(flyer.lon) = east(rassvet.lon) + 10.0; to_north(flyer.lat) = north(rassvet.lat);
            check(near_to(pair(rassvet, flyer).ducted_horizon_nm, 60.0) && near_to(pair(doyle, flyer).ducted_horizon_nm, 60.0));
            const auto reach = [&](const Entity& ship, const char* radar, size_t signature) {
                return radar_sensor::reach_in(set(ship, radar), signature, true, pair(ship, flyer)); };
            check(near_to(reach(rassvet, "MPZ-301", 3).envelope_nm, 15.0)); // Harpoon.
            check(near_to(reach(doyle, "SPS-55", 2).envelope_nm, 38.0));    // P-120.
            flyer.vertical.altitude_m = 3000.0;
            check(near_to(reach(rassvet, "MPZ-301", 2).envelope_nm, 22.0));
            flyer.vertical.altitude_m = 9000.0; // Above what a low-altitude set can see.
            check(reach(rassvet, "MPZ-301", 0).envelope_nm == 0.0 && reach(doyle, "SPS-55", 0).envelope_nm == 0.0);
            // A helicopter that skims the sea is in the duct; higher up it is not.
            Entity helicopter = flyer; helicopter.is_missile = false; helicopter.id = 4001; helicopter.vertical.altitude_m = 30.0;
            check(near_to(pair(helicopter, rassvet).ducted_horizon_nm, 50.0));
            helicopter.vertical.altitude_m = 100.0; check(pair(helicopter, rassvet).ducted_horizon_nm == 0.0);
            // A Medium ship's targeting complex counts as a Small ship's. Its other radars do not.
            Entity destroyer = biddle; destroyer.id = 4002;
            const auto medium = pair(destroyer, biddle);
            check(near_to(medium.radar_horizon(true, true), 55.0) && medium.radar_horizon(true) < 30.0);
            check(set(rassvet, "Monolit").targeting && !set(doyle, "SPS-55").targeting);
            for (const auto& receiver : rassvet.esm_receivers)
                if (receiver.targeting) check(receiver.bearing_error_deg == 0.5);
            check(std::any_of(rassvet.esm_receivers.begin(), rassvet.esm_receivers.end(), [](const auto& r) { return r.targeting; }));
            // Weather that no duct survives.
            using Duct = game_radar_altitude::RadarDuct;
            const auto left = [&](double wind, Duct duct) {
                sim.game_sensor_environment.duct = duct; sim.wind_from_deg = 240.0; sim.wind_kts = wind;
                sim.mind_duct_weather(); return sim.game_sensor_environment.duct == duct;
            };
            check(left(30.0, Duct::Evaporative) && !left(31.0, Duct::Evaporative) && left(5.0, Duct::Surface) && !left(6.0, Duct::Surface));
            sim.sonar_conditions.ice = game_sonar::Ice::Marginal; check(!left(10.0, Duct::Evaporative));
        }

        // A newly raised mast: 25% over a Tactical Turn of scans.
        check(std::abs(1.0 - std::pow(1.0 - alt::per_scan_chance(0.25, 5.0), 36) - 0.25) < 1e-9);

        // Three aircraft in company look one size larger; nine look two larger.
        for (const int count : {1, 3, 9}) {
            Simulation sim; miles::map = {};
            Entity ship{};
            ship.id = 9960; ship.side = Side::Blue; ship.radar_active = true; ship.emcon_mode = EmconMode::Active;
            RadarSensorRuntime radar{};
            radar.sensor_id = 91; radar.air_search = true;
            const double ranges[5] = {90, 70, 50, 30, 10};
            std::copy(std::begin(ranges), std::end(ranges), std::begin(radar.air_detection_nm));
            ship.radars = {radar};
            sim.entities = {ship};
            for (int i = 0; i < count; ++i) {
                Entity plane{};
                plane.id = 9961 + i; plane.side = Side::Red; to_east(plane.lon) = 40.0; plane.contact_type = "air";
                plane.radar_signature = RadarSignature::VerySmall;
                plane.vertical.domain = OperatingDomain::Air; plane.vertical.altitude_m = 5000.0;
                sim.entities.push_back(plane);
            }
            for (int i = 0; i < 40; ++i) sim.tick(1.0);
            check(sim.blue_contacts.empty() == (count == 1));
        }

        bool refused = false;
        try { GameSensorEnvironment::parse({{"rain", "light"}, {"radar_duct", "surface"}}); }
        catch (const std::exception&) { refused = true; }
        check(refused);
    }

    // GR-018 stage 3: thermal layer, array depth, cavitation, launch depth.
    {
        namespace al = game_acoustic_layer;
        using L = ThermalLayer; using B = AcousticBand;
        // Harpoon V Layer Modifiers, sonar above then below the layer.
        const double depths[]{0, 40, 80, 150, 250, 350};
        const int above[3][6]{{0, -5, -5, -5, -5, -5}, {2, 2, -5, -5, -5, -5}, {3, 3, 3, -5, -5, -5}};
        const int below[3][6]{{-5, -3, -2, -1, 0, 0}, {-5, -5, -2, -1, 0, 0}, {-5, -5, -5, -2, -1, 0}};
        const L layers[]{L::Shallow, L::Moderate, L::Deep};
        for (int l = 0; l < 3; ++l)
            for (int d = 0; d < 6; ++d) {
                check(al::modifier(layers[l], B::MF, 0.0, depths[d]) == above[l][d]);
                check(al::modifier(layers[l], B::MF, 180.0, depths[d]) == below[l][d]);
            }
        check(al::modifier(L::Shallow, B::LMF, 0.0, 200.0) == 0);   // Only MF and HF.
        check(al::modifier(L::Moderate, B::VLF, 0.0, 200.0) == 0);  // Towed arrays hear through.
        check(al::modifier(L::Deep, B::VLF, 0.0, 200.0) == -2 && al::modifier(L::Deep, B::VLF, 0.0, 0.0) == 0);
        check(al::modifier(L::None, B::HF, 0.0, 500.0) == 0);
        check(al::range_factor(0) == 1.0 && al::range_factor(-5) == 0.30 && al::range_factor(3) == 2.0);
        // The rulebook's Udaloy example: hull array -5, streamed array -2.
        check(al::modifier(L::Moderate, B::LMF, al::array_depth_m(L::Moderate, false, false, 0.0), 80.0) == -5);
        check(al::modifier(L::Moderate, B::LMF, al::array_depth_m(L::Moderate, true, false, 0.0), 80.0) == -2);
        // Cavitation Speeds: rows noisy, quiet, very quiet, extremely quiet.
        struct Row { int rank; double speed, deepest; };
        for (const Row& r : {Row{4, 12, 50}, Row{3, 12, 50}, Row{3, 18, 100}, Row{3, 23, 200}, Row{3, 28, 300},
                             Row{2, 18, 50}, Row{2, 23, 100}, Row{2, 28, 200}, Row{1, 23, 50}, Row{1, 28, 100}, Row{0, 28, 50}}) {
            check(al::cavitates(r.rank, r.speed, r.deepest) && !al::cavitates(r.rank, r.speed, r.deepest + 1.0));
            check(!al::cavitates(r.rank, 8.0, 0.0));
        }
        check(!al::cavitates(2, 15.0, 0.0) && !al::cavitates(1, 20.0, 0.0) && !al::cavitates(0, 25.0, 0.0));
        check(!al::cavitates(-1, 30.0, 0.0)); // Unknown signature: nothing is invented.

        // End to end: the same boat is heard above the layer and hidden below it.
        const auto heard = [&](double depth, SonarArrayType array, B band) {
            Simulation sim; miles::map = {};
            sim.thermal_layer = L::Moderate;
            Entity ship{};
            ship.id = 9920; ship.side = Side::Blue;
            SonarSensorRuntime sonar{};
            sonar.sensor_id = 90; sonar.passive_capable = true; sonar.submarine_search = true;
            sonar.passive_range_nm = 10.0; sonar.array_type = array; sonar.band = band;
            ship.sonars = {sonar};
            Entity boat{};
            boat.id = 9921; boat.side = Side::Red; boat.is_submarine = true; to_east(boat.lon) = 10.0;
            boat.speed_kts = 6.0; boat.heading_deg = 0.0;
            boat.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Quiet;
            boat.vertical.depth_m = depth;
            boat.vertical.domain = game_vertical_motion::domain_at_depth(depth);
            sim.entities = {ship, boat};
            for (int i = 0; i < 1200; ++i) sim.tick(1.0); // Several turns, one roll in each.
            return !sim.sonar_memory.empty();
        };
        check(heard(40.0, SonarArrayType::Hull, B::MF) && !heard(80.0, SonarArrayType::Hull, B::MF));
        check(heard(80.0, SonarArrayType::Towed, B::VLF));
        check(!heard(40.0, SonarArrayType::VariableDepth, B::MF)); // The streamed array is below the layer.
        check(heard(150.0, SonarArrayType::VariableDepth, B::MF));

        // Going deeper stops cavitation at the same speed.
        Simulation dive; miles::map = {};
        Entity boat{};
        boat.id = 9930; boat.side = Side::Blue; boat.is_submarine = true;
        boat.max_speed_kts = 30.0; boat.speed_kts = 23.0;
        boat.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Quiet;
        boat.vertical.domain = OperatingDomain::Submerged; boat.vertical.depth_m = 60.0;
        boat.vertical_limits = game_vertical_motion::submarine_limits(300.0);
        boat.vertical.ordered_elevation_m = -150.0;
        dive.entities = {boat};
        dive.tick(1.0);
        check(dive.entities[0].acoustic_cavitating);
        check(dive.build_snapshot(Side::Blue).tracks[0].cavitating == 1);
        for (int i = 0; i < 120; ++i) dive.tick(1.0);
        check(!dive.entities[0].acoustic_cavitating);

        WeaponInventoryItem missile{};
        missile.category = WeaponInventoryCategory::Missile;
        missile.name = "Test missile"; missile.quantity = 1;
        missile.max_range_nm = 50.0; missile.speed_kts = 500.0;
        Entity enemy{}; enemy.id = 9931; enemy.side = Side::Red;
        check(!dive.launch_single_missile(dive.entities[0], enemy, missile, false));
        check(dive.last_event_line.find("too deep") != std::string::npos);
        // Harpoon V 10.3: under water only at 3 to 10 kt.
        auto& shallow = dive.entities[0];
        shallow.vertical.depth_m = 40.0;
        missile.supported_by_current_employment_model = true;
        shallow.weapon_inventory = {missile};
        const auto limit = [&] { return dive.build_snapshot(Side::Blue).tracks[0].weapons[0].limit; };
        const auto fires_at = [&](double kts) {
            shallow.speed_kts = kts;
            const bool ready = limit() == WeaponLimit::None;
            dive.launch_single_missile(shallow, enemy, shallow.weapon_inventory[0], false);
            check(ready == (dive.last_event_line.find("only at 3 to 10 kt") == std::string::npos));
            dive.last_event_line.clear();
            return ready;
        };
        check(!fires_at(0.0) && !fires_at(2.0) && fires_at(3.0) && fires_at(7.0) && fires_at(10.0) && !fires_at(12.0) && !fires_at(-5.0));
        shallow.vertical.domain = OperatingDomain::Surface; shallow.vertical.depth_m = 0.0;
        check(limit() == WeaponLimit::None); // On the surface speed does not matter.
    }

    { // GR-025: seeker generations set reach and clutter resistance.
        namespace mg = game_missile_guidance;
        const auto seeker = [](int generation) {
            nlohmann::json emission{{"rf_emission_mode", "active_radar"}, {"rf_emission_activation_phase", "terminal_acquisition"}};
            if (generation) emission["seeker_generation"] = generation;
            return mg::seeker_from_catalogue({{"seeker_emission", emission}}, 80.0);
        };
        check(mg::seeker_reach_nm(seeker(3), 1) == 25.0 && mg::seeker_reach_nm(seeker(3), 2) == 20.0);
        check(mg::seeker_reach_nm(seeker(2), 4) == 5.0 && mg::seeker_reach_nm(seeker(0), 0) == 20.0);
        check(mg::seeker_clutter_generation(seeker(4)) == 2 && mg::seeker_clutter_generation(seeker(2)) == 1 &&
              mg::seeker_clutter_generation(seeker(0)) == 1);
        bool refused = false;
        try { seeker(7); } catch (const std::exception&) { refused = true; }
        check(refused);
        // Sea state 4 is 7 on the clutter table: net 5 leaves 40% of 25 nm.
        Entity missile{}, ship{};
        missile.id = 1; missile.is_missile = true; missile.heading_deg = 90.0; missile.missile_seeker = seeker(3);
        ship.id = 2; ship.radar_signature = RadarSignature::Medium;
        GameDetectionEnvironment rough{OperatingDomain::Air, OperatingDomain::Surface, true, 1.0, 1.0, 100.0};
        rough.sea_state = 4;
        to_east(ship.lon) = 9.9; check(mg::seeker_look(missile, ship, rough, 0.0).has_value());
        to_east(ship.lon) = 10.1; check(!mg::seeker_look(missile, ship, rough, 0.0).has_value());
    }
    { // GR-025: SAMs against sea-skimmers, and torpedoes across the layer.
        namespace we = game_weapon_employment;
        const auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
        check(near(we::sam_hit_probability(0.7, 4, 560, true), 0.7) && near(we::sam_hit_probability(0.7, 4, 560, false, true), 0.5));
        check(near(we::sam_hit_probability(0.7, 4, 560, false), 0.3) && near(we::sam_hit_probability(0.7, 60, 560, false), 0.7));
        Simulation sim; miles::map = {};
        sim.thermal_layer = ThermalLayer::Moderate; // 50 m.
        const auto depth_of = [&](std::vector<std::string> domains, bool submarine) {
            MunitionProfile torpedo{}; torpedo.target_domains = std::move(domains);
            return sim.torpedo_search_depth_m(torpedo, submarine, 0.0, 0.0);
        };
        check(depth_of({"subsurface"}, false) == 60.0 && depth_of({"surface", "subsurface"}, true) == 60.0);
        check(depth_of({"surface", "subsurface"}, false) == 20.0);
        // It dives below the layer, then hears a boat there at full range and
        // one above at half range.
        const auto acquired_at = [&](double boat_depth, double x) {
            Simulation run; miles::map = {}; run.thermal_layer = ThermalLayer::Moderate;
            Entity boat{}; boat.id = 2; boat.side = Side::Red; boat.is_submarine = true; boat.dp = boat.max_dp = 100;
            boat.vertical.domain = OperatingDomain::Submerged; boat.vertical.depth_m = boat_depth; to_east(boat.lon) = x;
            Entity torpedo{}; torpedo.id = 3; torpedo.side = Side::Blue; torpedo.is_missile = true; torpedo.heading_deg = 90.0;
            torpedo.speed_kts = 0.01; torpedo.fuel_remaining_nm = 5.0;
            torpedo.vertical.domain = OperatingDomain::Submerged; torpedo.vertical.depth_m = 60.0;
            torpedo.munition.kind = Munition::Torpedo; torpedo.munition.target_domains = {"subsurface"};
            torpedo.munition.seeker_range_nm = 1.0; torpedo.missile_guidance = MissileGuidance::Search;
            torpedo.missile_launch.bearing_only = true;
            run.entities = {boat, torpedo};
            for (int i = 0; i < 60 && run.entities[1].missile_guidance == MissileGuidance::Search; ++i) {
                run.sim_time += 1.0; run.update_torpedo(run.entities[1], 1.0);
            }
            return run.entities[1].missile_guidance == MissileGuidance::Terminal;
        };
        check(acquired_at(100.0, 0.9) && !acquired_at(30.0, 0.9) && acquired_at(30.0, 0.45));
        sim.thermal_layer = ThermalLayer::None;
        check(depth_of({"subsurface"}, true) == 0.0);
    }
    // GR-018 with GR-017: SAM height limits and climb, torpedo depth.
    {
        for (const double height : {2000.0, 8000.0}) {
            Simulation sim; miles::map = {};
            Entity ship{}; ship.id = 9940; ship.side = Side::Blue;
            Entity plane{}; plane.id = 9941; plane.side = Side::Red; to_east(plane.lon) = 8.0;
            plane.contact_type = "air"; plane.dp = plane.max_dp = 10;
            plane.vertical.domain = OperatingDomain::Air; plane.vertical.altitude_m = height;
            sim.entities = {ship, plane};
            WeaponInventoryItem sam{};
            sam.name = "Test SAM"; sam.category = WeaponInventoryCategory::Missile; sam.quantity = 2;
            sam.surface_to_air = true; sam.supported_by_current_employment_model = true;
            sam.target_domains = {"air"}; sam.max_range_nm = 20.0; sam.speed_kts = 1500.0;
            sam.payload.hit_probability = 1.0; sam.max_target_altitude_m = 5000.0; sam.damage_dp = 50;
            sam.director_required = false;
            auto& contact = sim.blue_contacts[plane.id];
            contact.target_id = plane.id; contact.fcs_quality = FireControlQuality::Positional;
            contact.contact_type = "air"; to_east(contact.estimated_lon) = 8.0;
            contact.last_evidence_sec = contact.last_update_sec = 0.0;
            // A measured height above the limit refuses the shot; an unmeasured one cannot.
            contact.height_m = height; contact.height_time_sec = 0.0;
            check(sim.gr017_refusal(sim.entities[0], sim.entities[1], sam, Munition::Sam, false).empty() ==
                  (height < 5000.0));
            contact.height_time_sec = -1.0;
            check(sim.launch_gr017_weapon(sim.entities[0], sim.entities[1], sam, Munition::Sam, false));
            double highest = 0.0;
            for (int i = 0; i < 400 && sim.entities[2].alive; ++i) {
                sim.update_sam(sim.entities[2], 0.1);
                highest = std::max(highest, *sim.entities[2].vertical.altitude_m);
            }
            check(!sim.entities[2].alive);
            check(std::abs(highest - std::min(height, 5000.0)) < 100.0);
            if (height > 5000.0) check(sim.entities[1].alive && sim.entities[1].dp == 10);
        }
        Simulation sim; miles::map = {};
        Entity torpedo{}; torpedo.id = 9950; torpedo.side = Side::Blue;
        torpedo.munition.kind = Munition::Torpedo; torpedo.munition.target_domains = {"subsurface"};
        torpedo.munition.max_target_depth_m = 200.0;
        Entity boat{}; boat.id = 9951; boat.side = Side::Red; boat.is_submarine = true;
        boat.vertical.domain = OperatingDomain::Submerged; boat.vertical.depth_m = 150.0;
        check(sim.torpedo_can_home(torpedo, boat));
        boat.vertical.depth_m = 250.0;
        check(!sim.torpedo_can_home(torpedo, boat));
        GameVerticalState run{}; run.depth_m = 20.0;
        for (int i = 0; i < 100; ++i) game_vertical_motion::advance_torpedo(run, 150.0, 20.0, 0.1);
        check(std::abs(run.depth_m - 120.0) < 1e-6);
    }

    // Missed-roll retention is bounded, and is not granted to a lost signal.
    {
        Entity platform{};
        platform.id = 1;
        ESMReceiverRuntime receiver{};
        receiver.sensor_id = 7; receiver.scan_interval_sec = 20.0; receiver.scan_due = true;
        platform.esm_receivers = {receiver};
        std::vector<Entity> platforms{platform};
        auto remains = [&](double now, bool missed_roll) {
            PlatformEvidenceLogs logs;
            game_esm::Bearing old{};
            old.observer = 1; old.receiver_sensor_id = 7; old.measurement_time_sec = 0.0;
            logs[1][2].esm_observations = {old};
            std::vector<game_sensor_evidence::MissedEsmScan> missed;
            if (missed_roll) missed.push_back({1, 7});
            game_sensor_evidence::invalidate_missed_esm(logs, 2, {}, platforms, now, missed);
            return !logs[1][2].esm_observations.empty();
        };
        check(remains(20.0, true) && !remains(20.0, false) && !remains(60.0, true));
        // A valid slow-receiver bearing still correlates with a later radar plot.
        game_esm::Bearing slow{};
        slow.degrees = 90.0; slow.error = 1.0; slow.limit = 50.0;
        slow.measurement_time_sec = 100.0; slow.time_sec = 118.0;
        slow.valid_sec = game_esm::sample_valid_sec(20.0);
        check(game_side_knowledge::correlate_radar_esm({slow}, miles::at(10.0, 0.0).lon, 0.0, 118.0, 118.0).second.qualified());
        slow.valid_sec = 0.0;
        check(!game_side_knowledge::correlate_radar_esm({slow}, miles::at(10.0, 0.0).lon, 0.0, 118.0, 118.0).second.qualified());
    }

    // One observer's ESM-only record cannot downgrade another's domain assessment.
    {
        PlatformEvidenceLogs logs;
        logs[1][5].classified = logs[2][5].classified = true;
        logs[1][5].contact_type = "emitter";
        logs[2][5].contact_type = "surface";
        check(game_side_knowledge::assess(logs).at(5).contact_type == "surface");
        std::swap(logs[1][5].contact_type, logs[2][5].contact_type);
        check(game_side_knowledge::assess(logs).at(5).contact_type == "surface");
    }

    // GR-022: Harpoon V sonar tables and worked examples (5.4.6 and 5.4.7).
    {
        namespace so = game_sonar;
        using B = AcousticBand;
        using L = ThermalLayer;
        const auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
        // Sonar Range/Probability.
        check(near(so::chance_at(5.0, 5.0), 0.50) && near(so::chance_at(9.0, 5.0), 0.10) && so::chance_at(9.1, 5.0) == 0.0);
        check(near(so::chance_at(1.0, 5.0), 0.90) && near(so::chance_at(0.0, 5.0), 0.90) && near(so::chance_at(1.5, 5.0), 0.85));
        // Relative speed: corners of both tables.
        check(so::passive_speed_modifier(5, 5) == 0 && so::passive_speed_modifier(5, 28) == -8);
        check(so::passive_speed_modifier(35, 5) == 5 && so::passive_speed_modifier(22, 17) == 0);
        check(so::active_speed_modifier(5, 28) == -4 && so::active_speed_modifier(35, 17) == 2 && so::active_speed_modifier(18, 12) == 0);
        check(so::blind(30.1) && !so::blind(30.0));
        // Open water uses the noisier of waves with traffic, or rain. Ice replaces both.
        so::Conditions water;
        check(so::passive_environment_modifier(1, water, B::MF) == 1 && so::passive_environment_modifier(9, water, B::MF) == -8);
        water.shipping = 2; check(so::passive_environment_modifier(4, water, B::MF) == -3);
        water.rain = 1; check(so::passive_environment_modifier(4, water, B::MF) == -3);
        water.rain = 2; check(so::passive_environment_modifier(4, water, B::MF) == -4);
        water.ice = so::Ice::Marginal;
        check(so::passive_environment_modifier(4, water, B::MF) == -4 && so::passive_environment_modifier(4, water, B::VLF) == -3);
        check(so::active_environment_modifier(4, water) == -4);
        water.ice = so::Ice::Pack;
        check(so::passive_environment_modifier(9, water, B::MF) == -3 && so::active_environment_modifier(9, water) == -3);
        water = {}; water.water_depth_m = 200.0;
        check(so::shallow_modifier(water, B::LMF) == -3 && so::shallow_modifier(water, B::MF) == -2 && so::shallow_modifier(water, B::HF) == -1);
        water.water_depth_m = 201.0; check(so::shallow_modifier(water, B::LMF) == 0);
        // Baffles and aspects.
        check(so::in_baffles(so::Mounting::Bow, 180) && !so::in_baffles(so::Mounting::Bow, -149) && so::in_baffles(so::Mounting::Keel, -140));
        check(so::in_baffles(so::Mounting::Flank, 10) && !so::in_baffles(so::Mounting::Flank, 90) && so::in_baffles(so::Mounting::AftDeck, 0));
        check(!so::in_baffles(so::Mounting::AllRound, 180));
        check(so::aspect_modifier(10) == -1 && so::aspect_modifier(175) == -1 && so::aspect_modifier(45) == 0 && so::aspect_modifier(-90) == 1);

        // A pair of platforms with the sonar pointing at the target.
        const auto pair_environment = [](int sea, L layer) {
            GameDetectionEnvironment environment{OperatingDomain::Surface, OperatingDomain::Submerged, false, 1.0, 1.0, 0.0};
            environment.sea_state = sea; environment.thermal_layer = layer;
            return environment;
        };
        const auto boat = [](double range, double depth, double speed, PassiveAcousticNoiseClass noise) {
            Entity e{};
            e.id = 7702; e.side = Side::Red; e.is_submarine = true; to_north(e.lat) = range; e.speed_kts = speed;
            e.vertical.depth_m = depth; e.vertical.domain = OperatingDomain::Submerged;
            e.passive_acoustic_noise_class = noise;
            e.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Medium;
            return e;
        };
        const auto array = [](SonarArrayType type, double active, B band, std::vector<SonarBand> passive, int generation) {
            SonarSensorRuntime s{};
            s.sensor_id = 771; s.active_capable = active > 0.0; s.passive_capable = !passive.empty();
            s.active_range_nm = active; s.band = band; s.passive_bands = std::move(passive); s.array_type = type;
            s.generation = generation; s.surface_search = s.submarine_search = true;
            return s;
        };
        { // Page 5-13: Udaloy pings an Improved Los Angeles at 4.2 nm.
            Entity udaloy{}; udaloy.id = 7701; udaloy.speed_kts = 12.0;
            auto la = boat(4.2, 75.0, 8.0, PassiveAcousticNoiseClass::VeryQuiet);
            la.anechoic_coating_known = la.anechoic_coating = true;
            la.heading_deg = 45.0; // Quarter aspect.
            const auto environment = pair_environment(3, L::Moderate);
            const auto hull = array(SonarArrayType::Hull, 5.5, B::LMF, {}, 4);
            const auto towed = array(SonarArrayType::VariableDepth, 4.5, B::LMF, {}, 4);
            check(near(sonar_sensor::active_half_range_nm(udaloy, la, 5.5, B::LMF, false, 12.0, environment), 1.65));
            check(near(sonar_sensor::active_half_range_nm(udaloy, la, 4.5, B::LMF, true, 12.0, environment), 2.7));
            check(sonar_sensor::active_chance(udaloy, la, hull, 4.2, environment) == 0.0);
            const double chance = sonar_sensor::active_chance(udaloy, la, towed, 4.2, environment);
            check(chance > 0.15 && chance < 0.25); // The book's rounded rows give 15%.
            // Page 5-18: the same pair by bottom bounce at 8.3 nm, broad aspect: 60%.
            auto deep = environment; deep.sonar.water_depth_m = 2800.0; deep.sonar.rocky_bottom = true;
            to_north(la.lat) = 8.3; la.heading_deg = 90.0;
            check(near(sonar_sensor::active_chance(udaloy, la, towed, 8.3, deep), 0.60));
            deep.sonar.rocky_bottom = false;
            check(sonar_sensor::active_chance(udaloy, la, towed, 8.3, deep) < 0.10);
        }
        { // Page 5-14: Sturgeon tracks a Victor III at 5.2 nm, both below a moderate layer.
            Entity sturgeon{}; sturgeon.id = 7701; sturgeon.is_submarine = true; sturgeon.speed_kts = 6.0;
            sturgeon.vertical.depth_m = 75.0; sturgeon.vertical.domain = OperatingDomain::Submerged;
            const auto victor = boat(5.2, 75.0, 10.0, PassiveAcousticNoiseClass::Quiet);
            const auto environment = pair_environment(4, L::Moderate);
            const auto direct = [&](const SonarSensorRuntime& s) {
                return sonar_sensor::passive_look(sturgeon, victor, s, 5.2, 0.0, environment, {}).direct;
            };
            check(direct(array(SonarArrayType::Hull, 0, B::LMF, {{B::LMF, 3.4}}, 4)) == 0.0);
            const double conformal = direct(array(SonarArrayType::Hull, 0, B::LF, {{B::LF, 2.9}}, 4));
            check(conformal > 0.10 && conformal < 0.15);
            const double towed = direct(array(SonarArrayType::Towed, 0, B::VLF, {{B::VLF, 4.3}}, 4));
            check(towed > 0.39 && towed < 0.41); // 40% in the book.
        }
        { // Page 5-16: TB-23 against an Akula at 4 nm. The book finds 20% on its 2.5 nm row.
            Entity la{}; la.id = 7701; la.is_submarine = true; la.speed_kts = 8.0; la.vertical.depth_m = 75.0;
            const auto look = sonar_sensor::passive_look(la, boat(4.0, 75.0, 8.0, PassiveAcousticNoiseClass::VeryQuiet),
                array(SonarArrayType::Towed, 0, B::VLF, {{B::VLF, 6.8}}, 5), 4.0, 0.0, pair_environment(4, L::Moderate), {});
            check(look.direct > 0.20 && look.direct < 0.30 && look.narrowband_direct == look.direct);
            check(so::classification_level(0.50, 0.49) == 3 && so::classification_level(0.50, 0.55) == 2);
            check(so::classification_level(0.50, 0.65) == 1 && so::classification_level(0.50, 0.71) == 0);
        }
        { // Page 5-19: a ship at 12 knots and a Noisy submarine at 10 knots.
            check(so::passive_zones(3, B::LMF, 10, 12) == 1 && so::passive_zones(3, B::VLF, 10, 12) == 2);
            // GR-025: Very Quiet starts a zone below Quiet.
            check(so::passive_zones(2, B::VLF, 18, 5) == 1 && so::passive_zones(1, B::VLF, 18, 5) == 0);
            check(so::passive_zones(1, B::VLF, 5, 5) == -1 && so::passive_zones(-1, B::VLF, 35, 0) == 0);
            check(so::active_zones(4, 5) == 1 && so::active_zones(4, 12) == 0 && so::active_zones(7, 12) == 2 && so::active_zones(2, 0) == 0);
            check(so::zone_at(30.0, 30.0) == 1 && so::zone_at(28.4, 30.0) == 0 && so::zone_at(62.9, 30.0) == 2 && so::zone_at(45.0, 30.0) == 0);
            Entity ship{}; ship.id = 7701; ship.speed_kts = 12.0;
            const auto noisy = boat(30.0, 150.0, 10.0, PassiveAcousticNoiseClass::Noisy);
            auto environment = pair_environment(4, L::Deep);
            environment.sonar.water_depth_m = 3000.0;
            const auto sonar = array(SonarArrayType::Hull, 0, B::LF, {{B::LF, 1.0}}, 4);
            const auto zone = [&](double range) {
                return sonar_sensor::passive_look(ship, noisy, sonar, range, 0.0, environment, {}).zone;
            };
            check(near(zone(30.0), 0.65) && zone(20.0) == 0.0);
            check(zone(60.0) == 0.0); // An LF array reaches only the first zone here.
            environment.sonar.water_depth_m = 2000.0; check(zone(30.0) == 0.0);
        }
        { // Pinging is heard at +8 in the same and the next lower band only.
            Entity ear{}; ear.id = 7701;
            const auto quiet = boat(12.0, 0.0, 5.0, PassiveAcousticNoiseClass::VeryQuiet);
            std::vector<ActiveSonarEmitter> pings(1);
            pings[0].emitter_id = quiet.id; pings[0].band = B::MF;
            const auto heard = [&](B band, bool pinging) {
                return sonar_sensor::passive_look(ear, quiet, array(SonarArrayType::Hull, 0, band, {{band, 2.0}}, 4), 12.0, 0.0,
                    pair_environment(2, L::None), pinging ? pings : std::vector<ActiveSonarEmitter>{}).direct > 0.0;
            };
            check(heard(B::MF, true) && heard(B::LMF, true) && !heard(B::LF, true) && !heard(B::HF, true) && !heard(B::MF, false));
            // Launch transients, silent running and own speed.
            auto sub = boat(5.0, 0.0, 3.0, PassiveAcousticNoiseClass::VeryQuiet);
            check(*sonar_sensor::noise_of(sub, 10.0) == -4); // Silent by itself at 3 knots.
            sub.vertical.snorkel_deployed = true; check(*sonar_sensor::noise_of(sub, 10.0) == -3); sub.vertical.snorkel_deployed = false;
            sub.speed_kts = 3.5; check(*sonar_sensor::noise_of(sub, 10.0) == -3);
            sub.make_launch_noise(3, 10.0);
            check(*sonar_sensor::noise_of(sub, 189.0) == 3 && *sonar_sensor::noise_of(sub, 191.0) == -3);
            sub.speed_kts = 3.0; sub.acoustic_propulsion_type = AcousticPropulsionType::Nuclear;
            check(*sonar_sensor::noise_of(sub, 200.0) == -4);
            sub.acoustic_propulsion_type = AcousticPropulsionType::DieselElectric;
            check(*sonar_sensor::noise_of(sub, 200.0) == -5);
            sub.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Unknown;
            check(!sonar_sensor::noise_of(sub, 200.0)); // Nothing is invented.
            ear.speed_kts = 31.0;
            check(!heard(B::MF, true));
        }

        // End to end: a dual-role array hears a submarine, and only after a
        // Tactical Turn does the operator call it one. This was lost for a while.
        const auto run = [&](SonarSensorRuntime sonar, Entity target, int seconds, auto&& prepare) {
            Simulation sim; miles::map = {};
            Entity ship{}; ship.id = 7801; ship.side = Side::Blue; ship.speed_kts = 5.0; ship.heading_deg = 0.0;
            sonar.scan_interval_sec = 15.0;
            ship.sonars = {sonar};
            target.heading_deg = 0.0;
            sim.entities = {ship, target};
            std::string error;
            check(sim.contact_designators.load(std::filesystem::path(HARPOON_SOURCE_DIR) / "config/contact_designators.json", error));
            prepare(sim);
            for (int i = 0; i < seconds; ++i) sim.tick(1.0);
            return sim;
        };
        const auto none = [](Simulation&) {};
        {
            const auto loud = boat(1.0, 0.0, 5.0, PassiveAcousticNoiseClass::Loud);
            const auto wideband = array(SonarArrayType::Hull, 0, B::MF, {{B::MF, 5.0}}, 4);
            const auto narrowband = array(SonarArrayType::Towed, 0, B::VLF, {{B::VLF, 5.0}}, 4);
            Simulation first = run(wideband, loud, 0, none);
            bool heard_unclassified = false;
            double classified_at = -1.0, heard_at = -1.0;
            for (int i = 0; i < 1500 && classified_at < 0.0; ++i) {
                first.tick(1.0);
                const auto it = first.blue_contacts.find(loud.id);
                if (it == first.blue_contacts.end()) continue;
                if (heard_at < 0.0) heard_at = first.sim_time;
                if (!it->second.classified) heard_unclassified = true;
                else classified_at = first.sim_time;
            }
            check(heard_unclassified && classified_at > heard_at);
            check(first.blue_contacts.at(loud.id).contact_type == "subsurface");
            check(!first.blue_contacts.at(loud.id).platform_identified); // MF never names the class.
            check(run(narrowband, loud, 1500, none).blue_contacts.at(loud.id).platform_identified);
        }
        { // A louder ship on the same bearing hides the submarine; apart, both are heard.
            const auto wideband = array(SonarArrayType::Hull, 0, B::MF, {{B::MF, 5.0}}, 4);
            const auto quiet = boat(6.0, 0.0, 5.0, PassiveAcousticNoiseClass::Noisy);
            const auto heard_with_tanker_at = [&](double x) {
                const auto sim = run(wideband, quiet, 1200, [&](Simulation& s) {
                    Entity tanker{}; tanker.id = 7803; tanker.side = Side::Neutral; to_north(tanker.lat) = 6.0; to_east(tanker.lon) = x;
                    tanker.speed_kts = 5.0; tanker.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Loud;
                    s.entities.push_back(tanker);
                });
                return sim.sonar_memory.count({7801, quiet.id}) == 1;
            };
            check(!heard_with_tanker_at(0.2) && heard_with_tanker_at(6.0));
        }
        { // Dipping sonar needs a hover just above the water; streamed arrays need calm seas and depth.
            Simulation sim; miles::map = {};
            Entity helicopter{}; helicopter.vertical.domain = OperatingDomain::Air;
            helicopter.vertical.altitude_m = 15.0; helicopter.speed_kts = 0.0;
            auto dip = array(SonarArrayType::Dipping, 2.9, B::HF, {{B::HF, 1.6}}, 3);
            check(sim.sonar_array_ready(helicopter, dip));
            helicopter.speed_kts = 60.0; check(!sim.sonar_array_ready(helicopter, dip));
            helicopter.speed_kts = 0.0; helicopter.vertical.altitude_m = 150.0; check(!sim.sonar_array_ready(helicopter, dip));
            Entity ship{};
            const auto vds = array(SonarArrayType::VariableDepth, 4.5, B::LMF, {}, 4);
            check(sim.sonar_array_ready(ship, vds));
            ship.speed_kts = 26.0; check(!sim.sonar_array_ready(ship, vds));
            ship.speed_kts = 10.0; sim.sea_state = 6; check(!sim.sonar_array_ready(ship, vds));
            sim.sea_state = 3; sim.sonar_conditions.water_depth_m = 60.0; check(!sim.sonar_array_ready(ship, vds));
        }
        { // Up to generation 4 a sonar cannot listen while it pings.
            auto old_set = array(SonarArrayType::Hull, 5.0, B::MF, {{B::MF, 5.0}}, 4);
            old_set.scan_due = old_set.active_emitting = true;
            const auto pair = game_sensor_availability::evaluate_pair(pair_environment(2, L::None), true);
            check(!sonar_sensor::passive_due(pair, old_set));
            old_set.generation = 5; check(sonar_sensor::passive_due(pair, old_set));
            // Low aircraft are faintly audible to VLF and LF arrays from a slow ship.
            Entity ear{}; ear.id = 7701; Entity aircraft{}; aircraft.id = 7702; to_north(aircraft.lat) = 1.0;
            auto overhead = pair_environment(2, L::None); overhead.target_domain = OperatingDomain::Air;
            const auto hears = [&](B band) {
                return sonar_sensor::passive_look(ear, aircraft, array(SonarArrayType::Towed, 0, band, {{band, 4.0}}, 5), 1.0, 0.0, overhead, {}).direct > 0.0;
            };
            check(hears(B::VLF) && !hears(B::MF));
            ear.speed_kts = 9.0; check(!hears(B::VLF));
        }
        { // GR-023: rings follow the same rules as detection.
            Simulation sim; miles::map = {};
            sim.game_surface_horizon_scale_nm = 8.8;
            Entity plane{}; plane.id = 7801; plane.side = Side::Blue;
            plane.radar_active = true; plane.emcon_mode = EmconMode::Active;
            plane.vertical.domain = OperatingDomain::Air; plane.vertical.altitude_m = 762.0;
            RadarSensorRuntime radar{}; radar.sensor_id = 781; radar.surface_search = true;
            const double reaches[]{130.0, 73.0, 41.0, 23.0, 13.0};
            std::copy(std::begin(reaches), std::end(reaches), std::begin(radar.surface_detection_nm)); radar.nominal_range_nm = 130.0;
            plane.radars = {radar};
            const auto ring = [&](const Entity& unit, bool truth = false) {
                sim.entities = {unit};
                return (truth ? sim.build_debug_truth_snapshot() : sim.build_snapshot(Side::Blue)).tracks[0];
            };
            const auto near = [](double a, double b) { return std::abs(a - b) < 0.05; };
            const double start = ring(plane).sensors[0].range_nm;
            check(near(start, 8.8 * (std::sqrt(762.0 / 16.0) + 1.0)));
            check(ring(plane).sensors[0].range_basis == RangeBasis::Ship);
            // Only the truth view carries the catalogue range.
            check(ring(plane).sensors[0].nominal_range_nm == 0.0f && ring(plane, true).sensors[0].nominal_range_nm == 73.0f);
            check(near(ring(plane, true).sensors[0].range_nm, start));
            plane.vertical.altitude_m = 30.0;
            const double low = ring(plane).sensors[0].range_nm;
            check(near(low, 8.8 * (std::sqrt(30.0 / 16.0) + 1.0)));
            plane.vertical.altitude_m = 3000.0;
            check(ring(plane).sensors[0].range_nm < 73.0f && ring(plane).sensors[0].range_nm > 72.9f); // Power, not horizon.
            // A typical ship is found just inside the ring and not just outside it.
            plane.vertical.altitude_m = 30.0;
            for (const double offset : {-0.2, 0.2}) {
                Simulation fight; miles::map = {}; fight.game_surface_horizon_scale_nm = 8.8;
                Entity ship{}; ship.id = 7802; ship.side = Side::Red; to_north(ship.lat) = low + offset;
                ship.radar_signature = RadarSignature::Medium;
                fight.entities = {plane, ship};
                fight.tick(0.1);
                check(fight.blue_contacts.count(7802) == (offset < 0.0 ? 1u : 0u));
            }

            Entity boat{}; boat.id = 7803; boat.side = Side::Blue; boat.is_submarine = true; boat.speed_kts = 5.0;
            boat.vertical.domain = OperatingDomain::Submerged; boat.vertical.depth_m = 60.0;
            boat.radars = {radar};
            SonarSensorRuntime sonar{}; sonar.sensor_id = 782; sonar.active_capable = sonar.passive_capable = true;
            sonar.submarine_search = true; sonar.active_range_nm = 5.0; sonar.passive_range_nm = 8.0;
            boat.sonars = {sonar};
            check(ring(boat).sensors[0].range_nm == 0.0f); // No radar under water.
            const double slow = ring(boat).sensors[1].range_nm;
            check(slow > 0.0 && ring(boat).sensors[1].range_basis == RangeBasis::Submarine);
            boat.speed_kts = 22.0;
            check(ring(boat).sensors[1].range_nm < slow);
            boat.speed_kts = 31.0;
            check(ring(boat).sensors[1].range_nm == 0.0f); // Deaf.
            boat.speed_kts = 5.0; boat.sonars[0].active_emitting = true;
            check(ring(boat).sensors[1].range_requires_emission == 1 && ring(boat).sensors[1].range_nm > 0.0f);

            // Weapon rings: ammunition, launch depth and directors.
            Entity shooter{}; shooter.id = 7804; shooter.side = Side::Blue; shooter.radar_active = true;
            shooter.weapon_catalogue_id = 5; shooter.weapon_range_nm = 60.0; shooter.gun_range_nm = 11.0;
            WeaponInventoryItem missile{}; missile.catalogue_id = 5; missile.quantity = 4; missile.max_range_nm = 60.0;
            missile.supported_by_current_employment_model = true;
            WeaponInventoryItem gun{}; gun.category = WeaponInventoryCategory::Gun; gun.quantity = 90; gun.rounds_per_salvo = 2;
            gun.max_range_nm = 11.0; gun.target_domains = {"surface"}; gun.director_required = true; gun.director_roles = {"gun"};
            shooter.weapon_inventory = {missile, gun};
            RadarSensorRuntime director{}; director.sensor_id = 783; director.fire_control_director = true;
            director.fire_control_roles = {"gun"}; director.nominal_range_nm = 8.0;
            shooter.radars = {director};
            check(ring(shooter).weapon_range_nm == 60.0f && ring(shooter).gun_range_nm == 8.0f);
            shooter.radar_active = false;
            check(ring(shooter).gun_range_nm == 0.0f && ring(shooter, true).nominal_gun_range_nm == 11.0f);
            shooter.vertical.domain = OperatingDomain::Submerged; shooter.vertical.depth_m = 80.0;
            check(ring(shooter).weapon_range_nm == 0.0f);
            // The selected weapon has the ring. Held back, it stays but is dimmed.
            RangeDisplayOptions pick;
            pick.selected_weapon = 2; shooter.gun_catalogue_id = gun.catalogue_id = 6; gun.name = "AK-130 [Twin";
            shooter.weapon_inventory = {missile, gun};
            shooter.vertical = {};
            auto shown = map_range_rings(ring(shooter), true, pick);
            check(shown.size() == 1 && shown[0].kind == RangeRingKind::Gun && shown[0].state == RangeRingState::Inactive);
            check(shown[0].radius_nm == 11.0 && shown[0].label == "AK-130, needs fire-control radar, range");
            shooter.doctrine[DoctrineField::RangeSurface] = 100;
            shown = map_range_rings(ring(shooter), true); // Nothing selected: both, the gun dimmed.
            check(shown.size() == 2 && shown[0].state == RangeRingState::Inactive && shown[1].radius_nm == 60.0);
            shooter.radar_active = true;
            shown = map_range_rings(ring(shooter), true, pick);
            check(std::any_of(shown.begin(), shown.end(), [](const RangeRing& r) {
                return r.kind == RangeRingKind::Gun && r.state == RangeRingState::Available && r.radius_nm == 8.0; }));
            pick.selected_weapon = 0;
            shooter.doctrine.set_weapon_control(WeaponControlStatus::Hold); shooter.doctrine[DoctrineField::RangeSurface] = 50;
            shown = map_range_rings(ring(shooter), true, pick);
            check(std::count_if(shown.begin(), shown.end(), [](const RangeRing& r) {
                return r.kind == RangeRingKind::WeaponLimit && (r.radius_nm == 60.0 || r.radius_nm == 30.0); }) == 2);
            check(std::none_of(shown.begin(), shown.end(), [](const RangeRing& r) { return r.kind == RangeRingKind::Gun; }));
            // A surface-to-air missile reaches 15 nm without a height-finding radar.
            shooter.weapon_inventory[0].surface_to_air = true;
            check(ring(shooter).weapons[0].reach_nm == 15.0f && ring(shooter).weapons[0].limit == WeaponLimit::HeightRadar);
            shooter.weapon_inventory[0].surface_to_air = false;
            shooter.weapon_inventory[0].category = WeaponInventoryCategory::Torpedo; // Any depth will do.
            shooter.vertical.domain = OperatingDomain::Submerged; shooter.vertical.depth_m = 200.0;
            check(ring(shooter).weapons[0].reach_nm == 60.0f);
            shooter.vertical = {}; shooter.weapon_inventory[0] = missile; shooter.weapon_inventory[0].quantity = 0;
            check(ring(shooter).weapon_range_nm == 0.0f);
            shown = map_range_rings(ring(shooter), true, pick);
            check(std::none_of(shown.begin(), shown.end(), [](const RangeRing& r) { return r.kind == RangeRingKind::WeaponLimit; }));
        }
        { // A homing torpedo's seeker warns an intercept receiver, by bearing only.
            Entity listener{}; listener.id = 7701; listener.side = Side::Blue;
            SonarSensorRuntime ears{}; ears.sensor_id = 772; ears.passive_capable = ears.acoustic_intercept = true;
            ears.generation = 3; ears.bearing_error_deg = 10.0;
            listener.sonars = {ears};
            Entity torpedo{}; torpedo.id = 7702; torpedo.side = Side::Red; torpedo.is_missile = true; to_north(torpedo.lat) = 1.5;
            torpedo.vertical.domain = OperatingDomain::Submerged;
            torpedo.munition.kind = Munition::Torpedo; torpedo.munition.seeker_range_nm = 1.0;
            const auto warned = [&](MissileGuidance guidance) {
                torpedo.missile_guidance = guidance;
                std::deque<Entity> all{listener, torpedo};
                std::vector<GamePlatformEnvironment> places;
                for (const auto& e : all) places.push_back(evaluate_platform_environment(e.vertical));
                const auto phase = game_sensor_availability::prepare(all, places, 1.0);
                const auto environment = pair_environment(2, L::None);
                return sonar_sensor::detect_intercept(all[0], all[1], all[0].sonars[0], phase.sonar_emissions, 1.5, 1.0,
                    environment, game_sensor_availability::evaluate_pair(environment, true));
            };
            check(!warned(MissileGuidance::Search));
            const auto warning = warned(MissileGuidance::Terminal);
            check(warning && warning->nature == so::Nature::Torpedo && warning->classification_level == 1);
            check(warning && warning->measured_range_nm == 0.0 && std::string(warning->emitter.data()) == "Torpedo seeker");
        }
        { // Scenario conditions are checked when read.
            const auto parse = [](const char* text, double latitude) {
                return so::Conditions::parse(nlohmann::json::parse(text), "heavy", latitude);
            };
            const auto c = parse(R"({"water_depth_m":3000,"shipping":"heavy","sea_bottom":"rocky","ocean":"mediterranean"})", 35.0);
            check(c.rain == 3 && c.shipping == 2 && c.rocky_bottom && c.zone_spacing_nm == 20.0);
            check(parse("{}", 70.0).zone_spacing_nm == 25.0 && parse("{}", 40.0).zone_spacing_nm == 30.0);
            for (const char* bad : {R"({"water_depth_m":0})", R"({"shipping":"busy"})", R"({"ice":"thin"})", R"({"sea_bottom":"mud"})"}) {
                bool refused = false;
                try { parse(bad, 0.0); } catch (const std::exception&) { refused = true; }
                check(refused);
            }
        }
    }

    // A short window off the passive grid still pings, but never early.
    {
        SonarSensorRuntime sonar{};
        sonar.scan_interval_sec = 15.0;
        auto ping = [&](double now, bool emitting) {
            sonar_sensor::schedule_active_scan(sonar, emitting, now);
            return sonar.active_scan_due;
        };
        check(!ping(1.0, false) && ping(47.0, true) && !ping(50.0, true));
        check(!ping(51.0, false) && !ping(52.0, true)); // Toggling gains nothing.
        check(ping(62.3, true) && sonar.active_scheduled_scan_sec == 62.0);
        check(!ping(63.0, false) && ping(107.0, true));
    }

    // Re-selecting Intermittent on one sensor does not restart its cycle.
    {
        Simulation emcon; miles::map = {};
        Entity ship{};
        ship.id = 9980; ship.side = Side::Blue; ship.emcon_mode = EmconMode::Passive;
        RadarSensorRuntime radar{};
        radar.sensor_id = 98;
        ship.radars = {radar};
        SonarSensorRuntime sonar{};
        sonar.sensor_id = 99; sonar.active_capable = true;
        ship.sonars = {sonar};
        emcon.entities = {ship};
        auto order = [&](SensorFamily family, int id) {
            CommandPacket command{};
            command.controlled_id = ship.id;
            command.set_sensor_emcon = 1;
            command.sensor_family = family;
            command.sensor_id = id;
            command.sensor_emcon = EmconMode::Intermittent;
            check(emcon.queue_command(Side::Blue, command));
        };
        order(SensorFamily::Radar, 98); order(SensorFamily::Sonar, 99);
        for (int i = 0; i < 25; ++i) emcon.tick(1.0);
        order(SensorFamily::Radar, 98); order(SensorFamily::Sonar, 99);
        emcon.tick(1.0);
        check(emcon.entities[0].radars[0].emcon_elapsed_sec == 26.0);
        check(emcon.entities[0].sonars[0].emcon_elapsed_sec == 26.0);
    }

    // Every ship record loads. A launched missile gets a horizon-limited
    // altitude, and a new classification is announced once to its own side.
    {
        const std::filesystem::path root(HARPOON_SOURCE_DIR);
        const auto dir = std::filesystem::temp_directory_path() / "harpoon_core_sensor_regression";
        std::filesystem::create_directories(dir);
        std::ifstream base_input(root / "tests" / "scenarios" / "twoship.json");
        nlohmann::json base;
        base_input >> base;
        auto load = [&](Simulation& sim, const nlohmann::json& scenario) {
            const auto path = dir / "scenario.json";
            std::ofstream(path) << scenario.dump();
            const bool ok = miles::load(sim, path.string().c_str(), root);
            if (!ok) std::fprintf(stderr, "load error: %s\n", sim.load_error.c_str());
            return ok;
        };
        { // GR-019: "default" is the only loadout a scenario may name.
            auto scenario = base;
            scenario["units"][0]["loadout"] = "default";
            Simulation accepted; miles::map = {};
            check(load(accepted, scenario));
            for (const char* key : {"loadout", "weapons", "magazines", "stores", "ammo", "countermeasures"}) {
                scenario = base;
                scenario["units"][0][key] = nlohmann::json::array();
                const auto path = dir / "scenario.json";
                std::ofstream(path) << scenario.dump();
                Simulation refused; miles::map = {};
                check(!miles::load(refused, path.string().c_str(), root));
                check(refused.load_error.find("loadout") != std::string::npos);
            }
        }
        for (const auto& file : std::filesystem::directory_iterator(root / "database" / "ships")) {
            if (file.path().extension() != ".json") continue;
            std::ifstream input(file.path());
            nlohmann::json ship;
            input >> ship;
            auto scenario = base;
            scenario["units"][0]["ship_id"] = ship.at("ship_id");
            Simulation sim; miles::map = {};
            check(load(sim, scenario));
            // GR-019: the unit starts with exactly the catalogued stores.
            std::map<int, int> catalogued, carried;
            for (const auto& ref : ship.value("weapons", nlohmann::json::array()))
                catalogued[ref.at("weapon_id").get<int>()] +=
                    ref.contains("quantity") && ref.at("quantity").is_number() ? ref.at("quantity").get<int>() : 0;
            for (const auto& item : sim.entities[0].weapon_inventory) carried[item.catalogue_id] += item.quantity;
            for (const auto& item : sim.entities[0].countermeasure_inventory) carried[item.catalogue_id] += item.quantity;
            check(carried == catalogued);
            // A gun with no salvo size reports "out of ammunition" forever.
            for (const auto& weapon : sim.entities[0].weapon_inventory)
                if (weapon.category == WeaponInventoryCategory::Gun)
                    check(weapon.rounds_per_salvo > 0 && weapon.reload_sec > 0.0 &&
                          weapon.quantity >= weapon.rounds_per_salvo);
            // Surface combatants can defend themselves; submarines are not SKUNKs. Guns of the Second
            // World War are not rated against aircraft yet, and there was no chaff on these ships (GR-071).
            const Entity& loaded = sim.entities[0];
            if (loaded.is_submarine) check(loaded.contact_type == "subsurface");
            else if (!loaded.weapon_inventory.empty() && ship.value("era", std::string{}) != "WWII")
                check(std::any_of(loaded.weapon_inventory.begin(), loaded.weapon_inventory.end(), Simulation::is_anti_air_gun) && loaded.chaff_count > 0);
            for (const auto& weapon : sim.entities[0].weapon_inventory)
                if (weapon.catalogue_id == 109) {
                    check(weapon.supported_by_current_employment_model && weapon.quantity == 20);
                    check(weapon.bearing_only_launch && weapon.damage_dp > 0.0);
                    // High, fast cruise; slower at sea level once the seeker is on.
                    check(weapon.speed_kts == 1435.0 && *weapon.flight_altitude_m == 14000.0);
                    sim.tick(0.1);
                    Entity& kirov = sim.entities[0];
                    Entity& target = sim.entities[1];
                    to_east(target.lon) = east(kirov.lon) + 150.0; to_north(target.lat) = north(kirov.lat);
                    target.chaff_count = 0; target.jammer_fitted = false;
                    target.doctrine.set_weapon_control(WeaponControlStatus::Hold);
                    target.doctrine.set_self_defense(DoctrinePosture::Hold); // No SAMs (GR-017): this follows the missile.
                    auto& contact = sim.blue_contacts[target.id];
                    contact.target_id = target.id; contact.public_handle = 0x100000002ULL;
                    contact.kind = ContactKind::PassiveFix; contact.fcs_quality = FireControlQuality::Positional;
                    to_east(contact.estimated_lon) = east(target.lon); to_north(contact.estimated_lat) = north(target.lat);
                    contact.last_evidence_sec = contact.last_update_sec = sim.sim_time;
                    auto granit = weapon;
                    check(sim.launch_single_missile(kirov, target, granit, false));
                    const int before = target.dp;
                    bool cruised = false, attacked = false;
                    double previousHeight = 4.0, highest = 0.0;
                    for (int i = 0; i < 9000 && sim.entities.back().alive; ++i) {
                        sim.tick(0.1);
                        const Entity& missile = sim.entities.back();
                        const bool low = missile.missile_guidance != MissileGuidance::Midcourse;
                        check(missile.speed_kts == (low ? 1025.0 : 1435.0));
                        // It climbs to cruise height and dives; it never jumps.
                        const double height = *missile.vertical.altitude_m;
                        check(std::abs(height - previousHeight) <= 80.0);
                        check(low ? height <= previousHeight : height >= previousHeight);
                        highest = std::max(highest, height);
                        previousHeight = height;
                        cruised = cruised || !low; attacked = attacked || low;
                    }
                    check(highest == 14000.0 && previousHeight < 100.0);
                    check(cruised && attacked && target.dp == std::max(0, before - 59));
                }
        }

        auto scenario = base;
        scenario["units"][0]["emcon"]["radar"] = "active";
        Simulation engagement; miles::map = {};
        check(load(engagement, scenario));
        engagement.entities[1].radar_signature = RadarSignature::Large; // Inside radar range.
        int classified = 0;
        for (int i = 0; i < 60; ++i) engagement.tick(1.0);
        for (const auto& event : engagement.events_for_side(Side::Blue)) {
            if (event.text.find("CLASSIFIED [BLUE]") == std::string::npos) continue;
            ++classified;
            check(event.text.find("TRUE:") == std::string::npos);
        }
        check(classified == 1); // Announced once, not per scan.
        for (const auto& event : engagement.events_for_side(Side::Red))
            check(event.text.find("CLASSIFIED [BLUE]") == std::string::npos);

        Entity& shooter = engagement.entities[0];
        auto weapon = std::find_if(shooter.weapon_inventory.begin(), shooter.weapon_inventory.end(),
            [](const WeaponInventoryItem& item) {
                return item.supported_by_current_employment_model &&
                    item.category == WeaponInventoryCategory::Missile && !item.surface_to_air;
            });
        check(weapon != shooter.weapon_inventory.end());
        weapon->director_required = false;
        check(engagement.launch_single_missile(shooter, engagement.entities[1], *weapon, false));
        check(engagement.entities.back().is_missile);
        check(engagement.entities.back().vertical.altitude_m == 4.0);
        weapon->flight_altitude_m = 9000.0;
        check(engagement.launch_single_missile(shooter, engagement.entities[1], *weapon, false));
        check(engagement.entities.back().vertical.altitude_m == 4.0);
        check(engagement.entities.back().vertical.ordered_elevation_m == 9000.0);
        std::filesystem::remove_all(dir);
    }

    // ---- GR-015: bearing-only launch and active-radar seeker guidance ----
    {
        namespace guidance = game_missile_guidance;
        // Activation: by distance to the aim point, or after the enable
        // distance when the launch gave no range.
        MissileLaunchSolution point{}; to_east(point.aim_lon) = 50.0;
        check(std::abs(guidance::activation_distance(point, miles::at(30.0, 0.0).lon, miles::at(30.0, 0.0).lat, 30.0, 3.0) - 20.0) < 1e-6);
        MissileLaunchSolution line{}; line.bearing_only = true;
        line.bearing_deg = 90.0; line.bearing_sigma_deg = 1.0;
        check(std::isinf(guidance::activation_distance(line, miles::at(2.9, 0.0).lon, miles::at(2.9, 0.0).lat, 2.9, 3.0)));
        check(guidance::activation_distance(line, miles::at(3.0, 0.0).lon, miles::at(3.0, 0.0).lat, 3.0, 3.0) == 0.0);

        // Gates use only launch knowledge, and widen with time.
        check(guidance::gate_offset(point, miles::at(52.0, 0.0).lon, miles::at(52.0, 0.0).lat, 0.0).has_value());
        check(!guidance::gate_offset(point, miles::at(54.0, 0.0).lon, miles::at(54.0, 0.0).lat, 0.0).has_value());
        check(guidance::gate_offset(point, miles::at(54.0, 0.0).lon, miles::at(54.0, 0.0).lat, 360.0).has_value());
        check(guidance::gate_offset(line, miles::at(40.0, 2.5).lon, miles::at(40.0, 2.5).lat, 0.0).has_value());
        check(!guidance::gate_offset(line, miles::at(40.0, 6.0).lon, miles::at(40.0, 6.0).lat, 0.0).has_value());
        check(!guidance::gate_offset(line, miles::at(-5.0, 0.0).lon, miles::at(-5.0, 0.0).lat, 0.0).has_value());

        const auto lead = guidance::predicted_aim_point(0, 0, miles::at(50, 0).lon, 0, true, 0.0, 30.0, 500.0);
        check(std::abs(north(lead.second) - 30.0 * std::hypot(east(lead.first), north(lead.second)) / 500.0) < 1e-3);
        const auto still = guidance::predicted_aim_point(0, 0, miles::at(50, 0).lon, 0, false, 0.0, 30.0, 500.0);
        check(still.first == miles::at(50, 0).lon && still.second == 0.0);

        // Newest own bearing wins; stale bearings and other sources do not help.
        PlatformContactRecord custody{};
        check(!guidance::own_bearing(custody, 100.0));
        game_esm::Bearing esm{}; esm.degrees = 80.0; esm.error = 1.0; esm.measurement_time_sec = 95.0;
        SonarObservation sonar{}; sonar.kind = SonarObservationKind::Bearing;
        sonar.measured_bearing_deg = 82.0; sonar.bearing_sigma_deg = 2.0; sonar.time_sec = 98.0;
        custody.esm_observations = {esm}; custody.sonar_observations = {sonar};
        check(guidance::own_bearing(custody, 100.0)->degrees == 82.0);
        check(!guidance::own_bearing(custody, 140.0));

        // Catalogue gate: permission AND a seeker that can find the target.
        const nlohmann::json radar_seeker = {{"rf_emission_mode", "active_radar"},
            {"rf_emission_activation_phase", "terminal_acquisition"}};
        const nlohmann::json infrared = {{"rf_emission_mode", "non_radiating"},
            {"rf_emission_activation_phase", "never"}};
        auto supports = [&](const nlohmann::json& bol, const nlohmann::json& director, const nlohmann::json& seeker) {
            return guidance::supports_bearing_only_launch({{"fire_control",
                {{"bearing_only_launch", bol}, {"director_required", director}}}, {"seeker_emission", seeker}}, 75.0);
        };
        check(supports(true, false, radar_seeker));
        check(!supports(nullptr, false, radar_seeker) && !supports(false, false, radar_seeker));
        check(!supports(true, true, radar_seeker) && !supports(true, false, infrared));
    }

    // End-to-end engagements with a synthetic active-radar weapon.
    {
        auto ship = [](uint32_t id, Side side, double x, double y, bool emitting) {
            Entity e{};
            e.id = id; e.side = side; to_east(e.lon) = x; to_north(e.lat) = y;
            e.dp = e.max_dp = 1000; e.radar_signature = RadarSignature::Large;
            e.emcon_mode = emitting ? EmconMode::Active : EmconMode::Passive;
            e.doctrine.set_self_defense(DoctrinePosture::Hold);
            return e;
        };
        auto shooter = [&](uint32_t id, double x, double y) {
            Entity e = ship(id, Side::Blue, x, y, false);
            ESMReceiverRuntime receiver{};
            receiver.sensor_id = 501; receiver.nominal_range_nm = 200.0; receiver.bearing_error_deg = 1.0;
            e.esm_receivers = {receiver};
            WeaponInventoryItem weapon{};
            weapon.catalogue_id = 1; weapon.name = "Test ASM"; weapon.role = "anti_ship";
            weapon.target_domains = {"surface"}; weapon.quantity = weapon.max_quantity = 4;
            weapon.min_range_nm = 3.0; weapon.max_range_nm = 75.0; weapon.speed_kts = 500.0;
            weapon.damage_dp = 10.0; weapon.supported_by_current_employment_model = true;
            weapon.bearing_only_launch = true;
            weapon.catalogue_attributes = {{"seeker_emission", {{"rf_emission_mode", "active_radar"},
                {"rf_emission_activation_phase", "terminal_acquisition"}}}};
            e.weapon_inventory = {weapon};
            std::snprintf(e.weapon_name, sizeof(e.weapon_name), "Test ASM");
            e.weapon_catalogue_id = 1;
            return e;
        };
        auto fire = [](Simulation& sim, uint32_t shooter_id, uint32_t target_id) {
            CommandPacket command{};
            command.controlled_id = shooter_id;
            command.fire_missile = 1;
            command.target_contact_handle = sim.blue_contacts.at(target_id).public_handle;
            const size_t before = sim.entities.size();
            check(sim.queue_command(Side::Blue, command));
            sim.tick(0.1);
            return sim.entities.size() > before;
        };
        auto logged = [](const Simulation& sim, const char* text) {
            return std::any_of(sim.event_log.begin(), sim.event_log.end(), [&](const std::string& line) {
                return line.find(text) != std::string::npos; });
        };

        // Fired down an ESM bearing with range unknown: silent past launch,
        // radiating from the enable distance, locking on its own returns.
        Simulation bol; miles::map = {};
        bol.next_id = 100;
        bol.entities = {shooter(1, 0, 0), ship(2, Side::Red, 40.0, 0.0, true)};
        bol.entities[1].heading_deg = 0.0; bol.entities[1].speed_kts = 20.0;
        bol.tick(1.0);
        check(bol.blue_contacts.at(2).fcs_quality == FireControlQuality::BearingOnly);
        const auto picture = bol.build_snapshot(Side::Blue);
        const auto own = std::find_if(picture.tracks.begin(), picture.tracks.end(),
            [](const TrackState& t) { return t.id == 1; });
        check(own->weapons[0].bearing_only_launch == 1);
        const auto target_track = std::find_if(picture.tracks.begin(), picture.tracks.end(),
            [&](const TrackState& t) { return t.id == bol.blue_contacts.at(2).public_handle; });
        check(!contact_quality_allows_engagement(&*target_track));
        check(weapon_allows_engagement(&*target_track, &own->weapons[0]));
        check(fire(bol, 1, 2));
        {
            const Entity& missile = bol.entities.back();
            check(missile.missile_guidance == MissileGuidance::Midcourse && missile.target_id == 0);
            check(!missile.missile_seeker_emitting && missile.missile_launch.bearing_only);
            check(std::abs(std::remainder(missile.heading_deg - 90.0, 360.0)) <= 1.5);
            const auto snapshot = bol.build_snapshot(Side::Blue);
            for (size_t i = 0; i < snapshot.track_count; ++i)
                if (snapshot.tracks[i].is_missile) check(snapshot.tracks[i].missile_estimated_impact_sec < 0.0f);
        }
        // The target stops radiating, so ESM can no longer help anyone.
        bol.entities[1].emcon_mode = EmconMode::Passive;
        const double launch_heading = bol.entities.back().heading_deg;
        double enabled_at = -1.0, locked_range = -1.0;
        for (int i = 0; i < 6000 && bol.entities.back().alive; ++i) {
            bol.tick(0.1);
            const Entity& missile = bol.entities.back();
            if (enabled_at < 0.0 && missile.missile_seeker_emitting) enabled_at = missile.missile_distance_travelled_nm;
            if (missile.missile_guidance == MissileGuidance::Terminal) {
                if (locked_range < 0.0) locked_range = std::hypot(
                    east(missile.lon) - east(bol.entities[1].lon), north(missile.lat) - north(bol.entities[1].lat));
                check(missile.target_id == 2);
            } else if (missile.alive) {
                check(missile.target_id == 0 && angular_error_deg(missile.heading_deg, launch_heading) < 0.01);
            }
        }
        check(enabled_at > 2.999 && enabled_at < 3.1);
        check(locked_range > 10.0 && locked_range < 18.76);
        check(bol.entities[1].dp == 990); // Hit a target that had moved off the launch bearing.

        // No own bearing: another ship's line of bearing is not enough.
        Simulation borrowed; miles::map = {};
        borrowed.next_id = 100;
        borrowed.entities = {shooter(1, 0, 0), shooter(3, 0, 10), ship(2, Side::Red, 40.0, 0.0, true)};
        borrowed.entities[0].esm_receivers.clear();
        borrowed.tick(1.0);
        check(!fire(borrowed, 1, 2) && borrowed.entities[0].weapon_inventory[0].quantity == 4);
        check(logged(borrowed, "no current line of bearing of its own"));

        // The same shot is refused for a weapon without the permission.
        Simulation refused; miles::map = {};
        refused.next_id = 100;
        refused.entities = {shooter(1, 0, 0), ship(2, Side::Red, 40.0, 0.0, true)};
        refused.entities[0].weapon_inventory[0].bearing_only_launch = false;
        refused.tick(1.0);
        check(!fire(refused, 1, 2));

        // The seeker cannot identify ships: a neutral on the line is hit first,
        // while one well off the line is ignored.
        Simulation bystander; miles::map = {};
        bystander.next_id = 100;
        bystander.entities = {shooter(1, 0, 0), ship(2, Side::Red, 40.0, 0.0, true),
            ship(3, Side::Neutral, 20.0, 0.5, false), ship(4, Side::Neutral, 15.0, 9.0, false)};
        bystander.tick(1.0);
        check(fire(bystander, 1, 2));
        for (int i = 0; i < 6000 && bystander.entities.back().alive; ++i) bystander.tick(0.1);
        check(bystander.entities[2].dp == 990 && bystander.entities[1].dp == 1000 &&
              bystander.entities[3].dp == 1000);

        // Positional launch: flies to the frozen aim point. A target that has
        // gone is searched for and missed, never followed by its true position.
        for (const bool target_leaves : {false, true}) {
            Simulation positional; miles::map = {};
            positional.next_id = 100;
            positional.entities = {shooter(1, 0, 0), ship(2, Side::Red, 60.0, 0.0, false)};
            auto& contact = positional.blue_contacts[2];
            contact.target_id = 2; contact.public_handle = 0x100000001ULL; contact.track_number = 1;
            contact.kind = ContactKind::PassiveFix; contact.fcs_quality = FireControlQuality::Positional;
            to_east(contact.estimated_lon) = 60.0; contact.uncertainty_major_nm = 0.5;
            check(fire(positional, 1, 2));
            if (target_leaves) to_north(positional.entities[1].lat) = 30.0;
            double activation = -1.0;
            for (int i = 0; i < 9000 && positional.entities.back().alive; ++i) {
                positional.tick(0.1);
                const Entity& missile = positional.entities.back();
                if (activation < 0.0 && missile.missile_seeker_emitting) activation = 60.0 - east(missile.lon);
                if (missile.missile_guidance == MissileGuidance::Midcourse)
                    check(std::abs(north(missile.lat)) < 1e-6 && missile.target_id == 0);
            }
            check(activation > 18.6 && activation < 18.76);
            check(positional.entities[1].dp == (target_leaves ? 1000 : 990));
            check(logged(positional, target_leaves ? "MISSILE SPLASH" : "SEEKER LOCK"));
        }

        // Losing the target after lock returns the missile to search instead
        // of destroying it.
        Simulation loss; miles::map = {};
        loss.next_id = 100;
        loss.entities = {shooter(1, 0, 0), ship(2, Side::Red, 40.0, 0.0, true)};
        loss.tick(1.0);
        check(fire(loss, 1, 2));
        for (int i = 0; i < 6000 && loss.entities.back().missile_guidance != MissileGuidance::Terminal; ++i)
            loss.tick(0.1);
        loss.entities[1].alive = false;
        loss.tick(0.1);
        check(loss.entities.back().alive && loss.entities.back().target_id == 0 &&
              loss.entities.back().missile_guidance == MissileGuidance::Search);
        check(!logged(loss, "SELF-DESTRUCT"));
        // Seeker state names ships, so it stays in the server log.
        for (const auto& event : loss.events_for_side(Side::Blue))
            check(event.text.find("SEEKER") == std::string::npos);
    }

    // Shared detection rules apply to the seeker: horizon, rain, signature,
    // field of view and no submerged targets.
    {
        Entity missile{}, target{};
        missile.id = 1; missile.is_missile = true; missile.heading_deg = 90.0;
        missile.missile_seeker.detection_range_nm = 20.0;
        target.id = 2; to_east(target.lon) = 10.0; target.radar_signature = RadarSignature::Large;
        GameDetectionEnvironment clear{OperatingDomain::Air, OperatingDomain::Surface, true, 1.0, 1.0, 100.0};
        auto hits = [&](const GameDetectionEnvironment& environment) {
            int count = 0;
            for (int t = 0; t < 4000; ++t) {
                missile.missile_seeker.scheduled_scan_sec = t;
                if (game_missile_guidance::seeker_look(missile, target, environment, t)) ++count;
            }
            return count / 4000.0;
        };
        check(hits(clear) == 1.0); // GR-020: a ship inside radar range is always seen.
        missile.missile_seeker.generation = 5; // GR-025: resists clutter like a third-generation radar.
        auto rain = clear; rain.rain_clutter = 11; // Net 3, 60% of 20 nm.
        check(hits(rain) == 1.0);
        to_east(target.lon) = 12.1; check(hits(rain) == 0.0 && hits(clear) == 1.0); to_east(target.lon) = 10.0;
        auto low = clear; low.horizon_nm = 9.0;
        check(hits(low) == 0.0);
        target.radar_signature = RadarSignature::Small; // 6.3 nm reach.
        check(hits(clear) == 0.0);
        target.radar_signature = RadarSignature::Large;
        missile.heading_deg = 0.0;
        check(hits(clear) == 0.0);
        missile.heading_deg = 90.0; target.vertical.domain = OperatingDomain::Submerged;
        check(hits(clear) == 0.0);
    }

    // Catalogue: exactly the documented weapons are offered for this launch.
    {
        const std::filesystem::path root(HARPOON_SOURCE_DIR);
        int offered = 0;
        for (const auto& file : std::filesystem::directory_iterator(root / "database" / "weapons")) {
            if (file.path().extension() != ".json") continue;
            std::ifstream input(file.path());
            nlohmann::json weapon;
            input >> weapon;
            const auto& attributes = weapon.at("game_attributes");
            const double range = attributes.contains("max_range_nm") && attributes.at("max_range_nm").is_number()
                ? attributes.at("max_range_nm").get<double>() : 0.0;
            if (!game_missile_guidance::supports_bearing_only_launch(attributes, range)) continue;
            ++offered;
            check(weapon.at("weapon_id") == 1912 || weapon.at("weapon_id") == 1840 || weapon.at("weapon_id") == 109 ||
                weapon.at("weapon_id") == 999000234 || weapon.at("weapon_id") == 999000284 || weapon.at("weapon_id") == 999000285);
        }
        check(offered == 6); // Harpoon from ships and aircraft, Granit, the Tomahawk TASM and the two anti-radiation missiles (GR-115).
    }
    // GR-017: SAMs, torpedoes and anti-submarine weapons, using catalogue fits.
    {
        const std::filesystem::path root(HARPOON_SOURCE_DIR);
        const auto dir = std::filesystem::temp_directory_path() / "harpoon_core_gr017";
        std::filesystem::create_directories(dir);
        std::ifstream base_input(root / "tests" / "scenarios" / "twoship.json");
        nlohmann::json base;
        base_input >> base;
        // Unit 0 fires at unit 1. Both hold fire unless the test says otherwise.
        const auto setup = [&](Simulation& sim, int shooter, int target, double range_nm) {
            auto scenario = base;
            scenario["units"][0]["ship_id"] = shooter;
            scenario["units"][1]["ship_id"] = target;
            const auto path = dir / "scenario.json";
            std::ofstream(path) << scenario.dump();
            check(miles::load(sim, path.string().c_str(), root));
            check(sim.entities.size() == 2 && sim.entities[0].side != sim.entities[1].side);
            for (auto& e : sim.entities) {
                e.doctrine.set_weapon_control(WeaponControlStatus::Hold);
                e.doctrine.set_self_defense(DoctrinePosture::Hold);
                e.speed_kts = 0.0; e.heading_deg = 0.0;
            }
            to_east(sim.entities[1].lon) = east(sim.entities[0].lon) + range_nm;
            to_north(sim.entities[1].lat) = north(sim.entities[0].lat);
        };
        const auto track = [](Simulation& sim, Side side, const Entity& target, FireControlQuality quality) {
            auto& contacts = side == Side::Blue ? sim.blue_contacts : sim.red_contacts;
            auto& contact = contacts[target.id];
            contact.created_sec = -1.0e4; // Long enough ago for any combat system (GR-128).
            contact.target_id = target.id;
            contact.public_handle = 0x100000000ULL + target.id;
            contact.kind = quality == FireControlQuality::Positional ? ContactKind::PassiveFix : ContactKind::EsmLob;
            contact.fcs_quality = quality;
            to_east(contact.estimated_lon) = east(target.lon); to_north(contact.estimated_lat) = north(target.lat);
            contact.last_evidence_sec = contact.last_update_sec = sim.sim_time;
            contact.uncertainty_major_nm = 0.1;
        };
        const auto weapon = [](Entity& ship, const char* text) -> WeaponInventoryItem& {
            for (auto& item : ship.weapon_inventory)
                if (item.name.find(text) != std::string::npos) return item;
            check(false);
            return ship.weapon_inventory.front();
        };
        const auto radiate = [](Entity& ship, bool on) {
            ship.emcon_mode = on ? EmconMode::Active : EmconMode::Passive;
            ship.radar_active = on;
            for (auto& radar : ship.radars) { radar.mode_overridden = false; radar.active_emitting = on; }
        };
        const auto inbound = [](Simulation& sim, Entity& victim, uint32_t id, double range_nm) -> Entity& {
            Entity missile{};
            missile.id = id; missile.is_missile = true;
            missile.side = victim.side == Side::Blue ? Side::Red : Side::Blue;
            missile.contact_type = "unknown_missile";
            missile.vertical.domain = OperatingDomain::Air; missile.vertical.altitude_m = 50.0;
            to_east(missile.lon) = east(victim.lon) + range_nm; to_north(missile.lat) = north(victim.lat);
            missile.heading_deg = 270.0; missile.speed_kts = 500.0;
            missile.target_id = victim.id; missile.fuel_remaining_nm = 100.0; missile.missile_damage_dp = 10;
            std::snprintf(missile.name, sizeof(missile.name), "Test ASM");
            sim.entities.push_back(missile);
            return sim.entities.back();
        };

        // Every carried missile and torpedo with performance data is launchable.
        for (const auto& file : std::filesystem::directory_iterator(root / "database" / "ships")) {
            if (file.path().extension() != ".json") continue;
            std::ifstream input(file.path());
            nlohmann::json record;
            input >> record;
            Simulation sim; miles::map = {};
            setup(sim, record.at("ship_id").get<int>(), 593, 5.0);
            for (const auto& item : sim.entities[0].weapon_inventory)
                check(item.category == WeaponInventoryCategory::Gun || item.supported_by_current_employment_model);
        }

        // SAM: needs a radiating director, then intercepts; chance is applied at intercept.
        int intercepts = 0;
        for (int trial = 0; trial < 40; ++trial) {
            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 60.0);
            Entity& perry = sim.entities[0];
            Entity& missile = inbound(sim, perry, 5000 + trial, 15.0);
            track(sim, perry.side, missile, FireControlQuality::Positional);
            auto& sam = weapon(perry, "SM-1MR");
            radiate(perry, false);
            check(!sim.launch_single_missile(perry, missile, sam, false) && sam.quantity == 32);
            radiate(perry, true);
            check(sim.launch_single_missile(perry, missile, sam, false) && sam.quantity == 31);
            check(!sim.launch_single_missile(perry, missile, sam, false)); // Launcher interval.
            const uint32_t sam_id = sim.entities.back().id;
            for (int i = 0; i < 900 && std::any_of(sim.entities.begin(), sim.entities.end(),
                    [&](const Entity& e) { return e.id == sam_id && e.alive; }); ++i) sim.tick(0.1);
            if (!missile.alive) ++intercepts;
        }
        check(intercepts > 15 && intercepts < 40); // 60% by its rating.

        // GR-020: beyond 15 nm the firing ship needs a working height-finding radar.
        {
            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 60.0);
            Entity& perry = sim.entities[0];
            Entity& missile = inbound(sim, perry, 5090, 18.0);
            track(sim, perry.side, missile, FireControlQuality::Positional);
            radiate(perry, true);
            auto& sam = weapon(perry, "SM-1MR");
            check(!sim.launch_single_missile(perry, missile, sam, false));
            perry.radars.front().height_finding = true;
            check(sim.launch_single_missile(perry, missile, sam, false));
            // Guiding a missile makes the director audible, once per launch.
            check(std::count_if(perry.radars.begin(), perry.radars.end(), [&](const RadarSensorRuntime& radar) {
                return radar.guiding_until_sec > sim.sim_time; }) == 1);
        }

        // Losing the director in flight loses the missile.
        {
            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 60.0);
            Entity& perry = sim.entities[0];
            Entity& missile = inbound(sim, perry, 5100, 14.0);
            track(sim, perry.side, missile, FireControlQuality::Positional);
            radiate(perry, true);
            check(sim.launch_single_missile(perry, missile, weapon(perry, "SM-1MR"), false));
            Entity& sam = sim.entities.back();
            sim.tick(0.1);
            check(sam.alive);
            radiate(perry, false);
            sim.tick(0.1);
            check(!sam.alive && missile.alive);
        }

        // Automatic defence: silent on Hold or with radar off, two missiles per
        // threat, and no more threats at once than there are guidance channels.
        for (const auto& [ship_id, expected] : {std::pair{1769, 2}, std::pair{593, 6}}) {
            Simulation sim; miles::map = {};
            setup(sim, ship_id, 1169, 80.0);
            Entity& ship = sim.entities[0];
            std::string recognized = "hostile_anti_ship_missile";
            std::vector<uint32_t> ids;
            for (int i = 0; i < 8; ++i) ids.push_back(inbound(sim, ship, 5200 + i, 14.0 + 0.01 * i).id);
            const auto defend = [&]() {
                for (int i = 0; i < 40; ++i) {
                    for (const auto id : ids)
                        for (const auto& e : sim.entities)
                            if (e.id == id) {
                                track(sim, ship.side, e, FireControlQuality::Positional);
                                (ship.side == Side::Blue ? sim.blue_contacts : sim.red_contacts)[id].contact_type = recognized;
                            }
                    ship.sam_cooldown_sec = 0.0;
                    sim.evaluate_defense_doctrine(ship);
                }
                std::map<uint32_t, int> count;
                for (const auto& e : sim.entities)
                    if (e.munition.kind == Munition::Sam) ++count[e.munition.intended_target_id];
                return count;
            };
            radiate(ship, true);
            check(defend().empty()); // Hold posture.
            ship.doctrine.set_self_defense(DoctrinePosture::Tight);
            radiate(ship, false);
            check(defend().empty());
            radiate(ship, true);
            recognized = "air";
            check(defend().empty()); // GR-028: not recognized as a missile.
            recognized = "unknown_missile";
            check(defend().empty()); // Not closing on us.
            recognized = "hostile_anti_ship_missile";
            const auto engaged = defend();
            check(static_cast<int>(engaged.size()) >= expected);
            for (const auto& [id, count] : engaged) check(count <= 2);
        }

        // Torpedo: homes on a submarine from a track, and never on its launcher.
        int hits = 0;
        for (int trial = 0; trial < 20; ++trial) {
            Simulation sim; miles::map = {};
            setup(sim, 1769, 130, 3.0);
            Entity& perry = sim.entities[0];
            Entity& victor = sim.entities[1];
            victor.doctrine.set_self_defense(DoctrinePosture::Hold);
            sim.sim_time = trial * 7.0;
            track(sim, perry.side, victor, FireControlQuality::Positional);
            const int before = victor.dp;
            check(sim.launch_single_missile(perry, victor, weapon(perry, "Mk46"), false));
            check(sim.entities.back().vertical.domain == OperatingDomain::Submerged);
            for (int i = 0; i < 7000 && sim.entities.back().alive; ++i) sim.tick(0.1);
            check(!sim.entities.back().alive && perry.dp == perry.max_dp);
            if (!victor.alive || victor.damage.abandoned() || victor.dp <= before - 52) ++hits; else check(victor.dp == before);
        }
        check(hits >= 10 && hits < 20); // 70% for each attack, and a miss is followed by another.

        // GR-026: published damage points, breakpoints and effects.
        for (const auto& file : std::filesystem::directory_iterator(root / "database" / "ships")) {
            if (file.path().extension() != ".json") continue;
            std::ifstream input(file.path());
            nlohmann::json record;
            input >> record;
            if (!record.contains("harpoon_v")) continue;
            const int points = record["game_attributes"]["damage_points"].get<int>();
            const auto& steps = record["harpoon_v"]["damage_steps"];
            check(steps.size() == 6 && steps[5]["damage_points"] == points);
            const double fractions[] = {0.25, 0.50, 0.75, 0.90};
            for (int i = 0; i < 4; ++i) {
                const int lost = steps[i + 1]["damage_points"].get<int>();
                check(game_damage::breakpoint_dp(points, fractions[i]) == lost);
                check(game_damage::speed_fraction(points, lost - 1) > game_damage::speed_fraction(points, lost));
            }
        }
        {
            Simulation sim; miles::map = {};
            setup(sim, 1769, 130, 5.0);
            Entity& perry = sim.entities[0];
            Entity& victor = sim.entities[1];
            auto& gun = weapon(perry, "76mm");
            check(perry.max_dp == 143 && victor.max_dp == 145 && weapon(perry, "Harpoon").damage_dp == 40.0);
            // 18 points in three minutes at short range, 15 at medium, 12 beyond the last band.
            const auto burst = [&](double nm) { return game_damage::gun_burst_damage(gun.gun_damage, nm, gun.reload_sec); };
            check(std::abs(burst(1.0) * 60 - 18.0) < 1e-9 && std::abs(burst(5.0) * 60 - 15.0) < 1e-9 && std::abs(burst(12.0) * 60 - 12.0) < 1e-9);
            for (int i = 0; i < 60; ++i) sim.apply_hull_damage(perry, burst(1.0), "gun");
            check(perry.dp == 143 - 18);
            const auto harpoon_limit = [&]() {
                const auto snapshot = sim.build_snapshot(perry.side);
                for (size_t i = 0; i < snapshot.track_count; ++i)
                    if (snapshot.tracks[i].id == perry.id)
                        for (size_t w = 0; w < snapshot.tracks[i].weapon_count; ++w)
                            if (std::strstr(snapshot.tracks[i].weapons[w].name, "Harpoon")) return snapshot.tracks[i].weapons[w].limit;
                check(false);
                return WeaponLimit::None;
            };
            perry.speed_kts = perry.max_speed_kts;
            sim.apply_hull_damage(perry, 17, "test");
            check(perry.max_speed_kts == perry.base_max_speed_kts); // 35 lost.
            sim.apply_hull_damage(perry, 1, "test");
            check(perry.max_speed_kts == perry.base_max_speed_kts * 0.75);
            sim.apply_hull_damage(perry, 71, "test"); // 107 lost, 36 left: just over a quarter.
            check(!perry.massive_damage() && harpoon_limit() != WeaponLimit::Damaged);
            sim.apply_hull_damage(perry, 1, "test");
            check(perry.massive_damage() && perry.alive);
            check(harpoon_limit() == WeaponLimit::Damaged);
            track(sim, perry.side, victor, FireControlQuality::Positional);
            check(!sim.launch_single_missile(perry, victor, weapon(perry, "Mk46"), false));
            const int rounds = gun.quantity;
            sim.fire_gun_salvo(perry, victor, gun, 1.0, true);
            check(gun.quantity == rounds);
            sim.apply_hull_damage(perry, 21, "test"); // 129 lost: stopped.
            check(perry.max_speed_kts == 0.0 && perry.alive);
            sim.apply_hull_damage(perry, 500, "test");
            check(perry.dp == 0 && !perry.alive);
            // A submarine this badly damaged comes up and stays up.
            victor.vertical.domain = OperatingDomain::Submerged; victor.vertical.depth_m = 100.0;
            victor.vertical.ordered_elevation_m = -100.0;
            sim.apply_hull_damage(victor, 109, "test");
            check(victor.vertical.ordered_elevation_m == 0.0);
            CommandPacket dive{}; dive.controlled_id = victor.id;
            dive.set_elevation = 1; dive.target_elevation_m = -200.0f;
            check(sim.queue_command(victor.side, dive));
            for (int i = 0; i < 600; ++i) sim.tick(0.1);
            check(victor.vertical.ordered_elevation_m == 0.0 && victor.vertical.depth_m < 100.0);
            check(std::any_of(sim.event_log.begin(), sim.event_log.end(), [](const auto& line) {
                return std::string(line).find("too badly damaged to dive") != std::string::npos; }));
        }
        { // GR-029: who may be engaged, from side knowledge alone.
            namespace rules = game_doctrine;
            Doctrine d;
            SideContact c;
            c.contact_type = "surface";
            const auto allowed = [&] { return rules::may_engage(d, c).allowed; };
            for (const auto who : {ContactAffiliation::Unknown, ContactAffiliation::Hostile}) { c.affiliation = who; check(!allowed()); }
            d[DoctrineField::WeaponsSurface] = 1; // Tight.
            c.affiliation = ContactAffiliation::Unknown; check(!allowed());
            c.affiliation = ContactAffiliation::Hostile; check(allowed());
            c.contact_type = "air"; check(!allowed()); // Each kind of target has its own setting.
            c.contact_type = "surface"; d[DoctrineField::WeaponsSurface] = 2; // Free.
            c.affiliation = ContactAffiliation::Unknown; check(allowed());
            c.affiliation = ContactAffiliation::Neutral; check(!allowed());
            c.affiliation = ContactAffiliation::Friendly; check(!allowed());
            c.affiliation = ContactAffiliation::Hostile; d.set_weapon_control(WeaponControlStatus::Free);
            for (const char* type : {"hostile_anti_ship_missile", "torpedo", "emitter", "unknown"}) { c.contact_type = type; check(!allowed()); }
            c.motion_known = true; check(allowed() && rules::target_kind(c) == rules::TargetKind::Surface);
            c.uncertainty_major_nm = 2.0;
            d[DoctrineField::UncertainTargets] = 0; check(!rules::position_good_enough(d, c, 1.0));
            d[DoctrineField::UncertainTargets] = 1; check(rules::position_good_enough(d, c, 1.0) && !rules::position_good_enough(d, c, 0.5));
            d[DoctrineField::UncertainTargets] = 2; check(rules::position_good_enough(d, c, 0.1));

            Doctrine read;
            check(rules::read(nlohmann::json{{"weapons_air", "tight"}, {"uncertain_targets", "precise_only"}, {"auto_guns", false}, {"range_air", 50}}, read) ==
                  (doctrine_bit(DoctrineField::WeaponsAir) | doctrine_bit(DoctrineField::UncertainTargets) |
                   doctrine_bit(DoctrineField::AutoGuns) | doctrine_bit(DoctrineField::RangeAir)));
            check(read[DoctrineField::WeaponsAir] == 1 && read[DoctrineField::UncertainTargets] == 0 && read[DoctrineField::AutoGuns] == 0 && read[DoctrineField::RangeAir] == 50);
            for (const auto& bad : {nlohmann::json{{"weapon_air", "tight"}}, nlohmann::json{{"weapons_air", "maybe"}}, nlohmann::json{{"range_air", 52}}, nlohmann::json{{"rounds_air", 0}}}) {
                bool refused = false;
                try { rules::read(bad, read); } catch (const std::exception&) { refused = true; }
                check(refused);
            }
            std::set<std::string> keys;
            for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
                check(rules::valid(static_cast<DoctrineField>(i), Doctrine{}.value[i]));
                keys.insert(rules::fields()[i].key);
            }
            check(keys.size() == DOCTRINE_FIELDS);
        }
        { // GR-028: a merchant ahead of a missile's first plot did not fire it.
            SideContact missile, ship;
            missile.velocity_y = 600.0 / 3600.0; // North.
            missile.automatic.origin_sigma_nm = 0.1; ship.uncertainty_major_nm = 0.1;
            to_north(ship.estimated_lat) = -2.0; check(game_auto_classification::distance_to_launch_nm(missile, ship) < 0.01);
            to_north(ship.estimated_lat) = 0.1; check(game_auto_classification::distance_to_launch_nm(missile, ship) < 0.2); // Within the error.
            to_north(ship.estimated_lat) = 2.0; check(std::isinf(game_auto_classification::distance_to_launch_nm(missile, ship)));
            // Heard 12 seconds, or 2 nm, before the first plot.
            missile.created_sec = 100.0; missile.automatic.origin_sec = 112.0;
            to_north(ship.estimated_lat) = -1.0; check(std::isinf(game_auto_classification::distance_to_launch_nm(missile, ship)));
            to_north(ship.estimated_lat) = -2.5; check(game_auto_classification::distance_to_launch_nm(missile, ship) < 0.01);
        }
        { // Time to impact, and which unit a weapon contact threatens.
            using game_missile_guidance::intercept_seconds;
            check(std::abs(intercept_seconds(10.0, 0.0, 0.0, 0.0, 600.0) - 60.0) < 1e-6);
            check(std::abs(intercept_seconds(10.0, 0.0, 270.0, 600.0, 600.0) - 30.0) < 1e-6); // Head on.
            check(std::abs(intercept_seconds(10.0, 0.0, 90.0, 300.0, 600.0) - 120.0) < 1e-6); // Chasing.
            check(intercept_seconds(10.0, 0.0, 90.0, 600.0, 600.0) < 0.0 && intercept_seconds(10.0, 0.0, 90.0, 0.0, 0.0) < 0.0);

            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 60.0);
            Entity& perry = sim.entities[0];
            perry.speed_kts = 0.0;
            Entity shot{}; shot.id = 900; shot.is_missile = true; shot.alive = true; shot.side = sim.entities[1].side;
            to_east(shot.lon) = east(perry.lon); to_north(shot.lat) = north(perry.lat) + 40.0; shot.speed_kts = 600.0; shot.fired_at_id = sim.entities[1].id;
            sim.entities.push_back(shot);
            const Side side = sim.entities[0].side;
            const uint32_t own = sim.entities[0].id;
            track(sim, side, shot, FireControlQuality::Positional);
            auto& c = (side == Side::Blue ? sim.blue_contacts : sim.red_contacts)[900];
            c.contact_type = "hostile_anti_ship_missile"; c.classified = true; c.motion_known = true;
            c.estimated_speed_kts = 600.0; c.estimated_heading_deg = 180.0; c.velocity_x = 0.0; c.velocity_y = -600.0 / 3600.0;
            const auto seen = [&] {
                const auto picture = sim.build_snapshot(side);
                for (size_t i = 0; i < picture.track_count; ++i) if (picture.tracks[i].id == c.public_handle) return TrackState(picture.tracks[i]);
                check(false); return TrackState{};
            };
            auto t = seen();
            check(t.inbound == InboundThreat::Inbound && t.weapon_target_id == own && std::abs(t.missile_estimated_impact_sec - 240.0f) < 0.1f);
            // From the track, not the truth: the real missile is elsewhere.
            to_north(sim.entities.back().lat) += 20.0;
            check(std::abs(seen().missile_estimated_impact_sec - 240.0f) < 0.1f);
            c.contact_type = "unknown_missile"; // Not yet judged, or passing by.
            check(seen().inbound == InboundThreat::None);
            to_north(c.estimated_lat) = north(sim.entities[0].lat) + 10.0; c.velocity_x = 600.0 / 3600.0; c.velocity_y = 0.0;
            t = seen();
            check(t.inbound == InboundThreat::InWeaponRange && t.weapon_target_id == own && t.missile_estimated_impact_sec < 0.0f);
            for (auto& item : sim.entities[0].weapon_inventory) if (item.surface_to_air) item.quantity = 0;
            check(seen().inbound == InboundThreat::None);
            // Only a bearing: whoever hears the steady seeker is the target, time unknown.
            c.contact_type = "hostile_anti_ship_missile"; c.kind = ContactKind::EsmLob; c.motion_known = false;
            c.automatic.seeker_observer = own;
            t = seen();
            check(t.inbound == InboundThreat::Inbound && t.weapon_target_id == own && t.missile_estimated_impact_sec < 0.0f);
            // A ship is never an inbound weapon.
            c.contact_type = "surface"; check(seen().inbound == InboundThreat::None);
            // Its owner sees what it was fired at only while that is a contact.
            const Side firing = sim.entities[1].side;
            sim.entities.back().fired_at_id = own;
            const auto aimed = [&] {
                const auto picture = sim.build_snapshot(firing);
                for (size_t i = 0; i < picture.track_count; ++i) if (picture.tracks[i].id == 900) return uint64_t{picture.tracks[i].weapon_target_id};
                check(false); return uint64_t{0};
            };
            check(aimed() == 0);
            track(sim, firing, sim.entities[0], FireControlQuality::Positional);
            check(aimed() == 0x100000000ULL + own);
        }
        { // GR-029: sides, units, orders and scenarios.
            auto scenario = base;
            scenario["units"][0]["ship_id"] = 1769; scenario["units"][1]["ship_id"] = 130;
            const std::string first = scenario["units"][0]["side"];
            scenario["sides"] = {{{"id", first}, {"doctrine", {{"weapons_surface", "tight"}, {"chaff_reserve", 3}}},
                {"relations", {{"RED", "hostile"}, {"BLUE", "hostile"}}}}};
            scenario["units"][0]["doctrine"] = {{"chaff_reserve", 0}};
            const auto path = dir / "doctrine.json";
            std::ofstream(path) << scenario.dump();
            Simulation sim; miles::map = {};
            check(miles::load(sim, path.string().c_str(), root));
            Entity& perry = sim.entities[0];
            const Side side = perry.side;
            const auto value = [](const Entity& e, DoctrineField f) { return static_cast<int>(e.doctrine[f]); };
            check(value(perry, DoctrineField::WeaponsSurface) == 1 && value(perry, DoctrineField::ChaffReserve) == 0);
            check(value(sim.entities[1], DoctrineField::WeaponsSurface) == 1 && value(sim.entities[1], DoctrineField::ChaffReserve) == 1); // Only its play style (GR-104).
            const auto order = [&](Side from, DoctrineScope scope, uint32_t set, uint32_t reset, DoctrineField field, int number) {
                CommandPacket cmd{}; cmd.controlled_id = perry.id; cmd.doctrine_scope = scope;
                cmd.target_heading_deg = 123.0f; cmd.target_speed_kts = 1.0f; // Must be ignored.
                cmd.doctrine_set = set; cmd.doctrine_reset = reset; cmd.doctrine[field] = static_cast<uint8_t>(number);
                sim.queue_command(from, cmd); sim.tick(0.1);
            };
            // Nobody is hostile until identified, and the player's label stands.
            const uint32_t enemy = sim.entities[1].id;
            auto& contacts = side == Side::Blue ? sim.blue_contacts : sim.red_contacts;
            track(sim, side, sim.entities[1], FireControlQuality::Positional);
            contacts.at(enemy).contact_type = "surface"; contacts.at(enemy).classified = true;
            contacts.at(enemy).platform_identified = false; contacts.at(enemy).affiliation = ContactAffiliation::Unknown;
            sim.tick(1.0);
            check(contacts.at(enemy).affiliation == ContactAffiliation::Unknown);
            contacts.at(enemy).platform_identified = true;
            sim.tick(1.0);
            check(contacts.at(enemy).affiliation == ContactAffiliation::Hostile);
            contacts.at(enemy).affiliation = ContactAffiliation::Unknown;
            sim.tick(1.0);
            check(contacts.at(enemy).affiliation == ContactAffiliation::Unknown);
            // Identifying a ship corrects a wrong guess, but not the player.
            for (const bool manual : {false, true}) {
                contacts.at(enemy).automatic.identity_assessed = false;
                contacts.at(enemy).affiliation = ContactAffiliation::Neutral;
                contacts.at(enemy).affiliation_manually_assigned = manual;
                contacts.at(enemy).platform_identified = true;
                sim.tick(1.0);
                check(contacts.at(enemy).affiliation == (manual ? ContactAffiliation::Neutral : ContactAffiliation::Hostile));
            }
            contacts.clear();
            const uint32_t chaff = doctrine_bit(DoctrineField::ChaffReserve), ships = doctrine_bit(DoctrineField::WeaponsSurface);
            const double heading = perry.heading_deg;
            order(side, DoctrineScope::Side, ships | chaff, 0, DoctrineField::WeaponsSurface, 2);
            check(value(perry, DoctrineField::WeaponsSurface) == 2 && value(perry, DoctrineField::ChaffReserve) == 0 && perry.heading_deg == heading);
            order(side, DoctrineScope::Unit, 0, chaff, DoctrineField::ChaffReserve, 5);
            check(value(perry, DoctrineField::ChaffReserve) == 1 && perry.doctrine_own == 0); // Now the side's.
            order(side, DoctrineScope::Unit, ships, 0, DoctrineField::WeaponsSurface, 0);
            order(side, DoctrineScope::Side, ships, 0, DoctrineField::WeaponsSurface, 2);
            check(value(perry, DoctrineField::WeaponsSurface) == 0 && perry.doctrine_own == ships);
            order(side, DoctrineScope::Unit, ships, 0, DoctrineField::WeaponsSurface, 9); // Not a setting.
            order(sim.entities[1].side, DoctrineScope::Unit, ships, 0, DoctrineField::WeaponsSurface, 2); // Not theirs.
            check(value(perry, DoctrineField::WeaponsSurface) == 0);
            CommandPacket turn{}; turn.controlled_id = perry.id; turn.target_heading_deg = 45.0f; turn.target_speed_kts = 5.0f;
            sim.queue_command(side, turn); sim.tick(0.1);
            check(perry.ordered_heading_deg == 45.0 && value(perry, DoctrineField::WeaponsSurface) == 0); // Steering changes no rules.
            const auto snapshot = sim.build_snapshot(side), other = sim.build_snapshot(sim.entities[1].side);
            check(snapshot.side_doctrine[DoctrineField::WeaponsSurface] == 2 && other.side_doctrine[DoctrineField::WeaponsSurface] == 1);
        }
        { // GR-033: the rulebook's three-minute steps, as smooth motion.
            namespace handling = game_ship_handling;
            const auto near = [](double a, double b, double by) { return std::abs(a - b) <= by; };
            const auto go = [](handling::Motion m, const handling::Hull& hull, const handling::Helm& helm, double seconds) {
                for (double t = 0.0; t < seconds - 1e-9; t += 0.1) handling::advance(m, hull, helm, 0.1);
                return m;
            };
            const handling::Hull frigate{2, false, false, 32.0}, tanker{0, true, false, 15.0};
            const auto helm = [](double course, double speed) {
                handling::Helm h; h.course_deg = course; h.speed_kts = speed; h.limit_kts = 32.0; return h; };
            check(near(go({}, frigate, helm(0, 32), 180).speed_kts, 12.0, 0.01));
            check(near(go({0, 25}, frigate, helm(0, 32), 180).speed_kts, 31.0, 0.01));
            check(near(go({0, 30}, frigate, helm(0, 0), 180).speed_kts, 15.0, 0.01));
            check(near(go({}, tanker, helm(0, 15), 180).speed_kts, 4.0, 0.01));
            auto crash = helm(0, 30); crash.crash_stop = true;
            check(near(go({0, 30}, frigate, crash, 180).speed_kts, 0.0, 0.01));
            auto drift = helm(0, 30); drift.coasting = true;
            check(near(go({0, 30}, frigate, drift, 180).speed_kts, 22.5, 0.01));
            const auto back = go({0, 5}, frigate, helm(0, -16), 240); // One minute to stop, three gathering sternway.
            check(near(back.speed_kts, -6.0, 0.05) && back.heading_deg == 0.0);
            // One advance, 300 yards, brings the bow round by 45 degrees; the shorter way.
            const double advance_sec = 300 * 0.9144 / units::knots_to_mps(32.0);
            const auto turned = go({0, 32}, frigate, helm(270, 32), advance_sec);
            check(near(turned.heading_deg, 315.0, 1.5) && turned.rudder == -1 && near(turned.speed_kts, 31.2, 0.25));
            const auto tight = [&] { auto h = helm(90, 32); h.hard = true; return go({0, 32}, frigate, h, advance_sec); }();
            check(tight.heading_deg > 62.0 && tight.speed_kts < turned.speed_kts);
            check(go({0, 32}, frigate, helm(90, 32), 120).heading_deg == 90.0);
            check(go({0, 0}, frigate, helm(90, 0), 600).heading_deg == 0.0); // No steerage without way.
            auto circle = helm(0, 32); circle.jammed = true;
            const auto circling = go({0, 32, 1}, frigate, circle, 1800);
            check(circling.speed_kts > 12.0 && circling.speed_kts < 26.0);
            // Heavy weather. A submarine on the surface counts one class larger.
            check(handling::sea_limit_kts(frigate, false, false, 4) == 32.0 && handling::sea_limit_kts(frigate, false, false, 5) == 24.0);
            check(handling::sea_limit_kts(frigate, true, false, 5) == 32.0 && handling::sea_limit_kts(frigate, true, true, 9) == 32.0);
            check(handling::sea_limit_kts(frigate, false, false, 9) == handling::HEAVE_TO_KTS);

            // Waterjets turn as one class smaller, 60 degrees at a time, and gather way as with controllable pitch.
            const handling::Hull jet{2, false, false, 32.0, true}, big{0, false, false, 32.0, true}, boat{5, false, false, 20.0, true};
            check(handling::turning(jet, false, false).advance_yd == 200 && handling::turning(big, false, false).advance_yd == 300 && handling::turning(boat, false, false).advance_yd == 100);
            check(handling::speed_change(jet).low == 18 && handling::speed_change(boat).low == 25 && handling::speed_change(big).low == handling::speed_change({0, false, false, 32.0}).low);
            check(near(go({0, 32}, jet, helm(90, 32), 200 * 0.9144 / units::knots_to_mps(32.0)).heading_deg, 60.0, 1.5));
            // Too fast for the sea: the chance grows with the speed. Heaving to is another matter.
            check(handling::pounding_chance(24, 24, 32) == 0.0 && handling::pounding_chance(32, 24, 32) == 0.25 && handling::pounding_chance(32, 8, 32) == 0.75);
            check(handling::must_heave_to(32, 4) && !handling::must_heave_to(32, 8));

            // Where a ship's data sheet is published, the class tables give the same figures.
            int published = 0;
            for (const auto& file : std::filesystem::directory_iterator(std::string(HARPOON_SOURCE_DIR) + "/database/ships")) {
                if (file.path().extension() != ".json") continue;
                std::ifstream in(file.path()); const auto record = nlohmann::json::parse(in);
                if (!record.contains("harpoon_v") || !record["harpoon_v"].contains("maneuver")) continue;
                const auto& m = record["harpoon_v"]["maneuver"]; const auto& body = record["characteristics"];
                const auto tonnes = [&](const char* key) { return body.contains(key) && body[key].is_number() ? body[key].get<double>() : 0.0; };
                const handling::Hull hull{game_visual::size_class(game_visual::size_displacement_t(tonnes("displacement_standard_t"), tonnes("displacement_full_t"), 0.0, false)),
                    false, body["propulsion"].value("controllable_pitch", false), record["game_attributes"]["max_speed_kts"].get<double>()};
                const auto table = handling::speed_change(hull);
                check(table.low == m["acceleration_kts"]["to_75_percent"] && table.high == m["acceleration_kts"]["above_75_percent"] && table.braking == m["deceleration_kts"]);
                for (const bool hard : {false, true}) {
                    const auto& turn = m[hard ? "hard_turn" : "standard_turn"]; const auto ours = handling::turning(hull, false, hard);
                    check(ours.advance_yd == turn["advance_yd"] && ours.speed_loss_kts == turn["speed_loss_kts"]);
                }
                ++published;
            }
            check(published == 4);
        }
        { // GR-033: orders, limits and side effects in a game.
            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 8.0);
            Entity& perry = sim.entities[0];
            Entity& target = sim.entities[1];
            const Side side = perry.side;
            perry.heading_deg = 0.0; perry.speed_kts = 20.0;
            const Entity fresh = perry;
            const auto order = [&](float course, float speed, HelmMode mode = HelmMode::Preserve) {
                CommandPacket cmd{}; cmd.controlled_id = perry.id; cmd.target_heading_deg = course; cmd.target_speed_kts = speed; cmd.helm = mode;
                sim.queue_command(side, cmd); sim.tick(0.1);
            };
            const auto run = [&](double seconds) { for (double t = 0.0; t < seconds; t += 0.5) sim.tick(0.5); };
            const auto shown = [&](Side viewer) { const auto view = sim.build_snapshot(viewer);
                for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].solution == ContactSolution::Exact && view.tracks[i].id == perry.id) return view.tracks[i];
                return TrackState{}; };
            check(perry.controllable_pitch && !perry.merchant_hull);
            run(30); check(perry.speed_kts == 20.0 && perry.heading_deg == 0.0); // No order: carries on.
            order(90.0f, 60.0f);
            check(perry.heading_deg > 0.0 && perry.heading_deg < 1.0 && perry.speed_kts < 20.1);
            check(shown(side).ordered_heading_deg == 90.0f && shown(side).ordered_speed_kts == static_cast<float>(perry.base_max_speed_kts));
            check(shown(side).max_speed_kts == static_cast<float>(perry.base_max_speed_kts)); // The client offers no more.
            run(420); check(perry.heading_deg == 90.0 && perry.speed_kts == perry.base_max_speed_kts);
            // Other sides are told nothing about orders.
            const auto other = sim.build_snapshot(target.side);
            for (size_t i = 0; i < other.track_count; ++i)
                if (other.tracks[i].solution != ContactSolution::Exact) check(other.tracks[i].ordered_heading_deg == 0.0f && other.tracks[i].ordered_speed_kts == 0.0f && other.tracks[i].speed_limit_kts == 0.0f && other.tracks[i].max_speed_kts == 0.0f);

            // Damage takes the way off gradually, and repair brings it back.
            perry.damage.power_out = true; perry.damage.power_out_until_sec = sim.sim_time + 60.0; Simulation::update_speed_limit(perry);
            run(30); check(perry.speed_kts > 20.0 && perry.speed_kts < perry.base_max_speed_kts);
            run(600); check(perry.speed_kts == perry.base_max_speed_kts);

            // Astern: half speed at most, and the ship moves backwards.
            perry = fresh; perry.sonars.clear();
            order(0.0f, -60.0f); run(900);
            check(perry.astern && perry.speed_kts == perry.base_max_speed_kts / 2 && shown(side).astern && perry.heading_deg == 0.0);
            const double y = north(perry.lat); run(10); check(north(perry.lat) < y);

            // Evasive steering costs a quarter of the distance and needs 20 knots.
            perry = fresh; order(0.0f, 25.0f, HelmMode::Evasive); run(300);
            const double from = north(perry.lat); run(360);
            check(perry.steers_evasively() && std::abs(north(perry.lat) - from - 25.0 * 0.1 * 0.75) < 0.01);
            perry.speed_kts = 19.0; check(!perry.steers_evasively());

            // Crash stop: twice as quick, heard, and over when the ship lies still.
            perry = fresh; order(0.0f, 20.0f, HelmMode::CrashStop); run(1);
            check(perry.acoustic_cavitating); run(120);
            check(perry.speed_kts == 0.0 && perry.helm == HelmMode::Standard && perry.ordered_speed_kts == 0.0);

            // Hard rudder jams about once in twenty turns, then the ship circles until it is freed.
            int jams = 0;
            for (int i = 0; i < 600; ++i) {
                perry = fresh; order(i % 2 ? 90.0f : 270.0f, 20.0f, HelmMode::Hard);
                if (!perry.damage.rudder_jammed) continue;
                if (++jams > 1) continue;
                run(170); check(perry.heading_deg != 90.0 && perry.heading_deg != 270.0 && perry.rudder != 0);
                run(20000); check(!perry.damage.rudder_jammed && perry.rudder == 0);
            }
            check(jams > 10 && jams < 60);

            // Rough weather, shown to the player.
            perry = fresh; sim.sea_state = 6; order(0.0f, 29.0f); run(600);
            check(perry.speed_kts == perry.base_max_speed_kts / 2 && shown(side).sea_limited);
            // Pressing on is an order. It breaks the sonar dome, the steering or the hull.
            const auto press = [&](SwitchOrder what) { CommandPacket cmd{}; cmd.controlled_id = perry.id; cmd.target_speed_kts = 29.0f; cmd.press_on_order = what;
                sim.queue_command(side, cmd); sim.tick(0.1); };
            int domes = 0, steering = 0, flooded = 0, sound = 0;
            const size_t fitted = fresh.sonars.size();
            for (int i = 0; i < 60; ++i) {
                perry = fresh; perry.speed_kts = 29.0; press(SwitchOrder::On); run(200);
                check(perry.alive && perry.speed_kts > 20.0);
                if (perry.sonars.size() < fitted) ++domes;
                else if (perry.damage.rudder_jammed || perry.damage.rudder_disabled) ++steering;
                else if (perry.dp < fresh.dp || perry.damage.flood_pct > 0.0) ++flooded;
                else ++sound;
            }
            check(domes > 2 && steering > 2 && flooded > 2 && sound > 15 && sound < 50);
            perry = fresh; perry.speed_kts = 29.0; press(SwitchOrder::On); check(shown(side).press_on && shown(side).sea_limit_kts == 14.5f);
            press(SwitchOrder::Off); run(300); check(!perry.press_on && perry.speed_kts == perry.base_max_speed_kts / 2);
            sim.sea_state = 9; perry = fresh; order(0.0f, 29.0f); run(1200); check(perry.alive && perry.speed_kts == 4.0); // Heaves to by itself.
            press(SwitchOrder::On); run(400); check(!perry.alive);
        }
        { // GR-035: the rulebook's own collision examples (3.3.1, 3.3.2).
            namespace crash = game_collision;
            // Perry's bow into Krivak's side at 15 knots: 26 points against 20.
            const crash::Vessel perry{2, 15.0, 0.0, 0.0, 172.0}, krivak{2, 0.0, 90.0, 180.0, 162.0};
            const auto ram = crash::resolve(perry, krivak, 12, 22);
            check(ram.bow_a && !ram.bow_b && ram.locked && std::lround(ram.damage_b) == 26 && std::lround(ram.damage_a) == 20);
            // Cruiser and destroyer at a quarter angle: the smaller one keeps half its speed.
            const crash::Vessel cruiser{1, 20.0, 0.0, 45.0, 300.0}, destroyer{2, 20.0, 270.0, 225.0, 200.0}, corvette{3, 20.0, 270.0, 225.0, 100.0};
            const auto quarter = crash::resolve(cruiser, destroyer, 10, 10);
            check(!quarter.locked && quarter.speed_a == 0.75 && quarter.speed_b == 0.5 && crash::resolve(cruiser, corvette, 10, 10).speed_a == 1.0);
            // Bow to bow is a glancing blow: half damage at the combined speed.
            const auto glancing = crash::resolve({2, 10.0, 0.0, 0.0, 100.0}, {2, 10.0, 180.0, 180.0, 200.0, true}, 10, 10);
            check(!glancing.locked && glancing.speed_a == 1.0 && std::abs(glancing.damage_b - 7.0) < 1e-9 && std::abs(glancing.damage_a - 28.0) < 1e-9);
            check(crash::modifiers(perry, krivak, 100.0) == 0 && crash::modifiers({3, 25.0}, {0, 10.0, 0, 0, 0, false, true, true}, 10.0) == 7);

            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 8.0);
            Entity& one = sim.entities[0]; Entity& two = sim.entities[1];
            const Entity first = one, second = two;
            int hits = 0; const int trials = 400;
            for (int i = 0; i < trials; ++i) {
                one = first; two = second; to_east(one.lon) = 0; to_north(one.lat) = 0; to_east(two.lon) = 0; to_north(two.lat) = 0.3;
                one.heading_deg = 0; one.speed_kts = 15; two.heading_deg = 90; two.speed_kts = 2;
                sim.passing_close.clear(); sim.sim_time = i * 13.0;
                for (int t = 0; t < 120 && one.alive && two.alive; ++t) sim.tick(0.5); // Passes well clear of a second throw.
                if (one.dp < one.max_dp || two.dp < two.max_dp) ++hits;
            }
            check(hits > trials * 0.05 && hits < trials * 0.30); // 16 or more on 2D10, one step easier or harder.
            one = first; two = second; to_east(one.lon) = to_north(one.lat) = to_east(two.lon) = 0; to_north(two.lat) = 0.2;
            sim.tick(0.5); check(sim.passing_close.empty()); // 400 yards is clear.

            // The ship ahead loses most of its speed. One in company has little time to react.
            const auto rate = [&](bool company) {
                int struck = 0;
                for (int i = 0; i < trials; ++i) {
                    one = first; two = second; two.side = company ? one.side : second.side;
                    for (Entity* e : {&one, &two}) {
                        e->weapon_inventory.clear(); e->heading_deg = 0; e->speed_kts = 15; e->ordered_speed_kts = 15.0; to_east(e->lon) = 0;
                    }
                    to_north(one.lat) = 0; to_north(two.lat) = 0.2;
                    sim.passing_close.clear(); sim.sim_time = i * 13.0;
                    sim.tick(0.5);
                    check(two.mobility_lost_sec < 0.0);
                    two.max_speed_kts = 3.0;
                    for (int t = 0; t < 340 && one.alive && two.alive && sim.passing_close.empty(); ++t) sim.tick(0.5);
                    check(!sim.passing_close.empty() && two.mobility_lost_sec >= 0.0);
                    if (one.dp < one.max_dp || two.dp < two.max_dp) ++struck;
                }
                return struck;
            };
            const int strangers = rate(false), company = rate(true);
            check(company > strangers * 1.3 && company < trials * 0.45);
        }
        { // GR-039: ramming on purpose, and ships that stay joined.
            namespace crash = game_collision;
            // The rulebook's example: 30 knots against 20, whose bridge is out.
            crash::Vessel rammer{1, 30.0, 0.0, 0.0, 300.0}, target{2, 20.0, 90.0, 180.0, 160.0, false, true};
            check(crash::ram_modifiers(rammer, target, false) == 5);
            target.bridge_out = false;
            for (const auto& [speed, step] : {std::pair{3.0, 4}, {7.5, 3}, {15.0, 2}, {30.0, 0}, {37.5, -1}, {60.0, -4}, {90.0, -4}}) {
                target.speed_kts = speed; check(crash::ram_modifiers(rammer, target, false) == 2 + step);
            }
            target.speed_kts = 0.0; target.bridge_out = target.rudder_out = true;
            check(crash::ram_modifiers(rammer, target, true) == 7); // Stopped: its damage no longer matters.
            rammer.rudder_out = true; check(crash::ram_modifiers(rammer, target, false) == 0);

            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 8.0);
            const Entity first = sim.entities[0], second = sim.entities[1];
            int joined = 0, struck = 0, freed = 0; const int trials = 60;
            for (int i = 0; i < trials; ++i) {
                sim.entities = {first, second};
                Entity& one = sim.entities[0]; Entity& two = sim.entities[1];
                for (Entity* e : {&one, &two}) { e->weapon_inventory.clear(); e->max_dp = e->dp = 1000; }
                to_east(one.lon) = to_north(one.lat) = 0; to_east(two.lon) = 0.5; to_north(two.lat) = 1.5;
                one.heading_deg = 0; one.speed_kts = 20; two.heading_deg = 270; two.speed_kts = 6; two.ordered_speed_kts = 6.0;
                sim.passing_close.clear();
                radiate(one, true); radiate(two, true);
                CommandPacket order{}; order.controlled_id = one.id; order.target_speed_kts = 20.0f; order.ram = 1;
                order.target_contact_handle = 12345; // No such contact.
                sim.queue_command(one.side, order); sim.tick(0.5); check(!one.ramming_id);
                auto& known = one.side == Side::Blue ? sim.blue_contacts : sim.red_contacts;
                for (int t = 0; t < 60 && !known.contains(two.id); ++t) sim.tick(0.5);
                check(known.contains(two.id));
                const SideContact* contact = &known.at(two.id);
                check(is_positional(contact->kind));
                order.target_contact_handle = contact->public_handle;
                sim.queue_command(one.side, order); sim.tick(0.5); check(one.ramming_id == two.id);
                if (i == 0) {
                    const auto mine = sim.build_snapshot(one.side), theirs = sim.build_snapshot(two.side);
                    for (size_t n = 0; n < mine.track_count; ++n) if (mine.tracks[n].id == one.id) check(mine.tracks[n].ram_target == contact->public_handle);
                    for (size_t n = 0; n < theirs.track_count; ++n) check(theirs.tracks[n].ram_target == 0);
                }
                for (int t = 0; t < 900 && one.dp == one.max_dp && one.ramming_id; ++t) sim.tick(0.5);
                if (one.dp == one.max_dp) continue;
                ++struck; check(!one.ramming_id);
                if (!one.joined_id) continue;
                ++joined; check(two.joined_id == one.id);
                Entity& striker = one.joined_as_striker ? one : two;
                for (int t = 0; t < 800; ++t) sim.tick(0.5);
                check(one.speed_kts == 0.0 && two.speed_kts == 0.0 && one.joined_id);
                if (striker.damage.power_out || striker.damage.bridge_out) continue;
                order.ram = 0; order.controlled_id = striker.id; order.target_speed_kts = -5.0f;
                order.target_heading_deg = static_cast<float>(striker.heading_deg);
                sim.queue_command(striker.side, order);
                for (int t = 0; t < 500; ++t) sim.tick(0.5);
                if (!one.joined_id && !two.joined_id && striker.astern) ++freed;
            }
            check(struck > trials / 3 && joined > 5 && freed > 0);
            // A new course breaks off a ram.
            sim.entities = {first, second};
            Entity& one = sim.entities[0]; one.ramming_id = sim.entities[1].id;
            CommandPacket turn{}; turn.controlled_id = one.id; turn.target_heading_deg = 90.0f; turn.target_speed_kts = 10.0f; turn.new_course = 1;
            sim.queue_command(one.side, turn); sim.tick(0.5); check(!one.ramming_id);
        }
        { // GR-035: sea floor, surfaced speed and emergency blow.
            namespace motion = game_vertical_motion;
            check(std::isinf(motion::deepest_above_bottom(0.0, false)) && motion::deepest_above_bottom(30.0, false) == 0.0);
            check(motion::deepest_above_bottom(30.0, true) > 18.0 && motion::deepest_above_bottom(350.0, false) < 350.0);
            check(motion::blow_speed_kts(5.0) == 15.0 && motion::blow_speed_kts(28.0) == 31.0 && motion::blow_speed_kts(33.0) == 33.0);
            Simulation sim; miles::map = {};
            check(miles::load(sim, (std::string(HARPOON_SOURCE_DIR) + "/tests/scenarios/norwegian_sea_large.json").c_str(), std::filesystem::path(HARPOON_SOURCE_DIR)));
            Entity& boat = *std::find_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.surfaced_max_speed_kts > 0.0; });
            std::erase_if(sim.entities, [&](const Entity& e) { return e.id != boat.id; });
            Entity& sub = sim.entities.front();
            const auto rise = [&](bool blow) {
                sub.vertical = {}; sub.vertical.domain = OperatingDomain::Submerged; sub.vertical.depth_m = 200.0;
                sub.speed_kts = 5.0; sub.ordered_speed_kts = 5.0;
                CommandPacket order{}; order.controlled_id = sub.id; order.target_heading_deg = static_cast<float>(sub.heading_deg); order.target_speed_kts = 5.0f;
                (blow ? order.emergency_blow : order.set_elevation) = 1;
                sim.queue_command(sub.side, order);
                double seconds = 0.0;
                for (; sub.vertical.domain != OperatingDomain::Surface && seconds < 3000.0; seconds += 0.5) {
                    sim.tick(0.5);
                    if (blow && seconds == 20.0) {
                        check(sub.acoustic_cavitating && sub.launch_noise == 6);
                        order.emergency_blow = 0; order.set_elevation = 1; order.target_elevation_m = -250.0f; // Too late.
                        sim.queue_command(sub.side, order);
                    }
                }
                check(!sub.blowing || sub.vertical.domain != OperatingDomain::Surface);
                return seconds;
            };
            const double normal = rise(false), blown = rise(true);
            check(normal < 1000.0 && blown < normal * 0.5);
            sub.ordered_speed_kts = 32.0; for (int i = 0; i < 2000; ++i) sim.tick(0.5);
            check(sub.vertical.domain == OperatingDomain::Surface && sub.speed_kts == sub.surfaced_max_speed_kts);
        }
        { // GR-036: weapon hits after the CIC is gone find nothing left to destroy.
            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 8.0);
            Entity& perry = sim.entities[0];
            check(std::any_of(perry.weapon_inventory.begin(), perry.weapon_inventory.end(), [](const WeaponInventoryItem& item) { return !item.arcs.empty(); }));
            double secondary = 0.0; std::vector<std::string> report;
            sim.apply_critical_hit(perry, game_critical_hits::Hit::Cic, false, false, secondary, report);
            for (int i = 0; i < 200; ++i) sim.apply_critical_hit(perry, game_critical_hits::Hit::Weapon, false, false, secondary, report);
            for (const auto& item : perry.weapon_inventory) check(item.mounts_left >= 0 && item.quantity >= 0);
            check(perry.alive);
        }
        { // GR-037: batteries, snorkel, air-independent power and tank times.
            namespace power = game_submarine_battery;
            const auto near = [](double a, double b, double share) { return std::abs(a - b) <= b * share; };
            power::Battery cells; cells.capacity = cells.charge = 200.0;
            check(power::drain_per_hour(cells, 0.0) == 4.0 && power::drain_per_hour(cells, 5.0) == 4.0);
            check(near(power::drain_per_hour(cells, 10.0), 20.0, 0.1) && near(power::drain_per_hour(cells, 20.0), 168.0, 0.1));
            power::Battery old = cells; old.old_technology = true;
            check(power::drain_per_hour(old, 9.0) == power::drain_per_hour(cells, 9.0));
            check(power::drain_per_hour(old, 12.0) == 2.0 * power::drain_per_hour(cells, 12.0));
            // Two hours at half speed add 40 units, as in the rulebook's example.
            cells.charge = 66.0; power::advance(cells, 8.0, 17.0, true, 7200.0); check(std::abs(cells.charge - 106.0) < 1e-9);
            check(power::charge_per_hour(cells, 9.0, 17.0) == 10.0);
            cells.charge = 170.0; check(power::charge_per_hour(cells, 5.0, 17.0) == 10.0);
            cells.lithium = true; check(power::charge_per_hour(cells, 5.0, 17.0) == 20.0);
            // Air-independent power covers 6 knots, helps above it, and runs out.
            power::Battery aip; aip.capacity = 200.0; aip.charge = 100.0; aip.aip_capacity = aip.aip_left = 2400.0;
            check(power::rate_per_hour(aip, 6.0, 20.0, false) > 0.0 && power::rate_per_hour(aip, 9.0, 20.0, false) < 0.0);
            aip.charge = 200.0; power::advance(aip, 5.0, 20.0, false, 3600.0);
            check(aip.charge == 200.0 && std::abs(aip.aip_left - 2396.0) < 1e-9); // Only what was needed.
            aip.charge = 0.0; aip.exhausted = true; check(power::limit_kts(aip, 20.0) == 6.0);
            aip.aip_left = 0.0; check(power::limit_kts(aip, 20.0) == 0.0);
            power::lose_cells(cells, 0.25); check(cells.capacity == 150.0 && cells.charge == 127.5);

            Simulation sim; miles::map = {};
            check(miles::load(sim, (std::string(HARPOON_SOURCE_DIR) + "/tests/scenarios/kilo_patrol.json").c_str()));
            Entity& kilo = *std::find_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.is_submarine; });
            const uint32_t id = kilo.id;
            std::erase_if(sim.entities, [&](const Entity& e) { return e.id != id; });
            Entity& sub = sim.entities.front();
            check(sub.battery.capacity == 200.0 && sub.battery.charge == 120.0 && !sub.diesels_running());
            const auto order = [&](auto change) {
                CommandPacket command{}; command.controlled_id = sub.id;
                command.target_heading_deg = static_cast<float>(sub.heading_deg); command.target_speed_kts = 5.0f;
                change(command); sim.queue_command(sub.side, command); sim.tick(1.0);
            };
            const auto run = [&](int seconds) { for (int i = 0; i < seconds; ++i) sim.tick(1.0); };
            const int quiet = *sonar_sensor::noise_of(sub, sim.sim_time);
            run(1800); check(std::abs(sub.battery.charge - 118.0) < 0.1);
            order([](CommandPacket& c) { c.snorkel_order = MastOrder::Raise; });
            check(sub.diesels_running() && sub.vertical.mast_or_hull_exposed() && !sub.vertical.electromagnetic_exposed());
            check(*sonar_sensor::noise_of(sub, sim.sim_time) == quiet + 3);
            run(1800); check(std::abs(sub.battery.charge - 128.0) < 0.2);
            const auto own = sim.build_snapshot(sub.side), theirs = sim.build_snapshot(Side::Blue);
            check(own.tracks[0].battery_pct == 64 && own.tracks[0].snorkel_deployed && own.tracks[0].battery_rate_pct_per_hour > 0.0f);
            for (size_t i = 0; i < theirs.track_count; ++i) check(theirs.tracks[i].battery_pct == -1 && !theirs.tracks[i].diesels_running);
            order([](CommandPacket& c) { c.target_speed_kts = 17.0f; });
            run(600); check(!sub.vertical.snorkel_deployed); // Too fast for a mast.
            order([](CommandPacket& c) { c.set_elevation = 1; c.target_elevation_m = -100.0f; });
            run(300); check(sub.vertical.depth_m == 100.0);
            order([](CommandPacket& c) { c.snorkel_order = MastOrder::Raise; });
            check(!sub.vertical.snorkel_deployed);
            // Flat battery: no way on, yet ballast still brings the boat up to breathe.
            sub.battery.charge = 0.01; run(1200);
            check(sub.battery.exhausted && sub.speed_kts == 0.0);
            order([](CommandPacket& c) { c.set_elevation = 1; c.target_elevation_m = -18.0f; });
            run(600); order([](CommandPacket& c) { c.snorkel_order = MastOrder::Raise; });
            run(600); check(!sub.battery.exhausted && sub.speed_kts == 5.0);
            // Tanks take about three minutes each way. A crash dive does not wait.
            const auto until = [&](OperatingDomain domain) { int t = 0; while (sub.vertical.domain != domain && t < 2000) { sim.tick(1.0); ++t; } return t; };
            order([](CommandPacket& c) { c.set_elevation = 1; c.target_elevation_m = 0.0f; });
            const int up = until(OperatingDomain::Surface); check(up > 120 && up < 210);
            run(120);
            order([](CommandPacket& c) { c.crash_dive = 1; }); check(!sub.crash_diving); // Not built for it.
            order([](CommandPacket& c) { c.set_elevation = 1; c.target_elevation_m = -60.0f; });
            const int down = until(OperatingDomain::Periscope); check(down > 150 && down < 210);
            order([](CommandPacket& c) { c.set_elevation = 1; c.target_elevation_m = 0.0f; });
            until(OperatingDomain::Surface); run(120);
            sub.can_crash_dive = true;
            order([](CommandPacket& c) { c.crash_dive = 1; }); check(sub.crash_diving && sub.cannot_fire());
            { // Harpoon V 3.2.3: no weapon until it is down.
                Entity& enemy = sim.entities[1];
                const auto torpedo = std::find_if(sub.weapon_inventory.begin(), sub.weapon_inventory.end(), [](const auto& w) { return w.category == WeaponInventoryCategory::Torpedo; });
                check(torpedo != sub.weapon_inventory.end() &&
                    sim.gr017_refusal(sub, enemy, *torpedo, Munition::Torpedo, false) == "cannot fire during a crash dive");
            }
            int dive = 0; while (sub.vertical.depth_m < 51.0 && dive < 1000) { sim.tick(1.0); ++dive; }
            check(dive < 180 && !sub.crash_diving && !sub.cannot_fire());
        }
        { // GR-029: automatic fire obeys labels, even against a neutral ship.
            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 8.0);
            Entity& perry = sim.entities[0];
            Entity& other = sim.entities[1];
            const auto fires = [&](WeaponControlStatus control, ContactAffiliation label, double error_nm) {
                std::erase_if(sim.entities, [](const Entity& e) { return e.is_missile; });
                radiate(perry, true);
                track(sim, perry.side, other, FireControlQuality::Positional);
                auto& known = (perry.side == Side::Blue ? sim.blue_contacts : sim.red_contacts)[other.id];
                known.contact_type = "surface"; known.classified = true; known.affiliation = label; known.uncertainty_major_nm = error_nm;
                perry.doctrine.set_weapon_control(control);
                perry.doctrine[DoctrineField::AutoGuns] = 0; perry.salvo_cooldown_sec = 0.0;
                sim.evaluate_offense_doctrine(perry);
                return std::any_of(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.is_missile; });
            };
            const auto why = [&] { return sim.decisions[perry.id].first; }; // GR-081.
            perry.doctrine[DoctrineField::ReturnFire] = 0;
            check(!fires(WeaponControlStatus::Hold, ContactAffiliation::Hostile, 0.1) && why() == "WRA Hold");
            check(!fires(WeaponControlStatus::Tight, ContactAffiliation::Hostile, 20.0) && why() == "its position is too uncertain");
            check(sim.event_log.back().find("DECISION: ") != std::string::npos);
            for (const Side side : {Side::Blue, Side::Red}) // Nobody is told.
                for (const auto& event : sim.events_for_side(side)) check(event.text.find("DECISION") == std::string::npos);
            check(!fires(WeaponControlStatus::Tight, ContactAffiliation::Unknown, 0.1));
            check(fires(WeaponControlStatus::Tight, ContactAffiliation::Hostile, 0.1) && why() == "fires at it");
            check(fires(WeaponControlStatus::Free, ContactAffiliation::Unknown, 0.1));
            check(!fires(WeaponControlStatus::Free, ContactAffiliation::Neutral, 0.1));
            check(!fires(WeaponControlStatus::Free, ContactAffiliation::Hostile, 20.0));
            { // GR-081: friends are spared even on Free, the unknown are not.
                Entity friend_ship = other; friend_ship.id = sim.next_id++; friend_ship.side = perry.side; to_east(friend_ship.lon) += 1.0;
                const uint32_t near_id = friend_ship.id;
                sim.entities.push_back(friend_ship);
                check(!fires(WeaponControlStatus::Free, ContactAffiliation::Hostile, 0.1) && why() == "somebody else is near it");
                std::erase_if(sim.entities, [&](const Entity& e) { return e.id == near_id; });
                check(fires(WeaponControlStatus::Free, ContactAffiliation::Hostile, 0.1));
            }
            other.side = Side::Neutral; // The truth protects nobody.
            check(fires(WeaponControlStatus::Free, ContactAffiliation::Unknown, 0.1));
        }
        { // GR-029: radars come on once for each attack.
            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 60.0);
            Entity& perry = sim.entities[0];
            radiate(perry, false);
            perry.struck_sec = sim.sim_time;
            check(Doctrine{}[DoctrineField::RadarWhenAttacked] == 1 && Doctrine{}[DoctrineField::ReturnFire] == 1);
            perry.doctrine[DoctrineField::RadarWhenAttacked] = 0;
            sim.answer_attack(perry);
            check(!perry.radar_active && perry.attacked_sec == sim.sim_time); // Ordered to stay silent.
            perry.attacked_sec = -1.0; perry.doctrine[DoctrineField::RadarWhenAttacked] = 1;
            sim.answer_attack(perry);
            check(perry.radar_active && perry.emcon_mode == EmconMode::Active);
            radiate(perry, false);
            perry.struck_sec = sim.sim_time;
            sim.answer_attack(perry);
            check(!perry.radar_active); // The player's order stands.
            // Once the attack is over, the EMCON the unit follows applies again.
            perry.attacked_sec = -1.0;
            sim.answer_attack(perry);
            check(perry.radar_active);
            sim.sim_time += game_doctrine::ATTACK_OVER_SEC + 1.0;
            sim.answer_attack(perry);
            check(!perry.radar_active && perry.emcon_mode == EmconMode::Passive && !perry.radar_alarm);
            perry.radars[0].operating_mode = EmconMode::Active; perry.radars[0].mode_overridden = true; // Set by itself.
            perry.struck_sec = sim.sim_time;
            sim.answer_attack(perry);
            check(perry.radar_active && perry.radars[1].active_emitting);
            sim.sim_time += game_doctrine::ATTACK_OVER_SEC + 1.0;
            sim.answer_attack(perry);
            check(!perry.radar_active && perry.radars[0].active_emitting && perry.radars[0].mode_overridden && !perry.radars[1].active_emitting);
        }
        { // GR-044: return fire is the same for every kind of unit of the side.
            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 60.0);
            Entity boat = sim.entities[0];
            boat.id = 77; boat.is_submarine = true;
            sim.entities.push_back(boat);
            sim.entities[0].return_fire_sec = sim.sim_time;
            check(sim.may_return_fire(sim.entities[0]) && sim.may_return_fire(sim.entities.back()));
            sim.entities.back().doctrine[DoctrineField::ReturnFire] = 0; // Unless it is told otherwise.
            check(sim.may_return_fire(sim.entities[0]) && !sim.may_return_fire(sim.entities.back()));
            // Whoever is far away is in another fight.
            Entity& far = sim.entities.back();
            far.doctrine[DoctrineField::ReturnFire] = 1; to_north(far.lat) = north(sim.entities[0].lat);
            to_east(far.lon) = east(sim.entities[0].lon) + game_doctrine::SAME_FIGHT_NM - 1.0; check(sim.may_return_fire(far));
            to_east(far.lon) += 2.0; check(!sim.may_return_fire(far) && sim.may_return_fire(sim.entities[0]));
        }
        { // GR-028: decisions from synthetic tracks.
            namespace autoclass = game_auto_classification;
            std::map<uint32_t, SideContact> contacts;
            PlatformEvidenceLogs logs;
            std::vector<autoclass::OwnUnit> own{{0.0, 0.0, 0.0, 0.0}};
            std::vector<autoclass::OwnUnit> own_missiles;
            double now = 100.0;
            const auto plot = [&](uint32_t id, double x, double y, double heading, double speed, const char* type) -> SideContact& {
                auto& c = contacts[id];
                c.target_id = id; c.created_sec = now; c.contact_type = type; c.classified = c.contact_type != "unknown";
                c.kind = ContactKind::ActiveRadar; c.last_position_sec = now; c.motion_known = true;
                to_east(c.estimated_lon) = x; to_north(c.estimated_lat) = y; c.uncertainty_major_nm = 0.2;
                c.estimated_speed_kts = speed; c.estimated_heading_deg = heading;
                c.velocity_x = std::sin(heading * game_esm::rad) * speed / 3600.0;
                c.velocity_y = std::cos(heading * game_esm::rad) * speed / 3600.0;
                c.velocity_var = std::pow(5.0 / 3600.0, 2);
                return c;
            };
            const auto reset = [&] { contacts.clear(); logs.clear(); now = 100.0; };
            const auto settle = [&] {
                std::vector<autoclass::HostileAct> all;
                for (int i = 0; i < 8; ++i) {
                    for (auto& [id, c] : contacts) if (c.last_position_sec >= 0.0) c.last_position_sec = now;
                    for (const auto& act : autoclass::assess(contacts, logs, own, own_missiles, now)) all.push_back(act);
                    now += 1.0;
                }
                return all;
            };
            // Subsonic and closing: a VAMPIRE, once the course has held.
            plot(1, 20.0, 0.0, 270.0, 480.0, "surface");
            autoclass::assess(contacts, logs, own, own_missiles, now);
            check(contacts[1].contact_type == "air");
            check(settle().size() == 1 && contacts[1].contact_type == "hostile_anti_ship_missile" &&
                  contacts[1].affiliation == ContactAffiliation::Hostile);
            // First plotted far from any ship: its course leads back to the one that fired.
            const auto trace = [&](double beside, auto adjust) {
                reset();
                contacts[1].contact_type = contacts[2].contact_type = "surface";
                auto& ship = plot(1, 40.0, beside, 0.0, 0.0, "surface");
                adjust(ship);
                auto& missile = plot(2, 20.0, 0.0, 270.0, 550.0, "unknown_missile");
                missile.created_sec = now - 5.0;
                settle();
                check(contacts[2].contact_type == "hostile_anti_ship_missile");
                return contacts[1].affiliation == ContactAffiliation::Hostile;
            };
            const auto silent = [](SideContact&) {};
            check(trace(0.0, silent) && !trace(6.0, silent) && !trace(-6.0, silent));
            check(!trace(0.0, [](SideContact& c) { c.automatic.civil_radar_sec = 90.0; })); // Sounds like a merchant.
            check(trace(0.0, [](SideContact& c) { c.automatic.civil_radar_sec = 90.0; c.automatic.other_radar = true; }));
            check(!trace(0.0, [](SideContact& c) { c.automatic.known_unarmed = true; }));
            check(!trace(0.0, [&](SideContact&) { plot(3, 45.0, 0.5, 0.0, 0.0, "surface"); })); // Two fit: neither.
            check(!trace(0.0, [](SideContact& c) { c.last_position_sec = -1.0; to_east(c.estimated_lon) = 0.0; }));
            reset();
            // Crossing: only an aircraft, or a missile if very low.
            reset(); plot(1, 20.0, 0.0, 0.0, 480.0, "air"); settle();
            check(contacts[1].contact_type == "air" && contacts[1].affiliation == ContactAffiliation::Unknown);
            contacts[1].height_m = 15.0; contacts[1].height_time_sec = now; settle();
            check(contacts[1].contact_type == "unknown_missile" && contacts[1].affiliation == ContactAffiliation::Unknown);
            // An airliner overhead, a helicopter and a warship stay what they are.
            reset(); plot(1, 40.0, 0.0, 270.0, 480.0, "air").height_m = 10000.0; contacts[1].height_time_sec = now;
            plot(2, 10.0, 0.0, 270.0, 140.0, "air"); plot(3, 10.0, 0.0, 270.0, 35.0, "surface"); settle();
            check(contacts[1].contact_type == "air" && contacts[2].contact_type == "air" && contacts[3].contact_type == "surface");
            // A recognized seeker is enough without a position; a slow track is no missile.
            reset(); contacts[1].contact_type = "emitter";
            game_esm::Bearing heard{}; heard.missile_seeker = true; heard.time_sec = heard.measurement_time_sec = now;
            logs[9][1].esm_observations.push_back(heard); settle();
            check(contacts[1].contact_type == "unknown_missile" && contacts[1].affiliation == ContactAffiliation::Unknown);
            settle(); // Its bearing has not moved for 15 seconds.
            check(contacts[1].contact_type == "hostile_anti_ship_missile" && contacts[1].affiliation == ContactAffiliation::Hostile);
            reset(); contacts[1].contact_type = "emitter"; heard.time_sec = heard.measurement_time_sec = now;
            logs[9][1].esm_observations.push_back(heard);
            for (int i = 0; i < 25; ++i, now += 1.0) {
                logs[9][1].esm_observations[0].degrees += 0.5; // Crossing.
                autoclass::assess(contacts, logs, own, own_missiles, now);
            }
            check(contacts[1].contact_type == "unknown_missile");
            // A SAM chasing our own missile is not aimed at the ship behind it.
            reset(); plot(1, 20.0, 0.0, 270.0, 1800.0, "air"); own_missiles.push_back({miles::at(8.0, 0.0).lon, 0.0, 480.0 / 3600.0, 0.0}); settle();
            check(contacts[1].contact_type == "unknown_missile" && contacts[1].affiliation == ContactAffiliation::Unknown);
            own_missiles.clear(); settle();
            check(contacts[1].contact_type == "hostile_anti_ship_missile");
            reset(); contacts[1].contact_type = "emitter"; heard.time_sec = heard.measurement_time_sec = now;
            logs[9][1].esm_observations.push_back(heard); settle();
            now += 60.0; plot(1, 20.0, 0.0, 270.0, 120.0, "unknown"); settle();
            check(contacts[1].contact_type == "air");

            // The shooter: one contact at the launch point, never one of two.
            reset(); plot(1, 20.0, 0.0, 270.0, 480.0, "air"); plot(2, 21.0, 0.5, 0.0, 15.0, "surface"); plot(3, 40.0, 0.0, 0.0, 15.0, "surface");
            check(settle().size() == 2 && contacts[2].affiliation == ContactAffiliation::Hostile && contacts[3].affiliation == ContactAffiliation::Unknown);
            reset(); plot(1, 20.0, 0.0, 270.0, 480.0, "air"); plot(2, 21.0, 0.5, 0.0, 15.0, "surface"); plot(3, 21.0, -0.5, 0.0, 15.0, "surface");
            check(settle().size() == 1 && contacts[2].affiliation == ContactAffiliation::Unknown && contacts[3].affiliation == ContactAffiliation::Unknown);
            // Farther back, a flash is needed too.
            VisualObservation flash{}; flash.firing = true; flash.time_sec = 90.0;
            reset(); plot(1, 20.0, 0.0, 270.0, 480.0, "air"); plot(3, 40.0, 0.0, 0.0, 15.0, "surface");
            logs[9][3].visual_observations.push_back(flash);
            check(settle().size() == 2 && contacts[3].affiliation == ContactAffiliation::Hostile);
            // Under fire, with one contact seen firing.
            reset(); plot(3, 10.0, 0.0, 0.0, 15.0, "surface"); plot(4, 12.0, 5.0, 0.0, 15.0, "surface");
            logs[9][3].visual_observations.push_back(flash);
            check(settle().empty());
            own[0].shelled_sec = now;
            check(settle().size() == 1 && contacts[3].affiliation == ContactAffiliation::Hostile && contacts[4].affiliation == ContactAffiliation::Unknown);
            // The player has the last word, before and after.
            contacts[3].affiliation = ContactAffiliation::Unknown;
            check(settle().empty() && contacts[3].affiliation == ContactAffiliation::Unknown);
            reset(); auto& marked = plot(3, 10.0, 0.0, 0.0, 15.0, "surface");
            marked.affiliation = ContactAffiliation::Neutral; marked.affiliation_manually_assigned = true;
            logs[9][3].visual_observations.push_back(flash); own[0].shelled_sec = now;
            check(settle().empty() && marked.affiliation == ContactAffiliation::Neutral);
        }
        { // GR-028: the whole chain, with real sensors.
            Simulation sim; miles::map = {};
            setup(sim, 1769, 593, 60.0);
            Entity& perry = sim.entities[0];
            const Side side = perry.side;
            const uint32_t slava = sim.entities[1].id;
            radiate(perry, true);
            inbound(sim, perry, 5400, 12.0);
            const auto& contacts = side == Side::Blue ? sim.blue_contacts : sim.red_contacts;
            bool vampire = false;
            for (int i = 0; i < 600 && !vampire; ++i) {
                sim.tick(0.1);
                const auto it = contacts.find(5400);
                vampire = it != contacts.end() && it->second.contact_type == "hostile_anti_ship_missile";
            }
            check(vampire && contacts.at(5400).affiliation == ContactAffiliation::Hostile);
            check(!contacts.count(slava) || contacts.at(slava).affiliation == ContactAffiliation::Unknown);
            const auto snapshot = sim.build_snapshot(side);
            bool shown = false;
            for (size_t i = 0; i < snapshot.track_count; ++i)
                if (std::string(snapshot.tracks[i].label).rfind("VAMPIRE", 0) == 0)
                    shown = snapshot.tracks[i].platform_domain == PlatformDomain::Air && !snapshot.tracks[i].is_missile;
            check(shown);

            // Chaff answers a missile the ship knows about, not one it has missed.
            Simulation blind; miles::map = {};
            setup(blind, 1769, 593, 60.0);
            Entity& ship = blind.entities[0];
            ship.doctrine.set_self_defense(DoctrinePosture::Tight); ship.doctrine[DoctrineField::AutoChaff] = 1; ship.chaff_count = 6;
            Entity& near = inbound(blind, ship, 5401, 2.5);
            blind.evaluate_defense_doctrine(ship);
            check(ship.chaff_count == 6);
            track(blind, ship.side, near, FireControlQuality::Positional);
            auto& known = (ship.side == Side::Blue ? blind.blue_contacts : blind.red_contacts)[5401];
            known.kind = ContactKind::ActiveRadar; known.contact_type = "hostile_anti_ship_missile";
            blind.evaluate_defense_doctrine(ship);
            check(ship.chaff_count == 5);
        }
        { // GR-027: the published tables and worked examples.
            namespace crit = game_critical_hits;
            check(crit::count(46, 120, 4) == 2 && crit::count(46, 43, 3) == 8); // Jumpstart: Doyle, Biddle.
            check(crit::count(5, 100, 6) == 1 && crit::count(5, 100, 5) == 0 && crit::count(50, 100, 1) == 1 &&
                  crit::count(100, 100, 6) == 11 && crit::count(150, 100, 1) == 8);
            check(crit::missile_extra(9, 6) == 0 && crit::missile_extra(18, 6) == 2 && crit::missile_extra(40, 5) == 3 && crit::missile_extra(46, 6) == 6);
            check(crit::roll(crit::Column::GuidedVsCombatant, 40) == crit::Hit::Cic && crit::roll(crit::Column::GuidedVsCombatant, 41) == crit::Hit::Engineering);
            check(crit::roll(crit::Column::Merchant, 60) == crit::Hit::Cargo && crit::roll(crit::Column::SubmarineMajor, 35) == crit::Hit::HullPenetration);
            for (int column = 0; column < 6; ++column)
                for (int d = 1; d <= 100; ++d) check(crit::roll(static_cast<crit::Column>(column), d) != crit::Hit::None);
            check(!crit::gun_can_cause(20, crit::Hit::Fire) && crit::gun_can_cause(30, crit::Hit::Fire) &&
                  !crit::gun_can_cause(57, crit::Hit::Engineering) && crit::gun_can_cause(76, crit::Hit::Engineering));
            // Forrestal, 1955: 11/16/18. A 1970s Type 42 with 9% is minor.
            check(crit::severity(11, 'A', 1955) == crit::Severity::Minor && crit::severity(16, 'A', 1955) == crit::Severity::Major &&
                  crit::severity(18, 'A', 1955) == crit::Severity::Severe && crit::severity(19, 'A', 1955) == crit::Severity::Overwhelmed);
            check(crit::severity(9, 'C', 1975) == crit::Severity::Minor);
            check(crit::control_dice(crit::Severity::Minor, 4) == -1 && crit::control_dice(crit::Severity::Minor, 9) == 1 &&
                  crit::control_dice(crit::Severity::Overwhelmed, 12) == 2);
            check(crit::torpedo_penetration_pct(533, false, 1) == 80 && crit::torpedo_penetration_pct(324, true, 1) == 70 &&
                  crit::rocket_penetration_pct(true, 1) == 15 && crit::rocket_penetration_pct(false, 1) == 30);
        }
        { // GR-027: effects on catalogue ships.
            namespace crit = game_critical_hits;
            using crit::Hit;
            Simulation sim; miles::map = {};
            setup(sim, 1769, 130, 5.0);
            Entity& perry = sim.entities[0];
            const Entity fresh = perry;
            double extra = 0.0;
            std::vector<std::string> report;
            const auto strike = [&](Hit hit) { extra = 0.0; report.clear(); sim.apply_critical_hit(perry, hit, false, false, extra, report); };
            const auto run = [&](double seconds) {
                for (double t = 0.0; t < seconds && perry.alive; t += 1.0) { sim.sim_time += 1.0; sim.update_damage(perry, 1.0); }
            };

            // Fire: its share of the hull goes in nine minutes, evenly.
            sim.start_casualty(perry, true, 7.0, false, extra, report);
            run(270.0);
            check(perry.dp == 143 - 5);
            run(269.0);
            check(perry.dp == 143 - 9 || perry.dp == 143 - 10);
            run(1.0);
            check(perry.dp <= 143 - 10);
            check(perry.damage.fire_pct != 7.0 || perry.damage.next_control_sec > sim.sim_time);

            // It ends: every ship either puts the fire out or is lost.
            int saved = 0, lost = 0;
            for (int trial = 0; trial < 200; ++trial) {
                perry = fresh; sim.sim_time = trial * 11.0;
                sim.start_casualty(perry, true, trial % 2 ? 4.0 : 25.0, false, extra, report);
                run(60000.0);
                if (!perry.alive) ++lost;
                else { check(perry.damage.fire_pct == 0.0 && perry.damage.burns.empty()); ++saved; }
            }
            check(saved > 60 && lost > 40);

            // Engineering: a single shaft loses two steps for each hit.
            perry = fresh; check(perry.single_shaft);
            strike(Hit::Engineering);
            perry.damage.power_out = false; Simulation::update_speed_limit(perry);
            check(perry.max_speed_kts == perry.base_max_speed_kts * 0.5);

            // CIC: only the bridge radar and the self-directed gun are left.
            perry = fresh;
            perry.damage.sensors_fitted = Simulation::sensor_count(perry);
            strike(Hit::Cic);
            check(!perry.radars.empty() && std::all_of(perry.radars.begin(), perry.radars.end(),
                [](const RadarSensorRuntime& radar) { return radar.navigation; }));
            check(perry.sonars.empty() && perry.esm_receivers.empty() && perry.damage.sensors_lost > 2);
            check(weapon(perry, "Phalanx").mounts_left == 1 && weapon(perry, "Harpoon").mounts_left == 0 && Simulation::is_anti_air_gun(weapon(perry, "Phalanx")) && !perry.jammer_fitted);
            strike(Hit::Bridge);
            check(perry.radars.empty() && perry.radar_damaged && !perry.has_current_radar_emission());

            // Weapons: a mount takes its share; hits on wrecks do nothing more.
            perry = fresh;
            for (int i = 0; i < 400 && perry.alive; ++i) strike(Hit::Weapon);
            if (perry.alive) for (const auto& item : perry.weapon_inventory) check(item.mounts_left == 0 || item.director_required);
            int seen_half = 0;
            for (int trial = 0; trial < 200; ++trial) {
                perry = fresh; strike(Hit::Weapon);
                const auto& tubes = weapon(perry, "Mk46");
                if (perry.alive && tubes.mounts_left == 1) { check(tubes.quantity == 12); ++seen_half; }
                if (weapon(perry, "Phalanx").mounts_left == 0) check(!Simulation::is_anti_air_gun(weapon(perry, "Phalanx")));
            }
            check(seen_half > 15);

            // Helm orders: refused while the bridge is out, no turns with a jammed rudder.
            perry = fresh; perry.heading_deg = 10.0; perry.speed_kts = 10.0;
            const auto helm = [&](float heading, float speed) {
                CommandPacket order{}; order.controlled_id = perry.id; order.target_heading_deg = heading; order.target_speed_kts = speed;
                sim.queue_command(perry.side, order); sim.tick(0.1);
            };
            perry.damage.bridge_out = true; perry.damage.bridge_out_until_sec = sim.sim_time + 100.0;
            helm(90.0f, 5.0f); check(perry.heading_deg == 10.0 && perry.speed_kts == 10.0);
            perry.damage.bridge_out = false; perry.damage.rudder_jammed = true;
            helm(90.0f, 5.0f); check(perry.heading_deg == 10.0 && perry.ordered_speed_kts == 5.0);
            perry.damage.rudder_jammed = false;
            helm(90.0f, 5.0f); check(perry.ordered_heading_deg == 90.0 && perry.rudder == 1);

            // Without power nothing works, and only the owner is told.
            perry.damage.power_out = perry.radar_damaged = true; perry.damage.power_out_until_sec = sim.sim_time + 50.0;
            perry.damage.fire_pct = 3.0;
            Simulation::update_speed_limit(perry);
            check(perry.weapons_out() && perry.max_speed_kts == 0.0);
            const auto shown = [&](Side side) {
                const auto snapshot = sim.build_snapshot(side);
                for (size_t i = 0; i < snapshot.track_count; ++i)
                    if (snapshot.tracks[i].power_out || snapshot.tracks[i].fire_pct) return true;
                return false;
            };
            check(shown(perry.side) && !shown(sim.entities[1].side));
            perry.damage.fire_pct = 0.0;
            run(51.0);
            check(!perry.damage.power_out && !perry.radar_damaged && perry.max_speed_kts == perry.base_max_speed_kts);
        }
        { // GR-027: whole hits.
            namespace crit = game_critical_hits;
            Simulation sim; miles::map = {};
            setup(sim, 1769, 130, 5.0);
            const Entity ship = sim.entities[0], boat = sim.entities[1];
            Entity& target = sim.entities[0];
            int crippled = 0, sunk = 0, ruptured = 0;
            for (int trial = 0; trial < 300; ++trial) {
                target = ship; sim.sim_time = trial * 7.0;
                sim.apply_hull_damage(target, 46, "missile", {crit::Cause::Missile, 46.0});
                if (!target.alive) { ++sunk; continue; }
                check(target.damage.fire_pct >= 1.0 && target.dp <= 143 - 46);
                crippled += target.damage.sensors_lost > 0 || target.damage.engineering > 0 || target.damage.flood_pct > 0.0;
                sim.apply_hull_damage(target, 0.4, "burst", {crit::Cause::Gun, 18.0, 76.0});
                check(target.damage.gun_dp == 0.4 && target.damage.gun_until_sec == sim.sim_time + 180.0);
            }
            check(crippled > 200 && sunk < 40);
            for (int trial = 0; trial < 300; ++trial) {
                target = boat; sim.sim_time = trial * 7.0;
                target.vertical.domain = OperatingDomain::Submerged; target.vertical.depth_m = trial % 2 ? 90.0 : 200.0;
                sim.apply_hull_damage(target, 52, "torpedo", {crit::Cause::Torpedo, 52.0, 324.0});
                if (target.damage.abandoned()) check(trial % 2 && target.weapons_out() && *target.vertical.ordered_elevation_m == 0.0);
                ruptured += !target.alive || target.damage.abandoned();
                if (target.alive) check(target.passive_acoustic_noise_class == PassiveAcousticNoiseClass::Noisy);
            }
            check(ruptured > 190 && ruptured < 260); // 70% and the major damage table.
        }
        { // One large hit can break a surface ship's keel; a small one cannot.
            int torpedo = 0, missile = 0;
            for (uint32_t id = 1; id <= 400; ++id) {
                Simulation sim; miles::map = {};
                Entity shot{}; shot.id = id; shot.missile_damage_dp = 60;
                Entity ship{}; ship.id = 9000; ship.dp = ship.max_dp = 100;
                torpedo += sim.breaks_keel(shot, ship, true); missile += sim.breaks_keel(shot, ship, false);
                shot.missile_damage_dp = 59; check(!sim.breaks_keel(shot, ship, true));
                shot.missile_damage_dp = 90; ship.is_submarine = true; check(!sim.breaks_keel(shot, ship, true));
            }
            check(torpedo > 280 && torpedo < 360 && missile > 120 && missile < 200);
            Simulation sim; miles::map = {};
            Entity plane{}; plane.id = 9001; plane.dp = plane.max_dp = 5; plane.vertical.domain = OperatingDomain::Air;
            sim.apply_hull_damage(plane, 0.5, "test");
            check(!plane.alive);
        }

        // GR-032: a charge under the keel hurts a submarine less than a ship.
        for (const auto& [target, damage] : {std::pair{130, 124}, std::pair{593, 175}}) {
            Simulation sim; miles::map = {};
            setup(sim, 685, target, 2.0);
            Entity& boat = sim.entities[0];
            Entity& victim = sim.entities[1];
            victim.dp = victim.max_dp = 5000;
            track(sim, boat.side, victim, FireControlQuality::Positional);
            auto& mk48 = weapon(boat, "Mk48");
            mk48.payload.hit_probability = mk48.hit_probability = 1.0;
            check(sim.launch_single_missile(boat, victim, mk48, false));
            for (int i = 0; i < 6000 && sim.entities.back().alive; ++i) sim.tick(0.1);
            check(sim.entities.back().missile_damage_dp == damage && sim.entities[1].max_dp - sim.entities[1].dp >= damage);
        }

        // GR-032: a missile with a known attack distance flies slowly until then.
        {
            Simulation sim; miles::map = {};
            setup(sim, 999000092, 999000090, 60.0);
            Entity& luyang = sim.entities[0];
            Entity& sovremenny = sim.entities[1];
            check(luyang.max_dp == 297 && sovremenny.max_dp == 223);
            track(sim, luyang.side, sovremenny, FireControlQuality::Positional);
            check(sim.launch_single_missile(luyang, sovremenny, weapon(luyang, "YJ-18A"), false));
            const uint32_t id = sim.entities.back().id;
            double switched = 0.0;
            for (int i = 0; i < 6000 && switched == 0.0; ++i) {
                sim.tick(0.1);
                const auto shot = std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; });
                if (shot == sim.entities.end() || !shot->alive) break;
                if (shot->speed_kts > 1000.0) switched = geo::distance(*shot, sim.entities[1]);
            }
            check(std::abs(switched - 21.6) < 1.0);
        }

        // A torpedo sent to an empty datum searches there and runs out.
        {
            Simulation sim; miles::map = {};
            setup(sim, 1769, 130, 3.0);
            Entity& victor = sim.entities[1];
            track(sim, sim.entities[0].side, victor, FireControlQuality::Positional);
            check(sim.launch_single_missile(sim.entities[0], victor, weapon(sim.entities[0], "Mk46"), false));
            to_east(victor.lon) += 40.0;
            for (int i = 0; i < 8000 && sim.entities.back().alive; ++i) sim.tick(0.1);
            check(!sim.entities.back().alive && victor.dp == victor.max_dp);
        }

        // Bearing-only launch needs the catalogue's permission and an own bearing.
        {
            Simulation sim; miles::map = {};
            setup(sim, 130, 1769, 6.0);
            Entity& victor = sim.entities[0];
            Entity& perry = sim.entities[1];
            track(sim, victor.side, perry, FireControlQuality::BearingOnly);
            auto& uset = weapon(victor, "USET-80K");
            check(!sim.launch_single_missile(victor, perry, uset, false));
            game_esm::Bearing line{};
            line.observer = victor.id; line.degrees = 90.0; line.error = 1.0; line.time_sec = sim.sim_time;
            sim.platform_contacts[victor.side][victor.id][perry.id].esm_observations.push_back(line);
            check(sim.launch_single_missile(victor, perry, uset, false));
            check(sim.entities.back().missile_launch.bearing_only);
            check(!sim.launch_single_missile(victor, perry, weapon(victor, "65-76"), false)); // Null permission.
            check(!sim.launch_single_missile(victor, perry, weapon(victor, "SA-N-8"), false));
        }

        // The server's coastline, and no scenario starts a ship ashore.
        {
            auto coastline = std::make_shared<Coastline>();
            std::string problem;
            const std::filesystem::path root(HARPOON_SOURCE_DIR);
            check(!coastline->load(root / "maps/none.geojson", problem) && !problem.empty());
            check(coastline->load(root / "maps/regional/ne_10m_land.geojson", problem));
            check(coastline->is_land(60.5, 7.5) && !coastline->is_land(61.2847, 2.8618)); // Norway; the North Sea.
            check(coastline->is_land(40.0, -100.0) && coastline->is_land(40.0, 260.0));
            check(coastline->is_land(-85.0, 0.0) && !coastline->is_land(20.0, 135.0));
            check(!coastline->is_land(42.0, 51.0)); // The Caspian is a hole in Asia.
            for (const auto& folder : {root / "scenarios", root / "tests" / "scenarios"})
            for (const auto& file : std::filesystem::directory_iterator(folder)) {
                if (file.path().extension() != ".json") continue;
                Simulation sim; miles::map = {};
                check(miles::load(sim, file.path().string().c_str()));
                sim.coastline = coastline;
                for (const auto& ship : sim.entities) check(!sim.ashore(ship) || file.path().stem().string().rfind("twoship", 0) == 0);
                auto& ship = sim.entities.front();
                sim.map_center_lat = 60.5; sim.map_center_lon = 7.5; miles::map = sim.chart(); to_east(ship.lon) = to_north(ship.lat) = 0.0;
                check(sim.ashore(ship));
            }
        }

        // GR-046: sea depths. East of the origin 30 nm of deep sea, 30 nm of 36 to 200 m, then shoals.
        {
            const auto number = [](std::vector<char>& out, uint32_t value, int size) { for (int i = 0; i < size; ++i) out.push_back(static_cast<char>(value >> (8 * i))); };
            std::vector<char> bytes{'H', 'M', 'P', 'D', 'E', 'P', 'T', 'H'}, data;
            number(bytes, 1, 2); number(bytes, 5, 2);
            for (const uint32_t edge : {10u, 36u, 200u, 2100u, 6000u}) number(bytes, edge, 2);
            const auto put = [&](int band, int cells) { for (; cells > 0; cells -= 255) { data.push_back(static_cast<char>(band)); data.push_back(static_cast<char>(std::min(cells, 255))); } };
            std::vector<uint32_t> offsets{0};
            for (int piece = 0; piece < SeaDepths::HEIGHT * 12; ++piece) {
                if (piece % 12 == 6) { put(5, 30); put(3, 30); put(1, 1740); } else put(piece % 12 == 11 ? 0 : 5, 1800);
                offsets.push_back(static_cast<uint32_t>(data.size()));
            }
            for (const uint32_t offset : offsets) number(bytes, offset, 4);
            bytes.insert(bytes.end(), data.begin(), data.end());
            auto sea = std::make_shared<SeaDepths>();
            std::string problem;
            check(!sea->at(0, 0) && !sea->load("no such file", problem) && !problem.empty());
            for (const size_t cut : {size_t{0}, size_t{11}, size_t{400}, bytes.size() - 2}) check(!sea->read({bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(cut)}, problem));
            { auto bad = bytes; bad[bad.size() - 2] = 9; check(!sea->read(bad, problem)); }
            { auto bad = bytes; bad[bad.size() - 1] = 9; check(!sea->read(bad, problem)); }
            check(!sea->loaded() && sea->read(bytes, problem) && sea->band_count() == 5);
            check(sea->at(0.0, 0.1)->from_m == 2100.0 && sea->at(0.0, 0.6)->to_m == 200.0 && sea->at(50.0, 360.6)->to_m == 200.0);
            check(sea->at(0.0, 160.0)->to_m == 10.0 && !sea->at(91.0, 0.0)); // Inland in the data: the shallowest.
            check(sea->at(90.0, 180.0) && sea->at(-90.0, -180.0));

            const auto dive = [&](bool unattended, double depth_m, double seconds, auto each) {
                Simulation sim; miles::map = {};
                check(miles::load(sim, (std::string(HARPOON_SOURCE_DIR) + "/tests/scenarios/norwegian_sea_large.json").c_str(), std::filesystem::path(HARPOON_SOURCE_DIR)));
                const uint32_t id = std::find_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.surfaced_max_speed_kts > 0.0; })->id;
                std::erase_if(sim.entities, [&](const Entity& e) { return e.id != id; });
                Entity& boat = sim.entities.front();
                sim.map_center_lat = sim.map_center_lon = 0.0; miles::map = sim.chart();
                to_east(boat.lon) = 27.0; to_north(boat.lat) = 0.0; boat.heading_deg = 90.0; boat.ordered_heading_deg = 90.0; boat.route.clear();
                boat.speed_kts = 12.0; boat.ordered_speed_kts = 12.0; boat.small_boat = false;
                boat.vertical = {}; boat.vertical.domain = OperatingDomain::Submerged; boat.vertical.depth_m = depth_m; boat.vertical.ordered_elevation_m = -depth_m;
                if (unattended) sim.unattended.insert(boat.side);
                sim.use_sea_depths(sea);
                for (double t = 0.0; t < seconds; t += 0.5) { sim.tick(0.5); each(sim, sim.entities.front(), t); }
            };
            const auto told = [](const Simulation& sim, const char* text) {
                return std::any_of(sim.event_log.begin(), sim.event_log.end(), [&](const std::string& line) { return line.find(text) != std::string::npos; }); };
            // It rises for the shelf, stays off the bottom, and goes down again beyond it.
            bool rose = false;
            dive(false, 200.0, 4000.0, [&](Simulation& sim, Entity& boat, double t) {
                if (east(boat.lon) > 30.0) check(boat.vertical.depth_m <= 36.0);
                if (east(boat.lon) > 30.0 && east(boat.lon) < 32.0 && t < 2000.0) { rose = true; boat.heading_deg = 270.0; boat.ordered_heading_deg = 270.0; }
                if (t == 3999.0) check(told(sim, "shoal water") && east(boat.lon) < 28.0 && std::abs(boat.vertical.depth_m - 200.0) < 1.0);
            });
            check(rose);
            // With nobody at the helm it turns away from water it cannot stay down in.
            dive(true, 20.0, 12000.0, [&](Simulation&, Entity& boat, double) { check(east(boat.lon) < 60.0 && boat.submerged()); });
            // Ordered on, it is told and surfaces.
            dive(false, 20.0, 11000.0, [&](Simulation& sim, Entity& boat, double t) {
                if (t == 10999.0) check(east(boat.lon) > 60.0 && !boat.submerged() && told(sim, "shoal water ahead") && told(sim, "surfacing"));
            });

            Simulation sim; miles::map = {};
            sim.map_center_lat = sim.map_center_lon = 0.0; miles::map = sim.chart();
            sim.use_sea_depths(sea);
            const auto between = [&](double x1, double x2) { auto sonar = sim.sonar_conditions; sim.set_water_between(sonar, miles::at(x1, 0.0).lon, 0.0, miles::at(x2, 0.0).lon, 0.0); return sonar; };
            check(!between(2.0, 20.0).shallow() && between(2.0, 20.0).long_path_depth_m() == 4050.0);
            check(between(2.0, 40.0).shallow() && between(40.0, 2.0).shallow() && between(2.0, 40.0).long_path_depth_m() < 200.0);
            check(game_sonar::zones_possible(between(2.0, 20.0), AcousticBand::LF, 4) && !game_sonar::zones_possible(between(2.0, 40.0), AcousticBand::LF, 4));
            // Deep at both ends, shoals between them.
            check(!between(-5.0, 1801.0).shallow() && between(-5.0, 1801.0).long_path_depth_m() < 2000.0);
            sim.sonar_conditions.water_depth_m = 350.0; // A scenario's own depth counts everywhere.
            check(sim.water_depth_m(70.0, 0.0) == 350.0 && between(2.0, 70.0).water_depth_m == 350.0 && between(2.0, 70.0).path_depth_m < 0.0);
            check(sim.build_snapshot(Side::Blue).scenario_depth_m == 350.0f);

            // The shipped map. Every scenario's submarines start in the water they need.
            auto world = std::make_shared<SeaDepths>();
            check(world->load(std::filesystem::path(HARPOON_SOURCE_DIR) / SeaDepths::MAP_FILE, problem));
            const auto within = [&](double lat, double lon, double metres) { const auto band = world->at(lat, lon); return band && band->from_m < metres && metres <= band->to_m; };
            check(within(61.28, 2.5, 306.0) && within(61.0, 0.0, 148.0) && within(66.0, 5.0, 958.0) && within(20.0, 135.0, 5760.0) && within(18.0, 115.0, 3728.0));
            check(world->at(11.37, 142.59)->to_m == 11000.0); // Challenger Deep.
            for (const auto& folder : {std::filesystem::path(HARPOON_SOURCE_DIR) / "scenarios", std::filesystem::path(HARPOON_SOURCE_DIR) / "tests" / "scenarios"})
            for (const auto& file : std::filesystem::directory_iterator(folder)) {
                if (file.path().extension() != ".json") continue;
                Simulation game; miles::map = {};
                check(miles::load(game, file.path().string().c_str()));
                game.use_sea_depths(world);
                for (const auto& e : game.entities) if (e.is_submarine) {
                    check(-e.vertical_limits.min_elevation_m > 20.0);
                    if (told(game, "the sea is no deeper there")) std::printf("%s: %s starts higher\n", file.path().stem().string().c_str(), e.name);
                }
            }
        }

        // GR-041: running aground. A square island 10 to 20 nm east of the origin.
        {
            const auto file = std::filesystem::temp_directory_path() / "harpoon_island.geojson";
            std::ofstream(file) << R"({"type":"FeatureCollection","features":[{"type":"Feature","properties":{},"geometry":{"type":"Polygon",
                "coordinates":[[[0.16666667,-0.08333333],[0.33333333,-0.08333333],[0.33333333,0.08333333],[0.16666667,0.08333333],[0.16666667,-0.08333333]]]}}]})";
            auto island = std::make_shared<Coastline>();
            std::string problem;
            check(island->load(file, problem));
            check(!island->shore_between(0, 0, 0, 0.16) && std::abs(island->shore_between(0, 0, 0, 0.3333).value_or(0) - 0.5) < 0.001);
            check(island->shore_between(0, 360.0, 0, 360.2) && !island->shore_between(1, 0, 1, 1));
            const auto sail = [&](double x, bool unattended, double seconds, auto then) {
                Simulation sim; miles::map = {};
                setup(sim, 1769, 685, 200.0);
                sim.coastline = island; sim.map_center_lat = sim.map_center_lon = 0.0; miles::map = sim.chart();
                Entity& ship = sim.entities[0];
                to_east(ship.lon) = x; to_north(ship.lat) = 0.0; ship.heading_deg = 90.0; ship.ordered_heading_deg = 90.0;
                ship.speed_kts = 20.0; ship.ordered_speed_kts = 20.0;
                if (unattended) sim.unattended.insert(ship.side);
                for (double t = 0.0; t < seconds; t += 0.5) sim.tick(0.5);
                then(sim, sim.entities[0]);
            };
            const auto said = [](const Simulation& sim, const char* text) {
                return std::any_of(sim.event_log.begin(), sim.event_log.end(), [&](const std::string& line) { return line.find(text) != std::string::npos; }); };
            sail(8.5, false, 200.0, [&](Simulation& sim, Entity&) { check(said(sim, "land ahead")); });
            sail(9.0, false, 240.0, [&](Simulation& sim, Entity& ship) {
                check(said(sim, "ran aground") && ship.speed_kts == 0.0 && ship.dp < ship.max_dp && ship.aground_until_sec > sim.sim_time);
                check(ship.dp >= ship.max_dp - 6 * 20 * 2 && !sim.ashore(ship) && std::abs(east(ship.lon) - 10.0) < 0.05);
                const auto mine = sim.build_snapshot(ship.side);
                for (size_t i = 0; i < mine.track_count; ++i) if (mine.tracks[i].id == ship.id) check(mine.tracks[i].aground_min >= 1.0f);
                if (!ship.alive) return;
                ship.ordered_speed_kts = 10.0; ship.damage = {};
                ship.dp = ship.max_dp; ship.max_speed_kts = ship.base_max_speed_kts; // Repaired, for the test.
                sim.tick(0.5);
                check(ship.speed_kts == 0.0); // Orders do not free it.
                ship.aground_until_sec = sim.sim_time;
                ship.ordered_heading_deg = 270.0; ship.heading_deg = 270.0;
                for (int i = 0; i < 1200; ++i) sim.tick(0.5);
                check(said(sim, "afloat again") && east(ship.lon) < 9.9);
            });
            sail(0.0, true, 7200.0, [&](Simulation& sim, Entity& ship) { // Round the island and on.
                check(!said(sim, "ran aground") && east(ship.lon) > 20.0 && ship.ordered_heading_deg == 90.0);
            });
            sail(15.0, false, 1200.0, [&](Simulation& sim, Entity& ship) { check(!said(sim, "ran aground") && east(ship.lon) > 20.0); }); // Started ashore.
            for (const bool unattended : {true, false}) { // Moored with its bow to the shore, it stays.
                Simulation sim; miles::map = {};
                setup(sim, 1769, 685, 200.0);
                sim.coastline = island; sim.map_center_lat = sim.map_center_lon = 0.0; miles::map = sim.chart();
                Entity& ship = sim.entities[0];
                to_east(ship.lon) = 9.9; to_north(ship.lat) = 0.0; ship.heading_deg = 90.0; ship.speed_kts = 0.0; ship.ordered_speed_kts = 0.0;
                if (unattended) sim.unattended.insert(ship.side);
                for (int t = 0; t < 600; ++t) sim.tick(0.5);
                check(std::abs(east(ship.lon) - 9.9) < 1e-6);
            }
            sail(5.0, false, 1.0, [&](Simulation& sim, Entity& ship) {
                RoutePacket route{};
                route.controlled_id = ship.id; route.count = 1; to_east(route.lon[0]) = 5.0f; to_north(route.lat[0]) = 9.0f;
                check(sim.order_route(ship.side, route) && !said(sim, "crosses land"));
                to_east(route.lon[0]) = 25.0f; to_north(route.lat[0]) = 0.0f;
                check(sim.order_route(ship.side, route) && said(sim, "crosses land"));
            });
            std::filesystem::remove(file);

            // Among the real fjords, from headings that lead ashore.
            auto world = std::make_shared<Coastline>();
            check(world->load(std::filesystem::path(HARPOON_SOURCE_DIR) / "maps/regional/ne_10m_land.geojson", problem));
            int aground = 0;
            for (int trial = 0; trial < 12; ++trial) {
                Simulation sim; miles::map = {};
                setup(sim, 1769, 685, 200.0);
                sim.coastline = world; sim.map_center_lat = 61.5; sim.map_center_lon = 3.5; miles::map = sim.chart();
                Entity& ship = sim.entities[0];
                sim.unattended.insert(ship.side);
                to_east(ship.lon) = 0.0; to_north(ship.lat) = -60.0 + trial * 10.0;
                ship.heading_deg = 90.0; ship.ordered_heading_deg = 90.0; ship.speed_kts = ship.ordered_speed_kts.emplace(24.0);
                for (int t = 0; t < 14400; ++t) sim.tick(1.0);
                aground += sim.entities[0].aground_until_sec >= 0.0;
                check(east(sim.entities[0].lon) > 20.0);
            }
            check(aground == 0);
        }

        // GR-043: unmanned vehicles.
        {
            using game_unmanned::Control;
            const std::filesystem::path root = HARPOON_SOURCE_DIR;
            Simulation sim; miles::map = {};
            check(miles::load(sim, (root / "tests/scenarios/fire_scout.json").string().c_str(), root));
            const auto at = [&](uint32_t id) -> Entity& { return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; }); };
            const auto run = [&](double seconds) { for (double t = 0.0; t < seconds; t += 0.5) sim.tick(0.5); };
            const auto steer = [&](uint32_t id, float course, float speed) {
                CommandPacket order{};
                order.controlled_id = id; order.target_heading_deg = course; order.target_speed_kts = speed; order.new_course = 1;
                sim.queue_command(Side::Blue, order); sim.tick(0.5);
            };
            check(at(2).unmanned.control() == Control::Direct && at(3).unmanned.control() == Control::Autonomous && at(1).unmanned.control() == Control::Manned);
            steer(2, 45.0f, 60.0f);
            check(at(2).ordered_heading_deg == 45.0 && at(2).ordered_speed_kts == 60.0); // Taken at once, flown over time (GR-049).
            steer(3, 180.0f, 70.0f);
            check(at(3).unmanned.control() == Control::TakingOver && at(2).unmanned.control() == Control::Autonomous && at(3).speed_kts == 80.0 && !at(3).route.empty());
            steer(2, 90.0f, 60.0f); // The operator is busy.
            check(at(2).ordered_heading_deg == 45.0 && !at(2).unmanned.waiting);
            const auto view = sim.build_snapshot(Side::Blue);
            for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == 3)
                check(view.tracks[i].unmanned_control == 2 && view.tracks[i].take_over_min >= 1.0f && view.tracks[i].ordered_heading_deg == 180.0f);
            run(170.0);
            check(at(3).unmanned.control() == Control::TakingOver);
            run(15.0);
            check(at(3).unmanned.control() == Control::Direct && at(3).ordered_heading_deg == 180.0 && at(3).ordered_speed_kts == 70.0 && at(3).route.empty());
            RoutePacket route{}; // A new route needs no operator.
            route.controlled_id = 2; route.count = 1; to_east(route.lon[0]) = 0.0f; to_north(route.lat[0]) = 60.0f;
            check(sim.order_route(Side::Blue, route) && at(2).unmanned.control() == Control::Autonomous);
            // It reports what it sees until the link is lost.
            to_east(at(4).lon) = 50.0; to_north(at(4).lat) = 40.0; to_east(at(3).lon) = 48.0; to_north(at(3).lat) = 40.0; at(3).speed_kts = 0.0; at(3).ordered_speed_kts = 0.0;
            run(60.0);
            const auto known = [&] { double newest = -1.0;
                for (const auto& [platform, log] : sim.platform_contacts[Side::Blue]) if (platform == 3)
                    if (const auto it = log.find(4); it != log.end()) for (const auto& seen : it->second.visual_observations) newest = std::max(newest, seen.time_sec);
                return newest; };
            check(known() > sim.sim_time - 30.0);
            at(3).unmanned.range_nm = 40.0;
            run(10.0);
            const double lost = sim.sim_time;
            check(at(3).unmanned.control() == Control::NoLink);
            run(60.0);
            check(known() <= lost && !sim.order_route(Side::Blue, [&] { auto r = route; r.controlled_id = 3; return r; }()));
            const double heading = geo::bearing(at(3), at(1));
            check(std::abs(std::remainder(at(3).heading_deg - heading, 360.0)) < 1.0); // On its way back.
            at(3).ordered_speed_kts = 80.0;
            run(3600.0 * 50.0 / 80.0);
            check(at(3).unmanned.control() == Control::Autonomous && geo::distance(at(1), at(3)) < 41.0);
            // Below the horizon there is no line of sight; without the ship no link at all.
            to_east(at(2).lon) = east(at(1).lon) + 60.0; to_north(at(2).lat) = north(at(1).lat); at(2).vertical.altitude_m = 30.0;
            check(!sim.control_link(at(2)));
            at(2).vertical.altitude_m = 3000.0;
            check(sim.control_link(at(2)));
            at(1).alive = false;
            check(!sim.control_link(at(2)));
            at(2).unmanned.satellite = true;
            check(!sim.control_link(at(2)));
        }

        // GR-043: jammed links and satellites.
        {
            using game_unmanned::Control;
            using game_unmanned::Link;
            const std::filesystem::path root = HARPOON_SOURCE_DIR;
            Simulation sim; miles::map = {};
            check(miles::load(sim, (root / "tests/scenarios/drone_jamming.json").string().c_str(), root));
            const auto at = [&](uint32_t id) -> Entity& { return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; }); };
            const auto run = [&](double seconds) { for (double t = 0.0; t < seconds; t += 0.5) sim.tick(0.5); };
            const auto put = [&](uint32_t id, double x, double y) { to_east(at(id).lon) = x; to_north(at(id).lat) = y; at(id).speed_kts = 0.0; at(id).ordered_speed_kts = 0.0; at(id).route.clear(); };
            const auto own = [&](Side side, uint32_t id) { const auto view = sim.build_snapshot(side);
                for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == id && view.tracks[i].solution == ContactSolution::Exact) return view.tracks[i];
                return TrackState{}; };
            const auto jam = [&](Side side, uint32_t id, SwitchOrder order) {
                CommandPacket cmd{};
                cmd.controlled_id = id; cmd.target_heading_deg = static_cast<float>(at(id).heading_deg); cmd.link_jammer_order = order;
                sim.queue_command(side, cmd); sim.tick(0.5);
            };
            // Four vehicles on one ship; the Triton has its own crew ashore.
            check(at(5).unmanned.controller_id == 1 && at(2).unmanned.control() == Control::Direct && at(6).unmanned.control() == Control::Direct);
            check(at(6).unmanned.via == Link::Satellite && at(2).unmanned.via == Link::LineOfSight);
            for (uint32_t id = 1; id <= 9; ++id) put(id, id >= 8 ? 500.0 : 0.0, id * 2.0);
            put(1, 0, 0); put(2, 0, 40); put(3, 0, 40); put(7, 21, 40); // Half as far from the vehicle as the ship is: just too far.
            run(6.0);
            check(at(2).unmanned.control() == Control::Direct && !at(2).unmanned.jammed);
            put(7, 19, 40);
            run(6.0);
            check(at(2).unmanned.control() == Control::NoLink && at(2).unmanned.jammed && !at(2).unmanned.lost && at(6).unmanned.link);
            check(own(Side::Blue, 2).link_jammed == 1 && own(Side::Blue, 2).control_link == 0 && own(Side::Blue, 6).control_link == 2);
            check(own(Side::Red, 7).link_jammer == 2 && own(Side::Blue, 1).link_jammer == 0);
            check(at(2).ordered_heading_deg == 180.0); // On its way back.
            // Near the ship it drowns the reports instead.
            put(7, 19, 0); run(6.0);
            check(!at(2).unmanned.jammed); // Below the ship's horizon.
            put(7, 8, 0);
            run(6.0);
            check(at(2).unmanned.jammed);
            jam(Side::Red, 7, SwitchOrder::Off); run(6.0);
            check(at(7).link_jammer.on == false && own(Side::Red, 7).link_jammer == 1 && at(2).unmanned.control() == Control::Autonomous);
            jam(Side::Blue, 1, SwitchOrder::On); // It has none.
            check(!at(1).link_jammer.on && own(Side::Blue, 1).link_jammer == 0);
            jam(Side::Red, 7, SwitchOrder::On); run(6.0);
            check(at(2).unmanned.jammed);
            at(7).damage.power_out = true; at(7).damage.power_out_until_sec = sim.sim_time + 60.0; run(6.0);
            check(!at(2).unmanned.jammed);
            at(7).damage.power_out = false;
            // Out of sight it reaches nobody.
            at(2).vertical.altitude_m = 5.0; at(3).vertical.altitude_m = 5.0; put(2, 0, 10); put(3, 0, 10); put(7, 0, 14.9);
            at(7).link_jammer.reach_ratio = 100.0;
            check(sim.control_link(at(2)) == !sim.link_drowned(at(2), 10.0));
            to_east(at(7).lon) = 60.0;
            check(!sim.link_drowned(at(2), 10.0) && sim.control_link(at(2)));
            at(2).vertical.altitude_m = 3000.0;
            check(sim.link_drowned(at(2), 10.0) && !sim.control_link(at(2)));
            at(7).link_jammer.reach_ratio = 0.5;
            // It is heard like a radar, as noise.
            put(7, 0, 15);
            at(7).emcon_mode = EmconMode::Passive; at(7).radar_active = false;
            run(400.0);
            { const auto view = sim.build_snapshot(Side::Blue); bool noise = false;
              for (size_t i = 0; i < view.track_count; ++i) noise = noise || std::string(view.tracks[i].emitter) == "Noise jammer";
              check(noise); }
            // One satellite channel: the second vehicle gets it when the first is gone.
            put(2, 0, 40); put(7, 5, 40); at(2).unmanned.satellite = true;
            run(6.0);
            check(!at(2).unmanned.link && at(6).unmanned.via == Link::Satellite);
            at(6).alive = false;
            run(6.0);
            check(at(2).unmanned.via == Link::Satellite && at(2).unmanned.link && at(2).unmanned.jammed);
            // Without link and satellite navigation it wanders and follows no route.
            at(2).unmanned.satellite = false; { const auto there = miles::at(0.0, 80.0); at(2).route = {{there.lon, there.lat}}; }
            at(7).link_jammer.navigation_nm = 100.0;
            std::set<double> courses;
            for (int i = 0; i < 12; ++i) { run(180.0); courses.insert(at(2).heading_deg); }
            check(at(2).unmanned.lost && courses.size() > 3 && at(2).route.size() == 1 && own(Side::Blue, 2).navigation_lost == 1);
            jam(Side::Red, 7, SwitchOrder::Off); run(6.0);
            // Back on its route. Too high to hover (GR-053), it flew on while it was lost.
            const double back = geo::bearing(at(2), miles::at(0.0, 80.0));
            check(!at(2).unmanned.lost && at(2).unmanned.link && std::abs(std::remainder(*at(2).ordered_heading_deg - back, 360.0)) < 1.0);
        }

        // GR-043: underwater vehicles and payloads.
        {
            using game_unmanned::Control;
            using game_unmanned::Link;
            const std::filesystem::path root = HARPOON_SOURCE_DIR;
            Simulation sim; miles::map = {};
            check(miles::load(sim, (root / "tests/scenarios/orca_patrol.json").string().c_str(), root));
            const auto at = [&](uint32_t id) -> Entity& { return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; }); };
            const auto run = [&](double seconds) { for (double t = 0.0; t < seconds; t += 0.5) sim.tick(0.5); };
            const auto put = [&](uint32_t id, double x, double y) { to_east(at(id).lon) = x; to_north(at(id).lat) = y; at(id).speed_kts = 0.0; at(id).ordered_speed_kts = 0.0; at(id).route.clear(); };
            const auto send = [&](uint32_t id, auto change) {
                CommandPacket cmd{};
                cmd.controlled_id = id;
                cmd.target_heading_deg = static_cast<float>(at(id).ordered_heading_deg.value_or(at(id).heading_deg));
                cmd.target_speed_kts = static_cast<float>(at(id).ordered_speed_kts.value_or(at(id).speed_kts));
                change(cmd);
                sim.queue_command(Side::Blue, cmd); sim.tick(0.5);
            };
            const auto own = [&](uint32_t id) { const auto view = sim.build_snapshot(Side::Blue);
                for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == id && view.tracks[i].solution == ContactSolution::Exact) return view.tracks[i];
                return TrackState{}; };
            // Payloads chosen in the scenario; nobody aboard keeps a lookout.
            check(at(4).radars.size() == 1 && at(5).radars.empty() && at(4).weapon_inventory.empty() && at(5).weapon_inventory.size() == 1 && at(5).weapon_inventory[0].quantity == 7);
            for (uint32_t id : {2u, 3u, 4u, 5u}) check(at(id).unmanned.fitted && std::none_of(at(id).visual_sensors.begin(), at(id).visual_sensors.end(), [](const auto& v) { return v.lookout; }));
            check(std::any_of(at(1).visual_sensors.begin(), at(1).visual_sensors.end(), [](const auto& v) { return v.lookout; }));
            // Submerged and far from its ship: no link. It goes on along its route, then comes up by itself.
            for (uint32_t id : {1u, 6u, 7u, 8u, 9u}) put(id, id == 1 ? 0.0 : 400.0, id * 5.0);
            put(1, 0, 0); put(2, 6, 10); at(2).speed_kts = 6.0; at(2).ordered_speed_kts = 6.0; { const auto there = miles::at(6.0, 10.5); at(2).route = {{there.lon, there.lat}}; }
            run(6.0);
            check(at(2).unmanned.control() == Control::NoLink && !at(2).unmanned.coming_up);
            for (int i = 0; i < 900 && !at(2).vertical.em_mast_deployed; ++i) sim.tick(0.5);
            check(at(2).route.empty() && at(2).unmanned.coming_up && at(2).vertical.domain == OperatingDomain::Periscope && at(2).vertical.em_mast_deployed);
            run(300.0);
            check(at(2).unmanned.link && at(2).unmanned.via == Link::LineOfSight && !at(2).unmanned.coming_up && own(2).control_link == 1);
            // Out of the ship's sight the satellite takes over.
            put(1, 0, -60); run(6.0);
            check(at(2).unmanned.via == Link::Satellite);
            // Sent down again it is on its own, but not for ever.
            put(1, 0, 0);
            check(at(2).unmanned.control() == Control::Autonomous);
            send(2, [](CommandPacket& c) { c.set_elevation = 1; c.target_elevation_m = -60.0f; c.target_speed_kts = 5.0f; });
            check(at(2).unmanned.control() == Control::TakingOver);
            run(200.0);
            run(300.0);
            check(at(2).submerged() && at(2).unmanned.control() == Control::NoLink && !at(2).unmanned.coming_up);
            check(own(2).can_call_up == 1);
            // The call: the ship is heard, the vehicle answers after 2D6 turns.
            put(7, 12, 0); at(7).vertical.depth_m = 60.0;
            send(2, [](CommandPacket& c) { c.call_up = 1; });
            check(at(1).acoustic_signal_until_sec > sim.sim_time && at(2).unmanned.coming_up && own(2).can_call_up == 2);
            const double answers = at(2).unmanned.radio_from_sec - sim.sim_time;
            check(answers > 2 * 180.0 - 1.0 && answers <= 12 * 180.0);
            run(40.0);
            bool heard = false;
            for (const auto& ping : sim.active_sonar_emissions) heard = heard || (ping.emitter_id == 1 && ping.active_range_nm == 5.0);
            check(heard);
            run(answers - 45.0);
            check(!at(2).unmanned.link);
            run(200.0);
            check(at(2).unmanned.link && at(2).unmanned.via == Link::LineOfSight);
            put(2, 0, 25); at(2).vertical.depth_m = 60.0; at(2).vertical.ordered_elevation_m = -60.0; at(2).vertical.domain = OperatingDomain::Submerged;
            run(6.0);
            check(own(2).can_call_up == 0);
            send(2, [](CommandPacket& c) { c.call_up = 1; }); // Too far.
            check(!at(2).unmanned.coming_up);
            // Beside its ship it talks over the modem, one contact at a time.
            put(2, 0, 3);
            run(6.0);
            check(at(2).unmanned.via == Link::Acoustic && own(2).control_link == 3);
            check(sim.may_report(at(2), 7) && sim.may_report(at(2), 8));
            at(2).unmanned.reported_id = 7; at(2).unmanned.reported_until_sec = sim.sim_time + 100.0;
            check(sim.may_report(at(2), 7) && !sim.may_report(at(2), 6) && !sim.may_report(at(2), 8));
            at(2).unmanned.reported_until_sec = sim.sim_time;
            check(!sim.may_report(at(2), 6) && !sim.may_report(at(2), 7) && sim.may_report(at(2), 8)); // The next one first.
            at(2).unmanned.reported_until_sec = sim.sim_time - 60.0;
            check(sim.may_report(at(2), 6));
            put(2, 0, 5); run(6.0);
            check(!at(2).unmanned.link);
            // Out of touch it takes notes, and nobody knows of them until it has a mast link.
            {
                const auto plotted = [&](uint32_t id) { return sim.blue_contacts.contains(id); };
                const auto count = [&](const char* text) { return std::count_if(sim.event_log.begin(), sim.event_log.end(), [&](const std::string& line) { return line.find(text) != std::string::npos; }); };
                put(1, 0, 0); put(2, 0, 300); at(2).heading_deg = 0.0; at(2).ordered_heading_deg = 0.0; at(2).vertical.depth_m = 60.0; at(2).vertical.ordered_elevation_m = -60.0; at(2).vertical.domain = OperatingDomain::Submerged;
                at(2).vertical.em_mast_deployed = false; at(2).unmanned.coming_up = false;
                const auto abeam = [&] { put(6, 0.5, 300.0); at(6).speed_kts = 12.0; at(6).ordered_speed_kts = 12.0; };
                sim.drone_records.clear(); sim.event_log.clear(); at(5).unmanned.fitted = at(4).unmanned.fitted = at(3).unmanned.fitted = false; // Only the submarine's notes.
                abeam(); run(6.0); at(2).unmanned.check_in_sec = sim.sim_time + 1.0e6;
                for (int i = 0; i < 90; ++i) { abeam(); run(10.0); }
                check(!at(2).unmanned.link && sim.drone_records[2].contains(6) && !plotted(6) && count("RECORD: ") == 0);
                put(6, 300, 40); run(400.0); // Gone before the report.
                at(2).unmanned.coming_up = true; run(1500.0);
                at(3).unmanned.fitted = at(4).unmanned.fitted = at(5).unmanned.fitted = true;
                check(at(2).unmanned.link && sim.drone_records.empty() && count("RECORD: ") >= 1 && count("last bearing") >= 1 && !plotted(6));
                const auto line = std::find_if(sim.event_log.begin(), sim.event_log.end(), [](const std::string& l) { return l.find("RECORD: ") != std::string::npos; });
                std::printf("%s\n", line == sim.event_log.end() ? "no record" : line->c_str());
            }
            // A surface vessel out of touch turns back to its ship.
            put(3, 90, 0); at(3).speed_kts = at(3).unmanned.satellite ? 10.0 : 0.0; at(3).ordered_speed_kts = 10.0; at(3).unmanned.satellite = false;
            run(300.0);
            check(!at(3).unmanned.link && std::abs(std::remainder(at(3).heading_deg - 270.0, 360.0)) < 5.0);
            // Rockets need direct control.
            check(at(5).vehicle_waits() == (at(5).unmanned.control() != Control::Direct));
            at(5).unmanned.direct = false;
            check(at(5).cannot_fire());
            put(5, 1, 0); at(5).unmanned.link = true; at(5).unmanned.direct = true;
            check(!at(5).cannot_fire());
            put(6, 3, 0); put(1, 0, -80); at(5).vertical.altitude_m = 500.0; at(5).unmanned.satellite = true;
            run(30.0);
            Entity& scout = at(5);
            scout.unmanned.direct = true;
            const auto shots = [&] { return std::count_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.alive && e.is_missile && e.missile_launcher_id == 5; }); };
            check(!sim.launch_single_missile(scout, at(6), scout.weapon_inventory[0], true) && shots() == 0); // Never by itself.
            const int hull = at(6).dp;
            check(sim.launch_single_missile(at(5), at(6), at(5).weapon_inventory[0], false) && shots() == 1 && at(5).weapon_inventory[0].quantity == 6);
            for (int i = 0; i < 6; ++i) sim.launch_single_missile(at(5), at(6), at(5).weapon_inventory[0], false);
            run(20.0);
            check(shots() == 0 && at(6).dp < hull);
        }

        // GR-042: getting underway from harbour.
        {
            namespace port = game_underway;
            using Plant = AcousticPropulsionType;
            const auto die = [](int sides) { return sides == 10 ? 6 : 3; }; // 6 on a D10, 6 on 2D6.
            const auto minutes = [&](Plant plant, port::Readiness from, int size) { return port::time_sec(plant, from, size, die) / 60.0; };
            using port::Readiness;
            check(minutes(Plant::GasTurbine, Readiness::ColdIron, 1) == 9.0 && minutes(Plant::Diesel, Readiness::ColdIron, 2) == 6.0 && minutes(Plant::Combined, Readiness::ColdIron, 5) == 4.5);
            check(minutes(Plant::SteamTurbine, Readiness::ColdIron, 0) == 60.0 && minutes(Plant::SteamTurbine, Readiness::ColdIron, 3) == 30.0 && minutes(Plant::SteamTurbine, Readiness::ColdIron, 4) == 20.0);
            check(minutes(Plant::Nuclear, Readiness::ColdIron, 0) == 120.0 && minutes(Plant::SteamTurbine, Readiness::InportSteaming, 0) == 30.0 && minutes(Plant::Diesel, Readiness::Ready, 0) == 0.0);
            for (const auto from : {Readiness::ColdIron, Readiness::InportSteaming}) {
                Simulation sim; miles::map = {};
                setup(sim, 1769, 685, 200.0);
                Entity& ship = sim.entities[0];
                ship.acoustic_propulsion_type = Plant::SteamTurbine;
                ship.speed_kts = 0.0; ship.ordered_speed_kts.reset(); ship.readiness = from;
                for (int t = 0; t < 1200; ++t) sim.tick(0.5);
                check(ship.underway_at_sec < 0.0 && ship.speed_kts == 0.0); // Waits for the order.
                ship.ordered_speed_kts = 20.0;
                for (int t = 0; t < 600; ++t) sim.tick(0.5);
                const double slow = from == Readiness::ColdIron ? 0.0 : ship.base_max_speed_kts / 4.0;
                check(ship.readiness == from && std::abs(ship.speed_kts - slow) < 0.1);
                const auto mine = sim.build_snapshot(ship.side);
                for (size_t i = 0; i < mine.track_count; ++i) if (mine.tracks[i].id == ship.id)
                    check(mine.tracks[i].underway_min >= 1.0f && mine.tracks[i].engine_readiness == static_cast<uint8_t>(from));
                ship.ordered_speed_kts = 0.0; sim.tick(0.5); ship.ordered_speed_kts = 20.0; // Stopping does not start over.
                const double ready = ship.underway_at_sec;
                check(ready > sim.sim_time);
                while (sim.sim_time < ready + 1200.0) sim.tick(0.5);
                check(ship.readiness == Readiness::Ready && std::abs(ship.speed_kts - 20.0) < 0.1);
            }
        }

        // GR-040: two-speed torpedoes.
        {
            const auto fire = [&](double range, TorpedoSpeed order, auto then) {
                Simulation sim; miles::map = {};
                setup(sim, 685, 593, range); // Mk 48: 25 nm at 28 kt, 22.6 nm at 40, 15 nm at 65.
                Entity& boat = sim.entities[0];
                track(sim, boat.side, sim.entities[1], FireControlQuality::Positional);
                const bool fired = sim.launch_single_missile(boat, sim.entities[1], weapon(boat, "Mk48"), false, order);
                then(sim, fired);
            };
            const auto speed = [&](double range, TorpedoSpeed order, double kts, double run_nm) {
                fire(range, order, [&](Simulation& sim, bool fired) {
                    check(fired && sim.entities.back().speed_kts == kts && std::abs(sim.entities.back().fuel_remaining_nm - run_nm) < 1e-9); });
            };
            speed(5.0, TorpedoSpeed::Automatic, 65.0, 15.0); speed(18.0, TorpedoSpeed::Automatic, 40.0, 22.6); speed(24.0, TorpedoSpeed::Automatic, 28.0, 25.0);
            speed(5.0, TorpedoSpeed::Slow, 28.0, 25.0); speed(5.0, TorpedoSpeed::Medium, 40.0, 22.6); speed(14.8, TorpedoSpeed::Fast, 65.0, 15.0);
            fire(24.0, TorpedoSpeed::Medium, [&](Simulation&, bool fired) { check(!fired); });
            fire(24.0, TorpedoSpeed::Fast, [&](Simulation&, bool fired) { check(!fired); });
            fire(12.0, TorpedoSpeed::Slow, [&](Simulation& sim, bool) {
                const uint32_t id = sim.entities.back().id;
                const Side side = sim.entities[0].side, other = sim.entities[1].side;
                const auto order = [&](Side from, TorpedoSpeed wanted) {
                    CommandPacket command{}; command.torpedo_id = id; command.torpedo_speed = wanted;
                    sim.queue_command(from, command); sim.tick(0.1);
                    return std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; });
                };
                order(other, TorpedoSpeed::Fast); // Not theirs to command.
                auto torpedo = order(side, TorpedoSpeed::Slow);
                check(torpedo->speed_kts == 28.0 && torpedo->passive_acoustic_noise_class == PassiveAcousticNoiseClass::VeryQuiet);
                torpedo = order(side, TorpedoSpeed::Medium);
                check(torpedo->speed_kts == 40.0 && torpedo->passive_acoustic_noise_class == PassiveAcousticNoiseClass::Quiet);
                const double left = torpedo->fuel_remaining_nm / 22.6;
                torpedo = order(side, TorpedoSpeed::Fast);
                check(torpedo->speed_kts == 65.0 && torpedo->passive_acoustic_noise_class == PassiveAcousticNoiseClass::Noisy && std::abs(torpedo->fuel_remaining_nm / 15.0 - left) < 0.001);
                const auto mine = sim.build_snapshot(side);
                for (size_t i = 0; i < mine.track_count; ++i)
                    if (mine.tracks[i].id == id) check(mine.tracks[i].torpedo_speed == TorpedoSpeed::Fast && mine.tracks[i].torpedo_has_medium && mine.tracks[i].on_wire);
                torpedo->munition.wire_guided = false;
                check(order(side, TorpedoSpeed::Slow)->speed_kts == 65.0); // The wire is gone.
            });
            // A slow torpedo speeds up by itself once it has found its target.
            bool sped_up = false;
            for (int trial = 0; trial < 5 && !sped_up; ++trial)
                fire(3.0, TorpedoSpeed::Slow, [&](Simulation& sim, bool) {
                    const uint32_t id = sim.entities.back().id;
                    for (int i = 0; i < 6000; ++i) {
                        sim.tick(0.1);
                        const auto it = std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id && e.alive; });
                        if (it == sim.entities.end()) break;
                        check(it->speed_kts == (it->missile_guidance == MissileGuidance::Terminal ? 65.0 : 28.0));
                        sped_up |= it->speed_kts == 65.0;
                    }
                });
            check(sped_up);
            // The Mk 46 has two, and an ASROC releases it at the fast one.
            Simulation sim; miles::map = {};
            setup(sim, 1769, 685, 7.0);
            for (const double range : {7.0, 4.0}) {
                sim.entities.resize(2); // GR-087: the second one would wait for the first.
                to_east(sim.entities[1].lon) = east(sim.entities[0].lon); to_north(sim.entities[1].lat) = north(sim.entities[0].lat) + range; sim.entities[1].speed_kts = 0.0;
                track(sim, sim.entities[0].side, sim.entities[1], FireControlQuality::Positional);
                check(sim.launch_single_missile(sim.entities[0], sim.entities[1], weapon(sim.entities[0], "Mk46"), false));
                check(sim.entities.back().speed_kts == (range > 6.0 ? 30.0 : 45.0) && sim.entities.back().munition.medium.kts == 0.0);
            }
            Simulation biddle; miles::map = {};
            setup(biddle, 999000055, 685, 3.0);
            check(weapon(biddle.entities[0], "ASROC").payload.payload_speed_kts == 45.0);
        }

        // GR-005: a contact's symbol gets more exact as its side learns more, and never before.
        {
            namespace symbol = game_map_symbol;
            using Memory = game_auto_classification::Memory;
            Simulation sim; miles::map = {};
            const auto shown = [&](int target, const char* domain, bool identified, const std::function<void(SideContact&)>& learn) {
                setup(sim, 685, target, 5.0);
                track(sim, sim.entities[0].side, sim.entities[1], FireControlQuality::Positional);
                auto& contact = (sim.entities[0].side == Side::Blue ? sim.blue_contacts : sim.red_contacts).at(sim.entities[1].id);
                contact.contact_type = domain; contact.classified = !identified; // Its radar may name it first.
                contact.platform_identified = identified;
                if (learn) learn(contact);
                const auto view = sim.build_snapshot(sim.entities[0].side);
                std::string found = "none";
                for (size_t k = 0; k < view.track_count; ++k) {
                    if (view.tracks[k].solution == ContactSolution::Exact) check(std::string(view.tracks[k].symbol) == "351101000806"); // Our own submarine.
                    else found = view.tracks[k].symbol;
                }
                return found;
            };
            const auto heard = [](Memory::Sound sound) { return [sound](SideContact& c) { c.automatic.sound = sound; }; };
            const int cruiser = 999000055, submarine = 999000095, fighter = 842;
            check(shown(cruiser, "unknown", false, {}).empty() && shown(cruiser, "surface", false, {}).empty());
            check(shown(cruiser, "surface", false, [](SideContact& c) { c.automatic.attacked_us = true; }) == symbol::COMBATANT);
            check(shown(cruiser, "surface", true, {}) == "30120202");
            check(shown(999000001, "surface", true, {}).substr(0, 6) == "301401");
            check(shown(submarine, "subsurface", false, {}) == symbol::POSSIBLE_CONTACT);
            check(shown(submarine, "subsurface", false, heard(Memory::Sound::Submarine)) == symbol::SUBMARINE);
            check(shown(submarine, "subsurface", false, heard(Memory::Sound::Nuclear)) == symbol::NUCLEAR_SUBMARINE);
            check(shown(submarine, "subsurface", false, heard(Memory::Sound::Diesel)) == symbol::DIESEL_SUBMARINE);
            check(shown(submarine, "subsurface", true, {}) == "351101000802");
            check(shown(fighter, "air", false, {}).empty());
            check(shown(fighter, "air", false, [](SideContact& c) { c.automatic.fixed_wing = true; }) == symbol::FIXED_WING);
            check(shown(fighter, "air", true, {}) == "01110104");
            check(shown(fighter, "unknown_missile", false, {}) == symbol::MISSILE);
            check(shown(fighter, "hostile_anti_ship_missile", false, {}) == symbol::missile(0, 2));
            check(shown(submarine, "torpedo", false, {}) == symbol::TORPEDO);
            // What was heard or tracked is remembered, never forgotten or guessed.
            std::map<uint32_t, SideContact> contacts;
            std::map<uint32_t, std::map<uint32_t, PlatformContactRecord>> logs;
            auto& boat = contacts[7]; boat.contact_type = "subsurface";
            auto& sound = logs[1][7].best_sonar_classification;
            const auto assess = [&](double now) { game_auto_classification::assess(contacts, logs, {}, {}, now); };
            assess(1.0); check(boat.automatic.sound == Memory::Sound::None);
            sound.classification_level = 1; sound.nature = game_sonar::Nature::Submarine; sound.propulsion = AcousticPropulsionType::Nuclear;
            assess(2.0); check(boat.automatic.sound == Memory::Sound::Submarine);
            sound.classification_level = 2;
            assess(3.0); check(boat.automatic.sound == Memory::Sound::Nuclear);
            logs.clear(); assess(4.0); check(boat.automatic.sound == Memory::Sound::Nuclear);
            auto& plane = contacts[8]; plane.contact_type = "air"; plane.motion_known = true;
            for (const double kts : {90.0, 150.0, 350.0, 100.0}) {
                plane.last_position_sec = kts; plane.estimated_speed_kts = kts;
                assess(kts); if (kts == 350.0) check(plane.automatic.fixed_wing);
                if (kts == 150.0) check(!plane.automatic.fixed_wing);
            }
            check(plane.automatic.fixed_wing && !plane.automatic.missile);
        }
        // GR-048: two of three moves since the launch make a torpedo less likely to hit.
        {
            namespace we = game_weapon_employment;
            check(!we::evades_torpedo(25, 5.0, 10, false) && !we::evades_torpedo(15, 5.0, 90, false) && !we::evades_torpedo(0, 5.0, 0, true));
            check(we::evades_torpedo(20, 5.0, -45, false) && we::evades_torpedo(25, 5.0, 0, true) && we::evades_torpedo(5, 5.0, 60, true));
            const auto hits = [&](bool evade) {
                int count = 0;
                Simulation sim; miles::map = {};
                setup(sim, 685, 593, 2.0);
                const auto fresh = sim.entities; // Loading it 600 times took twenty seconds.
                for (int trial = 0; trial < 300; ++trial) {
                    sim.entities = fresh;
                    sim.sim_time = trial * 7.0;
                    Entity& target = sim.entities[1];
                    target.speed_kts = 24.0; target.ordered_speed_kts.reset();
                    Entity torpedo{};
                    torpedo.id = 9000 + trial; torpedo.is_missile = true; torpedo.side = sim.entities[0].side;
                    to_east(torpedo.lon) = east(target.lon); to_north(torpedo.lat) = north(target.lat); torpedo.speed_kts = 40; torpedo.fuel_remaining_nm = 5;
                    torpedo.munition.kind = Munition::Torpedo; torpedo.munition.target_domains = {"surface"}; torpedo.munition.hit_probability = 0.8;
                    torpedo.munition.seeker_range_nm = 1.0; torpedo.munition.decoy_attempted = true; torpedo.missile_damage_dp = 10;
                    torpedo.missile_guidance = MissileGuidance::Terminal; torpedo.target_id = target.id;
                    sim.watch_target(torpedo.munition, target);
                    if (evade) { target.heading_deg += 90.0; target.speed_kts = 30.0; }
                    const int before = target.dp;
                    sim.update_torpedo(torpedo, 0.1);
                    check(torpedo.alive == (target.dp == before));
                    count += target.dp < before;
                }
                return count / 300.0;
            };
            const double straight = hits(false), evading = hits(true);
            check(straight > 0.7 && straight < 0.9 && evading > 0.55 && evading < 0.73);
        }
        // An aircraft that evades is as hard to hit as the record says; one that does not, or a
        // drone, is easier. While it evades it drops nothing.
        {
            Simulation sim; miles::map = {};
            setup(sim, 7542, 685, 2.0);
            Entity& helicopter = sim.entities[0];
            helicopter.vertical.altitude_m = 100.0;
            track(sim, helicopter.side, sim.entities[1], FireControlQuality::Positional);
            CommandPacket evade{}; evade.controlled_id = helicopter.id; evade.target_heading_deg = 90; evade.target_speed_kts = 100; evade.new_course = 1; evade.evading_missile = 1;
            sim.queue_command(helicopter.side, evade); sim.tick(0.1);
            check(!sim.entities[0].evades_missile(sim.sim_time)); // Not a player's order.
            evade.by_computer = 1;
            sim.queue_command(helicopter.side, evade); sim.tick(0.1);
            check(sim.entities[0].evades_missile(sim.sim_time) && sim.entities[0].ordered_heading_deg == 90.0);
            check(!sim.launch_single_missile(sim.entities[0], sim.entities[1], weapon(sim.entities[0], "Mk46"), false));
            sim.entities[0].unmanned.fitted = true; check(!sim.entities[0].evades_missile(sim.sim_time)); sim.entities[0].unmanned.fitted = false;
            for (int i = 0; i < 100; ++i) sim.tick(0.1);
            check(!sim.entities[0].throws_off_missile(sim.sim_time));

            // Its crew notices the radar that guides a missile; without one it is a surprise.
            for (const bool guided : {true, false}) for (const bool drone : {false, true}) {
                Simulation air; miles::map = {};
                setup(air, 999000055, 7542, 8.0);
                Entity& ship = air.entities[0]; Entity& target = air.entities[1];
                target.vertical.altitude_m = 300.0; target.unmanned.fitted = drone;
                ship.radar_active = true;
                Entity sam{};
                sam.id = 9100; sam.is_missile = true; sam.side = ship.side; to_east(sam.lon) = east(ship.lon); to_north(sam.lat) = north(ship.lat);
                sam.speed_kts = 1600; sam.fuel_remaining_nm = 50; sam.target_id = target.id; sam.missile_launcher_id = ship.id;
                sam.munition.kind = Munition::Sam; sam.munition.hit_probability = 0.7;
                if (guided) sam.munition.director_roles = weapon(ship, "RIM-67").director_roles;
                air.update_sam(sam, 0.1);
                check(sam.alive);
                const auto view = air.build_snapshot(target.side);
                for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == target.id)
                    check((view.tracks[i].missile_warning != 0) == (guided && !drone) && (!guided || drone || std::abs(view.tracks[i].missile_warning_deg - 270.0f) < 1.0f));
            }
        }

        // Wake homing ignores a stopped ship. A submerged boat cannot fire a SAM.
        {
            Simulation sim; miles::map = {};
            setup(sim, 130, 1769, 4.0);
            Entity& victor = sim.entities[0];
            Entity& perry = sim.entities[1];
            track(sim, victor.side, perry, FireControlQuality::Positional);
            check(sim.launch_single_missile(victor, perry, weapon(victor, "65-76"), false));
            for (int i = 0; i < 9000; ++i) sim.tick(0.1);
            check(perry.dp == perry.max_dp);
            Entity& missile = inbound(sim, victor, 5300, 2.0);
            track(sim, victor.side, missile, FireControlQuality::Positional);
            check(!sim.launch_single_missile(victor, missile, weapon(victor, "SA-N-8"), false));
            victor.vertical.domain = OperatingDomain::Surface;
            check(sim.launch_single_missile(victor, missile, weapon(victor, "SA-N-8"), false));
        }

        // SS-N-14 releases a torpedo at a submarine but stays a missile against a ship.
        {
            Simulation sim; miles::map = {};
            setup(sim, 664, 685, 10.0);
            Entity& krivak = sim.entities[0];
            Entity& columbia = sim.entities[1];
            track(sim, krivak.side, columbia, FireControlQuality::Positional);
            check(sim.launch_single_missile(krivak, columbia, weapon(krivak, "SS-N-14"), false));
            check(sim.entities.back().munition.kind == Munition::AswCarrier);
            const size_t before = sim.entities.size();
            for (int i = 0; i < 1500 && sim.entities.size() == before; ++i) sim.tick(0.1);
            check(sim.entities.size() == before + 1 && !sim.entities[before - 1].alive);
            const Entity& torpedo = sim.entities.back();
            check(torpedo.munition.kind == Munition::Torpedo && torpedo.missile_damage_dp == 54);
            check(geo::distance(torpedo, columbia) < 0.5);
            Simulation surface; miles::map = {};
            setup(surface, 664, 1769, 10.0);
            track(surface, surface.entities[0].side, surface.entities[1], FireControlQuality::Positional);
            check(surface.launch_single_missile(surface.entities[0], surface.entities[1],
                weapon(surface.entities[0], "SS-N-14"), false));
            check(surface.entities.back().munition.kind == Munition::AntiShip);
        }

        // Rockets land on the datum: a boat that has moved away is safe.
        int rocket_hits = 0;
        for (int trial = 0; trial < 40; ++trial) {
            Simulation sim; miles::map = {};
            setup(sim, 664, 685, 2.0);
            sim.sim_time = trial * 3.0;
            Entity& columbia = sim.entities[1];
            track(sim, sim.entities[0].side, columbia, FireControlQuality::Positional);
            check(sim.launch_single_missile(sim.entities[0], columbia, weapon(sim.entities[0], "RGB-60"), false));
            if (trial >= 30) to_north(columbia.lat) += 1.0;
            for (int i = 0; i < 300 && sim.entities.back().alive; ++i) sim.tick(0.1);
            check(!sim.entities.back().alive);
            if (columbia.dp < columbia.max_dp) { ++rocket_hits; check(trial < 30); }
        }
        check(rocket_hits > 5 && rocket_hits < 25); // 50% at the centre.

        // Decoys: one store is spent per torpedo, and Hold posture spends none.
        for (const bool hold : {false, true}) {
            Simulation sim; miles::map = {};
            setup(sim, 1769, 685, 2.0);
            Entity& columbia = sim.entities[1];
            columbia.doctrine.set_self_defense(hold ? DoctrinePosture::Hold : DoctrinePosture::Tight);
            track(sim, sim.entities[0].side, columbia, FireControlQuality::Positional);
            check(sim.launch_single_missile(sim.entities[0], columbia, weapon(sim.entities[0], "Mk46"), false));
            for (int i = 0; i < 6000 && sim.entities.back().alive; ++i) sim.tick(0.1);
            check(columbia.countermeasure_inventory.front().quantity == (hold ? 7 : 6));
        }

        // Automatic doctrine engages a tracked submarine, topped up to the salvo size.
        {
            Simulation sim; miles::map = {};
            setup(sim, 664, 685, 2.5);
            Entity& krivak = sim.entities[0];
            krivak.doctrine.set_weapon_control(WeaponControlStatus::Tight);
            krivak.doctrine[DoctrineField::RoundsSubsurface] = 2;
            for (int i = 0; i < 10; ++i) {
                track(sim, krivak.side, sim.entities[1], FireControlQuality::Positional);
                auto& known = (krivak.side == Side::Blue ? sim.blue_contacts : sim.red_contacts)[sim.entities[1].id];
                known.contact_type = "subsurface"; known.affiliation = ContactAffiliation::Hostile;
                krivak.salvo_cooldown_sec = 0.0;
                sim.evaluate_offense_doctrine(krivak);
            }
            check(std::count_if(sim.entities.begin(), sim.entities.end(),
                [](const Entity& e) { return e.is_missile; }) == 2);
        }
    }

    // The catalogue, not the engine, supplies what a playable platform needs.
    {
        const std::filesystem::path root(HARPOON_SOURCE_DIR);
        const auto dir = std::filesystem::temp_directory_path() / "harpoon_core_catalogue_audit";
        std::filesystem::create_directories(dir);
        const auto read = [](const std::filesystem::path& path) {
            std::ifstream input(path); nlohmann::json value; input >> value; return value;
        };
        const auto catalogue = [&](const char* folder, const char* key) {
            std::map<int, nlohmann::json> records;
            for (const auto& file : std::filesystem::directory_iterator(root / "database" / folder))
                if (file.path().extension() == ".json") {
                    auto record = read(file.path());
                    records[record.at(key).get<int>()] = record;
                }
            return records;
        };
        auto ships = catalogue("ships", "ship_id");
        const auto aircraft = catalogue("aircraft", "aircraft_id");
        const auto sensors = catalogue("sensors", "sensor_id");
        const auto weapons = catalogue("weapons", "weapon_id");
        int missing = 0;
        const auto need = [&](const nlohmann::json& record, const char* section, const char* key) {
            const auto part = record.value(section, nlohmann::json::object());
            if (part.contains(key) && !part.at(key).is_null()) return;
            ++missing;
            std::fprintf(stderr, "catalogue: %s lacks %s.%s\n",
                record.value("name", std::string("?")).c_str(), section, key);
        };
        const char* ga = "game_attributes";
        const char* sp = "source_parameters";
        for (const auto* records : std::initializer_list<const std::map<int, nlohmann::json>*>{&ships, &aircraft, &weapons}) // Published figures cite their source.
            for (const auto& [id, record] : *records)
                if (record.contains("harpoon_v"))
                    for (const char* key : {"source", "source_url"}) need(record, "harpoon_v", key);
        for (const auto& [id, plane] : aircraft)
            for (const char* key : {"max_speed_kts", "damage_points", "radar_signature", "max_altitude_ft", "climb_rate_mps"})
                need(plane, ga, key);
        for (const auto& [id, ship] : ships) {
            for (const char* key : {"max_speed_kts", "damage_points", "game_horizon_category", "acoustic_model"})
                need(ship, ga, key);
            const auto body = ship.value("characteristics", nlohmann::json::object()); // GR-024: sets the size.
            check(body.contains("displacement_standard_t") || body.contains("displacement_full_t"));
            check(ship.contains("contact_type"));
            if (ship.at("contact_type") == "subsurface") need(ship, ga, "max_depth_m");
        }
        auto platforms = ships;
        platforms.insert(aircraft.begin(), aircraft.end());
        for (const auto& [id, platform] : platforms) {
            for (const auto& fit : platform.value("sensors", nlohmann::json::array())) {
                const auto& sensor = sensors.at(fit.at("sensor_id").get<int>());
                const std::string category = sensor.at("category").get<std::string>();
                const bool radar = category == "radar" && sensor.at(ga).value("active", false);
                if (radar) need(sensor, ga, "radar_generation");
                if (category == "esm") { need(sensor, ga, "esm_generation"); need(sensor, ga, "bearing_error_deg"); }
                if (category == "sonar") { need(sensor, ga, "bearing_error_deg"); need(sensor, ga, "sonar"); }
                if (radar || category == "esm" || category == "sonar") {
                    need(sensor, ga, "max_range_nm"); need(sensor, sp, "scan_interval_sec");
                }
                const auto listed = sensor.value(sp, nlohmann::json::object()).value("capabilities", nlohmann::json::array());
                const auto has = [&](const char* name) { return std::find(listed.begin(), listed.end(), name) != listed.end(); };
                if (radar && (has("surface_search") || has("navigation"))) need(sensor, "derived_attributes", "surface_detection_range_nm");
                if (radar && has("air_search")) need(sensor, "derived_attributes", "air_detection_range_nm");
            }
            for (const auto& fit : platform.value("weapons", nlohmann::json::array())) {
                check(fit.contains("quantity") && fit.at("quantity").is_number_integer() && fit.at("quantity") > 0);
                const auto& weapon = weapons.at(fit.at("weapon_id").get<int>());
                const std::string category = weapon.at("category").get<std::string>();
                if (category == "countermeasure") continue;
                for (const char* key : {"min_range_nm", "max_range_nm", "role"}) need(weapon, ga, key);
                need(weapon, ga, category == "gun" ? "damage_by_range" : "damage_dp"); // GR-026
                if (category != "gun") need(weapon, ga, "speed_kts");
                if (category == "gun") { need(weapon, ga, "rounds_per_salvo"); need(weapon, ga, "reload_sec"); }
                if (category == "torpedo" && weapon.at(ga).at("fire_control").at("terminal_seeker") == nlohmann::json::array({"none"})) { // GR-072.
                    if (weapon.at("name") != "Mark VII") need(weapon, ga, "range_speed_profile"); // Only that one has a single setting.
                    check(fit.contains("tubes") && fit.contains("firing_arc"));
                } else if (category == "torpedo") { need(weapon, ga, "hit_probability"); need(weapon, ga, "acoustic_seeker_range_nm"); }
                if (weapon.at(ga).value("role", std::string{}) == "surface_to_air")
                    for (const char* key : {"hit_probability", "reload_sec", "target_altitude_max_m"}) need(weapon, ga, key);
            }
        }
        check(missing == 0);

        // Behaviour: catalogue domains, ranges and IDs decide, not names or fixed values.
        const auto base = read(root / "tests" / "scenarios" / "twoship.json");
        const auto load = [&](Simulation& sim, int first, int second) {
            auto scenario = base;
            scenario["units"][0]["ship_id"] = first;
            scenario["units"][1]["ship_id"] = second;
            if (aircraft.count(first)) {
                scenario["units"][0]["operating_domain"] = "AIR";
                scenario["units"][0]["altitude_m"] = 100;
            }
            const auto path = dir / "scenario.json";
            std::ofstream(path) << scenario.dump();
            check(miles::load(sim, path.string().c_str(), root));
        };
        const auto track = [](Simulation& sim, double range_nm) {
            Entity& own = sim.entities[0];
            Entity& target = sim.entities[1];
            own.side = Side::Blue; target.side = Side::Red;
            to_east(target.lon) = east(own.lon) + range_nm; to_north(target.lat) = north(own.lat);
            target.doctrine.set_self_defense(DoctrinePosture::Hold); target.chaff_count = 0;
            auto& contact = sim.blue_contacts[target.id];
            contact.target_id = target.id; contact.public_handle = 0x100000002ULL;
            contact.kind = ContactKind::PassiveFix; contact.fcs_quality = FireControlQuality::Positional;
            to_east(contact.estimated_lon) = east(target.lon); to_north(contact.estimated_lat) = north(target.lat);
            contact.last_evidence_sec = contact.last_update_sec = sim.sim_time;
        };
        const auto rounds = [](const Entity& ship) {
            int total = 0;
            for (const auto& item : ship.weapon_inventory)
                if (item.category == WeaponInventoryCategory::Gun) total += item.quantity;
            return total;
        };
        { // GR-024: one size, from displacement, for eye, radar and sonar.
            using Radar = RadarSignature; using Echo = ActiveAcousticTargetStrengthClass;
            struct Expected { int id; int eye; Radar radar; Echo echo; };
            for (const auto& want : {
                    Expected{1169, 0, Radar::Large, Echo::Large}, Expected{153, 0, Radar::Large, Echo::Large},
                    Expected{999000000, 0, Radar::Large, Echo::Large}, Expected{999000001, 0, Radar::Large, Echo::Large},
                    Expected{593, 1, Radar::Medium, Echo::Medium}, Expected{1769, 2, Radar::Small, Echo::Small},
                    Expected{664, 2, Radar::Small, Echo::Small}, Expected{685, 2, Radar::Small, Echo::Medium},
                    Expected{130, 2, Radar::Small, Echo::Medium}}) {
                Simulation sim; miles::map = {}; load(sim, 1769, want.id);
                const Entity& ship = sim.entities[1];
                check(ship.visual_size() == want.eye && ship.radar_signature == want.radar &&
                      ship.active_acoustic_target_strength_class == want.echo);
            }
            Simulation air; miles::map = {}; load(air, 7542, 130);
            check(air.entities[0].radar_signature == Radar::Small &&
                  air.entities[0].active_acoustic_target_strength_class == Echo::Unknown);

            check(radar_signature_for_hull(18000, false) == Radar::Medium && radar_signature_for_hull(18001, false) == Radar::Large);
            check(radar_signature_for_hull(5500, false) == Radar::Small && radar_signature_for_hull(351, false) == Radar::Small);
            check(radar_signature_for_hull(350, false) == Radar::VerySmall && radar_signature_for_hull(21, false) == Radar::VerySmall);
            check(radar_signature_for_hull(20, false) == Radar::Stealthy);
            check(radar_signature_for_hull(3000, true) == Radar::VerySmall && radar_signature_for_hull(15, true) == Radar::VerySmall);
            check(echo_strength_for_hull(1500) == Echo::Small && echo_strength_for_hull(100) == Echo::VerySmall);
            check(game_visual::size_displacement_t(3000, 4000, 0, false) == 3000);
            check(game_visual::size_displacement_t(3000, 4000, 0, true) == 4000);
            check(std::abs(game_visual::size_displacement_t(0, 1000, 700, false) - 850) < 1e-9);
            check(std::abs(game_visual::size_displacement_t(0, 0, 1000, false) - 1130) < 1e-9);

            { // Published figures from the Harpoon V data sheets reach the game.
                Simulation sim; miles::map = {}; load(sim, 1769, 664);
                const Entity& perry = sim.entities[0];
                const auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
                const auto sps55 = std::find_if(perry.radars.begin(), perry.radars.end(),
                    [](const RadarSensorRuntime& r) { return std::string(r.name).find("SPS-55") != std::string::npos; });
                check(sps55 != perry.radars.end());
                check(near(sps55->surface_detection_nm[1], 44) && near(sps55->surface_detection_nm[2], 25));
                check(perry.passive_acoustic_noise_class == PassiveAcousticNoiseClass::Quiet);
                check(std::any_of(perry.sonars.begin(), perry.sonars.end(),
                    [&](const SonarSensorRuntime& s) { return near(s.active_range_nm, 3.0) && s.generation == 5; }));
            }

            { // The Harpoon V data-sheet platforms are complete enough to fight.
                Simulation sim; miles::map = {};
                check(miles::load(sim, (root / "tests/scenarios/guardian.json").string().c_str(), root));
                check(sim.entities.size() == 5);
                for (const Entity& unit : sim.entities) {
                    check(!unit.radars.empty() && !unit.esm_receivers.empty());
                    for (const auto& item : unit.weapon_inventory) {
                        check(item.supported_by_current_employment_model || item.name.find("Phalanx") != std::string::npos);
                        if (item.surface_to_air) check(game_fire_control::has_fitted_compatible_director(unit.radars, item.director_roles, 3.0));
                    }
                }
                Entity& rassvet = sim.entities[4]; Entity& biddle = sim.entities[0];
                check(rassvet.radar_signature == Radar::Small && rassvet.visual_size() == 3);
                check(biddle.radar_signature == Radar::Medium && biddle.visual_size() == 1);
                auto& contact = sim.red_contacts[biddle.id];
                contact.target_id = biddle.id; contact.public_handle = 0x100000002ULL;
                contact.kind = ContactKind::PassiveFix; contact.fcs_quality = FireControlQuality::Positional;
                to_east(contact.estimated_lon) = east(biddle.lon); to_north(contact.estimated_lat) = north(biddle.lat);
                to_east(rassvet.lon) = east(biddle.lon); to_north(rassvet.lat) = north(biddle.lat) + 40.0;
                auto malakhit = std::find_if(rassvet.weapon_inventory.begin(), rassvet.weapon_inventory.end(),
                    [](const WeaponInventoryItem& item) { return item.name.find("P-120") != std::string::npos; });
                check(malakhit != rassvet.weapon_inventory.end());
                check(sim.launch_single_missile(rassvet, biddle, *malakhit, false));
                check(sim.entities.back().is_missile && malakhit->quantity == 5);
            }

            // A record may state an exception, for example for a stealthy hull.
            const auto copy = dir / "exception";
            std::filesystem::create_directories(copy);
            for (const char* folder : {"database", "config"})
                std::filesystem::copy(root / folder, copy / folder, std::filesystem::copy_options::recursive |
                    std::filesystem::copy_options::overwrite_existing);
            auto stealthy = ships.at(593);
            stealthy["game_attributes"]["radar_signature"] = "very_small";
            stealthy["game_attributes"]["acoustic_model"]["active_target_strength_class"] = "small";
            std::ofstream(copy / "database/ships/slava_project_1164_atlant.json") << stealthy.dump();
            auto scenario = base;
            scenario["units"][0]["ship_id"] = 1769;
            scenario["units"][1]["ship_id"] = 593;
            std::ofstream(copy / "scenario.json") << scenario.dump();
            { // The maintenance tool leaves published ranges alone.
                // It also gives the calculated ranges already in the catalogue, and keeps the hand-made ones.
                (void)database_maintenance::recalculate_derived_radar_data(copy / "database/sensors");
                for (const auto& file : std::filesystem::directory_iterator(root / "database/sensors")) {
                    const auto before = read(file.path());
                    check(read(copy / "database/sensors" / file.path().filename()) == before);
                    if (before.value("category", std::string{}) != "radar") continue;
                    // One meaning for max_range_nm: a search radar's longest rating. A director's is its tracking reach.
                    double longest = 0.0;
                    const auto rating = before.value("derived_attributes", nlohmann::json::object());
                    for (const auto& [key, ranges] : rating.items())
                        if (ranges.is_object() && key.ends_with("_range_nm"))
                            for (const auto& [size, nm] : ranges.items()) longest = std::max(longest, nm.get<double>());
                    const auto roles = before.value("source_parameters", nlohmann::json::object()).value("capabilities", nlohmann::json::array());
                    const bool director = std::find(roles.begin(), roles.end(), "weapon_director") != roles.end();
                    if (longest > 0.0 && !director) check(std::abs(before.at("game_attributes").at("max_range_nm").get<double>() - longest) < 0.6);
                }
            }
            Simulation shaped; miles::map = {};
            check(miles::load(shaped, (copy / "scenario.json").string().c_str(), copy));
            check(shaped.entities[1].radar_signature == Radar::VerySmall &&
                  shaped.entities[1].active_acoustic_target_strength_class == Echo::Small &&
                  shaped.entities[1].visual_size() == 1);
        }
        {
            Simulation sim; miles::map = {}; load(sim, 1769, 130); track(sim, 3.0); // Perry against a submerged boat.
            Entity& own = sim.entities[0];
            own.heading_deg = 0.0; // GR-036: its gun is amidships and cannot fire ahead.
            own.doctrine.set_weapon_control(WeaponControlStatus::Free); own.doctrine[DoctrineField::AutoGuns] = 1;
            auto& known = sim.blue_contacts[sim.entities[1].id];
            known.contact_type = "surface";
            own.emcon_mode = EmconMode::Active;
            for (auto& radar : own.radars) { radar.operating_mode = EmconMode::Active; radar.active_emitting = true; }
            own.radar_active = true;
            const int before = rounds(own);
            sim.evaluate_offense_doctrine(own);
            check(rounds(own) == before);
            sim.entities[1].vertical.domain = OperatingDomain::Surface;
            sim.entities[1].vertical.depth_m = 0.0;
            // Silent radars and no sights of its own mean no gunfire (GR-069).
            auto& own_gun = *std::find_if(own.weapon_inventory.begin(), own.weapon_inventory.end(),
                [](const WeaponInventoryItem& item) { return item.name.find("76mm") != std::string::npos; });
            check(own_gun.local_control);
            own_gun.local_control = false;
            own.emcon_mode = EmconMode::Passive; own.radar_active = false;
            for (auto& radar : own.radars) { radar.operating_mode = EmconMode::Passive; radar.active_emitting = false; }
            sim.evaluate_offense_doctrine(own);
            check(rounds(own) == before);
            own.emcon_mode = EmconMode::Active; own.radar_active = true;
            for (auto& radar : own.radars) { radar.operating_mode = EmconMode::Active; radar.active_emitting = true; }
            sim.evaluate_offense_doctrine(own);
            check(rounds(own) == before - 4);
        }
        { // GR-036: the arcs of the rulebook's diagram.
            namespace arcs = game_firing_arcs;
            const auto in = [](const char* name, double deg) { return arcs::covers(arcs::named(name), deg); };
            check(in("F", 0) && in("F", 149) && in("F", -149) && !in("F", 151) && !in("F", 180) && in("A", 180) && !in("A", 29) && !in("A", 331));
            check(in("S", 31) && !in("S", 29) && in("P", 270) && !in("P", 90) && in("SS", 0) && in("SS", 180) && in("PS", 0) && !in("PS", 90));
            check(in("SW", 1) && !in("SW", 151) && in("PW", 211) && in("SQ", 135) && !in("SQ", 45) && in("PQ", 200) && in("SA", 179) && !in("SA", 20));
            check(in("PA", 185) && in("SB", 45) && !in("SB", 100) && in("PB", -45) && in("ALL", 77) && !in("BOW", 90));
            check(in("F", 150) && in("F", 210) && in("PB", 270)); // An edge is inside.
            const auto split = arcs::parse("PB/SQ", 4), both = arcs::parse("P&S", 1);
            check(split.size() == 4 && split[0] == split[2] && split[1] == arcs::named("SQ") && both[0] == (arcs::named("P") | arcs::named("S")));
            for (const auto& [text, mounts] : {std::pair{"PB/SQ", 3}, {"X", 1}, {"", 1}, {"P&", 1}, {"F", 0}}) {
                bool refused = false;
                try { (void)arcs::parse(text, mounts); } catch (const std::runtime_error&) { refused = true; }
                check(refused);
            }
            const auto torpedo = arcs::widened(arcs::BOW, 90.0), wire = arcs::widened(arcs::BOW, 120.0);
            check(arcs::covers(torpedo, 89) && !arcs::covers(torpedo, 91) && arcs::covers(wire, -119) && !arcs::covers(wire, 121));
            check(arcs::widened(arcs::named("PB"), 90.0) == arcs::between(180, 90) && arcs::widened(arcs::named("F"), 0.0) == arcs::named("F"));
            check(arcs::widened(arcs::named("PB"), 270.0) == arcs::ALL);
            check(arcs::turn_to_bear(arcs::named("F"), 90) == 0.0 && arcs::turn_to_bear(arcs::named("F"), 170) == 22.0 && arcs::turn_to_bear(arcs::named("F"), 190) == -22.0);
            check(arcs::turn_to_bear(arcs::named("A"), 10) == -22.0 && arcs::turn_text(-22.0) == "turn 22 degrees to port");

            // Every gun, missile and torpedo has an arc, and published ones are used as they are.
            const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);
            for (const auto& file : std::filesystem::directory_iterator(root / "database/ships")) {
                if (file.path().extension() != ".json") continue;
                nlohmann::json ship; std::ifstream(file.path()) >> ship;
                std::multiset<std::string> published, used;
                if (ship.contains("harpoon_v"))
                    for (const auto& mount : ship["harpoon_v"].value("mounts", nlohmann::json::array()))
                        if (mount.contains("arc") && mount["arc"] != "aft") published.insert(mount["arc"].get<std::string>());
                for (const auto& ref : ship["weapons"]) {
                    if (ref.contains("firing_arc")) { used.insert(ref["firing_arc"].get<std::string>()); (void)arcs::parse(ref["firing_arc"].get<std::string>(), ref.value("mounts", 1)); }
                    for (const auto& weapon : std::filesystem::directory_iterator(root / "database/weapons")) {
                        if (weapon.path().extension() != ".json") continue;
                        nlohmann::json record; std::ifstream(weapon.path()) >> record;
                        if (record["weapon_id"] == ref["weapon_id"] && record["category"] != "countermeasure") check(ref.contains("firing_arc"));
                    }
                }
                for (const auto& arc : published) check(used.contains(arc));
            }
        }
        { // GR-036: in play. The target is to the east.
            Simulation sim; miles::map = {}; load(sim, 999000055, 593); track(sim, 20.0); // Biddle.
            Entity& own = sim.entities[0]; Entity& target = sim.entities[1];
            const auto item = [&](int id) -> WeaponInventoryItem& {
                return *std::find_if(own.weapon_inventory.begin(), own.weapon_inventory.end(), [&](const WeaponInventoryItem& w) { return w.catalogue_id == id; }); };
            auto& phalanx = item(999000020); auto& gun = item(999000052); auto& harpoon = item(1912);
            own.heading_deg = 90.0; // Head on: the after gun and both Phalanx are masked.
            check(!sim.bears(own, gun, target.id) && !sim.bears(own, phalanx, target.id) && sim.bears(own, harpoon, target.id));
            check(sim.arc_refusal(own, gun, target.id).find("turn 32 degrees to") != std::string::npos);
            track(sim, 5.0);
            for (auto& radar : own.radars) { radar.operating_mode = EmconMode::Active; radar.active_emitting = true; }
            own.emcon_mode = EmconMode::Active; own.radar_active = true;
            CommandPacket shot{}; shot.controlled_id = own.id; shot.target_contact_handle = 0x100000002ULL; shot.fire_gun = 1;
            shot.target_heading_deg = 90.0f; shot.target_speed_kts = static_cast<float>(own.speed_kts);
            const int shells = gun.quantity;
            sim.queue_command(Side::Blue, shot); sim.tick(0.1);
            check(gun.quantity == shells && std::any_of(sim.event_log.begin(), sim.event_log.end(), [](const std::string& line) {
                return line.find("GUNFIRE REJECTED") != std::string::npos && line.find("cannot bear on the target: turn") != std::string::npos; }));
            own.heading_deg = 0.0; // Broadside.
            check(sim.bears(own, gun, target.id) && sim.bears(own, phalanx, target.id));
            TrackState seen_own{}, seen_target{};
            seen_own.id = 1; seen_target.id = 2; to_east(seen_target.lon) = 5.0f; seen_target.solution = ContactSolution::RadarTrack;
            WeaponState state{}; state.weapon_type = 2; state.ammo = 5; state.range_nm = state.reach_nm = 12.0f; state.weapon_id = 2; state.arc = gun.arc_now(2);
            check(turn_to_fire(seen_own, state, seen_target) == 0.0);
            seen_own.heading_deg = 90.0f; check(std::abs(std::abs(turn_to_fire(seen_own, state, seen_target)) - 32.0) < 0.01);
            seen_own.weapons[0] = state; seen_own.weapon_count = 1; seen_own.solution = ContactSolution::Exact; seen_own.gun_range_nm = 12.0f;
            for (const auto& ring : selected_range_rings(seen_own)) if (ring.kind == RangeRingKind::Gun) check(ring.arc == game_firing_arcs::named("A"));
            // Five bursts a side. The other side's do not help.
            check(phalanx.arcs.size() == 2 && phalanx.arcs[0].rounds == 5);
            for (int n = 0; n < 5; ++n) phalanx.spend(1, 90.0);
            check(phalanx.quantity == 5 && phalanx.arcs[1].rounds == 0 && !sim.bears(own, phalanx, target.id));
            check(phalanx.arc_now(1) == game_firing_arcs::named("P") && phalanx.arc_now(0) == (game_firing_arcs::named("P") | game_firing_arcs::named("S")));
            own.heading_deg = 180.0; check(sim.bears(own, phalanx, target.id));
            // A hit on one mount takes only that side and its ammunition.
            Simulation hit; miles::map = {}; load(hit, 999000055, 593);
            bool seen = false;
            for (int n = 0; n < 400 && !seen; ++n) {
                hit.sim_time += 7.0; double points = 0.0; std::vector<std::string> report;
                Entity& e = hit.entities[0]; e.alive = true;
                hit.hit_weapon(e, points, report);
                for (const auto& w : e.weapon_inventory) {
                    int left = 0, wrecked = 0;
                    for (const auto& mount : w.arcs) { left += mount.rounds; wrecked += mount.wrecked; }
                    check(w.arcs.empty() || (left == w.quantity && wrecked == w.mounts - w.mounts_left));
                    if (w.mounts == 2 && w.mounts_left == 1) { seen = true; check(w.arc_now(0) == (w.arcs[0].wrecked ? w.arcs[1].arc : w.arcs[0].arc)); }
                }
            }
            check(seen);
        }
        { // GR-036: fixed forward launchers, and the refusal the player sees.
            Simulation sim; miles::map = {}; load(sim, 593, 1769); track(sim, 60.0);
            Entity& own = sim.entities[0];
            auto& bazalt = *std::find_if(own.weapon_inventory.begin(), own.weapon_inventory.end(), [](const WeaponInventoryItem& w) { return w.catalogue_id == 140; });
            own.heading_deg = 270.0;
            check(!sim.launch_single_missile(own, sim.entities[1], bazalt, false) && bazalt.quantity == 16);
            const std::string refusal = sim.arc_refusal(sim.entities[0], bazalt, sim.entities[1].id);
            check(refusal.find("cannot bear on the target: turn 92 degrees to") != std::string::npos);
            sim.entities[0].heading_deg = 0.0; // Just abeam.
            check(sim.launch_single_missile(sim.entities[0], sim.entities[1], bazalt, false));
        }
        {
            Simulation sim; miles::map = {}; load(sim, 593, 1769); // Slava's anti-ship missile has a long name.
            Entity& own = sim.entities[0];
            auto& bazalt = *std::find_if(own.weapon_inventory.begin(), own.weapon_inventory.end(),
                [](const WeaponInventoryItem& item) { return item.catalogue_id == 140; });
            track(sim, bazalt.min_range_nm - 1.0);
            check(!sim.launch_single_missile(own, sim.entities[1], bazalt, false));
            track(sim, bazalt.min_range_nm + 10.0);
            check(sim.launch_single_missile(own, sim.entities[1], bazalt, false));
            check(bazalt.quantity == 15 && sim.entities[0].ammo == 15);
        }
        for (const int helicopter : {7542, 1808, 999000021, 999000022}) { // Drops only when low.
            Simulation sim; miles::map = {}; load(sim, helicopter, 130);
            Entity& own = sim.entities[0];
            check(own.weapon_inventory.size() == 1);
            auto& torpedo = own.weapon_inventory[0];
            track(sim, 0.5);
            own.vertical.altitude_m = 300.0;
            check(!sim.launch_single_missile(own, sim.entities[1], torpedo, false));
            own.vertical.altitude_m = 100.0;
            const int before = torpedo.quantity;
            check(sim.launch_single_missile(own, sim.entities[1], torpedo, false));
            check(torpedo.quantity == before - 1);
            check(sim.entities.back().vertical.domain == OperatingDomain::Submerged);
        }
        {
            Simulation sim; miles::map = {}; load(sim, 664, 685); // SS-N-14 payload keeps its own depth limit.
            for (const auto& item : sim.entities[0].weapon_inventory)
                if (item.catalogue_id == 1136)
                    check(item.payload.payload_max_target_depth_m == 500.0 &&
                          item.payload.payload_hit_probability == 0.70 &&
                          item.payload.payload_target_domains == std::vector<std::string>{"subsurface"});
        }
    }

    // GR-077: a side is told the database record of its own weapon in flight, for its picture, and of no other side's.
    {
        Simulation sim; miles::map = {};
        Entity missile{};
        missile.id = 900; missile.side = Side::Blue; missile.is_missile = true; missile.contact_type = "unknown_missile";
        missile.weapon_source_id = 1912; missile.speed_kts = 500; missile.fuel_remaining_nm = missile.missile_initial_fuel_nm = 50;
        sim.entities.push_back(missile);
        const auto view = sim.build_snapshot(Side::Blue);
        check(view.track_count == 1 && view.tracks[0].is_missile && view.tracks[0].catalog_id == 1912);
        const auto other = sim.build_snapshot(Side::Red);
        for (size_t t = 0; t < other.track_count; ++t) check(!other.tracks[t].catalog_id);
    }

    // GR-031: neutrals get a random nationality, seen by others only once identified.
    {
        const auto scenario = std::filesystem::path(HARPOON_SOURCE_DIR) / "tests/scenarios/norwegian_sea_large.json";
        std::set<std::string> drawn;
        for (int game = 0; game < 12; ++game) {
            Simulation sim; miles::map = {};
            check(miles::load(sim, scenario.string().c_str(), std::filesystem::path(HARPOON_SOURCE_DIR)));
            for (const auto& e : sim.entities) {
                check((e.nationality[0] != 0) == (e.side == Side::Neutral));
                if (e.side == Side::Neutral) drawn.insert(e.nationality);
            }
            if (game) continue;
            miles::only_near(sim, 1);
            bool hidden = false, shown = false;
            for (int i = 0; i < 2400; ++i) {
                sim.tick(0.1);
                const auto view = sim.build_snapshot(Side::Blue);
                for (size_t t = 0; t < view.track_count; ++t) {
                    const auto& track = view.tracks[t];
                    if (track.solution == ContactSolution::Exact) continue;
                    check((track.class_name[0] != 0) == (track.platform_identified != 0));
                    if (!track.platform_identified) { check(!track.nationality[0] && !track.voyage_from[0] && !track.voyage_to[0]); hidden = true; }
                    else if (track.affiliation == ContactAffiliation::Neutral) shown |= track.nationality[0] && track.voyage_from[0] && track.voyage_to[0];
                }
            }
            check(hidden && shown);
        }
        check(drawn.size() > 3);
    }

    // GR-014: a sea-skimmer known only by its seeker. The plot must keep up with it,
    // and the warning must hold. The ships and the shot are those of a played game.
    {
        const auto scenario = std::filesystem::path(HARPOON_SOURCE_DIR) / "tests/scenarios/norwegian_sea_large.json";
        Simulation sim; miles::map = {};
        check(miles::load(sim, scenario.string().c_str(), std::filesystem::path(HARPOON_SOURCE_DIR)));
        std::erase_if(sim.entities, [](const Entity& e) { return e.side == Side::Neutral; });
        const auto unit = [&](uint32_t id) -> Entity& {
            return *std::find_if(sim.entities.begin(), sim.entities.end(), [id](const Entity& e) { return e.id == id; });
        };
        to_east(unit(41).lon) = east(unit(40).lon) + 9.5; to_north(unit(41).lat) = north(unit(40).lat) + 17.3;
        for (auto& receiver : unit(10).esm_receivers) receiver.scan_interval_sec = 5.0; // As the helicopter's in that game.
        uint32_t missile = 0;
        int plots = 0;
        double moved_from = -1.0, moved_to = -1.0, speed = 0.0;
        bool timed = false;
        for (int i = 0; i < 1500; ++i) {
            sim.tick(0.1);
            // A helicopter off the line of fire, and every radar nearby silent.
            to_east(unit(10).lon) = east(unit(40).lon) + 24.2; to_north(unit(10).lat) = north(unit(40).lat) - 10.1;
            for (const uint32_t id : {10u, 40u}) { unit(id).emcon_mode = EmconMode::Passive; unit(id).radar_active = false; }
            if (i == 600) {
                auto& weapons = unit(41).weapon_inventory;
                const auto harpoon = std::find_if(weapons.begin(), weapons.end(), [](const WeaponInventoryItem& w) {
                    return std::string(w.name).find("RGM-84") != std::string::npos; });
                check(harpoon != weapons.end() && sim.launch_single_missile(unit(41), unit(40), *harpoon, false));
                missile = sim.entities.back().id;
            }
            const auto held = sim.blue_contacts.find(missile);
            if (held == sim.blue_contacts.end() || held->second.kind != ContactKind::PassiveFix) continue;
            const auto& c = held->second;
            const Entity& target = unit(40);
            ++plots;
            // Bearing error may shift the plot, but not beyond what is published.
            check(geo::distance(geo::estimated(c), unit(missile)) <= c.uncertainty_major_nm);
            speed = c.estimated_speed_kts;
            moved_to = geo::distance(geo::estimated(c), target);
            if (moved_from < 0.0) moved_from = moved_to;
            if (!game_auto_classification::is_vampire(c.contact_type)) continue;
            const auto& view = sim.build_snapshot(Side::Blue);
            for (size_t t = 0; t < view.track_count; ++t) {
                if (view.tracks[t].id != c.public_handle) continue;
                check(view.tracks[t].inbound == InboundThreat::Inbound);
                timed |= view.tracks[t].weapon_target_id == 40 && view.tracks[t].missile_estimated_impact_sec > 0.0f;
            }
        }
        check(plots > 600);
        check(moved_from - moved_to > 8.0); // It stood almost still when its fixes were discounted.
        check(speed > 400.0 && speed < 750.0); // It flies at about 560 kt.
        check(timed);
    }

    // GR-028, GR-029: ships attacked from beyond the range their orders allow, or by missiles
    // first seen over the horizon, answer the ship that fired. As in a played game.
    {
        const auto scenario = std::filesystem::path(HARPOON_SOURCE_DIR) / "tests/scenarios/norwegian_sea_large.json";
        Simulation sim; miles::map = {};
        check(miles::load(sim, scenario.string().c_str(), std::filesystem::path(HARPOON_SOURCE_DIR)));
        const auto unit = [&](uint32_t id) -> Entity& {
            return *std::find_if(sim.entities.begin(), sim.entities.end(), [id](const Entity& e) { return e.id == id; });
        };
        std::erase_if(sim.entities, [](const Entity& e) { return e.id > 10 && e.id != 40 && e.id != 41; }); // The two fights below.
        bool new_jersey = false, slava = false;
        for (int i = 0; i < 6500 && !(new_jersey && slava); ++i) {
            sim.tick(0.1);
            if (i == 660)
                for (auto& weapon : unit(40).weapon_inventory)
                    if (std::string(weapon.name).find("RGM-84") != std::string::npos) {
                        check(sim.launch_single_missile(unit(40), unit(41), weapon, false));
                        break;
                    }
            if (i == 4320)
                for (const uint32_t id : {1u, 2u}) unit(id).doctrine.set_weapon_control(WeaponControlStatus::Free);
            for (const auto& e : sim.entities) {
                new_jersey |= e.is_missile && e.missile_launcher_id == 41 && e.munition.kind == Munition::AntiShip;
                slava |= e.is_missile && e.missile_launcher_id == 4 && e.munition.kind == Munition::AntiShip;
            }
            for (const uint32_t merchant : {5u, 6u})
                if (const auto held = sim.red_contacts.find(merchant); held != sim.red_contacts.end())
                    check(held->second.affiliation != ContactAffiliation::Hostile);
        }
        check(new_jersey && slava);
    }
}
