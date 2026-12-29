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

void BathymetryMapLayer::draw(QPainter& painter, const QRectF& viewport, double centerLatitude, double centerLongitude,
                              const QPointF& panNm, double pixelsPerNm, const std::vector<MapPalette::Band>& tints, const Lines& lines) const {
    const double lonNm = 60.0 * std::cos(centerLatitude * 3.14159265358979323846 / 180.0);
    if (!isLoaded() || tints.empty() || !std::isfinite(pixelsPerNm) || pixelsPerNm <= 0.0 || lonNm < 1.0e-6) return;
    // Zoomed out, only every step-th cell is looked at. Steps divide a degree, so that the world closes.
    int step = 30;
    for (const int candidate : {20, 15, 12, 10, 6, 5, 4, 3, 2, 1})
        if (candidate * pixelsPerNm >= (lines.depths_m.empty() ? 0.5 : CellPixels)) step = candidate;
    const double perDegree = static_cast<double>(SeaDepths::PER_DEGREE) / step;
    const int width = SeaDepths::WIDTH / step, height = SeaDepths::HEIGHT / step;
    const double halfX = viewport.width() / (2.0 * pixelsPerNm), halfY = viewport.height() / (2.0 * pixelsPerNm);
    const auto column = [&](double xNm) { return (centerLongitude + xNm / lonNm + 180.0) * perDegree; };
    const auto row = [&](double yNm) { return (90.0 - centerLatitude - yNm / 60.0) * perDegree; };
    const double middle = column(0.0);
    const int left = static_cast<int>(std::floor(std::max(column(panNm.x() - halfX), middle - width / 2))) - 1;
    const int right = static_cast<int>(std::ceil(std::min(column(panNm.x() + halfX), middle + width / 2))) + 1;
    const int top = std::max(0, static_cast<int>(std::floor(row(panNm.y() + halfY))) - 1);
    const int bottom = std::min(height, static_cast<int>(std::ceil(row(panNm.y() - halfY))) + 1);
    if (left >= right || top >= bottom) return;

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
    QImage view(right - left, bottom - top, QImage::Format_Indexed8);
    if (view.isNull()) return;
    QList<QRgb> colors(256, QColor(QString::fromStdString(tints.back().color)).rgb());
    for (size_t i = 0; i < levels.size() && i < 256; ++i)
        for (const auto& tint : tints)
            if (levels[i] >= tint.from_m) colors[static_cast<qsizetype>(i)] = QColor(QString::fromStdString(tint.color)).rgb();
    view.setColorTable(colors);
    QImage land(view.size(), QImage::Format_Grayscale8); // Where there is no depth.
    std::vector<uint8_t> cells;
    for (int y = top; y < bottom; ++y) {
        depths_->row(y * step + step / 2, cells);
        uchar* out = view.scanLine(y - top);
        uchar* dry = land.scanLine(y - top);
        for (int x = left; x < right; ++x) {
            const uint8_t band = cells[static_cast<size_t>((((x % width) + width) % width) * step + step / 2)];
            *out++ = level_of[band];
            *dry++ = band ? 0 : 1;
        }
    }
    const auto screen = [&](double cellX, double cellY) {
        const double xNm = (cellX / perDegree - 180.0 - centerLongitude) * lonNm;
        const double yNm = (90.0 - cellY / perDegree - centerLatitude) * 60.0;
        return QPointF(viewport.center().x() + (xNm - panNm.x()) * pixelsPerNm, viewport.center().y() - (yNm - panNm.y()) * pixelsPerNm);
    };
    painter.save();
    painter.setClipRect(viewport, Qt::IntersectClip);
    if (lines.depths_m.empty()) {
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(QRectF(screen(left, top), screen(right, bottom)), view.convertToFormat(QImage::Format_ARGB32_Premultiplied));
        painter.restore();
        return;
    }
    CellField field(view.width(), view.height());
    for (int y = 0; y < field.height(); ++y)
        for (int x = 0; x < field.width(); ++x) field.at(x, y) = view.constScanLine(y)[x];
    field.blur();
    field.blur();
    const QPointF origin = screen(left, top), end = screen(right, bottom);
    const double cellWidth = (end.x() - origin.x()) / field.width(), cellHeight = (end.y() - origin.y()) / field.height();
    QImage picture(viewport.size().toSize(), QImage::Format_RGB32);
    const CellSampler across(picture.width(), field.width(), (viewport.left() + 0.5 - origin.x()) / cellWidth, 1.0 / cellWidth);
    std::vector<float> depthRow;
    for (int y = 0; y < picture.height(); ++y) {
        CellSampler::row(field, (viewport.top() + y + 0.5 - origin.y()) / cellHeight, depthRow);
        QRgb* out = reinterpret_cast<QRgb*>(picture.scanLine(y));
        for (int x = 0; x < picture.width(); ++x) out[x] = colors[static_cast<int>(across.value(depthRow, x) + 0.5f)];
    }
    painter.drawImage(viewport.topLeft(), picture);

    QFont font = painter.font();
    font.setPointSizeF(8.0);
    font.setItalic(true);
    painter.setFont(font);
    QList<QRectF> taken;
    const double shallowest = pixelsPerNm < 0.6 ? 1000.0 : pixelsPerNm < 1.5 ? 200.0 : pixelsPerNm < 4.0 ? 50.0 : 0.0;
    for (const double depth : lines.depths_m) {
        if (depth <= 0.0 || depth < shallowest) continue;
        const auto level = std::lower_bound(levels.begin(), levels.end(), depth) - levels.begin();
        const auto segments = field.contour(static_cast<float>(level) - 0.5f, [&](double x, double y) { return screen(left + x, top + y); });
        const bool heavy = depth == 200.0 || depth == 1000.0 || depth == 4000.0;
        QColor ink = lines.ink;
        ink.setAlpha(static_cast<int>((heavy ? 230 : 170) * lines.strength));
        painter.setPen(QPen(ink, heavy ? 1.3 : 0.8));
        painter.drawLines(segments);
        const QString text = QString::number(depth, 'f', 0);
        for (const QPointF& at : chart_text::along(segments, LabelsApart)) {
            const int x = static_cast<int>((at.x() - origin.x()) / cellWidth), y = static_cast<int>((at.y() - origin.y()) / cellHeight);
            bool dry = false; // The land will cover it.
            for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx)
                dry = dry || (land.valid(x + dx, y + dy) && land.constScanLine(y + dy)[x + dx]);
            if (dry || !chart_text::take(taken, QFontMetricsF(font).boundingRect(text).translated(at).adjusted(-30, -12, 30, 12))) continue;
            chart_text::draw(painter, at + QPointF(-8, 4), text, lines.ink, QColor(colors[static_cast<int>(level)]));
        }
    }
    painter.restore();
}
