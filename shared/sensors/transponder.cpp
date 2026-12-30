// Transponders (GR-103): IFF and its civil counterpart for aircraft, AIS for ships. Equipment that tells others
// who it is. Part of class Simulation (sim_core.hpp). Whether a unit sends is decided in doctrine/identification.hpp.
#include "../sim_core.hpp"
#include "../doctrine/identification.hpp"

// By the year of the scenario; one without a date plays today.
bool Simulation::has_transponder(const Entity& e) const {
    if (!e.alive || e.is_missile || e.land_base || e.damage.power_out || e.damage.abandoned()) return false;
    const int year = scenario_year.value_or(9999);
    if (e.vertical.domain == OperatingDomain::Air) return year >= hailing.iff_since;
    return e.vertical.domain == OperatingDomain::Surface && !e.flight.fitted() && year >= hailing.ais_since;
}

game_hailing::Answer Simulation::transponder_sends(const Entity& e) const {
    if (!has_transponder(e)) return game_hailing::Answer::Silence;
    const bool fight = std::any_of(shots.begin(), shots.end(), [&](const auto& shot) {
        const Side with = shot.first.first == e.side ? shot.first.second : shot.first.first;
        return (shot.first.first == e.side || shot.first.second == e.side) && knows_of_fight(e, with); });
    return doctrine::sends({e.side == Side::Neutral, fight, e.handles_as_ship() && e.doctrine[DoctrineField::HideAmongMerchants], static_cast<doctrine::Transponder>(e.doctrine[DoctrineField::Transponder]),
        static_cast<game_hailing::Answer>(e.doctrine[DoctrineField::AnswerCalls])});
}

// Of a contact the side has already: a signal names it, but finds nobody. An aircraft answers a radar that
// is on the air. A ship sends by itself, and whoever has an aerial above the water hears it.
bool Simulation::receives_signal(const Entity& from, const Entity& by) const {
    if (!by.alive || by.is_missile || by.damage.power_out || by.damage.abandoned() || by.submerged()) return false;
    const bool aircraft = from.vertical.domain == OperatingDomain::Air;
    if (aircraft && !by.has_current_radar_emission()) return false;
    return distance(from, by) <= (aircraft ? hailing.iff_nm : hailing.ais_nm) && within_radio_horizon(by, from);
}

void Simulation::receive_signals() {
    constexpr double EVERY_SEC = 2.0, FRESH_SEC = 5.0;
    if (sim_time < next_signals_sec) return;
    next_signals_sec = sim_time + EVERY_SEC;
    for (const Side side : {Side::Blue, Side::Red, Side::Neutral})
        for (auto& [id, contact] : contacts_of(side)) {
            if (contact.ended || !is_positional(contact.kind) || (contact.signal.sec >= 0.0 && sim_time - contact.signal.sec < FRESH_SEC)) continue;
            Entity* target = find_by_id(id);
            if (!target || target->side == side) continue;
            const auto sent = transponder_sends(*target);
            if (sent == game_hailing::Answer::Silence ||
                std::none_of(entities.begin(), entities.end(), [&](const Entity& e) { return e.side == side && receives_signal(*target, e); })) continue;
            const bool lies = sent == game_hailing::Answer::Lie;
            const std::string words = identity_of(*target, lies);
            if (contact.signal.words != words && side != Side::Neutral)
                log_event("SIGNAL: [%s] #%u %s sends: %s", side_str(side), id, target->name, words.c_str());
            contact.signal = {words, sim_time, lies || target->civilian};
        }
}
