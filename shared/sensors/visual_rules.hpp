#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// GR-021: visual detection, Harpoon V 2.1 and 5.8. The published tables are
// rounded products of a clear-weather range and the visibility percentage, so
// ranges are calculated continuously from the 100% row.
namespace game_visual {

inline constexpr double NM_PER_KYD = 914.4 / 1852.0;
inline constexpr int PERISCOPE = 6; // Size index after classes A to E and F/G.
inline constexpr double GOOD_VISIBILITY = 60.0;
inline constexpr double FLASH_SEC = 30.0; // Provisional: how long a launch or gun flash helps lookouts.

// Size classes by standard displacement: 0 is A, 4 is E, 5 is F or G.
inline int size_class(double displacement_t) {
    return displacement_t > 18000 ? 0 : displacement_t > 5500 ? 1 : displacement_t > 1500 ? 2 :
        displacement_t > 350 ? 3 : displacement_t > 100 ? 4 : 5;
}

// GR-024: the displacement that sets a hull's size. Ships count at standard
// displacement, submarines submerged, which the catalogue stores as full.
// Missing figures use the published conversions. Zero means unknown.
inline double size_displacement_t(double standard_t, double full_t, double empty_t, bool submarine) {
    if (submarine && full_t > 0.0) return full_t;
    return standard_t > 0.0 ? standard_t : full_t > 0.0 ? full_t * 0.85 : std::max(0.0, empty_t * 1.13);
}

template<size_t N>
double interpolate(const std::array<std::pair<double, double>, N>& points, double x) {
    if (x <= points.front().first) return points.front().second;
    for (size_t i = 1; i < N; ++i)
        if (x <= points[i].first)
            return points[i - 1].second + (points[i].second - points[i - 1].second) *
                (x - points[i - 1].first) / (points[i].first - points[i - 1].first);
    return points.back().second;
}

// Maximum sighting ranges in thousands of yards.
inline double surface_to_surface_kyd(int observer, int target, double visibility) {
    constexpr double clear[6][7]{ // Target row, observer column.
        {40, 38, 36, 32, 28, 26, 22}, {38, 36, 34, 30, 26, 24, 20}, {36, 34, 32, 28, 24, 22, 18},
        {32, 30, 28, 24, 20, 18, 14}, {29, 27, 25, 21, 17, 15, 11}, {27, 25, 23, 19, 15, 13, 9}};
    if (target == PERISCOPE) {
        constexpr std::array<std::pair<double, double>, 12> mast{{{2, .5}, {5, 1}, {10, 1}, {20, 1.5}, {30, 1.5},
            {40, 2}, {50, 2}, {60, 2.5}, {70, 3}, {80, 3}, {90, 3.5}, {100, 4}}};
        return std::max(0.5, interpolate(mast, visibility) * (observer == PERISCOPE ? 0.5 : 1.0));
    }
    return std::max(0.5, clear[target][observer] * visibility / 100.0);
}
inline double air_to_surface_kyd(int target, double visibility) {
    constexpr double clear[6]{52, 48, 44, 38, 30, 27};
    if (target == PERISCOPE) {
        constexpr std::array<std::pair<double, double>, 12> mast{{{2, .3}, {5, .5}, {10, 1}, {20, 1.5}, {30, 2},
            {40, 2.5}, {50, 3}, {60, 3.5}, {70, 4}, {80, 4.5}, {90, 5}, {100, 6}}};
        return interpolate(mast, visibility);
    }
    return std::max(0.5, clear[target] * visibility / 100.0);
}
inline double to_aircraft_kyd(bool medium_or_large, double visibility) {
    return std::max(0.5, (medium_or_large ? 8.0 : 4.0) * visibility / 100.0);
}
// "Hull up" distance for each observer size.
inline double horizon_kyd(int observer) {
    constexpr double range[7]{21, 19, 17, 15, 10, 7, 4};
    return range[observer];
}

// Ranges at which 100%, 75%, 50%, 25% and 10% of attempts succeed.
inline std::array<double, 5> chance_ranges_kyd(double sighting_kyd) {
    constexpr double rows[][5]{ // The last column equals the sighting range.
        {.3, .5, .5, .5, .5}, {.3, .5, 1, 1, 1}, {.3, .5, 1, 1.5, 1.5}, {.3, .5, 1, 1.5, 2}, {.5, 1, 1.5, 2, 2.5},
        {1, 1.5, 2, 2.5, 3}, {2, 2.5, 3, 3.5, 4}, {3, 3.5, 4, 4.5, 5}, {4, 4.5, 5, 5.5, 6}, {5.5, 6, 7, 7.5, 8},
        {7, 7.5, 8.5, 9.5, 10}, {10, 11, 13, 14.5, 15}, {13.5, 15, 17, 19, 20}, {15.5, 17, 20, 22, 23},
        {20.5, 22, 25.5, 28.5, 30}, {27, 30, 34.5, 38, 40}, {35.5, 38.5, 44.5, 49.5, 52}};
    std::array<double, 5> result{};
    const size_t count = std::size(rows);
    size_t row = 1;
    while (row + 1 < count && sighting_kyd > rows[row][4]) ++row;
    const double scale = sighting_kyd < rows[0][4] || sighting_kyd > rows[count - 1][4]
        ? sighting_kyd / std::clamp(sighting_kyd, rows[0][4], rows[count - 1][4]) : 1.0;
    const double inside = std::clamp(sighting_kyd, rows[0][4], rows[count - 1][4]);
    const double u = (inside - rows[row - 1][4]) / (rows[row][4] - rows[row - 1][4]);
    for (size_t i = 0; i < 5; ++i)
        result[i] = scale * (rows[row - 1][i] + u * (rows[row][i] - rows[row - 1][i]));
    return result;
}

// Chance per Tactical Turn of seeing a target at this distance.
inline double detection_chance(double distance_kyd, double sighting_kyd, double bonus = 0.0) {
    constexpr double chance[5]{1.0, .75, .50, .25, .10};
    if (distance_kyd > sighting_kyd + 1e-9) return 0.0;
    const auto ranges = chance_ranges_kyd(sighting_kyd);
    double result = chance[4];
    if (distance_kyd <= ranges[0]) result = 1.0;
    else for (size_t i = 1; i < 5; ++i)
        if (distance_kyd <= ranges[i]) {
            const double width = ranges[i] - ranges[i - 1];
            result = width <= 0.0 ? chance[i]
                : chance[i - 1] + (chance[i] - chance[i - 1]) * (distance_kyd - ranges[i - 1]) / width;
            break;
        }
    return std::clamp(result + bonus, 0.0, 1.0);
}

inline double periscope_chance(int sea_state, bool feather, bool raised_whole_turn) {
    constexpr double still[7]{.75, .50, .35, .25, .15, .10, .05};
    constexpr double moving[7]{.95, .65, .45, .30, .20, .15, .10};
    if (sea_state > 6) return 0.0;
    const int row = std::max(0, sea_state); // Apart: GCC 13 without optimization misreads it inside the choice.
    return std::min(1.0, (feather ? moving : still)[row] + (raised_whole_turn ? 0.20 : 0.0));
}

// Move up or down the table's visibility rows, optionally only as far as a cap.
inline double shift_visibility(double visibility, double steps, double cap = 100.0) {
    constexpr std::array<double, 12> rows{2, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
    if (steps == 0.0 || (steps > 0.0 && visibility >= cap)) return visibility;
    size_t i = 1;
    while (i + 1 < rows.size() && visibility > rows[i]) ++i;
    const double place = std::clamp(i - 1 + (visibility - rows[i - 1]) / (rows[i] - rows[i - 1]) + steps,
        0.0, static_cast<double>(rows.size() - 1));
    const size_t low = std::min(static_cast<size_t>(place), rows.size() - 2);
    return std::min(cap, rows[low] + (place - low) * (rows[low + 1] - rows[low]));
}

// Visual Classification Table, as revised in 2026 (GR-025): does a D10 throw
// reveal the ship's class? A hull below the horizon never does.
inline bool class_identified(double roll, double distance_kyd, double sighting_kyd, bool hull_up,
                             double visibility, bool night_vision) {
    const auto ranges = chance_ranges_kyd(sighting_kyd);
    int value = std::min(10, 1 + static_cast<int>(roll * 10.0));
    value += distance_kyd <= ranges[1] ? 1 : distance_kyd <= ranges[2] ? 0 : distance_kyd <= ranges[3] ? -1 : -2;
    if (distance_kyd < 8.0 && visibility >= GOOD_VISIBILITY) value += 2;
    if (!night_vision) value += visibility <= 20.0 ? -3 : visibility <= 40.0 ? -2 : 0;
    return hull_up && value >= 9;
}

// Aircraft can fly up to a ship and look. Inside the distance where sighting is
// certain its class is certain too, and alongside it is even at night.
inline constexpr double ALONGSIDE_KYD = 1.0 / NM_PER_KYD; // Estimate: one nautical mile.
inline bool identified_from_air(double distance_kyd, double sighting_kyd, bool can_see_detail) {
    return distance_kyd <= sighting_kyd && (distance_kyd <= ALONGSIDE_KYD ||
        (can_see_detail && distance_kyd <= chance_ranges_kyd(sighting_kyd)[0]));
}

// Astronomy, good to about a degree, from days since 2000-01-01 12:00 UTC.
inline constexpr double DEG = 3.14159265358979323846 / 180.0;
inline double sun_altitude_deg(double days, double lat_deg, double lon_deg) {
    const double g = (357.529 + 0.98560028 * days) * DEG;
    const double lambda = (280.459 + 0.98564736 * days + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g)) * DEG;
    const double tilt = 23.439 * DEG;
    const double declination = std::asin(std::sin(tilt) * std::sin(lambda));
    const double ascension = std::atan2(std::cos(tilt) * std::sin(lambda), std::cos(lambda));
    const double hour = (280.46061837 + 360.98564736629 * days + lon_deg) * DEG - ascension;
    return std::asin(std::clamp(std::sin(lat_deg * DEG) * std::sin(declination) +
        std::cos(lat_deg * DEG) * std::cos(declination) * std::cos(hour), -1.0, 1.0)) / DEG;
}
inline double moon_lit_fraction(double days) {
    constexpr double NEW_MOON = 5.26, SYNODIC_MONTH = 29.530588; // 2000-01-06 18:14 UTC.
    return (1.0 - std::cos((days - NEW_MOON) / SYNODIC_MONTH * 360.0 * DEG)) / 2.0;
}
// "YYYY-MM-DDTHH:MM[:SS][Z]" to days since 2000-01-01 12:00 UTC.
inline double parse_utc(const std::string& text) {
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0, used = 0;
    const int fields = std::sscanf(text.c_str(), "%4d-%2d-%2dT%2d:%2d%n:%2d%n", &y, &mo, &d, &h, &mi, &used, &s, &used);
    const std::string rest = used > 0 ? text.substr(static_cast<size_t>(used)) : "?";
    if (fields < 5 || (!rest.empty() && rest != "Z") || y < 1900 || y > 2200 || mo < 1 || mo > 12 ||
        d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60)
        throw std::runtime_error("start_time_utc must look like 1985-06-01T14:30:00Z");
    const int a = (14 - mo) / 12, yy = y + 4800 - a, mm = mo + 12 * a - 3;
    const long day = d + (153 * mm + 2) / 5 + 365L * yy + yy / 4 - yy / 100 + yy / 400 - 32045;
    return static_cast<double>(day - 2451545) + (h - 12) / 24.0 + mi / 1440.0 + s / 86400.0;
}

struct CloudLayer { double cover = 0.0, base_m = 0.0, top_m = 0.0; };

// Scenario light and weather. Unset light follows the clock, or is day
// without a start time.
struct Conditions {
    std::optional<double> visibility_percent; // Overrides everything below.
    std::optional<bool> night;
    std::optional<double> moon_lit;           // Fraction of the disc.
    std::optional<double> start_days;         // Days since J2000 at time zero.
    std::vector<CloudLayer> clouds;

