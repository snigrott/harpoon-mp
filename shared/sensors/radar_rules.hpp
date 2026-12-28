#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string>

// GR-018 stage 2: effects of target height on radar. Values are from Harpoon V
// 5.2.4 and 5.2.9 unless marked provisional.
namespace game_radar_altitude {

inline constexpr double SURFACE_SEARCH_VERY_LOW_SCALE = 0.1;
inline constexpr int MAX_MAST_DETECTION_SEA_STATE = 4;

inline constexpr double TACTICAL_TURN_SEC = 180.0;
inline constexpr double PERISCOPE_TURN_CHANCE = 0.25; // 5.2.1; inverse synthetic aperture radars 0.50.
inline constexpr double ISAR_PERISCOPE_TURN_CHANCE = 0.50;
inline constexpr double LOW_ALTITUDE_M = 500.0; // Land clutter reaches this high; the table height for Low.
inline constexpr double SAM_WITHOUT_HEIGHT_RADAR_NM = 15.0; // 5.2.4

// Chance for one scan that gives the stated chance over a whole Tactical Turn.
inline double per_scan_chance(double turn_chance, double scan_interval_sec) {
    return 1.0 - std::pow(1.0 - turn_chance,
        std::clamp(scan_interval_sec / TACTICAL_TURN_SEC, 0.0, 1.0));
}

// "Radar Clutter Values", column for shipboard surface-search and navigation radars.
inline int surface_search_sea_clutter(int sea_state) {
    constexpr std::array<int, 10> values{0, 0, 1, 2, 4, 6, 8, 12, 15, 18};
    return values[static_cast<size_t>(std::clamp(sea_state, 0, 9))];
}

inline int rain_clutter(const std::string& rain) {
    return rain == "light" ? 2 : rain == "moderate" ? 5 : rain == "heavy" ? 8 : rain == "torrential" ? 11 : 0;
}

// Clutter from land near the target's bearing, for shipboard surface-search
// radars; every other radar suffers 3 more.
inline int land_clutter(const std::string& land) {
    if (land == "flat") return 3;
    if (land == "light_woods") return 6;
    if (land == "heavy_woods") return 9;
    if (land == "hills") return 12;
    if (land == "mountains") return 14;
    throw std::runtime_error("unknown land_clutter: " + land);
}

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

// 5.2.9.4: only the strongest source counts.
inline double clutter_factor(int sea, int rain, int land, int generation) {
    return clutter_range_factor(std::max({sea, rain, land}) - clutter_resistance(generation));
}

// Shipboard air-search beams point upward, so a sea-skimmer suffers double clutter.
inline double very_low_air_search_factor(int sea_state, int generation, bool airborne_radar) {
    return clutter_range_factor(sea_clutter(sea_state) * (airborne_radar ? 1 : 2) -
        clutter_resistance(generation));
}

// 5.2.9.5: ducted line of sight in nm, by antenna height. Table nodes are the
// periscope, very small, small, medium and large size classes.
enum class RadarDuct { None, Evaporative, Surface };
inline constexpr double VERY_LOW_DUCT_M = 40.0, SMALL_DUCT_M = 20.0;
// The tables go by size class: A, B, C and D, then smaller.
inline double duct_antenna_m(char size_letter) {
    return size_letter <= 'A' ? 40.0 : size_letter == 'B' ? 30.0 : size_letter <= 'D' ? SMALL_DUCT_M : 10.0;
}
inline double ducted_line_of_sight_nm(RadarDuct duct, double observer_m, double target_m) {
    constexpr double nodes[]{1, 10, 20, 30, 40};
    constexpr double evaporative[5][5]{{8, 20, 25, 30, 35}, {22, 30, 40, 45, 50}, {30, 40, 50, 55, 60},
        {35, 45, 55, 60, 65}, {40, 50, 60, 65, 70}};
    constexpr double surface[5][5]{{17, 40, 55, 65, 75}, {45, 70, 85, 95, 105}, {65, 90, 100, 115, 120},
        {75, 100, 115, 125, 135}, {85, 110, 125, 135, 145}};
    if (duct == RadarDuct::None) return 0.0;
    // Very low flight has the same figures as a Large ship: use VERY_LOW_DUCT_M for it.
    const auto& table = duct == RadarDuct::Surface ? surface : evaporative;
    const auto place = [&](double height, int& cell) {
        height = std::clamp(height, 1.0, 40.0);
        cell = 0;
        while (cell < 3 && height > nodes[cell + 1]) ++cell;
        return (height - nodes[cell]) / (nodes[cell + 1] - nodes[cell]);
    };
    int row = 0, column = 0;
    const double u = place(observer_m, row), v = place(target_m, column);
    return (1 - u) * ((1 - v) * table[row][column] + v * table[row][column + 1]) +
        u * ((1 - v) * table[row + 1][column] + v * table[row + 1][column + 1]);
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
