// Unmanned vehicles. Drones: control links, jamming, and what they record (GR-043).
// Part of class Simulation (sim_core.hpp).
#include "sim_core.hpp"

// GR-043. Whether a jammer of another side drowns what `receiver` should hear from `sender_nm` away.
bool Simulation::link_drowned(const Entity& receiver, double sender_nm) const {
    return std::any_of(entities.begin(), entities.end(), [&](const Entity& jammer) {
        return jamming(jammer) && jammer.side != receiver.side &&
            game_unmanned::drowned(distance(jammer, receiver), sender_nm, jammer.link_jammer.reach_ratio) &&
            distance(jammer, receiver) <= evaluate_detection_environment(jammer, receiver).horizon_nm;
    });
}

bool Simulation::jamming(const Entity& e) const {
    return e.link_jammer.fitted && e.link_jammer.on && e.alive && !e.damage.power_out && !e.damage.abandoned() && !e.submerged();
}

bool Simulation::navigation_jammed(const Entity& e) const {
    return std::any_of(entities.begin(), entities.end(), [&](const Entity& jammer) {
        return jamming(jammer) && jammer.side != e.side && distance(jammer, e) <= jammer.link_jammer.navigation_nm &&
            distance(jammer, e) <= evaluate_detection_environment(jammer, e).horizon_nm;
    });
}

Simulation::LinkCheck Simulation::check_link(const Entity& e) const {
    using game_unmanned::Link;
    const auto& u = e.unmanned;
    LinkCheck result;
    const Entity* controller = nullptr;
    double range = 0.0;
    if (!u.shore) {
        const auto found = std::find_if(entities.begin(), entities.end(), [&](const Entity& o) { return o.id == u.controller_id; });
        if (found == entities.end() || !found->alive || found->damage.power_out || found->damage.abandoned()) return result;
        controller = &*found;
        range = distance(*controller, e);
    }
    const bool radio = e.radio_up() && (!controller || controller->radio_up()) &&
        (!e.submerged() || (e.vertical.mast_exposed_sec >= game_unmanned::MAST_UP_SEC && sim_time >= u.radio_from_sec));
    if (radio && controller && range <= u.range_nm && range <= evaluate_detection_environment(*controller, e).horizon_nm) {
        // Orders are drowned at the vehicle, reports at the ship.
        result.jammed = link_drowned(e, range) || link_drowned(*controller, range);
        if (!result.jammed) { result.via = Link::LineOfSight; return result; }
    }
    if (radio && u.satellite) {
        const auto limit = satellite_links.find(e.side);
        const auto in_use = std::count_if(entities.begin(), entities.end(), [&](const Entity& o) {
            return o.id != e.id && o.alive && o.side == e.side && o.unmanned.fitted && o.unmanned.via == Link::Satellite; });
        if (limit == satellite_links.end() || in_use < limit->second) { result.via = Link::Satellite; return result; }
    }
    if (controller && u.acoustic_nm > 0.0 && range <= u.acoustic_nm) result.via = Link::Acoustic;
    return result;
}

// Whether the operator can steer it now. If not, the order waits for the operator.
bool Simulation::steer_unmanned(Entity& e, const CommandPacket& cmd) {
    auto& u = e.unmanned;
    if (u.direct) return true;
    const double course = u.waiting ? u.waiting->target_heading_deg : e.ordered_heading_deg.value_or(e.heading_deg);
    const double speed = u.waiting ? u.waiting->target_speed_kts : e.ordered_speed_kts.value_or(e.speed_kts);
    const double height = u.waiting && u.waiting->set_elevation ? u.waiting->target_elevation_m
        : e.vertical.ordered_elevation_m.value_or(game_vertical_motion::elevation_m(e.vertical));
    const bool turning = (cmd.new_course || e.route.empty()) && std::abs(std::remainder(cmd.target_heading_deg - course, 360.0)) > 0.6;
    const bool climbing = cmd.set_elevation && std::abs(cmd.target_elevation_m - height) > 1.0;
    if (!turning && !climbing && std::abs(cmd.target_speed_kts - speed) <= 0.6) return false;
    for (const auto& other : entities)
        if (other.id != e.id && other.alive && other.unmanned.fitted && !u.shore && other.unmanned.controller_id == u.controller_id &&
            other.unmanned.direct_at_sec >= 0.0) {
            if (!unattended.contains(e.side)) tell_damage(e, "HELM", std::string("the operator is busy taking over ") + other.name);
            return false;
        }
    for (auto& other : entities)
        if (other.id != e.id && other.unmanned.fitted && !u.shore && other.unmanned.controller_id == u.controller_id && other.unmanned.direct) {
            other.unmanned.direct = false;
            tell_damage(other, "HELM", "now flies by itself");
        }
    CommandPacket order{};
    order.controlled_id = e.id;
    order.target_heading_deg = turning ? cmd.target_heading_deg : static_cast<float>(course);
    order.target_speed_kts = cmd.target_speed_kts;
    order.new_course = turning || (u.waiting && u.waiting->new_course);
    if (climbing || (u.waiting && u.waiting->set_elevation)) {
        order.set_elevation = 1;
        order.target_elevation_m = climbing ? cmd.target_elevation_m : u.waiting->target_elevation_m;
    }
    u.waiting = order;
    if (u.direct_at_sec < 0.0) {
        u.direct_at_sec = sim_time + game_unmanned::TAKE_OVER_SEC;
        tell_damage(e, "HELM", "operator takes over in 3 min");
    }
    return false;
}

