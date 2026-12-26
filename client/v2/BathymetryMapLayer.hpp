#pragma once
#include "game_sea_depth.hpp"
#include "map_palette.hpp"
#include <QPointF>
#include <QRectF>
#include <QString>
#include <memory>
#include <vector>
class QPainter;

// Worldwide sea depths as tints and depth lines (GR-046), from the file the server uses too.
class BathymetryMapLayer final {
public:
    bool load(const QString& path, QString& error);
    void draw(QPainter& painter, const QRectF& viewport, double centerLatitude, double centerLongitude,
              const QPointF& panNm, double pixelsPerNm, const std::vector<MapPalette::Band>& tints, bool lines) const;
    bool isLoaded() const { return depths_ != nullptr; }
    std::optional<DepthBand> at(double latitude, double longitude) const { return depths_ ? depths_->at(latitude, longitude) : std::nullopt; }
private:
    std::shared_ptr<const SeaDepths> depths_;
};
