// Detection. The detection phase: conditions between two units, then every sensor, then the evidence (GR-014).
// Part of class Simulation (sim_core.hpp).
#include "../geo.hpp"
#include "sim_core.hpp"

static constexpr double LAND_COUNTS_WITHIN = 2.0; // Times the horizon: receivers hear beyond it (GR-020).

const LandSight& Simulation::sight_over_land() const {
    const std::pair<const void*, const void*> maps{land_heights.get(), coastline.get()};
    if (!land_sight || land_sight_of != maps) { land_sight = std::make_shared<LandSight>(land_heights, coastline); land_sight_of = maps; }
    return *land_sight;
}

// GR-022.
bool Simulation::land_stops_sound(geo::Place a, geo::Place b) const {
    return land_heights && sight_over_land().stops_sound(a, b);
}

// GR-120: heights as the horizon has them (GR-001). Legacy aircraft without a height, and boats below, have no line to block.
bool Simulation::land_between(const Entity& a, const Entity& b) const {
    if (!land_heights) return false;
    const auto height = [&](const Entity& e) -> std::optional<double> {
        switch (e.vertical.domain) {
            case OperatingDomain::Air: return e.vertical.altitude_m;
            case OperatingDomain::Surface: return game_horizon_catalog.height_m(e.game_horizon_category);
            case OperatingDomain::Periscope: return game_horizon_catalog.height_m(GameHorizonCategory::VeryLow);
            case OperatingDomain::Submerged: break;
        }
        return std::nullopt;
    };
    auto from = height(a), to = height(b);
    if (!from || !to) return false;
    sight_over_land();
    if (a.land_base) *from += land_sight->highest_near_m(geo::place(a));
    if (b.land_base) *to += land_sight->highest_near_m(geo::place(b));
    return land_sight->blocked(geo::place(a), *from, geo::place(b), *to, game_surface_horizon_scale_nm);
}

// GR-014 2.1: what lies between two units, before any sensor looks. Each kind of sensor adds its own.
GameDetectionEnvironment Simulation::evaluate_detection_environment(
        const Entity& observer, const Entity& target) const {
    const auto horizon = GameSensorEnvironment::evaluate_horizon(
        observer.vertical, observer.game_horizon_category,
        target.vertical, target.game_horizon_category,
        game_horizon_catalog, game_surface_horizon_scale_nm);
    const auto terrain = game_sensor_environment.terrain_factors(
        geo::place(observer), geo::place(target), horizon.near_surface_pair);
    GameDetectionEnvironment result{observer.vertical.domain, target.vertical.domain, horizon.applicable,
        terrain.radar, terrain.esm,
        horizon.limit_nm};
    result.sea_state = sea_state;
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
    result.relative_bearing_deg = std::remainder(
        geo::bearing(observer, target) -
            observer.heading_deg, 360.0);
    if (target.vertical.domain == OperatingDomain::Air && !target.is_missile) {
        const auto company = std::count_if(entities.begin(), entities.end(), [&](const Entity& other) {
            return other.alive && !other.is_missile && other.side == target.side &&
                other.vertical.domain == OperatingDomain::Air && distance(other, target) <= 1.0;
        });
        result.radar_size_step = company >= 9 ? 2 : company >= 3 ? 1 : 0;
        result.visual_group = 1 + result.radar_size_step;
    }
    if (target.vertical.domain == OperatingDomain::Surface && !target.land_base && !target.is_missile)
        result.radar_size_step = game_damage::damaged_signature_step(
            target.displacement_t > 0.0 && target.radar_signature > radar_signature_for_hull(target.displacement_t, target.is_submarine),
            target.dp, target.max_dp);
    radar_conditions(observer, target, horizon, result);
    if (!jammers_on.empty() && !observer.radars.empty()) { // GR-123.
        result.jamming_noise = radar_noise(observer, geo::bearing(observer, target));
        result.noise_per_generation = jamming_rules.per_generation;
    }
    if (!chaff_lanes.empty()) {
        result.chaff_between = chaff_between(observer, target);
        result.sees_through_chaff_from = jamming_rules.doppler_generation;
        result.through_chaff_share = jamming_rules.doppler_share;
    }
    sonar_conditions_between(observer, target, result);
    // Farther off than any wave bends round the Earth, nobody needs to look for hills.
    const double nm = distance(observer, target);
    result.land_between = nm <= LAND_COUNTS_WITHIN * std::max({result.horizon_nm, result.ducted_horizon_nm, result.targeting_horizon_nm}) && land_between(observer, target);
    if (result.land_between) {
        result.radar_terrain = result.esm_terrain = 0.0;
        result.horizon_nm = result.ducted_horizon_nm = result.targeting_horizon_nm = 0.0; // For radio and guidance, which ask for no more than this.
    }
    sight_conditions(observer, target, terrain.radar > 0.0 && !result.land_between, result);
    return result;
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
    listen_for_sinking(availability);
    mind_buoys();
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
                if (!sensor.alive || sensor.is_missile || sensor.damage.abandoned() || sensor.side != viewer_side) continue;
                const bool only_recorded = sensor.unmanned.fitted && (!sensor.unmanned.link || !may_report(sensor, target.id)); // Nobody receives it.
                const double d = distance(sensor, target);
                const auto environment = evaluate_detection_environment(sensor, target);
                auto pair_availability = game_sensor_availability::evaluate_pair(
                    environment, target.is_submarine || target.munition.kind == Munition::Torpedo);
                pair_availability.audible_aircraft = environment.target_low && !target.is_missile;
                auto detected = game_sensor_detection::evaluate_pair(
                    sensor, target, d, sim_time, environment, pair_availability, availability);
                limit_sonar_contacts(sensor, target, d, detected);
                feel_for_steel(sensor, target, d, detected);
                look_for_heat(sensor, target, d, environment, detected);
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

            hear_through_buoys(viewer_side, target, availability.sonar_emissions, report.fresh);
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
    exchange_reports();
    deliver_held_orders();
    trace_contact_reports(shared);
}