void Simulation::steer_vehicle(Entity& e, double course) {
    if (e.steers_gradually()) e.ordered_heading_deg = course; else e.heading_deg = course;
}

void Simulation::come_up(Entity& e) {
    e.vertical.ordered_elevation_m = -game_vertical_motion::PERISCOPE_DEPTH_M;
    if (e.vertical.domain != OperatingDomain::Periscope) return;
    if (e.route.empty()) e.ordered_speed_kts = 0.0;
    if (e.speed_kts <= game_vertical_motion::MAX_MAST_SPEED_KTS) e.vertical.em_mast_deployed = true;
}

// Whether a signal from its controller would reach a submerged vehicle.
const Entity* Simulation::can_call_up(const Entity& e) const {
    if (!e.unmanned.fitted || !e.submerged() || e.unmanned.shore || !(e.unmanned.acoustic_nm > 0.0)) return nullptr;
    for (const auto& o : entities)
        if (o.id == e.unmanned.controller_id)
            return o.alive && !o.damage.power_out && !o.damage.abandoned() && distance(o, e) <= game_unmanned::CALL_NM ? &o : nullptr;
    return nullptr;
}

void Simulation::call_up(Entity& e) {
    const Entity* controller = can_call_up(e);
    if (!controller || e.unmanned.coming_up) {
        tell_damage(e, "HELM", e.unmanned.coming_up ? "is already coming up" : "cannot be called: it must be submerged, within 20 nm of its ship");
        return;
    }
    find_by_id(controller->id)->acoustic_signal_until_sec = sim_time + game_unmanned::CALL_SIGNAL_SEC;
    e.unmanned.coming_up = true;
    e.unmanned.radio_from_sec = sim_time + (damage_die(e, 6) + damage_die(e, 6)) * game_unmanned::TURN_SEC;
    tell_damage(e, "HELM", "called by acoustic signal, answers in 6 to 36 min");
}

// Over the modem a vehicle reports one contact for three minutes, then the next one it holds.
bool Simulation::may_report(const Entity& vehicle, uint32_t target_id) const {
    const auto& u = vehicle.unmanned;
    if (u.via != game_unmanned::Link::Acoustic) return true;
    if (sim_time < u.reported_until_sec) return target_id == u.reported_id;
    return target_id > u.reported_id || sim_time >= u.reported_until_sec + 2.0 * game_unmanned::CHECK_SEC;
}

