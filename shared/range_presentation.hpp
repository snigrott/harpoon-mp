#pragma once
#include "geo.hpp"
#include "protocol.hpp"
#include "game_firing_arcs.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// Display-only adapter for the current ranges the server sends (GR-023). It supplies
// no new game data and is never consulted by simulation or order processing.
enum class RangeRingKind { Radar, Sonar, Gun, WeaponLimit };
enum class RangeRingState { Available, Unavailable, Inactive, Hidden };
struct RangeDisplayOptions {
    bool radar = true;
    bool sonar = true;
    bool gun = true;
    bool weapon_limit = true;
    bool all_units = false;    // Otherwise only the unit under command.
    bool every_sensor = false; // Otherwise one radar and one sonar.
    int selected_weapon = -1;  // Weapon id: show this weapon alone, for the unit under command.
    bool theoretical = false;  // God mode: also show catalogue ranges.
};
struct RangeRing {
    RangeRingKind kind = RangeRingKind::Radar;
    std::string label;
    double radius_nm = 0.0;
    RangeRingState state = RangeRingState::Unavailable;
    double nominal_nm = 0.0; // Catalogue range; truth view only.
    bool listening = false;
    RangeBasis basis = RangeBasis::None;
    uint16_t arc = game_firing_arcs::ALL; // GR-036: sectors from the bow; the rest of the circle is masked.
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

inline const char* weapon_limit_text(WeaponLimit limit) {
    switch (limit) {
        case WeaponLimit::FireControlRadar: return "needs fire-control radar";
        case WeaponLimit::HeightRadar: return "needs height-finding radar";
        case WeaponLimit::TooDeep: return "too deep to fire";
        case WeaponLimit::Submerged: return "cannot fire submerged";
        case WeaponLimit::TooHigh: return "too high to drop";
        case WeaponLimit::LaunchSpeed: return "fires only at 3 to 10 kt";
        case WeaponLimit::TooFast: return "too fast to drop";
        case WeaponLimit::Damaged: return "out of action";
        case WeaponLimit::None: break;
    }
    return "";
}

// GR-036: the turn that brings a weapon to bear on a contact; zero when it bears.
inline double turn_to_fire(const TrackState& own, const WeaponState& weapon, const TrackState& target) {
    if (weapon.weapon_type == 5 || weapon.weapon_type == 6 || target.id == own.id) return 0.0;
    const double bearing = target.solution == ContactSolution::BearingOnly ? target.bearing_deg
        : geo::bearing(own, target);
    return game_firing_arcs::turn_to_bear(weapon.arc, bearing - own.heading_deg);
}

// Everywhere that one of these weapons can reach that far.
inline uint16_t joint_arc(const TrackState& t, bool guns, double reach_nm) {
    uint16_t arc = 0;
    for (size_t i = 0; i < t.weapon_count && i < MAX_TRACK_WEAPONS; ++i) {
        const auto& w = t.weapons[i];
        if ((guns ? w.weapon_type == 2 : w.weapon_type == 1 && w.weapon_id <= 1) && w.ammo > 0 && w.reach_nm >= reach_nm - 0.05) arc |= w.arc;
    }
    return arc ? arc : game_firing_arcs::ALL;
}

// A weapon that is only held back keeps its ring, dimmed at full range with
// the reason. An empty or unusable one has none.
inline RangeRing weapon_ring(const WeaponState& w, const RangeDisplayOptions& options) {
    const bool gun = w.weapon_type == 2;
    RangeRing ring{gun ? RangeRingKind::Gun : RangeRingKind::WeaponLimit, w.name, w.reach_nm, RangeRingState::Available, w.range_nm};
    if (w.arc) ring.arc = w.arc;
    if (w.weapon_type == 5 || w.weapon_type == 6 || w.ammo == 0 || (w.reach_nm <= 0.0f && w.limit == WeaponLimit::None) ||
        !valid_ring_radius(w.range_nm)) ring.state = RangeRingState::Unavailable;
    else if (!(gun ? options.gun : options.weapon_limit)) ring.state = RangeRingState::Hidden;
    else if (w.reach_nm <= 0.0f) { ring.radius_nm = w.range_nm; ring.state = RangeRingState::Inactive; }
    // "AK-130 130mm/54 Twin HE Burst [..." loses its bracketed note.
    if (const auto note = ring.label.find_first_of("[("); note != std::string::npos && note > 1) ring.label.erase(note - 1);
    if (w.limit != WeaponLimit::None) ring.label += std::string(", ") + weapon_limit_text(w.limit) +
        (w.reach_nm > 0.0f ? " beyond" : ", range");
    return ring;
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
        // Listening range is measured against a stated typical contact (GR-023).
        // Intercept receivers and arrays that cannot hear now have none.
        const bool listening = !radar && sensor.range_requires_emission == 0;
        if (listening && !valid_ring_radius(sensor.range_nm) && !valid_ring_radius(sensor.nominal_range_nm))
            continue;
        const double radius = sensor.range_nm;
        const std::string name = sensor.name[0] ? sensor.name : (radar ? "Radar" : "Sonar");
        const std::string label = std::string(radar ? "RADAR: " : "SONAR: ") + name;
        rings.push_back({radar ? RangeRingKind::Radar : RangeRingKind::Sonar, label, radius,
            state(radius, radar ? options.radar : options.sonar,
                  sensor.range_requires_emission != 0, sensor.emitting != 0),
            sensor.nominal_range_nm, listening, sensor.range_basis});
    }

