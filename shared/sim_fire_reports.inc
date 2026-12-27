    // Included by sim_core.hpp inside Simulation. GR-073: what each side sees and hears of gunfire.

    std::map<Side, map_effect::Queue> map_effects;
    std::map<Side, map_effect::FireLog> own_fire, enemy_fire;

    // Somebody of the side has the ship in sight, or had it within the last scans.
    bool in_sight(Side side, uint32_t target_id) const {
        constexpr double SEEN_SEC = 30.0;
        const auto observers = platform_contacts.find(side);
        return observers != platform_contacts.end() && std::any_of(observers->second.begin(), observers->second.end(), [&](const auto& observer) {
            const auto record = observer.second.find(target_id);
            return record != observer.second.end() && std::any_of(record->second.visual_observations.begin(), record->second.visual_observations.end(),
                [&](const auto& sighting) { return sim_time - sighting.time_sec <= SEEN_SEC; }); });
    }
    std::string reported_name(Side side, uint32_t id) const {
        const SideContact* contact = contact_for(side, id);
        return contact ? contact_designators.format(contact->contact_type, contact->track_number) : "an unseen target";
    }

    void report_gunfire(const Entity& ship, const Entity& target, double caliber_mm, double range_nm, bool hit) {
        for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            const bool own = ship.side == side, struck = target.side == side;
            const SideContact* shooter = own ? nullptr : contact_for(side, ship.id);
            const SideContact* aimed_at = struck ? nullptr : contact_for(side, target.id);
            const bool plotted = shooter && is_positional(shooter->kind);
            // A side sees its own fire, what falls near its own ships, and ships in sight that fire at others in sight.
            if (!own && !struck && !(plotted && in_sight(side, ship.id) && in_sight(side, target.id))) continue;
            if (!struck && !(aimed_at && is_positional(aimed_at->kind))) continue;
            MapEffect effect;
            effect.time_sec = sim_time;
            effect.hit = hit; effect.size = map_effect::size_of_gun(caliber_mm);
            effect.from_known = own || plotted;
            if (effect.from_known) {
                effect.from_x_nm = static_cast<float>(own ? ship.x_nm : shooter->estimated_x_nm);
                effect.from_y_nm = static_cast<float>(own ? ship.y_nm : shooter->estimated_y_nm);
            }
            effect.to_x_nm = static_cast<float>(struck ? target.x_nm : aimed_at->estimated_x_nm);
            effect.to_y_nm = static_cast<float>(struck ? target.y_nm : aimed_at->estimated_y_nm);
            map_effects[side].add(effect);

            const std::string tag = std::string("GUNFIRE: [") + side_str(side) + "] ";
            if (own && own_fire[side].salvo(ship.id, target.id, hit, sim_time)) {
                char range[32]{};
                std::snprintf(range, sizeof(range), " at %.1f nm", range_nm);
                side_weapon_event(side, tag + ship.name + " opens fire on " + reported_name(side, target.id) + range);
            } else if (!own && struck && enemy_fire[side].salvo(ship.id, target.id, hit, sim_time))
                side_weapon_event(side, tag + target.name + " is under fire from " + (shooter ? reported_name(side, ship.id) : "an unseen ship"));
        }
    }

    void summarize_gunfire() {
        for (auto& [side, log] : own_fire)
            for (const auto& r : log.due(sim_time))
                if (const Entity* ship = find_by_id(r.shooter))
                    side_weapon_event(side, std::string("GUNFIRE: [") + side_str(side) + "] " + ship->name + " at " + reported_name(side, r.target) + ": " +
                        std::to_string(r.salvos) + (r.salvos == 1 ? " salvo, " : " salvos, ") + std::to_string(r.hits) + (r.hits == 1 ? " hit" : " hits"));
        for (auto& [side, log] : enemy_fire) log.due(sim_time); // Its own damage reports tell the side the rest.
    }
