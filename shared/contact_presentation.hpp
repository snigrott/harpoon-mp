#pragma once
#include "protocol.hpp"

// Pure presentation rules, separate from the Qt paint path so tactical
// labels can be regression-tested without a graphical display.
enum class EsmPresentationState {
    None, BearingLive, BearingLost, FixLive, FixHeld
};

inline EsmPresentationState esm_presentation_state(const TrackState& track) {
    if (track.esm_bearing_count == 0) return track.solution == ContactSolution::PassiveFix
        ? EsmPresentationState::FixHeld : EsmPresentationState::None;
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

// The map depicts the selected solution, not every contributing observation.
inline bool show_esm_geometry(const TrackState& track) {
    return track.solution == ContactSolution::BearingOnly ||
           track.solution == ContactSolution::PassiveFix;
}
inline const char* map_esm_suffix(const TrackState& track) {
    return show_esm_geometry(track) ? esm_presentation_suffix(esm_presentation_state(track)) : "";
}
inline bool radar_position_stale(const TrackState& track) {
    // Match the existing 60 s radar continuity/aging threshold. No live
    // status is inferred from emitter state or from between-scan snapshots.
    return track.solution == ContactSolution::RadarTrack && track.solution_age_sec > 60.0f;
}
inline bool show_position_uncertainty(const TrackState& track, bool historical = false) {
    return track.uncertainty_major_nm > 0.0f && track.uncertainty_minor_nm > 0.0f &&
        (track.solution == ContactSolution::PassiveFix ||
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
                            bool first_bearing_visible, bool second_bearing_visible) {
    return (track.solution != ContactSolution::BearingOnly && symbol_visible) ||
           (show_esm_geometry(track) &&
            ((track.esm_bearing_count >= 1 && first_bearing_visible) ||
             (track.esm_bearing_count >= 2 && second_bearing_visible)));
}
