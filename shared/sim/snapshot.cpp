// Snapshots. What a player's screen is told, with the range rings (GR-023).
// Part of class Simulation (sim_core.hpp).
#include "../geo.hpp"
#include "sim_core.hpp"

void Simulation::describe_flight(const Entity& e, TrackState& t) const {
    t.is_base = e.land_base ? 1 : 0;
    if (e.host.fitted()) {
        t.air_capacity = static_cast<uint8_t>(std::min(255, e.host.capacity));
        t.air_aboard = static_cast<uint8_t>(std::min(255, aboard_count(e.id)));
        t.helicopter_spots = static_cast<uint8_t>(std::min(255, e.host.spots));
        t.runway_m = static_cast<float>(e.host.runway_m);
        t.runway_cuts = static_cast<uint8_t>(std::min(255, e.field.cuts()));
        if (e.field.repaired_sec >= 0.0) t.runway_repair_sec = static_cast<float>(std::max(1.0, e.field.repaired_sec - sim_time));
        t.catapults = static_cast<uint8_t>(std::min(255, e.host.catapults));
        t.arresting_gear = e.host.arresting_gear ? 1 : 0;
        t.steers_for_flying = e.flying_course_deg >= 0.0 ? 1 : 0;
        t.deck_wind_kts = static_cast<float>(e.land_base ? 0.0 : deck_wind(e));
    }
    const auto& f = e.flight;
    if (!f.fitted()) return;
    const double altitude = altitude_of(e);
    const auto& band = f.spec.bands[game_flight::band_index(altitude)];
    t.has_flight = 1;
    t.throttle = static_cast<uint8_t>(game_flight::throttle(f.spec, e.speed_kts, altitude));
    t.fuel_state = static_cast<uint8_t>(f.told);
    t.drop_tanks = static_cast<uint8_t>(f.tanks);
    t.fuel_nm = static_cast<float>(f.fuel_nm);
    t.fuel_pct = static_cast<float>(100.0 * f.fuel_nm / f.capacity_nm());
    t.endurance_min = static_cast<float>(f.hours_left(e.speed_kts, altitude) * 60.0);
    t.home_nm = static_cast<float>(f.to_home_nm);
    t.home_id = f.nearest_base;
    t.returning_to = f.returning_to;
    if (e.patrol) t.patrol = e.patrol->shown();
    t.can_refuel = static_cast<uint8_t>((f.spec.refuel_from_ships ? game_flight::FROM_SHIP : 0) | f.spec.takes_fuel);
    t.gives_fuel = f.gear;
    t.fuel_to_give_kg = static_cast<float>(game_flight::to_give_nm(f) * f.spec.kg_per_nm);
    t.refuel_from = f.refuel_from;
    t.refuel_min = f.refuel_since_sec < 0.0 ? -1.0f : static_cast<float>(std::max(0.0, f.refuel_since_sec + f.refuel_hookup_sec + f.refuel_fill_sec - sim_time) / 60.0);
    t.minimum_kts = static_cast<float>(minimum_kts(e));
    t.ground_m = static_cast<float>(e.low.ground_m);
    t.low_flight = static_cast<uint8_t>(e.low.where);
    t.crash_risk_pct = e.flight.spec.rotary() ? 0.0f : static_cast<float>(e.low.pct(e.speed_kts, sim_time));
    t.climbs_over_ground = e.low.floor_m > e.vertical.ordered_elevation_m.value_or(altitude) + 1.0 ? 1 : 0;
    const double top = speed_limit_kts(e);
    t.cruise_kts = static_cast<float>(std::min(top, band.cruise));
    t.military_kts = static_cast<float>(std::min(top, band.military));
    t.afterburner_kts = static_cast<float>(band.afterburner > 0.0 ? std::min(top, band.afterburner) : 0.0);
}

// GR-125: what an order to fire at a base would do with it. Seekers for ships and for radars do not find one.
uint8_t Simulation::for_land(const WeaponInventoryItem& item) {
    if (item.bomb != strikes::BombKind::None) return LAND_CAN;
    if (!game_weapon_employment::lists(item.target_domains, "land")) return 0;
    if (item.category == WeaponInventoryCategory::Missile) {
        const auto seeker = game_missile_guidance::seeker_from_catalogue(item.catalogue_attributes, item.max_range_nm);
        if (seeker.passive_radar || game_missile_guidance::has_modelled_seeker(seeker)) return 0;
    } else if (item.category != WeaponInventoryCategory::Gun) return 0;
    const bool only = std::all_of(item.target_domains.begin(), item.target_domains.end(), [](const std::string& domain) { return domain == "land"; });
    return static_cast<uint8_t>(LAND_CAN | (only ? LAND_ONLY : 0) | (item.catalogue_attributes.value("nuclear", false) ? LAND_NUCLEAR : 0));
}

void Simulation::describe_aboard(Side side, SnapshotPacket& snap) const {
    for (const auto& s : aboard) {
        if (s.unit.side != side || snap.aircraft.size() >= MAX_AIRCRAFT_ABOARD) continue;
        const Entity* host = find_by_id(s.host_id);
        AircraftAboard a;
        a.id = s.unit.id; a.host_id = s.host_id;
        std::snprintf(a.name, sizeof(a.name), "%s", s.unit.name);
        std::snprintf(a.class_name, sizeof(a.class_name), "%s", s.unit.class_name);
        std::snprintf(a.tactical, sizeof(a.tactical), "%s", s.unit.tactical.c_str());
        std::snprintf(a.nationality, sizeof(a.nationality), "%s", s.unit.nationality[0] ? s.unit.nationality : s.unit.country.c_str());
        a.unit_type = static_cast<uint8_t>(s.unit.unit_type);
        a.status = static_cast<uint8_t>(s.work.status);
        a.armed = s.work.armed ? 1 : 0;
        a.launch_ordered = s.work.launch ? 1 : 0;
        a.rotary = s.unit.flight.spec.rotary() ? 1 : 0;
        a.minutes = static_cast<float>(s.work.minutes_left(sim_time, s.unit.load, s.unit.flight.spec));
        for (const auto& weapon : s.unit.weapon_inventory) {
            if (weapon.bomb != strikes::BombKind::None && weapon.quantity > 0) { // GR-125.
                a.bombs = static_cast<uint8_t>(std::min(255, a.bombs + weapon.quantity));
                if (!strikes::aimed_by_pilot(weapon.bomb)) a.guided_bombs = static_cast<uint8_t>(std::min(255, a.guided_bombs + weapon.quantity));
                if (!strikes::cuts_runways(weapon.bomb)) a.light_bombs = static_cast<uint8_t>(std::min(255, a.light_bombs + weapon.quantity));
                continue;
            }
            if (weapon.category != WeaponInventoryCategory::Missile || !weapon.supported_by_current_employment_model || weapon.quantity <= 0) continue;
            const auto reach = static_cast<float>(weapon.max_range_nm);
            if (const uint8_t land = for_land(weapon); land && !(land & LAND_NUCLEAR)) a.land_nm = std::max(a.land_nm, reach);
            if (weapon.surface_to_air) a.intercept_nm = std::max(a.intercept_nm, reach);
            else if (game_weapon_employment::lists(weapon.target_domains, "surface")) a.strike_nm = std::max(a.strike_nm, reach);
        }
        a.radar = s.unit.radars.empty() ? 0 : 1;
        a.jammer = s.unit.radar_jammer.fitted() ? 1 : 0;
        a.takes_fuel = s.unit.flight.spec.takes_fuel; a.gives_fuel = s.unit.flight.gear;
        a.radius_nm = static_cast<float>(0.4 * s.unit.flight.spec.range_nm); // PROVISIONAL: out, back and something to spare.
        if (host) {
            a.waits_for_wind = s.work.status == game_air_operations::Status::Launching && game_air_operations::needs_wind(host->host.way_up(s.unit.flight.spec)) &&
                deck_wind(*host) < game_air_operations::DECK_WIND_KTS ? 1 : 0;
            a.host_ready = host->air_operations_out() ? 0 : 1;
            a.risk_pct = static_cast<uint8_t>(std::lround(100.0 * game_air_operations::crash_chance(sea_state, safe_sea_state(*host, s.unit.flight.spec, false))));
        }
        if (s.unit.patrol) a.patrol = s.unit.patrol->shown();
        snap.aircraft.push_back(a);
    }
}

