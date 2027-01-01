#pragma once
// Eyes: lookouts and optics. When they look, how far they see and what they make out.
// All visual logic is here and in visual.cpp; the tables are in visual_rules.hpp (GR-016, GR-021).
// Infrared sensors have a module of their own: infrared.cpp (GR-109).

#include "common.hpp"
#include "detectors.hpp"
#include "radar.hpp"
#include "visual_rules.hpp"

struct Entity;

// GR-016: lookouts (sensor_id 0) and fitted visual-search optics.
struct VisualSensorRuntime {
    int sensor_id = 0;
    char name[48]{};
    double max_range_nm = 0.0; // Fitted optic's catalogued limit; 0 means none.
    bool lookout = true;       // Needs people on deck; optics also work through a periscope.
    bool night_vision = false; // Low-light television.
    bool needs_a_cue = false;  // GR-121: a ship's camera looks closer at what the side has found already.
    double magnifies = 1.0;    // So many times farther than the eye.
    double names_within = 0.0; // This share of its range, for certain.
    double needs_visibility_pct = 0.0;
    double scan_interval_sec = 10.0;
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0;
    bool scan_due = false;
    bool schedule_unavailable = false;
};

// GR-016: one successful sighting. `recognized` means the observer was close
// enough to make out which platform it is. The name itself is not stored here.
struct VisualObservation {
    uint32_t observer_id = 0;
    int sensor_id = 0;
    double time_sec = 0.0;
    double observer_lon = 0.0;
    double observer_lat = 0.0;
    double measured_bearing_deg = 0.0;
    double measured_range_nm = 0.0; // Estimated by eye.
    double bearing_sigma_deg = 0.0;
    double range_sigma_nm = 0.0;
    bool airborne = false;
    bool recognized = false;
    double detection_probability = 0.0;
    double detection_roll = 0.0;
    bool firing = false; // Its launch or gun flash was seen.
};

