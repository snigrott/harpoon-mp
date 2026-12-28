#pragma once
#include "protocol.hpp"
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

// Pure presentation rules, separate from the Qt paint path so tactical
// labels can be regression-tested without a graphical display.
enum class EsmPresentationState {
    None, BearingLive, BearingLost, FixLive, FixHeld
};

inline EsmPresentationState esm_presentation_state(const TrackState& track) {
    // PassiveFix is shared by sonar and ESM; the solution enum alone
    // cannot establish ESM provenance or live/held status.
    if (track.esm_bearing_count == 0) return EsmPresentationState::None;
    if (track.esm_live_bearing_count >= 2) return EsmPresentationState::FixLive;
    if (track.solution == ContactSolution::PassiveFix || track.esm_bearing_count >= 2)
        return EsmPresentationState::FixHeld;
    return track.esm_live_bearing_count == 1
        ? EsmPresentationState::BearingLive : EsmPresentationState::BearingLost;
}

inline const char* esm_presentation_suffix(EsmPresentationState state) {
    switch (state) {
    case EsmPresentationState::BearingLive: return " [ESM / BEARING]";
    case EsmPresentationState::BearingLost: return " [ESM LOST]";
    case EsmPresentationState::FixLive: return " [ESM FIX LIVE]";
    case EsmPresentationState::FixHeld: return " [ESM FIX HELD]";
    default: return "";
    }
}

// Mirror only the existing server quality precondition. This is not a
// promise of acceptance: the server still decides every submitted command.
inline bool contact_quality_allows_engagement(const TrackState* track) {
    return track && track->solution != ContactSolution::Exact &&
        !track->is_missile && (track->fcs_quality == FireControlQuality::Positional ||
                             track->fcs_quality == FireControlQuality::FireControl);
}
// Launching down a line of bearing needs only bearing quality, but only for
// weapons the server marks as capable of it.
// Guns, missiles and torpedoes the server reports as ready.
inline bool weapon_is_available(const WeaponState& weapon) {
    return (weapon.weapon_type == 1 || weapon.weapon_type == 2 || weapon.weapon_type == 4) &&
        weapon.ready && weapon.ammo > 0;
}
inline bool is_bearing_only_launch(const TrackState* track, const WeaponState* weapon) {
    return track && weapon && track->solution != ContactSolution::Exact && !track->is_missile &&
        track->fcs_quality == FireControlQuality::BearingOnly &&
        (weapon->weapon_type == 1 || weapon->weapon_type == 4) && weapon->bearing_only_launch == 1;
}
inline bool weapon_allows_engagement(const TrackState* track, const WeaponState* weapon) {
    return contact_quality_allows_engagement(track) || is_bearing_only_launch(track, weapon);
}
inline const char* contact_quality_name(FireControlQuality quality) {
    switch (quality) {
        case FireControlQuality::BearingOnly: return "BEARING ONLY";
        case FireControlQuality::Positional: return "POSITIONAL";
        case FireControlQuality::FireControl: return "FIRE CONTROL";
        default: return "NONE";
    }
}
inline const char* contact_quality_reason(const TrackState* track) {
    if (!track) return "Select a current contact";
    if (track->solution == ContactSolution::Exact || track->is_missile)
        return "Select an eligible non-friendly contact";
    if (!contact_quality_allows_engagement(track))
        return "Game track quality insufficient";
    return "Track quality condition met (server checks remaining conditions)";
}

// A plot position is not the server's engagement-quality assessment.
// Keep the second map label line available for motion/position information.
inline const char* map_track_quality_suffix(const TrackState& t, bool historical = false) {
    if (historical || t.solution == ContactSolution::Exact ||
        t.solution == ContactSolution::BearingOnly) return "";
    return contact_quality_allows_engagement(&t) ? "" : " [QUALITY LOW]";
}

// Positional presentation includes every positional solution published by
// the server. This helper does not decide track or engagement quality.
inline bool is_positional_display_solution(ContactSolution solution) {
    return solution == ContactSolution::Exact ||
           solution == ContactSolution::PassiveFix ||
           solution == ContactSolution::RadarTrack ||
           solution == ContactSolution::ActiveSonarEcho;
}

inline const char* passive_fix_display_label(const TrackState& track) {
    if (track.esm_bearing_count == 0) return "Fix";
    return track.esm_live_bearing_count >= 2 ? "Fix" : "Held fix";
}

// Local map preferences do not affect the selected solution or sensor records.
struct ContactDisplayOptions {
    bool uncertainty_areas = true;
    bool bearing_only_contacts = true;
    bool contributing_bearings = false;
    bool bearing_error_boundaries = false;
    bool course_vectors = true;
    bool historical_contacts = false;
    bool gunfire = true; // GR-073.
    bool full_labels = false; // Otherwise details show for the selected or pointed-at unit.
};

inline bool show_historical_contact(bool current, const ContactDisplayOptions& options = {}) {
    return !current && options.historical_contacts;
}

// A bearing-only contact from any other sensor has one line of bearing and no
// ESM provenance.
inline bool has_non_esm_bearing(const TrackState& track) {
    return track.solution == ContactSolution::BearingOnly && track.esm_bearing_count == 0;
}

