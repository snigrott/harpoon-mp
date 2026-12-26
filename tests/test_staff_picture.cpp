#include "StaffPicture.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #condition); std::abort(); } } while (false)

static void add(SnapshotPacket& snapshot, uint64_t id, const char* name, ContactSolution solution,
                ContactAffiliation affiliation = ContactAffiliation::Unknown, bool missile = false, int dp = 0) {
    TrackState track{};
    track.id = id;
    track.solution = solution;
    track.affiliation = affiliation;
    track.is_missile = missile ? 1 : 0;
    track.dp = static_cast<int16_t>(dp);
    track.max_dp = 100;
    std::snprintf(track.label, sizeof(track.label), "%s", name);
    if (snapshot.tracks.size() <= snapshot.track_count) snapshot.tracks.resize(snapshot.track_count + 1);
    snapshot.tracks[snapshot.track_count++] = track;
    snapshot.total_visible_tracks = snapshot.track_count;
}

static void test_picture_watch() {
    using staff::AlertKind;
    staff::PictureWatch watch;
    SnapshotPacket first;
    add(first, 1, "USS Smitty", ContactSolution::Exact, ContactAffiliation::Friendly, false, 100);
    add(first, 50, "EMITTER-001", ContactSolution::BearingOnly);
    CHECK(watch.update(first).empty()); // Nothing is news at join time.
    CHECK(watch.update(first).empty());

    SnapshotPacket second = first;
    add(second, 51, "SKUNK-002", ContactSolution::RadarTrack);
    auto alerts = watch.update(second);
    CHECK(alerts.size() == 1 && alerts[0].kind == AlertKind::NewContact && alerts[0].track_id == 51);
    CHECK(alerts[0].text == "New contact: SKUNK-002");
    CHECK(watch.update(first).empty());  // Losing a contact is not an alert.
    CHECK(watch.update(second).empty()); // Regaining it is not a new contact.

    SnapshotPacket many = second;
    for (int i = 0; i < 5; ++i) add(many, 60 + i, ("BOGEY-" + std::to_string(i)).c_str(), ContactSolution::RadarTrack);
    alerts = watch.update(many);
    CHECK(alerts.size() == 1 && alerts[0].text == "5 new contacts: BOGEY-0, BOGEY-1, BOGEY-2 and 2 more");

    SnapshotPacket attack = many;
    attack.tracks[0].dp = 60;
    add(attack, 90, "VAMPIRE-001", ContactSolution::RadarTrack, ContactAffiliation::Hostile);
    add(attack, 91, "Harpoon", ContactSolution::Exact, ContactAffiliation::Friendly, true);
    alerts = watch.update(attack);
    CHECK(alerts.size() == 2);
    CHECK(alerts[0].kind == AlertKind::OwnDamage && alerts[0].text == "USS Smitty hit: hull 60 of 100");
    CHECK(alerts[1].kind == AlertKind::IncomingMissile && alerts[1].track_id == 90);

    // A contact reclassified as a missile is a threat even though it is not new.
    SnapshotPacket reclassified = attack;
    std::snprintf(reclassified.tracks[2].label, sizeof(reclassified.tracks[2].label), "VAMPIRE-002");
    alerts = watch.update(reclassified);
    CHECK(alerts.size() == 1 && alerts[0].kind == AlertKind::IncomingMissile && alerts[0].track_id == 51);
    CHECK(watch.update(reclassified).empty());

    SnapshotPacket gone;
    gone.track_count = 0;
    gone.total_visible_tracks = 5; // Truncated: absence proves nothing.
    CHECK(watch.update(gone).empty());
    gone.total_visible_tracks = 0;
    alerts = watch.update(gone);
    CHECK(alerts.size() == 1 && alerts[0].text == "USS Smitty is no longer reporting" && alerts[0].track_id == 0);
    CHECK(watch.update(gone).empty());

    watch.reset();
    CHECK(watch.update(attack).empty());
}

static void test_event_alerts() {
    using staff::AlertKind;
    auto alert = staff::alert_from_event("[T+0012.0s] LAUNCH REJECTED: [BLUE] RGM-84D Harpoon IC out of range");
    CHECK(alert && alert->kind == AlertKind::OrderRejected);
    CHECK(alert->text == "Order refused: RGM-84D Harpoon IC out of range");
    alert = staff::alert_from_event("[T+0099.5s] WEAPON IMPACT: [RED] Missile struck SKUNK-003 (damage unconfirmed)");
    CHECK(alert && alert->kind == AlertKind::WeaponResult);
    CHECK(alert->text == "Missile struck SKUNK-003 (damage unconfirmed)");
    alert = staff::alert_from_event("[T+0099.5s] DAMAGE: [RED] Slava: fire 4%, CIC destroyed");
    CHECK(alert && alert->kind == AlertKind::OwnDamage && alert->text == "Slava: fire 4%, CIC destroyed");
    CHECK(!staff::alert_from_event("[T+0090.0s] PASSIVE SONAR [BLUE]: GOBLIN-006 - sensor 4578"));
    CHECK(!staff::alert_from_event("[T+0001.0s] EMCON: [BLUE] USS Smitty ship EMCON set to Active"));
    CHECK(!staff::alert_from_event(""));
    CHECK(!staff::alert_from_event("[T+"));
}

static void test_navigation() {
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-6; };
    CHECK(near(staff::range_bearing(0, 0, 0, 10).bearing_deg, 0.0));
    CHECK(near(staff::range_bearing(0, 0, 10, 0).bearing_deg, 90.0));
    CHECK(near(staff::range_bearing(0, 0, -10, 0).bearing_deg, 270.0));
    CHECK(near(staff::range_bearing(1, 1, 4, 5).range_nm, 5.0));
    CHECK(near(staff::orderable_course(359.96), 0.0));
    CHECK(near(staff::orderable_course(-90.0), 270.0));
    CHECK(near(staff::orderable_course(123.44), 123.4));
    CHECK(near(staff::travel_minutes(10, 20), 30.0));
    CHECK(staff::travel_minutes(10, 0) < 0.0);
}

static void test_unit_order() {
    SnapshotPacket snapshot;
    add(snapshot, 70, "SKUNK-002", ContactSolution::RadarTrack);
    add(snapshot, 71, "SKUNK-001", ContactSolution::RadarTrack, ContactAffiliation::Hostile);
    add(snapshot, 9, "USS Ivanator", ContactSolution::Exact, ContactAffiliation::Friendly);
    add(snapshot, 2, "USS Smitty", ContactSolution::Exact, ContactAffiliation::Friendly);
    add(snapshot, 12, "Harpoon", ContactSolution::Exact, ContactAffiliation::Friendly, true);
    add(snapshot, 72, "VAMPIRE-001", ContactSolution::RadarTrack);
    const auto order = staff::unit_order(snapshot);
    CHECK((order == std::vector<uint64_t>{2, 9, 72, 71, 70}));
    CHECK(staff::step_unit(order, 70, 1) == 2);
    CHECK(staff::step_unit(order, 2, -1) == 70);
    CHECK(staff::step_unit(order, 9, 1) == 72);
    CHECK(staff::step_unit(order, 999, 1) == 2);
    CHECK(staff::step_unit(order, 999, -1) == 70);
    CHECK(staff::step_unit({}, 1, 1) == 0);
}

int main() {
    test_picture_watch();
    test_event_alerts();
    test_navigation();
    test_unit_order();
    std::puts("staff picture tests passed");
}
