#pragma once
#include "protocol.hpp"
#include <algorithm>
#include <map>

// Render-only interpolation. Never feeds displayed coordinates back into
// network commands, sensor evidence, track state or game eligibility.
class DisplayMotion {
public:
    struct Point { double x = 0.0, y = 0.0; };
    void update(const SnapshotPacket& snapshot, double now_ms) {
        if (snapshot.sim_time_sec < last_sim_sec_) states_.clear();
        const double own_ms = std::clamp((snapshot.sim_time_sec - last_sim_sec_) * 1000.0, 1.0, 250.0);
        std::map<uint64_t, Segment> next;
        for (size_t i = 0; i < snapshot.track_count; ++i) {
            const auto& t = snapshot.tracks[i];
            if (t.solution == ContactSolution::BearingOnly) continue;
            const Point target{t.x_nm, t.y_nm};
            const auto it = states_.find(t.id);
            if (it == states_.end() || (it->second.own != (t.solution == ContactSolution::Exact))) {
                next.emplace(t.id, Segment{target, target, now_ms, 1.0, t.solution == ContactSolution::Exact});
            } else if (it->second.to.x == target.x && it->second.to.y == target.y) {
                next.emplace(t.id, it->second); // identical reports never restart an animation
            } else {
                const bool own = t.solution == ContactSolution::Exact;
                next.emplace(t.id, Segment{sample(it->second, now_ms), target, now_ms,
                                           own ? own_ms : 800.0, own});
            }
        }
        states_ = std::move(next);
        last_sim_sec_ = snapshot.sim_time_sec;
    }
    Point position(const TrackState& track, double now_ms) const {
        const auto it = states_.find(track.id);
        if (track.solution == ContactSolution::BearingOnly || it == states_.end())
            return {track.x_nm, track.y_nm};
        return sample(it->second, now_ms);
    }
private:
    struct Segment {
        Point from, to;
        double start_ms, duration_ms;
        bool own;
    };
    static Point sample(const Segment& s, double now_ms) {
        const double alpha = std::clamp((now_ms - s.start_ms) / s.duration_ms, 0.0, 1.0);
        return {s.from.x + (s.to.x - s.from.x) * alpha,
                s.from.y + (s.to.y - s.from.y) * alpha};
    }
    std::map<uint64_t, Segment> states_;
    double last_sim_sec_ = -1.0;
};
