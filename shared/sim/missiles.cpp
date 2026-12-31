// Missiles. Missiles in flight: guidance, seekers and hits.
// Part of class Simulation (sim_core.hpp).
#include "../geo.hpp"
#include "sim_core.hpp"

// Climbs before the target and dives onto it. Meanwhile it is no sea-skimmer.
void Simulation::mind_popup(Entity& e, const Entity* target) {
    if (!e.popup) return;
    const auto& launch = e.missile_launch;
    const double left = target ? distance(e, *target)
        : launch.bearing_only || launch.aim_reached ? -1.0 : geo::distance(e, geo::aim(launch));
    if (left < 0.0) return;
    namespace flight = game_missile_flight;
    // Far enough out to be up there when close defence opens fire.
    if (!e.popped && target && left <= flight::POPUP_NM + 1.0) {
        e.popped = true;
        e.vertical.ordered_elevation_m = std::max(flight::POPUP_ALTITUDE_M, altitude_of(e));
        log_event("POP-UP: #%u %s climbs %.1f nm from its target", e.id, e.name, left);
    } else if (e.popped && left <= flight::POPUP_DIVE_NM) e.vertical.ordered_elevation_m = 5.0;
}

// Deterministic, so a replay with the same orders gives the same result.
double Simulation::weapon_roll(const Entity& shot, uint32_t target_id, int salt) const {
    return game_radar_detection_roll(target_id, shot.id, 0x470000 + salt, sim_time);
}

void Simulation::advance_munition(Entity& shot, double dt_sec, double made_good) {
    const double run = shot.speed_kts * dt_sec / 3600.0, step = run * made_good;
    if (shot.munition.kind == Munition::Torpedo && sea_room_nm(shot.lon, shot.lat, shot.heading_deg, step) < step) {
        log_event("WEAPON EXPENDED: #%u %s ran ashore", shot.id, shot.name);
        shot.alive = false;
        return;
    }
    const auto there = geo::ahead(shot, shot.heading_deg, step);
    shot.heading_deg = geo::onward(shot, shot.heading_deg, there);
    geo::put(shot, there);
    shot.missile_distance_travelled_nm += step;
    shot.fuel_remaining_nm -= run;
    if (shot.fuel_remaining_nm <= 0.0) {
        log_event("WEAPON EXPENDED: #%u %s reached the end of its run", shot.id, shot.name);
        shot.alive = false;
    }
}

