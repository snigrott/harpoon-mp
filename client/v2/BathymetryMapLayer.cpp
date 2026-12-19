#include "BathymetryMapLayer.hpp"

#include <QColor>
#include <QFile>
#include <QPainter>
#include <QTextStream>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

bool BathymetryMapLayer::readAsciiGrid(const QString& path, AsciiGrid& grid, QString& error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        error = QStringLiteral("cannot open %1: %2").arg(path, file.errorString());
        return false;
    }
    QTextStream stream(&file);
    AsciiGrid parsed;
    bool haveColumns = false, haveRows = false, haveX = false, haveY = false;
    bool haveCell = false, haveNoData = false;
    for (int i = 0; i < 6; ++i) {
        QString key, raw;
        stream >> key >> raw;
        if (key.isEmpty() || raw.isEmpty()) {
            error = QStringLiteral("%1: incomplete ESRI ASCII Grid header").arg(path);
            return false;
        }
        bool ok = false;
        const double value = raw.toDouble(&ok);
        if (!ok || !std::isfinite(value)) {
            error = QStringLiteral("%1: invalid header value for %2").arg(path, key);
            return false;
        }
        key = key.toLower();
        if (key == QStringLiteral("ncols")) { parsed.columns = static_cast<int>(value); haveColumns = true; }
        else if (key == QStringLiteral("nrows")) { parsed.rows = static_cast<int>(value); haveRows = true; }
        else if (key == QStringLiteral("xllcorner")) { parsed.xllcorner = value; haveX = true; }
        else if (key == QStringLiteral("xllcenter")) { parsed.xllcorner = value; haveX = true; }
        else if (key == QStringLiteral("yllcorner")) { parsed.yllcorner = value; haveY = true; }
        else if (key == QStringLiteral("yllcenter")) { parsed.yllcorner = value; haveY = true; }
        else if (key == QStringLiteral("cellsize")) { parsed.cellSize = value; haveCell = true; }
        else if (key == QStringLiteral("nodata_value")) { parsed.noData = value; haveNoData = true; }
        else {
            error = QStringLiteral("%1: unsupported ESRI ASCII Grid header key %2").arg(path, key);
            return false;
        }
        if (key == QStringLiteral("xllcenter") || key == QStringLiteral("yllcenter"))
            parsed.cellSize = parsed.cellSize; // converted after the complete header is read
    }
    if (!haveColumns || !haveRows || !haveX || !haveY || !haveCell ||
        parsed.columns <= 0 || parsed.rows <= 0 || parsed.cellSize <= 0.0 ||
        static_cast<long long>(parsed.columns) * parsed.rows > 20000000LL) {
        error = QStringLiteral("%1: invalid or unsupported grid dimensions").arg(path);
        return false;
    }
    // ESRI center-origin headers identify the center of the lower-left cell.
    // Convert to corner coordinates after cellsize has been read.
    // (The flags are detected from the original header keys above.)
    file.seek(0);
    QTextStream header(&file);
    bool xCenter = false, yCenter = false;
    for (int i = 0; i < 6; ++i) {
        QString key, raw; header >> key >> raw;
        if (key.compare(QStringLiteral("xllcenter"), Qt::CaseInsensitive) == 0) xCenter = true;
        if (key.compare(QStringLiteral("yllcenter"), Qt::CaseInsensitive) == 0) yCenter = true;
    }
    if (xCenter) parsed.xllcorner -= parsed.cellSize / 2.0;
    if (yCenter) parsed.yllcorner -= parsed.cellSize / 2.0;
    if (!haveNoData) parsed.noData = -32767.0;
    parsed.values.reserve(static_cast<size_t>(parsed.columns) * parsed.rows);
    for (long long i = 0; i < static_cast<long long>(parsed.columns) * parsed.rows; ++i) {
        QString raw;
        stream >> raw;
        bool ok = false;
        const double value = raw.toDouble(&ok);
        if (!ok || !std::isfinite(value)) {
            error = QStringLiteral("%1: truncated or invalid raster cell at index %2").arg(path).arg(i);
            return false;
        }
        parsed.values.push_back(value);
    }
    grid = std::move(parsed);
    error.clear();
    return true;
}

