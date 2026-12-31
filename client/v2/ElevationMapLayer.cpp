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

void ElevationMapLayer::draw(QPainter& painter, const MapView& view, const MapPalette::LandTints& tints, const MapPalette::ReliefInks& inks) const {
    if (!isLoaded() || !view.usable()) return;
    const QRectF& viewport = view.area;
    const double scale = view.middleScale();
    const bool detailed = scale >= TileDetailPixelsPerNm;
    const int perDegree = detailed ? 60 : 15, width = 360 * perDegree, height = 180 * perDegree;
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
    std::vector<const QImage*> sheets(static_cast<size_t>(Columns * 6), nullptr); // Asked for once each.
    const auto cell = [&](int column, int row) -> uchar {
        column %= width;
        if (column < 0) column += width;
        row = std::clamp(row, 0, height - 1);
        if (!detailed) return world_.constScanLine(row)[column];
        const QImage*& sheet = sheets[static_cast<size_t>(row / Tile * Columns + column / Tile)];
        if (!sheet) sheet = &tile(row / Tile, column / Tile);
        return sheet->isNull() ? uchar{0} : sheet->constScanLine(row % Tile)[column % Tile];
    };
    // The four cells around a place, and how far it is on to the second of each pair.
    struct Around { uchar cell[4]; float right, lower; };
    const auto around = [&](double lon, double lat) {
        const double column = (lon + 180.0) * perDegree - 0.5, row = (90.0 - lat) * perDegree - 0.5;
        const int left = static_cast<int>(std::floor(column)), upper = static_cast<int>(std::floor(row));
        return Around{{cell(left, upper), cell(left + 1, upper), cell(left, upper + 1), cell(left + 1, upper + 1)}, static_cast<float>(column - left), static_cast<float>(row - upper)};
    };
    const auto mix = [](const Around& a, const auto& value) {
        return (value(a.cell[0]) * (1.0f - a.right) + value(a.cell[1]) * a.right) * (1.0f - a.lower) + (value(a.cell[2]) * (1.0f - a.right) + value(a.cell[3]) * a.right) * a.lower;
    };
    if (scale >= SmoothPixelsPerNm) {
        const FieldGrid at_screen(view, 0.7 * scale);
        const int columns = at_screen.columns, rows = at_screen.rows;
        CellField band(columns, rows), shade(columns, rows), flat(columns, rows), known(columns, rows);
        each_place(view, at_screen.middle(), at_screen.apart, columns, rows, [&](int x, int y, double lon, double lat) {
            const Around a = around(lon, lat);
            band.at(x, y) = mix(a, [](uchar in) { return static_cast<float>(std::max(1, in & (Level - 1))) - 1.0f; });
            shade.at(x, y) = mix(a, [](uchar in) { return static_cast<float>(in / Shade); });
            flat.at(x, y) = mix(a, [](uchar in) { return !(in & (Level - 1)) || (in & Level) ? 1.0f : 0.0f; });
            known.at(x, y) = mix(a, [](uchar in) { return in & (Level - 1) ? 1.0f : 0.0f; });
        });
        for (CellField* field : {&band, &flat}) { field->blur(); field->blur(); }
        shade.blur();
        known.blur();
        // All the colors there are: band, how level, how much in shade.
        constexpr int LevelSteps = 9, ShadeSteps = 25;
        std::vector<QRgb> mixes;
        for (int i = 0; i < Bands; ++i) for (int l = 0; l < LevelSteps; ++l) for (int d = 0; d < ShadeSteps; ++d)
            mixes.push_back(mixed(mixed(color[static_cast<size_t>(i)], level[static_cast<size_t>(i)], l / (LevelSteps - 1.0)), relief,
                                  3.0 * d / (ShadeSteps - 1.0) * inks.relief_strength).rgb());
        QImage picture(viewport.size().toSize(), QImage::Format_ARGB32_Premultiplied);
        const CellSampler across(picture.width(), columns, (viewport.left() + 0.5 - at_screen.corner.x()) / at_screen.apart, 1.0 / at_screen.apart);
        std::vector<float> bandRow, shadeRow, flatRow, knownRow;
        for (int y = 0; y < picture.height(); ++y) {
            const double level_row = (viewport.top() + y + 0.5 - at_screen.corner.y()) / at_screen.apart;
            CellSampler::row(band, level_row, bandRow);
            CellSampler::row(shade, level_row, shadeRow);
            CellSampler::row(flat, level_row, flatRow);
            CellSampler::row(known, level_row, knownRow);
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
        if (!inks.contour.empty() && scale >= ContourPixelsPerNm) {
            const QColor ink(QString::fromStdString(inks.contour));
            QColor line = ink;
            line.setAlphaF(static_cast<float>(inks.contour_strength));
            QFont font = painter.font();
            font.setPointSizeF(7.5);
            painter.setFont(font);
            QList<QRectF> taken;
            for (int i = 1; i < Bands; ++i) {
                const auto lines = band.contour(static_cast<float>(i) - 0.5f, [&](double x, double y) { return at_screen.screen(x, y); });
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
    QImage picture(viewport.size().toSize(), QImage::Format_ARGB32_Premultiplied);
    if (picture.isNull()) return;
    QRgb* pixels = reinterpret_cast<QRgb*>(picture.bits());
    const auto stride = picture.bytesPerLine() / 4;
    const QRgb* ink = colors.constData();
    each_place(view, viewport.topLeft() + QPointF(0.5, 0.5), 1.0, picture.width(), picture.height(), [&](int x, int y, double lon, double lat) {
        const Around a = around(lon, lat);
        QRgb& out = pixels[y * stride + x];
        if (a.cell[0] == a.cell[1] && a.cell[1] == a.cell[2] && a.cell[2] == a.cell[3]) { out = ink[a.cell[0]]; return; }
        const auto part = [&](int shift) { return static_cast<QRgb>(mix(a, [&](uchar in) { return static_cast<float>(ink[in] >> shift & 255); }) + 0.5f) << shift; }; // Opaque or nothing, so already premultiplied.
        out = part(24) | part(16) | part(8) | part(0);
    });
    painter.drawImage(viewport.topLeft(), picture);
}