// Once a vehicle has a link that can carry them, it sends its records. What is fresh
// enough for the plot goes there; all of it is told as text, newest first.
void Simulation::hand_over_records(Entity& e) {
    const auto found = drone_records.find(e.id);
    if (found == drone_records.end()) return;
    auto records = std::move(found->second);
    drone_records.erase(found);
    auto& logs = platform_contacts[e.side];
    std::vector<const PlatformContactRecord*> news;
    for (auto& [target_id, record] : records) {
        game_platform_knowledge::assess(record, contact_designators, entities, sim_time);
        if (sim_time - record.last_evidence_sec <= CONTACT_DROP_SEC) {
            game_sensor_evidence::FreshObservations noted;
            noted.radar = record.radar_observations; noted.passive_sonar = record.sonar_observations;
            noted.active_sonar = record.active_sonar_observations; noted.visual = record.visual_observations;
            noted.esm = record.esm_observations;
            if (record.best_sonar_classification.classification_level > 0) { // Kept apart from the newest sample.
                auto& best = logs[e.id][target_id].best_sonar_classification;
                if (record.best_sonar_classification.classification_level > best.classification_level) best = record.best_sonar_classification;
            }
            game_sensor_evidence::record_target(logs, target_id, noted);
        }
        const SideContact* held = contact_for(e.side, target_id);
        if (!held || (record.platform_identified && !held->platform_identified)) news.push_back(&record);
    }
    std::sort(news.begin(), news.end(), [](const auto* a, const auto* b) { return a->last_evidence_sec > b->last_evidence_sec; });
    const auto minutes = [&](double since) { return std::to_string(std::lround((sim_time - since) / 60.0)); };
    for (size_t i = 0; i < news.size() && i < game_unmanned::MAX_REPORT_LINES; ++i)
        tell_damage(e, "RECORD", describe_record(*news[i]) + ", " + minutes(news[i]->created_sec) + " to " + minutes(news[i]->last_evidence_sec) + " min ago");
    if (news.size() > game_unmanned::MAX_REPORT_LINES)
        tell_damage(e, "RECORD", "and " + std::to_string(news.size() - game_unmanned::MAX_REPORT_LINES) + " older contacts");
}

// Only what the vehicle's own sensors made out: what it was, and where from there.
std::string Simulation::describe_record(const PlatformContactRecord& record) const {
    const Entity* truth = record.platform_identified ? find_by_id(record.target_id) : nullptr;
    std::string text = truth ? truth->name : record.contact_type == "surface" ? "a ship" : record.contact_type == "subsurface" ? "a submarine"
        : record.contact_type == "air" ? "an aircraft" : record.contact_type == "torpedo" ? "a torpedo" : "an unknown contact";
    double newest = -1.0, bearing = 0.0, range = -1.0, x = 0.0, y = 0.0;
    const auto take = [&](double time, double bearing_deg, double range_nm, double from_x, double from_y) {
        if (time < newest || (time == newest && range_nm < 0.0)) return;
        newest = time; bearing = bearing_deg; range = range_nm; x = from_x; y = from_y;
    };
    for (const auto& o : record.esm_observations) {
        take(o.measurement_time_sec >= 0.0 ? o.measurement_time_sec : o.time_sec, o.degrees, -1.0, o.x, o.y);
        if (!truth && o.emitter[0] && text.find(o.emitter.data()) == std::string::npos) text += std::string(" with ") + o.emitter.data();
    }
    const auto sonar = [&](const auto& list) { for (const auto& o : list) if (o.kind != SonarObservationKind::Presence)
        take(o.time_sec, o.measured_bearing_deg, o.kind == SonarObservationKind::BearingRange || o.kind == SonarObservationKind::ActiveEcho ? o.measured_range_nm : -1.0, o.observer_x_nm, o.observer_y_nm); };
    sonar(record.sonar_observations); sonar(record.active_sonar_observations);
    for (const auto& o : record.radar_observations) take(o.time_sec, o.measured_bearing_deg, o.measured_range_nm, o.observer_x_nm, o.observer_y_nm);
    for (const auto& o : record.visual_observations) take(o.time_sec, o.measured_bearing_deg, o.measured_range_nm, o.observer_x_nm, o.observer_y_nm);
    if (newest < 0.0) return text + ", no bearing";
    const double lon_nm = 60.0 * std::cos(map_center_lat * game_esm::rad);
    const auto angle = [](double value, char plus, char minus, int width) {
        const int tenths = static_cast<int>(std::lround(std::abs(value) * 600.0));
        char out[32]; std::snprintf(out, sizeof(out), "%0*d-%04.1f%c", width, tenths / 600, tenths % 600 / 10.0, value < 0.0 ? minus : plus);
        return std::string(out);
    };
    char where[96];
    if (range >= 0.0) std::snprintf(where, sizeof(where), ", last bearing %03.0f at %.1f nm from ", std::fmod(std::round(bearing), 360.0), range);
    else std::snprintf(where, sizeof(where), ", last bearing %03.0f from ", std::fmod(std::round(bearing), 360.0));
    return text + where + angle(map_center_lat + y / 60.0, 'N', 'S', 2) + " " +
        angle(std::remainder(map_center_lon + (std::abs(lon_nm) > 1e-6 ? x / lon_nm : 0.0), 360.0), 'E', 'W', 3);
}

