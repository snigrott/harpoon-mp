#pragma once
#include "MapView.hpp"
#include "map_palette.hpp"
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QString>
class QPainter;

// Worldwide land heights as color bands; see tools/map_import/generate_elevation_tiles.py.
// Display only. It does not know the coastline: draw it onto land that is already painted.
class ElevationMapLayer final {
public:
    bool load(const QString& folder, QString& error);
    bool isLoaded() const { return !world_.isNull(); }
    void draw(QPainter& painter, const MapView& view, const MapPalette::LandTints& tints, const MapPalette::ReliefInks& inks = {}) const;
private:
    const QImage& tile(int row, int column) const;
    QString folder_;
    QImage world_;
    mutable QHash<int, QImage> tiles_; // Read when first seen.
};
