#pragma once
#include "sea_use.hpp"
#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <memory>
class QPainter;

// Shipping lanes and military areas (GR-095), drawn on the sea below the land.
class SeaUseLayer final {
public:
    bool load(const QString& path, QString& error);
    const SeaUse* data() const { return data_.get(); } // Null without a file.
    // "dark": the sea is dark, so the lines are light.
    void draw(QPainter& painter, const QRectF& viewport, double centerLatitude, double centerLongitude, const QPointF& panNm,
              double pixelsPerNm, bool lanes, bool areas, bool dark, const QColor& sea) const;
private:
    std::shared_ptr<const SeaUse> data_;
};
