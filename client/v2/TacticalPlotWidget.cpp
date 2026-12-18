#include "TacticalPlotWidget.hpp"
#include "contact_presentation.hpp"
#include "game_esm.hpp"

#include <QPainter>
#include <QDebug>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPaintEvent>
#include <QPainterPath>
#include <QFontMetricsF>
#include <QStringList>
#include <QTimer>
#include <QElapsedTimer>
#include <vector>
#include <algorithm>
#include <cmath>

namespace {
constexpr double Pi = 3.14159265358979323846;
const QColor Friendly(70, 185, 255);
const QColor Hostile(255, 75, 75);
const QColor Unknown(255, 226, 103);
const QColor Neutral(80, 220, 128);
}

TacticalPlotWidget::TacticalPlotWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(480, 360);
    renderClock_.start();
    renderTimer_.setInterval(16);
    connect(&renderTimer_, &QTimer::timeout, this, [this] { update(); });
    renderTimer_.start();
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    QString error;
    if (!reloadMapPalette(error)) qWarning() << "Map palette: using built-in defaults:" << error;
}

bool TacticalPlotWidget::reloadMapPalette(QString& error) {
    std::filesystem::path path = "config/map_palette.json";
#ifdef HARPOON_SOURCE_DIR
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) && !ec)
        path = std::filesystem::path(HARPOON_SOURCE_DIR) / "config" / "map_palette.json";
#endif
    std::string detail;
    if (!palette_.load(path, detail)) {
        error = QString::fromStdString(path.string() + ": " + detail);
        return false;
    }
    error.clear();
    qInfo() << "Map palette loaded:" << QString::fromStdString(path.string());
    update();
    return true;
}

void TacticalPlotWidget::setMapStyle(MapStyle style) {
    mapStyle_ = style;
    update();
}

void TacticalPlotWidget::setContactDisplayOptions(const ContactDisplayOptions& options) {
    contactDisplayOptions_ = options;
    update();
}

void TacticalPlotWidget::setRangeDisplayOptions(const RangeDisplayOptions& options) {
    rangeDisplayOptions_ = options;
    update();
}

void TacticalPlotWidget::setWorldState(const SnapshotPacket& snapshot, const DisplayHistory& history) {
    previousSnapshot_ = snapshot_;
    snapshot_ = snapshot;
    history_ = history;
    snapshotArrivalMs_ = renderClock_.elapsed();
    // Keep sensor-derived contacts on a continuous presentation path. New
    // authoritative fixes update immediately in snapshot_, while the plotted
    // symbol eases toward that solution instead of teleporting.
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        const auto& track = snapshot_.tracks[i];
        if (track.solution == ContactSolution::Exact || track.solution == ContactSolution::BearingOnly)
            continue;
        auto& state = displayPositions_[track.id];
        const QPointF target(track.x_nm, track.y_nm);
        if (!state.initialized) {
            state.from = target; state.to = target; state.startedMs = snapshotArrivalMs_; state.initialized = true;
            continue;
        }
        const double elapsed = std::max<qint64>(0, snapshotArrivalMs_ - state.startedMs);
        const double alpha = std::clamp(elapsed / 350.0, 0.0, 1.0);
        const QPointF current = state.from + (state.to - state.from) * alpha;
        state.from = current; state.to = target; state.startedMs = snapshotArrivalMs_;
    }
    update();
}

