#include "BathymetryMapLayer.hpp"
#include "CellField.hpp"
#include <QColor>
#include <QImage>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <map>

namespace {
constexpr double CellPixels = 2.0; // Lines need cells of at least this size.
constexpr double LabelsApart = 420.0;
}

bool BathymetryMapLayer::load(const QString& path, QString& error) {
    // Every map of this program shows the same sea.
    static std::map<QString, std::weak_ptr<const SeaDepths>> shared;
    depths_ = shared[path].lock();
    if (depths_) return true;
    auto depths = std::make_shared<SeaDepths>();
    std::string problem;
    if (!depths->load(std::filesystem::path(path.toStdU16String()), problem)) { error = QString::fromStdString(problem); return false; }
    depths_ = std::move(depths);
    shared[path] = depths_;
    return true;
}

void BathymetryMapLayer::draw(QPainter& painter, const MapView& view, const std::vector<MapPalette::Band>& tints, const Lines& lines) const {
    if (!isLoaded() || tints.empty() || !view.usable()) return;
    const QRectF& viewport = view.area;
    // Zoomed out, only every step-th cell is looked at. Steps divide a degree, so that the world closes.
    const double scale = view.middleScale();
    int step = 30;
    for (const int candidate : {20, 15, 12, 10, 6, 5, 4, 3, 2, 1})
        if (candidate * scale >= (lines.depths_m.empty() ? 0.5 : CellPixels)) step = candidate;
    const double perDegree = static_cast<double>(SeaDepths::PER_DEGREE) / step;
    const int width = SeaDepths::WIDTH / step, height = SeaDepths::HEIGHT / step;
    const auto extent = view.extent();
    const int top = std::clamp(static_cast<int>(std::floor((90.0 - extent.north) * perDegree)) - 1, 0, height - 1);
    const int bottom = std::clamp(static_cast<int>(std::ceil((90.0 - extent.south) * perDegree)) + 1, top + 1, height);

    // Each cell gets the number of its level: from where a tint or a line begins.
    std::vector<double> levels;
    for (const auto& tint : tints) levels.push_back(tint.from_m);
    levels.insert(levels.end(), lines.depths_m.begin(), lines.depths_m.end());
    std::sort(levels.begin(), levels.end());
    levels.erase(std::unique(levels.begin(), levels.end()), levels.end());
    std::vector<uint8_t> level_of(depths_->band_count() + 1, 0);
    for (size_t band = 1; band < level_of.size(); ++band)
        for (size_t i = 0; i < levels.size() && i < 256; ++i)
            if (depths_->band(static_cast<int>(band)).from_m >= levels[i]) level_of[band] = static_cast<uint8_t>(i);
    QList<QRgb> colors(256, QColor(QString::fromStdString(tints.back().color)).rgb());
    for (size_t i = 0; i < levels.size() && i < 256; ++i)
        for (const auto& tint : tints)
            if (levels[i] >= tint.from_m) colors[static_cast<qsizetype>(i)] = QColor(QString::fromStdString(tint.color)).rgb();
    // The cells of the latitudes in view, all around the world.
    std::vector<uint8_t> grid(static_cast<size_t>(width) * static_cast<size_t>(bottom - top)), cells;
    for (int y = top; y < bottom; ++y) {
        depths_->row(y * step + step / 2, cells);
        uint8_t* out = grid.data() + static_cast<size_t>(y - top) * static_cast<size_t>(width);
        for (int x = 0; x < width; ++x) out[x] = cells[static_cast<size_t>(x * step + step / 2)];
    }
    const auto band_of = [&](int column, int row) {
        column %= width;
        if (column < 0) column += width;
        return grid[static_cast<size_t>(std::clamp(row, top, bottom - 1) - top) * static_cast<size_t>(width) + static_cast<size_t>(column)];
    };
    painter.save();
    painter.setClipRect(viewport, Qt::IntersectClip);
    if (lines.depths_m.empty()) {
        QImage picture(viewport.size().toSize(), QImage::Format_RGB32);
        if (!picture.isNull()) {
            QRgb* pixels = reinterpret_cast<QRgb*>(picture.bits());
            const auto stride = picture.bytesPerLine() / 4;
            const QRgb* ink = colors.constData();
            each_place(view, viewport.topLeft() + QPointF(0.5, 0.5), 1.0, picture.width(), picture.height(), [&](int x, int y, double lon, double lat) {
                pixels[y * stride + x] = ink[level_of[band_of(static_cast<int>(std::floor((lon + 180.0) * perDegree)), static_cast<int>(std::floor((90.0 - lat) * perDegree)))]];
            });
        }
        painter.drawImage(viewport.topLeft(), picture);
        painter.restore();
        return;
    }
    const FieldGrid at_screen(view, 0.7 * step * scale);
    CellField field(at_screen.columns, at_screen.rows);
    std::vector<uint8_t> land(static_cast<size_t>(field.width()) * static_cast<size_t>(field.height())); // Where there is no depth.
    each_place(view, at_screen.middle(), at_screen.apart, field.width(), field.height(), [&](int x, int y, double lon, double lat) {
        const double column = (lon + 180.0) * perDegree - 0.5, row = (90.0 - lat) * perDegree - 0.5;
        const int left = static_cast<int>(std::floor(column)), upper = static_cast<int>(std::floor(row));
        const float right = static_cast<float>(column - left), lower = static_cast<float>(row - upper);
        const auto level = [&](int dx, int dy) { return static_cast<float>(level_of[band_of(left + dx, upper + dy)]); };
        field.at(x, y) = (level(0, 0) * (1.0f - right) + level(1, 0) * right) * (1.0f - lower) + (level(0, 1) * (1.0f - right) + level(1, 1) * right) * lower;
        land[static_cast<size_t>(y) * static_cast<size_t>(field.width()) + static_cast<size_t>(x)] = !band_of(left + (right >= 0.5f), upper + (lower >= 0.5f));
    });
    field.blur();
    field.blur();
    QImage picture(viewport.size().toSize(), QImage::Format_RGB32);
    const CellSampler across(picture.width(), field.width(), (viewport.left() + 0.5 - at_screen.corner.x()) / at_screen.apart, 1.0 / at_screen.apart);
    std::vector<float> depthRow;
    for (int y = 0; y < picture.height(); ++y) {
        CellSampler::row(field, (viewport.top() + y + 0.5 - at_screen.corner.y()) / at_screen.apart, depthRow);
        QRgb* out = reinterpret_cast<QRgb*>(picture.scanLine(y));
        for (int x = 0; x < picture.width(); ++x) out[x] = colors[static_cast<int>(across.value(depthRow, x) + 0.5f)];
    }
    painter.drawImage(viewport.topLeft(), picture);

    QFont font = painter.font();
    font.setPointSizeF(8.0);
    font.setItalic(true);
    painter.setFont(font);
    QList<QRectF> taken;
    const double shallowest = scale < 0.6 ? 1000.0 : scale < 1.5 ? 200.0 : scale < 4.0 ? 50.0 : 0.0;
    for (const double depth : lines.depths_m) {
        if (depth <= 0.0 || depth < shallowest) continue;
        const auto level = std::lower_bound(levels.begin(), levels.end(), depth) - levels.begin();
        const auto segments = field.contour(static_cast<float>(level) - 0.5f, [&](double x, double y) { return at_screen.screen(x, y); });
        const bool heavy = depth == 200.0 || depth == 1000.0 || depth == 4000.0;
        QColor ink = lines.ink;
        ink.setAlpha(static_cast<int>((heavy ? 230 : 170) * lines.strength));
        painter.setPen(QPen(ink, heavy ? 1.3 : 0.8));
        painter.drawLines(segments);
        const QString text = QString::number(depth, 'f', 0);
        for (const QPointF& at : chart_text::along(segments, LabelsApart)) {
            const int x = static_cast<int>((at.x() - at_screen.corner.x()) / at_screen.apart), y = static_cast<int>((at.y() - at_screen.corner.y()) / at_screen.apart);
            bool dry = false; // The land will cover it.
            for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
                dry = dry || (x + dx >= 0 && y + dy >= 0 && x + dx < field.width() && y + dy < field.height() && land[static_cast<size_t>(y + dy) * static_cast<size_t>(field.width()) + static_cast<size_t>(x + dx)]);
            if (dry || !chart_text::take(taken, QFontMetricsF(font).boundingRect(text).translated(at).adjusted(-30, -12, 30, 12))) continue;
            chart_text::draw(painter, at + QPointF(-8, 4), text, lines.ink, QColor(colors[static_cast<int>(level)]));
        }
    }
    painter.restore();
}
