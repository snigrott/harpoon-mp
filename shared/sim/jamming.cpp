// GR-123: jamming of search radars, chaff lanes and chaff that distracts missiles.
#include "sim_core.hpp"
#include "doctrine/jamming.hpp"
#include "geo.hpp"
#include "units.hpp"

bool Simulation::jams_radars(const Entity& e) const {
    return e.radar_jammer.on && e.radar_jammer.fitted() && e.alive && !e.damage.power_out && !e.damage.abandoned() && !e.submerged();
}

// What jammers of others do to a radar here that looks at `course_deg`; without a course, one that looks elsewhere.
double Simulation::radar_noise(const Entity& radar, std::optional<double> course_deg) const {
    double sum = 0.0;
    for (const uint32_t id : jammers_on) {
        const Entity* jammer = find_by_id(id);
        if (!jammer || jammer->side == radar.side || jammer->side == Side::Neutral || !jams_radars(*jammer)) continue;
        const auto horizon = GameSensorEnvironment::evaluate_horizon(radar.vertical, radar.game_horizon_category, jammer->vertical, jammer->game_horizon_category, game_horizon_catalog, game_surface_horizon_scale_nm);
        const double away = distance(radar, *jammer);
        if (!horizon.applicable || away > horizon.limit_nm) continue;
        const bool looks_at_it = course_deg && std::abs(std::remainder(geo::bearing(radar, *jammer) - *course_deg, 360.0)) <= jamming_rules.main_lobe_deg / 2.0;
        sum += game_jamming::noise(jamming_rules, jammer->radar_jammer.halves_at_nm, away, looks_at_it);
    }
    return sum;
}

bool Simulation::chaff_between(const Entity& radar, const Entity& target) const {
    if (chaff_lanes.empty()) return false;
    const double a = radar.vertical.altitude_m.value_or(20.0), b = target.vertical.altitude_m.value_or(10.0);
    return std::any_of(chaff_lanes.begin(), chaff_lanes.end(), [&](const game_jamming::Lane& lane) {
        const double height = lane.height_m - jamming_rules.sinks_mps * (sim_time - lane.laid_sec);
        return height > 0.0 && game_jamming::between(lane, geo::place(radar), a, geo::place(target), b, height, jamming_rules.thick_m);
    });
}

void Simulation::order_jamming(Entity& unit, const CommandPacket& cmd) {
    if (cmd.jam_radars != SwitchOrder::Preserve && unit.radar_jammer.fitted()) {
        const bool on = cmd.jam_radars == SwitchOrder::On;
        if (unit.radar_jammer.on != on) tell_damage(unit, "EMCON", on ? "jams radars with " + unit.radar_jammer.name : std::string("stops jamming radars"));
        unit.radar_jammer.on = on;
    }
    if (cmd.lay_chaff != SwitchOrder::Preserve && unit.chaff_dispenser.full_nm > 0.0) {
        const bool on = cmd.lay_chaff == SwitchOrder::On && unit.chaff_dispenser.left_nm > 0.0;
        if (unit.chaff_dispenser.on != on) tell_damage(unit, "CHAFF", on ? "lays a lane of chaff" : "stops laying chaff");
        unit.chaff_dispenser.on = on;
        unit.chaff_dispenser.leg.reset();
    }
}

// Once a step, before the sensors look.
void Simulation::mind_jamming(double dt_sec) {
    constexpr double THINKS_SEC = 10.0, STRAIGHT_DEG = 5.0;
    jammers_on.clear();
    for (Entity& e : entities) {
        if (!e.alive || e.is_missile) continue;
        if (e.radar_jammer.fitted()) {
            const bool by_computer = e.computer_commanded || unattended.contains(e.side);
            if (by_computer && sim_time >= e.next_jammer_sec) {
                e.next_jammer_sec = sim_time + THINKS_SEC;
                doctrine::JammerCrew crew;
                crew.works_nm = jamming_rules.computer_nm;
                crew.may_transmit = e.doctrine[DoctrineField::Radar] != static_cast<int>(EmconMode::Passive);
                for (const auto& [id, contact] : contacts_of(e.side))
                    if (!contact.ended && contact.affiliation == ContactAffiliation::Hostile && is_positional(contact.kind))
                        crew.nearest_foe_nm = std::min(crew.nearest_foe_nm, geo::distance(e, geo::estimated(contact)));
                crew.friends_near = std::any_of(entities.begin(), entities.end(), [&](const Entity& other) {
                    return other.alive && !other.is_missile && !other.land_base && other.id != e.id && other.side == e.side && distance(e, other) <= jamming_rules.computer_nm; });
                CommandPacket order{};
                order.jam_radars = doctrine::should_jam(crew) ? SwitchOrder::On : SwitchOrder::Off;
                order_jamming(e, order);
                if (e.link_jammer.fitted) e.link_jammer.on = order.jam_radars == SwitchOrder::On; // GR-124.
            }
            if (jams_radars(e)) jammers_on.push_back(e.id);
        }
        auto& chaff = e.chaff_dispenser;
        if (!chaff.on) continue;
        const double nm = std::min(chaff.left_nm, e.speed_kts * dt_sec / 3600.0);
        chaff.left_nm -= nm;
        const double height = e.vertical.altitude_m.value_or(0.0);
        if (!chaff.leg || *chaff.leg >= chaff_lanes.size() || std::abs(std::remainder(chaff_lanes[*chaff.leg].course_deg - e.heading_deg, 360.0)) > STRAIGHT_DEG ||
            std::abs(chaff_lanes[*chaff.leg].height_m - height) > jamming_rules.thick_m / 4.0) {
            chaff.leg = chaff_lanes.size();
            const auto behind = geo::ahead(e, e.heading_deg + 180.0, nm);
            chaff_lanes.push_back({behind, behind, height, e.heading_deg, sim_time});
        }
        chaff_lanes[*chaff.leg].to = geo::place(e);
        chaff_lanes[*chaff.leg].laid_sec = sim_time;
        if (chaff.left_nm <= 0.0) {
            chaff.on = false; chaff.leg.reset();
            tell_damage(e, "CHAFF", "the last chaff is out");
        }
    }
    if (!chaff_lanes.empty()) {
        // It drifts with the wind. Those still being laid keep their place in the list, so old ones go only when nobody lays.
        const double nm = wind_kts * dt_sec / 3600.0;
        if (nm > 0.0 && wind_from_deg) for (auto& lane : chaff_lanes) { lane.from = geo::ahead(lane.from, *wind_from_deg + 180.0, nm); lane.to = geo::ahead(lane.to, *wind_from_deg + 180.0, nm); }
        if (std::none_of(entities.begin(), entities.end(), [](const Entity& e) { return e.chaff_dispenser.on; }))
            std::erase_if(chaff_lanes, [&](const auto& lane) { return sim_time - lane.laid_sec > jamming_rules.lane_sec; });
        else for (auto& lane : chaff_lanes) if (sim_time - lane.laid_sec > jamming_rules.lane_sec) lane.height_m = -1.0e6;
    }
    std::erase_if(lures, [&](const auto& lure) { return lure.until_sec <= sim_time; });
}

