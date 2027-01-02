// Launching weapons. May this weapon be fired at that contact, and how: arcs, directors, reach, paths; then the launch.
// Part of class Simulation (sim_core.hpp).
#include "../geo.hpp"
#include "sim_core.hpp"

// 4.3: whoever fires at a hovering helicopter may take it for a target in the air or on the
// surface. He has to know that it stands still.
bool Simulation::rated_against(const Entity& ship, const WeaponInventoryItem& weapon, const Entity& target) const {
    if (game_weapon_employment::lists(weapon.target_domains, target_domain(target))) return true;
    const SideContact* contact = contact_for(ship.side, target.id);
    return weapon.category != WeaponInventoryCategory::Torpedo && target.hovers() && contact && contact->motion_known &&
        contact->estimated_speed_kts <= 3.0 * game_low_flight::HOVER_KTS && game_weapon_employment::lists(weapon.target_domains, "surface");
}

// GR-070: the actual target domain is a server diagnostic, not a player's
// firing report. Even a wrong classification must not be corrected by the
// text of a refused order. Explain only incompatibility with an assessed domain.
void Simulation::log_weapon_domain_rejection(const char* action, const Entity& ship,
                                             const WeaponInventoryItem& weapon, const Entity& target) {
    const SideContact* contact = contact_for(ship.side, target.id);
    const std::string prefix = std::string(action) + ": [" + side_str(ship.side) + "] " + weapon.name;
    std::string why = " has no valid firing solution for this contact";
    if (contact && contact->classified) {
        const std::string domain = game_auto_classification::domain_of(contact->contact_type);
        const std::string assessed = domain == "submarine" ? "subsurface" : domain;
        if ((assessed == "surface" || assessed == "subsurface" || assessed == "air" || assessed == "land") &&
            !game_weapon_employment::lists(weapon.target_domains, assessed.c_str()))
            why = " is not rated for a contact classified " + contact->contact_type;
    }
    log_side_sensor_event(ship.side, prefix + why,
        prefix + " is not rated for " + target_domain(target) + " targets");
}

// 4.5.2, 4.5.3: what an aircraft cannot let go of so near the ground.
const char* Simulation::low_launch_refusal(const Entity& e, const WeaponInventoryItem& weapon) {
    using game_low_flight::Where;
    if (e.low.where == Where::No || weapon.category != WeaponInventoryCategory::Missile || weapon.rail_launched) return nullptr;
    return e.low.where == Where::Sea ? "cannot be launched so low; climb above 30 m" : "cannot be launched between the hills; climb";
}

const char* Simulation::domain_name(OperatingDomain domain) {
    switch (domain) {
        case OperatingDomain::Air: return "air";
        case OperatingDomain::Surface: return "surface";
        case OperatingDomain::Periscope:
        case OperatingDomain::Submerged: return "subsurface";
    }
    return "unknown";
}

// Weapons handled here rather than by the anti-ship launch path. A
// dual-role carrier is one only when it is fired at a submarine.
std::optional<Munition> Simulation::gr017_munition(const WeaponInventoryItem& weapon, const Entity& target) {
    if (weapon.category == WeaponInventoryCategory::Torpedo) return Munition::Torpedo;
    if (weapon.category != WeaponInventoryCategory::Missile) return std::nullopt;
    if (weapon.surface_to_air) return Munition::Sam;
    if (weapon.role == "asw" || std::string(domain_name(target.vertical.domain)) == "subsurface")
        return weapon.has_payload ? Munition::AswCarrier : Munition::AswRocket;
    return std::nullopt;
}

int Simulation::weapons_in_flight(Side side, uint32_t target_id) const {
    return static_cast<int>(std::count_if(entities.begin(), entities.end(), [&](const Entity& e) {
        return e.alive && e.is_missile && e.side == side && e.munition.intended_target_id == target_id;
    }));
}

// Can one more target be guided? Counts distinct targets this ship already
// supports with the same director roles.
bool Simulation::has_free_engagement_channel(const Entity& ship, const std::vector<std::string>& roles,
                                 uint32_t target_id, double range_nm) const {
    int channels = 0;
    const auto relative = relative_bearing(ship, target_id);
    for (const auto& radar : ship.radars)
        if (game_fire_control::director_roles_match(radar, roles, range_nm, relative) &&
            radar_sensor::transmitting(ship, radar))
            channels += radar.engagement_channels;
    std::set<uint32_t> engaged;
    for (const auto& e : entities)
        if (e.alive && e.is_missile && e.missile_launcher_id == ship.id &&
            !e.munition.director_roles.empty() && e.munition.director_roles == roles)
            engaged.insert(e.munition.intended_target_id);
    return engaged.count(target_id) || static_cast<int>(engaged.size()) < channels;
}

// Empty when the weapon may be released. Automatic doctrine asks first so
// it does not log a rejection on every tick.
// GR-036: where the side believes the target to be, relative to the bow.
std::optional<double> Simulation::relative_bearing(const Entity& ship, uint32_t target_id) const {
    const SideContact* contact = contact_for(ship.side, target_id);
    if (contact && contact->fcs_quality >= FireControlQuality::Positional)
        return heading_to(ship, contact->estimated_lon, contact->estimated_lat) - ship.heading_deg;
    if (const auto bearing = platform_bearing(ship, target_id)) return bearing->degrees - ship.heading_deg;
    return std::nullopt;
}

bool Simulation::bears(const Entity& ship, const WeaponInventoryItem& weapon, uint32_t target_id) const {
    return arc_refusal(ship, weapon, target_id).empty();
}

std::string Simulation::arc_refusal(const Entity& ship, const WeaponInventoryItem& weapon, uint32_t target_id) const {
    const auto relative = weapon.arcs.empty() ? std::nullopt : relative_bearing(ship, target_id);
    if (!relative) return {};
    const auto arc = weapon.arc_now(weapon.category == WeaponInventoryCategory::Gun ? std::max(1, weapon.rounds_per_salvo) : 1);
    if (game_firing_arcs::covers(arc, *relative)) return {};
    return arc ? "cannot bear on the target: " + game_firing_arcs::turn_text(game_firing_arcs::turn_to_bear(arc, *relative))
        : std::string("has no mount with enough ammunition left");
}

