#include "SeaUseLayer.hpp"
#include "CellField.hpp"
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <map>

bool SeaUseLayer::load(const QString& path, QString& error) {
    static std::map<QString, std::weak_ptr<const SeaUse>> shared; // One copy for every map of this program.
    data_ = shared[path].lock();
    if (data_) return true;
    auto use = std::make_shared<SeaUse>();
    std::string problem;
    if (!use->load(std::filesystem::path(path.toStdU16String()), problem)) { error = QString::fromStdString(problem); return false; }
    data_ = std::move(use);
    shared[path] = data_;
    return true;
}

void SeaUseLayer::draw(QPainter& painter, const MapView& view, bool lanes, bool areas, bool dark, const QColor& sea) const {
    if (!data_ || !view.usable()) return;
    const QRectF& viewport = view.area;
    const auto extent = view.extent();
    const auto seen = [&](const std::vector<SeaUse::Point>& points) {
        double lon = points.front().lon, left = lon, right = lon, below = points.front().lat, above = below;
        for (size_t i = 1; i < points.size(); ++i) {
            lon += SeaUse::wrapped(points[i].lon - points[i - 1].lon);
            left = std::min(left, lon); right = std::max(right, lon); below = std::min(below, points[i].lat); above = std::max(above, points[i].lat);
        }
        return extent.meets(left - 0.2, right + 0.2, below - 0.2, above + 0.2);
    };
    // The lines of the chart files are straight in longitude and latitude, so long ones bend here.
    const auto line = [&](const std::vector<SeaUse::Point>& points) {
        QPolygonF result;
        for (size_t i = 0; i < points.size(); ++i) {
            if (i) {
                const auto& from = points[i - 1];
                const double east = SeaUse::wrapped(points[i].lon - from.lon), north = points[i].lat - from.lat;
                const int parts = std::clamp(static_cast<int>(std::max(std::abs(east), std::abs(north))), 1, 180);
                for (int k = 1; k < parts; ++k) result.append(view.screen(from.lon + east * k / parts, from.lat + north * k / parts));
            }
            result.append(view.screen(points[i]));
        }
        return result;
    };
    // As on a sea chart, both are magenta: ranges toward red, lanes toward violet.
    const QColor range = dark ? QColor(236, 112, 150) : QColor(176, 28, 92), lane = dark ? QColor(196, 150, 236) : QColor(118, 48, 160);
    const auto faint = [](QColor color, int alpha) { color.setAlpha(alpha); return color; };
    painter.save();
    painter.setClipRect(viewport, Qt::IntersectClip);
    QList<QRectF> taken;
    QFont font = painter.font();
    font.setItalic(true);
    font.setPointSizeF(7.5);
    struct Label { QPointF at; QString text; QColor ink; };
    QList<Label> labels;
    if (areas) {
        painter.setFont(font);
        for (const bool closed : {false, true})
            for (const auto& area : data_->areas) {
                if (area.strong != closed || std::none_of(area.rings.begin(), area.rings.end(), seen)) continue;
                QPainterPath path;
                path.setFillRule(Qt::OddEvenFill);
                for (const auto& ring : area.rings) path.addPolygon(line(ring));
                const QRectF box = path.boundingRect();
                if (!box.intersects(viewport) || std::max(box.width(), box.height()) < 4.0) continue;
                painter.fillPath(path, faint(range, closed ? 34 : 9));
                if (closed && std::min(box.width(), box.height()) > 14.0) painter.fillPath(path, QBrush(faint(range, 70), Qt::BDiagPattern));
                QPen edge(faint(range, closed ? 190 : 120), closed ? 1.1 : 0.9);
                if (!closed) edge.setDashPattern({3, 4});
                painter.strokePath(path, edge);
                const QString name = QString::fromStdString(area.name);
                const QRectF size = QFontMetricsF(font).boundingRect(name);
                if (size.width() > box.width() - 6.0 || box.height() < 16.0) continue;
                const QPointF at(box.center().x() - size.width() / 2.0, box.center().y() + size.height() / 3.0);
                if (path.contains(box.center()) && chart_text::take(taken, size.translated(at).adjusted(-4, -2, 4, 2))) labels.append({at, name, range});
            }
    }
    if (lanes) {
        for (const auto& shape : data_->traffic) {
            if (std::none_of(shape.rings.begin(), shape.rings.end(), seen)) continue;
            QPainterPath path;
            for (const auto& ring : shape.rings) path.addPolygon(line(ring));
            const QRectF box = path.boundingRect();
            if (!box.intersects(viewport) || std::max(box.width(), box.height()) < 8.0) continue;
            painter.fillPath(path, faint(lane, shape.strong ? 26 : 80));
            if (shape.strong) painter.strokePath(path, QPen(faint(lane, 130), 0.8));
        }
        for (const auto& entry : data_->lanes) {
            if (!seen(entry.line)) continue;
            const QPolygonF way = line(entry.line);
            if (!way.boundingRect().adjusted(-8, -8, 8, 8).intersects(viewport)) continue;
            QPainterPath path;
            path.addPolygon(way);
            using Kind = SeaUse::LaneKind;
            const double wide = entry.kind == Kind::Major ? 7.0 : entry.kind == Kind::Middle || entry.kind == Kind::Recommended ? 5.0 : 0.0;
            if (wide > 0.0) painter.strokePath(path, QPen(faint(lane, 42), wide, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
            QPen middle(faint(lane, wide > 0.0 ? 190 : 150), wide > 5.0 ? 1.3 : 1.0);
            middle.setDashPattern(entry.kind == Kind::Estimate ? QList<qreal>{1.5, 5} : QList<qreal>{10, 5});
            painter.strokePath(path, middle);
        }
    }
    for (const Label& label : labels) chart_text::draw(painter, label.at, label.text, label.ink, sea);
    painter.restore();
}
