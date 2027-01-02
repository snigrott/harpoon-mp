// Sonar, the part that needs the game: water, arrays, masking, operators, EMCON orders, range
// rings and loading. See sonar.hpp.
#include "../geo.hpp"
#include "sim_core.hpp"

namespace { constexpr double SONAR_FULL_NOTICE_SEC = 900.0; }

// GR-022: the water between two units, and what the operators already know.
void Simulation::sonar_conditions_between(const Entity& observer, const Entity& target, GameDetectionEnvironment& result) const {
    result.thermal_layer = thermal_layer;
    result.sonar = sonar_conditions;
    set_water_between(result.sonar, observer.lon, observer.lat, target.lon, target.lat);
    result.sonar.land_between = !observer.sonars.empty() && !target.land_base && land_stops_sound(geo::place(observer), geo::place(target));
    if (const auto memory = sonar_memory.find({observer.id, target.id}); memory != sonar_memory.end()) {
        const auto turn = [&](double time) {
            return sonar_sensor::turn_of(target.id, observer.id, time);
        };
        const auto& held = memory->second;
        result.sonar.alerted = held.last_sec >= 0.0 && turn(held.first_sec) < turn(sim_time) &&
            sim_time - held.last_sec <= game_sonar::ALERTED_FOR_SEC;
        result.sonar.contact_held = held.passive_last_sec >= 0.0 &&
            turn(held.passive_first_sec) < turn(sim_time) &&
            sim_time - held.passive_last_sec <= game_radar_altitude::TACTICAL_TURN_SEC;
    }
    if (!result.sonar.alerted) result.sonar.alerted = told_where_to_listen(observer, target.id); // GR-082.
}