// GR-047: works out the way to the target over the points of a path, from what the
// side knows. Returns why it cannot be done.
std::string Simulation::plan_path(const Entity& ship, const WeaponInventoryItem& weapon, const SideContact* contact, const WeaponPath& path,
                      double speed_kts, double range_nm, MissileLaunchSolution& solution) const {
    if (weapon.path_points == 0) return "cannot follow a plotted path";
    if (!contact || !is_positional(contact->kind) || solution.bearing_only) return "needs a positional track for a plotted path";
    std::vector<std::pair<double, double>> points;
    double x = ship.lon, y = ship.lat, before = 0.0;
    for (size_t i = 0; i < path.count; ++i) {
        before += geo::distance(geo::Place{x, y}, geo::Place{path.lon[i], path.lat[i]});
        points.emplace_back(x = path.lon[i], y = path.lat[i]);
    }
    std::tie(solution.aim_lon, solution.aim_lat) = game_missile_guidance::predicted_aim_point(x, y, contact->estimated_lon,
        contact->estimated_lat, contact->motion_known, contact->estimated_heading_deg, contact->estimated_speed_kts, speed_kts, before);
    const bool torpedo = weapon.category == WeaponInventoryCategory::Torpedo;
    if (auto why = game_weapon_path::problem(path, game_weapon_path::measure(path, ship.lon, ship.lat, solution.aim_lon, solution.aim_lat),
            weapon.path_points, range_nm, torpedo ? 0.0 : game_weapon_path::SHARPEST_TURN_DEG); !why.empty()) return why;
    // It leaves along the first leg. A missile may use turns it has left over for that.
    const double first_x = points.empty() ? solution.aim_lon : points.front().first, first_y = points.empty() ? solution.aim_lat : points.front().second;
    solution.bearing_deg = geo::bearing(ship, geo::Place{first_x, first_y});
    if (!weapon.arcs.empty()) {
        game_firing_arcs::Sectors arc = 0;
        for (const auto& mount : weapon.arcs)
            if (!mount.wrecked && mount.rounds > 0)
                arc |= torpedo ? mount.arc : game_firing_arcs::widened(mount.launcher, (weapon.path_points - path.count) * game_firing_arcs::WAYPOINT_TURN_DEG);
        const double relative = std::fmod(solution.bearing_deg - ship.heading_deg + 720.0, 360.0);
        if (!game_firing_arcs::covers(arc, relative))
            return arc ? "cannot leave towards its first waypoint: " + game_firing_arcs::turn_text(game_firing_arcs::turn_to_bear(arc, relative))
                : std::string("has no mount with enough ammunition left");
    }
    take_path(solution, path, std::move(points));
    return {};
}

void Simulation::take_path(MissileLaunchSolution& solution, const WeaponPath& path, std::vector<std::pair<double, double>> points) {
    solution.path = std::move(points);
    solution.aim_reached = false;
    solution.seeker_ordered = path.seeker_at != SEEKER_AUTOMATIC;
    solution.seeker_nm = path.seeker_at == SEEKER_AT_DISTANCE ? path.seeker_nm : 0.0;
    solution.seeker_point = path.seeker_at == SEEKER_AT_DISTANCE ? 0 : path.seeker_at;
}

std::string Simulation::by_way_of(const MissileLaunchSolution& solution) {
    return solution.path.empty() ? std::string() : ", by way of " + std::to_string(solution.path.size()) + (solution.path.size() == 1 ? " waypoint" : " waypoints");
}

// ---- GR-088: heavy seas, friendly ships beside the target, land behind it ----

// 7.6. Torpedo tubes go on firing; guns have their own rule (GR-069).
bool Simulation::sea_stops(const Entity& ship, const WeaponInventoryItem& weapon) const {
    return weapon.category == WeaponInventoryCategory::Missile && !ship.land_base && ship.vertical.domain == OperatingDomain::Surface &&
        weapon_rules.sea_stops(sea_state, ship.visual_size(), weapon.launcher_turns);
}

// 7.3: a missile at a low target could take a friendly ship on the same bearing instead.
const Entity* Simulation::friendly_beside(const Entity& ship, const WeaponInventoryItem& sam, const Entity& target) const {
    if (target.vertical.domain != OperatingDomain::Air || target.vertical.altitude_m.value_or(1.0e9) > weapon_rules.sam_low_m) return nullptr;
    const double toward = heading_to(ship, target.lon, target.lat);
    for (const Entity& other : entities)
        if (other.id != ship.id && other.alive && other.side == ship.side && !other.is_missile && !other.land_base &&
            other.vertical.domain == OperatingDomain::Surface && distance(ship, other) <= sam.max_range_nm &&
            std::abs(std::remainder(heading_to(ship, other.lon, other.lat) - toward, 360.0)) <= weapon_rules.friendly_deg) return &other;
    return nullptr;
}

// 7.4.4: whether an older radar seeker that looks from here sees land close to its target.
bool Simulation::land_draws(const MissileSeekerRuntime& seeker, geo::Place from, double heading_deg, geo::Place target) const {
    if (!coastline || !game_missile_guidance::has_modelled_seeker(seeker) ||
        (seeker.generation > 0 ? seeker.generation : game_missile_guidance::DEFAULT_SEEKER_GENERATION) > weapon_rules.land_generation) return false;
    for (int bearing = 0; bearing < 360; bearing += 10) {
        const auto out = geo::ahead(target, bearing, weapon_rules.land_nm);
        const auto shore = shore_between(target, out);
        if (!shore) continue;
        const auto land = geo::offset(from, geo::between(target, out, *shore));
        if (land.nm() <= seeker.detection_range_nm &&
            std::abs(std::remainder(land.course() - heading_deg, 360.0)) <= game_missile_guidance::SEEKER_HALF_ANGLE_DEG) return true;
    }
    return false;
}

// GR-114: a weapon that leaves through a torpedo tube has to be in one.
std::string Simulation::tube_refusal(const Entity& ship, const WeaponInventoryItem& weapon) const {
    const auto& room = ship.torpedo_room;
    if (!room.holds(weapon.catalogue_id) || room.loaded(weapon.catalogue_id) > 0) return {};
    const double next = room.next_ready_sec(weapon.catalogue_id);
    return next < 0.0 ? "is in no torpedo tube" : "is in no torpedo tube yet: the next is loaded in " + std::to_string(std::max(1L, std::lround(next - sim_time))) + " s";
}

