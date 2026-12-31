#pragma once
#include "../geo.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>
#include <set>
#include <string>
#include <stdexcept>

// GR-011. Side-local game observations. Only selected measurements go on the wire.
namespace game_esm {
constexpr double rad = std::numbers::pi / 180.0;
// Harpoon V receiver generations 1 to 6. The three names are the older catalogue labels.
enum class Generation { Basic = 1, Standard = 2, Enhanced = 3, Fourth = 4, Fifth = 5, Sixth = 6 };
// Reduced means low probability of intercept (LPI).
enum class Emission { Reduced, Navigation, Standard, LongRangeAirSearch };

inline Generation generation(const std::string& key) {
    if (key == "basic") return Generation::Basic;
    if (key == "standard") return Generation::Standard;
    if (key == "enhanced") return Generation::Enhanced;
    throw std::runtime_error("invalid esm_generation: " + key);
}

inline Generation generation(int number) {
    if (number < 1 || number > 6) throw std::runtime_error("invalid esm_generation: " + std::to_string(number));
    return static_cast<Generation>(number);
}

inline Emission emission(const std::string& key) {
    if (key == "reduced") return Emission::Reduced;
    if (key == "navigation") return Emission::Navigation;
    if (key == "standard") return Emission::Standard;
    if (key == "long_range_air_search") return Emission::LongRangeAirSearch;
    throw std::runtime_error("invalid esm_emission: " + key);
}

// Harpoon V 5.3: intercept range is the radar horizon times the receiver's
// multiplier (1.1 for the first generation to 1.6 for the sixth) plus a
// modifier for the kind of radar.
inline double horizon_factor(Generation receiver) {
    return 1.0 + 0.1 * static_cast<int>(receiver);
}
inline double emission_modifier(Emission emitter) {
    return emitter == Emission::Reduced ? -1.0 : emitter == Emission::LongRangeAirSearch ? 0.7 : 0.0;
}
inline constexpr double LONG_RANGE_AIR_SEARCH_NM = 150.0; // Provisional threshold.

// The rules give 5 to 15 degrees either way. Provisional: spread by generation.
inline double default_bearing_error_deg(Generation receiver) {
    return 17.0 - 2.0 * static_cast<int>(receiver);
}

// A search radar is intercepted with a 90% chance each Tactical Turn. The roll
// is held for the whole turn; each pair has its own turn boundary.
inline constexpr double SEARCH_RADAR_TURN_CHANCE = 0.90;

// Axial mean modulo 180 degrees. Screen x is east and screen y is south.
inline double screen_angle(double a, double b) {
    return 0.5 * std::atan2(std::sin(2*a*rad) + std::sin(2*b*rad),
                            std::cos(2*a*rad) + std::cos(2*b*rad)) / rad - 90.0;
}

struct Bearing {
    uint32_t observer = 0;
    double x = 0, y = 0, degrees = 0, error = 0;
    double nominal = 0, limit = 0;
    bool share = true;
    double time_sec = 0;
    int receiver_sensor_id = 0;
    // Detection diagnostics use the same probability model as radar. These
    // remain server-side evidence and do not expose hidden emitter identity.
    std::array<char, 48> emitter{}; // Type of radar heard, when the receiver can tell.
    double detection_probability = 0.0;
    double detection_roll = 0.0;
    // The time at which the receiver actually made this measurement. Contact
    // processing may carry a still-valid LOB between receiver scans by moving
    // time_sec to the current phase; correlation must use the original time.
    double measurement_time_sec = -1.0;
    // How long this receiver's sample stays usable between its own scans.
    // Zero for synthetic bearings with no receiver cadence.
    double valid_sec = 0.0;
    bool missile_seeker = false; // Recognized as one, by a receiver that can.
    bool navigation_radar = false; // The same.
};

// A single missed roll against a still-receivable emitter is not a loss. The
// last sample survives one missed scan, or the six-second fix-stability hold
// for fast receivers, whichever is longer (GR-011).
constexpr double MISSED_SCAN_HOLD_SEC = 6.0;
inline double sample_valid_sec(double scan_interval_sec) {
    return std::max(MISSED_SCAN_HOLD_SEC,
        std::isfinite(scan_interval_sec) ? 2.0 * scan_interval_sec : 0.0);
}

inline double measure(double degrees, double error, uint32_t observer, double time) {
    // Direction-finding error is a bias that drifts slowly, so repeated looks do
    // not average it away. It is stable within a game second, independent of
    // frame rate, and never encodes the hidden target ID.
    constexpr double DRIFT_PERIOD_SEC = 1800.0;
    const double offset = std::sin(observer * 2.4 + std::floor(time) * 6.283185307179586 / DRIFT_PERIOD_SEC);
    return std::fmod(degrees + error * offset + 360.0, 360.0);
}

struct Solution {
    Bearing first, second;
    // Number of contributors used by the v6 displayed solution (0, 1, or 2).
    uint8_t count = 0;
    // Number of current eligible/shareable observations considered by fusion.
    // This is intentionally not capped at two.
    size_t eligible_observation_count = 0;
    double x = 0, y = 0, major = 0, minor = 0;
};

// All inputs are from one side, one target and one observation phase.
// Protocol v6 carries at most two contributors. Prefer the smallest major axis.
inline Solution select(std::vector<Bearing>& observations, double now = 0) {
    std::erase_if(observations, [now](const Bearing& b) { return b.time_sec != now; });
    if (observations.empty()) return {};
    std::sort(observations.begin(), observations.end(), [](const Bearing& a, const Bearing& b) {
        if (a.error != b.error) return a.error < b.error;
        if (a.observer != b.observer) return a.observer < b.observer;
        return a.receiver_sensor_id < b.receiver_sensor_id;
    });
    // Multiple receivers on one platform are independent detections, but
    // they do not provide independent geolocation baselines. Count distinct
    // observer platforms for fix-hold/fusion eligibility.
    std::set<uint32_t> eligible_observers;
    for (const auto& observation : observations)
        if (observation.share) eligible_observers.insert(observation.observer);
    const size_t eligible_count = eligible_observers.size();
    const auto first_eligible = std::find_if(observations.begin(), observations.end(),
        [](const Bearing& b) { return b.share; });
    // A non-shareable local observation may still be displayed as a local LOB
    // when no fusion-eligible observation exists. Once fusion is possible,
    // however, the candidate/selected contributors must come only from the
    // shareable observation set.
    const Bearing& initial = first_eligible != observations.end()
        ? *first_eligible : observations.front();
    Solution best{initial, {}, 1, eligible_count};
    for (size_t i = 0; i < observations.size(); ++i) {
        const auto& a = observations[i];
        if (!a.share) continue;
        const double ax = std::sin(a.degrees * rad), ay = std::cos(a.degrees * rad);
        for (size_t j = i + 1; j < observations.size(); ++j) {
            const auto& b = observations[j];
            if (!b.share || a.observer == b.observer || geo::distance(a, b) <= 0.05) continue;
            const auto [dx, dy] = geo::offset(a, b);
            const double bx = std::sin(b.degrees * rad), by = std::cos(b.degrees * rad);
            const double cross = ax * by - ay * bx;
            if (std::abs(cross) < std::sin(10.0 * rad)) continue;
            const double da = (dx * by - dy * bx) / cross;
            const double db = (dx * ay - dy * ax) / cross;
            if (da <= 0 || db <= 0 || da > a.limit || db > b.limit) continue;
            const double ea = std::max(0.05, da * std::tan(a.error * rad));
            const double eb = std::max(0.05, db * std::tan(b.error * rad));
            // Pool both cross-track errors so v6 can recover the orientation
            // from the two bearings alone. Eigenvalues of the normal matrix
            // are 1 +/- |cos(cut)| before dividing by pooled variance.
            const double sigma = std::hypot(ea, eb) / std::sqrt(2.0);
            const double alignment = std::abs(ax * bx + ay * by);
            const double major = sigma / std::sqrt(1.0 - alignment);
            const double minor = sigma / std::sqrt(1.0 + alignment);
            if (best.count == 2 && best.major <= major) continue;
            const auto [x, y] = geo::moved(a, {da * ax, da * ay});
            best = {a, b, 2, eligible_count, x, y, major, minor};
        }
    }
    return best;
}
} // namespace game_esm
