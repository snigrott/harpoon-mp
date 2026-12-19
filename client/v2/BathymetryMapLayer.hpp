#pragma once
#include "map_palette.hpp"
#include <QPainterPath>
#include <QRectF>
#include <QPointF>
#include <QString>
#include <vector>
class QPainter;
class BathymetryMapLayer final {
public:
    bool load(const QString& path, const MapPalette& palette, QString& error);
    void draw(QPainter& painter, const QRectF& viewport, double centerLatitude,
              double centerLongitude, const QPointF& panNm, double pixelsPerNm) const;
    bool isLoaded() const { return loaded_; }
    size_t contourCount() const { return contours_.size(); }
private:
    struct Contour { double depthMetres{0.0}; QPainterPath path; };
    struct Area { double depthMetres{0.0}; QPainterPath path; };
    std::vector<Contour> contours_;
    std::vector<Area> areas_;
    MapPalette palette_{};
    bool loaded_{false};
};
