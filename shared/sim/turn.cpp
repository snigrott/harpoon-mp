// The turn. The order of a turn (GR-014), the clock and the log.
// Part of class Simulation (sim_core.hpp).
#include "sim_core.hpp"

std::vector<Simulation::ContactProgress> Simulation::contact_progress() const {
    std::vector<ContactProgress> result;
    for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) {
        const auto& contacts = side == Side::Blue ? blue_contacts :
            side == Side::Red ? red_contacts : neutral_contacts;
        const auto side_logs = platform_contacts.find(side);
        const size_t first = result.size();
        for (const auto& [target_id, contact] : contacts) {
            if (contact.contact_type == "land") continue; // Bases are on the map, not found.
            const auto designation = [&](const std::string& type) {
                const std::string full = contact_designators.format(type, contact.track_number);
                char number[16]{};
                std::snprintf(number, sizeof(number), " %02u", contact.track_number);
                return full.substr(0, full.rfind('-')) + number;
            };
            ContactProgress progress;
            progress.side = side;
            progress.track_number = contact.track_number;
            progress.affiliation = contact.affiliation;
            progress.text = designation("unknown") + " > " +
                (contact.classified && contact.contact_type != "unknown"
                    ? designation(contact.contact_type) : std::string("unclassified"));
            const Entity* target = contact.platform_identified ? find_by_id(target_id) : nullptr;
            progress.text += std::string(" > ") + (target ? target->name :
                contact.platform_identified ? "identified" : "not identified");
            progress.text += contact.affiliation == ContactAffiliation::Friendly ? " (FRIENDLY)" :
                contact.affiliation == ContactAffiliation::Neutral ? " (NEUTRAL)" :
                contact.affiliation == ContactAffiliation::Hostile ? " (HOSTILE)" : " (UNKNOWN)";
            bool radar = false, esm = false, sonar = false, echo = false,
                 intercept = false, visual = false;
            if (side_logs != platform_contacts.end())
                for (const auto& [observer_id, targets] : side_logs->second) {
                    (void)observer_id;
                    const auto local = targets.find(target_id);
                    if (local == targets.end()) continue;
                    radar |= !local->second.radar_observations.empty();
                    esm |= !local->second.esm_observations.empty();
                    echo |= !local->second.active_sonar_observations.empty();
                    visual |= !local->second.visual_observations.empty();
                    for (const auto& sample : local->second.sonar_observations)
                        (sample.kind == SonarObservationKind::AcousticIntercept ? intercept : sonar) = true;
                }
            for (const auto& [held, name] : {std::pair{radar, "radar"}, {esm, "ESM"},
                    {sonar, "sonar"}, {echo, "echo"}, {intercept, "intercept"}, {visual, "visual"}})
                if (held) progress.evidence += (progress.evidence.empty() ? "" : ", ") + std::string(name);
            result.push_back(std::move(progress));
        }
        std::sort(result.begin() + static_cast<std::ptrdiff_t>(first), result.end(),
            [](const ContactProgress& a, const ContactProgress& b) {
                return a.track_number < b.track_number;
            });
    }
    return result;
}

