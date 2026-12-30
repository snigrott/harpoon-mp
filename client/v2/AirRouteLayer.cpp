#include "AirRouteLayer.hpp"
#include "CellField.hpp"
#include <QPainter>
#include <QPainterPath>
#include <map>

bool AirRouteLayer::load(const QString& path, QString& error) {
    static std::map<QString, std::weak_ptr<const AirUse>> shared; // One copy for every map of this program.
    data_ = shared[path].lock();
    if (data_) return true;
    auto use = std::make_shared<AirUse>();
    std::string problem;
    if (!use->load(std::filesystem::path(path.toStdU16String()), problem)) { error = QString::fromStdString(problem); return false; }
    data_ = std::move(use);
    shared[path] = data_;
    return true;
}

void AirRouteLayer::draw(QPainter& painter, const QRectF& viewport, double centerLatitude, double centerLongitude, const QPointF& panNm,
                         double pixelsPerNm, bool dark, const QColor& ground) const {
    const double lonNm = 60.0 * std::cos(centerLatitude * 3.14159265358979323846 / 180.0);
    if (!data_ || !std::isfinite(pixelsPerNm) || pixelsPerNm <= 0.0 || lonNm < 1.0e-6) return;
    const auto place = [&](double lon, double lat) { // "lon" counts from the middle of the map.
        return QPointF(viewport.center().x() + (lon * lonNm - panNm.x()) * pixelsPerNm, viewport.center().y() - ((lat - centerLatitude) * 60.0 - panNm.y()) * pixelsPerNm);
    };
    const QColor ink = dark ? QColor(126, 200, 196) : QColor(24, 106, 112);
    const auto faint = [&](int alpha) { QColor color = ink; color.setAlpha(alpha); return color; };
    painter.save();
    painter.setClipRect(viewport, Qt::IntersectClip);

    // High airways, as on an en-route chart; closer in the low ones too, thinner.
    const double across = viewport.width() / pixelsPerNm;
    const auto& ways = data_->airways;
    const auto spot = [&](uint32_t fix, double nearLon) { const auto& p = ways.fixes[fix].at; return place(nearLon + AirUse::wrapped(p.lon - centerLongitude - nearLon), p.lat); };
    painter.setBrush(Qt::NoBrush);
    QVector<QLineF> high, low;
    const bool showLow = across < 320.0;
    for (const auto& s : ways.segments) {
        if (!(s.level & Airways::High) && !showLow) continue;
        const double lon = AirUse::wrapped(ways.fixes[s.a].at.lon - centerLongitude);
        const QLineF line(spot(s.a, lon), spot(s.b, lon));
        if (QRectF(line.p1(), line.p2()).normalized().adjusted(-1, -1, 1, 1).intersects(viewport)) (s.level & Airways::High ? high : low).append(line);
    }
    // Far out they would cover the map, so they fade.
    painter.setPen(QPen(faint(across > 3000.0 ? 30 : across > 1500.0 ? 55 : across > 700.0 ? 90 : 140), across > 700.0 ? 0.6 : 0.9));
    painter.drawLines(high);
    QPen thin(faint(80), 0.7);
    thin.setDashPattern({6, 4});
    painter.setPen(thin);
    painter.drawLines(low);

    // Airports: a runway true to size once it can be seen, before that a mark along it.
    QFont font = painter.font();
    font.setPointSizeF(7.5);
    painter.setFont(font);
    struct Label { QPointF at; QString text; };
    QList<Label> labels;
    QList<QRectF> taken;
    std::vector<const AirUse::Airport*> fields;
    for (const auto& a : data_->airports) {
        if (a.traffic < (across > 3000.0 ? 150 : across > 1200.0 ? 40 : across > 500.0 ? 5 : 1) && !(a.military && across < 500.0)) continue;
        if (viewport.adjusted(-20, -20, 20, 20).contains(place(AirUse::wrapped(a.at.lon - centerLongitude), a.at.lat))) fields.push_back(&a);
    }
    std::stable_sort(fields.begin(), fields.end(), [](const auto* a, const auto* b) { return a->traffic > b->traffic; });
    for (const auto* a : fields) {
        const QPointF at = place(AirUse::wrapped(a->at.lon - centerLongitude), a->at.lat);
        painter.setPen(QPen(faint(230), 1.6));
        for (const auto& runway : a->runways) {
            const double half = std::max(4.0, runway.length_m / 1852.0 / 2.0 * pixelsPerNm), way = runway.heading_deg * 3.14159265358979323846 / 180.0;
            const QPointF to(std::sin(way) * half, -std::cos(way) * half);
            painter.drawLine(at - to, at + to);
            if (across > 60.0) break;
        }
        painter.setPen(QPen(faint(200), 1.0));
        if (a->military) painter.drawRect(QRectF(at.x() - 5.5, at.y() - 5.5, 11.0, 11.0));
        else painter.drawEllipse(at, 5.5, 5.5);
        if (across > 1200.0) continue;
        const QString name = QString::fromStdString(across < 300.0 ? a->code + " " + a->city : a->code);
        const QPointF text = at + QPointF(8.0, 3.0);
        if (chart_text::take(taken, QFontMetricsF(font).boundingRect(name).translated(text).adjusted(-3, -2, 3, 2))) labels.append({text, name});
    }
    if (across < 320.0) { // Waypoints and their names.
        painter.setPen(QPen(faint(210), 1.0));
        std::vector<bool> drawn(ways.fixes.size());
        for (const auto& s : ways.segments)
            for (const uint32_t i : {s.a, s.b}) {
                if (drawn[i]) continue;
                drawn[i] = true;
                const QPointF at = spot(i, AirUse::wrapped(ways.fixes[i].at.lon - centerLongitude));
                if (!viewport.contains(at)) continue;
                painter.drawPolygon(QPolygonF{at + QPointF(0, -3), at + QPointF(3, 2), at + QPointF(-3, 2)});
                const QString name = QString::fromStdString(ways.fixes[i].name);
                const QPointF text = at + QPointF(6.0, 3.0);
                if (chart_text::take(taken, QFontMetricsF(font).boundingRect(name).translated(text).adjusted(-3, -2, 3, 2))) labels.append({text, name});
            }
    }
    for (const Label& label : labels) chart_text::draw(painter, label.at, label.text, ink, ground);
    painter.restore();
}

QString AirRouteLayer::nameAt(const AirUse::Point& at, double withinNm) const {
    if (!data_) return {};
    if (const auto* a = data_->airport_near(at, std::max(2.0, withinNm)))
        return QStringLiteral("%1: %2 (%3)").arg(a->military ? QStringLiteral("Military airfield") : QStringLiteral("Airport"), QString::fromStdString(a->name), QString::fromStdString(a->code));
    if (withinNm > 25.0) return {}; // Zoomed out this far they all lie on top of each other.
    const auto* airway = data_->airways.near(at, std::max(1.0, withinNm), Airways::High);
    if (!airway) airway = data_->airways.near(at, std::max(1.0, withinNm), Airways::Low);
    return airway ? QStringLiteral("Airway %1").arg(QString::fromStdString(data_->airways.names[airway->name])) : QString();
}
