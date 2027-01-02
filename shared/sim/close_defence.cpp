// Close defence. The last line against missiles: guns, chaff, decoys and jammers.
// Part of class Simulation (sim_core.hpp).
#include "sim_core.hpp"

// Deterministic, like weapon_roll. Each use gives a new number.
double Simulation::defence_roll(const Entity& unit) { return game_radar_detection_roll(unit.id, ++defence_rolls, 0x580000, sim_time); }

double Simulation::catalogue_number(const WeaponInventoryItem& item, const char* key) {
    const auto found = item.catalogue_attributes.find(key);
    return found != item.catalogue_attributes.end() && found->is_number() ? found->get<double>() : 0.0;
}

bool Simulation::catalogue_flag(const WeaponInventoryItem& item, const char* key) {
    const auto found = item.catalogue_attributes.find(key);
    return found != item.catalogue_attributes.end() && *found == true;
}

bool Simulation::is_anti_air_gun(const WeaponInventoryItem& item) {
    return item.category == WeaponInventoryCategory::Gun && item.mounts_left > 0 && item.rounds_per_salvo > 0 &&
        item.quantity >= item.rounds_per_salvo && catalogue_number(item, "harpoon_aa_strength") > 0.0 &&
        game_weapon_employment::lists(item.target_domains, "air");
}

// An anti-ship missile on its way to a known ship.
bool Simulation::homes_on_ship(const Entity& missile) {
    return missile.is_missile && missile.munition.kind == Munition::AntiShip &&
        (missile.missile_guidance == MissileGuidance::Direct || missile.missile_guidance == MissileGuidance::Terminal);
}

// Channels of each radar taken by missiles in flight (Harpoon V 7.3.5): they cannot aim guns as well.
std::vector<int> Simulation::channels_guiding(const Entity& ship) const {
    std::vector<int> busy(ship.radars.size(), 0);
    std::set<uint32_t> targets;
    for (const auto& shot : entities) {
        if (!shot.alive || !shot.is_missile || shot.missile_launcher_id != ship.id || shot.munition.director_roles.empty() ||
            !targets.insert(shot.munition.intended_target_id).second) continue;
        for (size_t i = 0; i < ship.radars.size(); ++i)
            if (busy[i] < ship.radars[i].engagement_channels &&
                game_fire_control::director_roles_match(ship.radars[i], shot.munition.director_roles, 0.0) &&
                radar_sensor::transmitting(ship, ship.radars[i])) { ++busy[i]; break; }
    }
    return busy;
}

double Simulation::strength_against(const Entity& missile, double strength, bool sea_skimmer_capable) {
    return strength + game_point_defense::modifier({missile.speed_kts, missile.vertical.altitude_m.value_or(0.0),
        static_cast<int>(missile.radar_signature), missile.maneuver, missile.popped},
        sea_skimmer_capable, game_vertical_motion::VERY_LOW_ALTITUDE_M);
}

bool Simulation::guns_could_hit(const Entity& missile, const std::vector<WeaponInventoryItem*>& guns) {
    if (guns.empty()) return false; // A slow missile is easy to hit, but not with nothing.
    double strength = 0.0;
    bool capable = false;
    for (const auto* gun : guns) { strength += catalogue_number(*gun, "harpoon_aa_strength"); capable = capable || catalogue_flag(*gun, "sea_skimmer_capable"); }
    return game_point_defense::hit_chance(strength_against(missile, strength, capable)) > 0.0;
}

// One attack on one missile. Returns true when it is destroyed.
bool Simulation::gun_attack(Entity& ship, Entity& missile, double strength, bool sea_skimmer_capable, double caliber_mm, const std::string& guns) {
    const double modified = strength_against(missile, strength, sea_skimmer_capable);
    const double chance = game_point_defense::hit_chance(modified);
    const bool hit = defence_roll(ship) < chance;
    ++missile.gun_attacks;
    log_event("POINT DEFENSE%s: [%s] %s %s vs #%u %s at %.2f nm | AA %.1f | Ph %.0f%%", hit ? " KILL" : "", side_str(ship.side),
              ship.name, guns.c_str(), missile.id, missile.name, distance(ship, missile), modified, chance * 100.0);
    if (!hit) return false;
    missile.alive = false;
    side_weapon_event(ship.side, std::string("POINT DEFENSE: ") + ship.name + " destroyed a missile with " + guns);
    side_weapon_event(missile.side, std::string("WEAPON LOST: ") + missile.name + " shot down");
    strike_with_debris(missile, caliber_mm);
    return true;
}

