#include "miles.hpp"
#include "display_history.hpp"
#include "display_motion.hpp"
#include "snapshot_diagnostics.hpp"
#include "display_diagnostics.hpp"
#include "contact_presentation.hpp"
#include <cstdlib>
#include <cstdio>
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "CHECK FAILED: %s at line %d\n", #expr, __LINE__); std::abort(); } } while (false)
#include <cstring>
int main() {
    // Acceptance: display interpolation is continuous across overlapping
    // snapshots and does not rewrite source coordinates or create a fix.
    {
        DisplayMotion motion;
        SnapshotPacket frame{};
        frame.track_count = 1;
        frame.tracks[0].id = 42;
        frame.tracks[0].solution = ContactSolution::RadarTrack;
        to_east(frame.tracks[0].lon) = 0;
        frame.sim_time_sec = 1.0;
        motion.update(frame, 0.0);
        to_east(frame.tracks[0].lon) = 8;
        frame.sim_time_sec = 1.1;
        motion.update(frame, 100.0);
        CHECK(std::abs(east(motion.position(frame.tracks[0], 500.0).x) - 4.0) < 1e-6);
        to_east(frame.tracks[0].lon) = 12;
        frame.sim_time_sec = 1.5;
        motion.update(frame, 500.0);
        CHECK(std::abs(east(motion.position(frame.tracks[0], 500.0).x) - 4.0) < 1e-6);
        CHECK(std::abs(east(motion.position(frame.tracks[0], 900.0).x) - 8.0) < 1e-6);
        frame.sim_time_sec = 1.9;
        motion.update(frame, 900.0); // duplicate geometry cannot stall its animation
        CHECK(std::abs(east(motion.position(frame.tracks[0], 1300.0).x) - 12.0) < 1e-6);
        CHECK(std::abs(east(frame.tracks[0].lon) - 12.0) < 1e-4);
        frame.tracks[0].solution = ContactSolution::BearingOnly;
        motion.update(frame, 1300.0);
        frame.tracks[0].solution = ContactSolution::RadarTrack;
        to_east(frame.tracks[0].lon) = 20;
        motion.update(frame, 1400.0);
        CHECK(std::abs(east(motion.position(frame.tracks[0], 1400.0).x) - 20.0) < 1e-6);
        CHECK(!contact_quality_allows_engagement(nullptr));
        frame.tracks[0].fcs_quality = FireControlQuality::BearingOnly;
        CHECK(!contact_quality_allows_engagement(&frame.tracks[0]));
        frame.tracks[0].fcs_quality = FireControlQuality::Positional;
        CHECK(contact_quality_allows_engagement(&frame.tracks[0]));
        frame.tracks[0].solution = ContactSolution::Exact;
        CHECK(!contact_quality_allows_engagement(&frame.tracks[0]));
    }
    // Render-only ESM interpolation follows the same physical source,
    // handles north crossing, and never sweeps between different receivers.
    {
        SnapshotPacket frame{};
        frame.track_count = frame.total_visible_tracks = 1;
        frame.sim_time_sec = 1.0;
        auto& t = frame.tracks[0];
        t.id = 77;
        t.solution = ContactSolution::BearingOnly;
        t.esm_bearing_count = t.esm_live_bearing_count = 1;
        t.esm_observer1_id = 5;
        t.esm_receiver1_id = 19;
        t.bearing_deg = 350;
        DisplayBearingMotion motion;
        motion.update(frame, 0);
        t.bearing_deg = 10;
        frame.sim_time_sec = 2;
        motion.update(frame, 1000);
        CHECK(std::abs(motion.position(t, 0, 1400).degrees) < 1e-8);
        CHECK(t.bearing_deg == 10);
        t.esm_observer1_id = 6;
        t.bearing_deg = 125;
        motion.update(frame, 1400);
        CHECK(motion.position(t, 0, 1400).degrees == 125);
        t.esm_live_bearing_count = 0;
        t.bearing_deg = 124;
        motion.update(frame, 1500);
        CHECK(motion.position(t, 0, 1500).degrees == 124);
        t.solution = ContactSolution::RadarTrack;
        t.fcs_quality = FireControlQuality::BearingOnly;
        CHECK(std::string(map_track_quality_suffix(t)) == " [QUALITY LOW]");
        t.fcs_quality = FireControlQuality::Positional;
        CHECK(std::string(map_track_quality_suffix(t)).empty());
        SnapshotDiagnosticSampler sampler;
        std::snprintf(t.label, sizeof(t.label), "CONTACT-001");
        auto text = sampler.sample(frame);
        CHECK(text.find("CONTACT-001") != std::string::npos);
        CHECK(text.find("POSITIONAL") != std::string::npos);
        CHECK(sampler.sample(frame).empty());
        frame.sim_time_sec += 15;
        CHECK(!sampler.sample(frame).empty());
    }
    // Published and rendered game positions share a frame key, but a
    // bearing-only placeholder never appears as a position in either log.
    {
        SnapshotPacket f{};
        f.track_count = f.total_visible_tracks = 2;
        f.sim_time_sec = 1.0;
        auto& t = f.tracks[0];
        t.id = 42;
        t.solution = ContactSolution::PassiveFix;
        auto& lob = f.tracks[1];
        lob.id = 43;
        lob.solution = ContactSolution::BearingOnly;
        to_east(lob.lon) = 999;
        DisplayMotion motion;
        DisplayDiagnosticSampler diagnostics;
        motion.update(f, 0);
        auto first = diagnostics.sample(f, motion, 0);
        CHECK(first.find("frame=1.000000") != std::string::npos);
        CHECK(first.find("#43 LOB LOB=0/0 pos=unavailable") != std::string::npos);
        CHECK(first.find("999") == std::string::npos);
        CHECK(diagnostics.sample(f, motion, 50).empty());
        f.sim_time_sec = 2.0;
        to_east(t.lon) = 8;
        motion.update(f, 600);
        auto line = diagnostics.sample(f, motion, 1000);
        CHECK(line.find("rx=(0.13333,0.00000)") != std::string::npos);
        CHECK(line.find("plot=(0.06667,0.00000)") != std::string::npos);
        CHECK(line.find("display_gap=4.00000") != std::string::npos);
        CHECK(line.find("rx_step=8.00000") != std::string::npos);
        CHECK(line.find("plot_step=4.00000") != std::string::npos);
        SnapshotDiagnosticSampler tx, rx;
        const auto published = tx.sample(f);
        CHECK(published == rx.sample(f));
        CHECK(published.find("frame=2.000000") != std::string::npos);
        CHECK(published.find("pos=(0.13333,0.00000)") != std::string::npos);
        CHECK(published.find("#43 LOB") != std::string::npos);
        CHECK(published.find("999") == std::string::npos);
        CHECK(std::abs(east(t.lon) - 8) < 1e-4);
        f.sim_time_sec = 0; // a new scenario must reset diagnostic history
        const auto reset = diagnostics.sample(f, motion, 1010);
        CHECK(reset.find("plot_step=unavailable") != std::string::npos);
    }
    // A passive position without ESM evidence must not acquire an ESM
    // label. Active sonar echoes use the same positional presentation path.
    {
        TrackState t{};
        t.solution = ContactSolution::PassiveFix;
        CHECK(esm_presentation_state(t) == EsmPresentationState::None);
        CHECK(std::string(map_esm_suffix(t)).empty());
        CHECK(std::string(passive_fix_display_label(t)) == "Fix");
        t.solution = ContactSolution::ActiveSonarEcho;
        t.uncertainty_major_nm = 2;
        t.uncertainty_minor_nm = 1;
        CHECK(is_positional_display_solution(t.solution));
        CHECK(show_position_uncertainty(t));
        DisplayHistory history;
        SnapshotPacket packet{};
        packet.sim_time_sec = 1;
        packet.track_count = 1;
        t.id = 19;
        to_east(t.lon) = 4;
        packet.tracks[0] = t;
        history.update(packet);
        packet.tracks[0].solution = ContactSolution::BearingOnly;
        to_east(packet.tracks[0].lon) = 99;
        packet.sim_time_sec = 2;
        history.update(packet);
        packet.track_count = 0;
        packet.sim_time_sec = 3;
        history.update(packet);
        const auto& record = history.records.at(19);
        CHECK(record.track.solution == ContactSolution::ActiveSonarEcho);
        CHECK(std::abs(east(record.track.lon) - 4) < 1e-4);
    }
    // A partial packet must not reset an ongoing display animation.
    {
        DisplayMotion motion;
        SnapshotPacket frame{};
        frame.track_count = frame.total_visible_tracks = 1;
        auto& t = frame.tracks[0];
        t.id = 42;
        t.solution = ContactSolution::ActiveSonarEcho;
        frame.sim_time_sec = 1;
        motion.update(frame, 0);
        to_east(t.lon) = 8;
        frame.sim_time_sec = 2;
        motion.update(frame, 1000);
        frame.track_count = 0; // truncated, not lost
        frame.sim_time_sec = 2.1;
        motion.update(frame, 1100);
        frame.track_count = 1;
        t.solution = ContactSolution::PassiveFix;
        to_east(t.lon) = 12;
        frame.sim_time_sec = 2.2;
        motion.update(frame, 1200);
        CHECK(std::abs(east(motion.position(t, 1200).x) - 2.0) < 1e-6);
        CHECK(std::abs(east(t.lon) - 12) < 1e-4);
        frame.track_count = 0;
        frame.total_visible_tracks = 0; // complete, contact is absent
        frame.sim_time_sec = 3;
        motion.update(frame, 2000);
        CHECK(std::abs(east(motion.position(t, 2000).x) - 12) < 1e-6);
    }
    // GR-078: a ship that the server has given up stays as a ghost for half an hour. It keeps
    // its place, the area where it may be grows, and it says how old it is.
    {
        using contact_aging::Kind;
        DisplayHistory h; SnapshotPacket s{};
        const auto see = [&](Kind kind, double time, float x, uint64_t id = 7) {
            s.sim_time_sec = time; s.track_count = s.total_visible_tracks = 1;
            TrackState blank{};
            auto& t = s.tracks[0]; t = blank;
            t.id = id; to_east(t.lon) = x; t.solution = ContactSolution::RadarTrack; t.aging = static_cast<uint8_t>(kind);
            t.motion_known = 1; t.speed_kts = 30.0f; t.uncertainty_major_nm = t.uncertainty_minor_nm = 0.5f;
            h.update(s);
        };
        const auto nothing = [&](double time) { s.sim_time_sec = time; s.track_count = s.total_visible_tracks = 0; h.update(s); };
        see(Kind::Ship, 100, 4);
        CHECK(!std::strcmp(h.status(h.records.at(7)), "CURRENT") && contact_aging::opacity(h.records.at(7).track) == 1.0);
        nothing(101);
        CHECK(!h.records.at(7).current && h.records.at(7).track.lost && std::abs(east(h.records.at(7).track.lon) - 4) < 1e-4);
        CHECK(!std::strcmp(h.status(h.records.at(7)), "CONTACT LOST"));
        const double first = contact_aging::opacity(h.records.at(7).track);
        nothing(101 + 1200);
        const auto& ghost = h.records.at(7).track;
        CHECK(std::abs(east(ghost.lon) - 4) < 1e-4 && std::abs(ghost.uncertainty_major_nm - 10.5f) < 0.01f);
        CHECK(contact_aging::opacity(ghost) < first && contact_aging::opacity(ghost) > 0.25);
        CHECK(map_contact_short_name(ghost) == " (lost 20 min)" && show_position_uncertainty(ghost));
        nothing(100 + 1801);
        CHECK(h.records.empty());
        // A submarine twice as long. A missile and an aircraft not at all: the server showed their end.
        see(Kind::Submarine, 2000, 4); nothing(2000 + 3500); CHECK(h.records.size() == 1);
        nothing(2000 + 3601); CHECK(h.records.empty());
        for (const auto kind : {Kind::Missile, Kind::Aircraft, Kind::Torpedo}) {
            see(kind, 7000, 4); nothing(7001); CHECK(h.records.empty());
        }
        // Found again where it may have got to: one symbol, not two. Elsewhere it is another ship.
        see(Kind::Ship, 8000, 4); nothing(8001); nothing(8600);
        see(Kind::Ship, 8601, 8, 9); CHECK(h.records.size() == 1 && h.records.count(9));
        nothing(8602); see(Kind::Ship, 8700, 60, 11); CHECK(h.records.size() == 2);
        nothing(8701); see(Kind::Submarine, 8702, 60, 12); CHECK(h.records.size() == 3); // Nor is it a submarine.
        // Own units are never lost to their own side, and another game starts afresh.
        h.clear(); s.track_count = s.total_visible_tracks = 1; s.sim_time_sec = 9000;
        const TrackState own{}; s.tracks[0] = own; s.tracks[0].id = 1; s.tracks[0].solution = ContactSolution::Exact;
        h.update(s); CHECK(h.records.empty());
        see(Kind::Ship, 9001, 4); nothing(1); CHECK(h.records.empty());
    }

    // A later bearing-only update may change knowledge without supplying
    // a new position. Loss must preserve the new knowledge and old geometry.
    for (const auto affiliation : {ContactAffiliation::Hostile, ContactAffiliation::Neutral}) {
        DisplayHistory history;
        SnapshotPacket packet{};
        packet.sim_time_sec = 10;
        packet.track_count = 1;
        auto& t = packet.tracks[0];
        t.id = 42;
        t.solution = ContactSolution::RadarTrack;
        t.affiliation = ContactAffiliation::Unknown;
        to_east(t.lon) = 12; to_north(t.lat) = 7;
        t.uncertainty_major_nm = 2;
        std::strcpy(t.label, "CONTACT-001");
        history.update(packet);
        packet.sim_time_sec = 11;
        t.solution = ContactSolution::BearingOnly;
        to_east(t.lon) = 99; to_north(t.lat) = 99;
        t.affiliation = affiliation;
        t.classified = 1;
        t.esm_live_bearing_count = 1;
        std::strcpy(t.label, "SKUNK-001");
        history.update(packet);
        packet.track_count = 0;
        packet.sim_time_sec = 12;
        history.update(packet);
        const auto& lost = history.records.at(42);
        CHECK(!lost.current);
        CHECK(std::abs(east(lost.track.lon) - 12) < 1e-4 && std::abs(north(lost.track.lat) - 7) < 1e-4);
        CHECK(lost.track.solution == ContactSolution::RadarTrack);
        CHECK(lost.track.uncertainty_major_nm == 2);
        CHECK(lost.track.affiliation == affiliation);
        CHECK(lost.track.classified == 1);
        CHECK(std::strcmp(lost.track.label, "SKUNK-001") == 0);
        CHECK(lost.track.esm_live_bearing_count == 0);
        packet.sim_time_sec = 13;
        history.update(packet);
        CHECK(history.records.at(42).track.affiliation == affiliation);
        packet.track_count = 1;
        packet.sim_time_sec = 14;
        t.solution = ContactSolution::PassiveFix;
        to_east(t.lon) = 20; to_north(t.lat) = 9;
        t.affiliation = ContactAffiliation::Unknown;
        history.update(packet);
        CHECK(history.records.size() == 1);
        CHECK(history.records.at(42).current);
        CHECK(std::abs(east(history.records.at(42).track.lon) - 20) < 1e-4);
        CHECK(history.records.at(42).track.affiliation == ContactAffiliation::Unknown);
        CHECK(contact_aging::opacity(history.records.at(42).track) == 1.0);
    }

    // A bearing alone gives no place to remember, so it leaves no ghost.
    DisplayHistory lobHistory;
    SnapshotPacket lob{};
    lob.track_count = 1;
    lob.sim_time_sec = 1;
    lob.tracks[0].id = 101;
    lob.tracks[0].solution = ContactSolution::BearingOnly;
    lob.tracks[0].esm_bearing_count = 1;
    lob.tracks[0].esm_live_bearing_count = 1;
    lobHistory.update(lob);
    CHECK(lobHistory.records.size() == 1);
    lob.track_count = 0;
    lob.sim_time_sec = 2;
    lobHistory.update(lob);
    CHECK(lobHistory.records.empty());
}