std::string Simulation::gr017_refusal(const Entity& ship, const Entity& target,
                          const WeaponInventoryItem& weapon, Munition kind, bool bearing_only, bool plotted, bool* domain_mismatch) const {
    if (domain_mismatch) *domain_mismatch = false;
    namespace rules = game_weapon_employment;
    if (ship.crash_diving) return "cannot fire during a crash dive";
    if (ship.weapons_out() || weapon.mounts_left <= 0) return "is out of action";
    if (sea_stops(ship, weapon)) return "cannot be fired in this sea";
    if (ship.throws_off_missile(sim_time)) return "cannot be aimed while evading a missile";
    if (weapon.quantity <= 0) return "is out of ammunition";
    if (std::string tube = tube_refusal(ship, weapon); !tube.empty()) return tube;
    if (!weapon.supported_by_current_employment_model) return "has no usable performance data";
    if (kind != Munition::Torpedo && (ship.vertical.domain == OperatingDomain::Periscope ||
                                      ship.vertical.domain == OperatingDomain::Submerged))
        return "cannot be launched while submerged";
    if (const char* low = low_launch_refusal(ship, weapon)) return low;
    if (kind == Munition::Torpedo && ship.vertical.domain == OperatingDomain::Air &&
        ship.vertical.altitude_m.value_or(0.0) > rules::TORPEDO_DROP_ALTITUDE_M)
        return "can only be dropped at 150 m or lower";
    if (kind == Munition::Torpedo && !weapon.payload.straight && ship.vertical.domain == OperatingDomain::Air)
        if (const double most = game_flight::torpedo_drop_kts(ship.flight.spec); ship.speed_kts > most + 0.5)
            return "can only be dropped at " + std::to_string(static_cast<int>(most)) + " kt or slower";
    const SideContact* contact = contact_for(ship.side, target.id);
    if (!contact) return "has no contact to engage";
    if (bearing_only) {
        // Use only what the side knows: anything else would reveal it.
        if (contact->classified && contact->contact_type != "emitter" &&
            !rules::lists(weapon.target_domains, game_auto_classification::domain_of(contact->contact_type).c_str()))
            return "is not rated for a contact classified " + contact->contact_type;
        return arc_refusal(ship, weapon, target.id);
    }
    if (!rules::lists(weapon.target_domains, target_domain(target))) {
        if (domain_mismatch) *domain_mismatch = true;
        return std::string("is not rated for ") + target_domain(target) + " targets";
    }
    if (contact->fcs_quality < FireControlQuality::Positional) return "needs a positional track";
    const double range = contact_range_nm(ship.side, ship, target);
    if (range > (kind != Munition::Sam ? weapon.max_range_nm : target.vertical.domain == OperatingDomain::Air
            ? air_launch_limit_nm(ship, weapon, *contact) : weapon.surface_reach_nm()) + 0.01) return "is out of range";
    if (kind != Munition::Torpedo && range + 0.01 < weapon.min_range_nm) return "is inside minimum range";
    if (kind == Munition::Sam) {
        // 9.3: small, very fast and seconds in the air. Slower ones can be caught, and missiles against ships fly for minutes.
        if (target.is_missile && target.munition.kind == Munition::Sam && ship.vertical.domain == OperatingDomain::Air && target.speed_kts > air_combat.fastest_kts)
            return "cannot catch a missile that fast";
        if (ship.sam_cooldown_sec > 0.0) return "launcher is reloading";
        // Refuse on height only when this side has measured it.
        if (weapon.max_target_altitude_m > 0.0 && contact->height_time_sec >= 0.0 &&
            sim_time - contact->height_time_sec <= CONTACT_HEIGHT_VALID_SEC &&
            contact->height_m > weapon.max_target_altitude_m) return "cannot reach that altitude";
        // Harpoon V 5.2.4: a firing ship needs its own three-dimensional or
        // height-finding radar for long-range shots.
        if (range > game_radar_altitude::SAM_WITHOUT_HEIGHT_RADAR_NM &&
            !has_working_height_radar(ship))
            return "needs a radiating height-finding radar beyond 15 nm";
        if (weapon.director_required) {
            if (!game_fire_control::has_compatible_director(ship, weapon.director_roles, range, relative_bearing(ship, target.id)))
                return game_fire_control::has_compatible_director(ship, weapon.director_roles, range)
                    ? "needs the target inside the arc of its fire-control radar" : "requires a radiating fire-control director that covers the target";
            // The radar looks where the contact should be. A rough passive position can be far off, and
            // then it finds nothing to guide on: the missile would be lost as it leaves.
            if (!game_fire_control::has_compatible_director(ship, weapon.director_roles, distance(ship, target),
                    heading_to(ship, target.lon, target.lat) - ship.heading_deg))
                return "cannot find the target with its fire-control radar";
            if (!has_free_engagement_channel(ship, weapon.director_roles, target.id, range))
                return "has no free guidance channel";
        }
        // GR-096: its seeker has to see the target before it leaves.
        if (ship.vertical.domain == OperatingDomain::Air && weapon.payload.off_nose_deg < 180.0)
            if (const auto side = relative_bearing(ship, target.id); side && std::abs(std::remainder(*side, 360.0)) > weapon.payload.off_nose_deg)
                return "needs the target closer to the nose";
        // 7.4.2: heat does not come through clouds. Its seeker finds nothing to lock on to.
        if (weapon.payload.infrared && ship.vertical.altitude_m && target.vertical.altitude_m && !sighting.clouds.empty() &&
            sighting.gap_chance(*ship.vertical.altitude_m, *target.vertical.altitude_m, units::nm_to_m(distance(ship, target))) <= 0.0)
            return "cannot see the target through the clouds";
        if (const double wait = reaction_left_sec(ship, target.id, weapon); wait > 0.0)
            return "has to wait: the combat system needs " + std::to_string(static_cast<int>(std::ceil(wait))) + " s more";
        if (const Entity* friendly = friendly_beside(ship, weapon, target)) // Whoever guides it sees how low the target flies.
            return std::string("cannot be fired at a low target so close to ") + friendly->name;
    }
    if (plotted || weapon.payload.straight) return {}; // It leaves along its path or to the meeting point, which is looked at separately.
    return arc_refusal(ship, weapon, target.id);
}

