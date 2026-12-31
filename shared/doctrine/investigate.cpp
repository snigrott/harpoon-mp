// A contact that does not answer, or comes near a carrier: who goes to find out what it is (GR-106), and what
// a merchant would not do. Suspicion decides only who is worth a look, never who may be fired on.
// Part of class ComputerCommander (commander.hpp).
#include "../geo.hpp"
#include "commander.hpp"

namespace {
// Provisional game values.
constexpr double ANSWER_SEC = 40.0;       // Whoever wants to answer has done so by now.
constexpr double ASKED_NM = 40.0;         // As far as somebody is sent after a contact that does not answer.
constexpr double CARRIER_NM = 40.0;       // A carrier wants to know who comes this near.
constexpr size_t CARRIER_INQUIRIES = 2;   // At a time, for contacts that nobody has asked.
constexpr int CARRIER_AIRCRAFT = 10;      // A ship made for aircraft; others have a helicopter or two.
constexpr double AIR_LOOK_NM = 100.0, READY_WITHIN_MIN = 30.0;
constexpr double IN_THE_AIR_NM = 60.0;    // An aircraft that is up already takes it on.
constexpr double INQUIRY_SEC = 3600.0, UNSEEN_SEC = 600.0;
constexpr double CHART_SEC = 120.0, OFF_LANE_NM = 20.0, UNDER_WAY_KTS = 6.0;
constexpr double NEAR_NM = 20.0, AWAY_DEG = 60.0, TURN_DEG = 40.0;
constexpr double VOYAGE_NM = 60.0, VOYAGE_DEG = 110.0, VOYAGE_SEC = 600.0;
constexpr double NO_AIS_SEC = 120.0;
}

bool ComputerCommander::is_carrier(const TrackState& unit) {
    return !unit.is_aircraft && !unit.is_base && (unit.catapults || unit.arresting_gear || unit.air_capacity >= CARRIER_AIRCRAFT);
}

bool ComputerCommander::escorts_carrier(const Unit& memory) const {
    return std::any_of(own_.begin(), own_.end(), [&](const TrackState* unit) {
        return is_carrier(*unit) && std::find(memory.resume_follow.begin(), memory.resume_follow.end(), unit->id) != memory.resume_follow.end(); });
}

bool ComputerCommander::unanswered(const TrackState& c) const {
    const auto asked = asked_.find(c.id);
    return asked != asked_.end() && now_ - asked->second.first_sec >= ANSWER_SEC && !c.claim[0] && !c.signal[0];
}

// What a merchant would not do. Each may have an innocent reason: it takes two.
int ComputerCommander::odd_signs(const TrackState& c, Evidence& e, std::string& why) {
    int signs = 0;
    const auto sign = [&](bool there, const char* what) { if (there) { ++signs; why += (why.empty() ? "" : ", ") + std::string(what); } };
    sign(unanswered(c), "does not answer");
    if (!plotted(c)) return signs;
    const bool moves = c.motion_known && c.speed_kts >= UNDER_WAY_KTS;
    const TrackState* near = nullptr; // Our nearest ship.
    for (const TrackState* unit : own_)
        if (!unit->is_aircraft && !unit->is_submarine && (!near || distance(*unit, c) < distance(*near, c))) near = unit;
    const bool close = near && doctrine::current(c) && distance(*near, c) <= NEAR_NM;
    if (c.has_transponder && close) e.no_ais_sec = c.signal[0] ? 0.0 : e.no_ais_sec + THINK_SEC;
    sign(e.no_ais_sec >= NO_AIS_SEC && !c.signal[0], "sends no AIS");
    if (moves) {
        // It has turned away from us, and was not sailing away before.
        const auto away = [&](double course) { return near && std::abs(turn(bearing(*near, c), course)) <= AWAY_DEG; };
        if (!e.course) e.course = c.heading_deg;
        if (std::abs(turn(*e.course, c.heading_deg)) >= TURN_DEG) {
            if (close && away(c.heading_deg) && !away(*e.course)) e.turned_away = true;
            e.course = c.heading_deg;
        }
    }
    sign(e.turned_away, "turned away from us");
    if (waters_.use && waters_.use->loaded()) {
        const auto at = geo::place(c);
        if (now_ >= e.next_chart_sec) {
            e.next_chart_sec = now_ + CHART_SEC;
            e.off_lane = moves && waters_.use->nearest(at).nm > OFF_LANE_NM &&
                std::none_of(waters_.use->ports.begin(), waters_.use->ports.end(), [&](const auto& port) { return SeaUse::miles(at, port.at) <= OFF_LANE_NM; });
        }
        sign(e.off_lane, "is far from any lane");
        // "MV Celeste, Bergen to Hull": does it go to Hull?
        const std::string words = c.claim[0] ? c.claim : c.signal;
        const size_t to = words.rfind(" to ");
        const auto port = to == std::string::npos ? waters_.use->ports.end()
            : std::find_if(waters_.use->ports.begin(), waters_.use->ports.end(), [&](const auto& p) { return p.name == words.substr(to + 4); });
        const bool wrong = moves && port != waters_.use->ports.end() && SeaUse::miles(at, port->at) >= VOYAGE_NM && std::abs(turn(c.heading_deg, SeaUse::bearing(at, port->at))) >= VOYAGE_DEG;
        e.wrong_way_sec = wrong ? e.wrong_way_sec + THINK_SEC : 0.0;
        sign(e.wrong_way_sec >= VOYAGE_SEC, "does not go where it says");
    }
    return signs;
}

