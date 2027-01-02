// Communications (GR-082). Which unit knows of what: by its own sensors, by lamp, by radio or by data link.
// Part of class Simulation (sim_core.hpp). The values are in config/communications.json.
#include "sim_core.hpp"
#include "doctrine/assess.hpp"
#include <set>

namespace {
using game_comms::Link;
// The better way counts, unless its news is much older.
template <class Heard> void learn(Heard& known, Link link, double seen) {
    if (seen > known.seen_sec + 10.0 || (link >= known.link && seen >= known.seen_sec - 10.0)) known = {link, seen};
}
EmconMode radio_of(const Entity& e) { return e.land_base ? EmconMode::Active : static_cast<EmconMode>(e.doctrine[DoctrineField::Radio]); }
}

// It has power and an aerial above the water.
bool Simulation::radio_works(const Entity& e) const {
    return e.alive && !e.is_missile && !e.damage.power_out && !e.damage.radio_disabled && !e.damage.abandoned() && e.radio_up() && (!e.unmanned.fitted || e.unmanned.link);
}

// A submerged boat can hear, but not send, by a wire that floats up from it.
bool Simulation::hears_broadcasts(const Entity& e) const {
    if (e.radio_drowned || e.damage.radio_disabled || e.damage.abandoned()) return false; // GR-124.
    return radio_works(e) || (e.alive && e.submerged() && !e.damage.power_out && e.wire.hears(sim_time, e.speed_kts, e.vertical.depth_m));
}

// Too fast it would tear, and at the surface it is not needed.
void Simulation::tend_wire(Entity& e) {
    if (!e.wire.streamed || (e.submerged() && e.speed_kts <= e.wire.max_speed_kts)) return;
    e.wire.streamed = false;
    if (e.submerged()) tell_damage(e, "HELM", "reeled in the wire antenna: too fast for it");
}

// GR-124: a jammer near by drowns what comes from friends farther off. Only the ratio of the distances counts, as for the links of drones.
void Simulation::find_drowned_radios() {
    std::vector<const Entity*> jammers;
    for (const Entity& e : entities) if (jamming(e)) jammers.push_back(&e);
    for (Entity& e : entities) {
        const bool was = std::exchange(e.radio_drowned, false);
        if (e.is_missile || !e.alive || e.side == Side::Neutral || e.land_base || (jammers.empty() && !was)) continue;
        double nearest = 1.0e9;
        for (const Entity& other : entities)
            if (other.id != e.id && other.side == e.side && radio_works(other) && !other.unmanned.fitted) nearest = std::min(nearest, distance(e, other));
        e.radio_drowned = !e.submerged() && std::any_of(jammers.begin(), jammers.end(), [&](const Entity* jammer) {
            const double away = distance(*jammer, e);
            return jammer->side != e.side && game_unmanned::drowned(away, nearest, jammer->link_jammer.reach_ratio) && away <= evaluate_detection_environment(*jammer, e).horizon_nm; });
        if (e.radio_drowned != was && nearest < 1.0e9) tell_damage(e, "RADIO", e.radio_drowned ? "jammed: hears no reports" : "hears the others again");
    }
}

// GR-124. Nobody can give it orders: it hears nothing, and reads no lamp of somebody who does. The only ship of a side has her captain aboard.
bool Simulation::cut_off(const Entity& unit) const {
    if (unit.side == Side::Neutral || unit.land_base || unit.is_missile || unit.unmanned.fitted || hears_broadcasts(unit)) return false;
    bool others = false;
    for (const Entity& e : entities) {
        if (e.id == unit.id || !e.alive || e.is_missile || e.side != unit.side || e.unmanned.fitted) continue;
        others = true;
        if (e.signal_group == unit.signal_group && unit.signal_group && hears_broadcasts(e)) return false;
    }
    return others;
}

bool Simulation::hold_order(Side side, uint32_t unit_id, const std::variant<CommandPacket, RoutePacket>& order, uint64_t order_id) {
    if (!holds_orders) return false;
    Entity* unit = find_by_id(unit_id);
    if (!unit || !unit->alive || unit->side != side || !cut_off(*unit) || held_orders.size() >= MAX_PENDING_ORDERS) return false;
    held_orders.push_back({side, unit_id, order, order_id});
    side_weapon_event(side, std::string("ORDER WAITS: ") + unit->name + " has no radio contact and gets it when it hears again");
    return true;
}

