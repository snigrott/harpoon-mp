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
const QColor Friendly(70, 185, 255);
const QColor Hostile(255, 75, 75);
const QColor Unknown(0, 255, 0);
const QColor Neutral(245, 215, 55);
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

    // Grid and axis overlays are intentionally omitted. The plot remains
    // free-panning/zooming with contact symbols and weapon/sensor range rings.

    for (const auto& [id, record] : history_.records) {
        if (!record.current) drawTrack(p, record.track, true, history_.fadeAlpha(record));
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

void TacticalPlotWidget::drawTrack(QPainter& p, const TrackState& t, bool historical, double fadeAlpha) const {
    const QPointF pos = worldToScreen(t.x_nm, t.y_nm);
    const bool bearingOnly = t.solution == ContactSolution::BearingOnly;
    const bool passiveFix = t.solution == ContactSolution::PassiveFix;
    const bool positional = t.solution == ContactSolution::Exact ||
                            t.solution == ContactSolution::PassiveFix ||
                            t.solution == ContactSolution::RadarTrack;
    const bool symbolVisible = rect().adjusted(-40, -40, 40, 40).contains(pos.toPoint());

    // Test the full rotated ellipse and LOB against the viewport, not only
    // the nominal centre. The centre can be off-screen while the uncertainty
    // area still crosses the visible plot.
    // Draw every observed ESM LOB, including when an active-radar track
    // simultaneously provides the better positional solution.
    if (t.esm_bearing_count > 0) {
        const QPointF origin = worldToScreen(t.bearing_origin_x_nm, t.bearing_origin_y_nm);
        const double br = t.bearing_deg * Pi / 180.0;
        const double lobNm = std::max(5.0, static_cast<double>(t.esm_lob_max_range_nm));
        const QPointF lobEnd = worldToScreen(
            t.bearing_origin_x_nm + lobNm * std::sin(br),
            t.bearing_origin_y_nm + lobNm * std::cos(br));
        const QRectF lobBounds(origin, lobEnd);
        if (!lobBounds.normalized().adjusted(-4, -4, 4, 4).intersects(QRectF(rect())) &&
            !(t.esm_bearing_count >= 2 && symbolVisible)) return;
    } else if (!symbolVisible) {
        return;
    }

    Side viewerSide = Side::Neutral;
    for (uint8_t i = 0; i < snapshot_.track_count; ++i) {
        if (snapshot_.tracks[i].affiliation == ContactAffiliation::Friendly &&
            snapshot_.tracks[i].side != Side::Neutral) {
            viewerSide = snapshot_.tracks[i].side;
            break;
        }
    }

    QColor color = Unknown;
    if (t.side == viewerSide && viewerSide != Side::Neutral) color = Friendly;
    else if (t.affiliation == ContactAffiliation::Friendly) color = Friendly;
    else if (t.affiliation == ContactAffiliation::Hostile) color = Hostile;
    else if (t.affiliation == ContactAffiliation::Neutral) color = Neutral;
    if (historical) color.setAlphaF(std::clamp(fadeAlpha, 0.0, 1.0) * 0.65);

    const double radius = t.is_missile ? 5.0 : 8.0;
    p.save();
    p.setPen(QPen(color, historical ? 1.3 : 2.0));
    p.setBrush(Qt::NoBrush);

    if (selectedId_ == t.id && !historical) {
        p.setPen(QPen(QColor(245, 245, 245), 1.2, Qt::DashLine));
        p.drawEllipse(pos, 15, 15);
        p.setPen(QPen(color, 2.0));
    }

    // CMO-style range-ring palette: surface sensors yellow, active sonar
    // bright green, surface weapons dark red. Only the selected friendly
    // platform draws rings so the tactical display remains readable.
    if (selectedId_ == t.id && t.side != Side::Neutral && !t.is_missile && !historical) {
        const Qt::PenStyle sensorStyle =
            t.radar_emcon == EmconMode::Intermittent ? Qt::DashLine : Qt::SolidLine;
        if (t.radar_active && t.surface_radar_range_nm[1] > 0.0f) {
            p.setPen(QPen(QColor(245, 215, 55, 190), 1.4, sensorStyle));
            const double r = t.surface_radar_range_nm[1] * pixelsPerNm_;
            p.drawEllipse(pos, r, r);
        }
        if (t.active_sonar_range_nm > 0.0f) {
            p.setPen(QPen(QColor(80, 255, 120, 170), 1.2));
            const double r = t.active_sonar_range_nm * pixelsPerNm_;
            p.drawEllipse(pos, r, r);
        }
        if (t.gun_range_nm > 0.0f) {
            p.setPen(QPen(QColor(150, 45, 45, 180), 1.1));
            const double r = t.gun_range_nm * pixelsPerNm_;
            p.drawEllipse(pos, r, r);
        }
        if (t.weapon_range_nm > 0.0f && t.offense.wcs != WeaponControlStatus::Hold) {
            p.setPen(QPen(QColor(150, 45, 45, 150), 1.1));
            const double r = t.weapon_range_nm * (t.offense.max_range_pct / 100.0) * pixelsPerNm_;
            p.drawEllipse(pos, r, r);
        }
        p.setPen(QPen(color, 2.0));
    }

    if (t.esm_bearing_count > 0) {
        const QPointF origin = worldToScreen(t.bearing_origin_x_nm, t.bearing_origin_y_nm);
        const double br1 = t.bearing_deg * Pi / 180.0;
        const double lobNm = std::max(5.0, static_cast<double>(t.esm_lob_max_range_nm));
        const QPointF end1 = worldToScreen(
            t.bearing_origin_x_nm + lobNm * std::sin(br1),
            t.bearing_origin_y_nm + lobNm * std::cos(br1));

        QColor esmColor(0, 220, 220, 210);
        if (historical) esmColor.setAlphaF(std::clamp(fadeAlpha, 0.0, 1.0) * 0.65);
        p.setPen(QPen(esmColor, 1.0, Qt::DashLine));
        p.drawLine(origin, end1);

        // Show a ±1 degree angular uncertainty corridor. It widens with
        // distance, unlike the old fixed-width LOB rendering.
        const double err = 1.0 * Pi / 180.0;
        for (double sign : {-1.0, 1.0}) {
            const double br = br1 + sign * err;
            const QPointF edge = worldToScreen(
                t.bearing_origin_x_nm + lobNm * std::sin(br),
                t.bearing_origin_y_nm + lobNm * std::cos(br));
            p.setPen(QPen(QColor(0, 220, 220, 80), 0.8, Qt::DotLine));
            p.drawLine(origin, edge);
        }

        if (t.esm_bearing_count >= 2) {
            const QPointF origin2 = worldToScreen(
                t.esm_bearing2_origin_x_nm, t.esm_bearing2_origin_y_nm);
            const double br2 = t.esm_bearing2_deg * Pi / 180.0;
            const QPointF end2 = worldToScreen(
                t.esm_bearing2_origin_x_nm + lobNm * std::sin(br2),
                t.esm_bearing2_origin_y_nm + lobNm * std::cos(br2));
            p.setPen(QPen(esmColor, 1.0, Qt::DashLine));
            p.drawLine(origin2, end2);

            // Draw the uncertainty ellipse whenever the persisted contact
            // has a passive positional solution. A simultaneous radar track
            // may still show the ESM LOBs, but its radar uncertainty is not
            // mislabeled as a passive-fix ellipse.
            const bool drawPassiveEllipse = passiveFix &&
                t.uncertainty_major_nm > 0.0f && t.uncertainty_minor_nm > 0.0f;
            const double major = std::max(10.0, t.uncertainty_major_nm * pixelsPerNm_);
            const double minor = std::max(5.0, t.uncertainty_minor_nm * pixelsPerNm_);
            // Equal bearing errors produce uncertainty axes along the angle
            // bisectors. The weak/major direction approaches the LOB
            // direction as the crossing angle becomes shallow.
            double xsum = std::sin(br1) + std::sin(br2);
            double ysum = std::cos(br1) + std::cos(br2);
            double majorBearing = std::atan2(xsum, ysum) * 180.0 / Pi;
            if (drawPassiveEllipse) {
                p.save();
                p.translate(pos);
                p.rotate(90.0 - majorBearing);
                p.setPen(QPen(esmColor, 1.0, Qt::DashLine));
                p.drawEllipse(QRectF(-major, -minor, major * 2.0, minor * 2.0));
                // Explicit major/minor axes make fix quality visible at a glance.
                QColor axisColor(0, 220, 220, 150);
                if (historical) axisColor.setAlphaF(std::clamp(fadeAlpha, 0.0, 1.0) * 0.45);
                p.setPen(QPen(axisColor, 0.8, Qt::DotLine));
                p.drawLine(QPointF(-major, 0.0), QPointF(major, 0.0));
                p.drawLine(QPointF(0.0, -minor), QPointF(0.0, minor));
                p.restore();
            }
        }

        if (t.esm_bearing_count < 2) {
            const QPointF labelPos = origin + (end1 - origin) * 0.18;
            p.setPen(esmColor);
            const QString lobPosture =
                t.affiliation == ContactAffiliation::Hostile ? " [H]" :
                t.affiliation == ContactAffiliation::Neutral ? " [N]" :
                t.affiliation == ContactAffiliation::Friendly ? " [F]" : " [U]";
            // QPointF drawText does not lay out embedded newlines reliably.
            // Draw the two baselines explicitly, including for ESM-only tracks.
            p.drawText(labelPos + QPointF(8, -6),
                       QString::fromUtf8(t.label) + lobPosture);
            p.drawText(labelPos + QPointF(8, 10),
                       QString("BRG %1°   RNG ---").arg(t.bearing_deg, 0, 'f', 0));
            // A bearing-only contact has no symbol at a known range. A radar
            // track with a simultaneous ESM observation continues below so
            // its normal track symbol/vector is also drawn.
            if (bearingOnly) {
                p.restore();
                return;
            }
        }
        p.setPen(QPen(color, 2.0));
    }

    if (t.is_missile) {
        QPolygonF tri{QPointF(pos.x(), pos.y() - radius),
                      QPointF(pos.x() - radius, pos.y() + radius),
                      QPointF(pos.x() + radius, pos.y() + radius)};
        p.drawPolygon(tri);
    } else if ((t.side == viewerSide && viewerSide != Side::Neutral) || t.affiliation == ContactAffiliation::Friendly) {
        p.drawEllipse(pos, radius, radius);
    } else if (t.affiliation == ContactAffiliation::Hostile) {
        QPolygonF diamond{QPointF(pos.x(), pos.y() - radius), QPointF(pos.x() + radius, pos.y()),
                          QPointF(pos.x(), pos.y() + radius), QPointF(pos.x() - radius, pos.y())};
        p.drawPolygon(diamond);
    } else {
        // UNKNOWN and NEUTRAL remain distinct assessments even though both use
        // non-hostile symbology until a fuller APP-6 symbol set is introduced.
        p.drawRect(QRectF(pos.x() - radius, pos.y() - radius, radius * 2, radius * 2));
    }

    // Do not draw a false north-pointing vector when a hostile contact has
    // position but no measured course/speed solution yet (encoded as 0 kt).
    if (positional && t.motion_known && t.speed_kts > 0.01f) {
        const double radians = t.heading_deg * Pi / 180.0;
        const double vectorLength = 12.0 + t.speed_kts * 0.4;
        p.drawLine(pos, QPointF(pos.x() + std::sin(radians) * vectorLength,
                                pos.y() - std::cos(radians) * vectorLength));
    }
    p.setPen(color);
    const QString posture =
        t.affiliation == ContactAffiliation::Hostile ? " [H]" :
        t.affiliation == ContactAffiliation::Neutral ? " [N]" :
        t.affiliation == ContactAffiliation::Friendly ? " [F]" : " [U]";
    // Explicitly distinguish current emitter evidence from retained LOBs.
    // A held passive fix must not look like a live two-bearing solution.
    // Fused radar contacts retain ESM geometry. Base the status on the
    // retained evidence, NOT only the selected solution kind: otherwise a
    // radar+ESM contact hides its HELD transition when the emitter goes off.
    const bool hasEsmHistory = t.esm_bearing_count > 0;
    const QString esmStatus = hasEsmHistory
        ? (t.esm_live_bearing_count == 2 ? " [ESM FIX LIVE]" :
           t.esm_bearing_count >= 2 ? " [ESM FIX HELD]" :
           t.esm_live_bearing_count == 1 ? " [ESM / BEARING]" : " [ESM LOST]")
        : QString();
    const QString nameLine = QString::fromUtf8(t.label) + posture +
        (historical ? "  [CONTACT LOST]" : "") + esmStatus;
    const QString detailLine = bearingOnly
        ? (t.esm_live_bearing_count > 0
            ? QString("LOB %1°  Range UNKNOWN").arg(t.bearing_deg, 0, 'f', 0)
            : QString("Last LOB %1°  NO EMISSION").arg(t.bearing_deg, 0, 'f', 0))
        : passiveFix
            ? QString("%1 ±%2/%3 nm")
                .arg(t.esm_live_bearing_count == 2 ? "Fix" : "Held fix")
                .arg(t.uncertainty_major_nm, 0, 'f', 2)
                .arg(t.uncertainty_minor_nm, 0, 'f', 2)
            : (t.motion_known
                ? QString("%1T  %2 kt").arg(t.heading_deg, 3, 'f', 0).arg(t.speed_kts, 0, 'f', 0)
                : QString("CRS ---   SPD ---"));
    // Use two explicit text baselines: QPainter::drawText(QPointF, text)
    // cannot be relied upon to render embedded newlines as separate rows.
    p.drawText(pos + QPointF(12, -8), nameLine);
    p.drawText(pos + QPointF(12, 8), detailLine);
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
        rightDragged_ = false;
        rightPressPosition_ = e->position();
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
        if ((e->position() - rightPressPosition_).manhattanLength() > 4.0) rightDragged_ = true;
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
        if (!rightDragged_) {
            const uint32_t id = hitTest(e->position());
            if (id) {
                selectedId_ = id;
                emit contactSelected(id);
                update();
            }
            emit contextMenuRequested(id, e->globalPosition().toPoint());
        }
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
