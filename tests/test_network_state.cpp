#include "sim_core.hpp"
#include "display_history.hpp"
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"network test line %d: %s\n",__LINE__,#x); std::abort(); } } while (false)
int main() {
    for (unsigned count : {0u, 6u, 20u, 50u, 100u, 250u, 512u, 520u}) {
        Simulation sim;
        Entity hidden{}; hidden.id = 9999; hidden.side = Side::Red;
        sim.entities.push_back(hidden);
        for (unsigned i = 0; i < count; ++i) {
            Entity e{}; e.id = i+1; e.side = Side::Blue;
            sim.entities.push_back(e);
        }
        auto snap = sim.build_snapshot(Side::Blue);
        CHECK(snap.total_visible_tracks == count);
        CHECK(snap.track_count == std::min<unsigned>(count, MAX_SNAPSHOT_TRACKS));
        CHECK(snap.truncated() == (count > MAX_SNAPSHOT_TRACKS));
        auto bytes = encode_snapshot(snap);
        CHECK(bytes.size() == sizeof(SnapshotWireHeader) + snap.track_count * sizeof(TrackState));
        SnapshotPacket decoded;
        CHECK(decode_snapshot(bytes.data(), bytes.size(), decoded));
        CHECK(decoded.total_visible_tracks == count);
        CHECK(decoded.tracks.size() == snap.track_count);
        for (unsigned i = 0; i < decoded.track_count; ++i) CHECK(decoded.tracks[i].id == i+1);
        if (snap.track_count) {
            snap.tracks[0].fcs_quality = FireControlQuality::Positional;
            auto quality_bytes = encode_snapshot(snap);
            SnapshotPacket quality_decoded;
            CHECK(decode_snapshot(quality_bytes.data(), quality_bytes.size(), quality_decoded));
            CHECK(quality_decoded.tracks[0].fcs_quality == FireControlQuality::Positional);
        }
        CHECK(!decode_snapshot(bytes.data(), bytes.size()-1, decoded));
        CHECK(decoded.track_count == snap.track_count);
        auto wrong = snap; wrong.protocol_version--;
        CHECK(encode_snapshot(wrong).empty());
        SnapshotWireHeader bad{}; bad.track_count = MAX_SNAPSHOT_TRACKS+1;
        CHECK(!decode_snapshot(&bad, sizeof bad, decoded));
    }
    JoinPacket join{PacketType::JoinSide, Side::Blue};
    CHECK(evaluate_join(join,false) == JoinResultCode::Accepted);
    CHECK(evaluate_join(join,true) == JoinResultCode::AlreadyJoined);
    join.side = static_cast<Side>(99);
    CHECK(evaluate_join(join,false) == JoinResultCode::InvalidSide);
    join.protocol_version--;
    CHECK(evaluate_join(join,false) == JoinResultCode::ProtocolMismatch);
    Simulation orders;
    CommandPacket order{};
    for (size_t i=0; i<Simulation::MAX_PENDING_ORDERS; ++i) CHECK(orders.queue_command(Side::Blue,order));
    CHECK(!orders.queue_command(Side::Blue,order));
    CHECK(orders.pending_order_count() == Simulation::MAX_PENDING_ORDERS);
    orders.tick(0.1);
    CHECK(orders.pending_order_count() == 0);
    DisplayHistory history;
    SnapshotPacket first{}; first.track_count=1; first.total_visible_tracks=1;
    first.tracks[0].id=1; history.update(first);
    SnapshotPacket truncated{}; truncated.total_visible_tracks=1; truncated.sim_time_sec=1;
    history.update(truncated);
    CHECK(history.records.at(1).current);
    truncated.total_visible_tracks=0; truncated.sim_time_sec=2;
    history.update(truncated);
    CHECK(!history.records.at(1).current);
    // A subsequent scenario must not replay the preceding run's event history.
    Simulation reload;
    const std::filesystem::path scenario = HARPOON_TEST_DATABASE;
    if (!reload.load_scenario(scenario.string().c_str()))
        std::fprintf(stderr, "network scenario load error: %s\n", reload.load_error.c_str());
    CHECK(reload.load_error.empty());
    reload.queue_side_event(Side::Blue, "previous session marker");
    CHECK(reload.load_scenario(scenario.string().c_str(), scenario.parent_path().parent_path()));
    for (const auto& event : reload.events_for_side(Side::Blue)) CHECK(event.text != "previous session marker");
}
