#pragma once
#include <map>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <vector>
#include "protocol.hpp"
#include "contact_presentation.hpp"

// Presentation-only history; never supplies simulation or command inputs.
// GR-078: ships and submarines stay on the map as ghosts, long after the server has
// given them up. A ghost keeps its place; only the area where it may be grows.
class DisplayHistory {
public:
    struct Record {
        TrackState track{};
        TrackState last_positional_track{};
        double time{};
        double lost_since{-1.0};
        double reported_sec{}; // When a sensor last placed it.
        bool current{};
        bool has_positional_fix{};
    };
    std::map<uint64_t, Record> records;
    void clear() { records.clear(); last_time = -1; }
    void update(const SnapshotPacket& snapshot) {
        if (snapshot.sim_time_sec < last_time) clear();
        last_time = snapshot.sim_time_sec;
        std::vector<uint64_t> found;
        if (!snapshot.truncated())
            for (auto& [id, record] : records) record.current = false;
        for (unsigned i=0; i<snapshot.track_count && i<snapshot.tracks.size(); ++i) {
            const auto& t = snapshot.tracks[i];
            if (!t.id || t.solution == ContactSolution::Exact) continue; // Own units are never lost to their side.
            const auto [entry, fresh] = records.try_emplace(t.id);
            if (fresh) found.push_back(t.id);
            auto& record = entry->second;
            record.track = t;
            record.time = last_time;
            record.current = true;
            record.lost_since = -1.0;
            record.reported_sec = last_time - t.solution_age_sec;
            if (is_positional_display_solution(t.solution)) {
                record.last_positional_track = t;
                record.has_positional_fix = true;
            }
        }

        // When a contact disappears, retain its best previously observed
        // position. An ESM bearing may be the latest cue, but it must not
        // erase a position that was established earlier by any positional solution.
        for (auto it = records.begin(); it != records.end();) {
            auto& record = it->second;
            if (!record.current && !snapshot.truncated()) {
                if (record.lost_since < 0.0) {
                    record.lost_since = last_time;
                    record.track.esm_live_bearing_count = 0;
                    record.track.lost = 1;
                    if (record.has_positional_fix) {
                        // Restore only the historical positional geometry. Preserve
                        // the latest label, affiliation and classification.
                        const auto& position = record.last_positional_track;
                        record.track.x_nm = position.x_nm;
                        record.track.y_nm = position.y_nm;
                        record.track.solution = position.solution;
                    }
                }
                const auto kind = contact_aging::kind_of(record.track);
                const double age = last_time - record.reported_sec;
                record.track.solution_age_sec = static_cast<float>(age);
                // The server has already shown the whole end of a missile or an aircraft,
                // and a bearing alone gives no place to remember.
                if (!record.has_positional_fix || contact_aging::leaves_no_wreck(kind) || age > contact_aging::times(kind).gone_sec) {
                    it = records.erase(it);
                    continue;
                }
                const auto grown = static_cast<float>(contact_aging::assumed_kts(record.track) * (last_time - record.lost_since) / 3600.0);
                record.track.uncertainty_major_nm = record.last_positional_track.uncertainty_major_nm + grown;
                record.track.uncertainty_minor_nm = record.last_positional_track.uncertainty_minor_nm + grown;
            }
            ++it;
        }
        for (const auto& marker : snapshot.sunk) records.erase(marker.id); // GR-079: it has its own mark.
        for (const uint64_t id : found) replace_ghost(records.at(id).track);
    }
    static const char* status(const Record& r) {
        if (!r.current || r.track.lost) return "CONTACT LOST";
        if (r.track.solution == ContactSolution::BearingOnly) return "ESM BEARING";
        return "CURRENT";
    }
private:
    // A new contact where a ghost may have got to is most likely the same one. One contact
    // takes the place of one ghost, the nearest, so that nothing is shown twice.
    void replace_ghost(const TrackState& found) {
        using contact_aging::Kind;
        const auto kind = contact_aging::kind_of(found);
        if (!is_positional_display_solution(found.solution) || contact_aging::leaves_no_wreck(kind)) return;
        auto best = records.end();
        double nearest = 0.0;
        for (auto it = records.begin(); it != records.end(); ++it) {
            const auto& ghost = it->second;
            const auto was = contact_aging::kind_of(ghost.track);
            if (ghost.current || (kind != Kind::Unknown && was != Kind::Unknown && kind != was)) continue;
            const double away = std::hypot(ghost.track.x_nm - found.x_nm, ghost.track.y_nm - found.y_nm);
            if (away > ghost.track.uncertainty_major_nm + found.uncertainty_major_nm || (best != records.end() && away >= nearest)) continue;
            best = it; nearest = away;
        }
        if (best != records.end()) records.erase(best);
    }
    double last_time = -1;
};