// GR-128: aircraft fire at once, and so does a man with a missile on his shoulder. The rest start when their side first has the target.
double Simulation::reaction_left_sec(const Entity& ship, uint32_t target_id, const WeaponInventoryItem& weapon) const {
    const SideContact* contact = contact_for(ship.side, target_id);
    if (!contact || ship.vertical.domain == OperatingDomain::Air || weapon.payload.man_aimed || !weapon.payload.air_rating) return 0.0;
    const auto throw_once = [&](int salt) { return game_radar_detection_roll(ship.id, static_cast<int>(target_id), salt, contact->created_sec); };
    const double luck = (throw_once(0x590000) + throw_once(0x5A0000)) / 2.0;
    return contact->created_sec + tracking.reaction.seconds(ship.combat_generation, ship.automatic_combat, luck) - sim_time;
}

// By how much the bearing of a target turns in three minutes, as it moves now. Near a ship every bearing turns fast,
// so it counts for no more than the angle between its course and the line to the ship: that is what the missile has to lead.
double Simulation::bearing_shift_deg(const Entity& from, geo::Place target, double course_deg, double speed_kts) {
    const double nm = geo::distance(from, target);
    if (nm <= 0.01) return 0.0;
    const double aside = std::abs(std::sin((course_deg - heading_to(from, target.lon, target.lat)) * geo::Radian));
    return std::min(std::asin(std::min(aside, 1.0)), speed_kts * aside / nm / 20.0) / geo::Radian;
}

bool Simulation::has_working_height_radar(const Entity& ship) {
    return !ship.radar_damaged && std::any_of(ship.radars.begin(), ship.radars.end(),
        [&](const RadarSensorRuntime& radar) {
            return radar.height_finding &&
                radar_sensor::transmitting(ship, radar);
        });
}

void Simulation::mark_director_guiding(Entity& ship, const std::vector<std::string>& roles, double range_nm) {
    for (auto& radar : ship.radars)
        if (game_fire_control::director_roles_match(radar, roles, range_nm) &&
            radar_sensor::transmitting(ship, radar)) {
            radar.guiding_until_sec = sim_time + DIRECTOR_EMISSION_HOLD_SEC;
            return;
        }
}

