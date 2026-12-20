#pragma once
#include "snapshot_diagnostics.hpp"
#include "display_motion.hpp"
#include <algorithm>
#include <cmath>
#include <map>

// Logs the actual presentation sample, without modifying snapshots, display
// motion, contact knowledge, commands or simulation eligibility.
class DisplayDiagnosticSampler {
public:
    std::string sample(const SnapshotPacket& snapshot, const DisplayMotion& motion,
                       double frame_ms) {
        if (snapshot.sim_time_sec < last_sim_sec_) clear();
        last_sim_sec_ = snapshot.sim_time_sec;
        if (last_ms_ >= 0.0 && frame_ms - last_ms_ < 1000.0) return {};
        if (snapshot.track_count == 0 && previous_.empty()) return {};

        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::fixed << std::setprecision(1) << "T+" << snapshot.sim_time_sec
            << " frame=" << snapshot_frame_key(snapshot)
            << " tracks=" << snapshot.track_count << "/" << snapshot.total_visible_tracks;
        std::map<uint64_t, Sample> next;
        if (snapshot.truncated()) next = previous_;
        for (size_t i = 0; i < snapshot.track_count && i < snapshot.tracks.size(); ++i) {
            const auto& t = snapshot.tracks[i];
            if (t.is_missile || t.solution == ContactSolution::Exact) continue;
            out << " | #" << t.id << " " << snapshot_solution_name(t.solution)
                << " LOB=" << static_cast<unsigned>(t.esm_live_bearing_count)
                << "/" << static_cast<unsigned>(t.esm_bearing_count);
            if (!is_positional_display_solution(t.solution)) {
                out << " pos=unavailable";
                next.erase(t.id);
                continue;
            }
            const auto rendered = motion.position(t, frame_ms);
            out << std::setprecision(3)
                << " rx=(" << t.x_nm << "," << t.y_nm << ")"
                << " plot=(" << rendered.x << "," << rendered.y << ")"
                << " display_gap=" << std::hypot(rendered.x - t.x_nm, rendered.y - t.y_nm);
            if (const auto old = previous_.find(t.id); old != previous_.end()) {
                out << " rx_step=" << std::hypot(t.x_nm - old->second.rx.x,
                                                t.y_nm - old->second.rx.y)
                    << " plot_step=" << std::hypot(rendered.x - old->second.plot.x,
                                                  rendered.y - old->second.plot.y);
            } else {
                out << " rx_step=unavailable plot_step=unavailable";
            }
            next[t.id] = {{t.x_nm, t.y_nm}, rendered};
        }
        previous_ = std::move(next);
        last_ms_ = frame_ms;
        return out.str();
    }
    void clear() {
        previous_.clear();
        last_ms_ = last_sim_sec_ = -1.0;
    }
private:
    struct Sample { DisplayMotion::Point rx, plot; };
    std::map<uint64_t, Sample> previous_;
    double last_ms_ = -1.0;
    double last_sim_sec_ = -1.0;
};