void Simulation::spend_on_missile(Entity& ship, WeaponInventoryItem& gun, double relative_deg) {
    const int wanted = game_point_defense::rounds(catalogue_number(gun, "caliber_mm"), gun.rounds_per_salvo, gun.reload_sec);
    for (int fired = 0; fired < wanted && gun.quantity >= gun.rounds_per_salvo &&
         game_firing_arcs::covers(gun.arc_now(gun.rounds_per_salvo), relative_deg); fired += gun.rounds_per_salvo) {
        gun.spend(gun.rounds_per_salvo, relative_deg);
        ship.record_magazine_expenditure(gun.magazine_id, gun.rounds_per_salvo);
    }
    if (gun.catalogue_id == ship.gun_catalogue_id) ship.gun_ammo = gun.quantity;
}

// GR-058. Every self-directed mount and every director has its own shots, so a
// large enough salvo gets through.
void Simulation::defend_close_in(Entity& ship) {
    namespace pd = game_point_defense;
    if (!ship.alive || ship.is_missile || !ship.doctrine[DoctrineField::AutoPointDefense] ||
        ship.doctrine.self_defense() == DoctrinePosture::Hold || ship.cannot_fire()) return;
    if (!ship.land_base && game_gunnery::sea_steps(sea_state, ship.visual_size()) == game_gunnery::CANNOT_FIRE) return; // 7.6.
    std::vector<Entity*> missiles;
    for (auto& e : entities)
        if (e.alive && homes_on_ship(e) && e.target_id == ship.id && distance(e, ship) <= pd::BAND_NM) missiles.push_back(&e);
    if (missiles.empty()) return;
    // Those that nobody has fired at yet, then the first to arrive.
    const auto next = [&](const auto& suits) {
        Entity* best = nullptr;
        const auto arrival = [&](const Entity& m) { return m.speed_kts > 0.0 ? distance(m, ship) / m.speed_kts : 1e9; };
        for (Entity* m : missiles)
            if (m->alive && suits(*m) && (!best || m->gun_attacks < best->gun_attacks ||
                (m->gun_attacks == best->gun_attacks && arrival(*m) < arrival(*best)))) best = m;
        return best;
    };
    const auto off_bow = [&](const Entity& m) { return heading_to(ship, m.lon, m.lat) - ship.heading_deg; };

    // Guns with directors come first: the self-directed ones have a second shot for what is left.
    const auto busy = channels_guiding(ship);
    for (size_t i = 0; i < ship.radars.size(); ++i) {
        auto& radar = ship.radars[i];
        if (!radar.fire_control_director || !radar_sensor::transmitting(ship, radar) || ship.radar_damaged) continue;
        radar.gun_shots.resize(static_cast<size_t>(std::max(1, radar.engagement_channels)));
        for (size_t channel = static_cast<size_t>(busy[i]); channel < radar.gun_shots.size(); ++channel) {
            if (!radar.gun_shots[channel].ready(sim_time, false)) continue;
            // The guns this director can aim at a missile: first those that can hit it
            // alone, then those no other director is using, then the strongest.
            const auto battery = [&](const Entity& m) {
                std::vector<WeaponInventoryItem*> guns;
                for (auto& gun : ship.weapon_inventory)
                    if (is_anti_air_gun(gun) && gun.director_required && gun.mounts_left > mounts_aimed(gun) &&
                        game_fire_control::director_roles_match(radar, gun.director_roles, distance(ship, m), off_bow(m)) &&
                        game_firing_arcs::covers(gun.arc_now(gun.rounds_per_salvo), off_bow(m))) guns.push_back(&gun);
                std::stable_sort(guns.begin(), guns.end(), [&](auto* a, auto* b) {
                    const auto rank = [&](WeaponInventoryItem* gun) {
                        return std::tuple(!guns_could_hit(m, {gun}), mounts_aimed(*gun), -catalogue_number(*gun, "harpoon_aa_strength")); };
                    return rank(a) < rank(b); });
                return guns;
            };
            Entity* target = next([&](const Entity& m) { return aware_of(ship, m.id) && guns_could_hit(m, battery(m)); });
            if (!target) continue;
            // Guns that share the only free director fire together. With more
            // directors, each kind of gun gets one of its own.
            auto guns = battery(*target);
            if (guns_could_hit(*target, {guns.front()}))
                guns.resize(guns.size() - std::min(guns.size() - 1, free_directors(ship, busy, i, channel)));
            // Strengths add up, and one gun that can follow a sea skimmer is enough for all.
            // Fragments go by the lightest gun, which hits nearest the ship.
            double strength = 0.0, caliber = 1e9;
            bool capable = false;
            std::string names;
            for (auto* gun : guns) {
                strength += catalogue_number(*gun, "harpoon_aa_strength");
                capable = capable || catalogue_flag(*gun, "sea_skimmer_capable");
                caliber = std::min(caliber, catalogue_number(*gun, "caliber_mm"));
                names += (names.empty() ? "" : " and ") + gun->name;
                gun->director_shots.erase(std::remove_if(gun->director_shots.begin(), gun->director_shots.end(),
                    [&](double at) { return at + game_point_defense::WINDOW_SEC <= sim_time + 1e-9; }), gun->director_shots.end());
                gun->director_shots.push_back(sim_time);
                spend_on_missile(ship, *gun, off_bow(*target));
            }
            radar.gun_shots[channel].fire(sim_time);
            radar.guiding_until_sec = sim_time + DIRECTOR_EMISSION_HOLD_SEC;
            gun_attack(ship, *target, strength, capable, caliber, names);
        }
    }

    for (auto& gun : ship.weapon_inventory) {
        if (!is_anti_air_gun(gun) || gun.director_required) continue;
        const bool autonomous = catalogue_flag(gun, "autonomous_ciws");
        gun.mount_shots.resize(static_cast<size_t>(std::max(1, gun.mounts)));
        int working = gun.mounts_left;
        for (size_t mount = 0; mount < gun.mount_shots.size(); ++mount) {
            const bool placed = mount < gun.arcs.size();
            if (placed ? gun.arcs[mount].wrecked || gun.arcs[mount].rounds < gun.rounds_per_salvo : working-- <= 0) continue;
            if (!is_anti_air_gun(gun) || !gun.mount_shots[mount].ready(sim_time, autonomous)) continue;
            Entity* target = next([&](const Entity& m) {
                return (autonomous || aware_of(ship, m.id)) && // GR-081: only those with a radar of their own find it themselves.
                    (!placed || game_firing_arcs::covers(gun.arcs[mount].arc, off_bow(m))) && guns_could_hit(m, {&gun}); });
            if (!target) continue;
            gun.mount_shots[mount].fire(sim_time);
            const int rounds = std::min(placed ? gun.arcs[mount].rounds : gun.quantity,
                pd::rounds(catalogue_number(gun, "caliber_mm"), gun.rounds_per_salvo, gun.reload_sec));
            if (placed) gun.arcs[mount].rounds -= rounds;
            gun.quantity -= rounds;
            ship.record_magazine_expenditure(gun.magazine_id, rounds);
            if (gun.catalogue_id == ship.gun_catalogue_id) ship.gun_ammo = gun.quantity;
            if (gun.quantity < gun.rounds_per_salvo) side_weapon_event(ship.side, std::string("OUT OF AMMUNITION: ") + ship.name + " " + gun.name);
            gun_attack(ship, *target, catalogue_number(gun, "harpoon_aa_strength"), catalogue_flag(gun, "sea_skimmer_capable"),
                       catalogue_number(gun, "caliber_mm"), gun.name);
        }
    }
}