bool Simulation::launch_gr017_weapon(Entity& ship, Entity& target, WeaponInventoryItem& weapon,
                         Munition kind, bool auto_triggered, TorpedoSpeed speed_order,
                         const WeaponPath& path) {
    namespace rules = game_weapon_employment;
    const SideContact* contact = contact_for(ship.side, target.id);
    const bool bearing_only = kind == Munition::Torpedo && weapon.bearing_only_launch && contact &&
        contact->fcs_quality == FireControlQuality::BearingOnly;
    const bool plotted = game_weapon_path::given(path);
    bool domain_mismatch = false;
    std::string refusal = gr017_refusal(ship, target, weapon, kind, bearing_only, plotted, &domain_mismatch);
    if (refusal.empty() && weapon.wire_guided && !bearing_only) { // 6.4.
        const int limit = ship.wire_torpedoes >= 0 ? ship.wire_torpedoes : tracking.wire_torpedoes_of(ship.combat_generation);
        const auto on_wire = std::count_if(entities.begin(), entities.end(), [&](const Entity& e) {
            return e.alive && e.is_missile && e.munition.wire_guided && e.missile_launcher_id == ship.id; });
        if (on_wire >= limit) refusal = "waits: it controls as many wire-guided torpedoes as it can (" + std::to_string(limit) + ")";
    }
    if (refusal.empty() && kind == Munition::Torpedo && ship.steers_evasively())
        refusal = "cannot be aimed while steering evasively";
    MissileLaunchSolution solution{};
    solution.origin_lon = ship.lon; solution.origin_lat = ship.lat;
    solution.launched_sec = sim_time;
    if (refusal.empty() && bearing_only) {
        if (const auto bearing = platform_bearing(ship, target.id)) {
            solution.bearing_only = true;
            solution.bearing_deg = bearing->degrees;
            solution.bearing_sigma_deg = bearing->sigma_deg;
        } else refusal = "needs a current line of bearing from this platform";
    }
    // GR-040: slow reaches farther, and is safer when the range is not known.
    TorpedoSetting setting = weapon.payload.slow.kts > 0.0 ? weapon.payload.slow : TorpedoSetting{weapon.speed_kts, weapon.max_range_nm};
    if (refusal.empty() && kind == Munition::Torpedo && weapon.payload.fast.kts > 0.0 && speed_order != TorpedoSpeed::Slow) {
        const auto& fast = weapon.payload.fast;
        const auto& medium = weapon.payload.medium;
        const TorpedoSetting ordered = speed_order == TorpedoSpeed::Fast ? fast : speed_order == TorpedoSpeed::Medium && medium.kts > 0.0 ? medium : TorpedoSetting{};
        if (bearing_only) setting = ordered.kts > 0.0 ? ordered : medium.kts > 0.0 ? medium : weapon.payload.slow;
        else if (ordered.kts > 0.0) {
            if (contact_range_nm(ship.side, ship, target) > ordered.range_nm + 0.01)
                refusal = ordered == fast ? "is out of range at its fast setting" : "is out of range at its medium setting";
            else setting = ordered;
        } else for (const auto& option : {fast, medium}) { // The fastest that gets there with something to spare.
            if (option.kts <= 0.0) continue;
            const auto [x, y] = game_missile_guidance::predicted_aim_point(ship.lon, ship.lat, contact->estimated_lon,
                contact->estimated_lat, contact->motion_known, contact->estimated_heading_deg, contact->estimated_speed_kts, option.kts);
            if (game_weapon_path::measure(path, ship.lon, ship.lat, x, y).length_nm > option.range_nm * rules::TORPEDO_FAST_MARGIN) continue;
            setting = option;
            break;
        }
    }
    if (refusal.empty() && plotted) refusal = plan_path(ship, weapon, contact, path, setting.kts, setting.range_nm, solution);
    if (refusal.empty() && (kind == Munition::Torpedo || kind == Munition::AswCarrier)) // GR-087.
        refusal = torpedo_ahead(ship, weapon, kind, bearing_only || plotted ? solution.bearing_deg : heading_to(ship, contact->estimated_lon, contact->estimated_lat),
            contact->estimated_lon, contact->estimated_lat);
    const bool straight = weapon.payload.straight;
    game_firing_arcs::Mount* tubes = nullptr;
    if (refusal.empty() && straight) refusal = aim_spread(ship, target.id, weapon, *contact, setting, solution, auto_triggered, tubes);
    if (!refusal.empty()) {
        if (!auto_triggered) {
            if (domain_mismatch) log_weapon_domain_rejection("LAUNCH REJECTED", ship, weapon, target);
            else log_event("LAUNCH REJECTED: [%s] %s %s", side_str(ship.side), weapon.name.c_str(), refusal.c_str());
        }
        return false;
    }

    if (kind != Munition::Torpedo) ship.show_flash(3, sim_time);
    if (ship.is_submarine) // 5.4.6.5 launch transients: Noisy for a torpedo, Loud for a missile.
        ship.make_launch_noise(kind == Munition::Torpedo ? 3 : 6, sim_time);
    const int fired = tubes ? std::min(tubes->tubes, tubes->rounds) : 1;
    if (tubes) {
        weapon.quantity = std::max(0, weapon.quantity - fired);
        tubes->rounds -= fired;
        tubes->ready_sec = sim_time + std::min(tubes->tubes, tubes->rounds) * (weapon.reload_sec > 0.0 ? weapon.reload_sec : game_straight_torpedo::TUBE_RELOAD_SEC);
    } else {
        ship.torpedo_room.fire(weapon.catalogue_id, ship.tube_stock());
        weapon.spend(1, plotted ? solution.bearing_deg - ship.heading_deg : relative_bearing(ship, target.id).value_or(0.0));
    }
    ship.record_magazine_expenditure(weapon.magazine_id, fired);
    if (weapon.catalogue_id == ship.weapon_catalogue_id) ship.ammo = weapon.quantity;
    if (weapon.catalogue_id == ship.alt_weapon_catalogue_id) ship.alt_ammo = weapon.quantity;

    Entity shot{};
    shot.id = next_id++;
    shot.side = ship.side;
    shot.is_missile = true;
    shot.radar_signature = weapon.radar_signature;
    shot.contact_type = "unknown_missile";
    std::snprintf(shot.name, sizeof(shot.name), "%s", weapon.name.c_str());
    shot.weapon_source_id = weapon.catalogue_id;
    shot.lon = ship.lon; shot.lat = ship.lat;
    shot.speed_kts = setting.kts;
    // A fractional warhead value still counts as a hit.
    shot.missile_damage_dp = std::max(1, static_cast<int>(std::lround(weapon.damage_dp)));
    shot.fuel_remaining_nm = shot.missile_initial_fuel_nm =
        kind != Munition::Sam ? setting.range_nm : target.vertical.domain == OperatingDomain::Air ? air_run_nm(ship, weapon) : weapon.surface_reach_nm(); // 3.5.2 and 4.10: not a mile more.
    shot.missile_launcher_id = ship.id;
    shot.fired_at_id = target.id;
    shot.munition = weapon.payload;
    shot.munition.kind = kind;
    shot.munition.spread = straight ? fired : 0;
    shot.munition.intended_target_id = target.id;
    shot.munition.target_domains = weapon.target_domains;
    shot.munition.radar_generation = fighter_radar_generation(ship);
    if (kind == Munition::Sam && ship.vertical.domain != OperatingDomain::Air) { // GR-128.
        shot.munition.from_surface = true;
        shot.munition.bearing_shift_deg = bearing_shift_deg(ship, geo::place(target), target.heading_deg, target.speed_kts);
    }
    shot.munition.hit_probability = weapon.hit_probability;
    shot.munition.seeker_range_nm = weapon.acoustic_seeker_range_nm;
    shot.munition.wire_guided = weapon.wire_guided && !bearing_only;
    shot.munition.wake_homing_only = weapon.wake_homing_only;
    shot.munition.own_radar = weapon.own_radar;
    shot.munition.sea_skimmer_capable = weapon.sea_skimmer_capable;
    shot.munition.sea_skimmer_partial = weapon.sea_skimmer_partial;
    shot.munition.max_target_altitude_m = weapon.max_target_altitude_m;
    shot.munition.max_target_depth_m = weapon.max_target_depth_m;
    if (!bearing_only) solution.sigma_nm = contact->uncertainty_major_nm;
    if (!bearing_only && !plotted && !straight) {
        std::tie(solution.aim_lon, solution.aim_lat) = game_missile_guidance::predicted_aim_point(
            ship.lon, ship.lat, contact->estimated_lon, contact->estimated_lat, contact->motion_known,
            contact->estimated_heading_deg, contact->estimated_speed_kts, setting.kts);
        solution.bearing_deg = geo::bearing(ship, geo::aim(solution));
    }
    shot.missile_launch = solution;
    shot.heading_deg = solution.bearing_deg;
    shot.missile_guidance = MissileGuidance::Midcourse;
    if (kind == Munition::Torpedo) {
        make_torpedo_body(shot);
        shot.passive_acoustic_noise_class = static_cast<PassiveAcousticNoiseClass>(setting.noise);
        watch_target(shot.munition, target);
        shot.munition.dropped = ship.vertical.domain == OperatingDomain::Air;
        lay_wire(shot, ship);
        shot.vertical.depth_m = std::max(ship.vertical.depth_m, game_vertical_motion::TORPEDO_RUN_DEPTH_M);
        // Only what the side holds decides the depth; anything else would reveal it.
        shot.munition.search_depth_m = torpedo_search_depth_m(shot.munition,
            contact->contact_type == "submarine" || contact->contact_type == "subsurface", solution.aim_lon, solution.aim_lat);
        order_search_layer(shot.munition, path.search_layer, solution.aim_lon, solution.aim_lat);
    } else {
        shot.vertical.domain = OperatingDomain::Air;
        shot.vertical.altitude_m = launch_height_m(ship);
        shot.vertical.ordered_elevation_m = kind == Munition::AswCarrier ? weapon.carrier_altitude_m
            : weapon.flight_altitude_m ? *weapon.flight_altitude_m
            : game_horizon_catalog.height_m(GameHorizonCategory::High);
    }
    if (kind == Munition::Sam) {
        shot.missile_guidance = MissileGuidance::Direct;
        shot.target_id = target.id;
        if (weapon.director_required) {
            shot.munition.director_roles = weapon.director_roles;
            mark_director_guiding(ship, weapon.director_roles, distance(ship, target));
        }
        ship.sam_cooldown_sec = weapon.reload_sec > 0.0 ? weapon.reload_sec : rules::SAM_LAUNCH_INTERVAL_SEC;
    }
    const std::string designation = name_known(*contact);
    char where[96]{};
    if (bearing_only) std::snprintf(where, sizeof(where), "down bearing %03.0f", solution.bearing_deg);
    else std::snprintf(where, sizeof(where), "est range %.1f nm", contact_range_nm(ship.side, ship, target));
    const std::string number = straight ? std::to_string(fired) + " x " : std::string();
    log_event("LAUNCH%s: [%s] %s fired #%u %s%s at #%u %s (%s, Ammo left: %d)",
              auto_triggered ? " [AUTO]" : "", side_str(ship.side), ship.name, shot.id, number.c_str(), shot.name,
              target.id, target.name, where, weapon.quantity);
    side_weapon_event(ship.side, std::string(auto_triggered ? "LAUNCH [AUTO]: " : "LAUNCH: ") + ship.name +
        " fired " + number + shot.name + " at " + designation + " (" + where + by_way_of(solution) + ", Ammo left: " +
        std::to_string(weapon.quantity) + ")");
    note_shot(ship, target); // Before the list grows.
    entities.push_back(std::move(shot));
    return true;
}