// Server-only readout of the current side-owned contact knowledge lineage.
// This is diagnostic presentation only: it does not assess, mutate, or
// share contact knowledge and never reads target truth unless PID is set.
std::vector<std::string> Simulation::contact_lineage_diagnostics() const {
    std::vector<std::string> lines;
    for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) {
        const auto& contacts = side == Side::Blue ? blue_contacts :
            side == Side::Red ? red_contacts : neutral_contacts;
        const auto side_logs = platform_contacts.find(side);
        for (const auto& [target_id, contact] : contacts) {
            std::ostringstream line;
            const std::string initial = contact_designators.format("unknown", contact.track_number);
            line << "[LINEAGE " << player_side_name(side) << "] " << initial;
            if (contact.classified && contact.contact_type != "unknown")
                line << " > " << contact_designators.format(contact.contact_type, contact.track_number);
            switch (contact.affiliation) {
                case ContactAffiliation::Friendly: line << " > FRIENDLY"; break;
                case ContactAffiliation::Neutral: line << " > NEUTRAL"; break;
                case ContactAffiliation::Hostile: line << " > HOSTILE"; break;
                case ContactAffiliation::Unknown: break;
            }
            if (contact.affiliation != ContactAffiliation::Unknown &&
                contact.affiliation_manually_assigned)
                line << "[operator]";
            if (contact.platform_identified) {
                const auto target = std::find_if(entities.begin(), entities.end(),
                    [target_id](const Entity& entity) { return entity.id == target_id; });
                line << " > ";
                if (target != entities.end() && target->name[0] != '\0')
                    line << target->name;
                else
                    line << "IDENTIFIED PLATFORM";
            }

            // Classification provenance is observer-local and records the
            // actual evidence role that supported each knowledge transition.
            if (side_logs != platform_contacts.end()) {
                for (const auto& [observer_id, targets] : side_logs->second) {
                    const auto local = targets.find(target_id);
                    if (local == targets.end()) continue;
                    if (!local->second.classification_history.empty()) {
                        for (const auto& transition : local->second.classification_history)
                            line << " | HISTORY[observer#" << observer_id << "]{" << transition << "}";
                    }
                    if (local->second.classified && !local->second.classification_reason.empty())
                        line << " | CLASSIFIED_BY[observer#" << observer_id << "]{"
                             << local->second.classification_reason << "}";
                    if (local->second.platform_identified)
                        line << " | IDENTIFIED_BY[observer#" << observer_id << "]{"
                             << local->second.identification_reason << "}";
                }
            }

            // Show all recorded observation families separately from the
            // evidence that actually supported classification.
            std::vector<std::string> sources;
            if (side_logs != platform_contacts.end()) {
                for (const auto& [observer_id, targets] : side_logs->second) {
                    const auto local = targets.find(target_id);
                    if (local == targets.end()) continue;
                    for (const auto& sample : local->second.radar_observations)
                        sources.push_back("RADAR#" + std::to_string(sample.sensor_id) +
                                          "@" + std::to_string(observer_id));
                    for (const auto& sample : local->second.esm_observations)
                        sources.push_back("ESM#" + std::to_string(sample.receiver_sensor_id) +
                                          "@" + std::to_string(observer_id));
                    for (const auto& sample : local->second.sonar_observations)
                        sources.push_back((sample.kind == SonarObservationKind::AcousticIntercept
                                              ? "INTERCEPT#" : "SONAR-P#") + std::to_string(sample.sensor_id) +
                                          "@" + std::to_string(observer_id));
                    for (const auto& sample : local->second.active_sonar_observations)
                        sources.push_back("SONAR-A#" + std::to_string(sample.sensor_id) +
                                          "@" + std::to_string(observer_id));
                    for (const auto& sample : local->second.visual_observations)
                        sources.push_back("VISUAL#" + std::to_string(sample.sensor_id) +
                                          "@" + std::to_string(observer_id));
                }
            }
            line << " | EVIDENCE{";
            if (sources.empty()) line << "none";
            else {
                const size_t shown = std::min<size_t>(sources.size(), 8);
                for (size_t i = 0; i < shown; ++i) {
                    if (i) line << ",";
                    line << sources[i];
                }
                if (sources.size() > shown) line << ",+" << (sources.size() - shown);
            }
            line << "}";
            lines.push_back(line.str());
        }
    }
    return lines;
}

void Simulation::queue_side_event(Side side, const std::string& text) {
    if (answer && answer->side == side) answer->hear(text);
    auto& backlog = client_event_history[side];
    // Sensors report so often that they would push out what matters to somebody who
    // comes back later (GR-065).
    const bool routine = player_log::routine(text); // GR-070.
    backlog.push_back({++next_client_event_sequence[side], text, routine});
    size_t& reports = routine_events[side];
    reports += routine;
    const auto drop = [&](auto entry) { reports -= entry->routine; backlog.erase(entry); };
    if (reports > ROUTINE_EVENT_LIMIT) drop(std::find_if(backlog.begin(), backlog.end(), [](const SideEvent& e) { return e.routine; }));
    if (backlog.size() - reports > CLIENT_EVENT_HISTORY_LIMIT) drop(std::find_if(backlog.begin(), backlog.end(), [](const SideEvent& e) { return !e.routine; }));
}

