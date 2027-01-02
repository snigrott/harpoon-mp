// Contacts. What each side knows: fused reports, tracks, classification and names.
// Part of class Simulation (sim_core.hpp).
#include "../geo.hpp"
#include "sim_core.hpp"
#include "doctrine/assess.hpp"

std::string Simulation::reported_name(Side side, uint32_t id) const {
    const SideContact* contact = contact_for(side, id);
    return contact ? name_known(*contact) : "an unseen target";
}

// "SKUNK-001", and "Petrov (SKUNK-001)" once it is identified: the map shows the name alone, older messages the number.
std::string Simulation::name_known(const SideContact& contact) const {
    const std::string number = contact_designators.format(contact.contact_type, contact.track_number);
    const Entity* target = contact.platform_identified ? find_by_id(contact.target_id) : nullptr;
    return target ? std::string(target->name) + " (" + number + ")" : number;
}

// Block 3B: prepare side-owned reports and fused measurements globally.
Simulation::SideKnowledgePhase Simulation::prepare_side_knowledge(const DetectionEvidencePhase& reports) const {
    SideKnowledgePhase result;
    for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
        const auto& contacts = side == Side::Blue ? blue_contacts :
            side == Side::Red ? red_contacts : neutral_contacts;
        const auto logs = platform_contacts.find(side);
        const PlatformEvidenceLogs empty;
        result.emplace(side, game_side_knowledge::prepare(
            reports.at(side), logs == platform_contacts.end() ? empty : logs->second,
            contacts, entities, sim_time, CONTACT_DROP_SEC));
    }
    return result;
}

// Block 3C: delegate each side to the isolated track manager.
void Simulation::process_side_contacts(const SideKnowledgePhase& reports) {
    for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
        auto& contacts = side == Side::Blue ? blue_contacts :
            side == Side::Red ? red_contacts : neutral_contacts;
        auto& number = side == Side::Blue ? next_blue_contact_number :
            side == Side::Red ? next_red_contact_number : next_neutral_contact_number;
        game_track_management::process(side, side_str(side), contacts, reports.at(side),
            entities, sim_time, CONTACT_DROP_SEC, number, contact_designators,
            [this](Side viewer, const char* client, const char* server) {
                log_side_sensor_event(viewer, client, server);
            },
            [this]() { return allocate_public_handle(); },
            [this](ContactKind kind, double range_nm, double axis_deg, uint32_t observer, uint32_t second) { // The older combat system decides.
                const Entity *a = find_by_id(observer), *b = find_by_id(second);
                const int generation = std::min(a ? a->combat_generation : 4, b ? b->combat_generation : 4);
                const auto& by = kind == ContactKind::PassiveFix ? tracking.passive : tracking.active;
                return game_track_management::Settling{by.seconds(range_nm, generation), {by.start_share * range_nm, 0.5 * by.start_share * range_nm, axis_deg}};
            },
            [this](uint32_t a, uint32_t b) { return bearings_linked(a, b); });
    }
}

void Simulation::trace_contact_reports(const SideKnowledgePhase& shared) {
    if (!trace_contact_pipeline) return;
    for (const auto& [side, reports] : shared) {
        for (const auto& p : reports.targets) {
            auto& count = contact_trace_counts[side][p.input->target->id];
            const auto& fresh = p.input->fresh;
            count.radar += fresh.radar.size();
            count.esm += fresh.esm.size();
            count.sonar += fresh.passive_sonar.size();
            count.active_sonar += fresh.active_sonar.size();
            count.esm_eligible = p.esm.eligible_observation_count;
            count.esm_fused = p.esm.count;
            count.radar_esm_candidates += p.radar_esm.candidates;
            count.radar_esm_matched += p.radar_esm.matched;
        }
    }
    if (sim_time < next_contact_trace_sec) return;
    next_contact_trace_sec = sim_time + 15.0;
    size_t emitted = 0;
    for (const auto& [side, targets] : contact_trace_counts) {
        const auto logs = platform_contacts.find(side);
        for (const auto& [target, count] : targets) {
            if (emitted >= 96) break; // Keep diagnostic volume bounded.
            size_t records = 0;
            if (logs != platform_contacts.end())
                for (const auto& [observer, custody] : logs->second) {
                    (void)observer;
                    records += custody.count(target);
                }
            const auto* track = contact_for(side, target);
            const double radar_track_age = track &&
                track->kind == ContactKind::ActiveRadar &&
                track->radar_track_started_sec >= 0.0
                ? std::max(0.0, sim_time - track->radar_track_started_sec) : -1.0;
            const size_t radar_track_sources = track
                ? track->radar_sensor_tracks.size() : 0;
            log_event("CONTACT TRACE [%s] target #%u fresh15s radar=%zu esm=%zu sonar=%zu active=%zu custody=%zu fusion ESM=%zu/%zu radar_esm=%zu/%zu track=%d quality=%d radar_age=%.1fs radar_sources=%zu",
                side_str(side), target, count.radar, count.esm,
                count.sonar, count.active_sonar, records,
                count.esm_fused, count.esm_eligible,
                count.radar_esm_matched, count.radar_esm_candidates,
                track ? static_cast<int>(track->kind) : 0,
                track ? static_cast<int>(track->fcs_quality) : 0,
                radar_track_age, radar_track_sources);
            ++emitted;
        }
    }
    contact_trace_counts.clear();
}

