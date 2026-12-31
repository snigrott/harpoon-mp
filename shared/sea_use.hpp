#pragma once
// GR-095: where ships usually sail and where the military practises, from maps/regional/sea_use.json.
// For drawing and for making scenarios; the game itself does not ask it.
#include "globe.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <string>
#include <vector>

class SeaUse {
public:
    using Point = globe::Point;
    enum class LaneKind { Major, Middle, Minor, Recommended, Estimate };
    struct Lane { LaneKind kind = LaneKind::Minor; std::string name; std::vector<Point> line; };
    struct Shape {
        std::string name;    // Empty for traffic lanes.
        bool strong = false; // An area without civilians; the lane of a traffic separation scheme.
        std::vector<std::vector<Point>> rings;
        Point low{180.0, 90.0}, high{-180.0, -90.0};
    };
    struct Port { std::string name; int size = 0; Point at; };
    // A place on a lane: between points "leg" and "leg + 1".
    struct OnLane { size_t lane = 0, leg = 0; double part = 0.0, nm = 0.0; Point at; };

    bool load(const std::filesystem::path& path, std::string& error) {
        try {
            std::ifstream input(path);
            if (!input) throw std::runtime_error("cannot open " + path.string());
            const auto root = nlohmann::json::parse(input);
            SeaUse next;
            for (const auto& entry : root.at("lanes")) {
                const auto kind = entry.at("kind").get<std::string>();
                Lane lane{kind == "major" ? LaneKind::Major : kind == "middle" ? LaneKind::Middle : kind == "minor" ? LaneKind::Minor :
                    kind == "recommended" ? LaneKind::Recommended : LaneKind::Estimate, entry.value("name", std::string{}), points(entry.at("line"))};
                if (lane.line.size() < 2) throw std::runtime_error("a lane needs two points");
                next.lanes.push_back(std::move(lane));
            }
            const auto shapes = [](const nlohmann::json& list, const char* strong, std::vector<Shape>& out) {
                for (const auto& entry : list) {
                    Shape shape;
                    shape.name = entry.value("name", std::string{});
                    shape.strong = entry.at("kind") == strong;
                    for (const auto& ring : entry.at("rings")) {
                        shape.rings.push_back(points(ring));
                        for (const Point& p : shape.rings.back()) {
                            shape.low = {std::min(shape.low.lon, p.lon), std::min(shape.low.lat, p.lat)};
                            shape.high = {std::max(shape.high.lon, p.lon), std::max(shape.high.lat, p.lat)};
                        }
                    }
                    out.push_back(std::move(shape));
                }
            };
            shapes(root.at("areas"), "closed", next.areas);
            shapes(root.at("traffic"), "lane", next.traffic);
            for (const auto& entry : root.at("ports")) next.ports.push_back({entry.at("name").get<std::string>(), entry.at("size").get<int>(), points(entry.at("at")).at(0)});
            *this = std::move(next);
            return true;
        } catch (const std::exception& e) {
            error = e.what();
            return false;
        }
    }
    static constexpr const char* MAP_FILE = "maps/regional/sea_use.json";
    bool loaded() const { return !lanes.empty(); }

    std::vector<Lane> lanes;
    std::vector<Shape> areas, traffic;
    std::vector<Port> ports;

    static double wrapped(double degrees) { return std::remainder(degrees, 360.0); }
    static double miles(Point a, Point b) {
        return std::hypot(wrapped(b.lon - a.lon) * 60.0 * std::cos((a.lat + b.lat) / 2.0 * Radian), (b.lat - a.lat) * 60.0);
    }
    static double bearing(Point a, Point b) {
        const double degrees = std::atan2(wrapped(b.lon - a.lon) * std::cos((a.lat + b.lat) / 2.0 * Radian), b.lat - a.lat) / Radian;
        return degrees < 0.0 ? degrees + 360.0 : degrees;
    }

    // The military area at a place, one without civilians first; nothing in open sea.
    const Shape* area_at(Point p, bool closed_only = false) const {
        const Shape* found = nullptr;
        for (const Shape& area : areas) {
            if ((closed_only && !area.strong) || (found && !area.strong) || !inside(area, p)) continue;
            found = &area;
            if (area.strong) break;
        }
        return found;
    }

    // The nearest place on a lane; "nm" is how far off it is. Infinite without lanes.
    OnLane nearest(Point p, size_t except = SIZE_MAX) const {
        OnLane best;
        best.nm = std::numeric_limits<double>::infinity();
        const double narrow = 60.0 * std::max(0.02, std::cos(p.lat * Radian));
        for (size_t i = 0; i < lanes.size(); ++i) {
            if (i == except) continue;
            const auto& line = lanes[i].line;
            for (size_t leg = 0; leg + 1 < line.size(); ++leg) {
                const double ax = wrapped(line[leg].lon - p.lon), ay = (line[leg].lat - p.lat) * 60.0;
                const double dx = wrapped(line[leg + 1].lon - line[leg].lon), dy = (line[leg + 1].lat - line[leg].lat) * 60.0;
                const double x = ax * narrow, wide = dx * narrow, size = wide * wide + dy * dy;
                const double part = size > 0.0 ? std::clamp(-(x * wide + ay * dy) / size, 0.0, 1.0) : 0.0;
                const double nm = std::hypot(x + part * wide, ay + part * dy);
                if (nm < best.nm) best = {i, leg, part, nm, {wrapped(line[leg].lon + part * dx), line[leg].lat + part * dy / 60.0}};
            }
        }
        return best;
    }