void Simulation::log_event(const char* fmt, ...) {
    char msg[256];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    char full[300];
    std::snprintf(full, sizeof(full), "[T+%06.1fs] %s", sim_time, msg);
    event_log.emplace_back(full);
    last_event_line = full;
    if (answer && std::string_view(msg).rfind("HELM", 0) == 0 &&
        std::string_view(msg).find(std::string("[") + side_str(answer->side) + "]") != std::string_view::npos) answer->hear(msg); // About the unit itself.
    else if (answer && std::string_view(msg).find("REJECTED: ") != std::string_view::npos) answer->refused = true;

    // Only side-owned, non-target-disclosing system messages may be
    // forwarded verbatim. Enemy launches, impacts, seeker identities and
    // authoritative target names stay on the server. Explicitly authored
    // side-safe events carry those observations separately.
    const std::string body(msg);
    const bool safe_own_event =
        body.rfind("DEFENSE DOCTRINE:", 0) == 0 ||
        body.rfind("OFFENSE WRA:", 0) == 0 ||
        body.rfind("EMCON:", 0) == 0 ||
        body.rfind("SYSTEMS:", 0) == 0 ||
        body.rfind("COUNTERMEASURES:", 0) == 0 ||
        body.rfind("GUNFIRE REJECTED:", 0) == 0 ||
        body.rfind("WEAPON RELEASE REJECTED:", 0) == 0 ||
        body.rfind("LAUNCH REJECTED:", 0) == 0;
    if (safe_own_event) {
        for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            const std::string tag = std::string("[") + side_str(side) + "]";
            if (body.find(tag) != std::string::npos) {
                // Rejection diagnostics may mention an authoritative
                // "target #<entity-id>". Replace it with the viewer's
                // side-local designation before forwarding.
                std::string client_line(full);
                const std::string marker = "target #";
                const auto at = client_line.find(marker);
                if (at != std::string::npos) {
                    const size_t first = at + marker.size();
                    size_t end = first;
                    while (end < client_line.size() &&
                           client_line[end] >= '0' && client_line[end] <= '9')
                        ++end;
                    if (end > first) {
                        uint32_t entity_id = 0;
                        try { entity_id = static_cast<uint32_t>(
                            std::stoul(client_line.substr(first, end - first)));
                        } catch (...) { entity_id = 0; }
                        const SideContact* observed = contact_for(side, entity_id);
                        const std::string replacement = observed
                            ? contact_designators.format(observed->contact_type,
                                                         observed->track_number)
                            : "unavailable contact";
                        client_line.replace(at, end - at, replacement);
                    }
                }
                queue_side_event(side, client_line);
            }
        }
    }
}

void Simulation::log_side_sensor_event(Side viewer_side,
                           const std::string& client_message,
                           const std::string& server_message) {
    char client_full[384]{};
    char server_full[512]{};
    std::snprintf(client_full, sizeof(client_full), "[T+%06.1fs] %s",
                  sim_time, client_message.c_str());
    std::snprintf(server_full, sizeof(server_full), "[T+%06.1fs] %s",
                  sim_time, server_message.c_str());
    event_log.emplace_back(server_full);
    last_event_line = server_full;
    if (viewer_side == Side::Blue) blue_client_event_line = client_full;
    else if (viewer_side == Side::Red) red_client_event_line = client_full;
    else neutral_client_event_line = client_full;
    queue_side_event(viewer_side, client_full);
}

void Simulation::tell_damage(const Entity& e, const char* category, const std::string& text) {
    const std::string line = std::string(category) + ": [" + side_str(e.side) + "] " + e.name + ": " + text;
    char own[384]{};
    std::snprintf(own, sizeof(own), "[T+%06.1fs] %s", sim_time, line.c_str());
    queue_side_event(e.side, own);
    log_event("%s", line.c_str());
}

void Simulation::side_weapon_event(Side side, const std::string& text) {
    char line[384]{};
    std::snprintf(line, sizeof(line), "[T+%06.1fs] %s", sim_time, text.c_str());
    queue_side_event(side, line);
}

void Simulation::enter(TickPhase phase) {
    last_tick_phases.push_back(phase);
    if (on_phase) on_phase(phase);
}