// The default map draws only geometry needed to represent the selected solution.
inline bool show_esm_geometry(const TrackState& track, const ContactDisplayOptions& options = {}) {
    return (track.solution == ContactSolution::BearingOnly && options.bearing_only_contacts) ||
           (track.solution == ContactSolution::PassiveFix && options.contributing_bearings);
}
inline bool show_bearing_error_boundaries(const TrackState& track, const ContactDisplayOptions& options = {}) {
    return options.bearing_error_boundaries && show_esm_geometry(track, options);
}
inline bool show_course_vector(const TrackState& track, const ContactDisplayOptions& options = {}) {
    return options.course_vectors && track.solution != ContactSolution::BearingOnly &&
        track.motion_known && track.speed_kts > 0.01f;
}
inline const char* map_esm_suffix(const TrackState& track) {
    return (track.solution == ContactSolution::BearingOnly || track.solution == ContactSolution::PassiveFix)
        ? esm_presentation_suffix(esm_presentation_state(track)) : "";
}
inline bool radar_position_stale(const TrackState& track) {
    // Match the existing 60 s radar continuity/aging threshold. No live
    // status is inferred from emitter state or from between-scan snapshots.
    return track.solution == ContactSolution::RadarTrack && track.solution_age_sec > 60.0f;
}
// GOBLIN is the observer-side designator for a subsurface contact. Keep
// that domain when rendering the designation, even if a stale/partial
// classification field on the snapshot disagrees.
inline PlatformDomain map_contact_domain(const TrackState& track) {
    const std::string label(track.label);
    if (label.rfind("GOBLIN", 0) == 0) return PlatformDomain::Subsurface;
    if (track.is_submarine) return PlatformDomain::Subsurface;
    if (track.is_aircraft) return PlatformDomain::Air;
    return track.platform_domain;
}

// Affiliation is expressed by the symbol and color, not a redundant suffix.
inline std::string map_contact_name(const TrackState& track, bool historical = false) {
    std::string name(track.label);
    if (historical) name += "  [CONTACT LOST]";
    else if (radar_position_stale(track)) name += "  [RADAR STALE]";
    name += map_esm_suffix(track);
    return name;
}

// Short label for a unit that is neither selected nor under the pointer. A
// position that is no longer being updated is still marked.
inline std::string map_contact_short_name(const TrackState& track, bool historical = false) {
    std::string name(track.label);
    if (historical) return name + " (lost)";
    const auto esm = esm_presentation_state(track);
    if (radar_position_stale(track)) name += " (stale)";
    else if (track.solution == ContactSolution::PassiveFix && esm == EsmPresentationState::FixHeld) name += " (held)";
    else if (track.solution == ContactSolution::BearingOnly && esm == EsmPresentationState::BearingLost) name += " (held)";
    return name;
}

// GR-018: height or depth beside the name, as the side knows it: its own units, and
// contacts whose height was measured. Empty for ships and when it is not known.
// Aircraft and missiles in feet, submarines in metres, as in the orders panel.
inline std::string map_level_text(const TrackState& track) {
    if (!track.elevation_known || track.solution == ContactSolution::BearingOnly || track.is_base) return {};
    const bool under = map_contact_domain(track) == PlatformDomain::Subsurface || (track.is_missile && track.elevation_m < 0.0f);
    std::string text;
    if (under) {
        const long depth = std::lround(-track.elevation_m);
        text = depth <= 0 ? "surfaced" : std::to_string(depth) + " m deep";
    } else {
        const bool air = track.is_missile || map_contact_domain(track) == PlatformDomain::Air;
        if (!air) return {};
        const double feet = std::max(0.0, track.elevation_m / 0.3048), step = feet < 1000.0 ? 10.0 : 100.0;
        text = std::to_string(std::lround(feet / step) * static_cast<long>(step));
        if (text.size() > 3) text.insert(text.size() - 3, ",");
        text += " ft";
    }
    if (track.vertical_rate_mps > 0.3f) text += " \xE2\x86\x91";      // Going up.
    else if (track.vertical_rate_mps < -0.3f) text += " \xE2\x86\x93"; // Going down.
    return text;
}

// Format only the already displayed game's circle radius, in nautical miles.
inline std::string map_range_ring_label(const char* category, double range_nm) {
    if (!std::isfinite(range_nm) || range_nm <= 0.0) return {};
    std::ostringstream value;
    value.imbue(std::locale::classic());
    value << std::fixed << std::setprecision(1) << range_nm;
    std::string distance = value.str();
    if (distance.size() >= 2 && distance.substr(distance.size() - 2) == ".0")
        distance.resize(distance.size() - 2);
    if (distance == "0") distance = "<0.1";
    return std::string(category) + " " + distance + " nm";
}

inline bool show_position_uncertainty(const TrackState& track, bool historical = false,
                                     const ContactDisplayOptions& options = {}) {
    return options.uncertainty_areas && track.uncertainty_major_nm > 0.0f && track.uncertainty_minor_nm > 0.0f &&
        (track.solution == ContactSolution::PassiveFix ||
         track.solution == ContactSolution::ActiveSonarEcho ||
         (track.solution == ContactSolution::RadarTrack &&
          (historical || radar_position_stale(track))));
}
inline const char* esm_inspector_status(EsmPresentationState state) {
    switch (state) {
    case EsmPresentationState::BearingLive: return "LIVE BEARING";
    case EsmPresentationState::BearingLost: return "BEARING LOST";
    case EsmPresentationState::FixLive: return "LIVE PASSIVE FIX";
    case EsmPresentationState::FixHeld: return "HELD PASSIVE FIX";
    default: return "NONE";
    }
}

// Treat the symbol and each independently visible bearing as separate
// presentation elements. A bearing placeholder is not a positional symbol.
inline bool contact_visible(const TrackState& track, bool symbol_visible,
                            bool first_bearing_visible, bool second_bearing_visible,
                            const ContactDisplayOptions& options = {}) {
    return (track.solution != ContactSolution::BearingOnly && symbol_visible) ||
           (show_esm_geometry(track, options) &&
            (((track.esm_bearing_count >= 1 || has_non_esm_bearing(track)) && first_bearing_visible) ||
             (track.esm_bearing_count >= 2 && second_bearing_visible)));
}
