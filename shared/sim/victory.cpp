// GR-112: tells game_victory.hpp how the units are.
#include "sim_core.hpp"
#include "geo.hpp"
#include <algorithm>
#include <stdexcept>

void Simulation::read_victory(const nlohmann::json& scenario) {
    victory = {};
    outcome.reset();
    roster.clear();
    judged_sec = 0.0;
    if (const auto time = scenario.value("time", nlohmann::json::object()); time.is_object() && time.contains("duration_min") && !time.at("duration_min").is_null()) {
        const double minutes = time.at("duration_min").get<double>();
        if (!(minutes >= 1.0 && minutes <= 100000.0)) throw std::runtime_error("time.duration_min must be at least 1");
        victory.limit_sec = minutes * 60.0;
    }
    std::map<uint32_t, int> own_points;
    for (const auto& unit : scenario.at("units"))
        if (unit.contains("points") && unit.contains("unit_id")) own_points[unit.at("unit_id").get<uint32_t>()] = unit.at("points").get<int>();
    for (const Side side : {Side::Blue, Side::Red, Side::Neutral})
        for (const Entity* e : units_of(side)) {
            const auto own = own_points.find(e->id);
            roster.push_back({e->id, side, e->name, e->class_name, e->unit_type, own != own_points.end() ? own->second : game_victory::POINTS[static_cast<size_t>(e->unit_type)], true});
        }
    if (scenario.contains("sides") && scenario.at("sides").is_array())
        for (const auto& entry : scenario.at("sides")) {
            if (!entry.is_object() || !entry.contains("objectives")) continue;
            const std::string id = entry.value("id", std::string{});
            if (id != "BLUE" && id != "RED") throw std::runtime_error("only BLUE and RED can have objectives");
            const Side side = id == "BLUE" ? Side::Blue : Side::Red;
            for (const auto& j : entry.at("objectives")) {
                const auto o = game_victory::read_objective(j, side);
                for (const uint32_t unit : o.units) {
                    const auto found = std::find_if(roster.begin(), roster.end(), [&](const auto& u) { return u.id == unit; });
                    if (found == roster.end()) throw std::runtime_error("objective: there is no unit " + std::to_string(unit));
                    // To protect or to bring in: its own units, or neutral ones. To destroy: anybody but its own.
                    const bool wrong = o.goal == game_victory::Goal::Destroy ? found->side == side : found->side != side && found->side != Side::Neutral;
                    if (wrong) throw std::runtime_error("objective: " + found->name + " is on the wrong side for it");
                }
                victory.objectives.push_back(o);
            }
        }
}

std::map<uint32_t, std::string> Simulation::roster_names() const {
    std::map<uint32_t, std::string> names;
    for (const auto& u : roster) names[u.id] = u.name;
    return names;
}

// Once a second is enough. The result stays when the players go on after it.
void Simulation::judge_victory() {
    if (outcome || !victory.any() || sim_time < judged_sec + 1.0) return;
    judged_sec = sim_time;
    std::map<uint32_t, const Entity*> living;
    for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) for (const Entity* e : units_of(side)) living[e->id] = e;
    for (auto& u : roster) u.alive = living.contains(u.id);
    // An airliner that has left the map is not lost.
    std::erase_if(roster, [&](const auto& u) { return !u.alive && u.side == Side::Neutral && std::none_of(entities.begin(), entities.end(), [&](const Entity& e) { return e.id == u.id; }); });
    std::vector<size_t> there;
    for (const auto& o : victory.objectives)
        there.push_back(o.goal != game_victory::Goal::Reach ? 0 : static_cast<size_t>(std::count_if(o.units.begin(), o.units.end(), [&](uint32_t id) {
            const auto e = living.find(id);
            return e != living.end() && geo::distance(*e->second, geo::Place{o.lon, o.lat}) <= o.radius_nm;
        })));
    outcome = game_victory::judge(victory, roster, sim_time, there);
    if (outcome) log_event("GAME OVER: %s: %s. BLUE %d points, RED %d", game_victory::headline(*outcome).c_str(), outcome->reason.c_str(),
        outcome->points[static_cast<size_t>(Side::Blue)], outcome->points[static_cast<size_t>(Side::Red)]);
}