// GR-005: the MIL-STD-2525 symbol of a unit, no more exact than its viewer has a right to know.
std::string Simulation::known_symbol(const Entity& e, bool friendly, const SideContact* contact, const std::string& domain) const {
    namespace symbol = game_map_symbol;
    using Sound = game_auto_classification::Memory::Sound;
    if (friendly && e.is_missile) {
        if (e.munition.kind == Munition::Torpedo) return symbol::TORPEDO;
        const Entity* launcher = find_by_id(e.missile_launcher_id);
        return symbol::missile(!launcher ? 0 : launcher->vertical.domain == OperatingDomain::Air ? 1 : launcher->is_submarine ? 3 : 2,
            e.munition.kind == Munition::Sam ? 1 : e.munition.kind == Munition::AswCarrier ? 3 : 2);
    }
    if (domain == "torpedo") return symbol::TORPEDO;
    if (game_auto_classification::is_missile(domain)) return game_auto_classification::is_vampire(domain) ? symbol::missile(0, 2) : symbol::MISSILE;
    if (friendly || (contact && contact->platform_identified)) return e.map_symbol;
    if (!contact) return {};
    const auto& known = contact->automatic;
    if (domain == "subsurface" || domain == "submarine")
        return known.sound == Sound::Nuclear ? symbol::NUCLEAR_SUBMARINE : known.sound == Sound::Diesel ? symbol::DIESEL_SUBMARINE
            : known.sound == Sound::Submarine ? symbol::SUBMARINE : symbol::POSSIBLE_CONTACT;
    if (domain == "air" && known.fixed_wing) return symbol::FIXED_WING;
    if (domain == "surface" && (known.attacked_us || known.firing_seen_sec >= 0.0)) return symbol::COMBATANT;
    return {};
}