namespace visual_sensor {

template<class Platform>
void prepare(Platform& platform, bool operational, OperatingDomain domain, double now_sec) {
    for (auto& visual : platform.visual_sensors)
        sensor_common::schedule_scan(visual, operational &&
            domain != OperatingDomain::Submerged &&
            !(visual.lookout && domain == OperatingDomain::Periscope), now_sec);
}

// GR-016: sighting by a lookout or a fitted optic.
template<class Observer, class Target>
std::optional<VisualObservation> detect(
        const Observer& sensor, const Target& target, const VisualSensorRuntime& visual,
        double d, double sim_time, const GameDetectionEnvironment& environment,
        const sensor_common::Pair& pair) {
    if (!visual.scan_due || !pair.visual_path) return std::nullopt;
    namespace sight = game_visual;
    const bool from_air = environment.observer_domain == OperatingDomain::Air;
    const int eye = environment.observer_domain == OperatingDomain::Periscope ? sight::PERISCOPE : sensor.visual_size();
    const double visibility = environment.visibility_percent, kyd = d / sight::NM_PER_KYD;
    if (visual.needs_a_cue && ((!environment.side_holds && !environment.visually_held) || visibility < visual.needs_visibility_pct ||
            (environment.night && !visual.night_vision) || environment.target_domain == OperatingDomain::Periscope)) return std::nullopt;
    const auto sighting_range = [&](int size) {
        return from_air ? sight::air_to_surface_kyd(size, visibility)
            : sight::surface_to_surface_kyd(eye, size, visibility);
    };
    const bool mast_only = environment.target_domain == OperatingDomain::Periscope && !environment.submarine_hull;
    double reach = pair.airborne
        ? sight::to_aircraft_kyd(target.radar_signature <= RadarSignature::Medium, visibility) * environment.visual_group
        : sighting_range(mast_only ? sight::PERISCOPE : target.visual_size());
    reach *= visual.magnifies;
    if (visual.max_range_nm > 0.0) reach = std::min(reach, visual.max_range_nm / sight::NM_PER_KYD);
    if (kyd > reach || d > environment.visual_horizon_nm) return std::nullopt;
    // One throw decides each Tactical Turn for the whole platform, so a closing
    // target is seen when it comes inside the range that throw allows. Contact,
    // once made, is kept until the target leaves sighting range.
    const bool ship_from_air = from_air && !pair.airborne && environment.target_domain == OperatingDomain::Surface;
    const double probability = environment.visually_held || kyd < 0.3 || (ship_from_air && kyd <= sight::ALONGSIDE_KYD) ? 1.0
        : mast_only ? std::clamp(sight::periscope_chance(environment.sea_state, target.speed_kts >= 5.0,
              target.vertical.mast_exposed_sec >= game_radar_altitude::TACTICAL_TURN_SEC) + environment.sight_bonus, 0.0, 1.0)
        : sight::detection_chance(kyd, reach, environment.sight_bonus);
    if (mast_only && environment.sea_state > 6) return std::nullopt;
    const double scan_time = sensor_common::scheduled_scan_time(visual, sim_time);
    const auto draw = [&](uint32_t salt) {
        return game_radar_detection_roll(target.id, sensor.id,
            visual.sensor_id ^ static_cast<int>(salt), scan_time);
    };
    const auto turn_draw = [&](int salt) {
        constexpr double turn = game_radar_altitude::TACTICAL_TURN_SEC;
        const double offset = turn * game_radar_detection_roll(target.id, sensor.id, salt, -1.0);
        return game_radar_detection_roll(target.id, sensor.id, salt, 2.0e6 + std::floor((scan_time + offset) / turn));
    };
    const double roll = turn_draw(0x30000000);
    if (roll >= probability) return std::nullopt;
    VisualObservation observation{};
    observation.observer_id = sensor.id;
    observation.sensor_id = visual.sensor_id;
    observation.time_sec = sim_time;
    observation.observer_lon = sensor.lon;
    observation.observer_lat = sensor.lat;
    observation.bearing_sigma_deg = 1.0;
    observation.range_sigma_nm = std::max(0.2, d * 0.15);
    // Uniform errors with the stated one-sigma value.
    constexpr double UNIFORM_LIMIT = 1.7320508075688772;
    observation.measured_bearing_deg = std::fmod(sensor_common::true_bearing_deg(sensor, target) +
        observation.bearing_sigma_deg * UNIFORM_LIMIT * (2.0 * draw(0x31000000u) - 1.0) + 360.0, 360.0);
    observation.measured_range_nm = std::max(0.0, d +
        observation.range_sigma_nm * UNIFORM_LIMIT * (2.0 * draw(0x32000000u) - 1.0));
    observation.airborne = pair.airborne;
    observation.firing = environment.target_firing;
    // A missile in flight or a bare mast offers nothing to identify it by. At
    // night a class needs illumination or night vision. The table is for ships;
    // aircraft are named once inside the range where sighting is certain.
    const bool detail = !environment.night || visual.night_vision;
    observation.recognized = !target.is_missile && !mast_only &&
        ((visual.needs_a_cue && kyd <= visual.names_within * reach) || (ship_from_air && sight::identified_from_air(kyd, reach, detail)) || (detail && (pair.airborne ? kyd <= sight::chance_ranges_kyd(reach)[0]
            : sight::class_identified(turn_draw(0x33000000), kyd, reach,
                from_air || kyd <= sight::horizon_kyd(eye), visibility, visual.night_vision))));
    observation.detection_probability = probability;
    observation.detection_roll = roll;
    return observation;
}

// The lookouts of a unit with people aboard.
void post_lookout(Entity& unit);
// Fits an optic of the sensor database to a unit, if it is one for general visual search.
void fit(Entity& unit, const nlohmann::json& sensor, const detectors::Settings& settings);

} // namespace visual_sensor
