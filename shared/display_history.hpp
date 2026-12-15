#pragma once
#include <map>
#include <cstdint>
#include "protocol.hpp"

// Presentation-only history; never supplies simulation or command inputs.
class DisplayHistory {
public:
    struct Record {
        TrackState track{};
        TrackState last_positional_track{};
        double time{};
        bool current{};
        bool has_positional_fix{};
    };
    std::map<uint32_t, Record> records;
    void clear() { records.clear(); last_time = -1; }
    void update(const SnapshotPacket& snapshot) {
        if (snapshot.sim_time_sec < last_time) clear();
        last_time = snapshot.sim_time_sec;
        for (auto& [id, record] : records) record.current = false;
        for (unsigned i=0; i<snapshot.track_count && i<16; ++i) {
            const auto& t = snapshot.tracks[i];
            if (t.is_missile || !t.id) continue;

            auto& record = records[t.id];
            record.track = t;
            record.time = last_time;
            record.current = true;
            if (t.solution == ContactSolution::Exact ||
                t.solution == ContactSolution::PassiveFix ||
                t.solution == ContactSolution::RadarTrack) {
                record.last_positional_track = t;
                record.has_positional_fix = true;
            }
        }

        // When a contact disappears, retain its best previously observed
        // position. An ESM bearing may be the latest cue, but it must not
        // erase a position that was established earlier by radar.
        for (auto& [id, record] : records) {
            const bool destroyed = record.track.max_dp > 0 && record.track.dp <= 0;
            if (!record.current && record.has_positional_fix && !destroyed)
                record.track = record.last_positional_track;
        }
    }
    static const char* status(const Record& r) {
        if (r.track.max_dp > 0 && r.track.dp <= 0) return "DESTROYED";
        if (!r.current) return "CONTACT LOST";
        if (r.track.max_dp > 0 && r.track.dp < r.track.max_dp) return "DAMAGED";
        if (r.track.solution == ContactSolution::BearingOnly) return "ESM BEARING";
        return "CURRENT";
    }
private:
    double last_time = -1;
};