void Simulation::tick(double dt_sec) {
    if (!std::isfinite(dt_sec) || dt_sec <= 0.0) return;
    last_tick_phases.clear();
    enter(TickPhase::Clock);
    sim_time += dt_sec;

    // Orders in the order they came. What has to fire does so further down.
    enter(TickPhase::Orders);
    take_orders();
    const std::vector<PendingOrder> planned = std::exchange(planned_actions, {});

    enter(TickPhase::PlatformMovement);
    for (auto& e : entities) if (e.host.catapults || e.host.arresting_gear) mind_flight_deck(e);
    run_air_operations();
    // Intermittent EMCON transmissions occur during the final seconds
    // of each cycle, only while the commanded mode remains intermittent.
    for (auto& ship : entities) {
        if (!ship.alive || ship.is_missile) continue;
        update_damage(ship, dt_sec);
        if (!ship.alive) continue;
        for (auto& sonar : ship.sonars) {
            if (!sonar.active_capable || ship.damage.power_out ||
                sonar.operating_mode == EmconMode::Passive) {
                sonar.active_emitting = false;
                continue;
            }
            if (sonar.operating_mode == EmconMode::Active) {
                sonar.active_emitting = true;
                continue;
            }
            if (sonar.emcon_period_sec <= 0.0 ||
                sonar.emcon_duration_sec <= 0.0) {
                sonar.active_emitting = false;
                continue;
            }
            sonar.emcon_elapsed_sec += dt_sec;
            const double sonar_phase = std::fmod(
                sonar.emcon_elapsed_sec, sonar.emcon_period_sec);
            sonar.active_emitting = sonar_phase >=
                std::max(0.0, sonar.emcon_period_sec - sonar.emcon_duration_sec);
        }
        if (ship.radar_damaged) {
            ship.radar_active = false;
            for (auto& radar : ship.radars) radar.active_emitting = false;
            continue;
        }
        if (ship.emcon_mode == EmconMode::Intermittent &&
            ship.emcon_period_sec > 0.0 && ship.emcon_duration_sec > 0.0) {
            ship.emcon_elapsed_sec += dt_sec;
            const double phase = std::fmod(ship.emcon_elapsed_sec, ship.emcon_period_sec);
            ship.radar_active = phase >=
                std::max(0.0, ship.emcon_period_sec - ship.emcon_duration_sec);
        } else {
            ship.radar_active = ship.emcon_mode == EmconMode::Active;
        }
        for (auto& radar : ship.radars) {
            if (!radar.mode_overridden) {
                radar.active_emitting = ship.radar_active;
            } else if (radar.operating_mode == EmconMode::Passive) {
                radar.active_emitting = false;
            } else if (radar.operating_mode == EmconMode::Active) {
                radar.active_emitting = true;
            } else if (radar.emcon_period_sec > 0.0 && radar.emcon_duration_sec > 0.0) {
                radar.emcon_elapsed_sec += dt_sec;
                const double phase = std::fmod(radar.emcon_elapsed_sec, radar.emcon_period_sec);
                radar.active_emitting = phase >=
                    std::max(0.0, radar.emcon_period_sec - radar.emcon_duration_sec);
            } else {
                radar.active_emitting = false;
            }
        }
    }

    constexpr double DEG2RAD = 3.14159265358979323846 / 180.0;
    constexpr double RAD2DEG = 180.0 / 3.14159265358979323846;

    for (auto& e : entities) {
        if (!e.alive || e.is_missile) continue;
        if (e.chaff_timer_sec > 0.0) {
            e.chaff_timer_sec = std::max(0.0, e.chaff_timer_sec - dt_sec);
            if (e.chaff_timer_sec == 0.0) {
                log_event("COUNTERMEASURES: [%s] %s chaff bloom dissipated",
                          side_str(e.side), e.name);
            }
        }
        for (auto& item : e.weapon_inventory) {
            item.cooldown_sec = std::max(0.0, item.cooldown_sec - dt_sec);
            if (item.catalogue_id == e.gun_catalogue_id) e.gun_cooldown_sec = item.cooldown_sec; // Display: the longest-ranged gun.
        }
        e.sam_cooldown_sec = std::max(0.0, e.sam_cooldown_sec - dt_sec);
        if (e.salvo_cooldown_sec > 0.0) {
            e.salvo_cooldown_sec = std::max(0.0, e.salvo_cooldown_sec - dt_sec);
        }
    }

    // Move all existing platforms before taking observations at sim_time.
    for (auto& e : entities) {
        if (!e.alive || e.is_missile) continue;
        // Transitional boundary: ordinary platform movement executes in SI
        // while the existing flat-map state and packet fields remain legacy.
        mind_unmanned(e);
        follow_route(e, dt_sec);
        follow_ram(e);
        follow_others(e);
        hold_joined(e, dt_sec);
        get_underway(e);
        keep_lookout(e);
        if (e.handles_as_ship()) { handle_ship(e, dt_sec); pound(e, dt_sec); }
        else if (e.flight.fitted()) handle_aircraft(e, dt_sec);
        if (!e.alive) continue;
        const double from_x = e.x_nm, from_y = e.y_nm;
        const double made_good = e.speed_kts * (e.steers_evasively() ? game_ship_handling::EVASIVE_ADVANCE : 1.0);
        const auto next = units::advance_planar(
            {units::nm_to_m(e.x_nm), units::nm_to_m(e.y_nm)},
            units::degrees_to_rad(e.course_made_good_deg()),
            units::knots_to_mps(made_good), dt_sec);
        e.x_nm = units::m_to_nm(next.x_m);
        e.y_nm = units::m_to_nm(next.y_m);
        meet_shore(e, from_x, from_y);
        mind_sea_floor(e);
        if (e.flight.fitted() && e.vertical_limits.controllable && e.vertical.domain == OperatingDomain::Air) fly_over_ground(e, dt_sec);
        else game_vertical_motion::advance(e.vertical, e.vertical_limits,
            units::knots_to_mps(e.blowing ? game_vertical_motion::blow_speed_kts(e.speed_kts) : e.speed_kts), dt_sec,
            e.blowing || e.crash_diving);
        if (e.crash_diving && e.vertical.depth_m >= game_vertical_motion::CRASH_DIVE_DEPTH_M) e.crash_diving = false;
        run_battery(e, dt_sec);
        if (e.blowing) {
            e.make_launch_noise(6, sim_time); // Loud.
            if (e.vertical.domain == OperatingDomain::Surface) e.blowing = false;
        }
        e.vertical.mast_exposed_sec = e.vertical.em_mast_deployed || e.vertical.snorkel_deployed
            ? e.vertical.mast_exposed_sec + dt_sec : 0.0;
        e.acoustic_cavitating = e.vertical.domain != OperatingDomain::Air && (e.labouring || (!e.waterjet &&
            game_acoustic_layer::cavitates(game_sensor_detection::acoustic_noise_rank(e.passive_acoustic_noise_class),
                e.speed_kts, e.vertical.depth_m)));
    }

    recover_aircraft();
    check_collisions();

    enter(TickPhase::PlannedActions);
    for (const auto& order : planned) {
        listen(order);
        apply_planned_actions(order.side, order.command);
        conclude(order);
    }

    // GR-014: complete sensor observations, platform knowledge, and side
    // knowledge before any reaction or combat processing.
    enter(TickPhase::DetectionAndContacts);
    evaluate_sensors();

    enter(TickPhase::ReactionActions);
    const auto initial_count = entities.size();
    for (size_t i = 0; i < initial_count; ++i) {
        auto& e = entities[i];
        if (e.alive && !e.is_missile) {
            answer_attack(e);
            evaluate_defense_doctrine(e);
            evaluate_offense_doctrine(e);
        }
    }

    summarize_gunfire(); // GR-073.

    enter(TickPhase::WeaponResolution);
    for (size_t i = 0; i < initial_count; ++i) defend_close_in(entities[i]);
    std::vector<Entity> released;
    for (auto& e : entities) {
        if (!e.alive || !e.is_missile) continue;

        if (e.munition.kind != Munition::AntiShip) { // GR-017
            if (e.munition.kind == Munition::Sam) update_sam(e, dt_sec);
            else if (e.munition.kind == Munition::Torpedo) update_torpedo(e, dt_sec);
            else if (auto payload = update_asw_flight(e, dt_sec)) released.push_back(std::move(*payload));
            continue;
        }

        if (e.missile_guidance != MissileGuidance::Direct) steer_seeker_missile(e, dt_sec);
        else steer_by_command(e, dt_sec);
        if (!e.alive) continue;
        Entity* tgt = e.missile_guidance == MissileGuidance::Direct ||
            e.missile_guidance == MissileGuidance::Terminal ? find_by_id(e.target_id) : nullptr;
        mind_popup(e, tgt);
        if (tgt && tgt->alive) {
            double dx = tgt->x_nm - e.x_nm;
            double dy = tgt->y_nm - e.y_nm;
            double dist = std::hypot(dx, dy);

            // A fast missile must not step across the impact radius.
            if (dist < std::max(0.25, e.speed_kts * dt_sec / 3600.0) && !missile_hits(e, *tgt)) {
                fly_past(e, *tgt);
                if (!e.alive) continue;
                tgt = nullptr;
            } else if (dist < std::max(0.25, e.speed_kts * dt_sec / 3600.0)) {
                // Own missile telemetry can confirm impact, but does not
                // reveal the enemy's true name or internal damage state.
                const SideContact* target_contact = contact_for(e.side, tgt->id);
                const std::string designation = target_contact
                    ? contact_designators.format(target_contact->contact_type,
                                                 target_contact->track_number)
                    : "CONTACT-UNKNOWN";
                char impact_report[384]{};
                std::snprintf(impact_report, sizeof(impact_report),
                              "[T+%06.1fs] WEAPON IMPACT: [%s] Missile struck %s (damage unconfirmed)",
                              sim_time, side_str(e.side), designation.c_str());
                queue_side_event(e.side, impact_report);
                e.alive = false;
                apply_hull_damage(*tgt, e.missile_damage_dp, e.name, impact_source(e, *tgt));
                continue;
            }
        }

        double dist_nm = e.speed_kts * (dt_sec / 3600.0);
        e.x_nm += std::sin(e.heading_deg * DEG2RAD) * dist_nm;
        e.y_nm += std::cos(e.heading_deg * DEG2RAD) * dist_nm;
        game_vertical_motion::advance_missile(e.vertical, units::knots_to_mps(e.speed_kts), dt_sec,
            tgt && e.speed_kts > 0.0
                ? std::hypot(tgt->x_nm - e.x_nm, tgt->y_nm - e.y_nm) / e.speed_kts * 3600.0 : -1.0);

        if (e.is_missile) {
            e.missile_distance_travelled_nm += dist_nm;
            const Entity* seeker_target = find_by_id(e.target_id);
            if (e.missile_guidance != MissileGuidance::Direct) {
                e.update_missile_seeker_emission(game_missile_guidance::activation_distance(
                    e.missile_launch, e.x_nm, e.y_nm, e.missile_distance_travelled_nm,
                    e.missile_enable_distance_nm));
            } else if (seeker_target && seeker_target->alive) {
                const double target_range_nm = std::hypot(
                    seeker_target->x_nm - e.x_nm, seeker_target->y_nm - e.y_nm);
                e.update_missile_seeker_emission(target_range_nm);
            } else {
                e.update_missile_seeker_emission(
                    std::numeric_limits<double>::infinity());
            }
            e.fuel_remaining_nm -= dist_nm;
            if (e.fuel_remaining_nm <= 0.0) {
                log_event("MISSILE SPLASH: #%u %s ran out of fuel", e.id, e.name);
                e.alive = false;
            }
        }
    }

    for (auto& torpedo : released) entities.push_back(std::move(torpedo));

    // Publication remains in the server loop after tick returns. Timers
    // are aged once in the platform phase; newly initiated effects are
    // not aged before their own application. Individual activity timing
    // and mechanics remain with their existing roadmap issues.
}

void Simulation::print_debug_telemetry() const {
    std::printf("\n--- ENGINE TELEMETRY [T+%.1fs] ---\n", sim_time);
     for (const auto& e : entities) {
        if (!e.alive) continue;
        std::printf("  #%u [%-4s] %-26s Pos:(%6.2f,%6.2f) HDG:%03.0f SPD:%5.1f DP:%d/%d Radar:%s Def:%s WRA:%s\n",
                    e.id, side_str(e.side), e.name, e.x_nm, e.y_nm,
                    e.heading_deg, e.speed_kts, e.dp, e.max_dp,
                    e.has_current_radar_emission() ? "ON " : "OFF",
                    posture_str(e.doctrine.self_defense()),
                    game_doctrine::text(DoctrineField::WeaponsSurface, e.doctrine[DoctrineField::WeaponsSurface]).c_str());
    }
    std::fflush(stdout);
}