// Attach Block 3B knowledge and announce each new classification once to
// the owning side. Withdrawal to UNKNOWN is not announced.
void Simulation::apply_side_knowledge(Side side, const game_side_knowledge::Assessments& knowledge,
                          std::map<uint32_t, SideContact>& contacts) {
    std::map<uint32_t, std::string> previous;
    std::set<uint32_t> identified;
    for (const auto& [id, contact] : contacts)
        if (contact.platform_identified) identified.insert(id);
    for (const auto& [id, contact] : contacts)
        previous.emplace(id, contact.classified ? contact.contact_type : "unknown");
    game_side_knowledge::apply(knowledge, contacts);
    std::vector<game_auto_classification::OwnUnit> own, own_missiles;
    for (const auto& e : entities)
        if (e.alive && e.side == side && (!e.is_missile || e.munition.kind == Munition::AntiShip))
            if (const auto each_sec = geo::along(e.course_made_good_deg(), e.speed_kts / 3600.0); true)
                (e.is_missile ? own_missiles : own).push_back({e.lon, e.lat, each_sec.east, each_sec.north, e.shelled_sec});
    for (auto& [id, contact] : contacts)
        if (contact.platform_identified && !contact.automatic.known_unarmed) {
            const Entity* ship = find_by_id(id);
            contact.automatic.known_unarmed = ship && ship->weapon_inventory.empty();
        }
    look_for_airliners(side, contacts); // GR-099.
    const auto acts = game_auto_classification::assess(contacts, platform_contacts[side], own, own_missiles, sim_time);
    for (const auto& [id, contact] : contacts) {
        if (!contact.classified || contact.contact_type == previous.at(id)) continue;
        // The ESM acquisition event already reports an unidentified emitter.
        if (contact.contact_type == "emitter") continue;
        const std::string client_msg = std::string("CLASSIFIED [") + side_str(side) + "]: " +
            contact_designators.format(contact.contact_type, contact.track_number) +
            (game_auto_classification::is_missile(contact.contact_type) ? " (" + contact.automatic.reason + ")" : "");
        const Entity* truth = find_by_id(id);
        const std::string server_msg = client_msg + " [ENTITY #" + std::to_string(id) +
            " TRUE: " + (truth ? truth->name : "UNKNOWN") + "]";
        log_side_sensor_event(side, client_msg.c_str(), server_msg.c_str());
    }
    for (const auto& act : acts) {
        const auto& contact = contacts.at(act.target_id);
        const std::string message = std::string("AFFILIATION [") + side_str(side) + "]: " +
            name_known(contact) + " assessed HOSTILE (" + act.reason + ")";
        log_side_sensor_event(side, message.c_str(), (message + " [ENTITY #" + std::to_string(act.target_id) + "]").c_str());
    }
    // GR-029: whoever recognizes a ship also knows whose it is. An attack counts
    // for more than that: hostility is between this side and that ship.
    auto& remembered = attackers[side];
    const auto views = relations.find(side);
    for (auto& [id, contact] : contacts) {
        const Entity* target = find_by_id(id);
        if (!contact.platform_identified || !target) continue;
        if (contact.affiliation_manually_assigned) { // The player knows better.
            contact.automatic.identity_assessed = true;
            if (contact.affiliation != ContactAffiliation::Hostile) remembered.erase(id);
            continue;
        }
        if (contact.automatic.attacked_us && !contact.automatic.known_unarmed) remembered.insert(id);
        if (contact.automatic.identity_assessed) continue;
        contact.automatic.identity_assessed = true;
        ContactAffiliation label = contact.affiliation;
        if (views != relations.end())
            if (const auto view = views->second.find(target->side); view != views->second.end()) label = view->second;
        const bool attacker = remembered.count(id) != 0;
        if (attacker) label = ContactAffiliation::Hostile;
        if (contact.affiliation == label) continue;
        contact.affiliation = label;
        const std::string message = std::string("AFFILIATION [") + side_str(side) + "]: " +
            name_known(contact) + " assessed " +
            (label == ContactAffiliation::Hostile ? "HOSTILE" : label == ContactAffiliation::Neutral ? "NEUTRAL" : "FRIENDLY") +
            (attacker ? " (attacked us before)" : " (identified)");
        log_side_sensor_event(side, message.c_str(), (message + " [ENTITY #" + std::to_string(id) + "]").c_str());
    }
    for (const auto& [id, contact] : contacts) {
        const Entity* target = find_by_id(id);
        if (!contact.platform_identified || identified.count(id) || !target) continue;
        const std::string message = std::string("IDENTIFIED [") + side_str(side) + "]: " +
            contact_designators.format(contact.contact_type, contact.track_number) +
            " is " + target->name + (target->class_name[0] && std::strcmp(target->class_name, target->name) != 0 ? std::string(" (") + target->class_name + ")" : std::string{});
        log_side_sensor_event(side, message.c_str(),
            (message + " [ENTITY #" + std::to_string(id) + "]").c_str());
    }
}

// Which own unit a weapon contact threatens, and when it arrives. Uses only
// the side's track and its own units.
void Simulation::describe_threat(Side side, const SideContact& contact, TrackState& t) const {
    namespace classify = game_auto_classification;
    const bool missile = classify::is_missile(contact.contact_type);
    if (!missile && contact.contact_type != "torpedo") return;
    const bool vampire = classify::is_vampire(contact.contact_type);
    const bool plotted = is_positional(contact.kind);
    const auto& memory = contact.automatic;
    const bool closing = !missile || vampire || (memory.closing_since_sec >= 0.0 &&
        sim_time - memory.closing_since_sec >= classify::CLOSING_HOLD_SEC);
    double nearest_miss = std::numeric_limits<double>::infinity();
    double nearest_nm = std::numeric_limits<double>::infinity();
    uint32_t in_range_of = 0;
    for (const auto& unit : entities) {
        if (!unit.alive || unit.is_missile || unit.side != side) continue;
        if (!plotted) {
            // A seeker on a steady bearing is coming at whoever hears it.
            if (vampire && unit.id == memory.seeker_observer) {
                t.inbound = InboundThreat::Inbound;
                t.weapon_target_id = unit.id;
            }
            continue;
        }
        const auto [x, y] = geo::offset(unit, geo::estimated(contact));
        const double range = std::hypot(x, y);
        if (missile && range < nearest_nm && std::any_of(unit.weapon_inventory.begin(), unit.weapon_inventory.end(),
                [&](const WeaponInventoryItem& w) { return w.surface_to_air && w.quantity > 0 && range <= air_launch_limit_nm(unit, w, contact); })) {
            nearest_nm = range;
            in_range_of = unit.id;
        }
        if (!closing || !contact.motion_known) continue;
        const auto each_sec = geo::along(unit.course_made_good_deg(), unit.speed_kts / 3600.0);
        const classify::OwnUnit own{unit.lon, unit.lat, each_sec.east, each_sec.north};
        if (!classify::on_collision_course(contact, own)) continue;
        const double vx = contact.velocity_x - own.vx_nm_sec, vy = contact.velocity_y - own.vy_nm_sec;
        const double seconds = -(x * vx + y * vy) / (vx * vx + vy * vy);
        const double miss = std::hypot(x + vx * seconds, y + vy * seconds);
        if (miss >= nearest_miss) continue;
        nearest_miss = miss;
        t.inbound = InboundThreat::Inbound;
        t.weapon_target_id = unit.id;
        t.missile_estimated_impact_sec = static_cast<float>(seconds);
    }
    // A course from passive fixes is too rough to call off the warning.
    if (vampire && plotted && (!contact.motion_known || contact.passive_bias_nm > 0.0) && t.inbound == InboundThreat::None) t.inbound = InboundThreat::Inbound;
    if (t.inbound == InboundThreat::None && in_range_of) {
        t.inbound = InboundThreat::InWeaponRange;
        t.weapon_target_id = in_range_of;
    }
}

