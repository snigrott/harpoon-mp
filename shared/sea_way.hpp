#pragma once
// GR-095, GR-097: ways over the sea. Shared by the Scenario Editor, the merchants at sea and a ship that hides among them.
#include "game_coastline.hpp"
#include "protocol.hpp"
#include "sea_use.hpp"
#include <vector>

namespace sea_way {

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

// The way from a to b with a shipping lane as part of it: only the points in between. Nothing if no lane lies
// roughly along the straight way, if it would lead too far from it, take much longer, or cross land.
struct Limits {
    double aside_nm = 25.0;  // No farther from the plotted course,
    double aside_part = 0.3; // nor than this part of its length.
    double longer = 1.2;     // The whole way against the straight one.
    double shortest_nm = 25.0, least_part = 0.3; // How much of a lane it takes to be worth it.
};
inline double off_course(SeaUse::Point a, SeaUse::Point b, SeaUse::Point p) {
    const double along = SeaUse::miles(a, p) * std::cos((SeaUse::bearing(a, p) - SeaUse::bearing(a, b)) * 3.14159265358979323846 / 180.0);
    if (along <= 0.0) return SeaUse::miles(a, p);
    if (along >= SeaUse::miles(a, b)) return SeaUse::miles(b, p);
    return std::abs(SeaUse::miles(a, p) * std::sin((SeaUse::bearing(a, p) - SeaUse::bearing(a, b)) * 3.14159265358979323846 / 180.0));
}
inline std::vector<SeaUse::Point> through_lane(const SeaUse& use, const Coastline* coast, SeaUse::Point a, SeaUse::Point b, const Limits& limits = {}) {
    const double straight = SeaUse::miles(a, b);
    if (straight < limits.shortest_nm * 1.5 || straight > 3000.0) return {};
    const double aside = std::min(limits.aside_nm, limits.aside_part * straight);
    const int samples = std::clamp(static_cast<int>(straight / 5.0), 8, 100);
    struct Stretch { SeaUse::OnLane first, last; bool any = false; };
    std::vector<Stretch> lanes(use.lanes.size());
    for (int i = 0; i <= samples; ++i) {
        const double part = static_cast<double>(i) / samples;
        const auto near = use.nearest({SeaUse::wrapped(a.lon + part * SeaUse::wrapped(b.lon - a.lon)), a.lat + part * (b.lat - a.lat)});
        if (near.nm > aside) continue;
        auto& lane = lanes[near.lane];
        if (!lane.any) { lane.first = near; lane.any = true; }
        lane.last = near;
    }
    std::vector<SeaUse::Point> best;
    double most = 0.0;
    for (const auto& [first, last, any] : lanes) {
        if (!any) continue;
        const auto& line = use.lanes[first.lane].line;
        std::vector<SeaUse::Point> way{first.at};
        const bool forward = std::pair(last.leg, last.part) >= std::pair(first.leg, first.part);
        if (forward) for (size_t k = first.leg + 1; k <= last.leg; ++k) way.push_back(line[k]);
        else for (size_t k = first.leg; k > last.leg; --k) way.push_back(line[k]);
        way.push_back(last.at);
        // Joins and leaves it at half a right angle instead of straight across.
        const auto cut = [](std::vector<SeaUse::Point>& line, double nm) {
            while (line.size() > 1 && nm > 0.0) {
                const double leg = SeaUse::miles(line[0], line[1]);
                if (leg > nm) { line[0] = {SeaUse::wrapped(line[0].lon + SeaUse::wrapped(line[1].lon - line[0].lon) * nm / leg), line[0].lat + (line[1].lat - line[0].lat) * nm / leg}; return; }
                nm -= leg;
                line.erase(line.begin());
            }
        };
        cut(way, first.nm);
        std::reverse(way.begin(), way.end());
        cut(way, last.nm);
        std::reverse(way.begin(), way.end());
        double inside = 0.0;
        for (size_t k = 1; k < way.size(); ++k) inside += SeaUse::miles(way[k - 1], way[k]);
        if (inside <= most || inside < std::max(limits.shortest_nm, limits.least_part * straight)) continue;
        way = beside(way, 1.0); // Keeps right like everybody else.
        way.insert(way.begin(), a);
        way.push_back(b);
        way = thinned(std::move(way));
        double all = 0.0;
        bool good = way.size() > 2 && SeaUse::miles(way.back(), b) < 0.01; // Not cut short.
        for (size_t k = 1; good && k < way.size(); ++k) {
            all += SeaUse::miles(way[k - 1], way[k]);
            good = off_course(a, b, way[k]) <= aside + 2.0 && (!coast || clear(*coast, way[k - 1], way[k]));
        }
        if (!good || all > straight * limits.longer) continue;
        most = inside;
        best.assign(way.begin() + 1, way.end() - 1);
    }
    return best;
}
// The longest stretch of one lane inside an area, for a patrol that goes up and down on it. "in" says whether a place belongs to it.
template<class In> std::vector<SeaUse::Point> lane_inside(const SeaUse& use, SeaUse::Point middle, double reach_nm, In in) {
    std::vector<SeaUse::Point> best;
    double most = 0.0;
    for (const auto& lane : use.lanes) {
        std::vector<SeaUse::Point> now;
        double length = 0.0;
        const auto finish = [&] { if (length > most) { most = length; best = now; } now.clear(); length = 0.0; };
        for (size_t leg = 0; leg + 1 < lane.line.size(); ++leg) {
            const auto a = lane.line[leg], b = lane.line[leg + 1];
            const double size = SeaUse::miles(a, b);
            if (std::min(SeaUse::miles(a, middle), SeaUse::miles(b, middle)) > size + reach_nm) { finish(); continue; }
            const int steps = std::max(1, static_cast<int>(size / 2.0));
            for (int k = leg ? 1 : 0; k <= steps; ++k) {
                const double part = static_cast<double>(k) / steps;
                const SeaUse::Point p{SeaUse::wrapped(a.lon + part * SeaUse::wrapped(b.lon - a.lon)), a.lat + part * (b.lat - a.lat)};
                if (!in(p)) { finish(); continue; }
                if (!now.empty()) length += SeaUse::miles(now.back(), p);
                now.push_back(p);
            }
        }
        finish();
    }
    return most >= 15.0 ? thinned(std::move(best)) : std::vector<SeaUse::Point>{};
}
}
