// Torpedoes. Torpedoes, spreads, decoys and weapons that carry a torpedo.
// Part of class Simulation (sim_core.hpp).
#include "../geo.hpp"
#include "sim_core.hpp"
#include "doctrine/assess.hpp"
#include <utility>
#include <cstdio>
#include <string_view>

void Simulation::make_torpedo_body(Entity& torpedo) {
    torpedo.vertical.domain = OperatingDomain::Submerged;
    torpedo.vertical.altitude_m = 0.0;
    torpedo.contact_type = "subsurface";
    torpedo.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Noisy;
    torpedo.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::VerySmall;
}

// GR-040: the share of the run still left stays the same at the new speed.
const TorpedoSetting& Simulation::torpedo_setting(const MunitionProfile& torpedo, TorpedoSpeed speed) {
    return speed == TorpedoSpeed::Fast ? torpedo.fast : speed == TorpedoSpeed::Medium ? torpedo.medium : torpedo.slow;
}

TorpedoSpeed Simulation::torpedo_speed_of(const Entity& torpedo) {
    return torpedo.speed_kts == torpedo.munition.fast.kts ? TorpedoSpeed::Fast
        : torpedo.speed_kts == torpedo.munition.medium.kts ? TorpedoSpeed::Medium : TorpedoSpeed::Slow;
}

bool Simulation::set_torpedo_speed(Entity& torpedo, TorpedoSpeed speed) {
    const auto& to = torpedo_setting(torpedo.munition, speed);
    const auto& from = torpedo_setting(torpedo.munition, torpedo_speed_of(torpedo));
    if (to.kts <= 0.0 || torpedo.speed_kts == to.kts) return false;
    torpedo.fuel_remaining_nm *= to.range_nm / from.range_nm;
    torpedo.speed_kts = to.kts;
    torpedo.passive_acoustic_noise_class = static_cast<PassiveAcousticNoiseClass>(to.noise);
    return true;
}

// GR-048: remembers what a target was doing, to tell later whether it has evaded.
void Simulation::watch_target(MunitionProfile& torpedo, const Entity& target) {
    torpedo.watched_id = target.id;
    torpedo.watched_heading_deg = target.heading_deg;
    torpedo.watched_speed_kts = target.speed_kts;
    torpedo.watched_depth_level = game_acoustic_layer::depth_band(target.vertical.depth_m);
}

bool Simulation::has_evaded(const Entity& torpedo, const Entity& target) {
    namespace rules = game_weapon_employment;
    const auto& watched = torpedo.munition;
    if (watched.watched_id != target.id) return false;
    const double turned = std::remainder(target.heading_deg - watched.watched_heading_deg, 360.0);
    if (follows_wake(torpedo, target)) return rules::evades_wake_homer(target.speed_kts, watched.watched_speed_kts, turned);
    return rules::evades_torpedo(target.speed_kts, watched.watched_speed_kts, turned,
        game_acoustic_layer::depth_band(target.vertical.depth_m) != watched.watched_depth_level);
}

bool Simulation::leaves_wake(const Entity& e) {
    return !e.land_base && e.vertical.domain == OperatingDomain::Surface && e.speed_kts >= game_weapon_employment::WAKE_MIN_TARGET_KTS;
}

bool Simulation::follows_wake(const Entity& torpedo, const Entity& target) { return torpedo.munition.wake_homing && leaves_wake(target); }

// GR-064: another ship that crosses the wake between the torpedo and its target may take the torpedo along.
Entity* Simulation::wake_crossed_by(const Entity& torpedo, const Entity& target, double dt_sec) {
    const auto [bx, by] = geo::offset(torpedo, target);
    for (auto& other : entities) {
        if (other.id == target.id || other.id == torpedo.missile_launcher_id || !other.alive || other.is_missile || !leaves_wake(other)) continue;
        const double run = other.speed_kts * dt_sec / 3600.0;
        const auto [now_x, now_y] = geo::offset(torpedo, other);
        const auto sailed = geo::along(other.course_made_good_deg(), run);
        const double was_x = now_x - sailed.east, was_y = now_y - sailed.north;
        const double now = bx * now_y - by * now_x, was = bx * was_y - by * was_x;
        if ((now > 0.0) == (was > 0.0) || now == was) continue;
        const double t = was / (was - now), x = was_x + t * (now_x - was_x), y = was_y + t * (now_y - was_y);
        const double along = (x * bx + y * by) / std::max(1e-12, bx * bx + by * by);
        if (along > 0.0 && along < 1.0) return &other;
    }
    return nullptr;
}

