#pragma once
// GR-099: puts airliners on the airways: climbing out, cruising, coming down and lining up with a runway.
#include "air_use.hpp"
#include "scenario_document.hpp"
#include <random>

namespace scenario_air_traffic {

using Json = ScenarioDocument::Json;
using Place = std::array<double, 2>; // Miles from the middle of the map.

struct Order { double west = 0.0, south = 0.0, east = 0.0, north = 0.0; int flights = 0; double hours = 4.0; uint32_t seed = 1; };

inline constexpr double BEYOND_NM = 300.0;   // Flights begin and end so far outside: beyond the horizon of any radar.
inline constexpr double SHORTEST_NM = 100.0;
inline constexpr double TEN_THOUSAND_FT_M = 3048.0, SLOW_KTS = 250.0; // Below this height no faster.
inline constexpr double THREE_DEGREES_M = 97.0;                       // To the mile.
inline constexpr double FINAL_NM = 10.0;

// How each size flies. The figures of its record in the database limit it further.
struct Kind { const char* platform; double cruise_kts, highest_ft, climb_mps, landing_kts; };
inline const Kind& kind_of(AirUse::Size size) {
    static constexpr Kind Kinds[] = {{"Generic Regional Airliner", 270.0, 24000.0, 5.0, 115.0}, {"Generic Airliner", 452.0, 39000.0, 10.0, 145.0}, {"Generic Wide-Body Airliner", 488.0, 40000.0, 10.0, 150.0}};
    return Kinds[static_cast<size_t>(size)];
}

inline double apart(Place a, Place b) { return std::hypot(b[0] - a[0], b[1] - a[1]); }
inline double course(Place a, Place b) { const double d = std::atan2(b[0] - a[0], b[1] - a[1]) * 180.0 / 3.14159265358979323846; return d < 0.0 ? d + 360.0 : d; }
inline Place ahead(Place from, double course_deg, double nm) { const double r = course_deg * 3.14159265358979323846 / 180.0; return {from[0] + std::sin(r) * nm, from[1] + std::cos(r) * nm}; }

// Short flights stay lower. Eastbound at odd thousands of feet, westbound at even ones.
inline double cruise_ft(const Kind& kind, double nm, double course_deg) {
    const double most = std::clamp((nm - 40.0) / 7.0 * 1000.0, 8000.0, kind.highest_ft); // Up and down take some 7 nm for each thousand feet.
    const int thousands = static_cast<int>(most / 1000.0);
    return ((thousands % 2 == 1) == (course_deg < 180.0) ? thousands : thousands - 1) * 1000.0;
}

// The course of the runway to use: into the wind; without wind the one that lies best for whoever comes or goes this way.
inline double runway_course(const AirUse::Airport& airport, double way_deg, std::optional<double> wind_from_deg) {
    if (airport.runways.empty()) return way_deg;
    const double one = airport.runways.front().heading_deg, wanted = wind_from_deg.value_or(way_deg);
    return std::abs(std::remainder(one - wanted, 360.0)) <= 90.0 ? one : std::fmod(one + 180.0, 360.0);
}

struct Step { Place at{}; std::optional<double> altitude_m, speed_kts; }; // Ordered there.
struct Flight { Place from{}; double altitude_m = 0.0, speed_kts = 0.0; std::vector<Step> steps; };

// The whole flight from one airport to the other. Nothing where the map cannot show it: across its edge, or too short.
inline std::optional<Flight> plan(const AirUse& use, const AirUse::Chart& chart, const AirUse::Route& route, bool forward, std::optional<double> wind_from_deg) {
    const auto& a = use.airports[forward ? route.from : route.to];
    const auto& b = use.airports[forward ? route.to : route.from];
    const Kind& kind = kind_of(route.size);
    const double straight = AirUse::miles(a.at, b.at);
    if (straight < SHORTEST_NM) return std::nullopt;
    const double high = cruise_ft(kind, straight, AirUse::bearing(a.at, b.at)) * 0.3048;
    const auto airway = use.airways.way(a.at, b.at, high >= Airways::HIGH_FROM_M ? Airways::High : Airways::Low);
    std::vector<Place> way;
    std::vector<double> sum{0.0};
    for (size_t i = 0; i < airway.size(); ++i) {
        way.push_back(chart.place(airway[i]));
        if (i == 0) continue;
        const double leg = apart(way[i - 1], way[i]);
        if (leg > 1500.0) return std::nullopt;
        sum.push_back(sum.back() + leg);
    }
    const double nm = sum.back();
    const auto at = [&](double s) {
        const size_t i = std::clamp<size_t>(static_cast<size_t>(std::upper_bound(sum.begin(), sum.end(), s) - sum.begin()), 1, sum.size() - 1);
        const double part = std::clamp((s - sum[i - 1]) / std::max(1e-6, sum[i] - sum[i - 1]), 0.0, 1.0);
        return Place{way[i - 1][0] + part * (way[i][0] - way[i - 1][0]), way[i - 1][1] + part * (way[i][1] - way[i - 1][1])};
    };
    const double middle = std::min(high, TEN_THOUSAND_FT_M), slow = std::min(kind.cruise_kts, SLOW_KTS);

    Flight f;
    f.from = way.front(); f.altitude_m = a.elevation_m + 150.0; f.speed_kts = kind.landing_kts * 1.1;
    const double out = runway_course(a, course(way[0], at(30.0)), wind_from_deg);
    const double climb = 4.0 + (middle - f.altitude_m) / kind.climb_mps * slow / 3600.0; // Where it is through 10,000 ft.
    const double down = nm - 30.0 - (high - middle) / THREE_DEGREES_M;                    // Where it starts down.
    f.steps.push_back({ahead(way.front(), out, 4.0), middle, slow});
    f.steps.push_back({at(std::min(climb, nm / 3.0)), high, kind.cruise_kts});
    const double first = std::min(climb, nm / 3.0), last = std::max(down, first + 5.0);
    for (size_t i = 1; i + 1 < way.size(); ++i) if (sum[i] > first + 5.0 && sum[i] < last - 5.0) f.steps.push_back({way[i], {}, {}}); // The waypoints of its airways.
    f.steps.push_back({at(last), middle, {}});
    // Down to 3,000 ft or so above the field, then along the runway's line.
    const double coming = course(at(nm - 30.0), way.back()), in = runway_course(b, coming, wind_from_deg), off = std::remainder(in - coming, 360.0);
    f.steps.push_back({at(std::max(last + 5.0, nm - 30.0)), b.elevation_m + FINAL_NM * THREE_DEGREES_M, slow});
    const Place fix = ahead(way.back(), in + 180.0, FINAL_NM);
    if (std::abs(off) > 100.0) f.steps.push_back({ahead(way.back(), in + (off > 0.0 ? 90.0 : -90.0), 6.0), {}, {}}); // Past the field first, on the side it comes from.
    f.steps.push_back({fix, b.elevation_m + 5.0 * THREE_DEGREES_M, kind.landing_kts * 1.2});
    f.steps.push_back({ahead(way.back(), in + 180.0, 5.0), b.elevation_m + 2.5 * THREE_DEGREES_M, kind.landing_kts});
    f.steps.push_back({ahead(way.back(), in + 180.0, 2.5), b.elevation_m + 30.0, {}});
    f.steps.push_back({way.back(), {}, {}});
    return f;
}

// Where a flight is, every ten seconds, and what it is flying towards.
struct Moment { double sec = 0.0; Place at{}; double altitude_m = 0.0, speed_kts = 0.0; size_t next = 0; double ordered_m = 0.0; };
inline std::vector<Moment> fly(const Flight& f, const Kind& kind) {
    constexpr double DT = 10.0;
    std::vector<Moment> log;
    Moment now{0.0, f.from, f.altitude_m, f.speed_kts, 0, f.altitude_m};
    while (now.next < f.steps.size() && now.sec < 24.0 * 3600.0) {
        log.push_back(now);
        double left = now.speed_kts * DT / 3600.0;
        while (now.next < f.steps.size()) {
            const Step& step = f.steps[now.next];
            const double nm = apart(now.at, step.at);
            if (nm > left) { now.at = ahead(now.at, course(now.at, step.at), left); break; }
            left -= nm; now.at = step.at;
            if (step.altitude_m) now.ordered_m = *step.altitude_m;
            if (step.speed_kts) now.speed_kts = *step.speed_kts;
            ++now.next;
        }
        const double rate = now.ordered_m > now.altitude_m ? kind.climb_mps : kind.climb_mps * 1.5;
        now.altitude_m += std::clamp(now.ordered_m - now.altitude_m, -rate * DT, rate * DT);
        now.sec += DT;
    }
    log.push_back(now);
    return log;
}

// Fewer points: those with orders stay, of the others first those that hardly change the way go.
inline void thin(std::vector<Step>& steps, size_t most) {
    const auto off = [&](size_t i) {
        const Place a = steps[i - 1].at, b = steps[i + 1].at, p = steps[i].at;
        const double long_nm = apart(a, b);
        return long_nm < 0.01 ? apart(a, p) : std::abs((b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])) / long_nm;
    };
    while (steps.size() > 2) {
        size_t least = 0;
        double nm = 1e18;
        for (size_t i = 1; i + 1 < steps.size(); ++i)
            if (!steps[i].altitude_m && !steps[i].speed_kts) if (const double here = off(i); here < nm) { nm = here; least = i; }
        if (!least || (nm > 0.3 && steps.size() <= most)) return;
        steps.erase(steps.begin() + static_cast<std::ptrdiff_t>(least));
    }
}

