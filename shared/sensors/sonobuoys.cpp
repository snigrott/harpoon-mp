// GR-110: sonobuoys: dropping them, who receives them, and what they hear. Part of class Simulation (sim_core.hpp).
// A buoy is a sonar that stays where it is. What it hears counts as heard by the aircraft that receives its radio.
#include "../geo.hpp"
#include "../sim_core.hpp"

namespace { constexpr uint32_t BUOY_NUMBERS = 0xB0000000u; constexpr int BUOY_SENSOR = 1800000000; constexpr double FARTHEST_NM = 40.0; }

void Simulation::drop_buoy(Entity& aircraft, BuoyKind kind) {
    namespace sb = game_sonobuoys;
    const auto refuse = [&](const char* why) { tell_damage(aircraft, "SONOBUOY", why); };
    if (!aircraft.buoys.fitted() || aircraft.vertical.domain != OperatingDomain::Air) return refuse("carries no sonobuoys");
    // The best of the kind first.
    sb::Type* type = nullptr;
    for (auto& t : aircraft.buoys.types) if (t.kind == kind && t.count > 0 && (!type || t.half_range_nm > type->half_range_nm)) type = &t;
    if (!type) return refuse(kind == BuoyKind::Active ? "has no active sonobuoys left" : "has no passive sonobuoys left");
    if (altitude_of(aircraft) > buoy_settings.highest_m) return refuse("is too high to drop a sonobuoy");
    if (over_land(aircraft)) return refuse("is not over the sea");
    if (sim_time < aircraft.next_buoy_sec) return;
    aircraft.next_buoy_sec = sim_time + buoy_settings.between_sec;
    --type->count;
    sb::Buoy buoy;
    buoy.id = next_buoy++; buoy.side = aircraft.side; geo::put(buoy, geo::place(aircraft));
    buoy.type = *type;
    const double water = water_depth_m(aircraft.lon, aircraft.lat);
    buoy.depth_m = water <= 0.0 || water > 1.2 * buoy_settings.depth_m ? buoy_settings.depth_m : std::min(buoy_settings.shallow_m, 0.8 * water);
    buoy.works_from_sec = buoy.next_scan_sec = sim_time + buoy_settings.works_after_sec;
    buoy.until_sec = sim_time + type->hours * 3600.0;
    buoys.push_back(buoy);
    if (buoys.size() > MAX_BUOY_MARKS) buoys.erase(buoys.begin());
    tell_damage(aircraft, "SONOBUOY", "drops " + type->name + ", " + std::to_string(aircraft.buoys.left(BuoyKind::Passive)) + " passive and " +
        std::to_string(aircraft.buoys.left(BuoyKind::Active)) + " active left");
}

// Once a scan: which buoys work, listen now, and are received by whom.
void Simulation::mind_buoys() {
    std::erase_if(buoys, [&](const auto& b) { return sim_time > b.until_sec; });
    for (auto& b : buoys) {
        b.due = sim_time >= b.next_scan_sec;
        if (!b.due) continue;
        b.next_scan_sec = sim_time + (b.type.kind == BuoyKind::Active ? buoy_settings.pings_sec : buoy_settings.listens_sec);
        geo::put(buoy_ear, geo::place(b));
        double nearest = buoy_settings.radio_nm;
        b.heard_by = 0;
        for (const auto& e : entities) {
            if (!e.alive || e.side != b.side || !e.buoys.fitted() || e.vertical.domain != OperatingDomain::Air) continue;
            const double away = distance(e, buoy_ear);
            if (away <= nearest && within_radio_horizon(e, buoy_ear)) { nearest = away; b.heard_by = e.id; }
        }
    }
}

