// Detection. The detection phase: conditions between two units, then every sensor, then the evidence (GR-014).
// Part of class Simulation (sim_core.hpp).
#include "sim_core.hpp"

// Somebody of the side has the ship in sight, or had it within the last scans.
bool Simulation::in_sight(Side side, uint32_t target_id) const {
    constexpr double SEEN_SEC = 30.0;
    const auto observers = platform_contacts.find(side);
    return observers != platform_contacts.end() && std::any_of(observers->second.begin(), observers->second.end(), [&](const auto& observer) {
        const auto record = observer.second.find(target_id);
        return record != observer.second.end() && std::any_of(record->second.visual_observations.begin(), record->second.visual_observations.end(),
            [&](const auto& sighting) { return sim_time - sighting.time_sec <= SEEN_SEC; }); });
}

// GR-074: ships that see a torpedo coming.
void Simulation::look_for_wake(const Entity& spread) {
    namespace wake = game_torpedo_wake;
    if (spread.munition.wake == wake::Wake::None) return;
    const double visibility = sighting.visibility(sighting.is_night(sim_time, map_center_lat, map_center_lon), game_sensor_environment.rain, sim_time);
    const double farthest = wake::range_nm(spread.munition.wake, visibility, sea_state);
    const double sx = std::sin(spread.heading_deg * game_esm::rad), sy = std::cos(spread.heading_deg * game_esm::rad);
    for (auto& ship : entities) {
        if (!ship.alive || ship.is_missile || ship.land_base || ship.side == spread.side || ship.unmanned.fitted ||
            ship.vertical.domain != OperatingDomain::Surface) continue;
        const double x = ship.x_nm - spread.x_nm, y = ship.y_nm - spread.y_nm, away = std::hypot(x, y);
        if (away > farthest || x * sx + y * sy < 0.0) continue; // Too far, or it has passed.
        if (away > wake::noticed_at_nm(farthest, weapon_roll(spread, ship.id, 40))) continue;
        const double error = (2.0 * weapon_roll(spread, ship.id, 41) - 1.0) * wake::BEARING_ERROR_DEG;
        const bool first = ship.wake_until_sec < sim_time;
        // Of several at once, the nearest counts.
        if (!first && ship.wake_spread_id != spread.id && ship.wake_range_nm < away) continue;
        ship.wake_spread_id = spread.id; ship.wake_range_nm = away;
        ship.wake_until_sec = sim_time + wake::WARNED_SEC;
        ship.wake_bearing_deg = std::fmod(heading_to(ship, spread.x_nm, spread.y_nm) + error + 360.0, 360.0);
        ship.wake_track_deg = std::fmod(spread.heading_deg + error + 360.0, 360.0);
        if (first) {
            char text[160]{};
            std::snprintf(text, sizeof(text), "TORPEDO WAKE: [%s] %s sights torpedo tracks, bearing %03.0f", side_str(ship.side), ship.name, std::fmod(std::round(ship.wake_bearing_deg), 360.0));
            side_weapon_event(ship.side, text);
            log_event("%s (#%u, %.2f nm)", text, spread.id, away);
        }
    }
}

// The sonar rules know one depth. Between two places that is the shallower of the
// two, and for the long paths the shallowest on the way.
void Simulation::set_water_between(game_sonar::Conditions& sonar, double x1, double y1, double x2, double y2) const {
    if (sonar_conditions.water_depth_m > 0.0 || !sea_depths) return;
    const double here = water_depth_m(x1, y1), there = water_depth_m(x2, y2);
    sonar.water_depth_m = here > 0.0 && there > 0.0 ? std::min(here, there) : std::max(here, there);
    sonar.path_depth_m = here > 0.0 && there > 0.0 ? sonar.water_depth_m : 0.0;
    if (sonar.path_depth_m < game_sea_floor::LONG_PATH_MIN_M) return;
    const double range = std::hypot(x2 - x1, y2 - y1);
    const int steps = std::min(game_sea_floor::MAX_SAMPLES, static_cast<int>(range / game_sea_floor::SAMPLE_NM));
    for (int i = 1; i < steps && sonar.path_depth_m >= game_sea_floor::LONG_PATH_MIN_M; ++i)
        sonar.path_depth_m = std::min(sonar.path_depth_m, water_depth_m(x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps));
}

