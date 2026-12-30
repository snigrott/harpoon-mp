#pragma once
// GR-099: airports, their runways and who flies between them, from maps/regional/air_use.json, and the airways they use.
// What sea_use.hpp is for ships. For the map, for making scenarios, and for telling an airliner by the way it flies.
#include "airways.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

class AirUse {
public:
    static constexpr const char* MAP_FILE = "maps/regional/air_use.json";
    using Point = globe::Point;
    struct Runway { double heading_deg = 0.0, length_m = 0.0; }; // Of one end; the other is opposite.
    struct Airport {
        std::string code, name, city;
        Point at;
        double elevation_m = 0.0;
        std::vector<Runway> runways; // The longest first.
        bool military = false;
        int traffic = 0;             // Airlines over all its routes.
    };
    enum class Size : uint8_t { Propeller, Narrow, Wide };
    struct Route {
        size_t from = 0, to = 0;
        int airlines = 1;
        Size size = Size::Narrow;
        std::vector<Point> line; // The great circle, not the way flown: see way(). Longitudes go on past 180 rather than jump.
        Point low{360.0, 90.0}, high{-360.0, -90.0};
        std::array<double, 3> pole{}; // Of the great circle, for how far off it somebody is.
    };
    // How a flight looks from outside. Either may be missing.
    struct Pattern { const Airways::Segment* airway = nullptr; const Route* route = nullptr; const Airport* airport = nullptr; explicit operator bool() const { return airway || route || airport; } };

    bool load(const std::filesystem::path& path, std::string& error) {
        try {
            std::ifstream input(path);
            if (!input) throw std::runtime_error("cannot open " + path.string());
            const auto root = nlohmann::json::parse(input);
            AirUse next;
            for (const auto& entry : root.at("airports")) {
                Airport a{entry.at("code").get<std::string>(), entry.at("name").get<std::string>(), entry.at("city").get<std::string>(),
                    {entry.at("at").at(0).get<double>() / 1000.0, entry.at("at").at(1).get<double>() / 1000.0}, entry.at("elevation_m").get<double>(), {}, entry.value("military", false), 0};
                if (std::abs(a.at.lon) > 180.0 || std::abs(a.at.lat) > 90.0) throw std::runtime_error("a coordinate is out of range: " + a.code);
                for (const auto& r : entry.at("runways")) a.runways.push_back({r.at(0).get<double>(), r.at(1).get<double>()});
                next.airports.push_back(std::move(a));
            }
            for (const auto& entry : root.at("routes")) {
                Route r;
                r.from = entry.at(0).get<size_t>(); r.to = entry.at(1).get<size_t>(); r.airlines = entry.at(2).get<int>();
                const int size = entry.at(3).get<int>();
                if (r.from >= next.airports.size() || r.to >= next.airports.size() || r.from == r.to || size < 0 || size > 2) throw std::runtime_error("a route is wrong");
                r.size = static_cast<Size>(size);
                Airport &a = next.airports[r.from], &b = next.airports[r.to];
                a.traffic += r.airlines; b.traffic += r.airlines;
                r.line = great_circle(a.at, b.at);
                for (const Point& p : r.line) {
                    r.low = {std::min(r.low.lon, p.lon), std::min(r.low.lat, p.lat)};
                    r.high = {std::max(r.high.lon, p.lon), std::max(r.high.lat, p.lat)};
                }
                r.pole = globe::cross(globe::unit(a.at), globe::unit(b.at));
                const double length = std::sqrt(globe::dot(r.pole, r.pole));
                if (length > 0.0) for (double& v : r.pole) v /= length;
                next.routes.push_back(std::move(r));
            }
            next.airways.load(path.parent_path() / std::filesystem::path(Airways::MAP_FILE).filename());
            *this = std::move(next);
            return true;
        } catch (const std::exception& e) {
            error = e.what();
            return false;
        }
    }
    bool loaded() const { return !airports.empty(); }

    std::vector<Airport> airports;
    std::vector<Route> routes;
    Airways airways;

    // ---- The globe ----

    static double wrapped(double degrees) { return globe::wrapped(degrees); }
    static double miles(Point a, Point b) { return globe::miles(a, b); }
    static double bearing(Point a, Point b) { return globe::bearing(a, b); }
    static std::vector<Point> great_circle(Point a, Point b) { return globe::great_circle(a, b); }