void TacticalPlotWidget::setSelectedId(uint64_t id) {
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
    p.fillRect(rect(), QColor(QString::fromStdString(palette_.base_colors(mapStyle_).water)));

    // Grid and axis overlays are intentionally omitted. The plot remains
    // free-panning/zooming with contact symbols and weapon/sensor range rings.

    for (const auto& [id, record] : history_.records) {
        if (!record.current) drawTrack(p, record.track, true, history_.fadeAlpha(record));
    }
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        drawTrack(p, snapshot_.tracks[i], false);
    }

    // A fixed status strip explains hidden, inactive or off-screen rings
    // even when the selected symbol itself is out of view.
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        const auto& t = snapshot_.tracks[i];
        if (t.id != selectedId_ || t.solution != ContactSolution::Exact || t.is_missile) continue;
        const QPointF center = worldToScreen(t.x_nm, t.y_nm);
        QStringList statuses;
        for (const auto& ring : selected_range_rings(t, rangeDisplayOptions_)) {
            const bool onScreen = ring_intersects_viewport(center.x(), center.y(),
                ring.radius_nm * pixelsPerNm_, 0, 0, width(), height());
            const char* state = ring.state == RangeRingState::Available
                ? (onScreen ? "shown" : "off-screen") : ring_state_name(ring.state);
            statuses << QString("%1: %2").arg(QString::fromLatin1(ring.label), QString::fromLatin1(state));
        }
        const QRect bounds(10, 8, width() - 20, 48);
        p.fillRect(bounds, QColor(12, 19, 25, 210));
        p.setPen(QColor(185, 211, 220));
        p.drawText(bounds.adjusted(6, 3, -6, -3), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                   QString::fromUtf8(t.label) + " rings | " + statuses.join("  |  "));
        break;
    }

    p.setPen(QColor(135, 165, 175));
    p.drawText(QRect(12, height() - 28, width() - 24, 18),
               Qt::AlignLeft | Qt::AlignVCenter,
               QString("%1 MAP   |   %2 contacts   |   %3 px/nm%4")
                   .arg(QString::fromLatin1(MapPalette::style_name(mapStyle_)).toUpper())
                   .arg(snapshot_.track_count).arg(pixelsPerNm_, 0, 'f', 1)
                   .arg(mapStyle_ == MapStyle::Tactical ? QString{} : QStringLiteral("   |   Geographic data not loaded")));
}

QPointF TacticalPlotWidget::displayedWorldPosition(const TrackState& t) const {
    if (t.solution == ContactSolution::Exact || t.solution == ContactSolution::BearingOnly)
        return QPointF(t.x_nm, t.y_nm);
    auto it = displayPositions_.find(t.id);
    if (it == displayPositions_.end() || !it->second.initialized)
        return QPointF(t.x_nm, t.y_nm);
    const auto& state = it->second;
    const double elapsed = std::max<qint64>(0, renderClock_.elapsed() - state.startedMs);
    // 350 ms is long enough to absorb fix jitter without making a tactical
    // contact visibly lag normal motion. This is presentation-only state.
    const double alpha = std::clamp(elapsed / 350.0, 0.0, 1.0);
    return state.from + (state.to - state.from) * alpha;
}

