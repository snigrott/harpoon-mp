#pragma once
// Tests think in miles east and north of the middle of a small map; the game knows only longitude and latitude (GR-007).
#include "game_route.hpp"
#include "geo.hpp"
#include <utility>

namespace miles {
inline geo::Chart map; // At 0, 0 unless a test says otherwise: there both are alike to within a millionth.
inline double east(double lon) { return map.miles({lon, map.lat}).x; }
inline double north(double lat) { return map.miles({map.lon, lat}).y; }
template<class T, bool EAST> struct Setter { // So that `to_east(ship.lon) = 10.0;` puts the ship there.
    T& degrees;
    double nm() const { return EAST ? east(degrees) : north(degrees); }
    double operator=(double nm) const { const auto p = EAST ? map.place(nm, 0.0) : map.place(0.0, nm); degrees = static_cast<T>(EAST ? p.lon : p.lat); return nm; }
    double operator+=(double more) const { return *this = nm() + more; }
    double operator-=(double less) const { return *this = nm() - less; }
};
template<class T> Setter<T, true> to_east(T& lon) { return {lon}; }
template<class T> Setter<T, false> to_north(T& lat) { return {lat}; }
// Loads a scenario and counts its miles from the middle of its own map from then on. A Simulation of its own starts at 0, 0 again.
template<class Sim, class... A> bool load(Sim& sim, A&&... a) { const bool good = sim.load_scenario(std::forward<A>(a)...); map = sim.chart(); return good; }
template<class Sim, class... A> bool load_json(Sim& sim, A&&... a) { const bool good = sim.load_scenario_json(std::forward<A>(a)...); map = sim.chart(); return good; }
inline bool insert(RoutePacket& route, size_t at, double x_nm, double y_nm) { const auto p = map.place(x_nm, y_nm); return game_route::insert(route, at, p.lon, p.lat); }
inline geo::Place at(double x_nm, double y_nm) { return map.place(x_nm, y_nm); }
}
using miles::east, miles::north, miles::to_east, miles::to_north;
