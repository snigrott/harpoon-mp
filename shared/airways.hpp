#pragma once
// GR-099: the airways of the world, from maps/regional/airways.json, and the way a flight takes along them.
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <queue>
#include <string>
#include <vector>

// Places on the globe.
namespace globe {
inline constexpr double Radian = 3.14159265358979323846 / 180.0;
struct Point { double lon = 0.0, lat = 0.0; };
using Vector = std::array<double, 3>;
inline Vector unit(Point p) { return {std::cos(p.lat * Radian) * std::cos(p.lon * Radian), std::cos(p.lat * Radian) * std::sin(p.lon * Radian), std::sin(p.lat * Radian)}; }
inline double dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vector cross(const Vector& a, const Vector& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
inline double wrapped(double degrees) { return std::remainder(degrees, 360.0); }
inline double miles(const Vector& a, const Vector& b) { const auto c = cross(a, b); return std::atan2(std::sqrt(dot(c, c)), dot(a, b)) / Radian * 60.0; }
inline double miles(Point a, Point b) { return miles(unit(a), unit(b)); }
inline double bearing(Point a, Point b) {
    const double dlon = wrapped(b.lon - a.lon) * Radian, la = a.lat * Radian, lb = b.lat * Radian;
    const double degrees = std::atan2(std::sin(dlon) * std::cos(lb), std::cos(la) * std::sin(lb) - std::sin(la) * std::cos(lb) * std::cos(dlon)) / Radian;
    return degrees < 0.0 ? degrees + 360.0 : degrees;
}
// Points so many miles apart at most. Longitudes go on past 180 rather than jump.
inline std::vector<Point> great_circle(Point a, Point b, double every_nm = 120.0) {
    const auto x = unit(a), y = unit(b);
    const double nm = miles(x, y), angle = nm / 60.0 * Radian, s = std::sin(angle);
    const int steps = std::max(1, static_cast<int>(std::ceil(nm / every_nm)));
    std::vector<Point> line{a};
    for (int i = 1; i <= steps; ++i) {
        const double part = static_cast<double>(i) / steps;
        Point p = b;
        if (i < steps && s > 1e-9) {
            const double u = std::sin((1.0 - part) * angle) / s, v = std::sin(part * angle) / s;
            const Vector at{u * x[0] + v * y[0], u * x[1] + v * y[1], u * x[2] + v * y[2]};
            p = {std::atan2(at[1], at[0]) / Radian, std::atan2(at[2], std::hypot(at[0], at[1])) / Radian};
        }
        p.lon = line.back().lon + wrapped(p.lon - line.back().lon);
        line.push_back(p);
    }
    return line;
}
}

class Airways {
public:
    static constexpr const char* MAP_FILE = "maps/regional/airways.json";
    enum Level : uint8_t { Low = 1, High = 2 };
    static constexpr double HIGH_FROM_M = 5486.4; // 18,000 ft.
    struct Fix { std::string name; globe::Point at; globe::Vector v{}; };
    struct Segment { uint32_t a = 0, b = 0; uint8_t level = 0; uint16_t name = 0; };

    void load(const std::filesystem::path& path) { // Throws.
        std::ifstream input(path);
        if (!input) throw std::runtime_error("cannot open " + path.string());
        const auto root = nlohmann::json::parse(input);
        names = root.at("names").get<std::vector<std::string>>();
        for (const auto& f : root.at("fixes")) {
            Fix fix{f.at(0).get<std::string>(), {f.at(1).get<double>() / 1000.0, f.at(2).get<double>() / 1000.0}, {}};
            if (std::abs(fix.at.lon) > 180.0 || std::abs(fix.at.lat) > 90.0) throw std::runtime_error("a waypoint is out of range: " + fix.name);
            fix.v = globe::unit(fix.at);
            fixes.push_back(std::move(fix));
        }
        next.resize(fixes.size());
        squares.resize(static_cast<size_t>(ROWS) * COLUMNS);
        for (const auto& s : root.at("segments")) {
            const Segment segment{s.at(0).get<uint32_t>(), s.at(1).get<uint32_t>(), s.at(2).get<uint8_t>(), s.at(3).get<uint16_t>()};
            if (segment.a >= fixes.size() || segment.b >= fixes.size() || segment.name >= names.size() || segment.level < 1 || segment.level > 3) throw std::runtime_error("an airway is wrong");
            const float nm = static_cast<float>(globe::miles(fixes[segment.a].v, fixes[segment.b].v));
            next[segment.a].push_back({segment.b, nm, segment.level});
            next[segment.b].push_back({segment.a, nm, segment.level});
            segments.push_back(segment);
            // Listed in every square it passes, for near().
            size_t last = SIZE_MAX;
            for (const auto& p : globe::great_circle(fixes[segment.a].at, fixes[segment.b].at, 20.0))
                if (const size_t at = square(row(p.lat), column(p.lon)); at != last) { squares[at].push_back(static_cast<uint32_t>(segments.size() - 1)); last = at; }
        }
    }

