#pragma once
#include <algorithm>
#include <cmath>

// GR-083: how uncertain a position is, as an ellipse. Small matrices, and nothing of the game.
namespace game_uncertainty {

inline constexpr double RAD = 3.14159265358979323846 / 180.0;

// One standard deviation along and across the axis, which is a true bearing. A plain number is a circle.
struct Ellipse {
    double major_nm = 0.0, minor_nm = 0.0, axis_deg = 0.0;
    Ellipse() = default;
    Ellipse(double sigma_nm) : major_nm(sigma_nm), minor_nm(sigma_nm) {}
    Ellipse(double major, double minor, double axis) : major_nm(major), minor_nm(minor), axis_deg(axis) {}
    Ellipse times(double factor) const { return {major_nm * factor, minor_nm * factor, axis_deg}; }
};

// Any 2x2 matrix, x east and y north. Those of positions and velocities are symmetric.
struct Matrix {
    double xx = 0.0, xy = 0.0, yx = 0.0, yy = 0.0;
    static Matrix circle(double variance) { return {variance, 0.0, 0.0, variance}; }
    Matrix operator+(const Matrix& o) const { return {xx + o.xx, xy + o.xy, yx + o.yx, yy + o.yy}; }
    Matrix operator-(const Matrix& o) const { return {xx - o.xx, xy - o.xy, yx - o.yx, yy - o.yy}; }
    Matrix operator*(const Matrix& o) const { return {xx * o.xx + xy * o.yx, xx * o.xy + xy * o.yy, yx * o.xx + yy * o.yx, yx * o.xy + yy * o.yy}; }
    Matrix operator*(double k) const { return {xx * k, xy * k, yx * k, yy * k}; }
    Matrix transposed() const { return {xx, yx, xy, yy}; }
    Matrix inverse() const {
        const double det = std::max(1e-300, xx * yy - xy * yx);
        return Matrix{yy, -xy, -yx, xx} * (1.0 / det);
    }
};

inline Matrix covariance(const Ellipse& e) {
    const double s = std::sin(e.axis_deg * RAD), c = std::cos(e.axis_deg * RAD), a = e.major_nm * e.major_nm, b = e.minor_nm * e.minor_nm;
    return {a * s * s + b * c * c, (a - b) * s * c, (a - b) * s * c, a * c * c + b * s * s};
}
inline Ellipse ellipse(const Matrix& m) {
    const double mean = 0.5 * (m.xx + m.yy), half = 0.5 * (m.yy - m.xx), cross = 0.5 * (m.xy + m.yx), spread = std::hypot(half, cross);
    double axis = spread <= 1e-12 * std::max(1e-30, mean) ? 0.0 : 0.5 * std::atan2(cross, half) / RAD;
    if (axis < 0.0) axis += 180.0;
    return {std::sqrt(std::max(0.0, mean + spread)), std::sqrt(std::max(0.0, mean - spread)), axis};
}

// A distance and a bearing, each with its error.
inline Ellipse polar(double range_nm, double bearing_deg, double range_sigma_nm, double bearing_sigma_deg) {
    const double across = range_nm * bearing_sigma_deg * RAD;
    return across > range_sigma_nm ? Ellipse{across, range_sigma_nm, std::fmod(bearing_deg + 90.0, 180.0)} : Ellipse{range_sigma_nm, across, std::fmod(bearing_deg, 180.0)};
}
// The long axis of the area where two bearings cross lies between them.
inline double between(double a_deg, double b_deg) {
    const double axis = 0.5 * std::atan2(std::sin(2 * a_deg * RAD) + std::sin(2 * b_deg * RAD), std::cos(2 * a_deg * RAD) + std::cos(2 * b_deg * RAD)) / RAD;
    return axis < 0.0 ? axis + 180.0 : axis;
}

} // namespace game_uncertainty