bool BathymetryMapLayer::load(const QString& elevationPath, const QString& tidPath,
                              const MapPalette& palette, QString& error) {
    AsciiGrid elevation, tid;
    if (!readAsciiGrid(elevationPath, elevation, error)) return false;
    if (!readAsciiGrid(tidPath, tid, error)) return false;
    const auto close = [](double a, double b) { return std::abs(a - b) < 1.0e-8; };
    if (elevation.columns != tid.columns || elevation.rows != tid.rows ||
        !close(elevation.xllcorner, tid.xllcorner) ||
        !close(elevation.yllcorner, tid.yllcorner) ||
        !close(elevation.cellSize, tid.cellSize)) {
        error = QStringLiteral("GEBCO elevation and TID grids do not have matching geometry");
        return false;
    }
    columns_ = elevation.columns;
    rows_ = elevation.rows;
    xllcorner_ = elevation.xllcorner;
    yllcorner_ = elevation.yllcorner;
    cellSize_ = elevation.cellSize;
    elevationNoData_ = elevation.noData;
    tidNoData_ = tid.noData;
    elevations_ = std::move(elevation.values);
    tids_ = std::move(tid.values);
    palette_ = palette;
    loaded_ = true;
    rebuildPresentation(palette_);
    rebuildContours();
    error.clear();
    return true;
}

void BathymetryMapLayer::rebuildPresentation(const MapPalette& palette) {
    palette_ = palette;
    colorized_ = QImage(columns_, rows_, QImage::Format_ARGB32);
    colorized_.fill(Qt::transparent);
    const QColor noData(QString::fromStdString(palette_.no_data));
    for (int row = 0; row < rows_; ++row) {
        auto* pixels = reinterpret_cast<QRgb*>(colorized_.scanLine(row));
        for (int column = 0; column < columns_; ++column) {
            const size_t index = static_cast<size_t>(row) * columns_ + column;
            const double elevation = elevations_[index];
            if (elevation == elevationNoData_ || !std::isfinite(elevation)) {
                pixels[column] = noData.rgba();
            } else if (elevation >= 0.0) {
                // Land polygons are drawn above this layer; transparent cells
                // preserve the configured land fill and coastline.
                pixels[column] = qRgba(0, 0, 0, 0);
            } else {
                const QColor color(QString::fromStdString(palette_.depth_color(-elevation)));
                pixels[column] = color.rgba();
            }
        }
    }
}

void BathymetryMapLayer::rebuildContours() {
    contours_.clear();
    if (!loaded_ || rows_ < 2 || columns_ < 2) return;
    constexpr std::array<double, 6> levels{10.0, 50.0, 200.0, 500.0, 1000.0, 3000.0};
    contours_.resize(levels.size());
    for (size_t levelIndex = 0; levelIndex < levels.size(); ++levelIndex) {
        const double level = levels[levelIndex];
        QPainterPath& path = contours_[levelIndex];
        for (int row = 0; row < rows_ - 1; ++row) {
            const double northLat = yllcorner_ + (rows_ - row - 0.5) * cellSize_;
            const double southLat = northLat - cellSize_;
            for (int column = 0; column < columns_ - 1; ++column) {
                const size_t i = static_cast<size_t>(row) * columns_ + column;
                const std::array<size_t, 4> indexes{i, i + 1, i + 1 + columns_, i + columns_};
                std::array<double, 4> depths{};
                bool valid = true;
                for (size_t k = 0; k < 4; ++k) {
                    const double elevation = elevations_[indexes[k]];
                    if (!std::isfinite(elevation) || elevation == elevationNoData_) { valid = false; break; }
                    depths[k] = std::max(0.0, -elevation);
                }
                if (!valid) continue;
                const double westLon = xllcorner_ + (column + 0.5) * cellSize_;
                const double eastLon = westLon + cellSize_;
                const std::array<QPointF, 4> points{
                    QPointF(westLon, northLat), QPointF(eastLon, northLat),
                    QPointF(eastLon, southLat), QPointF(westLon, southLat)};
                std::array<QPointF, 4> crossings{};
                int count = 0;
                for (int edge = 0; edge < 4; ++edge) {
                    const int next = (edge + 1) % 4;
                    const double a = depths[edge], b = depths[next];
                    if ((a < level && b >= level) || (b < level && a >= level)) {
                        const double fraction = (level - a) / (b - a);
                        crossings[count++] = points[edge] + (points[next] - points[edge]) * fraction;
                    }
                }
                if (count == 2) {
                    path.moveTo(crossings[0]);
                    path.lineTo(crossings[1]);
                } else if (count == 4) {
                    path.moveTo(crossings[0]); path.lineTo(crossings[1]);
                    path.moveTo(crossings[2]); path.lineTo(crossings[3]);
                }
            }
        }
    }
}