std::optional<game_missile_guidance::OwnBearing> Simulation::platform_bearing(const Entity& ship, uint32_t target_id) const {
    const auto side = platform_contacts.find(ship.side);
    if (side == platform_contacts.end()) return std::nullopt;
    const auto observer = side->second.find(ship.id);
    if (observer == side->second.end()) return std::nullopt;
    const auto custody = observer->second.find(target_id);
    if (custody == observer->second.end()) return std::nullopt;
    return game_missile_guidance::own_bearing(custody->second, sim_time);
}

// GR-054: missiles against aircraft and missiles.
game_missile_reach::Shooter Simulation::reach_shooter(const Entity& ship) {
    return {ship.lon, ship.lat, ship.speed_kts, ship.vertical.altitude_m.value_or(0.0), ship.vertical.domain == OperatingDomain::Air};
}

double Simulation::air_run_nm(const Entity& ship, const WeaponInventoryItem& weapon) {
    return weapon.max_range_nm * game_missile_reach::run_factor(reach_shooter(ship));
}

double Simulation::air_launch_limit_nm(const Entity& ship, const WeaponInventoryItem& weapon, const SideContact& contact) {
    return game_missile_reach::launch_limit_nm(reach_shooter(ship), {contact.estimated_lon, contact.estimated_lat,
        contact.estimated_heading_deg, contact.estimated_speed_kts, contact.motion_known}, air_run_nm(ship, weapon), weapon.speed_kts);
}

// Whether the weapon still gets there when the target keeps its course, from what the side knows.
bool Simulation::gets_there(const Entity& ship, const SideContact& contact, const WeaponInventoryItem& weapon) {
    const auto& torpedo = weapon.payload;
    if (torpedo.slow.kts <= 0.0) return gets_there(ship, contact, weapon.speed_kts, weapon.max_range_nm);
    for (const auto& setting : {torpedo.fast, torpedo.medium, torpedo.slow})
        if (setting.kts > 0.0 && gets_there(ship, contact, setting.kts, setting.range_nm)) return true;
    return false;
}

bool Simulation::gets_there(const Entity& ship, const SideContact& contact, double speed_kts, double range_nm) {
    if (speed_kts <= 0.0 || (contact.motion_known && contact.estimated_speed_kts >= speed_kts)) return true; // No telling.
    const auto [x, y] = game_missile_guidance::predicted_aim_point(ship.lon, ship.lat, contact.estimated_lon, contact.estimated_lat,
        contact.motion_known, contact.estimated_heading_deg, contact.estimated_speed_kts, speed_kts);
    return geo::distance(ship, geo::Place{x, y}) <= range_nm;
}

// Returns a torpedo to add after the weapon loop: adding one during it
// would invalidate the loop.
// GR-018: a weapon starts at the height of whatever launches it.
double Simulation::launch_height_m(const Entity& launcher) const {
    const double deck = game_horizon_catalog.height_m(GameHorizonCategory::VeryLow);
    return launcher.vertical.domain == OperatingDomain::Air ? launcher.vertical.altitude_m.value_or(deck) : deck;
}

