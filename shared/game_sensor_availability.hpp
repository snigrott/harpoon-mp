#pragma once

#include "protocol.hpp"
#include "game_esm.hpp"
#include "game_sensor_environment.hpp"
#include "game_unmanned.hpp"
#include <optional>
#include "game_point_defense.hpp"
#include <algorithm>
#include <limits>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <tuple>
#include <stdexcept>
#include <string>
#include <vector>

// GR-014 2.2 — physical sensor runtime and independent availability.
// Only equipment state, scan scheduling and existing game eligibility live here.
// No measurement generation, probability calculations, contacts or plot state.
struct RadarSensorRuntime {
    int sensor_id = 0;
    char name[48]{};
    double nominal_range_nm = 0.0; // Display fallback for fire-control / specialist radars.
    bool surface_search = false;
    bool air_search = false;
    bool height_finding = false; // 3D radar: measures the height of air contacts.
    int generation = 3; // Harpoon V clutter-resistance generation.
    bool low_altitude_search = false; // Sees sea-skimmers without extra clutter.
    double air_ceiling_m = std::numeric_limits<double>::infinity(); // 5.2.4: a low-altitude search set sees no higher.
    bool targeting = false;           // Soviet missile targeting complex: uses ducts like a Small ship.
    bool isar = false;                // Twice as likely to pick out a periscope.
    double arc_deg = 360.0;           // Centred on the platform's heading.
    double guiding_until_sec = -1.0;  // A director transmits only while it controls a weapon.
    // Director roles are separate from broad-area search capability.
    bool fire_control_director = false;
    bool navigation = false; // On the bridge: survives a CIC hit.
    std::vector<std::string> fire_control_roles;
    int engagement_channels = 1; // GR-017: targets this director entry can guide on at once.
    std::vector<game_point_defense::Shots> gun_shots; // GR-058: one for each channel.
    double scan_interval_sec = 1.0; // Generic game default when unspecified.
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0; // Due boundary for the current scan; stable under tick jitter.
    bool scan_due = false;
    bool schedule_unavailable = false; // Last prepare saw this sensor unavailable.
    // Per-physical-radar EMCON; otherwise inherit platform default.
    EmconMode operating_mode = EmconMode::Active;
    bool mode_overridden = false;
    std::optional<EmconMode> own_mode_before_alarm; // Set one by one before an attack switched it on.
    double emcon_period_sec = 60.0;
    double emcon_duration_sec = 30.0;
    double emcon_elapsed_sec = 0.0;
    bool active_emitting = false;
    game_esm::Emission emission = game_esm::Emission::Standard;
    double surface_detection_nm[5]{};
    double air_detection_nm[5]{}; // Explicit game envelope only; never copied from surface data.
};

struct ESMReceiverRuntime {
    int sensor_id = 0;
    char name[48]{};
    double nominal_range_nm = 0.0;
    double bearing_error_deg = 1.0;
    double scan_interval_sec = 1.0; // Generic passive observation cadence when unspecified.
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0;
    bool scan_due = false;
    bool schedule_unavailable = false;
    game_esm::Generation generation = game_esm::Generation::Standard;
    bool targeting = false;    // Listening side of a missile targeting complex.
    bool warning_only = false; // Radar warning receiver: hears weapon radars, not search radars.
    // False for HF/DF-only sets: they cover communication bands, which are not
    // modelled, and must never hear a radar.
    bool radar_band = true;
};

// GR-016: lookouts (sensor_id 0) and fitted visual-search optics.
struct VisualSensorRuntime {
    int sensor_id = 0;
    char name[48]{};
    double max_range_nm = 0.0; // Fitted optic's catalogued limit; 0 means none.
    bool lookout = true;       // Needs people on deck; optics also work through a periscope.
    bool night_vision = false; // Low-light television.
    double scan_interval_sec = 10.0;
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0;
    bool scan_due = false;
    bool schedule_unavailable = false;
};

enum class MissileSeekerActivationPhase : uint8_t {
    Launch, Midcourse, TerminalAcquisition, Never, Unknown
};

