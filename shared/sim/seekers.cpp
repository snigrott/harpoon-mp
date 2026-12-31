// Missiles that home on a radar (GR-115), and salvos in which one flies ahead (GR-116).
#include "sim_core.hpp"
#include "geo.hpp"
#include <map>
#include <tuple>

// ---- GR-115: anti-radiation missiles ----

bool Simulation::hears_radar(const Entity& missile, const Entity& target) const {
    if (!target.alive || !target.has_current_radar_emission()) return false;
    const double range = distance(missile, target);
    if (range > weapon_rules.radar_hears_nm || (range > 0.5 && std::abs(std::remainder(heading_to(missile, target.lon, target.lat) - missile.heading_deg, 360.0)) > game_missile_guidance::SEEKER_HALF_ANGLE_DEG)) return false;
    const auto path = evaluate_detection_environment(missile, target);
    return path.electromagnetic_path && range <= path.horizon_nm;
}

// It flies at the radar it was fired at while that transmits. One of the second generation remembers where it was.
void Simulation::steer_to_radar(Entity& missile, double dt_sec) {
    auto& launch = missile.missile_launch;
    Entity* target = find_by_id(missile.fired_at_id);
    if (sim_time + 1e-9 >= missile.munition.next_seeker_scan_sec) {
        missile.munition.next_seeker_scan_sec = sim_time + 1.0;
        if (target && hears_radar(missile, *target)) {
            if (!missile.radar_known || missile.radar_silent)
                log_event("SEEKER LOCK: #%u %s hears the radar of #%u %s at %.1f nm", missile.id, missile.name, target->id, target->name, distance(missile, *target));
            missile.radar_known = true; missile.radar_silent = false;
            missile.target_id = target->id;
            launch.aim_lon = target->lon; launch.aim_lat = target->lat;
            launch.bearing_only = launch.aim_reached = false;
        } else if (missile.radar_known && !missile.radar_silent) {
            missile.radar_silent = true;
            const bool remembers = missile.missile_seeker.generation >= 2;
            if (!remembers) { launch.aim_reached = true; missile.target_id = 0; }
            log_event("SEEKER LOST LOCK: #%u %s: the radar is silent%s", missile.id, missile.name, remembers ? "; it goes where it was" : "");
        }
    }
    if (launch.bearing_only || launch.aim_reached) return; // Straight on, listening.
    const double left = geo::distance(missile, geo::aim(launch)), step = std::max(0.25, missile.speed_kts * dt_sec / 3600.0);
    if (left > step) {
        missile.heading_deg = game_flight::turn_towards(missile.heading_deg, heading_to(missile, launch.aim_lon, launch.aim_lat), game_missile_flight::turn_rate(missile.speed_kts) * dt_sec);
        return;
    }
    launch.aim_reached = true;
    if (!missile.radar_known) return; // Where the target was thought to be, and nothing to hear.
    missile.alive = false;
    if (target && target->alive && distance(missile, *target) <= step + 0.25) burst_over_radar(missile, *target);
    else side_weapon_event(missile.side, std::string("WEAPON MISS: ") + missile.name + " found no radar where it had been");
}

// It bursts above: fragments for the radar, no damage to the hull (7.4.2). Jammers and decoys do not matter.
void Simulation::burst_over_radar(Entity& missile, Entity& target) {
    const double chance = weapon_rules.radar_hit * (missile.radar_silent ? weapon_rules.radar_silent : 1.0);
    const bool hit = weapon_roll(missile, target.id, 30) < chance;
    const SideContact* contact = contact_for(missile.side, target.id);
    const std::string known = contact ? name_known(*contact) : std::string("its target");
    log_event("ANTI-RADIATION %s: #%u %s vs #%u %s (Ph %.0f%%%s)", hit ? "HIT" : "MISS", missile.id, missile.name, target.id, target.name, chance * 100.0, missile.radar_silent ? ", silent" : "");
    side_weapon_event(missile.side, (hit ? "WEAPON IMPACT: " : "WEAPON MISS: ") + std::string(missile.name) + (hit ? " burst over " : " missed ") + known);
    if (!hit || target.radars.empty()) return;
    using game_critical_hits::Hit;
    if (target.damage.sensors_fitted < 0) target.damage.sensors_fitted = sensor_count(target);
    // The first hit is a radar that is on the air.
    auto radar = std::find_if(target.radars.begin(), target.radars.end(), [&](const RadarSensorRuntime& r) { return radar_sensor::transmitting(target, r); });
    if (radar == target.radars.end()) radar = target.radars.begin();
    std::vector<std::string> report{std::string(radar->name) + " lost"};
    target.radars.erase(radar);
    sensors_changed(target);
    fragments(target, game_critical_hits::airburst_hits(missile.warhead_kg, damage_die(target, 6)) - 1, std::move(report));
}