// GR-064. The attack at the end of the run: a hit, a decoy that takes the torpedo, or a
// miss, after which the torpedo runs on, turns and searches again.
void Simulation::attack_with_torpedo(Entity& torpedo, Entity& target) {
    namespace rules = game_weapon_employment;
    auto& profile = torpedo.munition;
    const bool evaded = has_evaded(torpedo, target), wake = follows_wake(torpedo, target);
    const double decoyed = rules::torpedo_decoy_factor(profile.decoy_generation, profile.guidance_generation);
    double chance = profile.hit_probability;
    bool seduced = false;
    if (wake) { // Only a newer towed decoy sets it off; otherwise it attacks as if there were none.
        seduced = profile.decoy_generation >= 3 && weapon_roll(torpedo, target.id, 7) >= chance * decoyed;
        if (evaded) chance = chance * rules::EVADING_TORPEDO_FACTOR + rules::EVADING_WAKE_BONUS;
    } else if (evaded) chance *= rules::EVADING_TORPEDO_FACTOR;
    const double roll = weapon_roll(torpedo, target.id, 3);
    const bool hit = !seduced && roll < (wake ? chance : chance * decoyed);
    if (!hit && !wake && roll < chance) seduced = true;
    if (seduced) {
        log_event("TORPEDO DECOYED: #%u %s by %s", torpedo.id, torpedo.name, target.name);
        torpedo.alive = false;
        if (profile.decoy_towed) {
            target.towed_decoy_generation = 0;
            side_weapon_event(target.side, std::string("COUNTERMEASURES: ") + target.name + " lost its towed decoy to a torpedo");
        }
        side_weapon_event(torpedo.side, std::string("TORPEDO MISS: ") + torpedo.name + " detonated without hitting");
        return;
    }
    log_event("TORPEDO %s: #%u %s vs #%u %s%s", hit ? "HIT" : "MISS",
              torpedo.id, torpedo.name, target.id, target.name, evaded ? " (evading)" : "");
    side_weapon_event(torpedo.side, std::string(hit ? "TORPEDO HIT: " : "TORPEDO MISS: ") + torpedo.name +
        (hit ? " detonated (damage unconfirmed)" : " passed its target"));
    if (hit) {
        torpedo.alive = false;
        // GR-032: a charge under the keel hurts a ship more than a submarine.
        if (target.is_submarine && profile.submarine_damage_dp > 0.0)
            torpedo.missile_damage_dp = std::max(1, static_cast<int>(std::lround(profile.submarine_damage_dp)));
        apply_hull_damage(target, torpedo.missile_damage_dp, torpedo.name, impact_source(torpedo, target));
        return;
    }
    if (evaded || profile.decoy_generation > 0) ++profile.solution_lost;
    ++profile.reattacks;
    const double water = water_depth_m(target.lon, target.lat);
    const int in_ten = rules::reattack_chance(profile.solution_lost, wake, target.is_submarine && target.anechoic_coating,
        water > 0.0 && water < game_weapon_employment::SHALLOW_WATER_M, profile.guidance_generation);
    profile.lost_target_id = weapon_roll(torpedo, target.id, 8) * 10.0 < in_ten ? 0 : target.id;
    profile.decoy_attempted = false; profile.decoy_generation = 0;
    const double on = wake ? rules::WAKE_REATTACK_NM : rules::REATTACK_NM;
    auto& launch = torpedo.missile_launch;
    launch.path.clear(); launch.bearing_only = false; launch.aim_reached = false;
    geo::put_aim(launch, geo::ahead(torpedo, torpedo.heading_deg, on));
    torpedo.missile_guidance = MissileGuidance::Search;
    torpedo.target_id = 0;
    // 10.2.7: with a wire that is still whole it is steered back at what the boat knows of the target.
    if (std::exchange(profile.wire_trails, false)) {
        profile.wire_guided = weapon_roll(torpedo, target.id, 22) >= torpedo_rules.wire.after_miss;
        side_weapon_event(torpedo.side, std::string("TORPEDO: the wire of ") + torpedo.name + (profile.wire_guided ? " has held; it can be steered back" : " broke after the miss; it goes on by itself"));
        if (profile.wire_guided) profile.lost_target_id = 0; // The boat shows it where to look.
    }
}

bool Simulation::torpedo_can_home(const Entity& torpedo, const Entity& target) const {
    namespace rules = game_weapon_employment;
    if (!target.alive || target.is_missile || target.id == torpedo.missile_launcher_id ||
        target.vertical.domain == OperatingDomain::Air ||
        !rules::lists(torpedo.munition.target_domains, target_domain(target))) return false;
    if (torpedo.munition.max_target_depth_m > 0.0 &&
        target.vertical.depth_m > torpedo.munition.max_target_depth_m) return false;
    return !torpedo.munition.wake_homing_only ||
        (target.vertical.domain == OperatingDomain::Surface && target.speed_kts >= rules::WAKE_MIN_TARGET_KTS);
}