void Simulation::update_sam(Entity& sam, double dt_sec) {
    namespace rules = game_weapon_employment;
    Entity* target = find_by_id(sam.target_id);
    if (!target || !target->alive) {
        log_event("SAM SELF-DESTRUCT: #%u %s target gone", sam.id, sam.name);
        sam.alive = false;
        return;
    }
    target->low.under_fire_sec = sim_time;
    if (!sam.munition.director_roles.empty()) {
        Entity* launcher = find_by_id(sam.missile_launcher_id);
        // 9.5.1: an aircraft that evades loses what it guides, except missiles with a radar of their own.
        const bool evades = launcher && launcher->throws_off_missile(sim_time);
        if (sam.munition.own_radar && (evades || distance(sam, *target) <= rules::OWN_RADAR_NM)) {
            sam.munition.director_roles.clear(); // From here on it needs nobody.
            log_event("SAM ON ITS OWN RADAR: #%u %s", sam.id, sam.name);
        }
        else if (evades || !launcher || !game_fire_control::has_compatible_director(*launcher,
                sam.munition.director_roles, distance(*launcher, *target),
                heading_to(*launcher, target->lon, target->lat) - launcher->heading_deg)) {
            log_event("SAM GUIDANCE LOST: #%u %s has no director support%s", sam.id, sam.name, evades ? ", its launcher evades" : "");
            side_weapon_event(sam.side, std::string("GUIDANCE LOST: ") + sam.name + " lost director support");
            sam.alive = false;
            return;
        }
    }
    if (Entity* launcher = sam.munition.director_roles.empty() ? nullptr : find_by_id(sam.missile_launcher_id)) {
        mark_director_guiding(*launcher, sam.munition.director_roles, distance(*launcher, *target));
    }
    // The crew notices the radar that guides a missile onto them: the launcher's, or the missile's own at the
    // end. One that only follows them looks like any search. A missile without a radar comes as a surprise.
    if (!target->is_missile && target->vertical.domain == OperatingDomain::Air && !target->unmanned.fitted) {
        const auto& roles = sam.munition.director_roles;
        const bool tracked_only = roles.size() == 1 && roles.front() == "air_tracking";
        const Entity* radar = !roles.empty() && !tracked_only ? find_by_id(sam.missile_launcher_id)
            : roles.empty() && sam.munition.own_radar ? &sam : nullptr;
        if (radar) {
            target->guided_on_until_sec = sim_time + 1.0;
            target->guided_on_deg = heading_to(*target, radar->lon, radar->lat);
        }
    }
    const double closing = (sam.speed_kts + target->speed_kts) * dt_sec / 3600.0;
    if (distance(sam, *target) > std::max(0.1, closing)) {
        sam.heading_deg = heading_to(sam, target->lon, target->lat);
        if (target->vertical.altitude_m)
            sam.vertical.ordered_elevation_m = sam.munition.max_target_altitude_m > 0.0
                ? std::min(*target->vertical.altitude_m, sam.munition.max_target_altitude_m)
                : *target->vertical.altitude_m;
        game_vertical_motion::advance_missile(sam.vertical, units::knots_to_mps(sam.speed_kts), dt_sec,
            sam.speed_kts > 0.0 ? distance(sam, *target) / sam.speed_kts * 3600.0 : -1.0);
        advance_munition(sam, dt_sec);
        return;
    }
    sam.alive = false;
    const bool airborne = target->vertical.domain == OperatingDomain::Air;
    const bool out_of_reach = airborne && sam.munition.max_target_altitude_m > 0.0 &&
        target->vertical.altitude_m.value_or(0.0) > sam.munition.max_target_altitude_m;
    const bool rated = airborne && sam.munition.air_rating;
    double p = out_of_reach ? 0.0 : rated ? air_missile_chance(sam, *target)
        : airborne ? rules::sam_hit_probability(sam.munition.hit_probability,
        target->vertical.altitude_m.value_or(0.0), target->speed_kts, sam.munition.sea_skimmer_capable,
        sam.munition.sea_skimmer_partial)
        : sam.munition.hit_probability;
    const bool evading = airborne && !target->is_missile && target->evades_missile(sim_time);
    if (airborne && !rated && !target->is_missile && !evading && p > 0.0) p = std::max(p, std::min(0.95, p + rules::NOT_EVADING_SAM_BONUS));
    const bool hit = weapon_roll(sam, target->id, 1) < p;
    log_event("SAM %s: #%u %s vs #%u %s (Ph %.0f%%)", hit ? "HIT" : "MISS",
              sam.id, sam.name, target->id, target->name, p * 100.0);
    const SideContact* contact = contact_for(sam.side, target->id);
    side_weapon_event(sam.side, std::string("SAM ") + (hit ? "INTERCEPT: " : "MISS: ") + sam.name + " vs " +
        (contact ? name_known(*contact) : "contact"));
    if (!hit) return;
    if (target->is_missile) {
        target->alive = false;
        side_weapon_event(target->side, std::string("WEAPON LOST: ") + target->name + " shot down");
        strike_with_debris(*target, 0.0);
    } else {
        apply_hull_damage(*target, sam.missile_damage_dp, sam.name, impact_source(sam, *target));
    }
}

