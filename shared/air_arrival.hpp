#pragma once
// GR-099: how an airliner comes down to an airport and lines up with its runway. For making flights
// (scenario_air_traffic.hpp), and for one that has to land elsewhere (sim/civil_flights.cpp, GR-105).
#include "air_use.hpp"
#include <functional>

namespace air_arrival {

using Place = std::array<double, 2>; // Miles from the middle of the map.

inline constexpr double TEN_THOUSAND_FT_M = 3048.0, SLOW_KTS = 250.0; // Below this height no faster.
inline constexpr double THREE_DEGREES_M = 97.0;                       // To the mile.
inline constexpr double FINAL_NM = 10.0;

// How each size flies. The figures of its record in the database limit it further.
struct Kind { const char* platform; double cruise_kts, highest_ft, climb_mps, landing_kts; };
inline const Kind& kind_of(AirUse::Size size) {
    static constexpr Kind Kinds[] = {{"Generic Regional Airliner", 270.0, 24000.0, 5.0, 115.0}, {"Generic Airliner", 452.0, 39000.0, 10.0, 145.0}, {"Generic Wide-Body Airliner", 488.0, 40000.0, 10.0, 150.0}};
    return Kinds[static_cast<size_t>(size)];
}

inline double apart(Place a, Place b) { return std::hypot(b[0] - a[0], b[1] - a[1]); }
inline double course(Place a, Place b) { const double d = std::atan2(b[0] - a[0], b[1] - a[1]) * 180.0 / 3.14159265358979323846; return d < 0.0 ? d + 360.0 : d; }
inline Place ahead(Place from, double course_deg, double nm) { const double r = course_deg * 3.14159265358979323846 / 180.0; return {from[0] + std::sin(r) * nm, from[1] + std::cos(r) * nm}; }

// The course of the runway to use: into the wind; without wind the one that lies best for whoever comes or goes this way.
inline double runway_course(const AirUse::Airport& airport, double way_deg, std::optional<double> wind_from_deg) {
    if (airport.runways.empty()) return way_deg;
    const double one = airport.runways.front().heading_deg, wanted = wind_from_deg.value_or(way_deg);
    return std::abs(std::remainder(one - wanted, 360.0)) <= 90.0 ? one : std::fmod(one + 180.0, 360.0);
}

struct Step { Place at{}; std::optional<double> altitude_m, speed_kts; }; // Ordered there.
// The way down. at: where it is after so many miles, of nm in all; last: where it starts down, to `middle` first.
inline void arrive(std::vector<Step>& steps, const AirUse::Airport& b, const Kind& kind, Place field, const std::function<Place(double)>& at, double nm, double last, double middle, std::optional<double> wind_from_deg) {
    const double slow = std::min(kind.cruise_kts, SLOW_KTS);
    steps.push_back({at(last), middle, {}});
    // Down to 3,000 ft or so above the field, then along the runway's line.
    const double coming = course(at(nm - 30.0), field), in = runway_course(b, coming, wind_from_deg), off = std::remainder(in - coming, 360.0);
    steps.push_back({at(std::max(last + 5.0, nm - 30.0)), b.elevation_m + FINAL_NM * THREE_DEGREES_M, slow});
    const Place fix = ahead(field, in + 180.0, FINAL_NM);
    if (std::abs(off) > 100.0) steps.push_back({ahead(field, in + (off > 0.0 ? 90.0 : -90.0), 6.0), {}, {}}); // Past the field first, on the side it comes from.
    steps.push_back({fix, b.elevation_m + 5.0 * THREE_DEGREES_M, kind.landing_kts * 1.2});
    steps.push_back({ahead(field, in + 180.0, 5.0), b.elevation_m + 2.5 * THREE_DEGREES_M, kind.landing_kts});
    steps.push_back({ahead(field, in + 180.0, 2.5), b.elevation_m + 30.0, {}});
    steps.push_back({field, {}, {}});
}

} // namespace air_arrival
