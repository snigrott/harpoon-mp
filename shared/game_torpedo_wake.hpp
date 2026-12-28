#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>

// GR-074: lookouts who see the track of an old torpedo. It warns the ship and makes no
// contact: nobody can follow the torpedo, or fire at it. House rule, all figures PROVISIONAL.
namespace game_torpedo_wake {

enum class Wake : uint8_t { None = 0, Faint = 1, Visible = 2 }; // Faint: driven by oxygen.

inline Wake parse(const std::string& text) {
    if (text == "none") return Wake::None;
    if (text == "faint") return Wake::Faint;
    if (text == "visible") return Wake::Visible;
    throw std::runtime_error("unknown torpedo wake " + text);
}

inline constexpr double CLEAR_NM = 2000.0 / 2025.4;  // In good visibility and a slight sea.
inline constexpr double FAINT_SHARE = 0.25;
inline constexpr double GOOD_VISIBILITY = 60.0;      // Percent; more does not help.
inline constexpr double BEARING_ERROR_DEG = 5.0;
inline constexpr double WARNED_SEC = 10.0;           // How long one look at it lasts.
inline constexpr double EVADE_SEC = 45.0;            // How long a ship keeps out of the way after the last look.

// The farthest that a lookout sees it.
inline double range_nm(Wake wake, double visibility_percent, int sea_state) {
    if (wake == Wake::None) return 0.0;
    const double sea = sea_state <= 2 ? 1.0 : sea_state == 3 ? 0.75 : sea_state == 4 ? 0.5 : sea_state == 5 ? 0.25 : 0.0;
    return CLEAR_NM * (wake == Wake::Faint ? FAINT_SHARE : 1.0) * sea * std::clamp(visibility_percent / GOOD_VISIBILITY, 0.0, 1.0);
}
// Lookouts do not always notice it at once. roll: 0 to 1, one for each ship and spread.
inline double noticed_at_nm(double farthest_nm, double roll) { return farthest_nm * (0.5 + 0.5 * roll); }

// Turning parallel to the tracks, towards or away, whichever is nearer. A ship shows her narrow end.
inline double comb(double heading_deg, double track_deg) {
    const double away = std::fmod(track_deg + 360.0, 360.0), towards = std::fmod(track_deg + 180.0, 360.0);
    return std::abs(std::remainder(away - heading_deg, 360.0)) <= std::abs(std::remainder(towards - heading_deg, 360.0)) ? away : towards;
}

} // namespace game_torpedo_wake