// What bursts above a unit or sweeps over it breaks what stands in the open.
void Simulation::fragments(Entity& target, int hits, std::vector<std::string> report) {
    using game_critical_hits::Hit;
    if (target.damage.sensors_fitted < 0) target.damage.sensors_fitted = sensor_count(target);
    double secondary_dp = 0.0;
    for (int n = 0; n < hits && target.alive; ++n) {
        const Hit what = game_critical_hits::roll(game_critical_hits::Column::Airburst, damage_die(target, 100));
        if (target.land_base) { // GR-052: a base has nothing else yet that fragments could break.
            if (what != Hit::Sensor || target.radars.empty()) continue;
            report.push_back(std::string(target.radars.back().name) + " lost");
            target.radars.pop_back();
            sensors_changed(target);
        } else if (what == Hit::Weapon || (what == Hit::FlightDeck && !target.aviation_ship())) hit_weapon(target, secondary_dp, report);
        else apply_critical_hit(target, what, 1.0, false, secondary_dp, report);
    }
    std::string text;
    for (auto item = report.begin(); item != report.end(); ++item)
        if (std::find(report.begin(), item, *item) == item) text += (text.empty() ? "" : ", ") + *item;
    tell_damage(target, "DAMAGE", "fragments: " + (text.empty() ? std::string("nothing important hit") : text));
    if (secondary_dp > 0.0) apply_hull_damage(target, secondary_dp, "Explosions");
}

// ---- GR-116: one of a salvo flies ahead ----

// The leader has its radar on from early on, high up. What it sees goes to the others, which stay silent until they are
// close. If it is shot down, the next one takes over.
void Simulation::lead_salvos() {
    namespace guidance = game_missile_guidance;
    constexpr double SALVO_SEC = 600.0, BLIND_NM = 30.0, TOLD_NM = 20.0; // PROVISIONAL: when they switch on, without and with its word.
    std::map<std::tuple<uint32_t, int, uint32_t>, std::vector<Entity*>> salvos;
    for (Entity& e : entities)
        if (e.alive && e.is_missile && e.salvo_scout && e.missile_guidance == MissileGuidance::Midcourse && !e.missile_launch.seeker_ordered)
            salvos[{e.missile_launcher_id, e.weapon_source_id, e.fired_at_id}].push_back(&e);
    for (auto& [key, salvo] : salvos) {
        const double begun = salvo.front()->missile_launch.launched_sec;
        std::erase_if(salvo, [&](const Entity* e) { return e->missile_launch.launched_sec > begun + SALVO_SEC; });
        auto leader = std::find_if(salvo.begin(), salvo.end(), [](const Entity* e) { return e->scouting; });
        if (leader == salvo.end()) {
            if (salvo.size() < 2) continue; // Alone it has nobody to tell.
            leader = salvo.begin();
            (*leader)->scouting = true;
            log_event("SALVO: #%u %s leads %zu others", (*leader)->id, (*leader)->name, salvo.size() - 1);
        }
        for (Entity* e : salvo) e->missile_seeker.terminal_activation_range_nm = std::min(e->missile_seeker.terminal_activation_range_nm, e->radar_known ? TOLD_NM : BLIND_NM);
        Entity& scout = **leader;
        if (scout.missile_distance_travelled_nm < scout.missile_enable_distance_nm || !scout.missile_launch.path.empty()) continue;
        scout.missile_seeker_emitting = true;
        sensor_common::schedule_scan(scout.missile_seeker, true, sim_time);
        if (!scout.missile_seeker.scan_due) continue;
        double best = std::numeric_limits<double>::infinity();
        geo::Place seen{};
        for (const auto& ship : entities) {
            if (!ship.alive || ship.is_missile || ship.land_base || ship.id == scout.missile_launcher_id) continue;
            const auto look = guidance::seeker_look(scout, ship, evaluate_detection_environment(scout, ship), sim_time);
            if (!look) continue;
            const auto at = geo::ahead(scout, look->measured_bearing_deg, look->measured_range_nm);
            const auto offset = guidance::gate_offset(scout.missile_launch, at.lon, at.lat, sim_time);
            if (offset && *offset < best) { best = *offset; seen = {at.lon, at.lat}; }
        }
        if (!std::isfinite(best)) continue;
        if (!scout.radar_known) side_weapon_event(scout.side, std::string("SALVO: the leading ") + scout.name + " has found a ship and tells the others");
        for (Entity* e : salvo) {
            auto& launch = e->missile_launch;
            if (!launch.path.empty()) continue;
            launch.bearing_only = launch.aim_reached = false;
            launch.aim_lon = seen.lon; launch.aim_lat = seen.lat;
            launch.sigma_nm = 0.5; // PROVISIONAL.
            e->radar_known = true;
        }
    }
}
