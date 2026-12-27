    // Included by sim_core.hpp inside Simulation. GR-074: ships that see a torpedo coming.
    void look_for_wake(const Entity& spread) {
        namespace wake = game_torpedo_wake;
        if (spread.munition.wake == wake::Wake::None) return;
        const double visibility = sighting.visibility(sighting.is_night(sim_time, map_center_lat, map_center_lon), game_sensor_environment.rain, sim_time);
        const double farthest = wake::range_nm(spread.munition.wake, visibility, sea_state);
        const double sx = std::sin(spread.heading_deg * game_esm::rad), sy = std::cos(spread.heading_deg * game_esm::rad);
        for (auto& ship : entities) {
            if (!ship.alive || ship.is_missile || ship.land_base || ship.side == spread.side || ship.unmanned.fitted ||
                ship.vertical.domain != OperatingDomain::Surface) continue;
            const double x = ship.x_nm - spread.x_nm, y = ship.y_nm - spread.y_nm, away = std::hypot(x, y);
            if (away > farthest || x * sx + y * sy < 0.0) continue; // Too far, or it has passed.
            if (away > wake::noticed_at_nm(farthest, weapon_roll(spread, ship.id, 40))) continue;
            const double error = (2.0 * weapon_roll(spread, ship.id, 41) - 1.0) * wake::BEARING_ERROR_DEG;
            const bool first = ship.wake_until_sec < sim_time;
            // Of several at once, the nearest counts.
            if (!first && ship.wake_spread_id != spread.id && ship.wake_range_nm < away) continue;
            ship.wake_spread_id = spread.id; ship.wake_range_nm = away;
            ship.wake_until_sec = sim_time + wake::WARNED_SEC;
            ship.wake_bearing_deg = std::fmod(heading_to(ship, spread.x_nm, spread.y_nm) + error + 360.0, 360.0);
            ship.wake_track_deg = std::fmod(spread.heading_deg + error + 360.0, 360.0);
            if (first) {
                char text[160]{};
                std::snprintf(text, sizeof(text), "TORPEDO WAKE: [%s] %s sights torpedo tracks, bearing %03.0f", side_str(ship.side), ship.name, std::fmod(std::round(ship.wake_bearing_deg), 360.0));
                side_weapon_event(ship.side, text);
                log_event("%s (#%u, %.2f nm)", text, spread.id, away);
            }
        }
    }
