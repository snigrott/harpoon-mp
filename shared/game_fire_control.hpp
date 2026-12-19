#pragma once

#include "game_sensor_availability.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace game_fire_control {

// A director must be explicitly catalogued as a fire-control director, be
// emitting, cover the engagement range, and satisfy every role requested by
// the weapon. Search radars do not become directors merely because they can
// produce a positional contact.
template<class Platform>
bool has_compatible_director(const Platform& platform,
                             const std::vector<std::string>& required_roles,
                             double target_range_nm) {
    if (!platform.alive || platform.radar_damaged ||
        required_roles.empty() || !std::isfinite(target_range_nm) ||
        target_range_nm < 0.0)
        return false;

    for (const auto& radar : platform.radars) {
        if (!radar.fire_control_director ||
            !game_sensor_availability::radar_transmitting(platform, radar) ||
            radar.nominal_range_nm <= 0.0 ||
            target_range_nm > radar.nominal_range_nm + 0.01)
            continue;

        const bool supports_all = std::all_of(
            required_roles.begin(), required_roles.end(),
            [&](const std::string& role) {
                return std::find(radar.fire_control_roles.begin(),
                                 radar.fire_control_roles.end(), role) !=
                       radar.fire_control_roles.end();
            });
        if (supports_all) return true;
    }
    return false;
}

} // namespace game_fire_control