// The sonar rules know one depth. Between two places that is the shallower of the
// two, and for the long paths the shallowest on the way.
void Simulation::set_water_between(game_sonar::Conditions& sonar, double x1, double y1, double x2, double y2) const {
    if (sonar_conditions.water_depth_m > 0.0 || !sea_depths) return;
    const double here = water_depth_m(x1, y1), there = water_depth_m(x2, y2);
    sonar.water_depth_m = here > 0.0 && there > 0.0 ? std::min(here, there) : std::max(here, there);
    sonar.path_depth_m = here > 0.0 && there > 0.0 ? sonar.water_depth_m : 0.0;
    if (sonar.path_depth_m < game_sea_floor::LONG_PATH_MIN_M) return;
    const geo::Place from{x1, y1}, to{x2, y2};
    const double range = geo::distance(from, to);
    const int steps = std::min(game_sea_floor::MAX_SAMPLES, static_cast<int>(range / game_sea_floor::SAMPLE_NM));
    for (int i = 1; i < steps && sonar.path_depth_m >= game_sea_floor::LONG_PATH_MIN_M; ++i)
        if (const auto at = geo::between(from, to, static_cast<double>(i) / steps); true)
            sonar.path_depth_m = std::min(sonar.path_depth_m, water_depth_m(at.lon, at.lat));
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
    const double water = water_depth_m(platform.lon, platform.lat);
    return water <= 0.0 || water > game_acoustic_layer::array_depth_m(thermal_layer, true, platform.is_submarine, platform.vertical.depth_m);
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
                if ((!other.alive && !game_sinking::breaking_up(other, sim_time)) || other.is_missile || other.id == sensor.id ||
                    other.vertical.domain == OperatingDomain::Air) continue;
                const double range = distance(sensor, other);
                const double chance = sonar_sensor::passive_look(sensor, other, sonar, range,
                    sim_time, evaluate_detection_environment(sensor, other), availability.sonar_emissions).direct;
                if (chance > 0.0)
                    contacts.push_back({&other, sensor_common::true_bearing_deg(sensor, other), range, chance});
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

// GR-080: who hears a hull go down, as any other noise in the water.
void Simulation::listen_for_sinking(const game_sensor_availability::Phase& availability) {
    for (Entity& hull : entities) {
        if (!game_sinking::breaking_up(hull, sim_time)) continue;
        for (const Entity& listener : entities) {
            if (!listener.alive || listener.is_missile || listener.side == hull.side || listener.sonars.empty() ||
                (listener.unmanned.fitted && (!listener.unmanned.link || !may_report(listener, hull.id))) ||
                std::count(hull.heard_going_down.begin(), hull.heard_going_down.end(), listener.id)) continue;
            const double range = distance(listener, hull);
            const auto environment = evaluate_detection_environment(listener, hull);
            const auto pair = game_sensor_availability::evaluate_pair(environment, hull.is_submarine);
            for (const auto& sonar : listener.sonars)
                if (const auto heard = sonar_sensor::detect_passive(listener, hull, sonar, range, sim_time,
                        environment, pair, availability.sonar_emissions, availability.masked_sonar)) {
                    hull.heard_going_down.push_back(listener.id);
                    learn_of_sinking(listener, hull, *heard);
                    break;
                }
        }
    }
}

// 6.4: the operators and their computers follow only so many contacts. The nearest, which are the
// loudest, count; one that is held gives way only to one clearly nearer. Torpedoes are always heard,
// and so is somebody's active sonar.
void Simulation::limit_sonar_contacts(Entity& sensor, const Entity& target, double range_nm, game_sensor_detection::PairDetections& detected) {
    if (target.is_missile || target.land_base) return;
    const auto followed = [](const SonarObservation& heard) { return heard.kind != SonarObservationKind::AcousticIntercept; };
    if (detected.active_sonar.empty() && std::none_of(detected.passive_sonar.begin(), detected.passive_sonar.end(), followed)) return;
    auto& held = sensor.sonar_contacts;
    std::erase_if(held, [&](const auto& c) { return sim_time - c.last_sec > game_radar_altitude::TACTICAL_TURN_SEC; });
    auto place = std::find_if(held.begin(), held.end(), [&](const auto& c) { return c.target_id == target.id; });
    if (place == held.end() && held.size() >= static_cast<size_t>(tracking.sonar_contacts_of(sensor.combat_generation))) {
        place = std::max_element(held.begin(), held.end(), [](const auto& a, const auto& b) { return a.range_nm < b.range_nm; });
        if (place == held.end() || range_nm > 0.8 * place->range_nm) {
            detected.active_sonar.clear();
            std::erase_if(detected.passive_sonar, followed);
            if (sensor.sonar_full_sec < 0.0 || sim_time - sensor.sonar_full_sec > SONAR_FULL_NOTICE_SEC) {
                sensor.sonar_full_sec = sim_time;
                queue_side_event(sensor.side, std::string("SONAR: ") + sensor.name + " hears more than it can follow; it keeps the nearest " +
                    std::to_string(tracking.sonar_contacts_of(sensor.combat_generation)));
            }
            return;
        }
    } else if (place == held.end()) place = held.emplace(held.end());
    *place = {target.id, sim_time, range_nm};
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

// The range for a 50% chance, as the rulebook lists it.
Simulation::RingRange Simulation::sonar_ring(const Entity& e, const SonarSensorRuntime& sonar, bool active) const {
    if (e.damage.power_out) return {};
    RingRange ring;
    ring.basis = sonar.submarine_search ? RangeBasis::Submarine : RangeBasis::Ship;
    ring.nominal_nm = active ? sonar.active_range_nm : sonar.acoustic_intercept ? 0.0 : sonar.passive_range_nm;
    if (ring.nominal_nm <= 0.0 || !sonar_array_ready(e, sonar)) return ring;
    Entity target{};
    target.side = e.side; target.lon = e.lon; target.lat = e.lat;
    target.heading_deg = 45.0; // Neither end-on nor broadside.
    target.speed_kts = RING_CONTACT_KTS;
    target.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Medium;
    target.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Noisy;
    if (ring.basis == RangeBasis::Submarine) {
        target.is_submarine = true;
        target.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Quiet;
        target.vertical.domain = OperatingDomain::Submerged;
        target.vertical.depth_m = game_acoustic_layer::array_depth_m(thermal_layer,
            sonar_streamed(sonar.array_type), e.is_submarine, e.vertical.depth_m); // Same side of the layer.
    }
    const auto environment = ring_environment(e, target);
    const double own_speed = sonar_sensor::searcher_speed(e, sonar);
    ring.current_nm = !active
        ? sonar_sensor::passive_look(e, target, sonar, 0.0, sim_time, environment, {}).half_range_nm
        : game_sonar::blind(own_speed) ? 0.0
        : sonar_sensor::active_half_range_nm(e, target, sonar.active_range_nm, sonar.band,
            sonar_streamed(sonar.array_type), own_speed, environment);
    return ring;
}

namespace sonar_sensor {

// Passive-only arrays remain passive receivers and are never rewritten.
void order_emcon(Entity& ship, EmconMode mode, bool every_one) {
    for (auto& sonar : ship.sonars) {
        if (!sonar.active_capable || (sonar.mode_overridden && !every_one)) continue;
        sonar.mode_overridden = false;
        if (sonar.operating_mode != mode) sonar.emcon_elapsed_sec = 0.0;
        sonar.operating_mode = mode;
        sonar.active_emitting = mode == EmconMode::Active ||
            (mode == EmconMode::Intermittent && sonar.emcon_period_sec > 0.0 && sonar.emcon_duration_sec >= sonar.emcon_period_sec);
    }
}

void order_emcon(const Entity& ship, SonarSensorRuntime& sonar, EmconMode mode) {
    sonar.mode_overridden = mode != ship.sonar_followed;
    if (sonar.operating_mode == mode) return;
    sonar.operating_mode = mode; sonar.emcon_elapsed_sec = 0.0;
    sonar.active_emitting = sonar.active_capable && mode == EmconMode::Active;
}

static void read_ratings(const nlohmann::json& attributes, SonarSensorRuntime& runtime) {
    const std::string which = "sonar " + std::to_string(runtime.sensor_id);
    if (!attributes.contains("sonar") || !attributes.at("sonar").is_object())
        throw std::runtime_error(which + " needs game_attributes.sonar (GR-022)");
    const auto& ratings = attributes.at("sonar");
    const auto positive = [&](const nlohmann::json& value) {
        const double number = value.get<double>();
        if (!std::isfinite(number) || number <= 0.0) throw std::runtime_error(which + " has an invalid range");
        return number;
    };
    runtime.generation = ratings.at("generation").get<int>();
    if (runtime.generation < 1 || runtime.generation > 7)
        throw std::runtime_error(which + " generation must be 1 to 7");
    runtime.mounting = game_sonar::parse_mounting(ratings.value("mounting", std::string("all_round")));
    runtime.high_speed_array = ratings.value("high_speed_array", false);
    if (runtime.active_capable) {
        runtime.active_range_nm = positive(ratings.at("active_range_nm"));
        runtime.band = game_sonar::parse_band(ratings.at("active_band").get<std::string>());
    }
    const auto passive = ratings.value("passive_range_nm", nlohmann::json::object());
    for (const auto& [band, half_range] : passive.items()) {
        runtime.passive_bands.push_back({game_sonar::parse_band(band), positive(half_range)});
        runtime.passive_range_nm = std::max(runtime.passive_range_nm, runtime.passive_bands.back().half_range_nm);
    }
    if (runtime.passive_capable && !runtime.acoustic_intercept && runtime.passive_bands.empty())
        throw std::runtime_error(which + " is passive but lists no passive_range_nm");
    if (!runtime.active_capable && !runtime.passive_bands.empty()) runtime.band = runtime.passive_bands.front().band;
}

void fit(Entity& ent, const nlohmann::json& sensor) {
    const auto ga = sensor.value("game_attributes", nlohmann::json::object());
    const int sensor_id = sensor.at("sensor_id").get<int>();
    const double range = optional_number(ga, "max_range_nm", 0.0);
    SonarSensorRuntime runtime{};
    runtime.sensor_id = sensor_id;
    runtime.active_capable = ga.value("active", false);
    runtime.passive_capable = ga.value("passive", false);
    const auto source = sensor.value("source_parameters", nlohmann::json::object());
    const double interval = optional_number(source, "scan_interval_sec", 1.0);
    if (!std::isfinite(interval) || interval <= 0.0 ||
        !std::isfinite(range) || range < 0.0)
        throw std::runtime_error("invalid sonar range or scan interval for sensor " + std::to_string(sensor_id));
    runtime.scan_interval_sec = interval;
    runtime.bearing_error_deg = optional_number(ga, "bearing_error_deg", 1.0);
    if (!std::isfinite(runtime.bearing_error_deg) ||
        runtime.bearing_error_deg <= 0.0 || runtime.bearing_error_deg >= 90.0)
        throw std::runtime_error("invalid sonar bearing_error_deg for sensor " + std::to_string(sensor_id));
    const auto capabilities = source.value("capabilities", nlohmann::json::array());
    auto has_capability = [&](const char* value) {
        return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
    };
    runtime.surface_search = has_capability("surface_search");
    runtime.submarine_search = has_capability("submarine_search");
    runtime.acoustic_intercept = has_capability("acoustic_intercept");
    if (!runtime.surface_search && !runtime.submarine_search && !runtime.acoustic_intercept)
        throw std::runtime_error("sonar " + std::to_string(sensor_id) + " names nothing it can hear in source_parameters.capabilities");
    if (has_capability("hull_mounted")) runtime.array_type = SonarArrayType::Hull;
    else if (has_capability("towed_array")) runtime.array_type = SonarArrayType::Towed;
    else if (has_capability("flank_array")) runtime.array_type = SonarArrayType::Flank;
    else if (has_capability("variable_depth")) runtime.array_type = SonarArrayType::VariableDepth;
    else if (has_capability("dipping")) runtime.array_type = SonarArrayType::Dipping;
    else if (has_capability("sonobuoy")) runtime.array_type = SonarArrayType::Sonobuoy;
    read_ratings(ga, runtime);
    runtime.can_range_passively = ga.value("passive_ranging", false);
    const std::string sonar_name = sensor.value("name", std::string("Sonar"));
    std::snprintf(runtime.name, sizeof(runtime.name), "%s", sonar_name.c_str());
    ent.sonars.push_back(runtime);
    if (runtime.active_capable)
        ent.active_sonar_range_nm = std::max(ent.active_sonar_range_nm, runtime.active_range_nm);
}

void start_emcon(Entity& ent, const nlohmann::json& emcon, const std::string& name) {
    const std::string sonar_mode = emcon.value("sonar", std::string("passive"));
    const double sonar_period = emcon.value("sonar_period_sec", 60.0);
    const double sonar_on = emcon.value("sonar_on_sec", 30.0);
    if (sonar_mode != "active" && sonar_mode != "passive" &&
        sonar_mode != "intermittent")
        throw std::runtime_error("invalid sonar EMCON mode for unit " + name + ": " + sonar_mode);
    if (!std::isfinite(sonar_period) || !std::isfinite(sonar_on) ||
        sonar_period <= 0.0 || sonar_on <= 0.0 || sonar_on > sonar_period)
        throw std::runtime_error("invalid intermittent sonar timing for unit " + name);
    const auto sonar_overrides = emcon.value("sonars", nlohmann::json::object());
    if (!sonar_overrides.is_object())
        throw std::runtime_error("emcon.sonars must be an object keyed by physical sensor ID for unit " + name);
    auto parse_sonar_mode = [&](const std::string& mode) {
        if (mode == "active") return EmconMode::Active;
        if (mode == "passive") return EmconMode::Passive;
        if (mode == "intermittent") return EmconMode::Intermittent;
        throw std::runtime_error("invalid sonar EMCON mode for unit " + name + ": " + mode);
    };
    std::set<std::string> matched_sonar_overrides;
    for (auto& sonar : ent.sonars) {
        const std::string sensor_key = std::to_string(sonar.sensor_id);
        const std::string selected_mode = sonar_overrides.value(
            sensor_key, sonar_mode);
        if (sonar_overrides.contains(sensor_key))
            matched_sonar_overrides.insert(sensor_key);
        const EmconMode sonar_operating_mode = parse_sonar_mode(selected_mode);
        sonar.operating_mode = sonar_operating_mode;
        sonar.mode_overridden = sonar_overrides.contains(sensor_key);
        sonar.emcon_period_sec = sonar_period;
        sonar.emcon_duration_sec = sonar_on;
        sonar.emcon_elapsed_sec = 0.0;
        sonar.active_emitting = sonar.active_capable &&
            (sonar_operating_mode == EmconMode::Active ||
             (sonar_operating_mode == EmconMode::Intermittent &&
              sonar_on == sonar_period));
    }
    if (matched_sonar_overrides.size() != sonar_overrides.size())
        throw std::runtime_error("emcon.sonars references an unknown physical sonar ID for unit " + name);
    ent.sonar_followed = parse_sonar_mode(sonar_mode);
}

} // namespace sonar_sensor