// GR-015: advance one seeker-guided missile's state and set its heading.
// Uses the launch solution and this missile's own seeker returns only.
void Simulation::steer_seeker_missile(Entity& missile, double dt_sec) {
    namespace guidance = game_missile_guidance;
    auto& launch = missile.missile_launch;
    auto& seeker = missile.missile_seeker;
    const auto drop_lock = [&](const char* why) {
        if (missile.popped) { // Diving, it has no second chance (7.4.8).
            log_event("MISSILE SPLASH: #%u %s missed after its pop-up (%s)", missile.id, missile.name, why);
            missile.alive = false;
            return;
        }
        log_event("SEEKER LOST LOCK: #%u %s %s; searching", missile.id, missile.name, why);
        missile.missile_guidance = MissileGuidance::Search;
        missile.target_id = 0;
        missile.missile_missed_scans = 0;
    };
    if (missile.scouting) // GR-116: high up with its radar on, until it is as close as the others switch on.
        missile.scouting = missile.missile_guidance == MissileGuidance::Midcourse && guidance::activation_distance(launch, missile.lon, missile.lat,
            missile.missile_distance_travelled_nm, std::numeric_limits<double>::infinity()) > missile.missile_seeker.terminal_activation_range_nm;
    if (missile.missile_guidance == MissileGuidance::Midcourse && missile.missile_seeker_emitting && !missile.scouting) {
        missile.missile_guidance = MissileGuidance::Search;
        if (missile.missile_terminal_speed_kts > 0.0) {
            missile.speed_kts = missile.missile_terminal_speed_kts;
            missile.vertical.ordered_elevation_m = missile.missile_terminal_altitude_m;
        }
        log_event("SEEKER ACTIVE: #%u %s searching after %.1f nm",
                  missile.id, missile.name, missile.missile_distance_travelled_nm);
    }
    if (missile.missile_guidance == MissileGuidance::Terminal) {
        const Entity* target = find_by_id(missile.target_id);
        if (!target || !target->alive) drop_lock("target gone");
        if (!missile.alive) return;
    }

    // Inertial flight over its path to the aim point, or along the launch bearing.
    const double most_turn = game_missile_flight::turn_rate(missile.speed_kts) * dt_sec;
    const auto leg = missile.missile_guidance == MissileGuidance::Terminal ? std::nullopt
        : guidance::follow_path(launch, missile.lon, missile.lat, waypoint_reach_nm(missile, dt_sec));
    if (leg) missile.heading_deg = game_flight::turn_towards(missile.heading_deg, *leg, most_turn);
    else if (missile.missile_guidance != MissileGuidance::Terminal &&
        !launch.bearing_only && !launch.aim_reached) {
        const auto way = geo::offset(missile, geo::aim(launch));
        const double course = way.course();
        // After its last waypoint it may still be turning when it passes the aim point.
        if (way.nm() <= missile.speed_kts * dt_sec / 3600.0 ||
            (way.nm() < 1.0 && std::abs(std::remainder(course - missile.heading_deg, 360.0)) > 90.0)) launch.aim_reached = true;
        else missile.heading_deg = game_flight::turn_towards(missile.heading_deg, course, most_turn);
    }

    sensor_common::schedule_scan(seeker, missile.missile_seeker_emitting, sim_time);
    if (!seeker.scan_due || missile.scouting) return;
    const auto look = [&](const Entity& ship) {
        return guidance::seeker_look(missile, ship,
            evaluate_detection_environment(missile, ship), sim_time);
    };
    if (missile.missile_guidance == MissileGuidance::Terminal) {
        if (const auto hit = look(*find_by_id(missile.target_id))) {
            missile.heading_deg = hit->measured_bearing_deg;
            missile.missile_missed_scans = 0;
        } else if (++missile.missile_missed_scans >= guidance::MAX_MISSED_TRACK_SCANS) {
            drop_lock("after repeated missed scans");
        }
        return;
    }

    // The seeker cannot tell friend, foe or neutral. It takes the return
    // that best matches the launch solution: nearest the aim point, or the
    // first ship along the bearing.
    const Entity* chosen = nullptr;
    double best = std::numeric_limits<double>::infinity(), heading = missile.heading_deg;
    for (const auto& ship : entities) {
        if (!ship.alive || ship.is_missile || ship.land_base || ship.id == missile.missile_launcher_id) continue;
        if (std::find(missile.passed_ids.begin(), missile.passed_ids.end(), ship.id) != missile.passed_ids.end()) continue; // GR-059.
        const auto hit = look(ship);
        if (!hit) continue;
        const auto seen = geo::ahead(missile, hit->measured_bearing_deg, hit->measured_range_nm);
        const auto offset = guidance::gate_offset(launch, seen.lon, seen.lat, sim_time);
        if (!offset) continue;
        const double score = launch.bearing_only ? hit->measured_range_nm : *offset;
        if (score < best) { chosen = &ship; best = score; heading = hit->measured_bearing_deg; }
    }
    if (!chosen) return;
    if (land_draws(seeker, geo::place(missile), missile.heading_deg, {chosen->lon, chosen->lat})) { // GR-088.
        log_event("SEEKER DRAWN TO LAND: #%u %s near #%u %s", missile.id, missile.name, chosen->id, chosen->name);
        side_weapon_event(missile.side, std::string("WEAPON LOST: ") + missile.name + " went for land near its target");
        missile.alive = false;
        return;
    }
    if (takes_the_lure(missile, *chosen)) return; // GR-123.
    missile.missile_guidance = MissileGuidance::Terminal;
    missile.target_id = chosen->id;
    missile.missile_missed_scans = 0;
    missile.heading_deg = heading;
    log_event("SEEKER LOCK: #%u %s acquired #%u %s at %.1f nm", missile.id, missile.name,
              chosen->id, chosen->name, distance(missile, *chosen));
}