// GR-022: whether an array can be in the water now. Streaming and recovery
// times are not modelled.
bool Simulation::sonar_array_ready(const Entity& platform, const SonarSensorRuntime& sonar) const {
    if (!sonar_streamed(sonar.array_type)) return true;
    if (sonar.array_type == SonarArrayType::Dipping) {
        if (platform.vertical.domain != OperatingDomain::Air || platform.speed_kts > 1.0 ||
            platform.vertical.altitude_m.value_or(1.0e9) > game_vertical_motion::VERY_LOW_ALTITUDE_M) return false;
    } else {
        if (sonar.array_type == SonarArrayType::VariableDepth &&
            platform.speed_kts > game_sonar::STREAMED_MAX_KTS) return false;
        if (!platform.is_submarine && sea_state > 5) return false;
    }
    const double water = water_depth_m(platform.x_nm, platform.y_nm);
    return water <= 0.0 || water > game_acoustic_layer::array_depth_m(thermal_layer, true, platform.is_submarine, platform.vertical.depth_m);
}

GameDetectionEnvironment Simulation::evaluate_detection_environment(
        const Entity& observer, const Entity& target) const {
    const auto horizon = GameSensorEnvironment::evaluate_horizon(
        observer.vertical, observer.game_horizon_category,
        target.vertical, target.game_horizon_category,
        game_horizon_catalog, game_surface_horizon_scale_nm);
    // Sight needs no antenna mast: a raised periscope is enough.
    auto observer_eye = observer.vertical, target_shape = target.vertical;
    observer_eye.em_mast_deployed = observer_eye.domain == OperatingDomain::Periscope;
    target_shape.em_mast_deployed = target_shape.domain == OperatingDomain::Periscope;
    auto sight = GameSensorEnvironment::evaluate_horizon(
        observer_eye, observer.game_horizon_category,
        target_shape, target.game_horizon_category,
        game_horizon_catalog, game_surface_horizon_scale_nm);
    const auto terrain = game_sensor_environment.terrain_factors(
        observer.x_nm, observer.y_nm, target.x_nm, target.y_nm, horizon.near_surface_pair);
    GameDetectionEnvironment result{observer.vertical.domain, target.vertical.domain, horizon.applicable,
        terrain.radar, terrain.esm,
        horizon.limit_nm, game_radar_visibility_scale,
        game_radar_visibility_limit_nm,
        sight.applicable && terrain.radar > 0.0, sight.limit_nm};
    result.sea_state = sea_state;
    result.thermal_layer = thermal_layer;
    result.sonar = sonar_conditions;
    set_water_between(result.sonar, observer.x_nm, observer.y_nm, target.x_nm, target.y_nm);
    if (const auto memory = sonar_memory.find({observer.id, target.id}); memory != sonar_memory.end()) {
        const auto turn = [&](double time) {
            return game_sensor_detection::sonar_turn(target.id, observer.id, time);
        };
        const auto& held = memory->second;
        result.sonar.alerted = held.last_sec >= 0.0 && turn(held.first_sec) < turn(sim_time) &&
            sim_time - held.last_sec <= game_sonar::ALERTED_FOR_SEC;
        result.sonar.contact_held = held.passive_last_sec >= 0.0 &&
            turn(held.passive_first_sec) < turn(sim_time) &&
            sim_time - held.passive_last_sec <= game_radar_altitude::TACTICAL_TURN_SEC;
    }
    if (target.vertical.domain == OperatingDomain::Air && target.vertical.altitude_m) {
        result.target_altitude_m = *target.vertical.altitude_m;
        result.target_very_low =
            *target.vertical.altitude_m <= game_vertical_motion::VERY_LOW_ALTITUDE_M;
        result.height_difference_m = *target.vertical.altitude_m -
            (observer.vertical.domain == OperatingDomain::Air
                ? observer.vertical.altitude_m.value_or(*target.vertical.altitude_m) : 0.0);
    } else if (observer.vertical.domain == OperatingDomain::Air) {
        result.height_difference_m = observer.vertical.altitude_m.value_or(0.0);
    }
    // GR-020: clutter, ducting, formations and the radar's arc.
    result.rain_clutter = game_radar_altitude::rain_clutter(game_sensor_environment.rain);
    result.target_low = target.vertical.domain == OperatingDomain::Air && target.vertical.altitude_m &&
        *target.vertical.altitude_m <= game_radar_altitude::LOW_ALTITUDE_M;
    result.land_clutter = game_sensor_environment.land_clutter(observer.x_nm, observer.y_nm,
        target.x_nm, target.y_nm, std::max(distance(observer, target), horizon.limit_nm));
    result.relative_bearing_deg = std::remainder(
        std::atan2(target.x_nm - observer.x_nm, target.y_nm - observer.y_nm) / game_esm::rad -
            observer.heading_deg, 360.0);
    namespace duct = game_radar_altitude;
    const auto very_low = [](const Entity& unit) {
        return unit.vertical.domain == OperatingDomain::Air && unit.vertical.altitude_m &&
            *unit.vertical.altitude_m <= game_vertical_motion::VERY_LOW_ALTITUDE_M;
    };
    const auto antenna_m = [&](const Entity& unit) {
        if (unit.vertical.domain == OperatingDomain::Air) return duct::VERY_LOW_DUCT_M;
        if (unit.vertical.domain != OperatingDomain::Surface) return 1.0;
        return unit.displacement_t > 0.0 && !unit.is_submarine ? duct::duct_antenna_m(unit.size_letter())
                                                              : game_horizon_catalog.height_m(unit.game_horizon_category);
    };
    if (game_sensor_environment.duct != duct::RadarDuct::None && horizon.applicable &&
        (observer.vertical.domain != OperatingDomain::Air || very_low(observer)) &&
        (target.vertical.domain != OperatingDomain::Air || result.target_very_low)) {
        const auto reach = [&](double observer_m) {
            return duct::ducted_line_of_sight_nm(game_sensor_environment.duct, observer_m, antenna_m(target)); };
        const bool deep = game_sensor_environment.duct == duct::RadarDuct::Surface;
        // Sea-skimming aircraft are inside any duct that Small ships can use. The Jumpstart's example gives them the range of a Small ship.
        const double height = very_low(observer) ? duct::SMALL_DUCT_M : antenna_m(observer);
        if (deep || height <= game_sensor_environment.duct_max_antenna_m) result.ducted_horizon_nm = reach(height);
        // The rules let a Medium ship's targeting complex use an evaporative duct as a Small ship.
        if (!deep && observer.vertical.domain == OperatingDomain::Surface && observer.size_letter() == 'B' &&
            duct::SMALL_DUCT_M <= game_sensor_environment.duct_max_antenna_m)
            result.targeting_horizon_nm = reach(duct::SMALL_DUCT_M);
    }
    if (target.vertical.domain == OperatingDomain::Air && !target.is_missile) {
        const auto company = std::count_if(entities.begin(), entities.end(), [&](const Entity& other) {
            return other.alive && !other.is_missile && other.side == target.side &&
                other.vertical.domain == OperatingDomain::Air && distance(other, target) <= 1.0;
        });
        result.radar_size_step = company >= 9 ? 2 : company >= 3 ? 1 : 0;
        result.visual_group = 1 + result.radar_size_step;
    }
    if (result.visual_path && !observer.visual_sensors.empty())
        evaluate_sighting(observer, target, result);
    return result;
}