    bool is_night(double now_sec, double lat, double lon) const {
        if (night) return *night;
        // Civil twilight counts as day.
        return start_days && sun_altitude_deg(*start_days + now_sec / 86400.0, lat, lon) < -6.0;
    }
    double visibility(bool dark, const std::string& rain, double now_sec) const {
        if (visibility_percent) return *visibility_percent;
        if (rain == "light") return dark ? 5 : 20;
        if (rain == "moderate") return dark ? 2 : 10;
        if (rain == "heavy") return dark ? 2 : 5;
        if (rain == "torrential") return 2;
        if (!dark) return 100;
        const double lit = moon_lit ? *moon_lit
            : start_days ? moon_lit_fraction(*start_days + now_sec / 86400.0) : 0.5;
        return lit > 0.9 ? 50 : lit > 0.6 ? 40 : lit > 0.35 ? 30 : lit > 0.05 ? 20 : 10;
    }

    template<class Json>
    static Conditions parse(const Json& environment, const Json& time) {
        Conditions result;
        const auto set = [&](const char* key) { return environment.contains(key) && !environment.at(key).is_null(); };
        if (set("visibility_percent")) {
            result.visibility_percent = environment.at("visibility_percent").template get<double>();
            if (!(*result.visibility_percent >= 2.0 && *result.visibility_percent <= 100.0))
                throw std::runtime_error("visibility_percent must be from 2 to 100");
        }
        if (set("light")) {
            const auto light = environment.at("light").template get<std::string>();
            if (light != "day" && light != "night") throw std::runtime_error("light must be day or night");
            result.night = light == "night";
        }
        if (set("moon")) {
            const auto moon = environment.at("moon").template get<std::string>();
            result.moon_lit = moon == "full" ? 1.0 : moon == "gibbous" ? 0.75 : moon == "quarter" ? 0.5 :
                moon == "crescent" ? 0.2 : moon == "new" ? 0.0 : -1.0;
            if (*result.moon_lit < 0.0) throw std::runtime_error("unknown moon: " + moon);
        }
        if (time.is_object() && time.contains("start_time_utc") && !time.at("start_time_utc").is_null())
            result.start_days = parse_utc(time.at("start_time_utc").template get<std::string>());
        if (set("clouds")) for (const auto& entry : environment.at("clouds")) {
            const auto cover = entry.at("cover").template get<std::string>();
            CloudLayer layer{cover == "scattered" ? .25 : cover == "intermittent" ? .5 : cover == "broken" ? .75 :
                cover == "solid" ? 1.0 : 0.0, entry.at("base_m").template get<double>(), entry.at("top_m").template get<double>()};
            if (layer.cover <= 0.0 || !(layer.base_m > 0.0) || !(layer.top_m > layer.base_m))
                throw std::runtime_error("invalid cloud layer");
            result.clouds.push_back(layer);
        }
        return result;
    }

    // Chance per Tactical Turn that a gap lets two heights see each other.
    double gap_chance(double height_a_m, double height_b_m, double horizontal_m) const {
        const double low = std::min(height_a_m, height_b_m), high = std::max(height_a_m, height_b_m);
        double result = 1.0;
        for (const auto& layer : clouds) {
            if ((low >= layer.base_m && low <= layer.top_m) || (high >= layer.base_m && high <= layer.top_m)) return 0.0;
            if (low < layer.base_m && high > layer.top_m)
                result *= (1.0 - layer.cover) /
                    (horizontal_m < 0.5 * (high - low) ? 1.0 : horizontal_m <= high - low ? 2.0 : 3.0);
        }
        return result;
    }
};

} // namespace game_visual