// GR-025: search on the target's side of the layer. Zero without a layer.
double Simulation::torpedo_search_depth_m(const MunitionProfile& torpedo, bool against_submarine, double at_lon, double at_lat) const {
    namespace rules = game_weapon_employment;
    if (thermal_layer == ThermalLayer::None) return 0.0;
    if (!against_submarine && rules::lists(torpedo.target_domains, "surface"))
        return game_vertical_motion::TORPEDO_RUN_DEPTH_M;
    double depth = game_acoustic_layer::layer_depth_m(thermal_layer) + rules::TORPEDO_BELOW_LAYER_M;
    if (torpedo.max_target_depth_m > 0.0) depth = std::min(depth, torpedo.max_target_depth_m);
    const double water = water_depth_m(at_lon, at_lat);
    return water > 0.0 ? std::min(depth, water) : depth;
}

// 7.5.2: above or below the layer, as the player wants. It means nothing without a layer.
void Simulation::order_search_layer(MunitionProfile& torpedo, SearchLayer layer, double at_lon, double at_lat) const {
    if (layer == SearchLayer::Automatic || thermal_layer == ThermalLayer::None || torpedo.straight) return;
    torpedo.search_layer = static_cast<int>(layer);
    const double boundary = game_acoustic_layer::layer_depth_m(thermal_layer);
    double depth = layer == SearchLayer::Above ? std::min(0.5 * boundary, game_vertical_motion::TORPEDO_RUN_DEPTH_M)
        : boundary + game_weapon_employment::TORPEDO_BELOW_LAYER_M;
    if (torpedo.max_target_depth_m > 0.0) depth = std::min(depth, torpedo.max_target_depth_m);
    const double water = water_depth_m(at_lon, at_lat);
    torpedo.search_depth_m = water > 0.0 ? std::min(depth, water) : depth;
}

double Simulation::torpedo_reach_nm(const Entity& torpedo, const Entity& target) const {
    const bool hears = !torpedo.munition.wake_homing_only; // A wake is followed, not heard.
    if (!hears) return torpedo.munition.seeker_range_nm;
    const double water = water_depth_m(target.lon, target.lat);
    return torpedo_rules.seeker.reach_nm(torpedo.munition.seeker_range_nm, torpedo.munition.guidance_generation,
            sonar_sensor::noise_of(target, sim_time).value_or(0), target.is_submarine && target.anechoic_coating,
            water > 0.0 && water < game_weapon_employment::SHALLOW_WATER_M) *
        (game_acoustic_layer::cross_layer(thermal_layer, torpedo.vertical.depth_m, target.vertical.depth_m) ? 0.5 : 1.0);
}

// ---- GR-087: wires, and torpedoes that hear each other ----

void Simulation::lay_wire(Entity& torpedo, const Entity& launcher) {
    auto& profile = torpedo.munition;
    if (!profile.wire_guided) return;
    profile.wire_course_deg = launcher.heading_deg;
    profile.wire_depth_level = game_acoustic_layer::depth_band(launcher.vertical.depth_m);
    if (weapon_roll(torpedo, launcher.id, 20) < torpedo_rules.wire.at_launch) {
        profile.wire_guided = false;
        side_weapon_event(torpedo.side, std::string("TORPEDO: the wire of ") + torpedo.name + " broke at launch; it goes on by itself");
    }
}

// Each period has one throw. The wire breaks as soon as the launcher does what that throw does not allow.
bool Simulation::wire_holds(Entity& torpedo, const Entity* launcher) {
    auto& profile = torpedo.munition;
    const auto& wire = torpedo_rules.wire;
    if (!profile.wire_guided && !profile.wire_trails) return false;
    bool broken = !launcher || !launcher->alive;
    if (!broken && launcher->vertical.domain == OperatingDomain::Air) broken = launcher->speed_kts > wire.helicopter_kts;
    else if (!broken) {
        const long period = static_cast<long>((sim_time - torpedo.missile_launch.launched_sec) / wire.period_sec);
        if (period != profile.wire_period) {
            profile.wire_period = period;
            profile.wire_throw = weapon_roll(torpedo, launcher->id, 21);
        }
        const bool turned = std::abs(std::remainder(launcher->heading_deg - profile.wire_course_deg, 360.0)) > wire.turn_deg ||
            game_acoustic_layer::depth_band(launcher->vertical.depth_m) != profile.wire_depth_level;
        broken = profile.wire_throw < wire.breaks(launcher->speed_kts, turned);
    }
    if (!broken) return true;
    profile.wire_guided = profile.wire_trails = false;
    side_weapon_event(torpedo.side, std::string("TORPEDO: the wire of ") + torpedo.name + " broke; it goes on by itself");
    return false;
}

double Simulation::interference_nm(const MunitionProfile& torpedo) const {
    if (torpedo.straight || torpedo.wake_homing_only) return 0.0;
    return torpedo_rules.search.interference_times * torpedo_rules.seeker.passive_nm(torpedo.seeker_range_nm, torpedo.guidance_generation);
}