// 5.2.9.5: wind, ice and cloud keep a duct from forming. Unlisted wind follows the sea.
void Simulation::mind_duct_weather() {
    using Duct = game_radar_altitude::RadarDuct;
    auto& duct = game_sensor_environment.duct;
    if (duct == Duct::None) return;
    const double wind = wind_from_deg ? wind_kts : duct == Duct::Evaporative ? game_air_operations::usual_wind_kts(sea_state) : 0.0;
    double cloud = 0.0;
    for (const auto& layer : sighting.clouds) cloud = std::max(cloud, layer.cover);
    const char* why = duct == Duct::Evaporative
        ? (wind > 30.0 ? "wind over 30 kt" : sonar_conditions.ice != game_sonar::Ice::None ? "sea ice" : cloud > 0.5 ? "heavy cloud" : nullptr)
        : (wind > 5.0 ? "wind over 5 kt" : cloud > 0.25 ? "cloud" : nullptr);
    if (!why) return;
    log_event("ENVIRONMENT: no radar duct can form: %s", why);
    duct = Duct::None;
}

// GR-021: light, weather, motion, background, clouds and cueing.
void Simulation::evaluate_sighting(const Entity& observer, const Entity& target, GameDetectionEnvironment& result) const {
    namespace sight = game_visual;
    const bool from_air = observer.vertical.domain == OperatingDomain::Air;
    const bool to_air = target.vertical.domain == OperatingDomain::Air;
    const bool at_periscope_depth = target.vertical.domain == OperatingDomain::Periscope;
    result.target_firing = target.visual_flash_until_sec >= sim_time;
    result.night = sighting.is_night(sim_time, map_center_lat, map_center_lon);
    double visibility = sighting.visibility(result.night, game_sensor_environment.rain, sim_time);
    const double height_o = observer.vertical.altitude_m.value_or(0.0);
    const double height_t = target.vertical.altitude_m.value_or(0.0);
    if (!sighting.clouds.empty() && (from_air || to_air)) {
        const double chance = sighting.gap_chance(height_o, height_t, units::nm_to_m(distance(observer, target)));
        // A gap serves both ways, so the throw belongs to the pair.
        const auto pair = std::minmax(observer.id, target.id);
        if (game_radar_detection_roll(pair.first, pair.second, 0x34000000,
                std::floor(sim_time / game_radar_altitude::TACTICAL_TURN_SEC)) >= chance) {
            result.visual_path = false;
            return;
        }
    }
    double steps = 0.0;
    if (!to_air && !at_periscope_depth && target.speed_kts <= 5.0) steps -= 1.0;
    if (!to_air && !from_air && !at_periscope_depth && result.night && target.speed_kts >= 20.0) steps += 1.0;
    if (from_air && !to_air && height_o <= game_radar_altitude::LOW_ALTITUDE_M) steps -= 2.0; // Haze.
    if (from_air && at_periscope_depth) {
        result.submarine_hull = target.speed_kts >= 8.0;
        if (!result.submarine_hull && !result.night && visibility >= 70.0) {
            result.submarine_hull = true;
            steps -= 2.0;
        }
    }
    visibility = sight::shift_visibility(visibility, steps);
    if (result.night && target.visual_flash_until_sec >= sim_time)
        visibility = sight::shift_visibility(visibility, target.visual_flash_steps, 70.0);
    result.visibility_percent = visibility;

    const auto* known = contact_for(observer.side, target.id);
    if (known && sim_time - known->last_evidence_sec <= 60.0) result.sight_bonus += 0.20; // Cued.
    if (from_air && observer.maritime_patrol) result.sight_bonus += 0.20;
    if (!to_air && !at_periscope_depth) {
        const bool small = target.visual_size() >= 4;
        if (target.speed_kts <= 10.0 && std::any_of(game_sensor_environment.terrain_screens.begin(),
                game_sensor_environment.terrain_screens.end(), [&](const GameTerrainScreen& land) {
                    return land.land_clutter > 0 && std::hypot(
                        target.x_nm - std::clamp(target.x_nm, land.min_x_nm, land.max_x_nm),
                        target.y_nm - std::clamp(target.y_nm, land.min_y_nm, land.max_y_nm)) <= 3.0;
                }))
            result.sight_bonus -= (small ? 0.20 : 0.10) + (result.night ? 0.10 : 0.0);
        const double aspect = std::abs(std::sin((std::atan2(observer.x_nm - target.x_nm,
            observer.y_nm - target.y_nm) / game_esm::rad - target.heading_deg) * game_esm::rad));
        if (target.visual_size() == 5 && aspect < 0.342) result.sight_bonus -= 0.10; // Within 20 degrees of the bow or stern.
    }
    if (const auto side = platform_contacts.find(observer.side); side != platform_contacts.end())
        if (const auto log = side->second.find(observer.id); log != side->second.end())
            if (const auto record = log->second.find(target.id); record != log->second.end())
                for (const auto& seen : record->second.visual_observations)
                    result.visually_held |= sim_time - seen.time_sec <= 25.0;
}