// In the order in which they were given.
void Simulation::deliver_held_orders() {
    if (held_orders.empty()) return;
    std::vector<HeldOrder> all;
    all.swap(held_orders);
    std::set<uint32_t> told;
    for (auto& order : all) {
        const Entity* unit = find_by_id(order.unit_id);
        if (!unit || !unit->alive) { if (order.order_id) player_orders.finish(order.side, order.order_id, order_log::Status::Refused, "There is no such unit any more"); continue; }
        if (cut_off(*unit)) { held_orders.push_back(order); continue; }
        if (told.insert(unit->id).second) side_weapon_event(order.side, std::string("ORDERS RECEIVED: ") + unit->name + " hears again and has them now");
        if (const auto* command = std::get_if<CommandPacket>(&order.order)) queue_command(order.side, *command, order.order_id);
        else {
            order_route(order.side, std::get<RoutePacket>(order.order));
            if (order.order_id) player_orders.finish(order.side, order.order_id, order_log::Status::Done, {});
        }
    }
    take_orders();
}

// How often it reports by this link. Under attack it does not wait.
double Simulation::report_interval_sec(const Entity& e, Link link) const {
    const bool attacked = e.return_fire_sec >= 0.0 && sim_time - e.return_fire_sec <= comms.attack_reports_sec;
    const bool steady = radio_of(e) == EmconMode::Active || (attacked && e.doctrine[DoctrineField::UrgentReports]);
    return steady ? comms.of(link).active_report_sec : 60.0 * e.doctrine[DoctrineField::RadioInterval];
}

// Units that read each other's lamps, directly or through others, know the same. So do a drone and its ship.
void Simulation::find_signal_groups() {
    std::vector<Entity*> units;
    for (Entity& e : entities) if (e.alive && !e.is_missile && e.side != Side::Neutral) { e.signal_group = e.id; units.push_back(&e); }
    const bool night = sighting.is_night(sim_time, map_center_lat, map_center_lon);
    const double lamp_nm = comms.lamp_kyd(sighting.visibility(night, game_sensor_environment.rain, sim_time), night) * game_visual::NM_PER_KYD;
    const auto join = [&](uint32_t from, uint32_t to) { for (Entity* e : units) if (e->signal_group == from) e->signal_group = to; };
    const auto signals = [](const Entity& e) { return !e.submerged() && !e.damage.abandoned() && !e.unmanned.fitted; };
    for (size_t i = 0; i < units.size(); ++i)
        for (size_t k = i + 1; k < units.size(); ++k) {
            const Entity &a = *units[i], &b = *units[k];
            if (a.side != b.side || a.signal_group == b.signal_group) continue;
            const bool controls = (a.unmanned.fitted && a.unmanned.link && a.unmanned.controller_id == b.id) || (b.unmanned.fitted && b.unmanned.link && b.unmanned.controller_id == a.id);
            if (controls || (signals(a) && signals(b) && distance(a, b) <= lamp_nm)) join(std::max(a.signal_group, b.signal_group), std::min(a.signal_group, b.signal_group));
        }
}

// What each unit sees itself, or is told by those who read its lamp.
void Simulation::notice() {
    for (Entity& e : entities) {
        const auto side = platform_contacts.find(e.side);
        if (!e.signal_group || !e.alive || side == platform_contacts.end()) continue;
        for (const auto& [observer, records] : side->second) {
            const Entity* seer = observer == e.id ? &e : find_by_id(observer);
            if (!seer || seer->side != e.side || seer->signal_group != e.signal_group) continue;
            const Link link = seer == &e || seer->unmanned.fitted ? Link::Own : Link::Voice;
            for (const auto& [target, record] : records) learn(noticed[e.id][target], link, record.last_evidence_sec);
        }
    }
}