// Runtime copy of the weapon catalogue's missile-borne seeker RF behavior.
// Only an active-radar seeker can create an ESM-visible missile emission.
struct MissileSeekerRuntime {
    bool active_radar = false;
    MissileSeekerActivationPhase activation_phase = MissileSeekerActivationPhase::Unknown;
    double midcourse_activation_distance_nm = 0.0;
    double terminal_activation_range_nm = 0.0;
    // GR-015: reach against a Large target, and the seeker's own scan cadence.
    double detection_range_nm = 0.0;
    int generation = 0;         // Harpoon V seeker generation; zero is unknown.
    int eccm_generation = 0;    // GR-059: resistance to countermeasures, when only that is estimated.
    bool published_reach = false; // Reach by target size comes from the generation.
    double scan_interval_sec = 1.0;
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0;
    bool scan_due = false;
    bool schedule_unavailable = false;
};

struct ActiveEmitter {
    uint32_t target_id = 0;
    int transmitter_sensor_id = 0;
    game_esm::Emission profile = game_esm::Emission::Standard;
    bool weapon_radar = false; // Seekers and directors controlling a weapon are always heard.
    std::string name;
    bool missile_seeker = false;
};

struct ActiveSonarEmitter {
    uint32_t emitter_id = 0;
    Side side = Side::Neutral;
    int transmitter_sensor_id = 0;
    double active_range_nm = 0.0;
    bool surface_search = false;
    bool submarine_search = false;
    double emitted_at_sec = 0.0;
    AcousticBand band = AcousticBand::LMF;
    bool streamed = false;
    std::string name;
};

enum class SonarArrayType : uint8_t { Unknown = 0, Hull = 1, Towed = 2, Flank = 3, VariableDepth = 4, Dipping = 5, Sonobuoy = 6 };
inline bool sonar_streamed(SonarArrayType type) {
    return type == SonarArrayType::Towed || type == SonarArrayType::VariableDepth ||
        type == SonarArrayType::Dipping;
}
struct SonarBand {
    AcousticBand band = AcousticBand::LMF;
    double half_range_nm = 0.0;
};
struct SonarSensorRuntime {
    int sensor_id = 0;
    char name[48]{};
    bool active_capable = false;
    bool mode_overridden = false; // Set for this sonar alone; keeps its mode when the ship's orders change.
    bool passive_capable = false;
    double scan_interval_sec = 1.0; // Provisional game scheduling default.
    double next_scan_sec = -1.0;
    double scheduled_scan_sec = -1.0;
    bool scan_due = false;
    bool schedule_unavailable = false;
    // GR-022: range in miles for a 50% chance before modifiers.
    double active_range_nm = 0.0;
    double passive_range_nm = 0.0;        // Best of the passive bands.
    std::vector<SonarBand> passive_bands; // Empty: `band` at passive_range_nm.
    int generation = 5;                   // Harpoon V sonar or intercept receiver generation.
    game_sonar::Mounting mounting = game_sonar::Mounting::AllRound;
    bool high_speed_array = false;
    bool array_ready = true;              // False while an array cannot be in the water.
    SonarArrayType array_type = SonarArrayType::Unknown;
    AcousticBand band = AcousticBand::LMF; // Transmitting band.
    double bearing_error_deg = 1.0; // Provisional until equipment data is validated.
    bool can_range_passively = false;
    bool surface_search = false;
    bool submarine_search = false;
    // Hears other platforms' active sonar; independent of the search roles.
    bool acoustic_intercept = false;
    // Sonar EMCON is independent of radar EMCON and belongs to each physical
    // sonar. Passive-capable arrays continue listening in every mode; this
    // state controls only active transmission and the sensor's scan eligibility.
    EmconMode operating_mode = EmconMode::Passive;
    double emcon_period_sec = 60.0;
    double emcon_duration_sec = 30.0;
    double emcon_elapsed_sec = 0.0;
    bool active_emitting = false;
    // Ping cadence is tracked separately from passive listening: a short
    // intermittent window may never coincide with the passive scan grid.
    bool active_scan_due = false;
    bool active_window_open = false;
    double last_active_scan_sec = -1.0;
    double active_scheduled_scan_sec = -1.0;
};

