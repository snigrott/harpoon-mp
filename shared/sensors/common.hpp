#pragma once
// What all sensors share: whether a scan is due, one repeatable roll, and what can sense what at all.
#include "game_sensor_environment.hpp"
#include "protocol.hpp"
#include "esm_rules.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// Stable per-target/per-platform/per-sensor/per-scan roll. This prevents loop
// ordering or another sensor's presence from changing a sensor's outcome.
inline double game_radar_detection_roll(uint32_t target_id, uint32_t observer_id,
                                        int sensor_id, double time_sec) {
    const uint64_t scan_millis = static_cast<uint64_t>(std::max(0.0, std::floor(time_sec * 1000.0 + 0.5)));
    uint64_t x = (static_cast<uint64_t>(target_id) << 32) ^ observer_id;
    x ^= static_cast<uint64_t>(static_cast<uint32_t>(sensor_id)) * 0x9e3779b97f4a7c15ULL;
    x ^= scan_millis + 0x9e3779b97f4a7c15ULL;
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return static_cast<double>(x >> 11) * (1.0 / 9007199254740992.0);
}

namespace sensor_common {

// One cadence rule for each physical sensor. Missed boundaries coalesce to
// the latest due boundary without catching up. EMCON/damage unavailability
// skips due scans but preserves the schedule phase, so recovery never grants
// an extra scan or shortens the configured scan interval.
template<class Sensor>
void schedule_scan(Sensor& sensor, bool available, double now_sec) {
    sensor.scan_due = false;
    sensor.scheduled_scan_sec = -1.0;
    if (!(sensor.scan_interval_sec > 0.0) ||
        !std::isfinite(sensor.scan_interval_sec)) {
        sensor.next_scan_sec = -1.0;
        sensor.schedule_unavailable = false;
        return;
    }
    const double interval = sensor.scan_interval_sec;
    auto next_after = [&](double boundary) {
        const double skipped = std::max(0.0, now_sec - boundary);
        return boundary +
            (std::floor(skipped / interval + 1e-9) + 1.0) * interval;
    };
    if (!available) {
        sensor.schedule_unavailable = true;
        if (sensor.next_scan_sec >= 0.0 &&
            now_sec + 1e-9 >= sensor.next_scan_sec)
            sensor.next_scan_sec = next_after(sensor.next_scan_sec);
        return;
    }
    const bool was_unavailable = sensor.schedule_unavailable;
    sensor.schedule_unavailable = false;
    if (sensor.next_scan_sec < 0.0) {
        // A sensor starts its cadence on first availability. Once scheduled,
        // the boundary is retained across later unavailable periods.
        sensor.next_scan_sec = now_sec;
    } else if (was_unavailable &&
               now_sec > sensor.next_scan_sec + 1e-9) {
        // The boundary passed while the sensor was unavailable. Skip the
        // missed opportunity rather than scanning on recovery.
        sensor.next_scan_sec = next_after(sensor.next_scan_sec);
        return;
    }
    if (now_sec + 1e-9 < sensor.next_scan_sec) return;
    const double steps = std::floor(
        std::max(0.0, now_sec - sensor.next_scan_sec + 1e-9) / interval);
    const double scheduled_sec = sensor.next_scan_sec + steps * interval;
    sensor.scheduled_scan_sec = scheduled_sec;
    sensor.next_scan_sec = scheduled_sec + interval;
    sensor.scan_due = true;
}

// A due scan's deterministic roll/measurement key uses its scheduled boundary,
// not the later tick timestamp that noticed the scan was due. This keeps scan
// outcomes stable under real-time tick jitter; observation timestamps remain
// the actual processing time.
template<class Sensor>
inline double scheduled_scan_time(const Sensor& sensor, double fallback_sec) {
    return sensor.scheduled_scan_sec >= 0.0
        ? sensor.scheduled_scan_sec : fallback_sec;
}

template<class Observer, class Target>
double true_bearing_deg(const Observer& sensor, const Target& target) {
    return std::fmod(std::atan2(target.x_nm - sensor.x_nm, target.y_nm - sensor.y_nm) /
        game_esm::rad + 360.0, 360.0);
}

// Path-specific environmental restrictions are consumed before any sensor evaluates a
// detection. This is eligibility only; each sensor's own due() reads it.
struct Pair {
    bool radar_path = false;
    bool esm_path = false;
    bool airborne = false;
    bool submarine_target = false;
    // Acoustic sensors only engage surface/subsurface targets. Aircraft and
    // missiles in the AIR domain are never sonar targets.
    bool acoustic_target = true;
    bool visual_path = false;
    bool very_low_target = false; // Sea-skimming flight, visible to surface search.
    bool audible_aircraft = false; // Low enough for VLF and LF arrays to hear.
};

} // namespace sensor_common

// Optional catalogue numbers may explicitly be null when source data is unknown.
// That is the same as an absent field.
template<class Number>
Number optional_number(const nlohmann::json& record, const char* key, Number fallback) {
    const auto it = record.find(key);
    if (it == record.end() || it->is_null()) return fallback;
    if (!it->is_number())
        throw std::runtime_error(std::string("invalid numeric catalog field: ") + key);
    return it->template get<Number>();
}
