#pragma once

#include <cmath>
#include <numbers>

namespace units {
inline constexpr double metres_per_nm = 1852.0;
inline constexpr double seconds_per_hour = 3600.0;
inline constexpr double metres_per_foot = 0.3048;
inline constexpr double kilograms_per_tonne = 1000.0;

constexpr double nm_to_m(double nm) { return nm * metres_per_nm; }
constexpr double m_to_nm(double m) { return m / metres_per_nm; }
constexpr double knots_to_mps(double knots) { return knots * (metres_per_nm / seconds_per_hour); }
constexpr double mps_to_knots(double mps) { return mps / (metres_per_nm / seconds_per_hour); }
constexpr double feet_to_m(double feet) { return feet * metres_per_foot; }
constexpr double m_to_feet(double m) { return m / metres_per_foot; }
constexpr double degrees_to_rad(double degrees) { return degrees * (std::numbers::pi / 180.0); }
constexpr double rad_to_degrees(double radians) { return radians * (180.0 / std::numbers::pi); }
constexpr double celsius_to_kelvin(double celsius) { return celsius + 273.15; }
constexpr double kelvin_to_celsius(double kelvin) { return kelvin - 273.15; }

struct PlanarPositionM { double x_m = 0.0; double y_m = 0.0; };

// Existing flat-map movement only; spherical geometry is a separate milestone.
inline PlanarPositionM advance_planar(PlanarPositionM position, double heading_rad,
                                     double speed_mps, double elapsed_sec) {
    const double distance_m = speed_mps * elapsed_sec;
    return {position.x_m + std::sin(heading_rad) * distance_m,
            position.y_m + std::cos(heading_rad) * distance_m};
}
} // namespace units