// Mounts of this gun that a director has fired in the last 30 seconds.
int Simulation::mounts_aimed(const WeaponInventoryItem& gun) const {
    return static_cast<int>(std::count_if(gun.director_shots.begin(), gun.director_shots.end(),
        [&](double at) { return sim_time + 1e-9 < at + game_point_defense::WINDOW_SEC; }));
}

// Other gun directors that could still take a target now, after this one.
size_t Simulation::free_directors(const Entity& ship, const std::vector<int>& busy, size_t radar_index, size_t channel_index) const {
    size_t count = 0;
    for (size_t i = radar_index; i < ship.radars.size(); ++i) {
        const auto& radar = ship.radars[i];
        if (!game_fire_control::director_roles_match(radar, {"gun"}, 0.0) || !radar_sensor::transmitting(ship, radar)) continue;
        for (int c = i == radar_index ? static_cast<int>(channel_index) + 1 : busy[i]; c < std::max(1, radar.engagement_channels); ++c)
            if (static_cast<size_t>(c) >= radar.gun_shots.size() || radar.gun_shots[static_cast<size_t>(c)].ready(sim_time, false)) ++count;
    }
    return count;
}

// Harpoon V 8.1.5: a missile destroyed this close can still shower its target with
// fragments. They break things but cost no damage points.
void Simulation::strike_with_debris(const Entity& missile, double caliber_mm) {
    namespace crit = game_critical_hits;
    Entity* ship = find_by_id(missile.target_id);
    if (!ship || !ship->alive || ship->is_missile || ship->land_base || !homes_on_ship(missile) ||
        distance(missile, *ship) > game_point_defense::BAND_NM) return;
    const int chance = game_point_defense::debris_pct(caliber_mm, missile.speed_kts);
    if (chance <= 0 || damage_die(*ship, 100) > chance) return;
    const int hits = crit::missile_extra(missile.missile_damage_dp, damage_die(*ship, 6)) / 2;
    std::vector<std::string> report;
    double secondary_dp = 0.0;
    if (ship->damage.sensors_fitted < 0) ship->damage.sensors_fitted = sensor_count(*ship);
    for (int n = 0; n < hits && ship->alive; ++n) {
        auto hit = crit::roll(crit::Column::Airburst, damage_die(*ship, 100));
        if (hit == crit::Hit::FlightDeck && !ship->aviation_ship()) hit = crit::Hit::Weapon;
        // Any armor stops fragments. Sensors stand above it, unless they have their own.
        if ((ship->armor.any() && hit != crit::Hit::Sensor) || shielded(*ship, hit, 0.0)) continue;
        if (hit == crit::Hit::Weapon) hit_weapon(*ship, secondary_dp, report, 0.0, false);
        else apply_critical_hit(*ship, hit, 1.0, false, secondary_dp, report);
    }
    if (!ship->alive) return;
    update_speed_limit(*ship);
    std::string text = "struck by fragments of a missile";
    for (const auto& item : report) text += ", " + item;
    tell_damage(*ship, "DAMAGE", text);
    if (secondary_dp > 0.0) apply_hull_damage(*ship, secondary_dp, "Fragments");
}

