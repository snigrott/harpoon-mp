#pragma once
#include <map>
#include <cstdint>
#include "protocol.hpp"

// Presentation-only history; never supplies simulation or command inputs.
class DisplayHistory {
public:
    struct Record { TrackState track{}; double time{}; bool current{}; };
    std::map<uint32_t, Record> records;
    void clear() { records.clear(); last_time = -1; }
    void update(const SnapshotPacket& snapshot) {
        if (snapshot.sim_time_sec < last_time) clear();
        last_time = snapshot.sim_time_sec;
        for (auto& [id, record] : records) record.current = false;
        for (unsigned i=0; i<snapshot.track_count && i<16; ++i) {
            const auto& t = snapshot.tracks[i];
            if (!t.is_missile && t.id) records[t.id] = {t, last_time, true};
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
