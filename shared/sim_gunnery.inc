    // GR-069: aiming and firing guns at ships and bases. Part of Simulation.

    struct GunAim {
        game_gunnery::Aim aim = game_gunnery::Aim::None;
        double visibility = 100.0;
        bool land_clutter = false;
        std::string refusal;
        bool possible() const { return aim != game_gunnery::Aim::None; }
    };

    // How far this ship can see another of medium size, in the present light and weather.
    double gun_sight_nm(const Entity& ship) const {
        const bool dark = ship.optical_director != 2 && sighting.is_night(sim_time, map_center_lat, map_center_lon);
        return game_visual::surface_to_surface_kyd(ship.visual_size(), 1,
            sighting.visibility(dark, game_sensor_environment.rain, sim_time)) * game_visual::NM_PER_KYD;
    }

    static double gun_number(const WeaponInventoryItem& gun, const char* key) {
        const auto value = gun.catalogue_attributes.find(key);
        return value != gun.catalogue_attributes.end() && value->is_number() ? value->get<double>() : 0.0;
    }

    // Radar first; then an optical director; then the gun's own sights.
    GunAim aim_gun(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm) const {
        using game_gunnery::Aim;
        GunAim result;
        if (ship.vertical.domain == OperatingDomain::Surface && !ship.land_base &&
            game_gunnery::sea_steps(sea_state, ship.visual_size()) == game_gunnery::CANNOT_FIRE) {
            result.refusal = "cannot be aimed in this sea";
            return result;
        }
        const bool radar = gun_has_director(ship, gun, range_nm);
        const bool at_air = target.vertical.domain == OperatingDomain::Air;
        if (at_air) {
            if (radar) result.aim = Aim::Radar; else result.refusal = "requires a radiating fire-control director that covers the target";
            return result;
        }
        const auto view = evaluate_detection_environment(ship, target);
        result.visibility = view.visibility_percent;
        result.land_clutter = view.land_clutter > 0;
        if (radar) { result.aim = Aim::Radar; return result; }
        const bool electro = ship.optical_director == 2;
        if (electro) result.visibility = sighting.visibility(false, game_sensor_environment.rain, sim_time);
        const double d = distance(ship, target);
        if ((ship.optical_director || gun.local_control) && view.visual_path && d <= view.visual_horizon_nm &&
            d <= game_visual::surface_to_surface_kyd(ship.visual_size(), target.visual_size(), result.visibility) * game_visual::NM_PER_KYD)
            result.aim = electro ? Aim::ElectroOptic : ship.optical_director ? Aim::Optical : Aim::Local;
        else if (gun.sighted_id == target.id && sim_time - gun.sighted_sec <= game_damage::GUN_TURN_SEC)
            result.aim = Aim::DeadReckoning;
        else
            result.refusal = ship.optical_director || gun.local_control
                ? "requires a radiating fire-control director that covers the target, or a clear view of it"
                : "requires a radiating fire-control director that covers the target";
        return result;
    }

    // 8.3.3: a friendly ship close to the line of fire stops guns that shoot flat.
    const Entity* in_line_of_fire(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target) const {
        const double range = distance(ship, target), toward = heading_to(ship, target.x_nm, target.y_nm);
        for (const Entity& other : entities) {
            if (other.id == ship.id || other.id == target.id || !other.alive || other.side != ship.side || other.is_missile ||
                other.land_base || other.vertical.domain != OperatingDomain::Surface) continue;
            const double d = distance(ship, other);
            if (d < range && !game_gunnery::plunging(game_gunnery::band(gun.gun_damage, gun.max_range_nm, d)) &&
                std::abs(std::remainder(heading_to(ship, other.x_nm, other.y_nm) - toward, 360.0)) <= game_gunnery::LINE_OF_FIRE_DEG)
                return &other;
        }
        return nullptr;
    }

    // Everything but the reloading time.
    bool gun_can_fire_at(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm) {
        return gun.mounts_left > 0 && gun_can_engage(ship, gun, target, range_nm) && bears(ship, gun, target.id) &&
            aim_gun(ship, gun, target, range_nm).possible() &&
            (target.vertical.domain == OperatingDomain::Air || !in_line_of_fire(ship, gun, target));
    }

    // Light guns are kept for aircraft and missiles while a larger one can fire.
    bool gun_held_back(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm) {
        if (target.vertical.domain == OperatingDomain::Air || gun_number(gun, "caliber_mm") >= game_gunnery::MAIN_GUN_MM) return false;
        return std::any_of(ship.weapon_inventory.begin(), ship.weapon_inventory.end(), [&](const WeaponInventoryItem& other) {
            return other.category == WeaponInventoryCategory::Gun && gun_number(other, "caliber_mm") >= game_gunnery::MAIN_GUN_MM &&
                gun_can_fire_at(ship, other, target, range_nm);
        });
    }

    int gun_hit_steps(const Entity& ship, const Entity& target, const WeaponInventoryItem& gun, const GunAim& aim,
                      game_gunnery::Band band, double range_nm, int barrels) const {
        namespace g = game_gunnery;
        const double now = sim_time;
        int steps = g::barrel_steps(barrels) + g::aim_steps(aim.aim) +
            g::visibility_steps(aim.aim, aim.visibility, target.damage.fire_pct > 0.0);
        if (ship.shelled_sec < 0.0 || now - ship.shelled_sec > game_damage::GUN_TURN_SEC) ++steps; // Nobody shoots back.
        if (ship.vertical.domain == OperatingDomain::Surface && !ship.land_base) steps += std::max(-6, g::sea_steps(sea_state, ship.visual_size()));
        if (range_nm <= g::short_range_nm(gun.gun_damage, gun.max_range_nm) / 2.0 && aim.visibility >= g::POINT_BLANK_VISIBILITY)
            steps += g::POINT_BLANK_STEPS;
        if (aim.aim == g::Aim::Radar && aim.land_clutter && !target.land_base) --steps;
        const double caliber = gun_number(gun, "caliber_mm");
        if (g::by_eye(aim.aim) && g::plunging(band))
            for (const auto& splash : target.splashes)
                if (splash.shooter != ship.id && splash.size == g::splash_size(caliber) && now - splash.time_sec <= game_damage::GUN_TURN_SEC) --steps;
        const bool heavy = caliber > game_ship_handling::LIGHT_GUN_MM; // GR-033.
        if (heavy && ship.steers_evasively()) steps -= game_ship_handling::EVASIVE_SHOOTER_STEPS;
        steps += g::speed_steps(target.speed_kts);
        if (target.land_base) return steps + g::aspect_steps(0, game_collision::Aspect::Broad); // 11.4: a base is as large as the largest ship.
        if (heavy && target.steers_evasively()) steps -= game_ship_handling::evasive_target_steps(target.hull().size);
        game_collision::Vessel seen{};
        seen.course_deg = target.heading_deg;
        seen.bearing_deg = heading_to(target, ship.x_nm, ship.y_nm);
        return steps + g::aspect_steps(target.visual_size(), game_collision::aspect(seen));
    }

    // Armor-piercing shells when they are expected to do more to a ship whose class is
    // known. Large guns also load them for a ship that is not.
    bool loads_armor_piercing(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, game_gunnery::Band band) const {
        if (!gun.penetrating.fitted() || target.land_base || target.vertical.domain == OperatingDomain::Air) return false;
        const SideContact* contact = contact_for(ship.side, target.id);
        if (!contact || !contact->platform_identified) return gun_number(gun, "caliber_mm") >= game_gunnery::LARGE_GUN_MM;
        const size_t i = game_gunnery::index(band);
        const double deck = game_armor::deck_pct(game_gunnery::typical_share(band)) / 100.0;
        const auto worth = [&](double damage, double belt_cm, double deck_cm) {
            const auto part = [&](double cm, double armor_cm) { return game_armor::goes_through(cm, armor_cm) ? 1.0 : 0.5; };
            return damage * ((1.0 - deck) * part(belt_cm, target.armor.belt_cm) + deck * part(deck_cm, target.armor.deck_cm));
        };
        const auto he = game_armor::shell(gun_number(gun, "caliber_mm"), game_gunnery::typical_share(band));
        return worth(gun.penetrating.damage_dp[i], gun.penetrating.belt_cm[i], gun.penetrating.deck_cm[i]) >
            worth(gun.gun_damage.empty() ? 0.0 : gun.gun_damage[std::min(i, gun.gun_damage.size() - 1)].damage_dp, he.belt_cm, he.deck_cm);
    }

    void land_shells(Entity& target, const WeaponInventoryItem& gun, game_gunnery::Band band, double range_nm, int barrels,
                     bool armor_piercing, bool point_blank) {
        const size_t i = game_gunnery::index(band);
        const double caliber = gun_number(gun, "caliber_mm"), share = game_gunnery::typical_share(band);
        const double multiplier = game_gunnery::damage_multiplier(barrels, band) * (point_blank ? 2.0 : 1.0);
        const double turn = armor_piercing ? gun.penetrating.damage_dp[i] * gun.reload_sec / game_damage::GUN_TURN_SEC
            : game_damage::gun_burst_damage(gun.gun_damage, range_nm, gun.reload_sec);
        game_critical_hits::Source source{game_critical_hits::Cause::Gun, gun.damage_dp, caliber};
        const auto he = game_armor::shell(caliber, share);
        const int deck_pct = game_armor::deck_pct(share);
        source.on_deck = deck_pct > 0 && target.armor.any() && damage_die(target, 100) <= deck_pct;
        source.penetration_cm = armor_piercing ? (source.on_deck ? gun.penetrating.deck_cm[i] : gun.penetrating.belt_cm[i])
            : source.on_deck ? he.deck_cm : he.belt_cm;
        if (caliber >= game_armor::DECK_SHELL_MM) source.deck_pct = deck_pct;
        apply_hull_damage(target, turn * multiplier, gun.name.c_str(), source);
    }

    // One salvo from every mount that bears. The rules throw once for three minutes of
    // fire; here each salvo is thrown for and does its share of that damage.
    void fire_surface_salvo(Entity& ship, Entity& target, WeaponInventoryItem& gun, double range_nm, bool automatic) {
        namespace g = game_gunnery;
        const GunAim aim = aim_gun(ship, gun, target, range_nm);
        if (!aim.possible()) return;
        if (aim.aim == g::Aim::Radar && gun.director_required) mark_director_guiding(ship, gun.director_roles, range_nm);
        if (g::by_eye(aim.aim) && aim.aim != g::Aim::DeadReckoning) { gun.sighted_id = target.id; gun.sighted_sec = sim_time; }
        const int mounts = gun.spend_salvo(relative_bearing(ship, target.id).value_or(0.0));
        if (mounts <= 0) return;
        ship.record_magazine_expenditure(gun.magazine_id, mounts * gun.rounds_per_salvo);
        if (gun.catalogue_id == ship.gun_catalogue_id) ship.gun_ammo = gun.quantity; // Compatibility/display adapter.
        const int barrels = mounts * gun.barrels;
        const auto band = g::band(gun.gun_damage, gun.max_range_nm, range_nm);
        const double chance = g::chance(ship.gunnery_standard, band, gun_hit_steps(ship, target, gun, aim, band, range_nm, barrels));
        const bool piercing = loads_armor_piercing(ship, gun, target, band);
        const bool point_blank = range_nm <= g::short_range_nm(gun.gun_damage, gun.max_range_nm) / 2.0 && aim.visibility >= g::POINT_BLANK_VISIBILITY;

        auto& splashes = target.splashes;
        const int size = g::splash_size(gun_number(gun, "caliber_mm"));
        splashes.erase(std::remove_if(splashes.begin(), splashes.end(), [&](const g::Splash& s) {
            return sim_time - s.time_sec > game_damage::GUN_TURN_SEC || (s.shooter == ship.id && s.size == size); }), splashes.end());
        splashes.push_back({ship.id, size, sim_time});

        const bool hit = defence_roll(ship) <= chance;
        log_event("GUNFIRE %s%s: [%s] %s %s %s at %.1f nm (%d barrels, %s range, %s, %s, %.0f%%; Ammo: %d)",
                  hit ? "HIT" : "MISS", automatic ? " [AUTO]" : "", side_str(ship.side), gun.name.c_str(),
                  hit ? "scored direct hits on" : "bracketed", target.name, range_nm, barrels, g::BAND_NAMES[g::index(band)],
                  g::AIM_NAMES[static_cast<int>(aim.aim)], piercing ? gun.penetrating.type.c_str() : "HE", chance * 100.0, gun.quantity);
        report_gunfire(ship, target, gun_number(gun, "caliber_mm"), range_nm, hit);
        if (hit) land_shells(target, gun, band, range_nm, barrels, piercing, point_blank);
        else if (!target.land_base) endanger_neighbours(ship, target, gun, aim, band, range_nm, barrels, piercing);
    }

    // 7.3: shells that miss may strike whoever is near the target, friend or foe, as if one band farther away.
    void endanger_neighbours(Entity& ship, Entity& target, const WeaponInventoryItem& gun, const GunAim& aim,
                             game_gunnery::Band band, double range_nm, int barrels, bool piercing) {
        namespace g = game_gunnery;
        if (band == g::Band::Extreme) return;
        const auto farther = static_cast<g::Band>(g::index(band) + 1);
        const double toward = heading_to(ship, target.x_nm, target.y_nm);
        for (Entity& other : entities) {
            if (other.id == ship.id || other.id == target.id || !other.alive || other.is_missile || other.land_base ||
                other.vertical.domain != OperatingDomain::Surface) continue;
            const double d = distance(ship, other);
            if (std::abs(d - range_nm) > range_nm * g::DANGER_SPACE_SHARE ||
                std::abs(std::remainder(heading_to(ship, other.x_nm, other.y_nm) - toward, 360.0)) > g::LINE_OF_FIRE_DEG) continue;
            other.shelled_sec = sim_time;
            const double chance = g::chance(ship.gunnery_standard, farther, gun_hit_steps(ship, other, gun, aim, farther, range_nm, barrels));
            if (defence_roll(ship) > chance) continue;
            log_event("GUNFIRE ASTRAY: [%s] %s meant for %s struck %s", side_str(ship.side), gun.name.c_str(), target.name, other.name);
            land_shells(other, gun, farther, range_nm, barrels, piercing, false);
            return;
        }
    }
