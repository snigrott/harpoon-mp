#pragma once

#include "game_sensor_availability.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace game_fire_control {

// A director must be explicitly catalogued as a fire-control director, be
// emitting, cover the engagement range, and satisfy every role requested by
// the weapon. Search radars do not become directors merely because they can
// produce a positional contact.
inline bool director_roles_match(const RadarSensorRuntime& radar,
                                  const std::vector<std::string>& required_roles,
                                  double target_range_nm, std::optional<double> off_bow_deg = {}) {
    // GR-017: a fixed antenna guides only where it looks. Without a bearing the arc is not checked.
    if (off_bow_deg && std::abs(std::remainder(*off_bow_deg, 360.0)) > radar.arc_deg / 2.0) return false;
    if (!radar.fire_control_director || required_roles.empty() ||
        !std::isfinite(target_range_nm) || target_range_nm < 0.0 ||
        radar.nominal_range_nm <= 0.0 ||
        target_range_nm > radar.nominal_range_nm + 0.01)
        return false;
    return std::all_of(required_roles.begin(), required_roles.end(),
        [&](const std::string& role) {
            return std::find(radar.fire_control_roles.begin(),
                             radar.fire_control_roles.end(), role) !=
                   radar.fire_control_roles.end();
        });
}

inline bool has_fitted_compatible_director(
        const std::vector<RadarSensorRuntime>& radars,
        const std::vector<std::string>& required_roles,
        double target_range_nm) {
    return std::any_of(radars.begin(), radars.end(),
        [&](const RadarSensorRuntime& radar) {
            return director_roles_match(radar, required_roles, target_range_nm);
        });
}

// How far the best radiating director with these roles can guide; zero without one.
template<class Platform>
double director_reach_nm(const Platform& platform, const std::vector<std::string>& required_roles,
                         std::optional<double> off_bow_deg = {}) {
    double reach = 0.0;
    if (!platform.alive || platform.radar_damaged) return reach;
    for (const auto& radar : platform.radars)
        if (director_roles_match(radar, required_roles, 0.0, off_bow_deg) &&
            game_sensor_availability::radar_transmitting(platform, radar))
            reach = std::max(reach, radar.nominal_range_nm);
    return reach;
}

template<class Platform>
bool has_compatible_director(const Platform& platform,
                             const std::vector<std::string>& required_roles,
                             double target_range_nm, std::optional<double> off_bow_deg = {}) {
    const double reach = director_reach_nm(platform, required_roles, off_bow_deg);
    return reach > 0.0 && std::isfinite(target_range_nm) && target_range_nm >= 0.0 &&
        target_range_nm <= reach + 0.01;
}

} // namespace game_fire_control