void Simulation::mind_unmanned(Entity& e) {
    auto& u = e.unmanned;
    if (!u.fitted) return;
    if (sim_time >= u.next_check_sec) {
        u.next_check_sec = sim_time + game_unmanned::CHECK_SEC;
        const auto checked = check_link(e);
        const bool link = checked.via != game_unmanned::Link::None;
        if (link && u.link && checked.via != u.via)
            tell_damage(e, "HELM", std::string("now controlled ") + game_unmanned::link_name(checked.via));
        u.via = checked.via; u.jammed = checked.jammed;
        if (link) if (const Entity* controller = find_by_id(u.controller_id)) { u.home_x = controller->x_nm; u.home_y = controller->y_nm; }
        if (u.link && !link) {
            if (u.direct && !e.is_submarine) e.route.clear(); // Losing touch is normal under water.
            u.direct = false; u.direct_at_sec = -1.0; u.waiting.reset();
            tell_damage(e, "HELM", std::string(u.jammed ? "control link jammed" : "control link lost") +
                (!e.route.empty() ? ", goes on along its route" : e.is_submarine ? ", comes up to report in an hour" : ", returning"));
            u.check_in_sec = sim_time + game_unmanned::CHECK_IN_SEC;
        } else if (!u.link && link) tell_damage(e, "HELM", std::string("control link restored, ") + game_unmanned::link_name(checked.via));
        if (link && checked.via != game_unmanned::Link::Acoustic) u.coming_up = false;
        // It reports in when its route ends, or in time after its last contact.
        if (!link && e.is_submarine && !u.coming_up && e.route.empty() && (u.on_route || sim_time >= u.check_in_sec)) {
            u.coming_up = true;
            log_event("HELM: [%s] %s comes up to report", side_str(e.side), e.name); // Its side cannot know yet.
        }
        u.on_route = !e.route.empty();
        u.link = link;
        if (link && checked.via != game_unmanned::Link::Acoustic) hand_over_records(e);
        u.lost = !link && navigation_jammed(e);
    }
    if (u.coming_up) come_up(e);
    if (!u.link) {
        if (u.lost) { // It cannot tell where it is.
            if (sim_time < u.next_wander_sec) return;
            u.next_wander_sec = sim_time + game_unmanned::WANDER_SEC;
            steer_vehicle(e, 30.0 * (damage_die(e, 12) - 1));
            return;
        }
        if (e.route.empty() && !e.is_submarine)
            steer_vehicle(e, std::fmod(std::atan2(u.home_x - e.x_nm, u.home_y - e.y_nm) / game_esm::rad + 360.0, 360.0));
        return;
    }
    if (u.direct_at_sec < 0.0 || sim_time < u.direct_at_sec) return;
    u.direct = true; u.direct_at_sec = -1.0;
    tell_damage(e, "HELM", "under direct control");
    if (const auto order = std::exchange(u.waiting, std::nullopt)) apply_order_state(e.side, *order);
}

// Who controls each vehicle: the unit the scenario names, else the nearest ship.
void Simulation::assign_controllers() {
    std::map<uint32_t, int> minded;
    for (const bool named : {true, false})
        for (auto& e : entities) {
            auto& u = e.unmanned;
            if (!u.fitted || (u.controller_id != 0) != named) continue;
            if (u.shore) {
                if (named) throw std::runtime_error(std::string(e.name) + ": is flown from ashore and takes no controller_id");
                u.direct = true; u.home_x = e.x_nm; u.home_y = e.y_nm;
                continue;
            }
            const Entity* best = nullptr;
            for (const auto& other : entities) {
                if (other.side != e.side || !other.handles_as_ship() || (named && other.id != u.controller_id)) continue;
                if (!named && minded[other.id] >= game_unmanned::MAX_VEHICLES) continue;
                if (!best || distance(e, other) < distance(e, *best)) best = &other;
            }
            if (!best) throw std::runtime_error(std::string(e.name) + ": an unmanned vehicle needs a ship of its side to control it");
            if (++minded[best->id] > game_unmanned::MAX_VEHICLES)
                throw std::runtime_error(std::string(best->name) + ": can control at most four unmanned vehicles");
            u.controller_id = best->id;
            u.direct = minded[best->id] == 1; // The operator starts with the first.
            u.home_x = best->x_nm; u.home_y = best->y_nm;
        }
    for (auto& e : entities) if (e.unmanned.fitted) {
        e.unmanned.via = check_link(e).via;
        if (e.unmanned.via == game_unmanned::Link::None) log_event("WARNING: %s starts without a control link", e.name);
    }
}
