#include "ElevationMapLayer.hpp"
#include <QFile>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr int Tile = 1800, Columns = 12;   // 30 degrees, one pixel to the arc-minute.
constexpr int Level = 16;                  // Added to the band of nearly level ground.
constexpr int Shade = 32;                  // One to three times this is added for shaded relief.
constexpr double Lower[]{0, 100, 150, 200, 300, 600, 1200, 1500, 1800, 2700, 3600, 5000}; // The bands of the data.
constexpr double TileDetailPixelsPerNm = 0.5; // Below this the world image is fine enough.
}

bool ElevationMapLayer::load(const QString& folder, QString& error) {
    QImage world(folder + "/world.png");
    if (world.format() != QImage::Format_Indexed8 || world.width() != 5400 || world.height() != 2700) {
        error = QStringLiteral("cannot read %1/world.png").arg(folder);
        return false;
    }
    folder_ = folder;
    world_ = std::move(world);
    tiles_.clear();
    return true;
}

const QImage& ElevationMapLayer::tile(int row, int column) const {
    const int key = row * Columns + column;
    auto it = tiles_.find(key);
    if (it == tiles_.end()) {
        const QString path = QStringLiteral("%1/r%2c%3.png").arg(folder_).arg(row).arg(column, 2, 10, QLatin1Char('0'));
        QImage image;
        if (QFile::exists(path)) image.load(path); // A missing tile is open sea.
        if (image.format() != QImage::Format_Indexed8 || image.width() != Tile || image.height() != Tile) image = {};
        it = tiles_.insert(key, std::move(image));
    }
    return *it;
}

void ElevationMapLayer::draw(QPainter& painter, const QRectF& viewport, double centerLatitude, double centerLongitude,
                             const QPointF& panNm, double pixelsPerNm, const MapPalette::LandTints& tints) const {
    const double lonNm = 60.0 * std::cos(centerLatitude * 3.14159265358979323846 / 180.0);
    if (!isLoaded() || !std::isfinite(pixelsPerNm) || pixelsPerNm <= 0.0 || lonNm < 1.0e-6) return;
    const bool detailed = pixelsPerNm >= TileDetailPixelsPerNm;
    const int perDegree = detailed ? 60 : 15, width = 360 * perDegree, height = 180 * perDegree;
    // Cells of the grid in view; columns run on past the date line and are wrapped below.
    const double halfX = viewport.width() / (2.0 * pixelsPerNm), halfY = viewport.height() / (2.0 * pixelsPerNm);
    const auto column = [&](double xNm) { return (centerLongitude + xNm / lonNm + 180.0) * perDegree; };
    const auto row = [&](double yNm) { return (90.0 - centerLatitude - yNm / 60.0) * perDegree; };
    const double middle = column(0.0);
    const int left = static_cast<int>(std::floor(std::max(column(panNm.x() - halfX), middle - width / 2))) - 1;
    const int right = static_cast<int>(std::ceil(std::min(column(panNm.x() + halfX), middle + width / 2))) + 1;
    const int top = std::max(0, static_cast<int>(std::floor(row(panNm.y() + halfY))) - 1);
    const int bottom = std::min(height, static_cast<int>(std::ceil(row(panNm.y() - halfY))) + 1);
    if (left >= right || top >= bottom) return;

    QImage view(right - left, bottom - top, QImage::Format_Indexed8);
    if (view.isNull()) return;
    QList<QRgb> colors(256, qRgba(0, 0, 0, 0)); // Band 0 leaves the land as it is.
    for (int i = 0; i < static_cast<int>(std::size(Lower)); ++i) {
        QColor color;
        for (const auto& band : tints.elevation)
            if (Lower[i] >= band.from_m) color = QColor(QString::fromStdString(band.color));
        const QColor level = tints.level.empty() ? color : QColor(QString::fromStdString(tints.level));
        for (int shade = 0; shade < 4; ++shade) {
            const int darker = 100 + shade * 14;
            colors[i + 1 + shade * Shade] = color.darker(darker).rgb();
            colors[i + 1 + Level + shade * Shade] = level.darker(darker).rgb();
        }
    }
    view.setColorTable(colors);
    view.fill(0);
    const int block = detailed ? Tile : width;
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right;) {
            const int wrapped = ((x % width) + width) % width, within = wrapped % block;
            const int run = std::min(right - x, block - within);
            const QImage& source = detailed ? tile(y / Tile, wrapped / Tile) : world_;
            if (!source.isNull())
                std::memcpy(view.scanLine(y - top) + (x - left), source.constScanLine(detailed ? y % Tile : y) + within, static_cast<size_t>(run));
            x += run;
        }

    const auto screen = [&](double cellX, double cellY) {
        const double xNm = (cellX / perDegree - 180.0 - centerLongitude) * lonNm;
        const double yNm = (90.0 - cellY / perDegree - centerLatitude) * 60.0;
        return QPointF(viewport.center().x() + (xNm - panNm.x()) * pixelsPerNm, viewport.center().y() - (yNm - panNm.y()) * pixelsPerNm);
    };
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(QRectF(screen(left, top), screen(right, bottom)), view.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    painter.restore();
}
