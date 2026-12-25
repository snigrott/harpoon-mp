#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>

// GR-017 stage 2: effects of target height on radar. Values are from Harpoon V
// 5.2.4 and 5.2.9 unless marked provisional.
namespace game_radar_altitude {

inline constexpr double SURFACE_SEARCH_VERY_LOW_SCALE = 0.1;
inline constexpr int MAX_MAST_DETECTION_SEA_STATE = 4;

// "Radar Clutter Values", column for air-search radars.
inline int sea_clutter(int sea_state) {
    constexpr std::array<int, 10> values{0, 0, 3, 5, 7, 9, 12, 15, 18, 21};
    return values[static_cast<size_t>(std::clamp(sea_state, 0, 9))];
}

inline int clutter_resistance(int generation) {
    constexpr std::array<int, 6> values{2, 5, 8, 12, 15, 18};
    return values[static_cast<size_t>(std::clamp(generation, 1, 6) - 1)];
}

// "Clutter Effects on Range".
inline double clutter_range_factor(int net_clutter) {
    constexpr std::array<double, 21> values{1.0, 0.85, 0.70, 0.60, 0.50, 0.40, 0.35, 0.30, 0.25,
        0.20, 0.20, 0.15, 0.15, 0.10, 0.10, 0.05, 0.05, 0.03, 0.03, 0.01, 0.01};
    if (net_clutter <= 0) return 1.0;
    return net_clutter < static_cast<int>(values.size()) ? values[static_cast<size_t>(net_clutter)] : 0.0;
}

// Shipboard air-search beams point upward, so a sea-skimmer suffers double clutter.
inline double very_low_air_search_factor(int sea_state, int generation, bool airborne_radar) {
    return clutter_range_factor(sea_clutter(sea_state) * (airborne_radar ? 1 : 2) -
        clutter_resistance(generation));
}

// Provisional: the rules do not date the generations, but call the 1953 SPS-10
// second generation. Catalogue text such as "Early 1960s" is mapped by decade.
inline int generation_from_text(const std::string& text) {
    for (size_t i = 0; i + 4 <= text.size(); ++i) {
        if (text.compare(i, 2, "19") != 0 && text.compare(i, 2, "20") != 0) continue;
        const int year = std::atoi(text.substr(i, 4).c_str());
        if (year < 1900) continue;
        return year < 1950 ? 1 : year < 1970 ? 2 : year < 1980 ? 3 : year < 1990 ? 4 : year < 2000 ? 5 : 6;
    }
    return 3;
}

inline double slant_range_nm(double ground_range_nm, double height_difference_m) {
    return std::hypot(ground_range_nm, height_difference_m / 1852.0);
}

// Provisional: a 3D radar measures elevation to about 0.3 degrees at worst.
inline double height_error_limit_m(double range_nm) {
    return std::max(50.0, range_nm * 1852.0 * 0.0052);
}

} // namespace game_radar_altitude