// GR-059.
bool Simulation::jammer_works(const Entity& ship) {
    return ship.alive && ship.jammer_fitted && !ship.damage.power_out && !ship.damage.abandoned() &&
        ship.doctrine.self_defense() != DoctrinePosture::Hold;
}

// GR-085: on the air while a missile's radar seeker holds the ship. The sensors hear it from the next step.
void Simulation::run_jammers() {
    constexpr double SAID_AGAIN_SEC = 60.0;
    for (auto& ship : entities) {
        if (ship.is_missile || !ship.jammer_fitted) { ship.jamming = false; continue; }
        ship.jamming = jammer_works(ship) && std::any_of(entities.begin(), entities.end(), [&](const Entity& m) {
            return m.alive && m.is_missile && m.missile_guidance == MissileGuidance::Terminal && m.munition.kind == Munition::AntiShip && m.target_id == ship.id; });
        if (!ship.jamming) continue;
        if (ship.jammed_sec < 0.0 || sim_time - ship.jammed_sec > SAID_AGAIN_SEC) {
            log_event("JAMMING: [%s] %s jams a missile seeker with %s", side_str(ship.side), ship.name, ship.jammer_name);
            side_weapon_event(ship.side, std::string("JAMMING: ") + ship.name + " jams a missile seeker with " + ship.jammer_name);
        }
        ship.jammed_sec = sim_time;
    }
}

