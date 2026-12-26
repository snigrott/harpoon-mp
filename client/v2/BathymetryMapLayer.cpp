#include "BathymetryMapLayer.hpp"
#include <QColor>
#include <QImage>
#include <QLineF>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <map>

namespace {
constexpr double LinesFromPixelsPerNm = 1.5; // Below this the lines would run together.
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
                              const QPointF& panNm, double pixelsPerNm, const std::vector<MapPalette::Band>& tints, bool lines) const {
    const double lonNm = 60.0 * std::cos(centerLatitude * 3.14159265358979323846 / 180.0);
    if (!isLoaded() || tints.empty() || !std::isfinite(pixelsPerNm) || pixelsPerNm <= 0.0 || lonNm < 1.0e-6) return;
    // Zoomed out, only every step-th cell is looked at.
    const int step = std::clamp(static_cast<int>(1.0 / pixelsPerNm), 1, 30);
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

    // Each cell gets the number of its tint.
    std::vector<uint8_t> tint_of(depths_->band_count() + 1, 0);
    for (size_t band = 1; band < tint_of.size(); ++band)
        for (size_t i = 0; i < tints.size(); ++i)
            if (depths_->band(static_cast<int>(band)).from_m >= tints[i].from_m) tint_of[band] = static_cast<uint8_t>(i);
    QImage view(right - left, bottom - top, QImage::Format_Indexed8);
    if (view.isNull()) return;
    QList<QRgb> colors(256, QColor(QString::fromStdString(tints.back().color)).rgb());
    for (size_t i = 0; i < tints.size() && i < 256; ++i) colors[static_cast<qsizetype>(i)] = QColor(QString::fromStdString(tints[i].color)).rgb();
    view.setColorTable(colors);
    std::vector<uint8_t> cells;
    for (int y = top; y < bottom; ++y) {
        depths_->row(y * step + step / 2, cells);
        uchar* out = view.scanLine(y - top);
        for (int x = left; x < right; ++x)
            *out++ = tint_of[cells[static_cast<size_t>((((x % width) + width) % width) * step + step / 2)]];
    }
    const auto screen = [&](double cellX, double cellY) {
        const double xNm = (cellX / perDegree - 180.0 - centerLongitude) * lonNm;
        const double yNm = (90.0 - cellY / perDegree - centerLatitude) * 60.0;
        return QPointF(viewport.center().x() + (xNm - panNm.x()) * pixelsPerNm, viewport.center().y() - (yNm - panNm.y()) * pixelsPerNm);
    };
    painter.save();
    painter.setClipRect(viewport, Qt::IntersectClip);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(QRectF(screen(left, top), screen(right, bottom)), view.convertToFormat(QImage::Format_ARGB32_Premultiplied));

    if (lines && pixelsPerNm >= LinesFromPixelsPerNm) {
        // Marching squares between cell centers, one depth step at a time.
        QList<QPointF> labels;
        for (size_t level = 1; level < tints.size(); ++level) {
            QList<QLineF> segments;
            QPointF label;
            double nearest = 1.0e9;
            for (int y = 0; y + 1 < view.height(); ++y) {
                const uchar* upper = view.constScanLine(y);
                const uchar* lower = view.constScanLine(y + 1);
                for (int x = 0; x + 1 < view.width(); ++x) {
                    const bool a = upper[x] >= level, b = upper[x + 1] >= level, c = lower[x + 1] >= level, d = lower[x] >= level;
                    if (a == b && b == c && c == d) continue;
                    QPointF crossing[4];
                    int count = 0;
                    const double cx = left + x + 0.5, cy = top + y + 0.5;
                    if (a != b) crossing[count++] = screen(cx + 0.5, cy);
                    if (b != c) crossing[count++] = screen(cx + 1.0, cy + 0.5);
                    if (c != d) crossing[count++] = screen(cx + 0.5, cy + 1.0);
                    if (d != a) crossing[count++] = screen(cx, cy + 0.5);
                    segments.append(QLineF(crossing[0], crossing[1]));
                    if (count == 4) segments.append(QLineF(crossing[2], crossing[3]));
                    const double off = QLineF(crossing[0], viewport.center()).length();
                    if (off < nearest) { nearest = off; label = crossing[0]; }
                }
            }
            if (segments.isEmpty()) continue;
            const QColor tint(QString::fromStdString(tints[level].color));
            painter.setPen(QPen(tint.lightness() < 128 ? tint.lighter(135) : tint.darker(120), 0.8));
            painter.drawLines(segments);
            if (std::any_of(labels.begin(), labels.end(), [&](const QPointF& other) { return std::abs(other.x() - label.x()) < 50 && std::abs(other.y() - label.y()) < 14; })) continue;
            labels.append(label);
            QFont font = painter.font();
            font.setPointSizeF(8.0);
            painter.setFont(font);
            const QString text = QStringLiteral("%1 m").arg(tints[level].from_m, 0, 'f', 0);
            painter.setPen(QColor(5, 25, 45, 200));
            painter.drawText(label + QPointF(1, 1), text);
            painter.setPen(QColor(210, 235, 245, 220));
            painter.drawText(label, text);
        }
    }
    painter.restore();
}
