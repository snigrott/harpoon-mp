#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Places on the globe.
namespace globe {
inline constexpr double Radian = 3.14159265358979323846 / 180.0;
struct Point { double lon = 0.0, lat = 0.0; bool operator==(const Point&) const = default; };
using Vector = std::array<double, 3>;
inline Vector unit(Point p) { return {std::cos(p.lat * Radian) * std::cos(p.lon * Radian), std::cos(p.lat * Radian) * std::sin(p.lon * Radian), std::sin(p.lat * Radian)}; }
inline double dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vector cross(const Vector& a, const Vector& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
inline Point point(const Vector& v) { return {std::atan2(v[1], v[0]) / Radian, std::atan2(v[2], std::hypot(v[0], v[1])) / Radian}; }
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
            p = point(at);
        }
        p.lon = line.back().lon + wrapped(p.lon - line.back().lon);
        line.push_back(p);
    }
    return line;
}
}