namespace game_sensor_availability {

template<class Platform>
bool radar_operational(const Platform& platform, bool electromagnetic_exposed) {
    return platform.alive && !platform.is_missile &&
        !platform.radar_damaged && electromagnetic_exposed;
}

template<class Platform>
bool radar_transmitting(const Platform& platform, const RadarSensorRuntime& radar) {
    return radar.mode_overridden ? radar.active_emitting : platform.radar_active;
}

template<class Platform>
bool has_current_radar_emission(const Platform& platform) {
    if (!radar_operational(platform, platform.vertical.electromagnetic_exposed()))
        return false;
    if (platform.radars.empty()) return platform.radar_active;
    for (const auto& radar : platform.radars)
        if (radar_transmitting(platform, radar)) return true;
    return false;
}

inline bool active_sonar_transmitting(const SonarSensorRuntime& sonar) {
    return sonar.active_capable && sonar.active_emitting;
}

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

// An active array pings when its transmission window opens and then at its
// configured interval while transmitting. It never pings sooner than one
// interval after its previous ping, so toggling EMCON gains no extra scans.
inline void schedule_active_scan(SonarSensorRuntime& sonar, bool emitting, double now_sec) {
    sonar.active_scan_due = false;
    sonar.active_scheduled_scan_sec = -1.0;
    const double interval = sonar.scan_interval_sec;
    if (!(interval > 0.0) || !std::isfinite(interval)) {
        sonar.last_active_scan_sec = -1.0;
        return;
    }
    if (!emitting) {
        sonar.active_window_open = false;
        return;
    }
    const bool opened = !sonar.active_window_open;
    sonar.active_window_open = true;
    const double last = sonar.last_active_scan_sec;
    if (last >= 0.0 && now_sec + 1e-9 < last + interval) return;
    // Within one window use the exact boundary, stable under tick jitter.
    const double scheduled = last < 0.0 || opened ? now_sec
        : last + std::floor((now_sec - last + 1e-9) / interval) * interval;
    sonar.active_scan_due = true;
    sonar.active_scheduled_scan_sec = scheduled;
    sonar.last_active_scan_sec = scheduled;
}

struct Phase {
    std::map<uint32_t, std::vector<ActiveEmitter>> radar_emissions;
    std::vector<ActiveSonarEmitter> sonar_emissions;
    // Due receivers are copied once per phase; their authoritative cadence
    // remains on the physical runtime, for evidence retention between scans.
    std::map<uint32_t, std::vector<ESMReceiverRuntime>> due_esm_receivers;
    // Observer, sonar and target: a stronger contact on nearly the same bearing
    // drowns this one out (GR-022).
    std::set<std::tuple<uint32_t, int, uint32_t>> masked_sonar;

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
        const bool operational = platform.alive && !platform.is_missile;
        const bool powered = !platform.damage.power_out; // GR-027
        const bool electromagnetic = operational && powered && conditions.electromagnetic_exposed;
        const bool radar_ready = radar_operational(platform, conditions.electromagnetic_exposed);

        // A missile seeker is a separate RF source, not a platform search
        // radar. Its lifecycle is controlled by the weapon metadata and missile
        // flight state; never infer an emission from the launcher's radar.
        if (platform.is_missile) {
            // A homing torpedo pings, which warns intercept receivers.
            if (platform.alive && platform.pinging_torpedo())
                phase.sonar_emissions.push_back({platform.id, platform.side, 0,
                    platform.munition.seeker_range_nm, true, true, now_sec, AcousticBand::HF, false,
                    "Torpedo seeker"});
            if (platform.alive && platform.missile_seeker_emitting &&
                conditions.electromagnetic_exposed) {
                phase.radar_emissions[platform.id].push_back({platform.id, 0,
                    game_esm::Emission::Standard, true, "Missile seeker", true});
            }
            continue;
        }

        for (auto& radar : platform.radars) {
            const bool emitting = radar_ready && radar_transmitting(platform, radar);
            schedule_scan(radar, emitting, now_sec);
            // Emission is independent of the receiver's scan cadence.
            const bool director = radar.fire_control_director && !radar.surface_search && !radar.air_search;
            const bool guiding = radar.guiding_until_sec >= now_sec;
            if (emitting && (!director || guiding))
                phase.radar_emissions[platform.id].push_back({platform.id,
                    radar.sensor_id, radar.emission, radar.fire_control_director && guiding, radar.name});
        }
        // Legacy in-memory game fixtures retain their synthetic emitter.
        if (radar_ready && platform.radars.empty() && platform.platform_source_id == 0 &&
            platform.radar_active)
            phase.radar_emissions[platform.id].push_back({platform.id, 0,
                game_esm::Emission::Standard, false, {}});