inline int add(ScenarioDocument& document, const std::map<int, scenario_files::Platform>& catalog, const AirUse& use, const Order& order) {
    const AirUse::Chart chart{document.center_lat(), document.center_lon()};
    std::mt19937 dice(order.seed);
    const auto chance = [&](double low, double high) { return low + (high - low) * static_cast<double>(dice()) / 4294967296.0; };
    const auto within = [&](Place p, double more) { return p[0] >= order.west - more && p[0] <= order.east + more && p[1] >= order.south - more && p[1] <= order.north + more; };
    const auto platform = [&](const Kind& kind) {
        const scenario_files::Platform* found = nullptr;
        for (const auto& [id, p] : catalog) if (p.name == kind.platform) found = &p;
        return found;
    };
    std::optional<double> wind;
    if (const Json environment = document.root().value("environment", Json::object()); environment.contains("wind_from_deg")) wind = environment["wind_from_deg"].get<double>();

    // Every route over the area, by how many airlines fly it.
    std::vector<std::pair<size_t, double>> over;
    double weight = 0.0;
    for (size_t i = 0; i < use.routes.size(); ++i) {
        const auto& line = use.routes[i].line;
        bool crosses = false;
        for (size_t k = 0; k + 1 < line.size() && !crosses; ++k) {
            const Place a = chart.place(line[k]), b = chart.place(line[k + 1]);
            if (apart(a, b) > 1500.0) continue;
            for (int part = 0; part <= 12 && !crosses; ++part) crosses = within({a[0] + (b[0] - a[0]) * part / 12.0, a[1] + (b[1] - a[1]) * part / 12.0}, 0.0);
        }
        if (crosses) over.push_back({i, weight += use.routes[i].airlines});
    }
    std::set<std::string> used;
    for (const auto& unit : document.root()["units"]) used.insert(unit.value("name", std::string{}));
    int added = 0;
    for (int tries = 0; added < order.flights && !over.empty() && tries < order.flights * 20; ++tries) {
        const double pick = chance(0.0, weight);
        const auto& route = use.routes[std::lower_bound(over.begin(), over.end(), pick, [](const auto& r, double w) { return r.second < w; })->first];
        const bool forward = dice() & 1u;
        const Kind& kind = kind_of(route.size);
        const auto* aircraft = platform(kind);
        const auto flight = plan(use, chart, route, forward, wind);
        if (!aircraft || !flight) continue;
        const auto log = fly(*flight, kind);
        // It is over the area at a moment of the scenario, any moment as likely as another.
        const auto inside = [&](double more) { return std::find_if(log.begin(), log.end(), [&](const Moment& m) { return within(m.at, more); }); };
        const auto enters = inside(0.0);
        if (enters == log.end()) continue;
        const auto leaves = std::find_if(enters, log.end(), [&](const Moment& m) { return !within(m.at, 0.0); });
        const double there = chance(enters->sec, std::prev(leaves)->sec), takes_off = chance(0.0, order.hours * 3600.0) - there;
        auto begin = inside(BEYOND_NM);
        while (begin + 1 != log.end() && takes_off + begin->sec < 0.0) ++begin;
        const auto end = std::find_if(begin, log.end(), [&](const Moment& m) { return !within(m.at, BEYOND_NM); });
        if (std::distance(begin, end) < 30) continue; // It has as good as landed.
        std::vector<Step> steps;
        const Place next = flight->steps[begin->next].at;
        if (std::abs(begin->ordered_m - begin->altitude_m) > 1.0 && apart(begin->at, next) > 3.0) steps.push_back({ahead(begin->at, course(begin->at, next), 1.0), begin->ordered_m, {}});
        const size_t until = end == log.end() ? flight->steps.size() : end->next;
        steps.insert(steps.end(), flight->steps.begin() + static_cast<std::ptrdiff_t>(begin->next), flight->steps.begin() + static_cast<std::ptrdiff_t>(until));
        if (end != log.end()) steps.push_back({end->at, {}, {}}); // Out of the picture.
        thin(steps, MAX_ROUTE_POINTS);
        std::vector<Json> points;
        for (const auto& [at, altitude, speed] : steps) {
            RouteOrders o{};
            if (altitude) { o.set_elevation = 1; o.elevation_m = static_cast<float>(std::round(*altitude)); }
            if (speed) { o.set_speed = 1; o.speed_kts = static_cast<float>(std::round(std::min(*speed, aircraft->max_speed_kts))); }
            points.push_back(game_route::write<Json>(at[0], at[1], o));
        }
        if (points.empty() || points.size() > MAX_ROUTE_POINTS) continue;

        std::string name;
        do name = "Flight " + std::to_string(100 + dice() % 8900); while (!used.insert(name).second);
        Json& unit = *document.unit(document.add(*aircraft, "NEUTRAL", begin->at[0], begin->at[1]));
        unit["name"] = name;
        ScenarioDocument::set_elevation(unit, PlatformDomain::Air, std::round(begin->altitude_m));
        ScenarioDocument::set_speed(unit, std::round(std::min(begin->speed_kts, aircraft->max_speed_kts)));
        ScenarioDocument::set_course(unit, std::round(begin == log.begin() ? course(begin->at, flight->steps.front().at) : course(begin->at, next)));
        unit["route"] = points;
        const auto& a = use.airports[forward ? route.from : route.to];
        const auto& b = use.airports[forward ? route.to : route.from];
        unit["voyage"] = {{"from", a.city}, {"to", b.city}};
        unit["flight_plan"] = Json::object({{"departs_min", std::round(std::max(0.0, takes_off + begin->sec) / 6.0) / 10.0}});
        ++added;
    }
    return added;
}

} // namespace scenario_air_traffic
