// Part of class Simulation (sim_core.hpp): ground, low flight and hovering (GR-053).
// The rules themselves are in game_low_flight.hpp.

    std::shared_ptr<const LandHeights> land_heights; // Set by the server, as the coastline.

    DepthBand ground_at(double x_nm, double y_nm) const {
        const double lon_nm = 60.0 * std::cos(map_center_lat * game_esm::rad);
        if (!land_heights || std::abs(lon_nm) <= 1e-6) return {};
        return land_heights->at(map_center_lat + y_nm / 60.0, map_center_lon + x_nm / lon_nm);
    }
    // The coastline knows fjords and sounds that the heights call land.
    bool over_land(const Entity& e) const {
        return ground_at(e.x_nm, e.y_nm).to_m > 0.0 && (!coastline || coastline->is_land(map_center_lat + e.y_nm / 60.0,
            map_center_lon + e.x_nm / (60.0 * std::cos(map_center_lat * game_esm::rad))));
    }

    // 4.3: a helicopter hovers only at low altitude.
    static double minimum_kts(const Entity& e) {
        const auto& spec = e.flight.spec;
        return spec.rotary() && altitude_of(e) > game_flight::LOW_M ? 0.4 * spec.bands[game_flight::band_index(altitude_of(e))].cruise : spec.minimum_kts;
    }
    // 4.3: whoever fires at a hovering helicopter may take it for a target in the air or on the
    // surface. He has to know that it stands still.
    bool rated_against(const Entity& ship, const WeaponInventoryItem& weapon, const Entity& target) const {
        if (game_weapon_employment::lists(weapon.target_domains, target_domain(target))) return true;
        const SideContact* contact = contact_for(ship.side, target.id);
        return weapon.category != WeaponInventoryCategory::Torpedo && target.hovers() && contact && contact->motion_known &&
            contact->estimated_speed_kts <= 3.0 * game_low_flight::HOVER_KTS && game_weapon_employment::lists(weapon.target_domains, "surface");
    }
    // 4.5.2, 4.5.3: what an aircraft cannot let go of so near the ground.
    static const char* low_launch_refusal(const Entity& e, const WeaponInventoryItem& weapon) {
        using game_low_flight::Where;
        if (e.low.where == Where::No || weapon.category != WeaponInventoryCategory::Missile || weapon.rail_launched) return nullptr;
        return e.low.where == Where::Sea ? "cannot be launched so low; climb above 30 m" : "cannot be launched between the hills; climb";
    }

    bool sees_the_ground(const Entity& e) const {
        const double visibility = sighting.visibility(sighting.is_night(sim_time, map_center_lat, map_center_lon), game_sensor_environment.rain, sim_time);
        return visibility >= game_low_flight::CLEAR_SIGHT_PCT || (visibility >= game_low_flight::NIGHT_VISION_PCT &&
            std::any_of(e.visual_sensors.begin(), e.visual_sensors.end(), [](const VisualSensorRuntime& v) { return v.night_vision; }));
    }

    // On its way in or out it flies as its base lays down, not by this rule.
    bool knows_the_way(Entity& e) const {
        const Entity* host = e.flight.returning_to ? find_by_id(e.flight.returning_to) : e.low.departing ? find_by_id(e.flight.home_id) : nullptr;
        if (host && distance(e, *host) <= (host->land_base ? game_low_flight::APPROACH_NM : game_low_flight::SHIP_APPROACH_NM)) return true;
        e.low.departing = false;
        return false;
    }

    // The height it needs for the ground here and on its course. Zero while the height it was
    // ordered is enough, or will be enough for as long as it can still climb in time.
    double floor_ahead(const Entity& e, double ordered_m, double clearance_m) const {
        namespace low = game_low_flight;
        double needed = 0.0;
        for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) needed = std::max(needed, ground_at(e.x_nm + dx, e.y_nm + dy).to_m);
        if (e.speed_kts > low::HOVER_KTS) {
            const double reach = e.speed_kts * low::AHEAD_SEC / 3600.0, step = std::max(low::AHEAD_STEP_NM, reach / low::AHEAD_STEPS);
            // It takes a while to begin the climb and to level off again.
            const auto& limits = e.vertical_limits;
            const double lost_nm = 1.0 + 1.2 * limits.climb_mps / limits.acceleration_mps2 * e.speed_kts / 3600.0;
            for (const double course : {e.heading_deg, e.ordered_heading_deg.value_or(e.heading_deg)})
                for (double nm = step; nm <= reach; nm += step) {
                    const double way = course * game_esm::rad, climbed = limits.climb_mps * low::CLIMB_SHARE * std::max(0.0, nm - lost_nm) / e.speed_kts * 3600.0;
                    const double ground = ground_at(e.x_nm + std::sin(way) * nm, e.y_nm + std::cos(way) * nm).to_m;
                    if (ground > needed && ground + clearance_m - climbed > ordered_m) needed = ground;
                }
        }
        return needed > 0.0 ? needed + clearance_m : 0.0;
    }

    // Looks at the ground, and holds the aircraft above it whatever height was ordered.
    void fly_over_ground(Entity& e, double dt_sec) {
        namespace low = game_low_flight;
        auto& s = e.low;
        const double wanted = e.vertical.ordered_elevation_m.value_or(altitude_of(e));
        if (sim_time >= s.next_look_sec) {
            s.next_look_sec = sim_time + low::LOOK_SEC;
            const bool land = over_land(e), known = knows_the_way(e);
            const auto ground = land ? ground_at(e.x_nm, e.y_nm) : DepthBand{};
            const bool sees = sees_the_ground(e), hugging = wanted <= low::OVER_LAND_M && sees;
            s.ground_m = ground.to_m;
            s.floor_m = known || !land_heights ? 0.0 : floor_ahead(e, wanted, hugging ? wanted : low::CLEARANCE_M);
            if (!land && e.speed_kts <= low::HOVER_KTS) s.floor_m = 0.0; // It stays where it is.
            if (s.floor_m > wanted + 1.0 && !hugging && s.told_for != wanted) {
                s.told_for = wanted;
                if (altitude_of(e) < s.floor_m) tell_damage(e, "FLIGHT", wanted <= low::OVER_LAND_M ? "cannot see the ground well enough to fly between the hills, stays above them" : "climbs over high ground, and comes down again after it");
            }
            const bool too_high = s.floor_m > e.vertical_limits.max_elevation_m;
            if (too_high && !s.told_too_high) tell_damage(e, "FLIGHT", "the mountains ahead are higher than it can fly: turn away");
            s.told_too_high = too_high;
            // No crew flies into what it can still pull up over.
            if (!known && altitude_of(e) < ground.from_m) {
                if (ground.from_m >= e.vertical_limits.max_elevation_m) return crash(e, "flew into a mountain");
                e.vertical.altitude_m = ground.from_m;
            }
            const auto where = known ? low::Where::No : land ? (hugging && (s.where == low::Where::Hills || altitude_of(e) - ground.to_m <= low::OVER_LAND_M) ? low::Where::Hills : low::Where::No)
                : altitude_of(e) <= low::OVER_SEA_M + 0.5 ? low::Where::Sea : low::Where::No;
            if (where == low::Where::No || s.where == low::Where::No) {
                s.since_sec = sim_time; s.next_throw_sec = sim_time + low::THROW_SEC;
                s.turned = {}; s.told_risk = where != low::Where::No && s.told_risk;
            }
            s.where = where;
        }
        s.turned[s.slot] += std::abs(std::remainder(e.heading_deg - s.last_heading_deg, 360.0));
        s.last_heading_deg = e.heading_deg;
        if (s.where != low::Where::No && !e.flight.spec.rotary()) {
            const double pct = s.pct(e.speed_kts, sim_time);
            if (pct > 0.0 && !s.told_risk) {
                s.told_risk = true;
                tell_damage(e, "FLIGHT", std::string(s.where == low::Where::Sea ? "very low over the sea" : "between the hills") + ": " + std::to_string(std::lround(pct)) + "% risk of a crash every 3 minutes");
            }
            if (sim_time >= s.next_throw_sec) {
                s.next_throw_sec = sim_time + low::THROW_SEC;
                s.slot = (s.slot + 1) % s.turned.size();
                s.turned[s.slot] = 0.0;
                if (game_radar_detection_roll(e.id, ++damage_rolls, 0x530000, sim_time) < low::chance_each_throw(pct))
                    return crash(e, s.where == low::Where::Sea ? "flew into the sea" : "flew into the ground");
            }
        }
        if (s.floor_m <= wanted) return game_vertical_motion::advance(e.vertical, e.vertical_limits, units::knots_to_mps(e.speed_kts), dt_sec);
        const auto ordered = std::exchange(e.vertical.ordered_elevation_m, s.floor_m);
        game_vertical_motion::advance(e.vertical, e.vertical_limits, units::knots_to_mps(e.speed_kts), dt_sec);
        e.vertical.ordered_elevation_m = ordered.value_or(wanted);
    }
    void crash(Entity& e, const char* how) {
        e.alive = false; e.dp = 0;
        tell_damage(e, "FLIGHT", std::string(how) + " — AIRCRAFT LOST!");
    }

    // Aircraft that a scenario placed inside a mountain start above it.
    void use_land_heights(std::shared_ptr<const LandHeights> map) {
        land_heights = std::move(map);
        if (!land_heights) return;
        for (auto& e : entities) {
            if (!e.flight.fitted() || !e.vertical_limits.controllable) continue;
            const double floor = ground_at(e.x_nm, e.y_nm).to_m, altitude = altitude_of(e);
            if (altitude >= floor) continue;
            e.vertical.altitude_m = std::min(floor + (altitude <= game_low_flight::OVER_LAND_M ? altitude : game_low_flight::CLEARANCE_M), e.vertical_limits.max_elevation_m);
            log_event("WARNING: %s starts at %.0f m instead of %.0f m, the ground is higher there", e.name, altitude_of(e), altitude);
        }
    }