// GR-015: where an own weapon is looking, for the map. Weapons without a seeker of their own have none.
void Simulation::describe_seeker(const Entity& e, TrackState& t) {
    if (!e.is_missile || (e.missile_guidance != MissileGuidance::Search && e.missile_guidance != MissileGuidance::Terminal)) return;
    if (e.munition.kind == Munition::Torpedo && !e.munition.straight) {
        t.seeker_half_deg = static_cast<float>(game_weapon_employment::TORPEDO_SEEKER_HALF_ANGLE_DEG);
        t.seeker_nm = static_cast<float>(e.munition.seeker_range_nm);
    } else if (e.munition.kind == Munition::AntiShip && e.missile_seeker_emitting) {
        t.seeker_half_deg = static_cast<float>(game_missile_guidance::SEEKER_HALF_ANGLE_DEG);
        t.seeker_nm = static_cast<float>(game_missile_guidance::seeker_reach_nm(e.missile_seeker, 0));
    } else return;
    t.seeker = e.missile_guidance == MissileGuidance::Terminal ? SeekerState::Locked : SeekerState::Searching;
}

SnapshotPacket Simulation::build_snapshot_impl(Side viewer_side, bool debug_truth) const {
    SnapshotPacket snap{};
    if (debug_truth) snap.type = PacketType::DebugTruthSnapshot;
    snap.sim_time_sec = sim_time;
    snap.map_center_lat = map_center_lat;
    if (wind_from_deg && wind_kts > 0.0) { snap.wind_from_deg = static_cast<float>(*wind_from_deg); snap.wind_kts = static_cast<float>(wind_kts); }
    snap.scenario_depth_m = static_cast<float>(sonar_conditions.water_depth_m);
    snap.map_center_lon = map_center_lon;
    if (const auto rules = side_doctrine.find(viewer_side); !debug_truth && rules != side_doctrine.end())
        snap.side_doctrine = rules->second;
    if (const auto orders = side_strategy.find(viewer_side); !debug_truth && orders != side_strategy.end())
        snap.side_strategy = orders->second;
    if (const auto list = missions.find(viewer_side); !debug_truth && list != missions.end()) snap.missions = list->second;
    if (!debug_truth) describe_aboard(viewer_side, snap);
    if (const auto known = sunk.find(viewer_side); !debug_truth && known != sunk.end()) snap.sunk = known->second;
    for (const auto& b : buoys) if (debug_truth || b.side == viewer_side) // GR-110.
        snap.buoys.push_back({static_cast<float>(b.lon), static_cast<float>(b.lat), b.type.kind, static_cast<uint8_t>(b.heard_by != 0),
            static_cast<uint8_t>(b.contact_sec >= 0.0 && sim_time - b.contact_sec <= 60.0), static_cast<float>((b.until_sec - sim_time) / 60.0)});
    for (const auto& f : minefields) if ((debug_truth || f.side == viewer_side) && f.mines_laid() > 0) { // GR-113.
        MineMark mark{static_cast<float>(f.from.lon), static_cast<float>(f.from.lat), static_cast<float>(f.to.lon), static_cast<float>(f.to.lat), static_cast<float>(f.depth_nm()),
            static_cast<uint16_t>(std::min(65535, f.mines_laid())), static_cast<uint16_t>(std::min(65535, f.mines_left())), static_cast<uint8_t>(f.lines()),
            static_cast<uint8_t>(game_mines::armed(mine_rules, f, f.to, water_depth_m(f.to.lon, f.to.lat), sim_time)), {}};
        std::snprintf(mark.name, sizeof(mark.name), "%s", f.type.name.c_str());
        mark.id = f.id; mark.controlled = f.controlled; mark.on = f.on;
        snap.mines.push_back(mark);
    }
    for (const auto& a : mine_areas) if ((debug_truth || a.side == viewer_side) && !a.only_unit && snap.mines.size() < MAX_MINE_MARKS) { // GR-127.
        MineMark mark{static_cast<float>(a.from.lon), static_cast<float>(a.from.lat), static_cast<float>(a.to.lon), static_cast<float>(a.to.lat), static_cast<float>(a.width_nm)};
        mark.kind = MineMarkKind::Danger; mark.id = a.id;
        std::snprintf(mark.name, sizeof(mark.name), "%s", a.by_hand ? "Mined area" : "Mines met here");
        snap.mines.push_back(mark);
    }
    for (const auto& lane : mine_lanes) if (debug_truth || lane.side == viewer_side)
        for (size_t i = 1; i < lane.points.size() && snap.mines.size() < MAX_MINE_MARKS; ++i) {
            const auto &from = lane.points[i - 1], &to = lane.points[i];
            MineMark mark{static_cast<float>(from.lon), static_cast<float>(from.lat), static_cast<float>(to.lon), static_cast<float>(to.lat), static_cast<float>(lane.width_nm)};
            mark.kind = MineMarkKind::Lane; mark.id = lane.id; mark.open = lane.open; mark.begins = i == 1;
            mark.passes = static_cast<uint8_t>(std::min(255.0, std::floor(lane.total_passes())));
            std::snprintf(mark.name, sizeof(mark.name), lane.no_mines ? "Passage %u" : "Lane %u", lane.id);
            snap.mines.push_back(mark);
        }

    const std::string& client_event =
        viewer_side == Side::Blue ? blue_client_event_line :
        viewer_side == Side::Red ? red_client_event_line : neutral_client_event_line;
    if (!debug_truth && !client_event.empty()) {
        std::snprintf(snap.recent_event, sizeof(snap.recent_event), "%s", client_event.c_str());
    }

    for (bool own_pass : {true, false})
    for (const auto& e : entities) {
        if ((debug_truth || e.side == viewer_side) != own_pass) continue;
        if (!e.alive) { // GR-079: a side that has not seen the end still has its contact.
            const SideContact* believed = own_pass ? nullptr : contact_for(viewer_side, e.id);
            if (!believed || believed->ended) continue;
        }

        bool friendly = debug_truth || e.side == viewer_side;
        bool detected = friendly;
        bool classified = friendly;
        bool bearing_only = false;
        double bearing_deg = 0.0;
        double bearing_origin_x = 0.0;
        double bearing_origin_y = 0.0;
        double bearing2_deg = 0.0;
        double bearing2_origin_x = 0.0;
        double bearing2_origin_y = 0.0;
        uint8_t esm_bearing_count = 0;
        double esm_lob_max_range = 0.0;

        const SideContact* persisted_contact = nullptr;
        if (!friendly) {
            persisted_contact = contact_for(viewer_side, e.id);
            detected = persisted_contact != nullptr && !contact_aging::gone(*persisted_contact, sim_time); // GR-078.
            if (persisted_contact) {
                classified = persisted_contact->classified;
                bearing_only = !is_positional(persisted_contact->kind);
                bearing_deg = persisted_contact->bearing_deg;
                bearing_origin_x = persisted_contact->bearing_origin_lon;
                bearing_origin_y = persisted_contact->bearing_origin_lat;
                bearing2_deg = persisted_contact->bearing2_deg;
                bearing2_origin_x = persisted_contact->bearing2_origin_lon;
                bearing2_origin_y = persisted_contact->bearing2_origin_lat;
                esm_bearing_count = persisted_contact->esm_bearing_count;
                esm_lob_max_range = persisted_contact->esm_lob_max_range_nm;
                // Another sensor's bearing is published without ESM
                // provenance; retained ESM geometry stays server-side.
                if (is_non_esm_bearing(persisted_contact->kind)) {
                    bearing_deg = persisted_contact->lob_bearing_deg;
                    bearing_origin_x = persisted_contact->lob_origin_lon;
                    bearing_origin_y = persisted_contact->lob_origin_lat;
                    bearing2_deg = bearing2_origin_x = bearing2_origin_y = 0.0;
                    esm_bearing_count = 0;
                    esm_lob_max_range = 0.0;
                }
            }
        }

        if (detected) {
            ++snap.total_visible_tracks;
            if (snap.track_count >= MAX_SNAPSHOT_TRACKS) continue;
            if (snap.track_count >= snap.tracks.size()) snap.tracks.emplace_back();
            TrackState& t = snap.tracks[snap.track_count++];
            t.id = friendly ? static_cast<uint64_t>(e.id) : persisted_contact->public_handle;
            // Hostile-side affiliation and platform type are not known
            // merely because a sensor has detected an object.
            t.side = friendly ? e.side : Side::Neutral;
            t.affiliation = friendly ? ContactAffiliation::Friendly :
                (persisted_contact ? persisted_contact->affiliation : ContactAffiliation::Unknown);
            t.is_missile = friendly ? (e.is_missile ? 1 : 0) : 0;
            // Platform-domain flags are sent only for own units; they must
            // never reveal an unidentified foreign contact's true class.
            t.is_submarine = friendly && e.is_submarine ? 1 : 0;
            t.is_aircraft = friendly && e.contact_type == "air" ? 1 : 0;
            // Foreign domains come from this side's sensor-assessed classification. A unit identified
            // by name and class, also by its radar alone, is known to be what that class is (GR-005).
            const std::string known_domain = friendly || (persisted_contact && persisted_contact->platform_identified) ? e.contact_type :
                (persisted_contact && persisted_contact->classified
                    ? persisted_contact->contact_type : std::string{});
            if (friendly && sim_time <= e.guided_on_until_sec) {
                t.missile_warning = 1;
                t.missile_warning_deg = static_cast<float>(e.guided_on_deg);
            }
            if (friendly && sim_time <= e.ping_until_sec) {
                t.ping_warning = 1;
                t.ping_bearing_deg = static_cast<float>(e.ping_bearing_deg);
            }
            if (friendly && sim_time <= e.wake_until_sec) {
                t.wake_warning = 1;
                t.wake_bearing_deg = static_cast<float>(e.wake_bearing_deg);
                t.wake_track_deg = static_cast<float>(e.wake_track_deg);
            }
            t.known_torpedo = !friendly && known_domain == "torpedo" ? 1 : 0;
            if (known_domain == "air") t.platform_domain = PlatformDomain::Air;
            else if (known_domain == "subsurface" || known_domain == "submarine" || known_domain == "torpedo")
                t.platform_domain = PlatformDomain::Subsurface;
            else if (game_auto_classification::is_missile(known_domain)) t.platform_domain = PlatformDomain::Air;
            else if (known_domain == "surface") t.platform_domain = PlatformDomain::Surface;
            else if (known_domain == "land") t.platform_domain = PlatformDomain::Land;
            else t.platform_domain = PlatformDomain::Unknown;
            std::snprintf(t.symbol, sizeof(t.symbol), "%s", known_symbol(e, friendly, persisted_contact, known_domain).c_str());
            t.radar_active = friendly ? (e.has_current_radar_emission() ? 1 : 0)
                                      : (persisted_contact && persisted_contact->observed_radar_active ? 1 : 0);
            t.radar_damaged = friendly && e.radar_damaged ? 1 : 0;
            if (friendly) {
                const auto percent = [](double value) { return static_cast<uint8_t>(std::clamp(std::ceil(value), 0.0, 100.0)); };
                t.fire_pct = percent(e.damage.fire_pct); t.flood_pct = percent(e.damage.flood_pct);
                t.steering = e.damage.rudder_jammed ? 1 : e.damage.rudder_disabled ? 2 : 0;
                t.power_out = e.damage.power_out ? 1 : 0; t.bridge_out = e.damage.bridge_out ? 1 : 0;
                t.abandoned = e.damage.abandoned() ? 1 : 0;
                t.sensors_lost = static_cast<uint8_t>(std::clamp(e.damage.sensors_lost, 0, 255));
            }
            t.radar_emcon = EmconMode::Passive; // No commanded mode for foreign contacts.
            t.classified = classified ? 1 : 0;
            const int year = scenario_year.value_or(9999);
            t.has_transponder = friendly ? has_transponder(e) : known_domain == "air" ? year >= hailing.iff_since : known_domain == "surface" && year >= hailing.ais_since;
            if (friendly) {
                std::snprintf(t.callsign, sizeof(t.callsign), "%s", e.callsign);
                if (!e.is_missile && !debug_truth) std::snprintf(t.tactical, sizeof(t.tactical), "%s", e.tactical.c_str());
                t.unit_type = static_cast<uint8_t>(e.unit_type);
                const auto sent = transponder_sends(e);
                if (sent == game_hailing::Answer::Truth) std::snprintf(t.signal, sizeof(t.signal), "%s", true_identity(e).c_str());
                else if (sent == game_hailing::Answer::Lie) std::snprintf(t.signal, sizeof(t.signal), "%s", e.false_name.empty() ? "a false name" : e.false_name.c_str());
            } else if (persisted_contact && !persisted_contact->signal.words.empty()) {
                std::snprintf(t.signal, sizeof(t.signal), "%s", persisted_contact->signal.words.c_str());
                t.signal_age_sec = static_cast<float>(sim_time - persisted_contact->signal.sec);
                t.signal_military = !persisted_contact->signal.civil;
                t.has_transponder = 1; // Also before it is clear what it is.
            }
            if (!friendly && persisted_contact && !persisted_contact->claim.words.empty()) {
                std::snprintf(t.claim, sizeof(t.claim), "%s", persisted_contact->claim.words.c_str());
                t.claim_age_sec = static_cast<float>(sim_time - persisted_contact->claim.sec);
                t.claim_military = persisted_contact->claim.civil ? 0 : 1;
            }
            t.platform_identified = friendly || (persisted_contact && persisted_contact->platform_identified) ? 1 : 0;
            if (t.platform_identified) {
                std::snprintf(t.nationality, sizeof(t.nationality), "%s", friendly && !e.nationality[0] ? e.country.c_str() : e.nationality);
                std::snprintf(t.voyage_from, sizeof(t.voyage_from), "%s", e.voyage_from);
                std::snprintf(t.voyage_to, sizeof(t.voyage_to), "%s", e.voyage_to);
                std::snprintf(t.class_name, sizeof(t.class_name), "%s", e.class_name);
                // Another side's weapon has no record here: that would tell more than its class name does.
                t.catalog_id = static_cast<uint32_t>(!e.is_missile ? e.platform_source_id : friendly ? e.weapon_source_id : 0);
            }
            t.motion_known = friendly ? 1 :
                (persisted_contact && persisted_contact->motion_known ? 1 : 0);
            t.solution = friendly ? ContactSolution::Exact :
                (persisted_contact && bearing_only ? ContactSolution::BearingOnly :
                 persisted_contact && (persisted_contact->kind == ContactKind::PassiveFix || persisted_contact->kind == ContactKind::SonarFix || persisted_contact->kind == ContactKind::VisualSighting) ? ContactSolution::PassiveFix :
                 persisted_contact && persisted_contact->kind == ContactKind::ActiveSonarEcho ? ContactSolution::ActiveSonarEcho :
                 ContactSolution::RadarTrack);
            t.fcs_quality = persisted_contact ? persisted_contact->fcs_quality : FireControlQuality::None;
            t.solution_age_sec = persisted_contact
                ? static_cast<float>(std::max(0.0, sim_time - persisted_contact->last_update_sec))
                : 0.0f;
            t.lost = persisted_contact && contact_aging::lost(*persisted_contact, sim_time) ? 1 : 0;
            if (friendly && !debug_truth) describe_link(e, t);
            if (persisted_contact) describe_source(viewer_side, e.id, t);
            t.unshared = persisted_contact && kept_to_itself(viewer_side, e.id) ? 1 : 0; // GR-082.
            t.aging = persisted_contact ? static_cast<uint8_t>(contact_aging::kind_of(*persisted_contact)) : 0;
            t.bearing_deg = static_cast<float>(bearing_deg);
            t.bearing_origin_lon = static_cast<float>(bearing_origin_x);
            t.bearing_origin_lat = static_cast<float>(bearing_origin_y);
            t.esm_bearing_count = esm_bearing_count;
            t.esm_live_bearing_count = persisted_contact && esm_bearing_count
                ? persisted_contact->esm_live_bearing_count : 0;
            if (persisted_contact && esm_bearing_count >= 1) {
                t.esm_observer1_id = persisted_contact->esm_sensor1_id;
                t.esm_receiver1_id = persisted_contact->esm_receiver1_id;
            }
            if (persisted_contact && esm_bearing_count >= 2) {
                t.esm_observer2_id = persisted_contact->esm_sensor2_id;
                t.esm_receiver2_id = persisted_contact->esm_receiver2_id;
            }
            if (persisted_contact && esm_bearing_count >= 1)
                t.esm_bearing_error_deg = static_cast<float>(persisted_contact->esm_bearing_error_deg);
            if (persisted_contact && esm_bearing_count >= 2)
                t.esm_bearing2_error_deg = static_cast<float>(persisted_contact->esm_bearing2_error_deg);
            if (persisted_contact && esm_bearing_count >= 1)
                std::snprintf(t.emitter, sizeof(t.emitter), "%.*s", static_cast<int>(sizeof(t.emitter)) - 1, persisted_contact->emitter.data());
            t.esm_lob_max_range_nm = static_cast<float>(esm_lob_max_range);
            t.esm_bearing2_deg = static_cast<float>(bearing2_deg);
            t.esm_bearing2_origin_lon = static_cast<float>(bearing2_origin_x);
            t.esm_bearing2_origin_lat = static_cast<float>(bearing2_origin_y);
            if (bearing_only) {
                // A LOB has a plot anchor only. Never reconstruct a fix from history.
                t.lon = persisted_contact->estimated_lon;
                t.lat = persisted_contact->estimated_lat;
                t.uncertainty_major_nm = t.uncertainty_minor_nm = 0;
            } else if (!friendly && persisted_contact) {
                t.lon = persisted_contact->estimated_lon;
                t.lat = persisted_contact->estimated_lat;
                t.uncertainty_major_nm = static_cast<float>(persisted_contact->uncertainty_major_nm);
                t.uncertainty_minor_nm = static_cast<float>(persisted_contact->uncertainty_minor_nm);
                t.uncertainty_axis_deg = static_cast<float>(persisted_contact->uncertainty_axis_deg);
                t.settling_sec = static_cast<float>(persisted_contact->unsettled_share * persisted_contact->settle_sec);
            } else {
                t.lon = e.lon;
                t.lat = e.lat;
            }
            t.heading_deg = static_cast<float>(friendly ? e.heading_deg :
                (persisted_contact && persisted_contact->motion_known
                    ? persisted_contact->estimated_heading_deg : 0.0));
            t.speed_kts = static_cast<float>(friendly ? e.speed_kts :
                (persisted_contact && persisted_contact->motion_known
                    ? persisted_contact->estimated_speed_kts : 0.0));
            if (friendly && !e.is_missile) {
                t.ordered_heading_deg = static_cast<float>(e.ordered_heading_deg.value_or(e.heading_deg));
                t.ordered_speed_kts = static_cast<float>(e.ordered_speed_kts.value_or(e.astern ? -e.speed_kts : e.speed_kts));
                t.speed_limit_kts = static_cast<float>(speed_limit_kts(e));
                t.max_speed_kts = static_cast<float>(e.base_max_speed_kts);
                t.sea_limited = e.handles_as_ship() && t.speed_limit_kts < static_cast<float>(e.max_speed_kts) &&
                    sea_limit_kts(e) <= t.speed_limit_kts ? 1 : 0;
                if (const auto water = e.vertical.domain == OperatingDomain::Air ? std::nullopt : water_at(geo::place(e))) {
                    t.water_from_m = static_cast<float>(water->from_m); t.water_to_m = static_cast<float>(water->to_m);
                }
                t.sea_limit_kts = e.handles_as_ship() ? static_cast<float>(sea_limit_kts(e)) : 0.0f;
                t.press_on = e.press_on ? 1 : 0;
                t.astern = e.astern ? 1 : 0;
                t.helm = e.helm;
                t.routes_finished = e.routes_finished;
                describe_flight(e, t);
                t.computer_commanded = e.computer_commanded ? 1 : 0;
                t.radio = e.land_base || e.is_missile ? RadioState::Reports : e.radio_drowned ? RadioState::Jammed : !hears_broadcasts(e) ? RadioState::CutOff : !radio_works(e) ? RadioState::Wire :
                    e.doctrine[DoctrineField::Radio] == static_cast<uint8_t>(EmconMode::Passive) ? RadioState::Silent : RadioState::Reports;
                t.follow_nm = static_cast<float>(e.follow_nm);
                t.station = e.station; t.station_deg = static_cast<float>(e.station_deg);
                for (const uint32_t followed : e.following) {
                    const Entity* unit = find_by_id(followed);
                    const SideContact* contact = unit && unit->side != e.side ? contact_for(e.side, followed) : nullptr;
                    if (t.follow_count < MAX_FOLLOWED && (contact || (unit && unit->side == e.side)))
                        t.follow[t.follow_count++] = !contact || debug_truth ? followed : contact->public_handle;
                }
                if (const SideContact* prey = e.ramming_id ? contact_for(e.side, e.ramming_id) : nullptr)
                    t.ram_target = debug_truth ? e.ramming_id : prey->public_handle;
                t.aground_min = static_cast<float>(e.aground_until_sec >= 0.0 ? std::max(1.0, (e.aground_until_sec - sim_time) / 60.0) : 0.0);
                t.unmanned_control = static_cast<uint8_t>(e.unmanned.control());
                t.control_link = static_cast<uint8_t>(e.unmanned.via);
                t.link_jammed = e.unmanned.jammed ? 1 : 0;
                t.can_call_up = !e.unmanned.fitted || !can_call_up(e) ? 0 : e.unmanned.coming_up ? 2 : 1;
                t.navigation_lost = e.unmanned.lost ? 1 : 0;
                t.link_jammer = !e.link_jammer.fitted ? 0 : e.link_jammer.on ? 2 : 1;
                t.orders_waiting = static_cast<uint8_t>(std::min<long>(255, std::count_if(held_orders.begin(), held_orders.end(), [&](const auto& held) { return held.unit_id == e.id; })));
                t.radar_jammer = !e.radar_jammer.fitted() ? 0 : e.radar_jammer.on ? 2 : 1; // GR-123.
                t.chaff_lane = e.chaff_dispenser.full_nm <= 0.0 ? 0 : e.chaff_dispenser.on ? 2 : 1;
                t.chaff_left_nm = static_cast<float>(e.chaff_dispenser.left_nm);
                t.take_over_min = static_cast<float>(e.unmanned.direct_at_sec >= 0.0 ? std::max(1.0, (e.unmanned.direct_at_sec - sim_time) / 60.0) : 0.0);
                if (e.unmanned.waiting) { // Show the order that is waiting, not the one it replaces.
                    t.ordered_heading_deg = e.unmanned.waiting->target_heading_deg;
                    t.ordered_speed_kts = e.unmanned.waiting->target_speed_kts;
                    if (e.unmanned.waiting->set_elevation) t.ordered_elevation_m = e.unmanned.waiting->target_elevation_m;
                }
                t.engine_readiness = static_cast<uint8_t>(e.readiness);
                t.underway_min = static_cast<float>(e.underway_at_sec >= 0.0 ? std::max(1.0, (e.underway_at_sec - sim_time) / 60.0) : 0.0);
                t.joined = !e.joined_id ? 0 : e.joined_as_striker ? 2 : 1;
                t.route_loop = e.route_loop && !e.route.empty() ? 1 : 0;
                t.route_passed = e.route_passed;
                if (!e.route.empty() && e.route_hold_until_sec >= 0.0)
                    t.route_hold_min = static_cast<float>(std::max(0.01, (e.route_hold_until_sec - sim_time) / 60.0));
                for (const auto& point : e.route) {
                    if (t.route_count == MAX_ROUTE_POINTS) break;
                    t.route_lon[t.route_count] = static_cast<float>(point.lon);
                    t.route_lat[t.route_count] = static_cast<float>(point.lat);
                    t.route_orders[t.route_count++] = point.orders;
                }
            }
            t.missile_estimated_impact_sec = -1.0f;
            if (friendly && !e.is_missile && e.vertical.domain != OperatingDomain::Air) {
                t.cavitating = e.acoustic_cavitating ? 1 : 0;
                t.thermal_layer_m = static_cast<float>(game_acoustic_layer::layer_depth_m(thermal_layer));
            }
            if (friendly && !e.is_missile &&
                (e.vertical_limits.controllable || e.vertical.altitude_m)) {
                const double elevation = game_vertical_motion::elevation_m(e.vertical);
                t.elevation_known = 1;
                t.elevation_controllable = e.vertical_limits.controllable ? 1 : 0;
                t.em_mast_deployed = e.vertical.em_mast_deployed ? 1 : 0;
                t.can_crash_dive = e.can_crash_dive ? 1 : 0;
                t.wire_streamed = e.wire.streamed ? 1 : 0;
                t.wire_max_kts = static_cast<float>(e.wire.max_speed_kts); t.wire_max_m = static_cast<float>(e.wire.max_depth_m);
                t.wire_ready_sec = e.wire.streamed ? static_cast<float>(std::max(0.0, e.wire.ready_sec - sim_time)) : 0.0f;
                if (e.battery.fitted()) {
                    namespace power = game_submarine_battery;
                    const bool diesels = e.diesels_running() && !e.damage.power_out;
                    const double rate = power::rate_per_hour(e.battery, e.speed_kts, e.base_max_speed_kts, diesels);
                    t.battery_pct = static_cast<int8_t>(std::lround(e.battery.level() * 100.0));
                    t.battery_rate_pct_per_hour = static_cast<float>(100.0 * rate / e.battery.capacity);
                    t.battery_hours = static_cast<float>(power::hours_left(e.battery, rate));
                    if (e.battery.aip_capacity > 0.0)
                        t.aip_pct = static_cast<int8_t>(std::lround(100.0 * e.battery.aip_left / e.battery.aip_capacity));
                    t.snorkel_deployed = e.vertical.snorkel_deployed ? 1 : 0;
                    t.diesels_running = diesels ? 1 : 0;
                }
                t.elevation_m = static_cast<float>(elevation);
                t.ordered_elevation_m = static_cast<float>(
                    e.vertical.ordered_elevation_m.value_or(elevation));
                t.vertical_rate_mps = static_cast<float>(e.vertical.vertical_rate_mps);
                t.min_elevation_m = static_cast<float>(e.vertical_limits.min_elevation_m);
                t.max_elevation_m = static_cast<float>(e.vertical_limits.max_elevation_m);
            }
            if (!friendly && persisted_contact && persisted_contact->height_time_sec >= 0.0 &&
                sim_time - persisted_contact->height_time_sec <= CONTACT_HEIGHT_VALID_SEC) {
                t.elevation_known = 1;
                t.elevation_m = static_cast<float>(persisted_contact->height_m);
            }
            if (friendly && e.is_missile && e.vertical.domain == OperatingDomain::Air && e.vertical.altitude_m) {
                t.elevation_known = 1; // For its map label.
                t.elevation_m = static_cast<float>(*e.vertical.altitude_m);
                t.vertical_rate_mps = static_cast<float>(e.vertical.vertical_rate_mps);
            }
            if (friendly && e.is_missile && e.speed_kts > 0.0) {
                // Before lock, estimate to the launch aim point. A bearing-only
                // launch has no range, so it has no estimate either.
                const auto& launch = e.missile_launch;
                const bool inertial = e.missile_guidance == MissileGuidance::Midcourse ||
                    e.missile_guidance == MissileGuidance::Search || !launch.path.empty();
                if (inertial && !launch.bearing_only && !launch.aim_reached) {
                    t.missile_estimated_impact_sec = static_cast<float>(
                        game_missile_guidance::remaining_nm(launch, e.lon, e.lat) / e.speed_kts * 3600.0);
                    if (!launch.path.empty()) { // GR-047: shown like the route of a ship.
                        for (const auto& [x, y] : launch.path) {
                            t.route_lon[t.route_count] = static_cast<float>(x);
                            t.route_lat[t.route_count++] = static_cast<float>(y);
                        }
                        t.route_lon[t.route_count] = static_cast<float>(launch.aim_lon);
                        t.route_lat[t.route_count++] = static_cast<float>(launch.aim_lat);
                    }
                } else if (const Entity* target = inertial ? nullptr : find_by_id(e.target_id);
                           target && target->alive) {
                    // A seeker sees its target. A SAM goes where the side's track is.
                    const SideContact* track = e.munition.kind == Munition::Sam ? contact_for(e.side, target->id) : nullptr;
                    const bool tracked = track && is_positional(track->kind);
                    const auto way = geo::offset(e, tracked ? geo::estimated(*track) : geo::place(*target));
                    t.missile_estimated_impact_sec = static_cast<float>(game_missile_guidance::intercept_seconds(way.east, way.north,
                        tracked ? track->estimated_heading_deg : target->course_made_good_deg(),
                        tracked ? (track->motion_known ? track->estimated_speed_kts : 0.0) : target->speed_kts, e.speed_kts));
                }
            }
            if (friendly) describe_seeker(e, t);
            if (friendly && e.munition.kind == Munition::Torpedo && e.munition.fast.kts > 0.0) {
                t.torpedo_speed = torpedo_speed_of(e);
                t.torpedo_has_medium = e.munition.medium.kts > 0.0 ? 1 : 0;
                t.on_wire = e.munition.wire_guided ? 1 : 0;
            }
            if (friendly && e.is_missile && e.fired_at_id) {
                const SideContact* aimed = contact_for(e.side, e.fired_at_id);
                t.weapon_target_id = debug_truth ? e.fired_at_id : aimed ? aimed->public_handle : 0;
            }
            if (!friendly && persisted_contact) describe_threat(viewer_side, *persisted_contact, t);
            t.dp = static_cast<int16_t>(friendly ? e.dogfight.shell_damage > 0.0 && e.alive ? std::max(1, static_cast<int>(std::ceil(e.dp - e.dogfight.shell_damage))) : e.dp : 0);
            t.max_dp = static_cast<int16_t>(friendly ? e.max_dp : 0);
            if (friendly) { // GR-113.
                t.laying_mines = e.laying.type != 0; t.mine_jobs = static_cast<uint8_t>(e.mine_jobs.size());
                t.sweep_fit = e.sweep_fit; t.sweeps_both = e.sweeps_both; t.sweep_phase = static_cast<uint8_t>(e.sweeping.phase); t.sweep_gear = e.sweeping.gear;
                t.sweep_done = static_cast<uint8_t>(e.sweeping.done); t.sweep_passes = static_cast<uint8_t>(e.sweeping.passes);
                t.sweep_wait_sec = static_cast<float>(std::max(0.0, e.sweeping.until_sec - sim_time));
                for (const auto& stock : e.mines) {
                    auto& entry = t.mines[t.mine_kinds++];
                    entry.type = static_cast<uint32_t>(stock.type); entry.count = static_cast<uint16_t>(stock.count);
                    entry.least_yd = static_cast<uint16_t>(e.vertical.domain == OperatingDomain::Air ? mine_rules.air_least_yd : mine_rules.least_yd(mine_types.at(stock.type)));
                    const auto& kind = mine_types.at(stock.type);
                    entry.most_yd = static_cast<uint16_t>(kind.torpedo() ? mine_rules.torpedo_most_yd : e.vertical.domain == OperatingDomain::Air ? mine_rules.air_most_yd : mine_rules.most_yd);
                    std::snprintf(entry.name, sizeof(entry.name), "%s", kind.name.c_str());
                }
            }
            if (friendly && e.buoys.fitted()) {
                t.has_buoys = 1;
                t.buoys_passive = static_cast<uint8_t>(std::min(255, e.buoys.left(BuoyKind::Passive)));
                t.buoys_active = static_cast<uint8_t>(std::min(255, e.buoys.left(BuoyKind::Active)));
            }
            t.chaff_count = static_cast<uint8_t>(friendly ? e.chaff_count : 0);
            t.chaff_active = (friendly && e.chaff_timer_sec > 0.0) ? 1 : 0;
            t.gun_cooldown_sec = static_cast<uint8_t>(friendly ? std::ceil(e.gun_cooldown_sec) : 0);
            t.gun_range_nm = static_cast<float>(friendly ? gun_reach_nm(e) : 0.0);
            t.missile_ammo = static_cast<uint32_t>(friendly ? std::max(e.ammo, 0) : 0);
            t.alt_missile_ammo = static_cast<uint32_t>(friendly ? std::max(e.alt_ammo, 0) : 0);
            t.gun_ammo = static_cast<uint32_t>(friendly ? std::max(e.gun_ammo, 0) : 0);
            t.salvo_cooldown_sec = static_cast<uint8_t>(friendly ? std::ceil(e.salvo_cooldown_sec) : 0);
            t.weapon_range_nm = static_cast<float>(friendly ? anti_ship_reach_nm(e) : 0.0);
            t.nominal_gun_range_nm = static_cast<float>(debug_truth ? e.gun_range_nm : 0.0);
            t.nominal_weapon_range_nm = static_cast<float>(debug_truth ? std::max(e.weapon_range_nm, e.alt_weapon_range_nm) : 0.0);
            if (friendly) {
                auto add_sensor_state = [&](int id, SensorFamily family, EmconMode mode, bool emitting, bool controllable,
                                            const char* name, const RingRange& ring, bool range_requires_emission) {
                    if (id <= 0 || t.sensor_count >= MAX_TRACK_SENSORS) return;
                    SensorState& state = t.sensors[t.sensor_count++]; state.sensor_id = static_cast<uint32_t>(id);
                    state.family = family; state.mode = mode; state.emitting = emitting ? 1 : 0; state.controllable = controllable ? 1 : 0;
                    std::snprintf(state.name, sizeof(state.name), "%s", name ? name : "Sensor");
                    const auto positive = [](double nm) { return static_cast<float>(std::isfinite(nm) && nm > 0.0 ? nm : 0.0); };
                    state.range_nm = positive(ring.current_nm);
                    state.range_basis = ring.basis;
                    state.nominal_range_nm = debug_truth ? positive(ring.nominal_nm) : 0.0f;
                    state.range_requires_emission = range_requires_emission ? 1 : 0;
                };
                const double noise = jammers_on.empty() ? 0.0 : radar_noise(e, std::nullopt); // GR-123.
                for (const auto& radar : e.radars) {
                    add_sensor_state(radar.sensor_id, SensorFamily::Radar,
                        radar.mode_overridden ? radar.operating_mode : e.emcon_mode,
                        radar.mode_overridden ? radar.active_emitting : e.radar_active,
                        !e.radar_damaged, radar.name, radar_ring(e, radar), true);
                    if (noise > 0.0 && t.sensor_count > 0) t.sensors[t.sensor_count - 1].range_left = static_cast<uint8_t>(std::clamp<long>(std::lround(100.0 * game_jamming::range_left(jamming_rules, noise, radar.generation)), 1, 100));
                }
                for (const auto& sonar : e.sonars) {
                    const bool use_active_range = sonar.active_capable && sonar.active_emitting;
                    const bool use_passive_range = !use_active_range && sonar.passive_capable;
                    add_sensor_state(sonar.sensor_id, SensorFamily::Sonar,
                        sonar.operating_mode, sonar.active_emitting, sonar.active_capable,
                        sonar.name, sonar_ring(e, sonar, !use_passive_range), !use_passive_range);
                }
                for (const auto& receiver : e.esm_receivers) add_sensor_state(receiver.sensor_id, SensorFamily::ESM,
                    EmconMode::Passive, false, false, receiver.name, RingRange{}, false);
                // GR-085. Active: ready to work. It switches itself on.
                if (e.jammer_fitted) add_sensor_state(JAMMER_ROW_ID, SensorFamily::Jammer,
                    jammer_works(e) ? EmconMode::Active : EmconMode::Passive, e.jamming, false, e.jammer_name, RingRange{}, false);
                for (size_t sig = 0; sig < 5; ++sig) {
                    double best = 0.0;
                    for (const auto& radar : e.radars)
                        if (radar.surface_search)
                            best = std::max(best, radar_ring_nm(e, radar, sig, false));
                    t.surface_radar_range_nm[sig] = static_cast<float>(best);
                }
                t.active_sonar_range_nm = static_cast<float>(e.active_sonar_range_nm);
                t.esm_range_nm = static_cast<float>(e.esm_range_nm);
                t.radar_emcon = e.emcon_mode;
            }
            if (friendly) {
                std::snprintf(t.weapon_name, sizeof(t.weapon_name), "%s", e.weapon_name);
                std::snprintf(t.alt_weapon_name, sizeof(t.alt_weapon_name), "%s", e.alt_weapon_name);
                auto add_weapon = [&](uint8_t id, uint8_t type, const char* name, int ammo,
                                      int max_ammo, double range, double speed, int damage,
                                      double cooldown) {
                    if (!name || name[0] == '\0' || t.weapon_count >= MAX_TRACK_WEAPONS) return;
                    WeaponState& w = t.weapons[t.weapon_count++];
                    w.weapon_id = id;
                    w.weapon_type = type;
                    w.ammo = static_cast<uint32_t>(std::max(ammo, 0));
                    w.ready = (ammo > 0 && cooldown <= 0.0) ? 1 : 0;
                    w.max_ammo = static_cast<uint32_t>(std::max(max_ammo, 0));
                    w.cooldown_sec = static_cast<uint8_t>(std::clamp(static_cast<int>(std::ceil(cooldown)), 0, 255));
                    w.range_nm = static_cast<float>(range);
                    w.speed_kts = static_cast<float>(speed);
                    w.damage_dp = static_cast<int16_t>(damage);
                    std::snprintf(w.name, sizeof(w.name), "%s", name);
                };
                // Publish the canonical catalogue-backed inventory. The
                // legacy launch slots retain IDs 0/1/2 for the currently
                // implemented anti-ship missile, alternate missile and gun.
                // Weapons without usable performance data stay visible but
                // are explicitly unavailable.
                uint8_t next_inventory_id = 3;
                for (const auto& item : e.weapon_inventory) {
                    if (t.weapon_count >= MAX_TRACK_WEAPONS || next_inventory_id == 255) break;
                    WeaponState w{};
                    const bool primary = item.catalogue_id == e.weapon_catalogue_id;
                    const bool alternate = item.catalogue_id == e.alt_weapon_catalogue_id;
                    const bool gun = item.catalogue_id == e.gun_catalogue_id;
                    const bool supported = item.supported_by_current_employment_model &&
                                           item.quantity > 0;
                    w.weapon_id = primary ? 0 : alternate ? 1 : gun ? 2 : next_inventory_id++;
                    w.weapon_type = item.category == WeaponInventoryCategory::Gun ? 2 :
                                    item.category == WeaponInventoryCategory::Torpedo ? 4 :
                                    supported ? 1 : 3;
                    w.ammo = static_cast<uint32_t>(std::max(item.quantity, 0));
                    w.max_ammo = static_cast<uint32_t>(std::max(item.max_quantity, 0));
                    w.ready = supported ? 1 : 0;
                    w.bearing_only_launch = supported && item.bearing_only_launch ? 1 : 0;
                    w.path_points = supported ? item.path_points : 0;
                    w.bomb = static_cast<uint8_t>(item.bomb);
                    if (supported) w.land = for_land(item);
                    if (item.payload.straight) { // GR-072: one launch empties one mount.
                        for (const auto& mount : item.arcs) {
                            w.spread = static_cast<uint8_t>(std::max<int>(w.spread, mount.tubes));
                            w.spreads_ready += !mount.wrecked && mount.rounds > 0 && mount.ready_sec <= sim_time ? 1 : 0;
                        }
                        w.ready = supported && w.spreads_ready > 0 ? 1 : 0;
                    }
                    if (e.torpedo_room.holds(item.catalogue_id)) { // GR-114.
                        const auto& room = e.torpedo_room;
                        w.in_tubes = 1;
                        w.tubes_loaded = static_cast<uint8_t>(room.loaded(item.catalogue_id));
                        if (const double next = room.next_ready_sec(item.catalogue_id); next >= 0.0) w.tube_ready_sec = static_cast<float>(std::max(1.0, next - sim_time));
                        w.ready = supported && w.tubes_loaded > 0 ? 1 : 0;
                        t.tube_count = static_cast<uint8_t>(std::min<size_t>(room.tubes.size(), MAX_TUBES));
                        for (size_t i = 0; i < t.tube_count; ++i) {
                            const auto& tube = room.tubes[i];
                            if (tube.loaded == item.catalogue_id) t.tubes[i].loaded = w.weapon_id;
                            if (tube.next == item.catalogue_id) t.tubes[i].next = w.weapon_id;
                            t.tubes[i].changing = tube.changing ? 1 : 0;
                            t.tubes[i].ready_sec = tube.done_sec >= 0.0 ? static_cast<float>(std::max(1.0, tube.done_sec - sim_time)) : 0.0f;
                            if (game_torpedo_tubes::Room::fits(tube, item.catalogue_id) && w.weapon_id < 64) t.tubes[i].fits |= 1ull << w.weapon_id;
                        }
                    }
                    w.range_nm = static_cast<float>(item.max_range_nm);
                    w.surface_range_nm = static_cast<float>(item.surface_reach_nm());
                    const auto reach = weapon_reach(e, item);
                    w.reach_nm = static_cast<float>(reach.nm);
                    w.air_run_nm = item.surface_to_air ? static_cast<float>(air_run_nm(e, item)) : 0.0f;
                    w.limit = reach.limit;
                    w.popup = static_cast<uint8_t>(game_missile_flight::pop_up(item.catalogue_attributes));
                    w.arc = item.arc_now(item.category == WeaponInventoryCategory::Gun ? std::max(1, item.rounds_per_salvo) : 1);
                    w.speed_kts = static_cast<float>(item.speed_kts);
                    w.fast_speed_kts = static_cast<float>(item.payload.fast.kts);
                    w.fast_range_nm = static_cast<float>(item.payload.fast.range_nm);
                    w.medium_speed_kts = static_cast<float>(item.payload.medium.kts);
                    w.medium_range_nm = static_cast<float>(item.payload.medium.range_nm);
                    w.damage_dp = static_cast<int16_t>(std::clamp(
                        static_cast<int>(std::lround(item.damage_dp)), -32768, 32767));
                    std::snprintf(w.name, sizeof(w.name), "%s", item.name.c_str());
                    t.weapons[t.weapon_count++] = w;
                }
                // Countermeasures remain defensive stores, not weapon
                // categories, but are published so the loadout is visible.
                for (const auto& store : e.countermeasure_inventory) {
                    if (t.weapon_count >= MAX_TRACK_WEAPONS || next_inventory_id == 255) break;
                    WeaponState w{};
                    w.weapon_id = next_inventory_id++;
                    w.weapon_type = 5; // Defensive store / countermeasure.
                    w.ammo = static_cast<uint32_t>(std::max(store.quantity, 0));
                    w.max_ammo = static_cast<uint32_t>(std::max(store.max_quantity, 0));
                    w.ready = 0;
                    std::snprintf(w.name, sizeof(w.name), "%s", store.name.c_str());
                    t.weapons[t.weapon_count++] = w;
                }
                // GR-096, GR-107. After everything that can be ordered to fire, so that no number of those changes.
                const auto add_gun = [&](const game_air_gun::Gun& gun, int rounds, bool pilots) {
                    if (gun.rounds <= 0 || t.weapon_count >= MAX_TRACK_WEAPONS || next_inventory_id == 255) return;
                    WeaponState w{};
                    w.weapon_id = pilots ? STRAFING_WEAPON_ID : next_inventory_id++;
                    w.weapon_type = 6;
                    w.bomb = pilots ? 1 : 0;
                    w.ready = pilots && rounds > 0 ? 1 : 0;
                    w.ammo = static_cast<uint32_t>(std::max(rounds, 0));
                    w.max_ammo = static_cast<uint32_t>(gun.rounds);
                    std::snprintf(w.name, sizeof(w.name), "%s", gun.name.c_str());
                    t.weapons[t.weapon_count++] = w;
                };
                add_gun(e.dogfight.gun, e.dogfight.rounds, true);
                for (const auto& mount : e.dogfight.mounts) add_gun(mount.gun, mount.rounds, false);
            }
            t.doctrine = friendly ? e.doctrine : Doctrine{};
            t.doctrine_own = friendly ? e.doctrine_own : 0;
            t.mission = friendly && !debug_truth ? e.mission : 0;
            t.group = friendly && !debug_truth ? e.group : 0;
            if (const auto called = t.group ? group_names.find({e.side, t.group}) : group_names.end(); called != group_names.end()) std::snprintf(t.group_name, sizeof(t.group_name), "%s", called->second.name.c_str());
            const std::string display_name = friendly || t.platform_identified
                ? std::string(e.name)
                : contact_designators.format(
                    persisted_contact ? persisted_contact->contact_type : std::string("unknown"),
                    persisted_contact ? persisted_contact->track_number : 0);
            std::snprintf(t.label, sizeof(t.label), "%s", display_name.c_str());
        }
    }
    return snap;
}

