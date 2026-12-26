#pragma once
#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <QVector>
#include <vector>

// Client-only geographic presentation; no simulation or networking dependencies.
class GeographicMapLayer final {
public:
    bool load(const QString& geoJsonPath, QString& error);
    void setOrigin(double centerLatitude, double centerLongitude);
    // The land in view, in viewport pixels, with no more detail than can be seen.
    QPainterPath visiblePath(const QRectF& viewport, const QPointF& panNm, double pixelsPerNm) const;
    bool isLand(const QPointF& placeNm) const; // Relative to the origin.
    bool isLoaded() const { return loaded_; }
    int polygonCount() const { return static_cast<int>(geographicPolygons_.size()); }
    const QPainterPath& landMaskPathNm() const { return landMaskPathNm_; }
private:
    struct Polygon { QVector<QVector<QPointF>> rings; }; // longitude, latitude
    struct Projected { QVector<QPolygonF> ringsNm; QRectF boundsNm; };
    static double wrappedLongitudeDelta(double degrees);
    void rebuildProjectedPaths();
    std::vector<Polygon> geographicPolygons_;
    std::vector<Projected> projected_;
    QPainterPath landMaskPathNm_;
    double centerLatitude_{0.0}, centerLongitude_{0.0};
    bool originValid_{false}, loaded_{false};
};
