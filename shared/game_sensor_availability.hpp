#pragma once
// GR-014 2.2: which sensors work now, and what is on the air. Each kind of sensor decides
// for itself, in sensors/; this only asks them all, for every unit. No measurements,
// probabilities, contacts or plot state.
#include "sensors/esm.hpp"
#include "sensors/radar.hpp"
#include "sensors/sonar.hpp"
#include "sensors/visual.hpp"
#include <map>
#include <stdexcept>
#include <vector>

namespace game_sensor_availability {

struct Phase {
    radar_sensor::Emissions radar_emissions;
    std::vector<ActiveSonarEmitter> sonar_emissions;
    std::map<uint32_t, std::vector<ESMReceiverRuntime>> due_esm_receivers;
    sonar_sensor::Masked masked_sonar;

    const std::vector<ESMReceiverRuntime>& receivers_for(uint32_t observer_id) const {
        static const std::vector<ESMReceiverRuntime> empty;
        const auto it = due_esm_receivers.find(observer_id);
        return it == due_esm_receivers.end() ? empty : it->second;
    }
};

// The environment stage supplies one platform restriction per entity in
// iteration order. Scan decisions are independent of target and viewing side.
template<class Platforms>
Phase prepare(Platforms& platforms, const std::vector<GamePlatformEnvironment>& environment,
              double now_sec) {
    if (environment.size() != platforms.size())
        throw std::logic_error("sensor availability requires one environment result per platform");
    Phase phase;
    size_t index = 0;
    for (auto& platform : platforms) {
        const auto& conditions = environment[index++];
        if (platform.is_missile) {
            sonar_sensor::prepare_seeker(platform, now_sec, phase.sonar_emissions);
            radar_sensor::prepare_seeker(platform, conditions.electromagnetic_exposed, phase.radar_emissions);
            continue;
        }
        const bool operational = platform.alive;
        const bool electromagnetic = operational && !platform.damage.power_out && conditions.electromagnetic_exposed;
        radar_sensor::prepare(platform, conditions.electromagnetic_exposed, now_sec, phase.radar_emissions);
        esm_sensor::prepare(platform, electromagnetic, now_sec, phase.due_esm_receivers);
        visual_sensor::prepare(platform, operational, conditions.domain, now_sec);
        sonar_sensor::prepare(platform, operational, now_sec, phase.sonar_emissions);
    }
    return phase;
}

using Pair = sensor_common::Pair;

inline Pair evaluate_pair(const GameDetectionEnvironment& environment, bool submarine_target) {
    return {environment.electromagnetic_path && environment.radar_terrain > 0.0,
        environment.electromagnetic_path && environment.esm_terrain > 0.0,
        environment.target_domain == OperatingDomain::Air, submarine_target,
        environment.target_domain != OperatingDomain::Air, environment.visual_path,
        environment.target_very_low};
}

} // namespace game_sensor_availability