// Why the next one has to wait: it would home on one of its kind that is still close. Only what the side itself has fired.
std::string Simulation::torpedo_ahead(const Entity& ship, const WeaponInventoryItem& weapon, Munition kind, double course_deg, double aim_lon, double aim_lat) const {
    const bool carried = kind == Munition::AswCarrier, dropped = carried || ship.vertical.domain == OperatingDomain::Air;
    MunitionProfile next = weapon.payload;
    next.wake_homing_only = weapon.wake_homing_only;
    next.seeker_range_nm = carried ? weapon.payload.payload_seeker_range_nm : weapon.acoustic_seeker_range_nm;
    if (carried) next.guidance_generation = weapon.payload.payload_guidance_generation;
    const double apart = interference_nm(next);
    if (apart <= 0.0) return {};
    const std::string& name = carried ? weapon.payload.payload_name : weapon.name;
    const double x = carried ? aim_lon : ship.lon, y = carried ? aim_lat : ship.lat;
    for (const auto& other : entities) {
        if (!other.alive || !other.is_missile || other.side != ship.side) continue;
        const bool on_its_way = other.munition.kind == Munition::AswCarrier && other.munition.payload_name == name;
        if (!on_its_way && (other.munition.kind != Munition::Torpedo || other.name != name)) continue;
        if (!on_its_way && !dropped && !other.munition.dropped &&
            std::abs(std::remainder(other.missile_launch.bearing_deg - course_deg, 360.0)) >= torpedo_rules.search.apart_deg) continue;
        const double away = on_its_way ? geo::distance(geo::Place{x, y}, geo::aim(other.missile_launch)) : geo::distance(geo::Place{x, y}, other);
        if (away < apart) {
            char why[120];
            std::snprintf(why, sizeof(why), "waits: it would home on the one before, which is still within %.1f nm", apart);
            return why;
        }
    }
    return {};
}

// 7.5.2: a torpedo that searches takes another one of its kind for the target.
bool Simulation::meets_its_own_kind(Entity& torpedo) {
    namespace rules = game_weapon_employment;
    const double within = interference_nm(torpedo.munition);
    if (within <= 0.0) return false;
    for (auto& other : entities) {
        if (&other == &torpedo || other.id == torpedo.id || !other.alive || !other.is_missile || other.munition.kind != Munition::Torpedo || std::string_view(other.name) != torpedo.name) continue;
        const bool circles = torpedo.munition.dropped || other.munition.dropped;
        if (distance(torpedo, other) >= within || (!circles && std::abs(std::remainder(torpedo.missile_launch.bearing_deg -
                other.missile_launch.bearing_deg, 360.0)) >= torpedo_rules.search.apart_deg)) continue;
        if (other.missile_guidance == MissileGuidance::Midcourse) continue; // Silent until it searches.
        if (std::abs(std::remainder(heading_to(torpedo, other.lon, other.lat) - torpedo.heading_deg, 360.0)) > rules::TORPEDO_SEEKER_HALF_ANGLE_DEG) continue;
        torpedo.alive = false;
        const bool both = other.missile_guidance == MissileGuidance::Search;
        if (both) other.alive = false; // One that has found its target goes on to it.
        log_event("TORPEDO INTERFERENCE: #%u %s homed on #%u%s", torpedo.id, torpedo.name, other.id, both ? "; both are lost" : "");
        side_weapon_event(torpedo.side, std::string("TORPEDO: ") + torpedo.name + " homed on another one" + (both ? "; both are lost" : ""));
        return true;
    }
    return false;
}

// GR-072. Points a spread at the place where it meets the target, from what the side knows,
// and finds the tubes for it. Returns why it cannot be done.
std::string Simulation::aim_spread(const Entity& ship, uint32_t target_id, WeaponInventoryItem& weapon, const SideContact& contact, const TorpedoSetting& setting,
                       MissileLaunchSolution& solution, bool automatic, game_firing_arcs::Mount*& tubes) const {
    namespace straight = game_straight_torpedo;
    if (!solution.bearing_only) {
        std::tie(solution.aim_lon, solution.aim_lat) = game_missile_guidance::predicted_aim_point(ship.lon, ship.lat,
            contact.estimated_lon, contact.estimated_lat, contact.motion_known, contact.estimated_heading_deg, contact.estimated_speed_kts, setting.kts);
        if (contact.motion_known && contact.estimated_speed_kts >= setting.kts) { // Slower than its target: it meets only one that comes closer.
            const auto there = geo::offset(ship, geo::estimated(contact));
            const double sec = game_missile_guidance::intercept_seconds(there.east, there.north,
                contact.estimated_heading_deg, contact.estimated_speed_kts, setting.kts);
            if (sec < 0.0) return "would stop before it meets the target";
            const double nm = contact.estimated_speed_kts * sec / 3600.0;
            geo::put_aim(solution, geo::ahead(geo::estimated(contact), contact.estimated_heading_deg, nm));
        }
        solution.bearing_deg = heading_to(ship, solution.aim_lon, solution.aim_lat);
        const double run = geo::distance(ship, geo::aim(solution));
        if (run > setting.range_nm + 0.01) return "would stop before it meets the target";
        if (automatic && run > straight::AUTOMATIC_RUN_NM) return "is kept for a shorter run";
    }
    const double relative = std::fmod(solution.bearing_deg - ship.heading_deg + 720.0, 360.0);
    tubes = weapon.loaded_tubes(relative, sim_time);
    if (!tubes) {
        const auto arc = weapon.arc_now(1);
        if (!arc) return "has no tubes with torpedoes left";
        if (!game_firing_arcs::covers(arc, relative))
            return "cannot leave towards the meeting point: " + game_firing_arcs::turn_text(game_firing_arcs::turn_to_bear(arc, relative));
        return "is being reloaded";
    }
    if (automatic && lane_blocked(ship, target_id, solution.bearing_deg, setting, std::min(tubes->tubes, tubes->rounds)))
        return "would endanger somebody else";
    return {};
}