// GR-059. One throw when the missile arrives. True when it hits.
bool Simulation::missile_hits(Entity& missile, const Entity& ship) {
    if (ship.land_base) return true; // Its error is where it lands (GR-117).
    if (missile.missile_guidance != MissileGuidance::Terminal) { // GR-128: no radar seeker to deceive. Flares go up with the chaff, and draw a seeker of heat.
        const auto& m = missile.munition;
        const bool flares = m.infrared && ship.chaff_timer_sec > 0.0;
        const double chance = game_countermeasures::hit_chance(static_cast<int>(ship.radar_signature), m.guidance_generation, ship.ecm_generation, false, flares);
        const bool hit = defence_roll(missile) < chance;
        log_event("GUIDED %s: #%u %s (generation %d) vs %s%s | Ph %.0f%%", hit ? "HIT" : "MISS", missile.id, missile.name, m.guidance_generation, ship.name, flares ? ", flares" : "", chance * 100.0);
        return hit;
    }
    const auto& seeker = missile.missile_seeker;
    const int generation = seeker.eccm_generation > 0 ? seeker.eccm_generation
        : seeker.generation > 0 ? seeker.generation : game_countermeasures::DEFAULT_SEEKER;
    const bool decoys = ship.chaff_timer_sec > 0.0;
    const bool jammer = jammer_works(ship) && !seeker.home_on_jam; // GR-115: that one it follows.
    const double chance = game_countermeasures::hit_chance(static_cast<int>(ship.radar_signature), generation,
        ship.ecm_generation, jammer, decoys);
    const bool hit = defence_roll(missile) < chance;
    log_event("SEEKER %s: #%u %s (generation %d) vs %s (generation %d%s%s) | Ph %.0f%%", hit ? "HIT" : "MISS", missile.id, missile.name,
              generation, ship.name, ship.ecm_generation, jammer ? ", jammer" : "", decoys ? ", decoys" : "", chance * 100.0);
    return hit;
}

// It flies on over the ship and looks for another, but never comes back.
void Simulation::fly_past(Entity& missile, const Entity& ship) {
    const bool radar = missile.missile_guidance != MissileGuidance::Direct;
    const bool jammer = radar && jammer_works(ship), decoys = (radar || missile.munition.infrared) && ship.chaff_timer_sec > 0.0;
    side_weapon_event(ship.side, std::string("MISSILE MISSED: ") + ship.name +
        (jammer && decoys ? ", jammer and decoys at work" : jammer ? ", jammer at work" : decoys ? ", decoys at work" : ""));
    missile.passed_ids.push_back(ship.id);
    missile.target_id = 0;
    missile.missile_missed_scans = 0;
    const bool steered = missile.missile_guidance == MissileGuidance::Direct;
    if (missile.popped || steered) { // Diving, it has no second chance (7.4.8). Nor has one without a seeker that searches.
        log_event("MISSILE SPLASH: #%u %s missed%s", missile.id, missile.name, steered ? "" : " after its pop-up");
        missile.alive = false;
        return;
    }
    missile.missile_guidance = MissileGuidance::Search;
    missile.missile_launch.path.clear();
    missile.missile_launch.aim_reached = true;
}

bool Simulation::try_deploy_chaff(Entity& ship, bool respect_reserve, bool auto_triggered) {
    if (respect_reserve && ship.chaff_count <= static_cast<int>(ship.doctrine[DoctrineField::ChaffReserve])) {
        return false;
    }
    if (ship.chaff_count > 0 && ship.chaff_timer_sec <= 0.0) {
        ship.chaff_count--;
        for (auto& store : ship.countermeasure_inventory) if (store.countermeasure_type == "chaff" && store.quantity > 0) { --store.quantity; ship.record_magazine_expenditure(store.magazine_id, 1); break; }
        ship.chaff_timer_sec = 25.0;
        log_event("COUNTERMEASURES%s: [%s] %s deployed CHAFF SALVO (%d remaining)",
                  auto_triggered ? " [AUTO]" : "",
                  side_str(ship.side), ship.name, ship.chaff_count);
        return true;
    }
    return false;
}