SideContact* Simulation::contact_for_handle(Side viewer_side, uint64_t public_handle) {
    if (public_handle == 0) return nullptr;
    for (auto& [entity_id, contact] : contacts_of(viewer_side)) {
        (void)entity_id;
        if (contact.public_handle == public_handle) return &contact;
    }
    return nullptr;
}

// GR-079: who knows that something has been destroyed. Whoever does not keeps the contact,
// which ages like any other that is no longer seen (GR-078).
void Simulation::settle_losses() {
    for (Entity& e : entities) {
        if (e.alive || e.loss_settled) continue;
        e.loss_settled = true;
        record_survivors(e);
        for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            const bool own = e.side == side;
            const auto known = own ? contacts_of(side).end() : contacts_of(side).find(e.id);
            SideContact* contact = known == contacts_of(side).end() ? nullptr : &known->second;
            if (!own && !contact) continue;
            if (e.is_missile || (!e.land_base && (e.flight.fitted() || e.vertical.domain == OperatingDomain::Air))) {
                // Followed to the end, it is seen to be gone, whether or not anybody knew what it was. Nothing marks the place.
                if (contact) contact->ended = !contact_aging::lost(*contact, sim_time);
                continue;
            }
            // A ship has to be watched going down; a base can be photographed any time.
            if (contact && !e.land_base && !in_sight(side, e.id)) continue;
            if (contact)
                side_weapon_event(side, (e.land_base ? "DESTROYED: " : "SUNK: ") + sunk_name(e, *contact) + (e.land_base ? "" : " was seen to go down"));
            mark_sunk(side, e, contact);
        }
        if (!e.is_missile && !e.land_base && !e.flight.fitted() && e.vertical.domain != OperatingDomain::Air) game_sinking::go_down(e, sim_time);
    }
}

std::string Simulation::sunk_name(const Entity& e, const SideContact& contact) const {
    return contact.platform_identified ? std::string(e.name) : contact_designators.format(contact.contact_type, contact.track_number);
}

// contact: as an enemy knows it. None for the unit's own side.
void Simulation::mark_sunk(Side side, const Entity& e, SideContact* contact) {
    SunkMarker marker;
    marker.time_sec = sim_time;
    const std::string label = contact ? sunk_name(e, *contact) : std::string(e.name);
    const std::string domain = contact ? contact->contact_type : e.contact_type;
    marker.id = contact ? contact->public_handle : e.id;
    marker.lon = static_cast<float>(contact ? contact->estimated_lon : e.lon);
    marker.lat = static_cast<float>(contact ? contact->estimated_lat : e.lat);
    marker.affiliation = contact ? contact->affiliation : ContactAffiliation::Friendly;
    marker.domain = e.land_base ? PlatformDomain::Land : !contact && e.is_submarine ? PlatformDomain::Subsurface :
        domain == "subsurface" ? PlatformDomain::Subsurface : domain == "surface" ? PlatformDomain::Surface : PlatformDomain::Unknown;
    std::snprintf(marker.label, sizeof(marker.label), "%s", label.c_str());
    std::snprintf(marker.symbol, sizeof(marker.symbol), "%s", known_symbol(e, !contact, contact, domain).c_str());
    if (contact) contact->ended = true;
    if (auto& markers = sunk[side]; markers.size() < MAX_SUNK_MARKERS) markers.push_back(marker);
}