// ---- Distraction ----

// Rounds that burst away from the ship, on the side the missile comes from.
void Simulation::distract_missiles() {
    constexpr double AWAY_NM = 1.0, CLOSE_NM = 6.0;
    for (Entity& ship : entities) {
        if (!ship.alive || ship.is_missile || ship.lures_ready_sec > sim_time || ship.chaff_count <= static_cast<int>(ship.doctrine[DoctrineField::ChaffReserve]) ||
            !std::any_of(ship.countermeasure_inventory.begin(), ship.countermeasure_inventory.end(), [](const auto& store) { return store.quantity > 0 && store.catalogue_attributes.value("distraction", false); })) continue;
        const bool may = ship.doctrine.self_defense() != DoctrinePosture::Hold && ship.doctrine[DoctrineField::AutoChaff] && !ship.damage.power_out && !ship.damage.abandoned();
        for (const auto& [id, contact] : contacts_of(ship.side)) {
            if (contact.ended || !game_auto_classification::is_vampire(contact.contact_type) || !is_positional(contact.kind) || sim_time - contact.last_position_sec > 30.0) continue;
            const double away = geo::distance(ship, geo::estimated(contact));
            if (!doctrine::should_distract(may, away, jamming_rules.lure_fires_nm, CLOSE_NM)) continue;
            const double there = geo::bearing(ship, geo::estimated(contact));
            for (const double side : {-60.0, 60.0}) {
                const auto place = geo::ahead(ship, there + side, AWAY_NM);
                lures.push_back({place.lon, place.lat, sim_time + jamming_rules.lure_sec, ship.id});
            }
            --ship.chaff_count;
            for (auto& store : ship.countermeasure_inventory) if (store.quantity > 0 && store.catalogue_attributes.value("distraction", false)) { --store.quantity; ship.record_magazine_expenditure(store.magazine_id, 1); break; }
            ship.lures_ready_sec = sim_time + jamming_rules.lure_sec;
            tell_damage(ship, "CHAFF", "fires chaff to both sides to distract missiles; " + std::to_string(ship.chaff_count) + " salvos left");
            break;
        }
    }
}

// The moment a seeker has found a ship: it may have found a cloud beside her.
bool Simulation::takes_the_lure(Entity& missile, const Entity& ship) {
    const auto near = std::any_of(lures.begin(), lures.end(), [&](const auto& lure) { return lure.ship_id == ship.id && geo::distance(ship, lure) <= jamming_rules.lure_nm; });
    if (!near || std::find(missile.passed_ids.begin(), missile.passed_ids.end(), ship.id) != missile.passed_ids.end()) return false;
    const int generation = missile.missile_seeker.eccm_generation > 0 ? missile.missile_seeker.eccm_generation : std::max(missile.missile_seeker.generation, 1);
    const double chance = game_jamming::lure_chance(jamming_rules, generation);
    if (weapon_roll(missile, ship.id, 46) >= chance) return false;
    log_event("LURED: #%u %s goes for chaff beside #%u %s (%.0f%%)", missile.id, missile.name, ship.id, ship.name, 100.0 * chance);
    side_weapon_event(ship.side, std::string("MISSILE DISTRACTED: ") + ship.name + ", it went for the chaff");
    missile.passed_ids.push_back(ship.id);
    return true;
}
