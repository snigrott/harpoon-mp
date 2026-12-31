#pragma once
#include "globe.hpp"
#include <algorithm>
#include <cmath>
#include <concepts>
#include <optional>

// GR-007: every distance, bearing and "so far on this course" between two places is worked out here, and nowhere else.
//
// A place is a longitude and a latitude, in degrees, and the math is that of great circles on a sphere. One nautical
// mile is one minute of arc. So outside of this file:
//   - never subtract the coordinates of two places, and never add miles to one: use distance, bearing, offset, ahead, moved;
//   - an Offset is miles east and north of some place: a small flat map of its own, for dogfights, torpedoes, gunnery
//     and the tracking of contacts. It is not a place. From its middle every distance and bearing on it is right;
//     between two others it is good to about 50 nm.
namespace geo {

using globe::Radian;
using Place = globe::Point; // {lon, lat}

inline constexpr double NM_IN_A_RADIAN = 60.0 / Radian;

struct Offset {
    double east = 0.0, north = 0.0;
    double nm() const { return std::hypot(east, north); }
    double course() const { // From 0 up to, not including, 360; 0 for no way at all.
        const double degrees = std::atan2(east, north) / Radian, course = degrees < 0.0 ? degrees + 360.0 : degrees;
        return course >= 360.0 ? 0.0 : course;
    }
    Offset operator+(Offset o) const { return {east + o.east, north + o.north}; }
    Offset operator-(Offset o) const { return {east - o.east, north - o.north}; }
    Offset operator*(double times) const { return {east * times, north * times}; }
};

// Units, contacts, points of a route: whatever has a position can be asked as it is.
template<class T> concept HasDegrees = requires(const T& t) { { t.lon } -> std::convertible_to<double>; { t.lat } -> std::convertible_to<double>; };
template<class T> concept HasXY = requires(const T& t) { { t.x } -> std::convertible_to<double>; { t.y } -> std::convertible_to<double>; }; // Shorter names for the same: x is the longitude.
template<class T> concept Located = HasDegrees<T> || HasXY<T>;
template<HasDegrees T> Place place(const T& t) { return {static_cast<double>(t.lon), static_cast<double>(t.lat)}; }
template<HasXY T> Place place(const T& t) { return {static_cast<double>(t.x), static_cast<double>(t.y)}; }
// The other places that something knows of: where a contact is thought to be, where a missile is aimed.
template<class T> Place estimated(const T& contact) { return {contact.estimated_lon, contact.estimated_lat}; }
template<class T> Place aim(const T& launch) { return {launch.aim_lon, launch.aim_lat}; }
template<class T> Place origin(const T& launch) { return {launch.origin_lon, launch.origin_lat}; }
template<class T> Place observer(const T& observation) { return {observation.observer_lon, observation.observer_lat}; }
template<class T> Place bearing_origin(const T& contact) { return {contact.bearing_origin_lon, contact.bearing_origin_lat}; }

inline Offset along(double course_deg, double nm) { return {std::sin(course_deg * Radian) * nm, std::cos(course_deg * Radian) * nm}; }

namespace detail {
// The way from p to q: half the chord squared, and its first direction, as long as the sine of the angle between them.
// Written so that places a few feet apart lose no digits.
struct Way { double half_chord_squared, east, north; };
inline Way way(Place p, Place q) {
    const double half_lat = std::sin((q.lat - p.lat) * Radian / 2.0), half_lon = std::sin(globe::wrapped(q.lon - p.lon) * Radian / 2.0);
    const double cos_p = std::cos(p.lat * Radian), cos_q = std::cos(q.lat * Radian), bow = half_lon * half_lon;
    return {half_lat * half_lat + cos_p * cos_q * bow,
        cos_q * 2.0 * half_lon * std::sqrt(std::max(0.0, 1.0 - bow)),
        2.0 * half_lat * std::sqrt(std::max(0.0, 1.0 - half_lat * half_lat)) + 2.0 * std::sin(p.lat * Radian) * cos_q * bow};
}
inline double angle(const Way& w) { return 2.0 * std::asin(std::min(1.0, std::sqrt(w.half_chord_squared))); }
// From a place so many radians on, first in the direction (east, north) of length one.
inline Place go(Place from, double east, double north, double angle) {
    if (angle == 0.0) return from;
    const double s = std::sin(angle), c = std::cos(angle), sin_lat = std::sin(from.lat * Radian), cos_lat = std::cos(from.lat * Radian);
    const double side = east * s, outward = cos_lat * c - sin_lat * s * north;
    return {globe::wrapped(from.lon + std::atan2(side, outward) / Radian), std::atan2(sin_lat * c + cos_lat * s * north, std::hypot(side, outward)) / Radian};
}
}

// From a to b.
template<Located A, Located B> double distance(const A& a, const B& b) { // The same as the length of offset(), for less: this one is asked all the time.
    const Place p = place(a), q = place(b);
    const double half_lat = std::sin((q.lat - p.lat) * (Radian / 2.0)), half_lon = std::sin((q.lon - p.lon) * (Radian / 2.0));
    const double square = half_lat * half_lat + (half_lon == 0.0 ? 0.0 : std::cos(p.lat * Radian) * std::cos(q.lat * Radian) * half_lon * half_lon);
    return 2.0 * NM_IN_A_RADIAN * std::asin(std::min(1.0, std::sqrt(square)));
}
template<Located A, Located B> double bearing(const A& a, const B& b) { const auto w = detail::way(place(a), place(b)); return Offset{w.east, w.north}.course(); }
template<Located A, Located B> Offset offset(const A& a, const B& b) {
    const auto w = detail::way(place(a), place(b));
    const double length = std::hypot(w.east, w.north);
    return length > 0.0 ? Offset{w.east, w.north} * (detail::angle(w) * NM_IN_A_RADIAN / length) : Offset{};
}

template<Located A> Place moved(const A& from, Offset by) {
    const double nm = by.nm();
    return nm > 0.0 ? detail::go(place(from), by.east / nm, by.north / nm, nm / NM_IN_A_RADIAN) : place(from);
}
template<Located A> Place ahead(const A& from, double course_deg, double nm) {
    return detail::go(place(from), std::sin(course_deg * Radian), std::cos(course_deg * Radian), nm / NM_IN_A_RADIAN);
}
// The course there of something that has gone straight on from a on this course. It is another one, since north is.
// For missiles; a ship that steers by its compass keeps the number instead.
template<Located A, Located B> double onward(const A& a, double course_deg, const B& there) {
    const Place p = place(a), q = place(there);
    const double turn = 2.0 * std::atan(std::tan(globe::wrapped(q.lon - p.lon) * Radian / 2.0) * std::sin((p.lat + q.lat) * Radian / 2.0) / std::cos((q.lat - p.lat) * Radian / 2.0)) / Radian;
    const double course = std::fmod(course_deg + turn + 360.0, 360.0);
    return course >= 360.0 ? 0.0 : course;
}
// Part of the way from a to b: 0 is a, 1 is b.
template<Located A, Located B> Place between(const A& a, const B& b, double part) { return moved(a, offset(a, b) * part); }

// How far a place is ahead on a course from here, and how far to the right of it.
struct Along { double ahead = 0.0, right = 0.0; };
template<Located A, Located B> Along seen_from(const A& from, double course_deg, const B& there) {
    const Offset d = offset(from, there);
    const double angle = d.nm() / NM_IN_A_RADIAN, off = (d.course() - course_deg) * Radian;
    return {std::atan2(std::sin(angle) * std::cos(off), std::cos(angle)) * NM_IN_A_RADIAN, std::asin(std::clamp(std::sin(angle) * std::sin(off), -1.0, 1.0)) * NM_IN_A_RADIAN};
}
template<Located A, Located B> double along_track(const A& from, double course_deg, const B& there) { return seen_from(from, course_deg, there).ahead; }
// How close the way from a to b comes to a place.
template<Located A, Located B, Located C> double passes(const A& a, const B& b, const C& there) {
    const Offset leg = offset(a, b);
    const auto seen = seen_from(a, leg.course(), there);
    return seen.ahead <= 0.0 ? distance(a, there) : seen.ahead >= leg.nm() ? distance(b, there) : std::abs(seen.right);
}

// Where two bearings from two places meet, how far that is from each, and the sine of the angle there. Nothing if they
// do not meet ahead of both. North is not the same way at both, so this cannot be done on a flat map.
struct Crossing { Place at; double from_a = 0.0, from_b = 0.0, sine = 0.0; };
template<Located A, Located B> std::optional<Crossing> crossing(const A& a, double a_deg, const B& b, double b_deg) {
    const auto ahead_of = [](Place p, double deg) { // The way it points, as a vector.
        const double lat = p.lat * Radian, lon = p.lon * Radian, e = std::sin(deg * Radian), n = std::cos(deg * Radian);
        return globe::Vector{-e * std::sin(lon) - n * std::sin(lat) * std::cos(lon), e * std::cos(lon) - n * std::sin(lat) * std::sin(lon), n * std::cos(lat)};
    };
    const auto ua = globe::unit(place(a)), ub = globe::unit(place(b)), ta = ahead_of(place(a), a_deg), tb = ahead_of(place(b), b_deg);
    auto at = globe::cross(globe::cross(ua, ta), globe::cross(ub, tb));
    const double sine = std::sqrt(globe::dot(at, at));
    if (!(sine > 1e-9)) return std::nullopt;
    const double scale = (globe::dot(at, ta) < 0.0 ? -1.0 : 1.0) / sine;
    for (double& part : at) part *= scale;
    const double from_a = std::atan2(globe::dot(at, ta), globe::dot(at, ua)), from_b = std::atan2(globe::dot(at, tb), globe::dot(at, ub));
    if (!(from_a > 0.0) || !(from_b > 0.0)) return std::nullopt;
    return Crossing{globe::point(at), from_a * NM_IN_A_RADIAN, from_b * NM_IN_A_RADIAN, std::min(1.0, sine)};
}

// To where it says. The names are those of the functions above.
template<HasDegrees T> void put(T& what, Place p) { what.lon = static_cast<decltype(what.lon)>(p.lon); what.lat = static_cast<decltype(what.lat)>(p.lat); }
template<class T> void put_estimated(T& contact, Place p) { contact.estimated_lon = p.lon; contact.estimated_lat = p.lat; }
template<class T> void put_aim(T& launch, Place p) { launch.aim_lon = p.lon; launch.aim_lat = p.lat; }

// The longitude of b so that it is less than half the world from that of a, going on past 180 rather than jump.
inline double onto_side_of(Place a, Place b) { return a.lon + globe::wrapped(b.lon - a.lon); }
inline bool valid(Place p) { return std::isfinite(p.lon) && std::isfinite(p.lat) && std::abs(p.lon) <= 360.0 && std::abs(p.lat) <= 90.0; }

// How scenario files write a place: miles east and north of the middle of their map, with every degree of longitude as
// long as it is there. Only for reading and writing them, and for drawing the map. Never measure anything on it.
struct Miles { double x = 0.0, y = 0.0; };
struct Chart {
    double lat = 0.0, lon = 0.0;
    double per_degree() const { return std::max(0.5, 60.0 * std::cos(lat * Radian)); } // Miles in a degree of longitude.
    Place place(double x_nm, double y_nm) const { return {globe::wrapped(lon + x_nm / per_degree()), std::clamp(lat + y_nm / 60.0, -90.0, 90.0)}; }
    Miles miles(Place p) const { return {globe::wrapped(p.lon - lon) * per_degree(), (p.lat - lat) * 60.0}; }
};

} // namespace geo