// Whether a spread would pass close to a friendly ship or, unless on Free, to somebody not known to be hostile.
bool Simulation::lane_blocked(const Entity& ship, uint32_t target_id, double course_deg, const TorpedoSetting& setting, int spread) const {
    const double sx = std::sin(course_deg * game_esm::rad), sy = std::cos(course_deg * game_esm::rad);
    const auto in_lane = [&](geo::Place at, double course, double kts) {
        const double vx = kts * std::sin(course * game_esm::rad), vy = kts * std::cos(course * game_esm::rad);
        const auto [x, y] = geo::offset(ship, at);
        const double closing = setting.kts - (vx * sx + vy * sy);
        const double hours = closing > 0.0 ? (x * sx + y * sy) / closing : -1.0, run = hours * setting.kts;
        if (hours <= 0.0 || run > setting.range_nm) return false;
        return std::abs((x + vx * hours) * sy - (y + vy * hours) * sx) <= 1.5 * game_straight_torpedo::danger_nm(spread, run);
    };
    if (std::any_of(entities.begin(), entities.end(), [&](const Entity& e) {
            return e.id != ship.id && e.side == ship.side && struck_by_spread(e) && in_lane(geo::place(e), e.course_made_good_deg(), e.speed_kts); })) return true;
    const bool free = ship.doctrine[DoctrineField::WeaponsSurface] == static_cast<uint8_t>(WeaponControlStatus::Free);
    const auto& contacts = ship.side == Side::Blue ? blue_contacts : ship.side == Side::Red ? red_contacts : neutral_contacts;
    return std::any_of(contacts.begin(), contacts.end(), [&](const auto& entry) {
        const SideContact& c = entry.second;
        const auto kind = contact_aging::kind_of(c);
        if (entry.first == target_id || c.ended || !doctrine::to_be_spared(c.affiliation, free) || !is_positional(c.kind) ||
            (kind != contact_aging::Kind::Ship && kind != contact_aging::Kind::Unknown)) return false;
        return in_lane(geo::estimated(c), c.estimated_heading_deg, c.motion_known ? c.estimated_speed_kts : 0.0);
    });
}

bool Simulation::struck_by_spread(const Entity& e) {
    return e.alive && !e.is_missile && !e.land_base && !e.hovers() &&
        (e.vertical.domain == OperatingDomain::Surface || e.vertical.domain == OperatingDomain::Periscope);
}

// GR-072: the spread runs on, and attacks each ship at the moment it draws level with it.
void Simulation::run_spread(Entity& spread, double dt_sec) {
    namespace straight = game_straight_torpedo;
    auto& profile = spread.munition;
    advance_munition(spread, dt_sec);
    const double run = spread.missile_distance_travelled_nm;
    std::vector<std::pair<double, Entity*>> level;
    for (auto& ship : entities) {
        if (ship.id == spread.missile_launcher_id || !struck_by_spread(ship) ||
            std::find(profile.passed.begin(), profile.passed.end(), ship.id) != profile.passed.end()) continue;
        const auto [ahead, right] = geo::seen_from(spread, spread.heading_deg, ship);
        if (ahead > 0.0 || ahead < -2.0 * (spread.speed_kts + ship.speed_kts) * dt_sec / 3600.0) continue;
        profile.passed.push_back(ship.id);
        if (run >= straight::ARMING_NM && std::abs(right) <= straight::danger_nm(profile.spread, run)) level.push_back({ahead, &ship});
    }
    std::sort(level.begin(), level.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second->id < b.second->id; });
    for (const auto& [ahead, ship] : level) {
        if (profile.spread <= 0) break;
        attack_with_spread(spread, *ship, run);
    }
    if (profile.spread <= 0) spread.alive = false;
}

