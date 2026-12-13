#include "TacticalPlotWidget.hpp"

#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPaintEvent>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace {
constexpr double Pi = 3.14159265358979323846;
const QColor Background(5, 15, 22);
const QColor Grid(24, 53, 62);
const QColor Friendly(70, 185, 255);
const QColor Hostile(255, 75, 75);
const QColor Unknown(255, 195, 45);
}

TacticalPlotWidget::TacticalPlotWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(480, 360);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

void TacticalPlotWidget::setWorldState(const SnapshotPacket& snapshot, const DisplayHistory& history) {
    snapshot_ = snapshot;
    history_ = history;
    update();
}

void TacticalPlotWidget::setSelectedId(uint32_t id) {
    selectedId_ = id;
    update();
}

QPointF TacticalPlotWidget::worldToScreen(float xNm, float yNm) const {
    const QPointF c = rect().center();
    return {c.x() + (xNm - panNm_.x()) * pixelsPerNm_,
            c.y() - (yNm - panNm_.y()) * pixelsPerNm_};
}

void TacticalPlotWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), Background);

    const QPointF center = rect().center();
    const double halfW = width() / (2.0 * pixelsPerNm_);
    const double halfH = height() / (2.0 * pixelsPerNm_);
    const int minX = static_cast<int>(std::floor(panNm_.x() - halfW));
    const int maxX = static_cast<int>(std::ceil(panNm_.x() + halfW));
    const int minY = static_cast<int>(std::floor(panNm_.y() - halfH));
    const int maxY = static_cast<int>(std::ceil(panNm_.y() + halfH));

    p.setPen(QPen(Grid, 1));
    for (int x = (minX / 5) * 5; x <= maxX; x += 5) {
        const QPointF a = worldToScreen(static_cast<float>(x), 0);
        p.drawLine(QPointF(a.x(), 0), QPointF(a.x(), height()));
        if (x % 10 == 0) p.drawText(QPointF(a.x() + 3, 16), QString::number(x) + " nm");
    }
    for (int y = (minY / 5) * 5; y <= maxY; y += 5) {
        const QPointF a = worldToScreen(0, static_cast<float>(y));
        p.drawLine(QPointF(0, a.y()), QPointF(width(), a.y()));
        if (y % 10 == 0) p.drawText(QPointF(5, a.y() - 3), QString::number(y) + " nm");
    }

    p.setPen(QPen(QColor(75, 112, 120), 1));
    p.drawLine(QPointF(center.x(), 0), QPointF(center.x(), height()));
    p.drawLine(QPointF(0, center.y()), QPointF(width(), center.y()));

    for (const auto& [id, record] : history_.records) {
        if (!record.current) drawTrack(p, record.track, true);
    }
    for (uint8_t i = 0; i < std::min<uint8_t>(snapshot_.track_count, 16); ++i) {
        drawTrack(p, snapshot_.tracks[i], false);
    }

    p.setPen(QColor(135, 165, 175));
    p.drawText(QRect(12, height() - 28, width() - 24, 18),
               Qt::AlignLeft | Qt::AlignVCenter,
               QString("TACTICAL DISPLAY   |   %1 contacts   |   %2 px/nm")
                   .arg(snapshot_.track_count).arg(pixelsPerNm_, 0, 'f', 1));
}