void BathymetryMapLayer::draw(QPainter& painter, const QRectF& viewport,
                              double centerLatitude, double centerLongitude,
                              const QPointF& panNm, double pixelsPerNm) const {
    if (!loaded_ || colorized_.isNull() || !std::isfinite(pixelsPerNm) || pixelsPerNm <= 0.0)
        return;
    const double lonScale = 60.0 * std::cos(centerLatitude * 3.14159265358979323846 / 180.0);
    if (std::abs(lonScale) < 1.0e-6) return;
    const double topLatitude = yllcorner_ + rows_ * cellSize_;
    const double leftNm = (xllcorner_ - centerLongitude) * lonScale;
    const double topNm = (topLatitude - centerLatitude) * 60.0;
    const QPointF center = viewport.center();
    const QRectF target(
        center.x() + (leftNm - panNm.x()) * pixelsPerNm,
        center.y() - (topNm - panNm.y()) * pixelsPerNm,
        columns_ * cellSize_ * lonScale * pixelsPerNm,
        rows_ * cellSize_ * 60.0 * pixelsPerNm);
    painter.save();
    painter.setClipRect(viewport, Qt::IntersectClip);
    painter.drawImage(target, colorized_);
    painter.translate(center.x() - panNm.x() * pixelsPerNm,
                      center.y() + panNm.y() * pixelsPerNm);
    painter.scale(lonScale * pixelsPerNm, -60.0 * pixelsPerNm);
    painter.translate(-centerLongitude, -centerLatitude);
    QPen contourPen(QColor(QString::fromStdString(palette_.depth_contour)));
    contourPen.setWidthF(0.55);
    contourPen.setCosmetic(true);
    painter.setPen(contourPen);
    painter.setBrush(Qt::NoBrush);
    for (const auto& contour : contours_) painter.drawPath(contour);
    painter.restore();
}

bool BathymetryMapLayer::sampleAt(double latitude, double longitude,
                                  double& elevationMetres, int& tid) const {
    if (!loaded_ || !std::isfinite(latitude) || !std::isfinite(longitude)) return false;
    const double columnValue = (longitude - xllcorner_) / cellSize_;
    const double rowValue = (yllcorner_ + rows_ * cellSize_ - latitude) / cellSize_;
    const int column = static_cast<int>(std::floor(columnValue));
    const int row = static_cast<int>(std::floor(rowValue));
    if (column < 0 || column >= columns_ || row < 0 || row >= rows_) return false;
    const size_t index = static_cast<size_t>(row) * columns_ + column;
    elevationMetres = elevations_[index];
    const double source = tids_[index];
    tid = (!std::isfinite(source) || source == tidNoData_) ? 71 : static_cast<int>(source);
    return elevationMetres != elevationNoData_ && std::isfinite(elevationMetres);
}

const char* BathymetryMapLayer::sourceDescription(int tid) {
    switch (tid) {
        case 0: return "land";
        case 10: return "singlebeam";
        case 11: return "multibeam";
        case 12: return "seismic";
        case 13: return "isolated sounding";
        case 14: return "ENC sounding";
        case 15: return "bathymetric lidar";
        case 16: return "optical measurement";
        case 17: return "combined direct measurements";
        case 40: return "satellite-predicted";
        case 71: return "unknown source";
        case 72: return "steering point";
        default: return "unclassified source";
    }
}
