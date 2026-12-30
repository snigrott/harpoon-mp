#pragma once
// GR-095: puts merchants on the shipping lanes and fishing boats beside them, and sends ships along a lane.
#include "game_coastline.hpp"
#include "game_sea_depth.hpp"
#include "scenario_document.hpp"
#include "sea_use.hpp"
#include <random>

namespace scenario_shipping {

using Json = ScenarioDocument::Json;
struct Sea { const SeaUse& use; const Coastline& coast; const SeaDepths* depths = nullptr; }; // Without depths boats fish anywhere.
struct Order { double west = 0.0, south = 0.0, east = 0.0, north = 0.0; int merchants = 0, fishing = 0; uint32_t seed = 1; }; // The area in nm from the middle of the map.
struct Added { int merchants = 0, fishing = 0; };

inline constexpr double ROUTE_NM = 500.0;      // More than a day for a merchant.
inline constexpr double CONVOY_NM = 1500.0;
inline constexpr double FISHING_LANE_NM = 8.0; // Boats keep so far from a lane.
inline constexpr double SHORE_NM = 2.0;
inline constexpr double FISHING_DEPTH_M = 600.0;

struct Chart { // Between the scenario's miles and the globe.
    double lat, lon, nm_per_degree;
    Chart(double latitude, double longitude) : lat(latitude), lon(longitude), nm_per_degree(std::max(0.5, 60.0 * std::cos(latitude * 3.14159265358979323846 / 180.0))) {}
    explicit Chart(const ScenarioDocument& d) : Chart(d.center_lat(), d.center_lon()) {}
    ScenarioDocument::Place place(SeaUse::Point p) const { return {SeaUse::wrapped(p.lon - lon) * nm_per_degree, (p.lat - lat) * 60.0}; }
    SeaUse::Point point(double x, double y) const { return {SeaUse::wrapped(lon + x / nm_per_degree), lat + y / 60.0}; }
};

inline bool clear(const Coastline& coast, SeaUse::Point a, SeaUse::Point b) {
    // In short pieces: the coastline is made for those.
    const int pieces = std::max(1, static_cast<int>(std::ceil(SeaUse::miles(a, b) / 20.0)));
    const double dlon = SeaUse::wrapped(b.lon - a.lon) / pieces, dlat = (b.lat - a.lat) / pieces;
    for (int i = 0; i < pieces; ++i)
        if (coast.shore_between(a.lat + i * dlat, a.lon + i * dlon, a.lat + (i + 1) * dlat, a.lon + (i + 1) * dlon)) return false;
    return true;
}
inline bool open_water(const Coastline& coast, SeaUse::Point p, double nm) {
    if (coast.is_land(p.lat, p.lon)) return false;
    const double lat = nm / 60.0, lon = lat / std::max(0.05, std::cos(p.lat * 3.14159265358979323846 / 180.0));
    return !coast.shore_between(p.lat - lat, p.lon - lon, p.lat + lat, p.lon + lon) && !coast.shore_between(p.lat - lat, p.lon + lon, p.lat + lat, p.lon - lon);
}

// The same way so many miles to the right, as ships pass each other.
inline std::vector<SeaUse::Point> beside(const std::vector<SeaUse::Point>& way, double nm) {
    std::vector<SeaUse::Point> result;
    for (size_t i = 0; i < way.size(); ++i) {
        const double before = SeaUse::bearing(way[i ? i - 1 : 0], way[i ? i : 1]), after = i + 1 < way.size() ? SeaUse::bearing(way[i], way[i + 1]) : before;
        const double right = (before + std::remainder(after - before, 360.0) / 2.0 + 90.0) * 3.14159265358979323846 / 180.0;
        result.push_back({SeaUse::wrapped(way[i].lon + std::sin(right) * nm / 60.0 / std::max(0.05, std::cos(way[i].lat * 3.14159265358979323846 / 180.0))), way[i].lat + std::cos(right) * nm / 60.0});
    }
    return result;
}
// Fewer points, none of them more than a mile or two off. At most as many as a route may have, without the start.
inline std::vector<SeaUse::Point> thinned(std::vector<SeaUse::Point> way) {
    const auto off = [&](size_t i) { // How far the middle one of three lies from the straight way.
        const double a = SeaUse::bearing(way[i - 1], way[i]), b = SeaUse::bearing(way[i - 1], way[i + 1]);
        return std::abs(std::sin((a - b) * 3.14159265358979323846 / 180.0)) * SeaUse::miles(way[i - 1], way[i]);
    };
    while (way.size() > 2) {
        size_t least = 1;
        for (size_t i = 2; i + 1 < way.size(); ++i) if (off(i) < off(least)) least = i;
        if (off(least) > 0.5) break;
        way.erase(way.begin() + static_cast<std::ptrdiff_t>(least));
    }
    if (way.size() > MAX_ROUTE_POINTS + 1) way.resize(MAX_ROUTE_POINTS + 1);
    return way;
}
inline void set_way(Json& unit, const Chart& chart, const std::vector<SeaUse::Point>& way, bool repeat = false) {
    for (const char* key : {"route", "route_repeat", "follow"}) unit.erase(key);
    for (size_t i = 1; i < way.size(); ++i) {
        const auto at = chart.place(way[i]);
        unit["route"].push_back(game_route::write<Json>(static_cast<float>(at.x), static_cast<float>(at.y), RouteOrders{}));
    }
    if (repeat) unit["route_repeat"] = true;
    ScenarioDocument::set_course(unit, std::round(SeaUse::bearing(way[0], way[1])));
}

// A port that a ship on this lane may be bound for, or come from if asked backwards. Empty if there is none.
inline std::string voyage_end(const SeaUse& use, const SeaUse::OnLane& from, bool forward, std::mt19937& dice) {
    const auto ports = use.ports_along(use.way(from, forward, 12000.0, dice, SeaUse::Canal), 80.0);
    double all = 0.0;
    for (const auto& [port, likely] : ports) all += likely;
    double pick = all * static_cast<double>(dice()) / 4294967296.0;
    for (const auto& [port, likely] : ports) if ((pick -= likely) < 0.0) return port->name;
    return {};
}
// The main port a lane leads to within a few days, for a menu.
inline std::string leads_to(const SeaUse& use, const SeaUse::OnLane& from, bool forward, uint32_t seed) {
    std::mt19937 dice(seed);
    const auto ports = use.ports_along(use.way(from, forward, CONVOY_NM, dice), 80.0);
    const auto best = std::max_element(ports.begin(), ports.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    return best == ports.end() ? std::string{} : best->first->name;
}

// A route for a ship along a lane. It joins the lane ahead of the nearest place. Empty when land is in the way.
inline std::vector<SeaUse::Point> along(const Sea& sea, SeaUse::Point ship, const SeaUse::OnLane& lane, bool forward, uint32_t seed) {
    std::mt19937 dice(seed);
    auto way = sea.use.way(lane, forward, CONVOY_NM, dice);
    if (way.size() < 2) return {};
    if (lane.nm > 0.5) {
        std::mt19937 same(seed);
        const auto start = sea.use.way(lane, forward, lane.nm, same); // Joins at half a right angle.
        double sailed = 0.0;
        size_t skip = 1;
        while (skip < way.size() && (sailed += SeaUse::miles(way[skip - 1], way[skip])) <= lane.nm) ++skip;
        way.erase(way.begin(), way.begin() + static_cast<std::ptrdiff_t>(skip));
        way.insert(way.begin(), start.back());
        way.insert(way.begin(), ship);
    } else way.front() = ship;
    way = thinned(std::move(way));
    size_t reach = 1;
    while (reach < way.size() && clear(sea.coast, way[reach - 1], way[reach])) ++reach;
    way.resize(reach);
    return way.size() < 2 ? std::vector<SeaUse::Point>{} : way;
}

inline Added add(ScenarioDocument& document, const std::map<int, scenario_files::Platform>& catalog, const Sea& sea, const Order& order) {
    struct Kind { const char* type; const char* title; double low, high; int share; }; // Speeds they keep at sea.
    static constexpr Kind Kinds[] = {{"Bulk Carrier", "MV", 11.0, 13.5, 30}, {"Large Container Ship", "MV", 15.0, 19.0, 25}, {"Large Oil Tanker", "MT", 11.0, 13.5, 15},
        {"Product Tanker", "MT", 11.0, 13.5, 20}, {"Coastal Cargo Ship", "MV", 9.0, 12.0, 10}};
    static constexpr const char* Names[] = {"Aldebaran", "Amber Star", "Antares", "Arcadia", "Astrid", "Atlas Trader", "Aurora", "Bellatrix", "Blue Heron", "Boreas", "Calypso", "Canopus",
        "Caspian Dawn", "Celeste", "Coral Bay", "Corona", "Delphine", "Dorado", "Eastern Pearl", "Eleni", "Emerald", "Estrella", "Fortuna", "Galatea", "Golden Dawn", "Halcyon", "Harmony",
        "Helena", "Horizon", "Iris", "Island Trader", "Jade", "Juno", "Kestrel", "Leda", "Lorelei", "Lucky Star", "Lyra", "Magnolia", "Marigold", "Meridian", "Mimosa", "Mira", "Nadia",
        "Neptune", "Nerissa", "Northern Light", "Ocean Rose", "Olympia", "Orchid", "Orion", "Pacific Jewel", "Pandora", "Pegasus", "Petrel", "Phoenix", "Polaris", "Rosalind", "Sagitta",
        "Sapphire", "Selene", "Silver Wave", "Sirius", "Southern Cross", "Stella", "Sunrise", "Tamar", "Theresa", "Titania", "Trident", "Triton", "Ulysses", "Urania", "Valiant", "Vega",
        "Venus", "Vesta", "Victoria", "Viola", "Zephyr"};
    const auto platform = [&](const std::string& type) {
        const scenario_files::Platform* found = nullptr;
        for (const auto& [id, p] : catalog) if (p.name == "Generic " + type) found = &p;
        return found;
    };
    const Chart chart(document);
    std::mt19937 dice(order.seed);
    const auto chance = [&](double low, double high) { return low + (high - low) * static_cast<double>(dice()) / 4294967296.0; };
    const auto in_area = [&](ScenarioDocument::Place p) { return p.x >= order.west && p.x <= order.east && p.y >= order.south && p.y <= order.north; };
    std::vector<ScenarioDocument::Place> taken;
    std::set<std::string> used;
    for (const auto& unit : document.root()["units"]) {
        if (ScenarioDocument::domain(unit, catalog) != PlatformDomain::Air) taken.push_back(document.place(unit));
        used.insert(unit.value("name", std::string{}));
    }
    const auto room = [&](ScenarioDocument::Place p, double nm) { return std::none_of(taken.begin(), taken.end(), [&](const auto& t) { return std::hypot(t.x - p.x, t.y - p.y) < nm; }); };
    const auto put = [&](const scenario_files::Platform& kind, const char* title, ScenarioDocument::Place at, double knots) -> Json& {
        std::string name = std::string(title) + " " + Names[dice() % std::size(Names)];
        for (int n = 2; !used.insert(name).second; ++n) name = std::string(title) + " " + Names[dice() % std::size(Names)] + (n > 12 ? " " + std::to_string(n) : "");
        Json& unit = *document.unit(document.add(kind, "NEUTRAL", at.x, at.y));
        unit["name"] = name;
        ScenarioDocument::set_speed(unit, std::round(std::min(knots, kind.max_speed_kts) * 10.0) / 10.0);
        taken.push_back(at);
        return unit;
    };
    Added added;

    // Every two miles of lane in the area is a place to start; busy lanes count more often.
    std::vector<std::pair<SeaUse::OnLane, double>> places;
    double weight = 0.0;
    for (size_t i = 0; i < sea.use.lanes.size(); ++i) {
        const auto& lane = sea.use.lanes[i];
        const double busy = lane.kind == SeaUse::LaneKind::Major ? 4.0 : lane.kind == SeaUse::LaneKind::Recommended ? 3.0 : lane.kind == SeaUse::LaneKind::Minor ? 1.0 : 2.0;
        for (size_t leg = 0; leg + 1 < lane.line.size(); ++leg) {
            const auto a = lane.line[leg], b = lane.line[leg + 1];
            const int steps = std::max(1, static_cast<int>(SeaUse::miles(a, b) / 2.0));
            for (int k = 0; k < steps; ++k) {
                const double part = (k + 0.5) / steps;
                const SeaUse::Point at{SeaUse::wrapped(a.lon + part * SeaUse::wrapped(b.lon - a.lon)), a.lat + part * (b.lat - a.lat)};
                if (!in_area(chart.place(at)) || sea.use.area_at(at, true)) continue;
                places.push_back({{i, leg, part, 0.0, at}, weight += busy});
            }
        }
    }
    int shares = 0;
    for (const auto& kind : Kinds) shares += kind.share;
    for (int tries = 0; added.merchants < order.merchants && !places.empty() && tries < order.merchants * 40; ++tries) {
        const double pick = chance(0.0, weight);
        const auto& start = std::lower_bound(places.begin(), places.end(), pick, [](const auto& p, double w) { return p.second < w; })->first;
        const bool forward = dice() & 1u;
        // Most keep a mile or two to the right of the middle, a few much farther.
        const double aside = tries < order.merchants * 20 ? 0.7 + std::abs(std::normal_distribution<double>(0.0, 1.8)(dice)) : 0.4;
        auto way = sea.use.way(start, forward, ROUTE_NM, dice);
        if (way.size() < 2) continue;
        way = beside(thinned(std::move(way)), aside);
        const auto at = chart.place(way.front());
        if (!in_area(at) || !room(at, 1.5) || !open_water(sea.coast, way.front(), 0.5) || sea.use.area_at(way.front(), true)) continue;
        size_t reach = 1;
        while (reach < way.size() && clear(sea.coast, way[reach - 1], way[reach])) ++reach;
        double sailed = 0.0;
        for (size_t i = 1; i < reach; ++i) sailed += SeaUse::miles(way[i - 1], way[i]);
        const bool ends = reach == way.size() && sailed < ROUTE_NM - 1.0; // The lane does, at a port.
        if (reach < way.size() && sailed < ROUTE_NM / 2.0) continue;
        way.resize(reach);
        int share = static_cast<int>(dice() % static_cast<unsigned>(shares));
        const Kind* kind = Kinds;
        while (share >= kind->share) { share -= kind->share; ++kind; }
        const auto* ship = platform(kind->type);
        if (!ship) break;
        const std::string to = voyage_end(sea.use, start, forward, dice), from = voyage_end(sea.use, start, !forward, dice);
        Json& unit = put(*ship, kind->title, at, chance(kind->low, kind->high));
        set_way(unit, chart, way);
        if (ends) { // It waits there instead of sailing on into the coast.
            RouteOrders stop{};
            stop.set_speed = 1;
            stop.hold_min = game_route::MAX_HOLD_MIN;
            const auto last = chart.place(way.back());
            unit["route"].back() = game_route::write<Json>(static_cast<float>(last.x), static_cast<float>(last.y), stop);
        }
        if (!from.empty() && from != to) unit["voyage"]["from"] = from;
        if (!to.empty()) unit["voyage"]["to"] = to;
        ++added.merchants;
    }

    const auto* trawler = platform("Fishing Trawler");
    for (int tries = 0; trawler && added.fishing < order.fishing && tries < order.fishing * 200; ++tries) {
        const ScenarioDocument::Place at{chance(order.west, order.east), chance(order.south, order.north)};
        // Up and down a long narrow box, as with a net.
        const double course = chance(0.0, 6.28318), length = chance(5.0, 9.0), width = chance(1.2, 2.5);
        const double ux = std::sin(course), uy = std::cos(course);
        std::vector<SeaUse::Point> way;
        for (const auto& [ahead, side] : {std::pair{0.0, 0.0}, std::pair{length, 0.0}, std::pair{length, width}, std::pair{0.0, width}, std::pair{0.0, 0.0}})
            way.push_back(chart.point(at.x + ux * ahead + uy * side, at.y + uy * ahead - ux * side));
        const bool good = room(at, 2.0) && std::all_of(way.begin(), way.end(), [&](SeaUse::Point p) {
            const auto depth = sea.depths ? sea.depths->at(p.lat, p.lon) : std::nullopt;
            return std::abs(p.lat) < 85.0 && open_water(sea.coast, p, SHORE_NM) && !sea.use.area_at(p, true) && sea.use.nearest(p).nm >= FISHING_LANE_NM && (!depth || depth->from_m < FISHING_DEPTH_M);
        }) && clear(sea.coast, way[0], way[1]) && clear(sea.coast, way[1], way[2]) && clear(sea.coast, way[2], way[3]);
        if (!good) continue;
        Json& unit = put(*trawler, "FV", at, chance(3.0, 4.5));
        set_way(unit, chart, way, true);
        const auto* port = sea.use.port_near(way.front(), 200.0);
        if (port) unit["voyage"]["from"] = port->name;
        unit["voyage"]["to"] = "Fishing grounds";
        ++added.fishing;
    }
    return added;
}
}