// A ship that can be spared: a warship without an enemy, whose orders let it look at anybody. Never a carrier.
bool ComputerCommander::may_go(const SnapshotPacket& picture, const TrackState& unit, const TrackState& c, bool handed_over_only) {
    if (unit.is_aircraft || unit.is_submarine || is_carrier(unit) || !armed(unit) || unit.bridge_out || unit.steering || unit.power_out ||
        (handed_over_only && !unit.computer_commanded) || distance(unit, c) > ASKED_NM || (knows_ && !knows_(unit.id, c.id))) return false;
    const auto found = units_.find(unit.id);
    if (found != units_.end() && (found->second.hiding || now_ < found->second.withdraw_until || now_ < found->second.evade_until)) return false;
    const Strategy orders = picture.orders_of(unit.mission);
    if (orders.style.look_first == LookFirst::Nobody || !game_strategy::about(orders.style, c.platform_domain)) return false;
    if (game_strategy::bounded(orders)) {
        if (!game_strategy::concerns(orders, c.lon, c.lat)) return false;
        if (orders.style.travel_first && (found == units_.end() || !found->second.arrived)) return false;
    }
    return std::none_of(all_contacts_.begin(), all_contacts_.end(), [&](const TrackState* other) {
        return hostile_vessel(*other) && other->platform_domain != PlatformDomain::Subsurface && doctrine::current(*other) && distance(unit, *other) <= SAME_FIGHT_NM && (!knows_ || knows_(unit.id, other->id)); });
}

