#pragma once
#include "geo.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <map>
#include <tuple>

// Render-only interpolation. Never feeds displayed coordinates back into
// network commands, sensor evidence, track state or game eligibility.
class DisplayMotion {
public:
    struct Point { double x = 0.0, y = 0.0; }; // Longitude and latitude.
    void update(const SnapshotPacket& snapshot, double now_ms) {
        if (snapshot.sim_time_sec < last_sim_sec_) states_.clear();
        const double own_ms = std::clamp((snapshot.sim_time_sec - last_sim_sec_) * 1000.0, 1.0, 250.0);
        // A truncated snapshot does not establish that an omitted contact is lost.
        std::map<uint64_t, Segment> next;
        if (snapshot.truncated()) next = states_;
        for (size_t i = 0; i < snapshot.track_count && i < snapshot.tracks.size(); ++i) {
            const auto& t = snapshot.tracks[i];
            if (t.solution == ContactSolution::BearingOnly) {
                next.erase(t.id); // a reported bearing is not a position
                continue;
            }
            const Point target{t.lon, t.lat};
            const auto it = states_.find(t.id);
            if (it == states_.end() || (it->second.own != (t.solution == ContactSolution::Exact))) {
                next.insert_or_assign(t.id, Segment{target, target, now_ms, 1.0, t.solution == ContactSolution::Exact});
            } else if (it->second.to.x == target.x && it->second.to.y == target.y) {
                next.insert_or_assign(t.id, it->second); // identical reports never restart an animation
            } else {
                const bool own = t.solution == ContactSolution::Exact;
                next.insert_or_assign(t.id, Segment{sample(it->second, now_ms), target, now_ms,
                                           own ? own_ms : 800.0, own});
            }
        }
        states_ = std::move(next);
        last_sim_sec_ = snapshot.sim_time_sec;
    }
    Point position(const TrackState& track, double now_ms) const {
        const auto it = states_.find(track.id);
        if (track.solution == ContactSolution::BearingOnly || it == states_.end())
            return {track.lon, track.lat};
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
        return {globe::wrapped(s.from.x + globe::wrapped(s.to.x - s.from.x) * alpha), // Short ways, across 180 degrees too.
                s.from.y + (s.to.y - s.from.y) * alpha};
    }
    std::map<uint64_t, Segment> states_;
    double last_sim_sec_ = -1.0;
};

// Draw-only transitions keyed by the observer/receiver that generated a
// bearing. A source switch is not an angular motion and never interpolates
// across two different observers or from a held to a fresh bearing.
class DisplayBearingMotion {
public:
    struct Bearing { double x, y, degrees; };
    static Bearing raw(const TrackState& t, unsigned slot) {
        return slot == 0 ? Bearing{t.bearing_origin_lon, t.bearing_origin_lat, t.bearing_deg}
            : Bearing{t.esm_bearing2_origin_lon, t.esm_bearing2_origin_lat, t.esm_bearing2_deg};
    }
    void update(const SnapshotPacket& snapshot, double now_ms) {
        if (snapshot.sim_time_sec < last_sim_sec_) states_.clear();
        std::map<Key, Segment> next;
        for (size_t i = 0; i < snapshot.track_count; ++i) {
            const auto& t = snapshot.tracks[i];
            for (unsigned slot = 0; slot < std::min<unsigned>(2, t.esm_bearing_count); ++slot) {
                const auto key = source(t, slot);
                if (std::get<1>(key) == 0) continue; // Unknown provenance: use raw line.
                const auto target = raw(t, slot);
                const bool live = slot < t.esm_live_bearing_count;
                const auto old = states_.find(key);
                if (old == states_.end() || old->second.live != live || !live)
                    next.emplace(key, Segment{target, target, now_ms, live});
                else if (same(old->second.to, target))
                    next.emplace(key, old->second);
                else
                    next.emplace(key, Segment{sample(old->second, now_ms), target, now_ms, live});
            }
        }
        states_ = std::move(next);
        last_sim_sec_ = snapshot.sim_time_sec;
    }
    Bearing position(const TrackState& t, unsigned slot, double now_ms) const {
        const auto found = states_.find(source(t, slot));
        if (found == states_.end()) return raw(t, slot);
        return sample(found->second, now_ms);
    }
private:
    using Key = std::tuple<uint64_t, uint32_t, int32_t>;
    struct Segment { Bearing from, to; double start_ms; bool live; };
    static Key source(const TrackState& t, unsigned slot) {
        return slot == 0 ? Key{t.id, t.esm_observer1_id, t.esm_receiver1_id}
            : Key{t.id, t.esm_observer2_id, t.esm_receiver2_id};
    }
    static bool same(Bearing a, Bearing b) {
        return a.x == b.x && a.y == b.y && a.degrees == b.degrees;
    }
    static Bearing sample(const Segment& s, double now_ms) {
        const double u = std::clamp((now_ms - s.start_ms) / 800.0, 0.0, 1.0);
        const double angle = s.from.degrees + std::remainder(s.to.degrees - s.from.degrees, 360.0) * u;
        return {globe::wrapped(s.from.x + globe::wrapped(s.to.x-s.from.x)*u), s.from.y + (s.to.y-s.from.y)*u,
                std::fmod(angle+360.0, 360.0)};
    }
    std::map<Key, Segment> states_;
    double last_sim_sec_ = -1.0;
};
