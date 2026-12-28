#pragma once
#include "sensors/sonar.hpp"
#include <algorithm>
#include <cmath>

// GR-080: what the sea does with a hull that goes down. It is loud whether or not anybody
// listens. Who hears it is a matter for the sonar module, by the rules for any other noise.
namespace game_sinking {

inline constexpr double BREAKING_UP_SEC = 180.0; // PROVISIONAL: one Tactical Turn.
inline constexpr PassiveAcousticNoiseClass NOISE = PassiveAcousticNoiseClass::Loud; // PROVISIONAL.

template<class Hull>
bool breaking_up(const Hull& hull, double now_sec) {
    return !hull.alive && hull.went_down_sec >= 0.0 && now_sec - hull.went_down_sec <= BREAKING_UP_SEC;
}

// From now on it is a noise that drifts nowhere, and no longer a quiet or a cavitating ship.
template<class Hull>
void go_down(Hull& hull, double now_sec) {
    hull.went_down_sec = now_sec;
    hull.speed_kts = 0.0;
    hull.acoustic_cavitating = false;
    hull.passive_acoustic_noise_class = NOISE;
    hull.make_launch_noise(static_cast<int>(NOISE), now_sec); // Not hushed for lying still, as a live submarine is.
}

// May what was heard on a bearing be the contact plotted there? By what the listener knows only.
inline bool same_place(double heard_deg, double bearing_sigma_deg, double plotted_deg, double range_nm, double uncertainty_nm) {
    const double plot_error_deg = std::atan2(uncertainty_nm, std::max(range_nm, 0.1)) * 180.0 / 3.14159265358979323846;
    return std::abs(std::remainder(heard_deg - plotted_deg, 360.0)) <= std::max(5.0, 2.0 * bearing_sigma_deg) + plot_error_deg;
}

} // namespace game_sinking