void Simulation::attack_with_spread(Entity& spread, Entity& target, double run_nm) {
    namespace straight = game_straight_torpedo;
    auto& profile = spread.munition;
    game_collision::Vessel seen{};
    seen.course_deg = target.heading_deg;
    seen.bearing_deg = spread.heading_deg + 180.0; // Where they come from.
    const double length = straight::effective_length(target.hull().size, game_collision::aspect(seen));
    const double run = straight::run_against(run_nm, target.speed_kts);
    int hits = 0;
    if (!profile.scattered) hits = straight::hits(weapon_roll(spread, target.id, 9), profile.spread, run, length);
    else for (int n = 0; n < profile.spread; ++n) hits += straight::hits(weapon_roll(spread, target.id, 10 + n), 1, run, length);
    log_event("TORPEDO SPREAD: #%u %s passed #%u %s after %.1f nm: %d of %d hit", spread.id, spread.name, target.id, target.name, run_nm, hits, profile.spread);
    if (hits == 0) return;
    profile.spread -= hits;
    profile.scattered = true;
    const SideContact* contact = contact_for(spread.side, target.id);
    side_weapon_event(spread.side, "TORPEDO HIT: " + std::to_string(hits) + " x " + spread.name + " vs " +
        (contact ? name_known(*contact) : target.side == spread.side ? target.name : std::string("a ship")));
    for (int n = 0; n < hits && target.alive; ++n)
        apply_hull_damage(target, spread.missile_damage_dp, spread.name, impact_source(spread, target));
}