// Everybody whose time has come reports what it and those around it have noticed. All others hear it.
void Simulation::exchange_reports() {
    find_signal_groups();
    notice();
    find_drowned_radios();
    for (Entity& sender : entities) {
        tend_wire(sender);
        if (sender.side == Side::Neutral) continue;
        const bool hears = hears_broadcasts(sender);
        if (hears) sender.radio_heard_sec = sim_time; // Listening gives nobody away.
        if (!radio_works(sender)) continue;
        if (hears) sender.data_heard_sec = sim_time;
        const EmconMode mode = radio_of(sender);
        if (mode == EmconMode::Passive) continue;
        const auto due = [&](double last, Link link) {
            return last < 0.0 || sim_time - last + 1e-6 >= report_interval_sec(sender, link);
        };
        const bool voice = due(sender.voice_sent_sec, Link::Voice);
        const bool data = sender.data_link.type > Link::Voice && due(sender.data_sent_sec, sender.data_link.type);
        if (!voice && !data) continue;
        // GR-124: whoever listens can take a bearing. Not of the first word, with which everybody begins.
        if ((voice && sender.voice_sent_sec >= 0.0 && comms.gives_away[static_cast<size_t>(Link::Voice)]) ||
            (data && sender.data_sent_sec >= 0.0 && comms.gives_away[static_cast<size_t>(sender.data_link.type)])) sender.radio_until_sec = sim_time + comms.on_air_sec;
        if (voice) sender.voice_sent_sec = sim_time;
        if (data) sender.data_sent_sec = sim_time;
        auto& net = nets[sender.side];
        const auto post = [&](std::map<uint32_t, NetReport>& reports, uint32_t target, double seen, Link link) {
            auto [entry, fresh] = reports.try_emplace(target);
            NetReport& report = entry->second;
            if (fresh) report.first_sec = sim_time;
            report.seen_sec = std::max(report.seen_sec, seen);
            report.link = link;
        };
        for (const auto& [observer, records] : platform_contacts[sender.side]) {
            const Entity* seer = observer == sender.id ? &sender : find_by_id(observer);
            if (!seer || seer->signal_group != sender.signal_group) continue;
            for (const auto& [target, record] : records) {
                if (sim_time - record.last_evidence_sec > comms.report_covers_sec) continue;
                if (voice) post(net[""], target, record.last_evidence_sec, Link::Voice);
                if (data) post(net[sender.data_link.family], target, record.last_evidence_sec, sender.data_link.type);
            }
        }
    }
    for (const Entity& unit : entities) // The first word of a contact, however it came.
        if (!unit.sonars.empty() && unit.alive && !unit.is_missile && unit.side != Side::Neutral)
            for (const auto& [target, contact] : contacts_of(unit.side))
                if (!cued_sec.contains({unit.id, target}))
                    if (const Link link = heard_of(unit, target).link; link != Link::None && link != Link::Own) cued_sec[{unit.id, target}] = sim_time;
    std::erase_if(cued_sec, [&](const auto& cue) {
        const Entity* unit = find_by_id(cue.first.first);
        return !unit || !contact_for(unit->side, cue.first.second);
    });
    // What the side has given up is no news any more.
    for (auto& [side, net] : nets)
        for (auto& [family, reports] : net) std::erase_if(reports, [&](const auto& entry) { return !contact_for(side, entry.first); });
    for (auto& [id, known] : noticed)
        if (const Entity* unit = find_by_id(id)) std::erase_if(known, [&](const auto& entry) { return !contact_for(unit->side, entry.first); });
}

// By which way, and how late, a unit knows of a contact of its side.
Simulation::Heard Simulation::heard_of(const Entity& unit, uint32_t target_id) const {
    Heard best;
    if (const auto own = noticed.find(unit.id); own != noticed.end())
        if (const auto known = own->second.find(target_id); known != own->second.end()) best = known->second;
    if (const auto net = nets.find(unit.side); net != nets.end())
        for (const std::string& family : {std::string(), unit.data_link.family}) {
            const auto reports = net->second.find(family);
            if (reports == net->second.end()) continue;
            const auto report = reports->second.find(target_id);
            const double heard = family.empty() ? unit.radio_heard_sec : unit.data_heard_sec;
            if (report == reports->second.end() || report->second.first_sec > heard) continue; // It was not listening.
            learn(best, family.empty() ? Link::Voice : std::min(report->second.link, unit.data_link.type), std::min(report->second.seen_sec, heard));
        }
    // What no unit has ever reported was in the orders: everybody knows it.
    if (best.link == Link::None && std::none_of(noticed.begin(), noticed.end(), [&](const auto& unit) { return unit.second.contains(target_id); }))
        if (const SideContact* contact = contact_for(unit.side, target_id)) return {Link::Own, contact->last_evidence_sec};
    return best;
}