// 5.4.6.5: of two passive contacts within 5 degrees, the one with the
// better direct-path chance hides the other; equal chances favour the
// closer. Equally noisy contacts and torpedoes do not hide each other.
void Simulation::find_masked_sonar_contacts(game_sensor_availability::Phase& availability) const {
    struct Heard { const Entity* unit; double bearing, range, chance; };
    for (const auto& sensor : entities) {
        if (!sensor.alive || sensor.is_missile) continue;
        for (const auto& sonar : sensor.sonars) {
            if (!sonar.scan_due || !sonar.passive_capable) continue;
            std::vector<Heard> contacts;
            for (const auto& other : entities) {
                if (!other.alive || other.is_missile || other.id == sensor.id ||
                    other.vertical.domain == OperatingDomain::Air) continue;
                const double range = distance(sensor, other);
                const double chance = game_sensor_detection::passive_look(sensor, other, sonar, range,
                    sim_time, evaluate_detection_environment(sensor, other), availability.sonar_emissions).direct;
                if (chance > 0.0)
                    contacts.push_back({&other, game_sensor_detection::true_bearing_deg(sensor, other), range, chance});
            }
            for (const auto& quiet : contacts)
                for (const auto& strong : contacts)
                    if (quiet.unit->id != strong.unit->id && quiet.unit->passive_acoustic_noise_class !=
                            strong.unit->passive_acoustic_noise_class &&
                        std::abs(std::remainder(quiet.bearing - strong.bearing, 360.0)) <= 5.0 &&
                        (strong.chance > quiet.chance ||
                         (strong.chance == quiet.chance && strong.range < quiet.range))) {
                        availability.masked_sonar.insert({sensor.id, sonar.sensor_id, quiet.unit->id});
                        break;
                    }
        }
    }
}