    // The airway within so many miles, and, if a course is given, that leads the same way or back. The nearest.
    const Segment* near(globe::Point p, double nm, Level level, std::optional<double> course_deg = {}, double off_deg = 0.0) const {
        const auto here = globe::unit(p);
        const Segment* best = nullptr;
        const double room = (nm + 20.0) / 60.0, wide = std::min(180.0, room / std::max(0.02, std::cos(std::min(89.0, std::abs(p.lat) + room) * globe::Radian)));
        const int from = row(p.lat - room), to_row = row(p.lat + room), across = std::min(COLUMNS - 1, static_cast<int>(std::ceil(wide / CELL)) * 2);
        for (int y = from; y <= to_row; ++y) for (int x = 0; x <= across; ++x) for (const uint32_t index : squares[square(y, column(p.lon - wide) + x)]) {
            const Segment& s = segments[index];
            if (!(s.level & level)) continue;
            const Fix &a = fixes[s.a], &b = fixes[s.b];
            const auto pole = globe::cross(a.v, b.v);
            const double size = std::sqrt(globe::dot(pole, pole));
            if (size <= 0.0) continue;
            const double off = std::asin(std::min(1.0, std::abs(globe::dot(here, pole)) / size)) / globe::Radian * 60.0;
            if (off > nm || globe::miles(here, a.v) + globe::miles(here, b.v) > globe::miles(a.v, b.v) + 2.0 * nm) continue;
            if (course_deg) {
                const double to = globe::miles(here, a.v) > globe::miles(here, b.v) ? globe::bearing(p, a.at) : globe::bearing(p, b.at) + 180.0; // Along it, by its farther end.
                if (std::abs(std::remainder(to - *course_deg, 180.0)) > off_deg) continue;
            }
            nm = off; best = &s;
        }
        return best;
    }

    // From one airport to another. Airways are used wherever they cost less than a tenth more than the straight way;
    // over the oceans, where tracks are laid out anew each day, a flight goes straight.
    std::vector<globe::Point> way(globe::Point from, globe::Point to, Level level) const {
        constexpr double STRAIGHT = 1.10, JOIN_NM = 130.0;
        const auto line = globe::great_circle(from, to);
        const size_t fixed = fixes.size(), all = fixed + line.size();
        std::vector<globe::Vector> marks;
        for (const auto& p : line) marks.push_back(globe::unit(p));
        const auto v = [&](size_t i) -> const globe::Vector& { return i < fixed ? fixes[i].v : marks[i - fixed]; };
        // Which of them can be joined from which mark.
        std::vector<std::vector<uint32_t>> joins(line.size());
        std::vector<std::vector<uint32_t>> back(fixed);
        const double near_cos = std::cos(JOIN_NM / 60.0 * globe::Radian);
        for (uint32_t i = 0; i < fixed; ++i) {
            if (std::none_of(next[i].begin(), next[i].end(), [&](const Link& l) { return l.level & level; })) continue;
            for (uint32_t k = 0; k < marks.size(); ++k) if (globe::dot(fixes[i].v, marks[k]) > near_cos) { joins[k].push_back(i); back[i].push_back(k); }
        }
        std::vector<double> cost(all, 1e18);
        std::vector<uint32_t> before(all, 0);
        using Entry = std::pair<double, uint32_t>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
        const uint32_t start = static_cast<uint32_t>(fixed), goal = static_cast<uint32_t>(all - 1);
        cost[start] = 0.0;
        open.push({globe::miles(v(start), v(goal)), start});
        std::vector<bool> done(all, false);
        const auto reach = [&](uint32_t i, uint32_t j, double nm) {
            if (done[j] || cost[i] + nm >= cost[j]) return;
            cost[j] = cost[i] + nm; before[j] = i;
            open.push({cost[j] + globe::miles(v(j), v(goal)), j});
        };
        while (!open.empty()) {
            const uint32_t i = open.top().second;
            open.pop();
            if (done[i]) continue;
            done[i] = true;
            if (i == goal) break;
            if (i < fixed) {
                for (const Link& l : next[i]) if (l.level & level) reach(i, l.to, l.nm);
                for (const uint32_t k : back[i]) reach(i, start + k, STRAIGHT * globe::miles(v(i), marks[k]));
            } else {
                const uint32_t k = i - start;
                if (k + 1 < marks.size()) reach(i, i + 1, STRAIGHT * globe::miles(marks[k], marks[k + 1]));
                for (const uint32_t j : joins[k]) reach(i, j, STRAIGHT * globe::miles(marks[k], v(j)));
            }
        }
        std::vector<globe::Point> path;
        for (uint32_t i = goal; ; i = before[i]) { path.push_back(i < fixed ? fixes[i].at : line[i - fixed]); if (i == start) break; }
        std::reverse(path.begin(), path.end());
        // Long legs in short pieces, for a flat map; longitudes without a jump.
        std::vector<globe::Point> whole{path.front()};
        for (size_t i = 1; i < path.size(); ++i) {
            const auto leg = globe::great_circle(path[i - 1], path[i]);
            for (size_t k = 1; k < leg.size(); ++k) whole.push_back({whole.back().lon + globe::wrapped(leg[k].lon - whole.back().lon), leg[k].lat});
        }
        return whole;
    }

    std::vector<std::string> names;
    std::vector<Fix> fixes;
    std::vector<Segment> segments;

private:
    struct Link { uint32_t to = 0; float nm = 0.0f; uint8_t level = 0; };
    std::vector<std::vector<Link>> next;
    static constexpr int CELL = 2, ROWS = 180 / CELL, COLUMNS = 360 / CELL; // Degrees; squares of the globe.
    static int row(double lat) { return std::clamp(static_cast<int>(std::floor((lat + 90.0) / CELL)), 0, ROWS - 1); }
    static int column(double lon) { return static_cast<int>(std::floor((globe::wrapped(lon) + 180.0) / CELL)); }
    static size_t square(int y, int x) { return static_cast<size_t>(y) * COLUMNS + static_cast<size_t>((x % COLUMNS + COLUMNS) % COLUMNS); }
    std::vector<std::vector<uint32_t>> squares;
};