// The contact as this unit knows it: as old, and as uncertain, as the report it has. None: it has not been told.
std::optional<SideContact> Simulation::told_of(const Entity& unit, uint32_t target_id, const SideContact& contact) const {
    if (unit.side == Side::Neutral || contact.contact_type == "land") return contact; // A base is on the chart.
    const Heard heard = heard_of(unit, target_id);
    if (heard.link == Link::None) return std::nullopt;
    SideContact known = contact;
    const double late = std::max(0.0, contact.last_evidence_sec - heard.seen_sec);
    known.last_evidence_sec -= late;
    known.last_update_sec = std::min(known.last_update_sec, heard.seen_sec);
    known.last_position_sec = std::min(known.last_position_sec, heard.seen_sec);
    const double doubt = comms.of(heard.link).added_doubt_nm + (contact.motion_known ? contact.estimated_speed_kts : 20.0) * late / 3600.0;
    known.uncertainty_major_nm += doubt;
    known.uncertainty_minor_nm += doubt;
    if (heard.link != Link::Own) known.esm_live_bearing_count = 0;
    if (late > contact_aging::times(contact_aging::kind_of(contact)).coast_sec && known.fcs_quality > FireControlQuality::BearingOnly)
        known.fcs_quality = FireControlQuality::BearingOnly;
    return known;
}

// All that a unit knows.
std::map<uint32_t, SideContact> Simulation::picture_of(const Entity& unit) const {
    std::map<uint32_t, SideContact> picture;
    for (const auto& [id, contact] : contacts_of(unit.side))
        if (auto known = told_of(unit, id, contact)) picture.emplace(id, std::move(*known));
    return picture;
}

bool Simulation::aware_of(const Entity& unit, uint32_t target_id) const {
    const SideContact* contact = contact_for(unit.side, target_id);
    if (!contact || contact->ended) return false;
    const auto known = told_of(unit, target_id, *contact);
    return known && doctrine::current(*known, sim_time);
}

bool Simulation::unit_knows(uint32_t unit_id, uint64_t public_handle) {
    const Entity* unit = find_by_id(unit_id);
    if (!unit) return false;
    const SideContact* contact = contact_for_handle(unit->side, public_handle);
    return contact && (unit->side == Side::Neutral || contact->contact_type == "land" || heard_of(*unit, contact->target_id).link != Link::None);
}

// Does somebody of the side who is listening still not know?
bool Simulation::kept_to_itself(Side side, uint32_t target_id) const {
    if (side == Side::Neutral) return false;
    return std::any_of(entities.begin(), entities.end(), [&](const Entity& e) {
        return e.side == side && !e.unmanned.fitted && !e.land_base && hears_broadcasts(e) && heard_of(e, target_id).link == Link::None; });
}

// 6.3.3: bearings of two units make a position to aim by only over a fast data link. One of them
// has just sent its own, the other listens. A drone belongs to the unit that controls it.
bool Simulation::bearings_linked(uint32_t first, uint32_t second) const {
    const auto station = [&](uint32_t id) {
        const Entity* e = find_by_id(id);
        return e && e->unmanned.fitted && e->unmanned.link ? find_by_id(e->unmanned.controller_id) : e;
    };
    const Entity *a = station(first), *b = station(second);
    if (!a || !b) return false;
    if (a == b) return true;
    // An aircraft with a fast link has it with its own ship, whatever that uses with the fleet (Hawklink).
    const auto own_aircraft = [&](const Entity& e, const Entity& base) {
        return e.flight.fitted() && e.flight.home_id == base.id && e.data_link.type >= Link::NearRealTime && radio_works(e) && radio_works(base) &&
            radio_of(e) != EmconMode::Passive;
    };
    if (own_aircraft(*a, *b) || own_aircraft(*b, *a)) return true;
    if (std::min(a->data_link.type, b->data_link.type) < Link::NearRealTime || a->data_link.family != b->data_link.family) return false;
    const auto tells = [&](const Entity& from, const Entity& to) {
        return from.data_sent_sec >= 0.0 && sim_time - from.data_sent_sec <= comms.bearings_cross_sec && radio_works(from) && radio_works(to) && !to.radio_drowned;
    };
    return tells(*a, *b) || tells(*b, *a);
}

