#pragma once
#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>
#include "map_palette.hpp"
#include <vector>

// Client-only geographic presentation; no simulation or networking dependencies.
class GeographicMapLayer final {
public:
    bool load(const QString& geoJsonPath, QString& error);
    void setOrigin(double centerLatitude, double centerLongitude);
    void draw(class QPainter& painter, const QRectF& viewport,
              const QPointF& panNm, double pixelsPerNm,
              const QColor& landColor, const QColor& coastlineColor,
              const MapPalette& palette, bool fillPolygons = true,
              const QPainterPath* clipPathNm = nullptr) const;
    bool isLoaded() const { return loaded_; }
    int polygonCount() const { return static_cast<int>(paths_.size()); }
    const QPainterPath& landMaskPathNm() const { return landMaskPathNm_; }
private:
    struct Polygon { QVector<QVector<QPointF>> rings; double elevationMinM{-1.0}; }; // longitude, latitude; -1 = unbanded
    static double wrappedLongitudeDelta(double degrees);
    void rebuildProjectedPaths();
    std::vector<Polygon> geographicPolygons_;
    std::vector<QPainterPath> paths_;
    std::vector<QRectF> pathBoundsNm_;
    std::vector<double> pathElevationMinM_;
    QPainterPath landMaskPathNm_;
    double centerLatitude_{0.0}, centerLongitude_{0.0};
    bool originValid_{false}, loaded_{false};
};
