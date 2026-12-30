// GR-097: merchants keep to the lanes, fishing boats keep out of them.
#include "../civil_skippers.hpp"
#include "../sea_way.hpp"
#include "../game_sea_depth.hpp"
#include "../sim_core.hpp"

namespace {
constexpr double Pi = 3.14159265358979323846;
struct Chart {
    double lat, lon, nm_per_degree;
    explicit Chart(const Simulation& s) : lat(s.map_center_lat), lon(s.map_center_lon), nm_per_degree(std::max(0.5, 60.0 * std::cos(s.map_center_lat * Pi / 180.0))) {}
    SeaUse::Point globe(double x, double y) const { return {SeaUse::wrapped(lon + x / nm_per_degree), lat + y / 60.0}; }
    double x(SeaUse::Point p) const { return SeaUse::wrapped(p.lon - lon) * nm_per_degree; }
    double y(SeaUse::Point p) const { return (p.lat - lat) * 60.0; }
};
// From 0 to 1, always the same for a ship and a question. The game's dice are for the game.
double whim(uint32_t ship, uint32_t question) {
    uint32_t n = ship * 2654435761u ^ (question + 1u) * 2246822519u;
    n ^= n >> 15; n *= 2246822519u; n ^= n >> 13; n *= 3266489917u; n ^= n >> 16;
    return static_cast<double>(n) / 4294967296.0;
}
}

void CivilSkippers::update(Simulation& sim) {
    if (!sim.sea_use || sim.sim_time < next_think_sec_) return;
    next_think_sec_ = sim.sim_time + THINK_SEC;
    for (const Entity& e : sim.entities) {
        if (e.livelihood == Livelihood::None || !e.alive || e.side != Side::Neutral || e.computer_commanded || !e.route.empty() || !e.following.empty() ||
            e.ramming_id || e.damage.bridge_out || e.aground_until_sec >= 0.0 || e.ordered_speed_kts.value_or(e.speed_kts) < 1.0) continue; // One lying still has a reason.
        if (e.livelihood == Livelihood::Fishing) fishing_boat(sim, e);
        else merchant(sim, e);
    }
}

void CivilSkippers::merchant(Simulation& sim, const Entity& e) {
    double& again = look_again_.try_emplace(e.id, 0.0).first->second;
    if (sim.sim_time < again) return;
    again = sim.sim_time + LOOK_AGAIN_SEC;
    const Chart chart(sim);
    const auto here = chart.globe(e.x_nm, e.y_nm);
    const auto lane = sim.sea_use->nearest(here);
    if (lane.nm > JOIN_NM) return; // Nothing to follow: it keeps its course.
    const auto& line = sim.sea_use->lanes[lane.lane].line;
    const double off = std::abs(std::remainder(SeaUse::bearing(line[lane.leg], line[lane.leg + 1]) - e.heading_deg, 360.0));
    const bool forward = off < 90.0;
    if (std::min(off, 180.0 - off) > JOIN_DEG) return;
    std::mt19937 dice(e.id);
    auto way = sim.sea_use->way(lane, forward, 400.0, dice);
    double sailed = 0.0;
    for (size_t i = 1; i < way.size(); ++i) sailed += SeaUse::miles(way[i - 1], way[i]);
    // On a long leg it strays a little: a point halfway, so that the line is not a ruler's.
    std::vector<SeaUse::Point> strayed{way.front()};
    for (size_t i = 1; i < way.size(); ++i) {
        if (SeaUse::miles(way[i - 1], way[i]) > 40.0 && strayed.size() + way.size() - i < MAX_ROUTE_POINTS) {
            const SeaUse::Point half{SeaUse::wrapped(way[i - 1].lon + SeaUse::wrapped(way[i].lon - way[i - 1].lon) / 2.0), (way[i - 1].lat + way[i].lat) / 2.0};
            const double nm = 0.8 + 0.7 * whim(e.id, static_cast<uint32_t>(i)), side = (SeaUse::bearing(way[i - 1], way[i]) + (whim(e.id, static_cast<uint32_t>(100 + i)) < 0.5 ? 90.0 : -90.0)) * Pi / 180.0;
            strayed.push_back(chart.globe(chart.x(half) + std::sin(side) * nm, chart.y(half) + std::cos(side) * nm));
        }
        strayed.push_back(way[i]);
    }
    way = sea_way::beside(sea_way::thinned(std::move(strayed)), 0.7 + 2.8 * whim(e.id, 0));
    // Joins the lane ahead of it, at an easy angle.
    size_t skip = 1;
    for (double ahead = 0.0; skip + 1 < way.size() && (ahead += SeaUse::miles(way[skip - 1], way[skip])) < 2.0 * lane.nm;) ++skip;
    RoutePacket route;
    route.controlled_id = e.id;
    auto last = here;
    for (size_t i = skip; i < way.size() && route.count < MAX_ROUTE_POINTS; ++i) {
        if (sim.coastline && !sea_way::clear(*sim.coastline, last, way[i])) break;
        route.x_nm[route.count] = static_cast<float>(chart.x(way[i]));
        route.y_nm[route.count++] = static_cast<float>(chart.y(way[i]));
        last = way[i];
    }
    if (!route.count) return;
    if (sailed < 399.0) { // The lane ends there, at a port. It waits for a berth instead of sailing on into the coast.
        route.orders[route.count - 1].set_speed = 1;
        route.orders[route.count - 1].hold_min = game_route::MAX_HOLD_MIN;
    }
    if (sim.order_route(Side::Neutral, route, true)) sim.log_event("DECISION: %s Mission: follows a shipping lane [NEUTRAL]", e.name);
}

