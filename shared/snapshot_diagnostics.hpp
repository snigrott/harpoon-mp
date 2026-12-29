#pragma once
#include "protocol.hpp"
#include "contact_presentation.hpp"
#include "range_presentation.hpp"
#include <iomanip>
#include <sstream>
#include <string>
#include <locale>

// Side-safe diagnostic output uses the same published data on both ends;
// never look up true target names or positions for foreign contacts.
inline const char* snapshot_solution_name(ContactSolution solution) {
    switch (solution) {
        case ContactSolution::Exact: return "OWN";
        case ContactSolution::BearingOnly: return "LOB";
        case ContactSolution::PassiveFix: return "FIX";
        case ContactSolution::RadarTrack: return "RADAR";
        case ContactSolution::ActiveSonarEcho: return "SONAR";
    }
    return "UNKNOWN";
}

// Use the same simulation-frame key on TX, RX and paint diagnostics.
// The side and public track handle complete the correlation key.
inline std::string snapshot_frame_key(const SnapshotPacket& snapshot) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(6) << snapshot.sim_time_sec;
    return out.str();
}

inline std::string snapshot_picture_summary(const SnapshotPacket& snapshot) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "tracks=" << snapshot.track_count << "/" << snapshot.total_visible_tracks;
    for (size_t i = 0; i < snapshot.track_count && i < snapshot.tracks.size(); ++i) {
        const auto& t = snapshot.tracks[i];
        out << " | " << std::string(t.label, std::find(t.label, t.label + sizeof t.label, '\0'))
            << " #" << t.id << " " << snapshot_solution_name(t.solution)
            << " Q=" << contact_quality_name(t.fcs_quality)
            << " LOB=" << static_cast<unsigned>(t.esm_live_bearing_count)
            << "/" << static_cast<unsigned>(t.esm_bearing_count);
        // A bearing-only placeholder is not a published position.
        if (!t.is_missile && is_positional_display_solution(t.solution)) {
            out << std::fixed << std::setprecision(3)
                << " pos=(" << t.x_nm << "," << t.y_nm << ")";
        } else if (!t.is_missile) {
            out << " pos=unavailable";
        }
        if (!t.is_missile && t.solution != ContactSolution::Exact) {
            out << std::fixed << std::setprecision(2)
                << " solution_age=" << t.solution_age_sec << "s";
        }
        if (t.is_missile && t.solution == ContactSolution::Exact) {
            out << std::fixed << std::setprecision(2)
                << " pos=(" << t.x_nm << "," << t.y_nm << ")"
                << std::setprecision(1) << " speed=" << t.speed_kts << "kt";
            if (std::isfinite(t.missile_estimated_impact_sec) &&
                t.missile_estimated_impact_sec >= 0.0f)
                out << " impact=" << t.missile_estimated_impact_sec << "s";
            else
                out << " impact=unknown";
            if (t.seeker != SeekerState::Silent)
                out << " seeker=" << (t.seeker == SeekerState::Locked ? "LOCKED" : "SEARCHING") << " arc=" << t.seeker_half_deg << "deg/" << t.seeker_nm << "nm";
        }
        if (t.solution == ContactSolution::Exact) {
            // Some friendly/legacy snapshots legitimately have no displayable
            // sensor or weapon ranges. Never index the range list until its
            // contents have been checked: this diagnostic runs on every
            // connected client's snapshot and must not take down the server.
            const auto rings = selected_range_rings(t);
            const auto radar = std::find_if(rings.begin(), rings.end(),
                [](const RangeRing& ring) { return ring.kind == RangeRingKind::Radar; });
            if (radar != rings.end())
                out << " radar=" << ring_state_name(radar->state);
            else
                out << " radar=unavailable";
        }
    }
    return out.str();
}

// Log at most once a second even when a contact alternates state every tick;
// periodically repeat an unchanged picture to establish end-to-end continuity.
class SnapshotDiagnosticSampler {
public:
    std::string sample(const SnapshotPacket& snapshot) {
        const double now = snapshot.sim_time_sec;
        if (now < last_time_) clear();
        if (last_time_ >= 0.0 && now - last_time_ < 1.0) return {};
        const auto summary = snapshot_picture_summary(snapshot);
        if (last_time_ >= 0.0 && summary == last_summary_ && now - last_time_ < 15.0)
            return {};
        last_time_ = now;
        last_summary_ = summary;
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::fixed << std::setprecision(1) << "T+" << now
            << " frame=" << snapshot_frame_key(snapshot) << " " << summary;
        return out.str();
    }
    void clear() { last_time_ = -1.0; last_summary_.clear(); }
private:
    double last_time_ = -1.0;
    std::string last_summary_;
};