// Harpoon V 7.4.1: a launcher can only steer against what is within its radar horizon.
bool Simulation::within_radio_horizon(const Entity& launcher, const Entity& target) const {
    const auto path = evaluate_detection_environment(launcher, target);
    return target.land_base || (path.electromagnetic_path && distance(launcher, target) <= path.horizon_nm);
}

// GR-015: the launcher steers it by its side's track of the target, never by the true
// position. Without launcher or track it flies on to the last place it was sent to.
bool Simulation::steer_by_command(Entity& missile, double dt_sec) {
    namespace guidance = game_missile_guidance;
    auto& launch = missile.missile_launch;
    if (dt_sec > 0.0)
        if (const auto leg = guidance::follow_path(launch, missile.lon, missile.lat, waypoint_reach_nm(missile, dt_sec))) {
            missile.heading_deg = game_flight::turn_towards(missile.heading_deg, *leg, game_missile_flight::turn_rate(missile.speed_kts) * dt_sec);
            return true;
        }
    const Entity* target = find_by_id(missile.target_id);
    if (target && target->alive && missile.munition.infrared && dt_sec > 0.0 && distance(missile, *target) <= guidance::INFRARED_RANGE_NM) {
        const double bearing = heading_to(missile, target->lon, target->lat);
        if (std::abs(std::remainder(bearing - missile.heading_deg, 360.0)) <= guidance::INFRARED_HALF_ANGLE_DEG) {
            missile.heading_deg = bearing;
            return true;
        }
    }
    const Entity* launcher = find_by_id(missile.missile_launcher_id);
    const SideContact* track = contact_for(missile.side, missile.target_id);
    const bool steered = launcher && launcher->alive && track && !launcher->damage.power_out && target && within_radio_horizon(*launcher, *target) &&
        (track->contact_type == "land" || sim_time - track->last_position_sec <= guidance::COMMAND_TRACK_SEC);
    if (steered) {
        std::tie(launch.aim_lon, launch.aim_lat) = guidance::predicted_aim_point(missile.lon, missile.lat,
            track->estimated_lon, track->estimated_lat, track->motion_known, track->estimated_heading_deg,
            track->estimated_speed_kts, missile.speed_kts);
        launch.aim_reached = false;
    } else if (!missile.missile_missed_scans++ && dt_sec > 0.0) {
        log_event("GUIDANCE LOST: #%u %s flies on without its launcher", missile.id, missile.name);
        side_weapon_event(missile.side, std::string("GUIDANCE LOST: ") + missile.name);
    }
    if (launch.aim_reached) return false;
    const double left = geo::distance(missile, geo::aim(launch));
    if (dt_sec > 0.0 && left <= missile.speed_kts * dt_sec / 3600.0) launch.aim_reached = true;
    if (left > 1e-6) missile.heading_deg = heading_to(missile, launch.aim_lon, launch.aim_lat);
    return steered;
}