// One aircraft or one ship for each contact.
void ComputerCommander::investigate(const SnapshotPacket& picture, bool handed_over_only) {
    const auto contact = [&](uint64_t id) -> const TrackState* {
        for (const TrackState* c : all_contacts_) if (c->id == id) return c;
        return nullptr; };
    const auto own = [&](uint64_t id) -> const TrackState* {
        for (const TrackState* unit : own_) if (unit->id == id) return unit;
        return nullptr; };
    const auto commanded = [&](const TrackState& unit) { return !handed_over_only || unit.computer_commanded; };

    std::erase_if(inquiries_, [&](auto& entry) {
        auto& [id, inquiry] = entry;
        const TrackState* c = contact(id);
        if (c && plotted(*c)) inquiry.seen_sec = now_;
        const bool answered = c && !inquiry.for_carrier && !unanswered(*c);
        const bool over = now_ - inquiry.since_sec > INQUIRY_SEC;
        if (over) looked_into_[id] = now_;
        if (over || answered || now_ - inquiry.seen_sec > UNSEEN_SEC || (c && plotted(*c) && !unknown_vessel(*c))) return true;
        if (inquiry.by_air) {
            if (c && evidence(*c).looked_sec >= LOOK_SEC) inquiry.air_failed = true; // It could not tell. A ship has to.
            if (inquiry.air_failed || !air_tasks_.contains(inquiry.goes)) inquiry.goes = 0;
        } else if (const TrackState* unit = own(inquiry.goes); inquiry.goes && (!unit || (c && plotted(*c) && !may_go(picture, *unit, *c, handed_over_only)))) inquiry.goes = 0;
        return false; });

    struct Case { const TrackState* contact; const TrackState* asker; bool for_carrier; };
    std::vector<Case> cases;
    for (const TrackState* c : all_contacts_) {
        if (!unknown_vessel(*c) || c->platform_domain == PlatformDomain::Subsurface || !doctrine::current(*c)) continue;
        if (const auto done = looked_into_.find(c->id); done != looked_into_.end() && now_ - done->second < INQUIRY_SEC) continue;
        const auto asked = asked_.find(c->id);
        const TrackState* asker = unanswered(*c) ? own(asked->second.by) : nullptr;
        if (unanswered(*c) && (!asker || asker->is_aircraft)) // An aircraft asked, or the ship is gone: our nearest ship sees to it.
            for (const TrackState* unit : own_)
                if (!unit->is_aircraft && !unit->is_submarine && commanded(*unit) && distance(*unit, *c) <= ASKED_NM && (!asker || asker->is_aircraft || distance(*unit, *c) < distance(*asker, *c))) asker = unit;
        if (asker && commanded(*asker)) { cases.push_back({c, asker, false}); continue; }
        const TrackState* carrier = nullptr;
        for (const TrackState* unit : own_)
            if (is_carrier(*unit) && commanded(*unit) && distance(*unit, *c) <= CARRIER_NM && (!knows_ || knows_(unit->id, c->id)) && (!carrier || distance(*unit, *c) < distance(*carrier, *c))) carrier = unit;
        if (carrier) cases.push_back({c, carrier, true});
    }
    std::stable_sort(cases.begin(), cases.end(), [&](const Case& a, const Case& b) {
        const int first = evidence(*a.contact).suspicion, second = evidence(*b.contact).suspicion;
        return a.for_carrier != b.for_carrier ? !a.for_carrier : first != second ? first > second : distance(*a.asker, *a.contact) < distance(*b.asker, *b.contact); });

    for (const Case& now : cases) {
        const TrackState& c = *now.contact;
        auto found = inquiries_.find(c.id);
        if (found != inquiries_.end() && found->second.goes) continue;
        if (found == inquiries_.end()) {
            if (now.for_carrier && static_cast<size_t>(std::count_if(inquiries_.begin(), inquiries_.end(), [](const auto& i) { return i.second.for_carrier; })) >= CARRIER_INQUIRIES) continue;
            found = inquiries_.emplace(c.id, Inquiry{}).first;
            found->second.since_sec = found->second.seen_sec = now_;
            found->second.for_carrier = now.for_carrier;
        }
        Inquiry& inquiry = found->second;
        const auto by_air = [&](uint64_t id, const std::string& name, bool launched) {
            inquiry.goes = id; inquiry.by_air = true;
            AirTask task{c.id, false, now_, now_, c.lon, c.lat};
            task.look = true; task.launched = launched;
            air_tasks_[id] = task;
            reasons_.push_back("DECISION: " + name + " " + doctrine::name(doctrine::Stage::Identify) + ": " + (launched ? "launched" : "sent") + " to find out what " + c.label + " is");
        };
        const auto up_already = [&] {
            const TrackState* best = nullptr;
            for (const TrackState* unit : own_)
                if (unit->is_aircraft && commanded(*unit) && !air_tasks_.contains(unit->id) && unit->mission == now.asker->mission && distance(*unit, c) <= IN_THE_AIR_NM &&
                    picture.orders_of(unit->mission).style.look_first != LookFirst::Nobody && (!knows_ || knows_(unit->id, c.id)) &&
                    (!best || distance(*unit, c) < distance(*best, c))) best = unit;
            if (best) by_air(best->id, best->label, false);
            return best != nullptr;
        };
        const auto launches = [&](const TrackState& host) {
            if (handed_over_only || !host.air_aboard || host.is_base || (knows_ && !knows_(host.id, c.id))) return false; // A player launches their own.
            const AircraftAboard* best = nullptr;
            // A helicopter first, then one that carries nothing against ships.
            const auto rank = [](const AircraftAboard& a) { return std::tuple(!a.rotary, a.strike_nm > 0.0f || a.bombs || a.gives_fuel || a.jammer, a.minutes_to_launch(), a.id); };
            for (const auto& a : picture.aircraft)
                if (a.host_id == host.id && a.host_ready && !a.launch_ordered && a.risk_pct == 0 && a.minutes_to_launch() <= READY_WITHIN_MIN && !air_tasks_.contains(a.id) &&
                    distance(host, c) <= std::min<double>(AIR_LOOK_NM, a.radius_nm) && (!best || rank(a) < rank(*best))) best = &a;
            if (!best) return false;
            CommandPacket order = blank(nullptr);
            order.controlled_id = best->id;
            order.air_order = AirOrder::Launch;
            orders_.push_back(order);
            by_air(best->id, best->name, true);
            return true;
        };
        const auto guides = [&](const TrackState& unit) { // Others would come along.
            return std::any_of(own_.begin(), own_.end(), [&](const TrackState* other) { return std::find(other->follow, other->follow + other->follow_count, unit.id) != other->follow + other->follow_count; }); };
        const auto sails = [&](const TrackState& unit) {
            inquiry.goes = unit.id; inquiry.by_air = false;
        };
        std::vector<const TrackState*> ships;
        for (const TrackState* unit : own_) if (!unit->is_aircraft && !unit->is_submarine && unit != now.asker) ships.push_back(unit);
        std::sort(ships.begin(), ships.end(), [&](const TrackState* a, const TrackState* b) {
            const bool first = guides(*a), second = guides(*b);
            return first != second ? second : distance(*a, c) < distance(*b, c); });
        if (!inquiry.air_failed && (up_already() || launches(*now.asker))) continue;
        const bool itself = may_go(picture, *now.asker, c, handed_over_only);
        if (itself && !guides(*now.asker)) { sails(*now.asker); continue; }
        const auto picket = std::find_if(ships.begin(), ships.end(), [&](const TrackState* unit) {
            return distance(*unit, *now.asker) <= ASKED_NM && unit->mission == now.asker->mission && may_go(picture, *unit, c, handed_over_only); });
        if (picket != ships.end()) { sails(**picket); continue; }
        if (itself) { sails(*now.asker); continue; }
        if (!inquiry.air_failed && std::any_of(ships.begin(), ships.end(), [&](const TrackState* unit) { return launches(*unit); })) continue;
        const auto other = std::find_if(ships.begin(), ships.end(), [&](const TrackState* unit) { return may_go(picture, *unit, c, handed_over_only); });
        if (other != ships.end()) sails(**other);
    }
    for (const auto& [id, inquiry] : inquiries_) if (inquiry.goes && inquiry.by_air) investigated_.push_back(id); // Other aircraft leave it.
}

