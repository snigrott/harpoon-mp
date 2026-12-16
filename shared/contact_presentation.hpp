#pragma once
#include "protocol.hpp"

// Pure presentation rules, separate from the Qt paint path so tactical
// labels can be regression-tested without a graphical display.
enum class EsmPresentationState {
    None, BearingLive, BearingLost, FixLive, FixHeld
};

inline EsmPresentationState esm_presentation_state(const TrackState& track) {
    if (track.esm_bearing_count == 0) return EsmPresentationState::None;
    if (track.esm_live_bearing_count >= 2) return EsmPresentationState::FixLive;
    if (track.esm_bearing_count >= 2) return EsmPresentationState::FixHeld;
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
