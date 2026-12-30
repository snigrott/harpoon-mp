#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

// GR-105: how a civil crew keeps away from places where there is shooting. For any kind of unit.
// It gets only the places its crew knows of, never the fight itself.
namespace doctrine {

struct Spot { double x_nm = 0.0, y_nm = 0.0; };
struct Danger { Spot at; double keep_off_nm = 0.0; };

inline double apart(Spot a, Spot b) { return std::hypot(a.x_nm - b.x_nm, a.y_nm - b.y_nm); }

// How close the way from a to b comes to a place.
inline double passes(Spot a, Spot b, Spot place) {
    const double dx = b.x_nm - a.x_nm, dy = b.y_nm - a.y_nm, square = dx * dx + dy * dy;
    const double part = square > 0.0 ? std::clamp(((place.x_nm - a.x_nm) * dx + (place.y_nm - a.y_nm) * dy) / square, 0.0, 1.0) : 0.0;
    return apart({a.x_nm + part * dx, a.y_nm + part * dy}, place);
}
inline bool safe(Spot at, const std::vector<Danger>& dangers) {
    return std::all_of(dangers.begin(), dangers.end(), [&](const Danger& d) { return apart(at, d.at) >= d.keep_off_nm; });
}
// One that is too close already may go on only if it comes no closer.
inline bool clear_way(Spot a, Spot b, const std::vector<Danger>& dangers) {
    return std::all_of(dangers.begin(), dangers.end(), [&](const Danger& d) {
        const double now = apart(a, d.at);
        return passes(a, b, d.at) >= (now < d.keep_off_nm ? now * 0.97 : d.keep_off_nm); });
}

// The shortest way round, without its start, with its end. Empty: there is none. What lies too close counts twice: out of there first.
inline std::vector<Spot> way_round(Spot from, Spot to, const std::vector<Danger>& dangers) {
    constexpr int AROUND = 18;
    constexpr double MARGIN = 1.05; // Straight lines between points this far out stay outside.
    std::vector<Spot> nodes{from, to};
    for (const Danger& d : dangers)
        for (int i = 0; i < AROUND; ++i) {
            const double angle = i * 2.0 * 3.14159265358979323846 / AROUND;
            const Spot p{d.at.x_nm + std::sin(angle) * d.keep_off_nm * MARGIN, d.at.y_nm + std::cos(angle) * d.keep_off_nm * MARGIN};
            if (safe(p, dangers)) nodes.push_back(p);
        }
    std::vector<double> cost(nodes.size(), 1e18);
    std::vector<size_t> before(nodes.size(), 0);
    std::vector<bool> done(nodes.size(), false);
    cost[0] = 0.0;
    for (;;) {
        size_t here = nodes.size();
        for (size_t i = 0; i < nodes.size(); ++i) if (!done[i] && cost[i] < 1e18 && (here == nodes.size() || cost[i] < cost[here])) here = i;
        if (here == nodes.size()) return {};
        if (here == 1) break;
        done[here] = true;
        const double weight = here == 0 && !safe(from, dangers) ? 2.0 : 1.0;
        for (size_t i = 1; i < nodes.size(); ++i) {
            const double sum = cost[here] + weight * apart(nodes[here], nodes[i]);
            if (done[i] || sum >= cost[i] || !clear_way(nodes[here], nodes[i], dangers)) continue;
            cost[i] = sum; before[i] = here;
        }
    }
    std::vector<Spot> way;
    for (size_t i = 1; i != 0; i = before[i]) way.push_back(nodes[i]);
    std::reverse(way.begin(), way.end());
    return way;
}

// What becomes of a planned way: points [first, resume) are left out for those of `around`.
struct Detour { size_t first = 0, resume = 0; std::vector<Spot> around; };
enum class KeepClear : uint8_t { GoOn, GoRound, NotThere }; // NotThere: where it wants to go is no place to go to.
inline KeepClear keep_clear(Spot at, const std::vector<Spot>& planned, const std::vector<Danger>& dangers, Detour& detour) {
    std::optional<size_t> first, last;
    for (size_t i = 0; i < planned.size(); ++i)
        if (!clear_way(i ? planned[i - 1] : at, planned[i], dangers)) { if (!first) first = i; last = i; }
    if (!planned.empty() && !safe(planned.back(), dangers)) return KeepClear::NotThere;
    if (!first) return KeepClear::GoOn;
    size_t resume = *last;
    while (!safe(planned[resume], dangers)) ++resume; // The last one is safe.
    auto way = way_round(*first ? planned[*first - 1] : at, planned[resume], dangers);
    if (way.empty()) return KeepClear::NotThere;
    way.pop_back(); // It goes on from there as planned.
    detour = {*first, resume, std::move(way)};
    return KeepClear::GoRound;
}

} // namespace doctrine
