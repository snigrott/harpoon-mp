#pragma once
#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// Display-only adapter for ranges carried by each fitted sensor. It supplies
// no new game data and is never consulted by simulation or order processing.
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
    std::string label;
    double radius_nm;
    RangeRingState state;
};

inline bool range_ring_should_draw(const RangeRing& ring) {
    if (ring.state == RangeRingState::Available) return true;
    // Silent radar does not have a current detection envelope. Retain the
    // inactive state for the status strip, but never paint its circle.
    return ring.state == RangeRingState::Inactive && ring.kind != RangeRingKind::Radar;
}

inline bool valid_ring_radius(double radius) {
    return std::isfinite(radius) && radius > 0.0;
}

// Exact tracks have already passed the joined-side snapshot guard.
inline bool own_range_ring_eligible(const TrackState& t, bool historical = false) {
    return t.solution == ContactSolution::Exact && !t.is_missile && !historical;
}

inline std::vector<RangeRing> selected_range_rings(
        const TrackState& t, const RangeDisplayOptions& options = {}) {
    std::vector<RangeRing> rings;
    const bool own = own_range_ring_eligible(t);
    if (!own) return rings;

    auto state = [&](double radius, bool enabled, bool requires_emission, bool emitting) {
        if (!valid_ring_radius(radius)) return RangeRingState::Unavailable;
        if (!enabled) return RangeRingState::Hidden;
        if (requires_emission && !emitting) return RangeRingState::Inactive;
        return RangeRingState::Available;
    };

    // A separate status is retained for every radar and sonar entry in the
    // platform's sensor fit. The renderer omits inactive radar envelopes:
    // nominal radar reach is not a current detection envelope under passive EMCON.
    for (size_t i = 0; i < t.sensor_count && i < MAX_TRACK_SENSORS; ++i) {
        const auto& sensor = t.sensors[i];
        if (sensor.family != SensorFamily::Radar && sensor.family != SensorFamily::Sonar)
            continue;
        const bool radar = sensor.family == SensorFamily::Radar;
        // Passive sonar has no meaningful fixed circular detection radius.
        // Keep passive bearings/contacts in the tactical picture, but omit
        // the passive sensor's nominal range from the range-ring overlay.
        if (!radar && sensor.range_requires_emission == 0)
            continue;
        const double radius = sensor.range_nm;
        const std::string name = sensor.name[0] ? sensor.name : (radar ? "Radar" : "Sonar");
        const std::string label = std::string(radar ? "RADAR: " : "SONAR: ") + name;
        rings.push_back({radar ? RangeRingKind::Radar : RangeRingKind::Sonar, label, radius,
            state(radius, radar ? options.radar : options.sonar,
                  sensor.range_requires_emission != 0, sensor.emitting != 0)});
    }

    const double gun = t.gun_range_nm;
    // Retain the existing doctrine-scaled illustrative radius; the display
    // option is independent of automatic release permission.
    const double limit = t.weapon_range_nm * (t.offense.max_range_pct / 100.0);
    rings.push_back({RangeRingKind::Gun, "GUN", gun, state(gun, options.gun, false, true)});
    rings.push_back({RangeRingKind::WeaponLimit, "WEAPON LIMIT", limit,
        state(limit, options.weapon_limit, false, true)});
    return rings;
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
