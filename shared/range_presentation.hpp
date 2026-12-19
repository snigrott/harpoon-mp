#pragma once
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

// Display-only adapter for existing snapshot fields. It supplies no new
// game data and is never consulted by the simulation or order processing.
enum class RangeRingKind { Radar, Sonar, Gun, WeaponLimit };
enum class RangeRingState { Available, Unavailable, Inactive, Hidden };
struct RangeDisplayOptions {
    bool radar = true;
    bool sonar = true;
    bool gun = true;
    bool weapon_limit = true;
};
struct RangeRing {
    RangeRingKind kind;
    const char* label;
    double radius_nm;
    RangeRingState state;
};

inline bool valid_ring_radius(double radius) {
    return std::isfinite(radius) && radius > 0.0;
}

// Exact tracks have already passed the joined-side snapshot guard.
inline bool own_range_ring_eligible(const TrackState& t, bool historical = false) {
    return t.solution == ContactSolution::Exact && !t.is_missile && !historical;
}

inline std::array<RangeRing, 4> selected_range_rings(
        const TrackState& t, const RangeDisplayOptions& options = {}) {
    const bool own = own_range_ring_eligible(t);
    auto state = [&](double radius, bool enabled, bool active = true) {
        if (!own || !valid_ring_radius(radius)) return RangeRingState::Unavailable;
        if (!enabled) return RangeRingState::Hidden;
        if (!active) return RangeRingState::Inactive;
        return RangeRingState::Available;
    };
    const double radar = t.surface_radar_range_nm[1];
    const double sonar = t.active_sonar_range_nm;
    const double gun = t.gun_range_nm;
    // Retain the existing doctrine-scaled illustrative radius; the display
    // option is independent of automatic release permission.
    const double limit = t.weapon_range_nm * (t.offense.max_range_pct / 100.0);
    return {{
        {RangeRingKind::Radar, "RADAR (MED)", own ? radar : 0.0,
            state(radar, options.radar, t.radar_active && !t.radar_damaged)},
        {RangeRingKind::Sonar, "SONAR", own ? sonar : 0.0, state(sonar, options.sonar)},
        {RangeRingKind::Gun, "GUN", own ? gun : 0.0, state(gun, options.gun)},
        {RangeRingKind::WeaponLimit, "WEAPON LIMIT", own ? limit : 0.0,
            state(limit, options.weapon_limit)}
    }};
}

// Test the circle circumference, not its bounding box: an enclosing circle
// can have all of its outline off-screen while its center is visible.
inline bool ring_intersects_viewport(double cx, double cy, double r,
        double left, double top, double right, double bottom) {
    if (!valid_ring_radius(r) || !std::isfinite(cx) || !std::isfinite(cy) ||
        !(left <= right && top <= bottom)) return false;
    const double min_distance = std::hypot(cx - std::clamp(cx, left, right),
                                           cy - std::clamp(cy, top, bottom));
    const double max_distance = std::hypot(std::max(std::abs(cx-left), std::abs(cx-right)),
                                           std::max(std::abs(cy-top), std::abs(cy-bottom)));
    return min_distance <= r && r <= max_distance;
}

inline const char* ring_state_name(RangeRingState state) {
    switch (state) {
        case RangeRingState::Available: return "available";
        case RangeRingState::Unavailable: return "no data";
        case RangeRingState::Inactive: return "inactive";
        case RangeRingState::Hidden: return "hidden";
    }
    return "unknown";
}

inline std::string unavailable_range_categories(const TrackState& t) {
    if (t.solution != ContactSolution::Exact || t.is_missile) return {};
    std::string result;
    for (const auto& ring : selected_range_rings(t)) {
        if (ring.state != RangeRingState::Unavailable) continue;
        if (!result.empty()) result += ", ";
        result += ring.label;
    }
    return result;
}
