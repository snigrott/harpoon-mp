// Asking somebody by radio who it is (GR-102). Part of class Simulation (sim_core.hpp).
// For aircraft, ships and submarines alike.
#include "../geo.hpp"
#include "sim_core.hpp"
#include "doctrine/hailing.hpp"
#include "air_use.hpp"
#include <algorithm>
#include <cctype>

// By what the side knows of it. A missile may be asked too: that it does not answer is news.
bool Simulation::may_be_asked(const SideContact& contact) const {
    const std::string& type = contact.contact_type;
    return type != "torpedo" && type != "land";
}

// Whoever is nearest to the contact speaks: the unit that was told to, or one that need not keep silent.
const Entity* Simulation::speaker_for(Side side, uint32_t told, const SideContact& contact) const {
    const Entity* best = nullptr;
    double nearest = 0.0;
    for (const Entity& e : entities) {
        if (e.side != side || !radio_works(e) || e.unmanned.fitted) continue;
        if (e.id != told && static_cast<EmconMode>(e.doctrine[DoctrineField::Radio]) == EmconMode::Passive) continue;
        const double nm = is_positional(contact.kind) ? geo::distance(geo::estimated(contact), e) : e.id == told ? 0.0 : 1.0;
        if (!best || nm < nearest) { best = &e; nearest = nm; }
    }
    return best;
}

void Simulation::ask_identity(Side side, const CommandPacket& cmd) {
    const SideContact* contact = contact_for_handle(side, cmd.target_contact_handle);
    if (!contact || contact->ended) return;
    const std::string name = name_known(*contact);
    const auto tell = [&](const std::string& text) { side_weapon_event(side, std::string("RADIO: [") + side_str(side) + "] " + text); };
    if (!may_be_asked(*contact)) { tell(name + " cannot be asked"); return; }
    if (std::any_of(calls.begin(), calls.end(), [&](const Call& c) { return c.side == side && c.target_id == contact->target_id; })) return; // It is being called already.
    const Entity* speaker = speaker_for(side, cmd.controlled_id, *contact);
    if (!speaker) { tell("nobody can call " + name + ": no unit with a working radio that may use it"); return; }
    Call call{side, speaker->id, contact->target_id, name, sim_time, 0.0};
    call.answer_sec = sim_time + hailing.answer_low_sec +
        (hailing.answer_high_sec - hailing.answer_low_sec) * weapon_roll(*speaker, contact->target_id, 0x660);
    calls.push_back(call);
    tell(std::string(speaker->name) + " asks " + name + " who it is");
}

// Both have a radio, and neither is behind the horizon of the other.
bool Simulation::within_voice(const Entity& from, const Entity& to) const {
    return radio_works(from) && radio_works(to) && distance(from, to) <= hailing.farthest_nm && within_radio_horizon(from, to);
}

void Simulation::note_shot(Entity& shooter, const Entity& target) {
    shooter.has_fired = true;
    shots.try_emplace({shooter.side, target.side}, sim_time);
    if (!shooter.submerged()) note_fight(shooter.lon, shooter.lat); // GR-105. A torpedo from below is seen when it hits.
}

// A unit knows of the first shot if it was there, or has heard of it by radio since.
bool Simulation::knows_of_fight(const Entity& e, Side with) const {
    double known = -1.0;
    const auto learn = [&](double sec) { if (known < 0.0 || sec < known) known = sec; };
    if (const auto ours = shots.find({e.side, with}); ours != shots.end()) { if (e.has_fired) return true; learn(ours->second); }
    if (const auto theirs = shots.find({with, e.side}); theirs != shots.end()) {
        if (e.return_fire_sec >= 0.0) return true;
        for (const Entity& other : entities) if (other.side == e.side && other.return_fire_sec >= 0.0) { learn(theirs->second); break; }
    }
    return known >= 0.0 && e.radio_heard_sec >= known;
}

// The identity it borrows: a flight between two cities that might pass here. It keeps to it.
void Simulation::invent_identity(Entity& e) const {
    if (!e.flight.fitted()) { // The name of a merchant, and the voyage of one that is about.
        const uint32_t pick = game_hailing::mix(std::string(e.name) + std::to_string(seed()));
        std::vector<const Entity*> merchants;
        for (const Entity& other : entities) if (other.side == Side::Neutral && other.civilian && !other.flight.fitted() && other.voyage_to[0] && other.livelihood == Livelihood::Merchant) merchants.push_back(&other);
        const Entity* like = merchants.empty() ? nullptr : merchants[pick / 97 % merchants.size()];
        e.false_name = game_hailing::civil_words(hailing.ships[pick % hailing.ships.size()], like ? like->voyage_from : "", like ? like->voyage_to : "");
        return;
    }
    const std::string who = game_hailing::callsign(hailing.civil, "false " + std::to_string(100 + game_hailing::mix(std::string(e.name) + std::to_string(seed())) % 8900));
    std::string from, to;
    if (air_routes) {
        const auto here = geo::place(e);
        const auto off = [&](const AirUse::Airport& to) { return std::abs(std::remainder(AirUse::bearing(here, to.at) - e.heading_deg, 360.0)); };
        // One that leads where it is flying, or else any.
        struct Trip { const AirUse::Airport *from, *to; };
        std::vector<Trip> trips, fitting;
        for (const auto& route : air_routes->routes) {
            if (std::none_of(route.line.begin(), route.line.end(), [&](const auto& p) { return AirUse::miles(p, here) < 60.0; })) continue;
            const auto &a = air_routes->airports[route.from], &b = air_routes->airports[route.to];
            const Trip trip = off(b) <= off(a) ? Trip{&a, &b} : Trip{&b, &a};
            trips.push_back(trip);
            if (off(*trip.to) <= 30.0) fitting.push_back(trip);
        }
        if (!fitting.empty()) trips = fitting;
        if (!trips.empty()) { const Trip& trip = trips[game_hailing::mix(who) % trips.size()]; from = trip.from->city; to = trip.to->city; }
    }
    e.false_name = game_hailing::civil_words(who, from, to);
}