// 6.3.9: a fast data link tells the operators where to listen for as long as it reports the
// contact, any other report once, for a tactical turn.
bool Simulation::told_where_to_listen(const Entity& unit, uint32_t target_id) const {
    if (const auto cue = cued_sec.find({unit.id, target_id}); cue != cued_sec.end() && sim_time - cue->second <= game_damage::GUN_TURN_SEC) return true;
    if (unit.data_link.type < Link::NearRealTime) return false;
    const auto side = nets.find(unit.side);
    if (side == nets.end()) return false;
    const auto net = side->second.find(unit.data_link.family);
    if (net == side->second.end()) return false;
    const auto report = net->second.find(target_id);
    return report != net->second.end() && report->second.link >= Link::NearRealTime && report->second.first_sec <= unit.data_heard_sec &&
        sim_time - report->second.seen_sec <= comms.link_cue_sec;
}

// ---- For the player's eyes ----

void Simulation::describe_link(const Entity& e, TrackState& t) const {
    const auto line = [&](uint32_t to, LinkLine kind) { t.linked_to = to; t.link_line = kind; };
    if (e.is_missile) { // On its wire, or guided by the ship's director until it hits.
        const bool guided = e.munition.wire_guided || (!e.munition.director_roles.empty() && !e.missile_seeker_emitting);
        if (const Entity* launcher = guided ? find_by_id(e.missile_launcher_id) : nullptr; launcher && launcher->alive) line(launcher->id, LinkLine::Control);
        return;
    }
    if (e.unmanned.fitted) {
        if (const Entity* controller = find_by_id(e.unmanned.controller_id); controller && controller->alive)
            line(controller->id, e.unmanned.link ? LinkLine::Control : LinkLine::Broken);
        return;
    }
    const Link link = std::max(e.data_link.type, Link::Voice);
    std::snprintf(t.link_name, sizeof(t.link_name), "%s", link == Link::Voice ? "Voice and teletype" : e.data_link.name.c_str());
    t.last_heard_sec = e.radio_heard_sec < 0.0 ? -1.0f : static_cast<float>(sim_time - e.radio_heard_sec);
    if (e.land_base || radio_of(e) == EmconMode::Passive || !radio_works(e)) return;
    const double every = report_interval_sec(e, link), sent = link == Link::Voice ? e.voice_sent_sec : e.data_sent_sec;
    t.report_every_sec = static_cast<float>(every);
    t.next_report_sec = static_cast<float>(sent < 0.0 ? 0.0 : std::max(0.0, sent + every - sim_time));
    // One line to the nearest unit it is in contact with: enough to show who belongs together.
    const Entity* nearest = nullptr;
    for (const Entity& other : entities)
        if (other.id != e.id && other.side == e.side && !other.unmanned.fitted && !other.land_base && hears_broadcasts(other) &&
            (!nearest || distance(e, other) < distance(e, *nearest))) nearest = &other;
    if (nearest) line(nearest->id, LinkLine::Net);
}

void Simulation::describe_source(Side side, uint32_t target_id, TrackState& t) const {
    const auto known = platform_contacts.find(side);
    if (side == Side::Neutral || known == platform_contacts.end()) return;
    double seen = -1.0;
    const Entity* seer = nullptr;
    for (const auto& [observer, records] : known->second)
        if (const auto record = records.find(target_id); record != records.end() && record->second.last_evidence_sec > seen)
            if (const Entity* e = find_by_id(observer); e && e->alive && e->side == side) { seer = e; seen = record->second.last_evidence_sec; }
    if (!seer) return;
    t.seen_by = seer->id;
    double told = -1.0;
    const auto offer = [&](uint8_t link, double when) { if (when > told) { told = when; t.report_link = link; } };
    if (const auto net = nets.find(side); net != nets.end())
        for (const auto& [family, reports] : net->second)
            if (const auto report = reports.find(target_id); report != reports.end()) offer(static_cast<uint8_t>(report->second.link), report->second.seen_sec);
    if (seen > told + 10.0 && std::any_of(entities.begin(), entities.end(), [&](const Entity& e) {
            return e.alive && !e.unmanned.fitted && !e.is_missile && e.side == side && e.id != seer->id && e.signal_group == seer->signal_group; }))
        offer(6, seen); // link_presentation::LAMP.
    if (told >= 0.0) t.report_age_sec = static_cast<float>(std::max(0.0, sim_time - told));
}
