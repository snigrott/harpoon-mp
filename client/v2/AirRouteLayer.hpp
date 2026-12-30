#pragma once
#include "air_use.hpp"
#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <memory>
class QPainter;

// Airways, waypoints and airports with their runways (GR-099), drawn above the land.
class AirRouteLayer final {
public:
    bool load(const QString& path, QString& error);
    const AirUse* data() const { return data_.get(); } // Null without a file.
    void draw(QPainter& painter, const QRectF& viewport, double centerLatitude, double centerLongitude, const QPointF& panNm,
              double pixelsPerNm, bool dark, const QColor& ground) const;
    // The airport under a place, else the airway that passes there. Empty where there is nothing.
    QString nameAt(const AirUse::Point& at, double withinNm) const;
private:
    std::shared_ptr<const AirUse> data_;
};
