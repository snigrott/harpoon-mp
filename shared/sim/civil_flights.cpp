// Civil flights (GR-099): airliners that appear at their time and leave the map where their route ends.
// Part of class Simulation (sim_core.hpp). Making them is in shared/scenario_air_traffic.hpp.
#include "sim_core.hpp"

// True: the flight has not begun yet, and the unit is kept until then.
bool Simulation::awaits_departure(const Entity& e, const nlohmann::json& unit) {
    if (!unit.contains("flight_plan")) return false;
    const double minutes = unit.at("flight_plan").value("departs_min", 0.0);
    if (!e.flight.fitted() || e.vertical.domain != OperatingDomain::Air || e.route.empty() || !(minutes >= 0.0) || minutes > 100000.0)
        throw std::runtime_error(std::string(e.name) + ": a flight plan needs an aircraft in the air with a route, and departs_min from 0");
    civil_flights.insert(e.id);
    if (minutes > 0.0) departures.push_back({e, minutes * 60.0});
    return minutes > 0.0;
}

void Simulation::run_civil_flights() {
    for (auto& flight : departures) {
        if (sim_time < flight.at_sec) continue;
        log_event("FLIGHT: %s begins at (%.1f, %.1f)", flight.unit.name, flight.unit.x_nm, flight.unit.y_nm);
        entities.push_back(flight.unit);
    }
    std::erase_if(departures, [&](const Departure& flight) { return sim_time >= flight.at_sec; });
    // Nobody shot it down: like an aircraft that lands on its ship, it is simply no longer there.
    std::erase_if(entities, [&](const Entity& e) {
        if (!e.alive || !e.route.empty() || !civil_flights.contains(e.id)) return false;
        log_event("FLIGHT: %s ends at (%.1f, %.1f)", e.name, e.x_nm, e.y_nm);
        civil_flights.erase(e.id);
        return true;
    });
}

// Goes by what the side has seen of it, never by what it is. A sea-skimmer on the way of an air route
// must not pass for an airliner, so its height has to be known, or the horizon has to vouch for it:
// what a ship plots from so far away flies high. An aircraft's radar sees low flyers that far too.
bool Simulation::flies_like_an_airliner(Side side, const SideContact& c) const {
    constexpr double SKIMMERS_HIDDEN_NM = 45.0, LOOKS_DOWN_NM = 250.0;
    if (!air_routes || !is_positional(c.kind) || !c.motion_known) return false;
    const auto height = c.height_time_sec >= 0.0 && sim_time - c.height_time_sec <= CONTACT_HEIGHT_VALID_SEC ? std::optional(c.height_m) : std::nullopt;
    const auto& first = c.automatic;
    if (!height && (first.origin_sec < 0.0 || std::any_of(entities.begin(), entities.end(), [&](const Entity& e) {
            if (!e.alive || e.is_missile || e.side != side) return false;
            return std::hypot(e.x_nm - first.origin_x_nm, e.y_nm - first.origin_y_nm) < (e.vertical.domain == OperatingDomain::Air ? LOOKS_DOWN_NM : SKIMMERS_HIDDEN_NM); }))) return false;
    const AirUse::Chart chart{map_center_lat, map_center_lon};
    const double way = c.estimated_heading_deg * game_esm::rad;
    const auto at = chart.point(c.estimated_x_nm, c.estimated_y_nm), next = chart.point(c.estimated_x_nm + std::sin(way) * 5.0, c.estimated_y_nm + std::cos(way) * 5.0);
    return static_cast<bool>(air_routes->flown_by(at, AirUse::bearing(at, next), c.estimated_speed_kts, height));
}

void Simulation::look_for_airliners(Side side, std::map<uint32_t, SideContact>& contacts) const {
    constexpr double EVERY_SEC = 5.0;
    if (!air_routes) return;
    for (auto& [id, c] : contacts) {
        auto& known = c.automatic;
        if (!c.motion_known || c.estimated_speed_kts < game_auto_classification::FLYING_KTS || sim_time - known.airliner_checked_sec < EVERY_SEC) continue;
        known.airliner_checked_sec = sim_time;
        known.like_airliner = flies_like_an_airliner(side, c);
    }
}