void Simulation::update_torpedo(Entity& torpedo, double dt_sec) {
    look_for_wake(torpedo);
    if (torpedo.munition.straight) return run_spread(torpedo, dt_sec);
    namespace rules = game_weapon_employment;
    auto& launch = torpedo.missile_launch;
    auto& profile = torpedo.munition;
    if (profile.wire_trails) wire_holds(torpedo, find_by_id(torpedo.missile_launcher_id));
    if (torpedo.missile_guidance == MissileGuidance::Terminal) {
        Entity* target = find_by_id(torpedo.target_id);
        if (!target || !torpedo_can_home(torpedo, *target) ||
            distance(torpedo, *target) > profile.seeker_range_nm * 1.5) {
            log_event("TORPEDO LOST CONTACT: #%u %s searching again", torpedo.id, torpedo.name);
            torpedo.missile_guidance = MissileGuidance::Search;
            torpedo.target_id = 0;
            profile.wire_guided = std::exchange(profile.wire_trails, false);
        } else {
            const double range = distance(torpedo, *target);
            const bool wake = follows_wake(torpedo, *target);
            if (wake) if (Entity* other = wake_crossed_by(torpedo, *target, dt_sec)) {
                const int size = game_visual::size_class(other->displacement_t), like = size <= 1 ? 3 : size == 2 ? 2 : 1;
                if (weapon_roll(torpedo, other->id, 2) >= profile.hit_probability * rules::torpedo_decoy_factor(like, profile.guidance_generation)) {
                    log_event("TORPEDO FOLLOWS ANOTHER WAKE: #%u %s turned to #%u %s", torpedo.id, torpedo.name, other->id, other->name);
                    torpedo.target_id = other->id;
                    watch_target(profile, *other);
                    return;
                }
            }
            // GR-081: a decoy is released only against a torpedo that somebody has reported. A towed one is out already.
            if (!profile.decoy_attempted && range <= rules::DECOY_RANGE_NM && (target->towed_decoy_generation > 0 || aware_of(*target, torpedo.id))) {
                profile.decoy_attempted = true;
                deploy_torpedo_decoy(*target, profile, wake);
            }
            if (range <= std::max(rules::TORPEDO_FUZE_NM,
                    (torpedo.speed_kts + target->speed_kts) * dt_sec / 3600.0)) {
                attack_with_torpedo(torpedo, *target);
                return;
            }
            torpedo.heading_deg = heading_to(torpedo, target->lon, target->lat);
            game_vertical_motion::advance_torpedo(torpedo.vertical, target->vertical.depth_m,
                units::knots_to_mps(torpedo.speed_kts), dt_sec);
            advance_munition(torpedo, dt_sec, wake ? rules::WAKE_SPEED_MADE_GOOD : 1.0);
            return;
        }
    }

    // Wire guidance steers on the side's own track, never on true position.
    if (profile.wire_guided) {
        const SideContact* contact = contact_for(torpedo.side, profile.intended_target_id);
        if (wire_holds(torpedo, find_by_id(torpedo.missile_launcher_id)) && contact && contact->fcs_quality >= FireControlQuality::Positional &&
                 contact->last_evidence_sec > launch.launched_sec) {
            double from_x = torpedo.lon, from_y = torpedo.lat, before = 0.0;
            for (const auto& [x, y] : launch.path) { before += geo::distance(geo::Place{from_x, from_y}, geo::Place{x, y}); from_x = x; from_y = y; }
            std::tie(launch.aim_lon, launch.aim_lat) = game_missile_guidance::predicted_aim_point(
                from_x, from_y, contact->estimated_lon, contact->estimated_lat,
                contact->motion_known, contact->estimated_heading_deg, contact->estimated_speed_kts, torpedo.speed_kts, before);
            launch.aim_reached = false;
        }
    }
    const auto leg = game_missile_guidance::follow_path(launch, torpedo.lon, torpedo.lat, torpedo.speed_kts * dt_sec / 3600.0);
    if (leg) torpedo.heading_deg = *leg;
    const double to_aim = game_missile_guidance::remaining_nm(launch, torpedo.lon, torpedo.lat);
    if (!leg && !launch.bearing_only && !launch.aim_reached) {
        if (to_aim <= torpedo.speed_kts * dt_sec / 3600.0) launch.aim_reached = true;
        else torpedo.heading_deg = heading_to(torpedo, launch.aim_lon, launch.aim_lat);
    }
    if (torpedo.missile_guidance == MissileGuidance::Midcourse &&
        (launch.bearing_only ? torpedo.missile_distance_travelled_nm >= rules::TORPEDO_ENABLE_DISTANCE_NM
                             : launch.aim_reached || to_aim <= (launch.seeker_ordered ? launch.seeker_nm : launch.path.empty() ? 2.0 * profile.seeker_range_nm : -1.0))) {
        torpedo.missile_guidance = MissileGuidance::Search;
        log_event("TORPEDO SEARCHING: #%u %s", torpedo.id, torpedo.name);
    }
    if (torpedo.missile_guidance == MissileGuidance::Search) {
        // Circle once at the datum; a bearing-only shot keeps running out.
        if (launch.aim_reached && !launch.bearing_only)
            torpedo.heading_deg = std::fmod(torpedo.heading_deg +
                (profile.dropped ? torpedo_rules.search.turn_deg_per_sec(torpedo.speed_kts) : rules::TORPEDO_SEARCH_TURN_DEG_PER_SEC) * dt_sec, 360.0);
        if ((!profile.reattacks || launch.aim_reached) && sim_time + 1e-9 >= profile.next_seeker_scan_sec) {
            profile.next_seeker_scan_sec = sim_time + 1.0;
            if (meets_its_own_kind(torpedo)) return;
            const Entity* chosen = nullptr;
            double best = std::numeric_limits<double>::infinity();
            for (const auto& target : entities) {
                if (target.id == profile.lost_target_id || !torpedo_can_home(torpedo, target)) continue;
                const double range = distance(torpedo, target);
                if (range > best || range > torpedo_reach_nm(torpedo, target) || std::abs(std::remainder(heading_to(torpedo, target.lon, target.lat) -
                        torpedo.heading_deg, 360.0)) > rules::TORPEDO_SEEKER_HALF_ANGLE_DEG) continue;
                if (weapon_roll(torpedo, target.id, 4) >= rules::TORPEDO_ACQUISITION_PROBABILITY) continue;
                chosen = &target; best = range;
            }
            if (chosen) {
                torpedo.missile_guidance = MissileGuidance::Terminal;
                torpedo.target_id = chosen->id;
                profile.wire_trails = std::exchange(profile.wire_guided, false);
                set_torpedo_speed(torpedo, TorpedoSpeed::Fast);
                if (profile.watched_id != chosen->id) watch_target(profile, *chosen);
                log_event("TORPEDO HOMING: #%u %s acquired #%u %s at %.2f nm",
                          torpedo.id, torpedo.name, chosen->id, chosen->name, best);
            }
        }
    }
    if (profile.search_depth_m > 0.0 && torpedo.missile_guidance != MissileGuidance::Terminal)
        game_vertical_motion::advance_torpedo(torpedo.vertical, profile.dropped && !profile.search_layer && torpedo_rules.search.above_layer(torpedo.missile_distance_travelled_nm)
                ? std::min(profile.search_depth_m, 0.5 * game_acoustic_layer::layer_depth_m(thermal_layer)) : profile.search_depth_m,
            units::knots_to_mps(torpedo.speed_kts), dt_sec);
    advance_munition(torpedo, dt_sec);
}

// Towed decoys are used up only by a torpedo. Noise makers do nothing to a torpedo in a wake.
void Simulation::deploy_torpedo_decoy(Entity& target, MunitionProfile& torpedo, bool wake) {
    torpedo.decoy_generation = 0; torpedo.decoy_towed = false;
    if (target.doctrine.self_defense() == DoctrinePosture::Hold || !target.doctrine[DoctrineField::AutoChaff]) return;
    if (target.towed_decoy_generation > 0 && target.speed_kts > 0.0) {
        torpedo.decoy_generation = target.towed_decoy_generation; torpedo.decoy_towed = true;
        return;
    }
    if (!wake) for (auto& store : target.countermeasure_inventory) {
        if (store.quantity <= 0 || !store.is_torpedo_decoy()) continue;
        --store.quantity;
        target.record_magazine_expenditure(store.magazine_id, 1);
        log_event("COUNTERMEASURES: [%s] %s released %s (Remaining: %d)",
                  side_str(target.side), target.name, store.name.c_str(), store.quantity);
        torpedo.decoy_generation = store.decoy_generation;
        return;
    }
}