GameDetectionEnvironment Simulation::ring_environment(const Entity& observer, const Entity& target) const {
    auto result = evaluate_detection_environment(observer, target);
    result.radar_terrain = result.esm_terrain = 1.0;
    result.jamming_noise = 0.0; result.chaff_between = false; // The sensor list says how much is left.
    result.land_clutter = result.radar_size_step = 0;
    result.relative_bearing_deg = 0.0;
    return result;
}

Simulation::WeaponReach Simulation::weapon_reach(const Entity& ship, const WeaponInventoryItem& weapon) const {
    if (ship.weapons_out() || weapon.mounts_left <= 0) return {0.0, WeaponLimit::Damaged};
    const bool gun = weapon.category == WeaponInventoryCategory::Gun;
    const bool torpedo = weapon.category == WeaponInventoryCategory::Torpedo;
    if (weapon.quantity < (gun ? std::max(1, weapon.rounds_per_salvo) : 1) ||
        (!gun && !weapon.supported_by_current_employment_model)) return {};
    const bool under_water = ship.vertical.domain == OperatingDomain::Periscope ||
        ship.vertical.domain == OperatingDomain::Submerged;
    if (torpedo) {
        if (ship.vertical.domain == OperatingDomain::Air &&
            ship.vertical.altitude_m.value_or(0.0) > game_weapon_employment::TORPEDO_DROP_ALTITUDE_M)
            return {0.0, WeaponLimit::TooHigh};
        if (ship.vertical.domain == OperatingDomain::Air && !weapon.payload.straight && ship.speed_kts > game_flight::torpedo_drop_kts(ship.flight.spec) + 0.5)
            return {0.0, WeaponLimit::TooFast};
    } else if (gun || weapon.surface_to_air || weapon.role == "asw") {
        if (under_water) return {0.0, WeaponLimit::Submerged};
    } else if (ship.vertical.depth_m > game_vertical_motion::MAX_MISSILE_LAUNCH_DEPTH_M) {
        return {0.0, WeaponLimit::TooDeep};
    } else if (under_water && !game_vertical_motion::missile_launch_speed(ship.speed_kts)) {
        return {0.0, WeaponLimit::LaunchSpeed};
    }
    WeaponReach reach{weapon.surface_to_air ? air_run_nm(ship, weapon) : weapon.max_range_nm};
    const auto cap = [&](double nm, WeaponLimit limit) { if (nm < reach.nm) reach = {nm, limit}; };
    if (weapon.surface_to_air && !has_working_height_radar(ship))
        cap(game_radar_altitude::SAM_WITHOUT_HEIGHT_RADAR_NM, WeaponLimit::HeightRadar);
    if (weapon.director_required)
        cap(std::max(game_fire_control::director_reach_nm(ship, weapon.director_roles),
            gun && (ship.optical_director || weapon.local_control) ? gun_sight_nm(ship) : 0.0), WeaponLimit::FireControlRadar);
    return reach;
}

double Simulation::gun_reach_nm(const Entity& ship) const {
    if (ship.weapon_inventory.empty()) return ship.gun_range_nm; // Units built without a catalogue.
    double reach = 0.0;
    for (const auto& weapon : ship.weapon_inventory)
        if (weapon.category == WeaponInventoryCategory::Gun &&
            game_weapon_employment::lists(weapon.target_domains, "surface"))
            reach = std::max(reach, weapon_reach(ship, weapon).nm);
    return reach;
}

double Simulation::anti_ship_reach_nm(const Entity& ship) const {
    if (ship.weapon_inventory.empty()) return ship.weapon_range_nm;
    double reach = 0.0;
    for (const auto& weapon : ship.weapon_inventory)
        if (weapon.category == WeaponInventoryCategory::Missile &&
            (weapon.catalogue_id == ship.weapon_catalogue_id || weapon.catalogue_id == ship.alt_weapon_catalogue_id))
            reach = std::max(reach, weapon_reach(ship, weapon).nm);
    return reach;
}