        // GR-043. The call to an underwater vehicle sounds like a small active sonar.
        if constexpr (requires { platform.acoustic_signal_until_sec; })
            if (operational && now_sec < platform.acoustic_signal_until_sec)
                phase.sonar_emissions.push_back({platform.id, platform.side, 0,
                    game_unmanned::CALL_SIGNAL_NM, true, true, now_sec, AcousticBand::LMF, false, "Acoustic signal"});
        // GR-043. Heard like a radar, but as noise.
        if constexpr (requires { platform.link_jammer; })
            if (electromagnetic && platform.link_jammer.fitted && platform.link_jammer.on)
                phase.radar_emissions[platform.id].push_back({platform.id, 0,
                    game_esm::Emission::Standard, false, "Noise jammer"});

        for (auto& receiver : platform.esm_receivers) {
            schedule_scan(receiver, electromagnetic, now_sec);
            if (receiver.scan_due && receiver.radar_band)
                phase.due_esm_receivers[platform.id].push_back(receiver);
        }
        // Same compatibility receiver as the previous detection loop.
        if (electromagnetic && platform.esm_receivers.empty() && platform.esm_range_nm > 0.0) {
            ESMReceiverRuntime fallback{};
            fallback.nominal_range_nm = platform.esm_range_nm;
            fallback.bearing_error_deg = platform.esm_error_deg;
            fallback.generation = platform.esm_generation;
            fallback.scan_due = true;
            std::snprintf(fallback.name, sizeof(fallback.name), "%s",
                platform.esm_sensor_name[0] ? platform.esm_sensor_name : "ESM");
            phase.due_esm_receivers[platform.id].push_back(fallback);
        }

        for (auto& visual : platform.visual_sensors)
            schedule_scan(visual, operational &&
                conditions.domain != OperatingDomain::Submerged &&
                !(visual.lookout && conditions.domain == OperatingDomain::Periscope), now_sec);

        for (auto& sonar : platform.sonars) {
            const bool emitting = operational && powered && sonar.array_ready && active_sonar_transmitting(sonar);
            schedule_scan(sonar, operational && powered && sonar.array_ready && (sonar.passive_capable || emitting), now_sec);
            schedule_active_scan(sonar, emitting, now_sec);
            // Acoustics never require radar, electromagnetic exposure or a mast.
            if (emitting && sonar.active_range_nm > 0.0)
                phase.sonar_emissions.push_back({platform.id, platform.side, sonar.sensor_id,
                    sonar.active_range_nm, sonar.surface_search, sonar.submarine_search, now_sec,
                    sonar.band, sonar_streamed(sonar.array_type), sonar.name});
        }
    }
    return phase;
}

// Path-specific environmental restrictions are consumed before any sensor
// evaluates a detection. Retain the existing sonar search-role convention;
// this is eligibility only, not the detection algorithm.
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

    bool radar_due(const RadarSensorRuntime& radar) const {
        return radar.scan_due && radar_path &&
            (airborne ? radar.air_search || (very_low_target && radar.surface_search)
                      : radar.surface_search);
    }

    bool sonar_role(const SonarSensorRuntime& sonar) const {
        if (!acoustic_target) return false;
        return submarine_target ? sonar.submarine_search : sonar.surface_search;
    }
    bool passive_sonar_due(const SonarSensorRuntime& sonar) const {
        // Up to generation 4 a sonar either pings or listens.
        return sonar.scan_due && sonar.passive_capable &&
            (sonar_role(sonar) || (audible_aircraft && (sonar.surface_search || sonar.submarine_search))) &&
            (sonar.generation >= 5 || !active_sonar_transmitting(sonar));
    }
    bool acoustic_intercept_due(const SonarSensorRuntime& sonar) const {
        return sonar.scan_due && sonar.passive_capable && sonar.acoustic_intercept && acoustic_target;
    }
    bool active_sonar_due(const SonarSensorRuntime& sonar) const {
        return sonar.active_scan_due && active_sonar_transmitting(sonar) && sonar_role(sonar);
    }
};

inline Pair evaluate_pair(const GameDetectionEnvironment& environment, bool submarine_target) {
    return {environment.electromagnetic_path && environment.radar_terrain > 0.0,
        environment.electromagnetic_path && environment.esm_terrain > 0.0,
        environment.target_domain == OperatingDomain::Air, submarine_target,
        environment.target_domain != OperatingDomain::Air, environment.visual_path,
        environment.target_very_low};
}

} // namespace game_sensor_availability