// Who it is, or who it pretends to be. By voice and by transponder it tells the same story.
std::string Simulation::identity_of(Entity& e, bool false_one, bool by_voice) const {
    if (!false_one) return true_identity(e, by_voice);
    if (e.false_name.empty()) invent_identity(e);
    return e.false_name;
}

// "Red" and "Blue" are the game's words and nobody's country: said aloud, they would give the side away.
// What a transponder sends by itself never names a country either: that is found out, or asked for by voice.
std::string Simulation::true_identity(const Entity& e, bool by_voice) const {
    if (e.civilian) return game_hailing::civil_words(e.callsign, e.voyage_from, e.voyage_to);
    std::string country = e.nationality;
    if (const auto name = side_names.find(e.side); country.empty() && name != side_names.end()) country = name->second;
    std::string plain = country;
    std::transform(plain.begin(), plain.end(), plain.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (!by_voice || plain == "BLUE" || plain == "RED" || plain == "NEUTRAL") country.clear();
    return game_hailing::military_words(e.callsign, country,
        e.flight.fitted() ? "Military aircraft" : e.is_submarine ? "Submarine" : "Warship");
}

void Simulation::run_calls() {
    for (Call& call : calls) {
        const bool last = sim_time >= call.asked_sec + hailing.gives_up_sec;
        if (!call.heard && sim_time < call.answer_sec) continue;
        const Entity* speaker = find_by_id(call.speaker_id);
        Entity* target = find_by_id(call.target_id);
        const auto tell = [&](Side side, const std::string& text) { side_weapon_event(side, std::string("RADIO: [") + side_str(side) + "] " + text); };
        std::string words;
        if (!call.heard) {
            call.heard = true; // Or not: the time for an answer has come.
            const bool reached = speaker && target && speaker->alive && target->alive && !target->is_missile && !target->unmanned.fitted && !target->land_base &&
                within_voice(*speaker, *target);
            if (reached) {
                const doctrine::Asked asked{target->civilian || target->side == Side::Neutral, knows_of_fight(*target, call.side),
                    static_cast<game_hailing::Answer>(target->doctrine[DoctrineField::AnswerCalls]), weapon_roll(*speaker, target->id, 0x661),
                    target->is_submarine && target->vertical.domain != OperatingDomain::Surface, target->handles_as_ship() && target->doctrine[DoctrineField::HideAmongMerchants]};
                const auto answer = doctrine::answers(asked, hailing.answers_in_a_fight);
                const bool lies = answer == game_hailing::Answer::Lie;
                if (answer != game_hailing::Answer::Silence) words = identity_of(*target, lies, true);
                log_event("CALL: %s asks #%u %s who it is: %s", speaker->name, target->id, target->name, words.empty() ? "silence" : words.c_str());
                if (!words.empty())
                    if (auto& known = contacts_of(call.side); known.contains(target->id)) known.at(target->id).claim = {words, sim_time, lies || target->civilian};
                if (target->side != Side::Neutral)
                    tell(target->side, std::string(target->name) + " is asked by radio who it is" +
                        (words.empty() ? " and stays silent" : lies ? ", and gives a false answer: \"" + words + "\"" : ", and answers: \"" + words + "\""));
            }
            // A call is no secret: others who are listening hear it too, but not from where.
            if (speaker)
                for (const Side side : {Side::Blue, Side::Red})
                    if (side != call.side && !(reached && target->side == side) &&
                        std::any_of(entities.begin(), entities.end(), [&](const Entity& e) { return e.side == side && !e.unmanned.fitted && within_voice(*speaker, e); }))
                        tell(side, std::string("heard somebody ask ") + (!target || target->is_missile ? "a contact" : target->flight.fitted() ? "an aircraft" : "a ship") + " who it is" + (words.empty() ? std::string{} : ". The answer: \"" + words + "\""));
            if (!words.empty()) { tell(call.side, call.name + " says: \"" + words + "\" (not confirmed)"); call.done = true; }
        }
        if (!call.done && last) { tell(call.side, call.name + " does not answer"); call.done = true; }
    }
    std::erase_if(calls, [](const Call& c) { return c.done; });
}