void CivilSkippers::fishing_boat(Simulation& sim, const Entity& e) {
    Boat& boat = boats_[e.id];
    if (sim.sim_time < boat.again_sec) return;
    const Chart chart(sim);
    if (!boat.any || boat.leg >= boat.last) {
        // The ground is a small area to patrol (GR-038), looked for around the place where it is now.
        const double radius = 3.0 + 3.0 * whim(e.id, 7);
        const auto good = [&](SeaUse::Point p) {
            const auto depth = sim.sea_depths ? sim.sea_depths->at(p.lat, p.lon) : std::nullopt;
            return sim.sea_use->nearest(p).nm >= CLEAR_OF_LANE_NM + radius && !sim.sea_use->area_at(p, true) && (!depth || depth->from_m < FISHING_DEPTH_M) &&
                (!sim.coastline || (sea_way::open_water(*sim.coastline, p, radius + 1.0) && sea_way::clear(*sim.coastline, chart.globe(e.x_nm, e.y_nm), p)));
        };
        bool found = false;
        const double first = boat.any ? 4.0 + 5.0 * whim(e.id, 20 + boat.moves) : 0.0, turn = 360.0 * whim(e.id, 40 + boat.moves);
        for (double nm = first; !found && nm <= 45.0; nm += nm < 12.0 ? 3.0 : 6.0)
            for (int k = 0; !found && k < (nm > 0.0 ? 12 : 1); ++k) {
                const double way = (turn + 30.0 * k) * Pi / 180.0, x = e.x_nm + std::sin(way) * nm, y = e.y_nm + std::cos(way) * nm;
                if (!good(chart.globe(x, y))) continue;
                boat.ground = Strategy{};
                boat.ground.style.shape = DoctrineShape::Circle;
                boat.ground.x_nm = static_cast<float>(x); boat.ground.y_nm = static_cast<float>(y); boat.ground.radius_nm = static_cast<float>(radius);
                found = true;
            }
        if (!found) { boat.again_sec = sim.sim_time + LOOK_AGAIN_SEC; return; } // Nowhere to fish: it goes on.
        boat.any = true;
        boat.leg = static_cast<unsigned>(4.0 * whim(e.id, 60 + boat.moves));
        boat.last = boat.leg + 6 + static_cast<unsigned>(5.0 * whim(e.id, 80 + boat.moves));
        ++boat.moves;
        sim.log_event("DECISION: %s Mission: goes fishing [NEUTRAL]", e.name);
    }
    auto at = game_strategy::station(boat.ground, 0, 1, boat.leg);
    if (std::hypot(at.x - e.x_nm, at.y - e.y_nm) < 0.7) at = game_strategy::station(boat.ground, 0, 1, ++boat.leg);
    const bool trawls = game_strategy::outside_nm(boat.ground, e.x_nm, e.y_nm) <= 0.0;
    // A little off the straight line, first to one side and then to the other.
    double course = std::atan2(at.x - e.x_nm, at.y - e.y_nm) * 180.0 / Pi + 12.0 * std::sin(sim.sim_time / 900.0 + 6.28 * whim(e.id, 3));
    course = std::fmod(course + 720.0, 360.0);
    const double speed = std::min(e.max_speed_kts, trawls ? 3.0 + 1.5 * whim(e.id, 5) : 8.0);
    if (std::abs(std::remainder(course - e.ordered_heading_deg.value_or(e.heading_deg), 360.0)) < 5.0 && std::abs(speed - e.ordered_speed_kts.value_or(e.speed_kts)) < 0.5) return;
    CommandPacket order{};
    order.controlled_id = e.id;
    order.by_computer = 1; order.new_course = 1;
    order.target_heading_deg = static_cast<float>(course >= 359.99 ? 0.0 : course);
    order.target_speed_kts = static_cast<float>(speed);
    sim.queue_command(Side::Neutral, order);
}