void Simulation::hear_through_buoys(Side side, const Entity& target, const std::vector<ActiveSonarEmitter>& emissions, game_sensor_evidence::FreshObservations& fresh) {
    if (buoys.empty() || target.land_base || target.vertical.domain == OperatingDomain::Air || (target.is_missile && target.munition.kind != Munition::Torpedo)) return;
    for (auto& b : buoys) {
        if (!b.due || b.side != side) continue;
        const double range = geo::distance(b, target);
        if (range > FARTHEST_NM) continue;
        const bool active = b.type.kind == BuoyKind::Active;
        // It hears as a sonar does that lies still at that depth.
        buoy_ear.id = BUOY_NUMBERS + b.id; buoy_ear.side = side; geo::put(buoy_ear, geo::place(b));
        buoy_ear.vertical.domain = OperatingDomain::Surface; buoy_ear.vertical.depth_m = b.depth_m;
        SonarSensorRuntime sonar;
        sonar.sensor_id = BUOY_SENSOR + static_cast<int>(b.id);
        sonar.array_type = SonarArrayType::Sonobuoy;
        sonar.passive_capable = !active; sonar.active_capable = sonar.active_emitting = active;
        sonar.passive_range_nm = active ? 0.0 : b.type.half_range_nm; sonar.active_range_nm = active ? b.type.half_range_nm : 0.0;
        sonar.band = active ? AcousticBand::MF : AcousticBand::LMF;
        sonar.generation = b.type.generation;
        sonar.bearing_error_deg = buoy_settings.bearing_error_deg;
        sonar.surface_search = sonar.submarine_search = true;
        sonar.scan_due = sonar.active_scan_due = true;
        auto environment = evaluate_detection_environment(buoy_ear, target);
        environment.sonar.land_between = land_stops_sound(geo::place(buoy_ear), geo::place(target));
        const auto pair = game_sensor_availability::evaluate_pair(environment, target.is_submarine || target.munition.kind == Munition::Torpedo);
        if (active && target.is_submarine && !environment.sonar.land_between && range <= 2.0 * b.type.half_range_nm) { // The nearest one counts.
            Entity& boat = *find_by_id(target.id);
            const bool news = sim_time > boat.ping_until_sec;
            if (news || range <= ping_nm[target.id]) { ping_nm[target.id] = range; boat.ping_bearing_deg = heading_to(target, b.lon, b.lat); }
            boat.ping_until_sec = sim_time + buoy_settings.alarm_sec;
            if (news) {
                char text[128]{};
                std::snprintf(text, sizeof(text), "SONAR: %s hears an active sonobuoy, bearing %03.0f", target.name, std::fmod(std::round(boat.ping_bearing_deg), 360.0));
                queue_side_event(target.side, text);
            }
        }
        if (!b.heard_by) continue; // Nobody receives it.
        game_sensor_detection::PairDetections heard;
        if (active) { if (auto hit = sonar_sensor::detect_active(buoy_ear, target, sonar, range, sim_time, environment, pair)) heard.active_sonar.push_back(*hit); }
        else if (auto hit = sonar_sensor::detect_passive(buoy_ear, target, sonar, range, sim_time, environment, pair, emissions, {})) heard.passive_sonar.push_back(*hit);
        if (!heard.any()) continue;
        remember_sonar_contact(buoy_ear.id, target.id, heard);
        b.contact_sec = sim_time;
        for (auto* list : {&heard.active_sonar, &heard.passive_sonar}) for (auto& o : *list) {
            o.observer_id = b.heard_by; o.buoy = b.id;
            if (active) o.range_sigma_nm = std::hypot(o.range_sigma_nm, buoy_settings.place_error_nm);
            else if (!b.type.directional) { // Something is near it. Nothing more.
                o.kind = SonarObservationKind::ActiveEcho;
                o.measured_bearing_deg = 360.0 * game_radar_detection_roll(target.id, buoy_ear.id, 0x71, 0.0);
                o.measured_range_nm = 0.25 * b.type.half_range_nm; o.range_sigma_nm = 0.6 * b.type.half_range_nm; o.bearing_sigma_deg = 90.0;
                fresh.active_sonar.push_back(o);
                continue;
            }
            (active ? fresh.active_sonar : fresh.passive_sonar).push_back(o);
        }
    }
}
