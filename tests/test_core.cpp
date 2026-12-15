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

    // Scenario loading is data-driven. Tests must not require particular
    // coordinates, affiliations, platform names, force counts, or doctrine
    // from the repository's default scenario.
    Simulation scenario;
    check(scenario.load_scenario(HARPOON_TEST_DATABASE));
    check(!scenario.entities.empty());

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
    radarTarget.heading_deg = 90.0;
    radarTarget.speed_kts = 18.0;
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

    // A second radar observation of a moving target should establish
    // course/speed immediately; motion knowledge is independent of the slower
    // FCS-quality progression.
    radarTrackScenario.tick(1.0);
    const auto motionRadarSnapshot = radarTrackScenario.build_snapshot(Side::Blue);
    const TrackState* motionRadarTrack = findRadarTrack(motionRadarSnapshot);
    check(motionRadarTrack != nullptr && motionRadarTrack->motion_known == 1);
    check(motionRadarTrack->speed_kts > 17.0f && motionRadarTrack->speed_kts < 19.0f);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::BearingOnly);

    for (int turn_second = 0; turn_second < 179; ++turn_second)
        radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::Positional);
    for (int turn_second = 0; turn_second < 180; ++turn_second)
        radarTrackScenario.tick(1.0);
    check(radarTrackScenario.blue_contacts.at(radarTarget.id).fcs_quality ==
          FireControlQuality::FireControl);
}
