#include "ElevationMapLayer.hpp"
#include "CellField.hpp"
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
constexpr double SmoothPixelsPerNm = 1.5;      // From here a cell is larger than a pixel, and gets smooth edges.
constexpr double ContourPixelsPerNm = 3.0;

QColor mixed(const QColor& a, const QColor& b, double part) {
    const auto mix = [part](int from, int to) { return static_cast<int>(std::lround(from + (to - from) * std::clamp(part, 0.0, 1.0))); };
    return QColor(mix(a.red(), b.red()), mix(a.green(), b.green()), mix(a.blue(), b.blue()));
}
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
                             const QPointF& panNm, double pixelsPerNm, const MapPalette::LandTints& tints, const MapPalette::ReliefInks& inks) const {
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
    constexpr int Bands = static_cast<int>(std::size(Lower));
    const QColor relief(QString::fromStdString(inks.relief));
    std::vector<QColor> color(Bands), level(Bands);
    QList<QRgb> colors(256, qRgba(0, 0, 0, 0)); // Band 0 leaves the land as it is.
    for (int i = 0; i < Bands; ++i) {
        const auto n = static_cast<size_t>(i);
        for (const auto& band : tints.elevation)
            if (Lower[i] >= band.from_m) color[n] = QColor(QString::fromStdString(band.color));
        level[n] = tints.level.empty() ? color[n] : QColor(QString::fromStdString(tints.level));
        for (int shade = 0; shade < 4; ++shade) {
            colors[i + 1 + shade * Shade] = mixed(color[n], relief, shade * inks.relief_strength).rgb();
            colors[i + 1 + Level + shade * Shade] = mixed(level[n], relief, shade * inks.relief_strength).rgb();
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
    if (pixelsPerNm >= SmoothPixelsPerNm) {
        const int columns = view.width(), rows = view.height();
        CellField band(columns, rows), shade(columns, rows), flat(columns, rows), known(columns, rows);
        for (int y = 0; y < rows; ++y) {
            const uchar* in = view.constScanLine(y);
            for (int x = 0; x < columns; ++x) {
                const int number = in[x] & (Level - 1);
                band.at(x, y) = static_cast<float>(std::max(1, number)) - 1.0f;
                shade.at(x, y) = static_cast<float>(in[x] / Shade);
                flat.at(x, y) = !number || (in[x] & Level) ? 1.0f : 0.0f;
                known.at(x, y) = number ? 1.0f : 0.0f;
            }
        }
        for (CellField* field : {&band, &flat}) { field->blur(); field->blur(); }
        shade.blur();
        known.blur();
        // All the colors there are: band, how level, how much in shade.
        constexpr int LevelSteps = 9, ShadeSteps = 25;
        std::vector<QRgb> mixes;
        for (int i = 0; i < Bands; ++i) for (int l = 0; l < LevelSteps; ++l) for (int d = 0; d < ShadeSteps; ++d)
            mixes.push_back(mixed(mixed(color[static_cast<size_t>(i)], level[static_cast<size_t>(i)], l / (LevelSteps - 1.0)), relief,
                                  3.0 * d / (ShadeSteps - 1.0) * inks.relief_strength).rgb());
        const QPointF origin = screen(left, top), end = screen(right, bottom);
        const double cellWidth = (end.x() - origin.x()) / columns, cellHeight = (end.y() - origin.y()) / rows;
        QImage picture(viewport.size().toSize(), QImage::Format_ARGB32_Premultiplied);
        const CellSampler across(picture.width(), columns, (viewport.left() + 0.5 - origin.x()) / cellWidth, 1.0 / cellWidth);
        std::vector<float> bandRow, shadeRow, flatRow, knownRow;
        for (int y = 0; y < picture.height(); ++y) {
            const double cell = (viewport.top() + y + 0.5 - origin.y()) / cellHeight;
            CellSampler::row(band, cell, bandRow);
            CellSampler::row(shade, cell, shadeRow);
            CellSampler::row(flat, cell, flatRow);
            CellSampler::row(known, cell, knownRow);
            QRgb* out = reinterpret_cast<QRgb*>(picture.scanLine(y));
            for (int x = 0; x < picture.width(); ++x) {
                if (across.value(knownRow, x) < 0.02f) { out[x] = 0; continue; }
                const int i = std::clamp(static_cast<int>(across.value(bandRow, x) + 0.5f), 0, Bands - 1);
                const int l = static_cast<int>(std::clamp((across.value(flatRow, x) - 0.4f) * 5.0f, 0.0f, 1.0f) * (LevelSteps - 1) + 0.5f);
                const int d = std::clamp(static_cast<int>(across.value(shadeRow, x) / 3.0f * (ShadeSteps - 1) + 0.5f), 0, ShadeSteps - 1);
                out[x] = mixes[static_cast<size_t>((i * LevelSteps + l) * ShadeSteps + d)];
            }
        }
        painter.save();
        painter.drawImage(viewport.topLeft(), picture);
        if (!inks.contour.empty() && pixelsPerNm >= ContourPixelsPerNm) {
            const QColor ink(QString::fromStdString(inks.contour));
            QColor line = ink;
            line.setAlphaF(static_cast<float>(inks.contour_strength));
            QFont font = painter.font();
            font.setPointSizeF(7.5);
            painter.setFont(font);
            QList<QRectF> taken;
            for (int i = 1; i < Bands; ++i) {
                const auto lines = band.contour(static_cast<float>(i) - 0.5f, [&](double x, double y) { return screen(left + x, top + y); });
                const bool heavy = Lower[i] == 300 || Lower[i] == 1500 || Lower[i] == 2700;
                painter.setPen(QPen(line, heavy ? 1.2 : 0.7));
                painter.drawLines(lines);
                const QString text = QString::number(Lower[i], 'f', 0);
                for (const QPointF& at : chart_text::along(lines, 420.0))
                    if (chart_text::take(taken, QFontMetricsF(font).boundingRect(text).translated(at).adjusted(-60, -40, 60, 40)))
                        chart_text::draw(painter, at, text, ink, color[static_cast<size_t>(i)]);
            }
        }
        painter.restore();
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(QRectF(screen(left, top), screen(right, bottom)), view.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    painter.restore();
}