// GR-080: a hull was heard breaking up. If the side has a contact plotted on that bearing it
// knows whose it was; otherwise it knows only where the noise came from.
void Simulation::learn_of_sinking(const Entity& listener, const Entity& hull, const SonarObservation& heard) {
    auto& contacts = contacts_of(listener.side);
    const auto known = contacts.find(hull.id);
    SideContact* contact = known == contacts.end() ? nullptr : &known->second;
    if (contact && contact->ended) return;
    if (contact && is_positional(contact->kind) && game_sinking::same_place(heard.measured_bearing_deg, heard.bearing_sigma_deg,
            heading_to(listener, contact->estimated_lon, contact->estimated_lat),
            geo::distance(listener, geo::estimated(*contact)), contact->uncertainty_major_nm)) {
        side_weapon_event(listener.side, "SUNK: " + sunk_name(hull, *contact) + " was heard breaking up by " + listener.name);
        mark_sunk(listener.side, hull, contact);
        return;
    }
    char text[160]{};
    std::snprintf(text, sizeof(text), "SONAR: %s hears a hull breaking up, bearing %03d", listener.name,
        static_cast<int>(std::lround(heard.measured_bearing_deg)) % 360);
    side_weapon_event(listener.side, text);
}

Entity* Simulation::resolve_contact_target(Side viewer_side, uint64_t public_handle, bool allow_missiles) {
    SideContact* contact = contact_for_handle(viewer_side, public_handle);
    if (!contact || contact_aging::gone(*contact, sim_time)) return nullptr; // GR-078: what has left the picture is no target.
    Entity* target = find_by_id(contact->target_id);
    // Whether it still exists is only said to a side that knows (GR-079).
    if (!target || contact->ended || (target->is_missile && !allow_missiles) || target->side == viewer_side)
        return nullptr;
    return target;
}

uint64_t Simulation::allocate_public_handle() {
    // 64-bit random handles are independent of entity IDs and contact
    // sequence numbers. The high word must be nonzero, so no 32-bit
    // authoritative Entity.id can ever alias a public handle.
    for (;;) {
        const uint64_t handle = game_random();
        if ((handle >> 32) == 0 || issued_contact_handles.count(handle))
            continue;
        issued_contact_handles.insert(handle);
        return handle;
    }
}

// Diagnostic output uses only observing-side contact knowledge. Never
// include authoritative target position or hidden platform identity.
void Simulation::log_contact_solution_rejection(const char* action, Side viewer_side,
                                    uint32_t target_id) {
    const SideContact* contact = contact_for(viewer_side, target_id);
    if (!contact) {
        log_event("%s: [%s] No positional track on target #%u | Solution=NONE FCS=NONE ESM_LOBs=0 SolutionAge=UNKNOWN",
                  action, side_str(viewer_side), target_id);
        return;
    }
    const char* solution = contact->kind == ContactKind::ActiveRadar ? "RADAR" :
                           (contact->kind == ContactKind::PassiveFix || contact->kind == ContactKind::SonarFix) ? "PASSIVE_FIX" :
                           contact->kind == ContactKind::EsmLob ? "ESM_LOB" : "NONE";
    const char* quality = contact->fcs_quality == FireControlQuality::FireControl ? "FIRE_CONTROL" :
                          contact->fcs_quality == FireControlQuality::Positional ? "POSITIONAL" :
                          contact->fcs_quality == FireControlQuality::BearingOnly ? "BEARING_ONLY" : "NONE";
    log_event("%s: [%s] No positional track on target #%u | Solution=%s FCS=%s ESM_LOBs=%u SolutionAge=%.1fs EvidenceAge=%.1fs TrackAge=%.1fs",
              action, side_str(viewer_side), target_id, solution, quality,
              static_cast<unsigned>(contact->esm_live_bearing_count),
              std::max(0.0, sim_time - contact->last_update_sec),
              std::max(0.0, sim_time - contact->last_evidence_sec),
              std::max(0.0, sim_time - contact->created_sec));
}

FireControlQuality Simulation::side_fcs_quality(Side viewer_side, const Entity& target) const {
    const SideContact* contact = contact_for(viewer_side, target.id);
    return contact && !contact_aging::gone(*contact, sim_time) ? contact->fcs_quality : FireControlQuality::None;
}

double Simulation::contact_range_nm(Side viewer_side, const Entity& observer, const Entity& target) const {
    const SideContact* contact = contact_for(viewer_side, target.id);
    if (!contact) return std::numeric_limits<double>::infinity();
    return geo::distance(observer, geo::estimated(*contact));
}