    // The way along a lane for so many miles, and over the next lanes where this one ends. It turns
    // into any of those near its end that do not lead back. The first point is "from" itself.
    std::vector<Point> way(const OnLane& from, bool forward, double nm, std::mt19937& dice, double reach = Join) const {
        std::vector<Point> path{from.at};
        OnLane now = from;
        std::vector<size_t> sailed;
        double left = nm;
        const auto go = [&](Point p) { // False where the way is long enough.
            const double leg = miles(path.back(), p);
            if (leg < 0.01) return true;
            if (leg >= left) {
                const Point last = path.back();
                path.push_back({wrapped(last.lon + wrapped(p.lon - last.lon) * left / leg), last.lat + (p.lat - last.lat) * left / leg});
                left = 0.0;
                return false;
            }
            left -= leg;
            path.push_back(p);
            return true;
        };
        while (sailed.size() < 8) {
            const auto& line = lanes[now.lane].line;
            sailed.push_back(now.lane);
            if (forward) { for (size_t i = now.leg + 1; i < line.size(); ++i) if (!go(line[i])) return path; }
            else for (size_t i = now.leg + 1; i-- > 0;) if (!go(line[i])) return path;
            if (path.size() < 2) break;
            const double course = bearing(path[path.size() - 2], path.back());
            struct Next { OnLane at; bool forward; };
            std::vector<Next> next;
            for (size_t i = 0; i < lanes.size(); ++i) {
                if (std::find(sailed.begin(), sailed.end(), i) != sailed.end()) continue;
                const auto& other = lanes[i].line;
                OnLane join;
                join.nm = reach;
                for (size_t k = 0; k < other.size(); ++k)
                    if (const double off = miles(path.back(), other[k]); off < join.nm) join = {i, std::min(k, other.size() - 2), k + 1 == other.size() ? 1.0 : 0.0, off, other[k]};
                if (join.nm >= reach) continue;
                for (const bool ahead : {true, false}) {
                    const bool at_end = join.part > 0.5;
                    if ((ahead && at_end) || (!ahead && !at_end && join.leg == 0)) continue;
                    const double turn = bearing(join.at, ahead ? other[join.leg + 1] : at_end ? other[join.leg] : other[join.leg - 1]);
                    if (std::abs(std::remainder(turn - course, 360.0)) < 80.0) next.push_back({join, ahead});
                }
            }
            if (next.empty()) break;
            const Next& chosen = next[dice() % next.size()];
            if (!go(chosen.at.at)) return path;
            now = chosen.at;
            forward = chosen.forward;
            // Backwards from its own point: the leg before it is the first to sail.
            if (!forward && now.part < 0.5) now.leg = now.leg - 1;
        }
        return path;
    }

    // The ports along a way, beginning so far from its start, with how likely ships call there. Those that lie
    // behind the ship are not on its way, however the lanes wind.
    std::vector<std::pair<const Port*, double>> ports_along(const std::vector<Point>& path, double from_nm) const {
        std::vector<std::pair<const Port*, double>> found;
        if (path.size() < 2) return found;
        const double course = bearing(path[0], path[1]);
        std::vector<Point> marks;
        double sailed = 0.0, next = from_nm;
        for (size_t i = 1; i < path.size(); ++i) {
            const double leg = miles(path[i - 1], path[i]);
            for (; leg > 0.0 && next <= sailed + leg; next += 40.0) {
                const double part = (next - sailed) / leg;
                marks.push_back({wrapped(path[i - 1].lon + part * wrapped(path[i].lon - path[i - 1].lon)), path[i - 1].lat + part * (path[i].lat - path[i - 1].lat)});
            }
            sailed += leg;
        }
        marks.push_back(path.back());
        for (const Port& port : ports) {
            double off = 90.0;
            for (const Point& mark : marks) if (std::abs(mark.lat - port.at.lat) < 1.5) off = std::min(off, miles(mark, port.at));
            if (off >= 90.0 || miles(path[0], port.at) < from_nm || std::abs(std::remainder(bearing(path[0], port.at) - course, 360.0)) > 95.0) continue;
            found.push_back({&port, port.size * port.size / (30.0 + off)});
        }
        return found;
    }

    // The port that ships at this place most likely come from: near, and rather a large one.
    const Port* port_near(Point p, double nm) const {
        const Port* best = nullptr;
        double least = std::numeric_limits<double>::infinity();
        for (const Port& port : ports)
            if (const double off = miles(p, port.at); off <= nm && (off + 5.0) / (1.0 + port.size) < least) { least = (off + 5.0) / (1.0 + port.size); best = &port; }
        return best;
    }

    static bool inside(const Shape& shape, Point p) {
        if (p.lon < shape.low.lon || p.lon > shape.high.lon || p.lat < shape.low.lat || p.lat > shape.high.lat) return false;
        bool in = false; // Counting every ring makes a hole free again.
        for (const auto& ring : shape.rings)
            for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++)
                if ((ring[i].lat > p.lat) != (ring[j].lat > p.lat) &&
                    p.lon < ring[i].lon + (p.lat - ring[i].lat) * (ring[j].lon - ring[i].lon) / (ring[j].lat - ring[i].lat)) in = !in;
        return in;
    }

    static constexpr double Join = 45.0;   // Miles between the end of a lane and one that carries on.
    static constexpr double Canal = 100.0; // The same where a voyage goes on through Suez or Panama, which nobody sails in the game.

private:
    static constexpr double Radian = 3.14159265358979323846 / 180.0;
    static std::vector<Point> points(const nlohmann::json& list) {
        std::vector<Point> result;
        for (size_t i = 0; i + 1 < list.size(); i += 2) {
            const Point p{list[i].get<double>() / 1000.0, list[i + 1].get<double>() / 1000.0};
            if (std::abs(p.lon) > 180.0 || std::abs(p.lat) > 90.0) throw std::runtime_error("a coordinate is out of range");
            result.push_back(p);
        }
        return result;
    }
};
