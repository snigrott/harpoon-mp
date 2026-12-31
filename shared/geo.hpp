#pragma once
#include "globe.hpp"
#include <algorithm>
#include <cmath>
#include <concepts>

// GR-007: every distance, bearing and "so far on this course" between two places is worked out here, and nowhere else.
//
// For now places are miles east and north of the middle of the map, and the math is flat, as it always was. When
// places become latitude and longitude, only this file changes its math. So outside of it:
//   - never subtract the coordinates of two places, and never add miles to one: use distance, bearing, offset, ahead, moved;
//   - an Offset is miles east and north of some place. That is a small flat map of its own, good to about 50 nm,
//     for dogfights, torpedoes, gunnery and the tracking of contacts. It is not a place.
namespace geo {

inline constexpr double Radian = 3.14159265358979323846 / 180.0;

struct Place { double x_nm = 0.0, y_nm = 0.0; bool operator==(const Place&) const = default; };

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
template<class T> concept HasMiles = requires(const T& t) { { t.x_nm } -> std::convertible_to<double>; { t.y_nm } -> std::convertible_to<double>; };
template<class T> concept HasXY = requires(const T& t) { { t.x } -> std::convertible_to<double>; { t.y } -> std::convertible_to<double>; }; // Shorter names for the same.
template<class T> concept Located = HasMiles<T> || HasXY<T>;
template<HasMiles T> Place place(const T& t) { return {static_cast<double>(t.x_nm), static_cast<double>(t.y_nm)}; }
template<HasXY T> Place place(const T& t) { return {static_cast<double>(t.x), static_cast<double>(t.y)}; }
// The other places that something knows of: where a contact is thought to be, where a missile is aimed.
template<class T> Place estimated(const T& contact) { return {contact.estimated_x_nm, contact.estimated_y_nm}; }
template<class T> Place aim(const T& launch) { return {launch.aim_x_nm, launch.aim_y_nm}; }
template<class T> Place origin(const T& launch) { return {launch.origin_x_nm, launch.origin_y_nm}; }
template<class T> Place observer(const T& observation) { return {observation.observer_x_nm, observation.observer_y_nm}; }
template<class T> Place bearing_origin(const T& contact) { return {contact.bearing_origin_x_nm, contact.bearing_origin_y_nm}; }

inline Offset along(double course_deg, double nm) { return {std::sin(course_deg * Radian) * nm, std::cos(course_deg * Radian) * nm}; }

// From a to b.
template<Located A, Located B> Offset offset(const A& a, const B& b) { const Place p = place(a), q = place(b); return {q.x_nm - p.x_nm, q.y_nm - p.y_nm}; }
template<Located A, Located B> double distance(const A& a, const B& b) { return offset(a, b).nm(); }
template<Located A, Located B> double bearing(const A& a, const B& b) { return offset(a, b).course(); }

template<Located A> Place moved(const A& from, Offset by) { const Place p = place(from); return {p.x_nm + by.east, p.y_nm + by.north}; }
template<Located A> Place ahead(const A& from, double course_deg, double nm) { return moved(from, along(course_deg, nm)); }
// Part of the way from a to b: 0 is a, 1 is b.
template<Located A, Located B> Place between(const A& a, const B& b, double part) { return moved(a, offset(a, b) * part); }

// How far a place is ahead on a course from here, and how far to the right of it.
struct Along { double ahead = 0.0, right = 0.0; };
template<Located A, Located B> Along seen_from(const A& from, double course_deg, const B& there) {
    const Offset d = offset(from, there), one = along(course_deg, 1.0);
    return {d.east * one.east + d.north * one.north, d.east * one.north - d.north * one.east};
}
template<Located A, Located B> double along_track(const A& from, double course_deg, const B& there) { return seen_from(from, course_deg, there).ahead; }
// How close the straight way from a to b comes to a place.
template<Located A, Located B, Located C> double passes(const A& a, const B& b, const C& there) {
    const Offset leg = offset(a, b), d = offset(a, there);
    const double square = leg.east * leg.east + leg.north * leg.north;
    const double part = square > 0.0 ? std::clamp((d.east * leg.east + d.north * leg.north) / square, 0.0, 1.0) : 0.0;
    return (d - leg * part).nm();
}

// To where it says. The names are those of the functions above.
template<HasMiles T> void put(T& what, Place p) { what.x_nm = static_cast<decltype(what.x_nm)>(p.x_nm); what.y_nm = static_cast<decltype(what.y_nm)>(p.y_nm); }
template<class T> void put_estimated(T& contact, Place p) { contact.estimated_x_nm = p.x_nm; contact.estimated_y_nm = p.y_nm; }
template<class T> void put_aim(T& launch, Place p) { launch.aim_x_nm = p.x_nm; launch.aim_y_nm = p.y_nm; }

// Between the map and the globe. The only place that knows how the map is made: miles from its middle, with
// every degree of longitude as long as it is there.
struct Chart {
    double lat = 0.0, lon = 0.0;
    double per_degree() const { return std::max(0.5, 60.0 * std::cos(lat * Radian)); } // Miles in a degree of longitude.
    globe::Point point(Place p) const { return {globe::wrapped(lon + p.x_nm / per_degree()), lat + p.y_nm / 60.0}; }
    Place place(globe::Point p) const { return {globe::wrapped(p.lon - lon) * per_degree(), (p.lat - lat) * 60.0}; }
};

} // namespace geo