    // The flat map of a game around its middle, in miles.
    struct Chart {
        double lat = 0.0, lon = 0.0;
        double per_degree() const { return std::max(0.5, 60.0 * std::cos(lat * Radian)); }
        Point point(double x_nm, double y_nm) const { return {wrapped(lon + x_nm / per_degree()), lat + y_nm / 60.0}; }
        std::array<double, 2> place(Point p) const { return {wrapped(p.lon - lon) * per_degree(), (p.lat - lat) * 60.0}; }
    };

    // ---- Questions ----

    const Airport* airport_near(Point p, double nm, bool with_airlines = false) const {
        const Airport* best = nullptr;
        for (const Airport& a : airports) {
            if ((with_airlines && a.traffic == 0) || std::abs(a.at.lat - p.lat) * 60.0 > nm) continue;
            if (const double off = miles(p, a.at); off <= nm) { nm = off; best = &a; }
        }
        return best;
    }

    // Does somebody fly as airliners do: high and steadily along an airway, or down to an airport or up from it?
    // Asked with what is known of a contact, never with what it is. Many radars do not
    // tell the height: then only somebody at airliner speed on an airway counts, nobody near an airport.
    Pattern flown_by(Point at, double course_deg, double speed_kts, std::optional<double> altitude_m) const {
        const auto turned = [&](double way) { return std::abs(std::remainder(way - course_deg, 360.0)); };
        if (altitude_m.value_or(CRUISE_FROM_M) >= CRUISE_FROM_M && speed_kts >= CRUISE_KTS[0] && speed_kts <= CRUISE_KTS[1]) {
            if (const auto* airway = airways.near(at, OFF_ROUTE_NM, Airways::High, course_deg, OFF_COURSE_DEG)) return {airway, nullptr, nullptr};
            // Far from any airway, over the oceans, they fly straight from one side to the other.
            const auto here = globe::unit(at);
            const bool charted = airways.near(at, UNCHARTED_NM, Airways::High) != nullptr;
            const Route* best = nullptr;
            double least = std::sin(OFF_ROUTE_NM / 60.0 * Radian);
            if (!charted) for (const Route& r : routes) {
                if (at.lat < r.low.lat - 0.2 || at.lat > r.high.lat + 0.2) continue;
                const double off = std::abs(globe::dot(here, r.pole));
                if (off > least) continue;
                const Point a = airports[r.from].at, b = airports[r.to].at;
                if (miles(at, a) + miles(at, b) > miles(a, b) + 2.0 * OFF_ROUTE_NM) continue; // Beyond one of its ends.
                if (turned(bearing(at, a)) > OFF_COURSE_DEG && turned(bearing(at, b)) > OFF_COURSE_DEG) continue;
                least = off; best = &r;
            }
            if (best) return {nullptr, best, nullptr};
        }
        if (!altitude_m || speed_kts < TERMINAL_KTS[0] || speed_kts > TERMINAL_KTS[1]) return {};
        if (*altitude_m < SLOW_BELOW_M && speed_kts > SLOW_KTS) return {};
        for (const Airport& a : airports) {
            if (a.traffic == 0 || std::abs(a.at.lat - at.lat) * 60.0 > TERMINAL_NM) continue;
            const double nm = miles(at, a.at), height = *altitude_m - a.elevation_m;
            if (nm < 1.0 || nm > TERMINAL_NM || height < nm * SLOPE_M_PER_NM[0] || height > nm * SLOPE_M_PER_NM[1] + 600.0) continue;
            const double to = bearing(at, a.at);
            if (turned(to) <= TERMINAL_COURSE_DEG || turned(to + 180.0) <= TERMINAL_COURSE_DEG) return {nullptr, nullptr, &a};
        }
        return {};
    }

    static constexpr double CRUISE_FROM_M = 6000.0, OFF_ROUTE_NM = 5.0, OFF_COURSE_DEG = 8.0, UNCHARTED_NM = 60.0;
    static constexpr double CRUISE_KTS[2] = {330.0, 530.0};
    static constexpr double TERMINAL_NM = 45.0, TERMINAL_COURSE_DEG = 12.0;
    static constexpr double SLOW_BELOW_M = 3200.0, SLOW_KTS = 300.0; // Below 10,000 ft no faster than 250 kt by the instrument.
    static constexpr double TERMINAL_KTS[2] = {110.0, 460.0};
    static constexpr double SLOPE_M_PER_NM[2] = {30.0, 200.0}; // Three degrees are 97 m to the mile.

private:
    static constexpr double Radian = globe::Radian;
};