const ComputerCommander::Inquiry* ComputerCommander::inquiry_into(const TrackState& c) const {
    const auto found = inquiries_.find(c.id);
    return found != inquiries_.end() && found->second.goes ? &found->second : nullptr;
}

const TrackState* ComputerCommander::sent_to(const TrackState& unit) const {
    for (const TrackState* c : contacts_)
        if (const Inquiry* inquiry = inquiry_into(*c); inquiry && !inquiry->by_air && inquiry->goes == unit.id && plotted(*c)) return c;
    return nullptr;
}

// An aircraft that only has to find out who somebody is. False: nothing more to do, and it is free for other things.
bool ComputerCommander::fly_look(const TrackState& unit, AirTask& task) {
    const auto known = std::find_if(contacts_.begin(), contacts_.end(), [&](const TrackState* c) { return c->id == task.target; });
    const TrackState* target = known != contacts_.end() && plotted(**known) && doctrine::current(**known) ? *known : nullptr;
    if (target) { task.seen_sec = now_; task.lon = target->lon; task.lat = target->lat; }
    const bool wanted = target ? inquiries_.contains(target->id) && unknown_vessel(*target) && evidence(*target).looked_sec < LOOK_SEC
                               : now_ - task.seen_sec <= UNSEEN_SEC && geo::distance(unit, task) >= 3.0;
    if (!wanted) {
        const bool hostile = target && target->affiliation == ContactAffiliation::Hostile; // Stays to keep an eye on it.
        const bool home = task.launched && !hostile;
        because(unit, doctrine::Stage::Identify, home ? "has seen enough, goes home" : "has seen enough", target);
        air_tasks_.erase(unit.id);
        if (!home) return false;
        CommandPacket order = blank(&unit);
        order.air_order = AirOrder::Return;
        orders_.push_back(order);
        return true;
    }
    const double speed = std::max<double>(unit.cruise_kts, 60.0);
    because(unit, doctrine::Stage::Identify, "goes to find out who it is:", target);
    go(unit, target ? course_to_range(unit, *target, 2.0, speed) : bearing(unit.lon, unit.lat, task.lon, task.lat), speed, LOOK_ALTITUDE_M);
    return true;
}