void TacticalPlotWidget::drawTrack(QPainter& p, const TrackState& t, bool historical, double fadeAlpha) const {
    QPointF displayWorld(t.x_nm, t.y_nm);
    // Sensor-derived positional contacts use a persistent presentation state
    // so a new fix does not teleport the symbol. Friendly/exact tracks retain
    // snapshot interpolation below. History and bearing-only LOBs are untouched.
    if (!historical && t.solution != ContactSolution::Exact &&
        t.solution != ContactSolution::BearingOnly) {
        displayWorld = displayedWorldPosition(t);
    } else if (!historical && t.solution != ContactSolution::BearingOnly &&
        previousSnapshot_.sim_time_sec < snapshot_.sim_time_sec) {
        float displayX = t.x_nm;
        float displayY = t.y_nm;
        const TrackState* previous = nullptr;
        for (size_t i = 0; i < previousSnapshot_.track_count; ++i)
            if (previousSnapshot_.tracks[i].id == t.id) {
                previous = &previousSnapshot_.tracks[i];
                break;
            }
        if (previous && previous->solution != ContactSolution::BearingOnly) {
            const double frameMs = std::max(1.0,
                (snapshot_.sim_time_sec - previousSnapshot_.sim_time_sec) * 1000.0);
            const double alpha = std::clamp(
                static_cast<double>(renderClock_.elapsed() - snapshotArrivalMs_) / frameMs,
                0.0, 1.0);
            displayX = static_cast<float>(previous->x_nm + (t.x_nm - previous->x_nm) * alpha);
            displayY = static_cast<float>(previous->y_nm + (t.y_nm - previous->y_nm) * alpha);
        }
        displayWorld = QPointF(displayX, displayY);
    }
    const QPointF pos = worldToScreen(displayWorld.x(), displayWorld.y());
    const bool bearingOnly = t.solution == ContactSolution::BearingOnly;
    const bool passiveFix = t.solution == ContactSolution::PassiveFix;
    const bool positional = t.solution == ContactSolution::Exact ||
                            t.solution == ContactSolution::PassiveFix ||
                            t.solution == ContactSolution::RadarTrack;
    const bool showLobs = show_esm_geometry(t, contactDisplayOptions_);
    const bool showArea = show_position_uncertainty(t, historical, contactDisplayOptions_);
    const bool symbolVisible = rect().adjusted(-40, -40, 40, 40).contains(pos.toPoint());
    // An uncertainty area can remain visible even with its center off screen.
    const double areaRadius = std::max(10.0, static_cast<double>(
        std::max(t.uncertainty_major_nm, t.uncertainty_minor_nm)) * pixelsPerNm_);
    const bool areaVisible = showArea &&
        QRectF(pos.x() - areaRadius, pos.y() - areaRadius, 2 * areaRadius, 2 * areaRadius)
            .intersects(QRectF(rect()));

    // A contact's positional symbol and retained bearings can be visible
    // independently. Never cull a visible symbol because a LOB is off-screen.
    auto bearingVisible = [&](double x, double y, double degrees) {
        const QPointF origin = worldToScreen(x, y);
        const double br = degrees * Pi / 180.0;
        const double length = std::max(5.0, static_cast<double>(t.esm_lob_max_range_nm));
        const QPointF end = worldToScreen(x + length * std::sin(br),
                                         y + length * std::cos(br));
        return QRectF(origin, end).normalized().adjusted(-4, -4, 4, 4)
            .intersects(QRectF(rect()));
    };
    const bool firstVisible = showLobs && t.esm_bearing_count >= 1 &&
        bearingVisible(t.bearing_origin_x_nm, t.bearing_origin_y_nm, t.bearing_deg);
    const bool secondVisible = showLobs && t.esm_bearing_count >= 2 &&
        bearingVisible(t.esm_bearing2_origin_x_nm, t.esm_bearing2_origin_y_nm, t.esm_bearing2_deg);
    const bool selectedOwn = selectedId_ == t.id && t.solution == ContactSolution::Exact &&
                             !t.is_missile && !historical;
    bool ringVisible = false;
    if (selectedOwn) {
        for (const auto& ring : selected_range_rings(t, rangeDisplayOptions_))
            ringVisible |= ring.state == RangeRingState::Available &&
                ring_intersects_viewport(pos.x(), pos.y(), ring.radius_nm * pixelsPerNm_,
                                         0, 0, width(), height());
    }
    if (!ringVisible &&
        !contact_visible(t, symbolVisible || areaVisible, firstVisible, secondVisible, contactDisplayOptions_)) return;

    QColor color = Unknown;
    if (t.solution == ContactSolution::Exact) color = Friendly;
    else if (t.affiliation == ContactAffiliation::Friendly) color = Friendly;
    else if (t.affiliation == ContactAffiliation::Hostile) color = Hostile;
    else if (t.affiliation == ContactAffiliation::Neutral) color = Neutral;
    if (historical) color.setAlphaF(std::clamp(fadeAlpha, 0.0, 1.0) * 0.65);

    const double radius = t.is_missile ? 5.0 : 8.0;
    p.save();
    p.setPen(QPen(color, historical ? 1.3 : 2.0));
    p.setBrush(Qt::NoBrush);

    if (selectedId_ == t.id && !historical && positional) {
        // Corner brackets are distinct from a contact uncertainty ellipse.
        p.setPen(QPen(QColor(245, 245, 245), 1.3));
        for (double sx : {-1.0, 1.0}) {
            for (double sy : {-1.0, 1.0}) {
                const QPointF corner = pos + QPointF(sx * 14, sy * 14);
                p.drawLine(corner, corner + QPointF(-sx * 5, 0));
                p.drawLine(corner, corner + QPointF(0, -sy * 5));
            }
        }
        p.setPen(QPen(color, 2.0));
    }

    // CMO-style range-ring palette: surface sensors yellow, active sonar
    // bright green, surface weapons dark red. Only the selected friendly
    // platform draws rings so the tactical display remains readable.
    if (selectedOwn) {
        const Qt::PenStyle sensorStyle =
            t.radar_emcon == EmconMode::Intermittent ? Qt::DashLine : Qt::SolidLine;
        struct RingAnnotation { QRectF bounds; QString text; QColor color; };
        std::vector<RingAnnotation> annotations;
        const QRectF labelViewport = QRectF(rect()).adjusted(6, 6, -6, -32);
        const QFontMetricsF metrics(p.font());
        auto drawRing = [&](double rangeNm, const char* category, const QPen& pen) {
            if (!std::isfinite(rangeNm) || rangeNm <= 0.0) return;
            const double r = rangeNm * pixelsPerNm_;
            p.setPen(pen);
            p.drawEllipse(pos, r, r);

            const QString label = QString::fromStdString(map_range_ring_label(category, rangeNm));
            const QSizeF size(metrics.horizontalAdvance(label) + 8, metrics.height() + 4);
            // Try several edges of the actual ring instead of placing every
            // annotation at the same bearing. Keep labels on screen and
            // avoid overlap with the selected unit's other ring annotations.
            for (double deg : {-90.0, -135.0, 135.0, 90.0, -45.0, 45.0, 180.0, 0.0}) {
                const double angle = deg * Pi / 180.0;
                const QPointF anchor = pos + QPointF(std::cos(angle) * r, std::sin(angle) * r);
                const QRectF bounds(anchor - QPointF(size.width() / 2, size.height() / 2), size);
                if (!labelViewport.contains(bounds) ||
                    bounds.intersects(QRectF(pos.x() - 18, pos.y() - 18, 36, 36)) ||
                    std::any_of(annotations.begin(), annotations.end(),
                        [&](const RingAnnotation& used) { return used.bounds.adjusted(-3, -3, 3, 3).intersects(bounds); }))
                    continue;
                QColor labelColor = pen.color().lighter(145);
                labelColor.setAlpha(255);
                annotations.push_back({bounds, label, labelColor});
                break;
            }
        };
        for (const auto& ring : selected_range_rings(t, rangeDisplayOptions_)) {
            if (ring.state != RangeRingState::Available ||
                !ring_intersects_viewport(pos.x(), pos.y(), ring.radius_nm * pixelsPerNm_,
                                          0, 0, width(), height())) continue;
            switch (ring.kind) {
                case RangeRingKind::Radar:
                    drawRing(ring.radius_nm, ring.label, QPen(QColor(245, 215, 55, 190), 1.4, sensorStyle)); break;
                case RangeRingKind::Sonar:
                    drawRing(ring.radius_nm, ring.label, QPen(QColor(80, 255, 120, 170), 1.2)); break;
                case RangeRingKind::Gun:
                    drawRing(ring.radius_nm, ring.label, QPen(QColor(150, 45, 45, 180), 1.1)); break;
                case RangeRingKind::WeaponLimit:
                    drawRing(ring.radius_nm, ring.label, QPen(QColor(150, 45, 45, 150), 1.1)); break;
            }
        }
        // Paint the text last so another concentric ring cannot cross it.
        for (const auto& annotation : annotations) {
            p.save();
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(12, 19, 25, 225));
            p.drawRoundedRect(annotation.bounds, 3, 3);
            p.setPen(annotation.color);
            p.drawText(annotation.bounds, Qt::AlignCenter, annotation.text);
            p.restore();
        }
        p.setPen(QPen(color, 2.0));
    }

    // Geometry inherits contact affiliation; retained evidence is dimmed.
    // color already incorporates historical fading.
    auto geometryColor = [&](double opacity) {
        QColor c = color;
        c.setAlphaF(c.alphaF() * opacity);
        return c;
    };
    if (showLobs && t.esm_bearing_count > 0) {
        const double lobNm = std::max(5.0, static_cast<double>(t.esm_lob_max_range_nm));
        auto drawBearing = [&](double x, double y, double degrees, bool live) {
            const QPointF origin = worldToScreen(x, y);
            const double br = degrees * Pi / 180.0;
            const QPointF end = worldToScreen(x + lobNm * std::sin(br), y + lobNm * std::cos(br));
            p.setPen(QPen(geometryColor(live ? 1.0 : 0.55), live ? 1.8 : 1.3, Qt::SolidLine));
            p.drawLine(origin, end);
            // Keep the existing game-only angular uncertainty guide, distinct
            // from the center line and the positional uncertainty area.
            if (show_bearing_error_boundaries(t, contactDisplayOptions_))
            for (double sign : {-1.0, 1.0}) {
                const double edgeAngle = br + sign * Pi / 180.0;
                const QPointF edge = worldToScreen(x + lobNm * std::sin(edgeAngle),
                                                  y + lobNm * std::cos(edgeAngle));
                p.setPen(QPen(geometryColor(live ? 0.55 : 0.30), 1.0, Qt::DotLine));
                p.drawLine(origin, edge);
            }
            return origin + (end - origin) * 0.18;
        };
        // A remaining live first LOB may coexist with a retained passive fix.
        const QPointF labelPos = drawBearing(t.bearing_origin_x_nm, t.bearing_origin_y_nm,
            t.bearing_deg, !historical && t.esm_live_bearing_count >= 1);
        if (t.esm_bearing_count >= 2)
            drawBearing(t.esm_bearing2_origin_x_nm, t.esm_bearing2_origin_y_nm,
                t.esm_bearing2_deg, !historical && t.esm_live_bearing_count >= 2);
        if (bearingOnly) {
            p.setPen(color); // Affiliation remains independent of sensor geometry.
            p.drawText(labelPos + QPointF(8, -6),
                       QString::fromStdString(map_contact_name(t, historical)));
            p.drawText(labelPos + QPointF(8, 10),
                       QString("BRG %1°   RNG ---").arg(t.bearing_deg, 0, 'f', 0));
            p.restore();
            return;
        }
    }
    if (bearingOnly) { // Never draw a positional placeholder.
        p.restore();
        return;
    }

    if (showArea) {
        const bool livePassive = passiveFix && !historical && t.esm_live_bearing_count >= 2;
        const QColor outline = geometryColor(livePassive ? 1.0 : 0.65);
        QColor fill = outline;
        fill.setAlphaF(outline.alphaF() * 0.07);
        p.save();
        p.translate(pos);
        p.setPen(QPen(outline, 2.0, Qt::SolidLine));
        p.setBrush(fill);
        if (passiveFix && t.esm_bearing_count >= 2) {
            p.rotate(game_esm::screen_angle(t.bearing_deg, t.esm_bearing2_deg));
            const double major = std::max(10.0, t.uncertainty_major_nm * pixelsPerNm_);
            const double minor = std::max(5.0, t.uncertainty_minor_nm * pixelsPerNm_);
            p.drawEllipse(QRectF(-major, -minor, major * 2, minor * 2));
        } else {
            // No valid two-bearing orientation (or stale radar estimate).
            // Draw an unoriented conservative area rather than inventing an axis.
            p.drawEllipse(QPointF(0, 0), areaRadius, areaRadius);
        }
        p.restore();
    }
    p.setPen(QPen(color, 2.0));
    p.setBrush(Qt::NoBrush);

    if (t.is_missile) {
        QPolygonF tri{QPointF(pos.x(), pos.y() - radius),
                      QPointF(pos.x() - radius, pos.y() + radius),
                      QPointF(pos.x() + radius, pos.y() + radius)};
        p.drawPolygon(tri);
    } else if (t.solution == ContactSolution::Exact || t.affiliation == ContactAffiliation::Friendly) {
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
    if (show_course_vector(t, contactDisplayOptions_)) {
        const double radians = t.heading_deg * Pi / 180.0;
        const double vectorLength = 12.0 + t.speed_kts * 0.4;
        p.drawLine(pos, QPointF(pos.x() + std::sin(radians) * vectorLength,
                                pos.y() - std::cos(radians) * vectorLength));
    }
    p.setPen(color);
    // Only the primary positional solution controls the map label.
    const QString nameLine = QString::fromStdString(map_contact_name(t, historical));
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

uint64_t TacticalPlotWidget::hitTest(const QPointF& point) const {
    double best = 18.0 * 18.0;
    uint64_t found = 0;
    auto consider = [&](const TrackState& t, uint64_t id) {
        QPointF anchor;
        if (t.solution == ContactSolution::BearingOnly) {
            if (!show_esm_geometry(t, contactDisplayOptions_) || t.esm_bearing_count == 0) return;
            const double br = t.bearing_deg * Pi / 180.0;
            const double length = std::max(5.0, static_cast<double>(t.esm_lob_max_range_nm));
            const QPointF origin = worldToScreen(t.bearing_origin_x_nm, t.bearing_origin_y_nm);
            const QPointF end = worldToScreen(t.bearing_origin_x_nm + length * std::sin(br),
                                             t.bearing_origin_y_nm + length * std::cos(br));
            anchor = origin + (end - origin) * 0.18 + QPointF(8, 0);
        } else {
            anchor = worldToScreen(t.x_nm, t.y_nm);
        }
        const QPointF d = anchor - point;
        const double distance = d.x() * d.x() + d.y() * d.y();
        if (distance < best) { best = distance; found = id; }
    };
    for (size_t i = 0; i < snapshot_.track_count; ++i)
        consider(snapshot_.tracks[i], snapshot_.tracks[i].id);
    for (const auto& [id, record] : history_.records) {
        if (!record.current) consider(record.track, id);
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
        const uint64_t id = hitTest(e->position());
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
            const uint64_t id = hitTest(e->position());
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