void TacticalPlotWidget::drawTrack(QPainter& p, const TrackState& t, bool historical) const {
    const QPointF pos = worldToScreen(t.x_nm, t.y_nm);
    if (!rect().adjusted(-40, -40, 40, 40).contains(pos.toPoint())) return;

    QColor color = Unknown;
    if (t.side == Side::Blue) color = Friendly;
    else if (t.side == Side::Red) color = Hostile;
    if (historical) color.setAlpha(90);

    const double radius = t.is_missile ? 5.0 : 8.0;
    p.save();
    p.setPen(QPen(color, historical ? 1.3 : 2.0));
    p.setBrush(Qt::NoBrush);

    if (selectedId_ == t.id && !historical) {
        p.setPen(QPen(QColor(245, 245, 245), 1.2, Qt::DashLine));
        p.drawEllipse(pos, 15, 15);
        p.setPen(QPen(color, 2.0));
    }

    if (t.radar_active && !t.is_missile && !historical) {
        p.setPen(QPen(QColor(55, 145, 110, 100), 1));
        p.drawEllipse(pos, 22.0 * pixelsPerNm_, 22.0 * pixelsPerNm_);
        p.setPen(QPen(color, 2.0));
    }
    if (t.gun_range_nm > 0.0f && !t.is_missile && !historical)
        p.drawEllipse(pos, t.gun_range_nm * pixelsPerNm_, t.gun_range_nm * pixelsPerNm_);
    if (t.weapon_range_nm > 0.0f && !t.is_missile && !historical &&
        t.offense.wcs != WeaponControlStatus::Hold) {
        p.setPen(QPen(QColor(255, 95, 95, 120), 1));
        p.drawEllipse(pos, t.weapon_range_nm * (t.offense.max_range_pct / 100.0) * pixelsPerNm_,
                      t.weapon_range_nm * (t.offense.max_range_pct / 100.0) * pixelsPerNm_);
        p.setPen(QPen(color, 2.0));
    }

    if (t.is_missile) {
        QPolygonF tri{QPointF(pos.x(), pos.y() - radius),
                      QPointF(pos.x() - radius, pos.y() + radius),
                      QPointF(pos.x() + radius, pos.y() + radius)};
        p.drawPolygon(tri);
    } else if (t.side == Side::Blue) {
        p.drawEllipse(pos, radius, radius);
    } else if (t.side == Side::Red) {
        QPolygonF diamond{QPointF(pos.x(), pos.y() - radius), QPointF(pos.x() + radius, pos.y()),
                          QPointF(pos.x(), pos.y() + radius), QPointF(pos.x() - radius, pos.y())};
        p.drawPolygon(diamond);
    } else {
        p.drawRect(QRectF(pos.x() - radius, pos.y() - radius, radius * 2, radius * 2));
    }

    const double radians = t.heading_deg * Pi / 180.0;
    const double vectorLength = 12.0 + t.speed_kts * 0.4;
    p.drawLine(pos, QPointF(pos.x() + std::sin(radians) * vectorLength,
                            pos.y() - std::cos(radians) * vectorLength));
    p.setPen(color);
    const QString label = QString::fromUtf8(t.label) +
        (historical ? "  [CONTACT LOST]" : "") +
        QString("\n%1T  %2 kt").arg(t.heading_deg, 3, 'f', 0).arg(t.speed_kts, 0, 'f', 0);
    p.drawText(pos + QPointF(12, -8), label);
    p.restore();
}

uint32_t TacticalPlotWidget::hitTest(const QPointF& point) const {
    double best = 18.0 * 18.0;
    uint32_t found = 0;
    for (uint8_t i = 0; i < std::min<uint8_t>(snapshot_.track_count, 16); ++i) {
        const auto& t = snapshot_.tracks[i];
        const QPointF d = worldToScreen(t.x_nm, t.y_nm) - point;
        const double distance = d.x() * d.x() + d.y() * d.y();
        if (distance < best) { best = distance; found = t.id; }
    }
    for (const auto& [id, record] : history_.records) {
        if (record.current) continue;
        const QPointF d = worldToScreen(record.track.x_nm, record.track.y_nm) - point;
        const double distance = d.x() * d.x() + d.y() * d.y();
        if (distance < best) { best = distance; found = id; }
    }
    return found;
}

void TacticalPlotWidget::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::RightButton) {
        panning_ = true;
        lastMousePosition_ = e->position();
        setCursor(Qt::ClosedHandCursor);
        e->accept();
        return;
    }
    if (e->button() == Qt::LeftButton) {
        const uint32_t id = hitTest(e->position());
        if (id) {
            selectedId_ = id;
            emit contactSelected(id);
            update();
        }
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

void TacticalPlotWidget::mouseMoveEvent(QMouseEvent* e) {
    if (panning_) {
        const QPointF delta = e->position() - lastMousePosition_;
        panNm_.rx() -= delta.x() / pixelsPerNm_;
        panNm_.ry() += delta.y() / pixelsPerNm_;
        lastMousePosition_ = e->position();
        update();
        e->accept();
        return;
    }
    QWidget::mouseMoveEvent(e);
}

void TacticalPlotWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() == Qt::RightButton && panning_) {
        panning_ = false;
        unsetCursor();
        e->accept();
        return;
    }
    QWidget::mouseReleaseEvent(e);
}

void TacticalPlotWidget::wheelEvent(QWheelEvent* e) {
    const double factor = e->angleDelta().y() > 0 ? 1.12 : 1.0 / 1.12;
    pixelsPerNm_ = std::clamp(pixelsPerNm_ * factor, 2.5, 35.0);
    update();
    e->accept();
}
