#pragma once
#include <map>
#include <cstdint>
#include <algorithm>
#include "protocol.hpp"

// Presentation-only history; never supplies simulation or command inputs.
class DisplayHistory {
public:
    struct Record {
        TrackState track{};
        TrackState last_positional_track{};
        double time{};
        double lost_since{-1.0};
        bool current{};
        bool has_positional_fix{};
    };
    static constexpr double DEFAULT_LOST_CONTACT_FADE_SEC = 15.0;
    std::map<uint64_t, Record> records;
    explicit DisplayHistory(double lost_contact_fade_sec = DEFAULT_LOST_CONTACT_FADE_SEC)
        : lost_contact_fade_sec_(lost_contact_fade_sec) {}
    void setLostContactFadeSeconds(double seconds) { lost_contact_fade_sec_ = seconds > 0.0 ? seconds : DEFAULT_LOST_CONTACT_FADE_SEC; }
    double lostContactFadeSeconds() const { return lost_contact_fade_sec_; }
    void clear() { records.clear(); last_time = -1; }
    void update(const SnapshotPacket& snapshot) {
        if (snapshot.sim_time_sec < last_time) clear();
        last_time = snapshot.sim_time_sec;
        if (!snapshot.truncated())
            for (auto& [id, record] : records) record.current = false;
        for (unsigned i=0; i<snapshot.track_count && i<snapshot.tracks.size(); ++i) {
            const auto& t = snapshot.tracks[i];
            if (t.is_missile || !t.id) continue;

            auto& record = records[t.id];
            record.track = t;
            record.time = last_time;
            record.current = true;
            record.lost_since = -1.0;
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
        for (auto it = records.begin(); it != records.end();) {
            auto& record = it->second;
            const bool destroyed = record.track.max_dp > 0 && record.track.dp <= 0;
            if (!record.current && !snapshot.truncated()) {
                if (record.lost_since < 0.0) record.lost_since = last_time;
                record.track.esm_live_bearing_count = 0;
                if (record.has_positional_fix && !destroyed) {
                    // Restore only the historical positional geometry. Preserve
                    // the latest label, affiliation and classification.
                    const auto& position = record.last_positional_track;
                    record.track.x_nm = position.x_nm;
                    record.track.y_nm = position.y_nm;
                    record.track.solution = position.solution;
                    record.track.uncertainty_major_nm = position.uncertainty_major_nm;
                    record.track.uncertainty_minor_nm = position.uncertainty_minor_nm;
                    record.track.solution_age_sec = position.solution_age_sec;
                }
                if (!destroyed && last_time - record.lost_since >= lost_contact_fade_sec_) {
                    it = records.erase(it);
                    continue;
                }
            }
            ++it;
        }
    }
    double fadeAlpha(const Record& r) const {
        if (r.current || r.lost_since < 0.0) return 1.0;
        const double age = std::max(0.0, last_time - r.lost_since);
        return std::max(0.0, 1.0 - age / lost_contact_fade_sec_);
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
    double lost_contact_fade_sec_ = DEFAULT_LOST_CONTACT_FADE_SEC;
};
