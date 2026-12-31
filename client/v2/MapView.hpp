#pragma once
// GR-007: how the globe becomes a picture. Only for drawing and for what the mouse points at; never measure on it.
//
// The projection is stereographic, around the middle of the scenario's map. It keeps angles, also close to the poles,
// so a circle on the globe is a circle on the screen. Away from the middle everything gets larger, and north turns.
#include "geo.hpp"
#include <QLineF>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <algorithm>
#include <cmath>

struct MapProjection {
    static constexpr double ACROSS = 2.0 * geo::NM_IN_A_RADIAN; // Miles on the map to a place a quarter of the globe away.
    static constexpr double FARTHEST = 60.0 * ACROSS;           // The far side of the globe would be infinitely far.
    MapProjection() = default;
    MapProjection(double latitude, double longitude) : lat(latitude), lon(longitude), sin_(std::sin(latitude * globe::Radian)), cos_(std::cos(latitude * globe::Radian)) {}

    // Miles on the flat map from its middle, y to the north.
    QPointF flat(double longitude, double latitude) const {
        const double d = (longitude - lon) * globe::Radian, s = std::sin(latitude * globe::Radian), c = std::cos(latitude * globe::Radian), cd = std::cos(d);
        const double east = c * std::sin(d), north = cos_ * s - sin_ * c * cd, times = ACROSS / std::max(1.0 + sin_ * s + cos_ * c * cd, 1e-12);
        const QPointF at(east * times, north * times);
        const double far = std::hypot(at.x(), at.y());
        return far > FARTHEST ? at * (FARTHEST / far) : at;
    }
    geo::Place place(const QPointF& flat) const {
        const double x = flat.x() / ACROSS, y = flat.y() / ACROSS, square = x * x + y * y, cos_c = (1.0 - square) / (1.0 + square), sin_c = 2.0 / (1.0 + square); // Times x or y.
        return {globe::wrapped(lon + std::atan2(x * sin_c, cos_ * cos_c - y * sin_c * sin_) / globe::Radian), std::asin(std::clamp(cos_c * sin_ + y * sin_c * cos_, -1.0, 1.0)) / globe::Radian};
    }
    // How many times larger than in the middle things are drawn there.
    static double larger(const QPointF& flat) { return 1.0 + (flat.x() * flat.x() + flat.y() * flat.y()) / (ACROSS * ACROSS); }
    // What to add to a course for its direction on the map.
    double turned(const geo::Place& at) const {
        const geo::Place middle{lon, lat};
        const double out = geo::bearing(middle, at);
        return globe::wrapped(out - geo::onward(middle, out, at));
    }
    // Everything within so many miles of a place: where the middle of the circle is drawn, and how large.
    struct Circle { QPointF at; double nm = 0.0; };
    Circle circle(const geo::Place& around, double nm) const {
        const geo::Place middle{lon, lat};
        const double away = geo::distance(middle, around) / geo::NM_IN_A_RADIAN, course = geo::bearing(middle, around) * globe::Radian;
        const double size = std::min(nm / geo::NM_IN_A_RADIAN, 3.0 - away); // Not over the far side.
        if (!(size > 0.0)) return {flat(around.lon, around.lat), 0.0};
        const double near = ACROSS * std::tan((away - size) / 2.0), far = ACROSS * std::tan((away + size) / 2.0);
        return {QPointF(std::sin(course), std::cos(course)) * ((near + far) / 2.0), (far - near) / 2.0};
    }

    double lat = 0.0, lon = 0.0;
private:
    double sin_ = 0.0, cos_ = 1.0;
};

// A part of that map on some area of pixels.
struct MapView {
    MapProjection map;
    QRectF area;
    QPointF panNm; // On the flat map, in the middle of the area.
    double pixelsPerNm = 1.0;

    bool usable() const { return std::isfinite(pixelsPerNm) && pixelsPerNm > 0.0 && std::isfinite(panNm.x()) && std::isfinite(panNm.y()); }
    QPointF fromFlat(const QPointF& nm) const { return {area.center().x() + (nm.x() - panNm.x()) * pixelsPerNm, area.center().y() - (nm.y() - panNm.y()) * pixelsPerNm}; }
    QPointF toFlat(const QPointF& screen) const { return {panNm.x() + (screen.x() - area.center().x()) / pixelsPerNm, panNm.y() - (screen.y() - area.center().y()) / pixelsPerNm}; }
    QPointF screen(double lon, double lat) const { return fromFlat(map.flat(lon, lat)); }
    QPointF screen(const geo::Place& p) const { return screen(p.lon, p.lat); }
    geo::Place place(const QPointF& screen) const { return map.place(toFlat(screen)); }
    double pixelsPerNmAt(const geo::Place& p) const { return pixelsPerNm * MapProjection::larger(map.flat(p.lon, p.lat)); }
    double middleScale() const { return pixelsPerNm * MapProjection::larger(panNm); }
    // The shortest way between two places. It is a curve, except through the middle of the map.
    QPolygonF way(const geo::Place& a, const geo::Place& b) const {
        QPolygonF line{screen(a)};
        const int parts = std::clamp(static_cast<int>(std::ceil(geo::distance(a, b) / 60.0)), 1, 180);
        for (int i = 1; i < parts; ++i) line << screen(geo::between(a, b, static_cast<double>(i) / parts));
        return line << screen(b);
    }

    // The latitudes and longitudes in view, somewhat generously. Longitudes run on past 180 rather than jump.
    struct Extent {
        double west = 0.0, east = 0.0, south = 0.0, north = 0.0;
        bool around() const { return east - west >= 360.0; }
        bool meets(double left, double right, double below, double above) const { // Longitudes, latitudes; left to right may be any turn of the globe.
            if (above < south || below > north) return false;
            if (around()) return true;
            const double shift = std::ceil((west - right) / 360.0) * 360.0;
            return left + shift <= east;
        }
        bool has(double lon, double lat) const { return meets(lon, lon, lat, lat); }
    };
    Extent extent() const {
        constexpr int Steps = 24;
        const geo::Place middle = place(area.center());
        double least = 0.0, most = 0.0, south = middle.lat, north = middle.lat;
        for (int row = 0; row <= Steps; ++row)
            for (int column = 0; column <= Steps; ++column) {
                const auto p = place(QPointF(area.left() + area.width() * column / Steps, area.top() + area.height() * row / Steps));
                const double turn = globe::wrapped(p.lon - middle.lon);
                least = std::min(least, turn); most = std::max(most, turn);
                south = std::min(south, p.lat); north = std::max(north, p.lat);
            }
        const double tall = (north - south) / Steps + 1e-6, wide = (most - least) / Steps + 1e-6;
        const bool north_pole = area.contains(screen(0.0, 90.0)), south_pole = area.contains(screen(0.0, -90.0));
        Extent e{middle.lon + least - wide, middle.lon + most + wide, south - tall, north + tall};
        if (north_pole) e.north = 90.0;
        if (south_pole) e.south = -90.0;
        if (north_pole || south_pole || most - least > 300.0) { e.west = middle.lon - 180.0; e.east = middle.lon + 180.0; }
        e.south = std::max(e.south, -90.0); e.north = std::min(e.north, 90.0);
        return e;
    }
};