bool Simulation::launch_single_missile(Entity& ship, Entity& enemy,
                            WeaponInventoryItem& weapon, bool auto_triggered,
                            TorpedoSpeed speed_order, const WeaponPath& path) {
    if (ship.cannot_fire() || weapon.mounts_left <= 0) {
        if (!auto_triggered) reject_out_of_action(ship, weapon);
        return false;
    }
    if (const auto kind = gr017_munition(weapon, enemy))
        return launch_gr017_weapon(ship, enemy, weapon, *kind, auto_triggered, speed_order, path);
    if (weapon.category != WeaponInventoryCategory::Missile || weapon.quantity <= 0 ||
        weapon.max_range_nm <= 0.0 || weapon.speed_kts <= 0.0) return false;
    if (auto_triggered && ship.unmanned.fitted) return false; // Harpoon V 2.5: no reaction fire.
    if (weapon.bomb != strikes::BombKind::None) return order_bombs(ship, enemy, &weapon, auto_triggered ? weapon.quantity : 1, path.aim_part, auto_triggered);
    if (ship.vertical.depth_m > game_vertical_motion::MAX_MISSILE_LAUNCH_DEPTH_M) {
        if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s is too deep to fire missiles (%.0f m, limit %.0f m)",
                  side_str(ship.side), ship.name, ship.vertical.depth_m,
                  game_vertical_motion::MAX_MISSILE_LAUNCH_DEPTH_M);
        return false;
    }
    if (ship.submerged() && !game_vertical_motion::missile_launch_speed(ship.speed_kts)) {
        if (!auto_triggered) {
            log_event("LAUNCH REJECTED: [%s] %s fires missiles only at %.0f to %.0f kt (now %.1f)", side_str(ship.side), ship.name,
                      game_vertical_motion::MIN_MISSILE_LAUNCH_KTS, game_vertical_motion::MAX_MISSILE_LAUNCH_KTS, ship.speed_kts);
            side_weapon_event(ship.side, std::string("NOT FIRED: ") + ship.name + " can launch missiles only at 3 to 10 kt");
        }
        return false;
    }

    const FireControlQuality quality = side_fcs_quality(ship.side, enemy);
    const bool bearing_only = quality == FireControlQuality::BearingOnly && weapon.bearing_only_launch;
    const SideContact* contact = contact_for(ship.side, enemy.id);
    MissileLaunchSolution solution{};
    solution.origin_lon = ship.lon;
    solution.origin_lat = ship.lat;
    solution.launched_sec = sim_time;
    if (bearing_only) {
        // Decide only on what this side knows: refusing because of the
        // target's true domain or range would reveal it.
        if (contact->classified && contact->contact_type != "surface" &&
            contact->contact_type != "emitter") {
            if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s is not rated for a contact classified %s",
                      side_str(ship.side), weapon.name.c_str(), contact->contact_type.c_str());
            return false;
        }
        std::optional<game_missile_guidance::OwnBearing> bearing;
        if (const auto side = platform_contacts.find(ship.side); side != platform_contacts.end())
            if (const auto observer = side->second.find(ship.id); observer != side->second.end())
                if (const auto custody = observer->second.find(enemy.id); custody != observer->second.end())
                    bearing = game_missile_guidance::own_bearing(custody->second, sim_time);
        if (!bearing) {
            if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s holds no current line of bearing of its own to this contact",
                      side_str(ship.side), ship.name);
            return false;
        }
        solution.bearing_only = true;
        solution.bearing_deg = bearing->degrees;
        solution.bearing_sigma_deg = bearing->sigma_deg;
    }

    if (!bearing_only && !rated_against(ship, weapon, enemy)) {
        if (!auto_triggered) log_weapon_domain_rejection("LAUNCH REJECTED", ship, weapon, enemy);
        return false;
    }

    const double d = contact_range_nm(ship.side, ship, enemy);
    if (!bearing_only && (quality < FireControlQuality::Positional ||
        d > weapon.surface_reach_nm() + 0.01)) return false;
    if (!bearing_only && d + 0.01 < weapon.min_range_nm) {
        if (!auto_triggered)
            log_event("LAUNCH REJECTED: [%s] %s is inside minimum range", side_str(ship.side), weapon.name.c_str());
        return false;
    }
    if (weapon.director_required &&
        !game_fire_control::has_compatible_director(ship, weapon.director_roles, d, relative_bearing(ship, enemy.id))) {
        std::string roles;
        for (const auto& role : weapon.director_roles) {
            if (!roles.empty()) roles += ", ";
            roles += role;
        }
        if (roles.empty()) roles = "director role not catalogued";
        if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s requires an active compatible fire-control director (%s)",
                  side_str(ship.side), weapon.name.c_str(), roles.c_str());
        return false;
    }
    const bool plotted = game_weapon_path::given(path);
    if (const auto refusal = plotted ? plan_path(ship, weapon, contact, path, weapon.speed_kts, weapon.surface_reach_nm(), solution)
                                     : arc_refusal(ship, weapon, enemy.id); !refusal.empty()) {
        if (!auto_triggered)
            log_event("LAUNCH REJECTED: [%s] %s %s", side_str(ship.side), weapon.name.c_str(), refusal.c_str());
        return false;
    }
    const MissileSeekerRuntime seeker = game_missile_guidance::seeker_from_catalogue(
        weapon.catalogue_attributes, weapon.max_range_nm);
    const auto reject = [&](const std::string& why) { // Only a player's order needs an answer; it reaches the side from here.
        if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s %s", side_str(ship.side), weapon.name.c_str(), why.c_str());
        return false;
    };
    if (const char* low = low_launch_refusal(ship, weapon)) return reject(low);
    if (const std::string tube = tube_refusal(ship, weapon); !tube.empty()) return reject(tube);
    if (sea_stops(ship, weapon)) return reject("cannot be fired in this sea");
    if (!bearing_only && !plotted) { // GR-088, by what the side knows. A player may try all the same.
        const double course = heading_to(ship, contact->estimated_lon, contact->estimated_lat), left = std::min(d, seeker.terminal_activation_range_nm);
        if (land_draws(seeker, geo::ahead(geo::estimated(*contact), course, -left), course, geo::estimated(*contact))) {
            if (auto_triggered) return false;
            side_weapon_event(ship.side, "CAUTION: land near the target can draw the seeker of " + weapon.name);
        }
    }
    if (seeker.passive_radar) { // GR-115.
        if (plotted) return reject("flies straight at its radar");
        if (!contact->observed_radar_active && !hears_radar(ship, enemy)) return reject("hears no radar of this target"); // On the rail its own seeker listens ahead.
    }
    if (enemy.land_base && game_missile_guidance::has_modelled_seeker(seeker)) return reject("has a seeker that only finds ships");
    if (!bearing_only && !seeker.passive_radar && !game_missile_guidance::has_modelled_seeker(seeker) && !within_radio_horizon(ship, enemy))
        return reject("must be steered, and the target is beyond the horizon");
    const auto pop_up = game_missile_flight::pop_up(weapon.catalogue_attributes); // GR-051.
    if (path.popup && pop_up == game_missile_flight::PopUp::None) return reject("cannot make a pop-up attack");
    if (weapon.director_required) mark_director_guiding(ship, weapon.director_roles, d);
    ship.show_flash(3, sim_time);
    if (ship.is_submarine) ship.make_launch_noise(6, sim_time); // A missile motor is Loud.

    ship.torpedo_room.fire(weapon.catalogue_id, ship.tube_stock());
    weapon.spend(1, plotted ? solution.bearing_deg - ship.heading_deg : relative_bearing(ship, enemy.id).value_or(0.0));
    ship.record_magazine_expenditure(weapon.magazine_id, 1);
    // Keep the legacy primary/alternate quantities synchronized only as
    // compatibility fields; canonical inventory remains authoritative.
    if (weapon.catalogue_id == ship.weapon_catalogue_id) ship.ammo = weapon.quantity;
    if (weapon.catalogue_id == ship.alt_weapon_catalogue_id) ship.alt_ammo = weapon.quantity;

    Entity missile{};
    missile.id = next_id++;
    missile.side = ship.side;
    missile.is_missile = true;
    missile.vertical.domain = OperatingDomain::Air;
    // Launched missiles obey the radar/ESM horizon. Without authored data
    // use the existing Very Low game profile, matching the VLow assumption
    // in point defence; weapon records may set flight_altitude_m.
    missile.vertical.ordered_elevation_m = weapon.flight_altitude_m.value_or(game_horizon_catalog.height_m(GameHorizonCategory::VeryLow));
    missile.vertical.altitude_m = ship.vertical.domain == OperatingDomain::Air ? launch_height_m(ship)
        : std::min(launch_height_m(ship), *missile.vertical.ordered_elevation_m);
    missile.contact_type = "unknown_missile";
    missile.radar_active = false;
    missile.missile_seeker = seeker;
    missile.radar_signature = weapon.radar_signature;
    std::snprintf(missile.name, sizeof(missile.name), "%s", weapon.name.c_str());
    missile.weapon_source_id = weapon.catalogue_id;
    missile.lon = ship.lon;
    missile.lat = ship.lat;
    missile.speed_kts = weapon.speed_kts;
    missile.missile_damage_dp = static_cast<int>(std::lround(weapon.damage_dp));
    missile.munition.penetration_cm = weapon.payload.penetration_cm;
    missile.munition.infrared = weapon.payload.infrared;
    missile.munition.guidance_generation = weapon.payload.guidance_generation;
    missile.fuel_remaining_nm = weapon.surface_reach_nm();
    missile.missile_initial_fuel_nm = missile.fuel_remaining_nm;
    missile.missile_launcher_id = ship.id;
    missile.fired_at_id = enemy.id;
    const auto maneuver = weapon.catalogue_attributes.value("terminal_maneuver", std::string{});
    missile.maneuver = maneuver == "weaving" ? game_point_defense::Maneuver::Weaving
        : maneuver == "none" ? game_point_defense::Maneuver::None : game_point_defense::Maneuver::Unknown;
    missile.popup = path.popup || pop_up == game_missile_flight::PopUp::Always;
    missile.warhead_kg = weapon.catalogue_attributes.value("warhead", nlohmann::json::object()).value("weight_kg", 0.0);
    missile.aim_part = path.aim_part;
    missile.cep_m = weapon.catalogue_attributes.value("cep_m", 0.0);
    missile.salvo_scout = weapon.catalogue_attributes.value("salvo_scout", false);
    if (missile.missile_seeker.passive_radar) {
        solution.launched_sec = sim_time;
        if (!bearing_only) solution.bearing_deg = heading_to(ship, contact->estimated_lon, contact->estimated_lat);
        solution.aim_lon = contact->estimated_lon; solution.aim_lat = contact->estimated_lat;
        missile.missile_launch = solution;
        missile.heading_deg = solution.bearing_deg;
        missile.update_missile_seeker_emission(d);
    } else if (game_missile_guidance::has_modelled_seeker(missile.missile_seeker)) {
        // The missile takes the launch solution, never the target entity.
        missile.missile_guidance = MissileGuidance::Midcourse;
        missile.missile_enable_distance_nm = std::max(2.0, weapon.min_range_nm);
        missile.missile_terminal_speed_kts = weapon.terminal_speed_kts;
        missile.missile_terminal_altitude_m = weapon.terminal_altitude_m
            ? *weapon.terminal_altitude_m
            : game_horizon_catalog.height_m(GameHorizonCategory::VeryLow);
        if (!bearing_only) solution.sigma_nm = contact->uncertainty_major_nm;
        if (!bearing_only && !plotted) {
            std::tie(solution.aim_lon, solution.aim_lat) = game_missile_guidance::predicted_aim_point(
                ship.lon, ship.lat, contact->estimated_lon, contact->estimated_lat,
                contact->motion_known, contact->estimated_heading_deg,
                contact->estimated_speed_kts, weapon.speed_kts);
            solution.bearing_deg = geo::bearing(ship, geo::aim(solution));
        }
        missile.missile_launch = solution;
        missile.heading_deg = solution.bearing_deg;
        missile.update_missile_seeker_emission(game_missile_guidance::activation_distance(
            solution, missile.lon, missile.lat, 0.0, missile.missile_enable_distance_nm));
    } else {
        missile.target_id = enemy.id;
        missile.munition.infrared = weapon.payload.infrared;
        if (plotted) { // GR-047: along its path first.
            missile.missile_launch = solution;
            missile.heading_deg = solution.bearing_deg;
        } else if (!steer_by_command(missile, 0.0)) {
            missile.missile_launch.aim_lon = contact->estimated_lon;
            missile.missile_launch.aim_lat = contact->estimated_lat;
            missile.heading_deg = heading_to(missile, contact->estimated_lon, contact->estimated_lat);
        }
        missile.update_missile_seeker_emission(d);
    }
    note_shot(ship, enemy);
    entities.push_back(missile);
    if (bearing_only) {
        log_event("LAUNCH: [%s] %s fired #%u %s down bearing %03.0f at #%u %s (bearing-only, Ammo left: %d)",
                  side_str(ship.side), ship.name, missile.id, missile.name, solution.bearing_deg,
                  enemy.id, enemy.name, weapon.quantity);
        char safe[384]{};
        std::snprintf(safe, sizeof(safe),
                      "[T+%06.1fs] LAUNCH: [%s] %s fired %s down bearing %03.0f at %s (range unknown; seeker searches from %.0f nm, Ammo left: %d)",
                      sim_time, side_str(ship.side), ship.name, missile.name, solution.bearing_deg,
                      name_known(*contact).c_str(),
                      missile.missile_enable_distance_nm, weapon.quantity);
        queue_side_event(ship.side, safe);
        return true;
    }
    log_event("LAUNCH%s: [%s] %s fired #%u %s at #%u %s (Range: %.1f nm, Ammo left: %d)",
              auto_triggered ? " [AUTO]" : "", side_str(ship.side), ship.name,
              missile.id, missile.name, enemy.id, enemy.name, d, weapon.quantity);
    const SideContact* observed_target = contact_for(ship.side, enemy.id);
    const std::string designation = observed_target
        ? name_known(*observed_target)
        : "CONTACT-UNKNOWN";
    char safe_launch[384]{};
    std::snprintf(safe_launch, sizeof(safe_launch),
                  "[T+%06.1fs] LAUNCH%s: [%s] %s fired %s at %s (Est Range: %.1f nm%s, Ammo left: %d)",
                  sim_time, auto_triggered ? " [AUTO]" : "", side_str(ship.side),
                  ship.name, missile.name, designation.c_str(), d, by_way_of(solution).c_str(), weapon.quantity);
    queue_side_event(ship.side, safe_launch);
    return true;
}