void Simulation::remember_sonar_contact(uint32_t observer_id, uint32_t target_id,
                            const game_sensor_detection::PairDetections& detected) {
    const bool passive = std::any_of(detected.passive_sonar.begin(), detected.passive_sonar.end(),
        [](const SonarObservation& heard) { return heard.kind != SonarObservationKind::AcousticIntercept; });
    if (!passive && detected.active_sonar.empty()) return;
    auto& memory = sonar_memory[{observer_id, target_id}];
    const auto extend = [&](double& first, double& last, double hold) {
        if (last < 0.0 || sim_time - last > hold) first = sim_time;
        last = sim_time;
    };
    extend(memory.first_sec, memory.last_sec, game_sonar::ALERTED_FOR_SEC);
    if (passive) extend(memory.passive_first_sec, memory.passive_last_sec, game_radar_altitude::TACTICAL_TURN_SEC);
}

// Block 2: finish all detection and platform evidence recording before
// reading or modifying any side tracks.
Simulation::DetectionEvidencePhase Simulation::collect_detection_evidence() {
    // GR-014 2.1 -> 2.2: platform environment first, independent
    // equipment cadence and emission snapshot second, then detections.
    std::vector<GamePlatformEnvironment> platform_environment;
    platform_environment.reserve(entities.size());
    for (const auto& platform : entities)
        platform_environment.push_back(evaluate_platform_environment(platform.vertical));
    for (auto& platform : entities)
        for (auto& sonar : platform.sonars) sonar.array_ready = sonar_array_ready(platform, sonar);
    auto availability = game_sensor_availability::prepare(
        entities, platform_environment, sim_time);
    active_sonar_emissions = availability.sonar_emissions; // Intercept receivers still read it.
    find_masked_sonar_contacts(availability);
    DetectionEvidencePhase reports;
    for (Side viewer_side : {Side::Blue, Side::Red, Side::Neutral}) {
        auto& side_reports = reports[viewer_side];
        if (auto side_logs = platform_contacts.find(viewer_side);
            side_logs != platform_contacts.end())
            game_sensor_evidence::expire(side_logs->second, sim_time, CONTACT_DROP_SEC);
        // Missile entities remain eligible TARGETS here. Only the sensor
        // platform loop below excludes missiles: a missile has no platform
        // search radar, but its body is measured by ordinary air-search
        // radars using its VerySmall signature and the standard probability
        // / environment / evidence path.
        for (const auto& target : entities) {
            if (!target.alive || target.side == viewer_side) continue;
            TargetEvidenceReport report{&target, {}, {}};
            std::vector<game_sensor_evidence::MissedEsmScan> missed_esm;
            for (auto& sensor : entities) {
                if (!sensor.alive || sensor.is_missile || sensor.side != viewer_side) continue;
                const bool only_recorded = sensor.unmanned.fitted && (!sensor.unmanned.link || !may_report(sensor, target.id)); // Nobody receives it.
                const double d = distance(sensor, target);
                const auto environment = evaluate_detection_environment(sensor, target);
                auto pair_availability = game_sensor_availability::evaluate_pair(
                    environment, target.is_submarine || target.munition.kind == Munition::Torpedo);
                pair_availability.audible_aircraft = environment.target_low && !target.is_missile;
                const auto detected = game_sensor_detection::evaluate_pair(
                    sensor, target, d, sim_time, environment, pair_availability, availability);
                if (target.land_base && only_recorded) continue;
                if (only_recorded) {
                    remember_sonar_contact(sensor.id, target.id, detected);
                    game_sensor_evidence::FreshObservations noted;
                    noted.append(detected);
                    if (noted.has_fresh_evidence()) game_sensor_evidence::record_target(drone_records, target.id, noted);
                    continue;
                }
                if (sensor.unmanned.via == game_unmanned::Link::Acoustic && sim_time >= sensor.unmanned.reported_until_sec && detected.any()) {
                    sensor.unmanned.reported_id = target.id;
                    sensor.unmanned.reported_until_sec = sim_time + game_unmanned::REPORT_SEC;
                }
                for (const auto& hit : detected.radar)
                    report.radar_sources.push_back({&sensor, &sensor.radars[hit.radar_index],
                        d, hit.observation.detection_probability});
                remember_sonar_contact(sensor.id, target.id, detected);
                if (target.land_base) { report.fresh.esm.insert(report.fresh.esm.end(), detected.esm.begin(), detected.esm.end()); continue; }
                report.fresh.append(detected);
                for (const int receiver_id : detected.esm_missed_receivers)
                    missed_esm.push_back({sensor.id, receiver_id});
            }

            auto& platform_logs = platform_contacts[viewer_side];
            game_sensor_evidence::record_target(platform_logs, target.id, report.fresh);
            game_sensor_evidence::invalidate_missed_esm(
                platform_logs, target.id, report.fresh.esm, entities, sim_time, missed_esm);
            side_reports.push_back(std::move(report));
        }
    }
    return reports;
}

// Complete each phase globally before starting the next.
void Simulation::evaluate_sensors() {
    last_contact_phases.clear();
    last_contact_phases.push_back(ContactProcessingPhase::DetectionAndEvidence);
    const auto reports = collect_detection_evidence();
    last_contact_phases.push_back(ContactProcessingPhase::IndividualPlatformKnowledge);
    game_platform_knowledge::process(platform_contacts, contact_designators, entities, sim_time);
    last_contact_phases.push_back(ContactProcessingPhase::SideKnowledgeAndFusion);
    const auto shared = prepare_side_knowledge(reports);
    last_contact_phases.push_back(ContactProcessingPhase::TrackManagement);
    process_side_contacts(shared);
    // Attach already assessed side knowledge to existing/new contacts.
    // Preserve legacy event ordering and manual affiliation.
    apply_side_knowledge(Side::Blue, shared.at(Side::Blue).knowledge, blue_contacts);
    apply_side_knowledge(Side::Red, shared.at(Side::Red).knowledge, red_contacts);
    apply_side_knowledge(Side::Neutral, shared.at(Side::Neutral).knowledge, neutral_contacts);
    chart_bases();
    trace_contact_reports(shared);
}