    if (options.selected_weapon >= 0) {
        for (size_t i = 0; i < t.weapon_count && i < MAX_TRACK_WEAPONS; ++i) {
            const auto& w = t.weapons[i];
            if (w.weapon_id != options.selected_weapon) continue;
            const auto ring = weapon_ring(w, options);
            rings.push_back(ring);
            // Doctrine may hold automatic fire to a shorter range.
            if (w.weapon_type == 1 && t.doctrine[DoctrineField::RangeSurface] < 100 && ring.state == RangeRingState::Available)
                rings.push_back({ring.kind, "Automatic fire", w.reach_nm * (t.doctrine[DoctrineField::RangeSurface] / 100.0), ring.state,
                    0.0, false, RangeBasis::None, ring.arc});
        }
        return rings;
    }

    const double gun = t.gun_range_nm;
    // Retain the existing doctrine-scaled illustrative radius; the display
    // option is independent of automatic release permission.
    const double limit = t.weapon_range_nm * (t.doctrine[DoctrineField::RangeSurface] / 100.0);
    // Without a selection: the main gun and the longest anti-ship missile.
    // One that is only held back stays visible, as above.
    const auto held_back = [&](int first, int last, double reach, RangeRing ring) {
        if (!valid_ring_radius(reach) && ring.state == RangeRingState::Unavailable)
            for (size_t i = 0; i < t.weapon_count && i < MAX_TRACK_WEAPONS; ++i) {
                const auto candidate = t.weapons[i].weapon_id >= first && t.weapons[i].weapon_id <= last
                    ? weapon_ring(t.weapons[i], options) : RangeRing{};
                if (candidate.state == RangeRingState::Inactive && candidate.radius_nm > ring.radius_nm) ring = candidate;
            }
        rings.push_back(ring);
    };
    held_back(2, 2, gun, {RangeRingKind::Gun, "GUN", gun, state(gun, options.gun, false, true), t.nominal_gun_range_nm,
        false, RangeBasis::None, joint_arc(t, true, gun)});
    held_back(0, 1, limit, {RangeRingKind::WeaponLimit, "WEAPON LIMIT", limit,
        state(limit, options.weapon_limit, false, true), t.nominal_weapon_range_nm,
        false, RangeBasis::None, joint_arc(t, false, t.weapon_range_nm)});
    return rings;
}

// "RADAR: AN/STIR (Modified SPG-60)" becomes "AN/STIR" beside its ring.
inline std::string short_ring_label(const RangeRing& ring) {
    if (ring.kind == RangeRingKind::Gun && ring.label == "GUN") return "Gun";
    if (ring.kind == RangeRingKind::WeaponLimit && ring.label == "WEAPON LIMIT") return "Weapon limit";
    if (ring.kind == RangeRingKind::Gun || ring.kind == RangeRingKind::WeaponLimit) return ring.label;
    std::string name = ring.label;
    if (const auto colon = name.find(": "); colon != std::string::npos) name.erase(0, colon + 2);
    if (const auto note = name.find(" ("); note != std::string::npos && note > 0) name.erase(note);
    if (ring.listening) name += " listening";
    switch (ring.basis) { // What the distance applies to.
        case RangeBasis::Ship: return name + " vs ship";
        case RangeBasis::Aircraft: return name + " vs aircraft";
        case RangeBasis::Submarine: return name + " vs submarine";
        case RangeBasis::None: break;
    }
    return name;
}

// The rings to paint on the map. A ship with six radars otherwise hides the
// picture under its own rings, so show one radar and one active sonar: the
// longest whose circle is mostly in view (a radius of visible_nm at most).
inline std::vector<RangeRing> map_range_rings(const TrackState& t, bool under_command,
        const RangeDisplayOptions& options = {}, double visible_nm = 1.0e9) {
    std::vector<RangeRing> shown;
    if (!under_command && !options.all_units) return shown;
    auto wanted = options;
    if (!under_command) wanted.selected_weapon = -1;
    const auto better = [&](const RangeRing& a, const RangeRing& b) {
        const bool liveA = a.state == RangeRingState::Available, liveB = b.state == RangeRingState::Available;
        if (liveA != liveB) return liveA; // A transmitting set before a silent one.
        const bool inA = a.radius_nm <= visible_nm, inB = b.radius_nm <= visible_nm;
        if (inA != inB) return inA;
        return inA ? a.radius_nm > b.radius_nm : a.radius_nm < b.radius_nm;
    };
    for (auto& ring : selected_range_rings(t, wanted)) {
        const bool theory = options.theoretical && ring.state != RangeRingState::Hidden && valid_ring_radius(ring.nominal_nm);
        if (!range_ring_should_draw(ring) && !theory) continue;
        ring.label = short_ring_label(ring);
        const auto same = std::find_if(shown.begin(), shown.end(),
            [&](const RangeRing& other) { return other.kind == ring.kind; });
        const bool weapon = ring.kind == RangeRingKind::Gun || ring.kind == RangeRingKind::WeaponLimit;
        if (options.every_sensor || weapon || same == shown.end()) shown.push_back(ring);
        else if (better(ring, *same)) *same = ring;
    }
    return shown;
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
        case RangeRingState::Unavailable: return "unavailable";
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