// A homing torpedo that something else has carried here: a rocket, or a mine (GR-129).
Entity Simulation::payload_torpedo(const MunitionProfile& carried, Side side, uint32_t launcher, geo::Place at, double heading, const MissileLaunchSolution& launch) {
    Entity torpedo{};
    torpedo.id = next_id++;
    torpedo.side = side;
    torpedo.is_missile = true;
    torpedo.radar_signature = RadarSignature::VerySmall;
    std::snprintf(torpedo.name, sizeof(torpedo.name), "%s", carried.payload_name.c_str());
    torpedo.lon = at.lon; torpedo.lat = at.lat;
    torpedo.heading_deg = heading;
    torpedo.speed_kts = carried.payload_speed_kts;
    torpedo.missile_damage_dp = std::max(1, static_cast<int>(std::lround(carried.payload_damage_dp)));
    torpedo.fuel_remaining_nm = torpedo.missile_initial_fuel_nm = carried.payload_run_nm;
    torpedo.missile_launcher_id = launcher;
    torpedo.missile_launch = launch;
    torpedo.missile_launch.aim_reached = true;
    torpedo.missile_guidance = MissileGuidance::Search;
    torpedo.munition.kind = Munition::Torpedo;
    torpedo.munition.caliber_mm = carried.payload_caliber_mm;
    torpedo.munition.contact_fuze = carried.payload_contact_fuze;
    torpedo.munition.submarine_damage_dp = carried.payload_submarine_damage_dp;
    torpedo.munition.intended_target_id = carried.intended_target_id;
    torpedo.munition.target_domains = carried.payload_target_domains;
    torpedo.munition.hit_probability = carried.payload_hit_probability;
    torpedo.munition.max_target_depth_m = carried.payload_max_target_depth_m;
    torpedo.munition.seeker_range_nm = carried.payload_seeker_range_nm;
    torpedo.munition.guidance_generation = carried.payload_guidance_generation;
    torpedo.munition.dropped = true;
    make_torpedo_body(torpedo);
    if (const Entity* aimed = find_by_id(torpedo.munition.intended_target_id)) watch_target(torpedo.munition, *aimed);
    torpedo.vertical.depth_m = game_vertical_motion::TORPEDO_RUN_DEPTH_M;
    torpedo.munition.search_depth_m = torpedo_search_depth_m(torpedo.munition, true, torpedo.lon, torpedo.lat);
    return torpedo;
}

std::optional<Entity> Simulation::update_asw_flight(Entity& shot, double dt_sec) {
    namespace rules = game_weapon_employment;
    auto& launch = shot.missile_launch;
    const double to_aim = geo::distance(shot, geo::aim(launch));
    if (to_aim > shot.speed_kts * dt_sec / 3600.0) {
        shot.heading_deg = heading_to(shot, launch.aim_lon, launch.aim_lat);
        game_vertical_motion::advance_missile(shot.vertical, units::knots_to_mps(shot.speed_kts), dt_sec, -1.0);
        advance_munition(shot, dt_sec);
        return std::nullopt;
    }
    shot.alive = false;
    shot.lon = launch.aim_lon; shot.lat = launch.aim_lat;
    if (shot.munition.kind == Munition::AswRocket) {
        bool hit_any = false;
        for (auto& target : entities) {
            if (!target.alive || target.is_missile || target.id == shot.missile_launcher_id ||
                target.vertical.domain == OperatingDomain::Air ||
                !rules::lists(shot.munition.target_domains, target_domain(target))) continue;
            const double p = rules::rocket_hit_probability(distance(shot, target));
            if (p <= 0.0 || weapon_roll(shot, target.id, 5) >= p) continue;
            hit_any = true;
            apply_hull_damage(target, shot.missile_damage_dp, shot.name, impact_source(shot, target));
        }
        log_event("ASW ROCKETS: #%u %s detonated at the datum (%s)", shot.id, shot.name, hit_any ? "hit" : "no hit");
        side_weapon_event(shot.side, std::string("ASW ROCKETS: ") + shot.name +
            (hit_any ? " — explosion heard at the datum" : " — no result"));
        return std::nullopt;
    }
    Entity torpedo = payload_torpedo(shot.munition, shot.side, shot.missile_launcher_id, geo::place(shot), shot.heading_deg, launch);
    torpedo.fired_at_id = shot.fired_at_id;
    log_event("ASW PAYLOAD: #%u %s released #%u %s", shot.id, shot.name, torpedo.id, torpedo.name);
    side_weapon_event(shot.side, std::string("ASW PAYLOAD: ") + torpedo.name + " in the water");
    return torpedo;
}
