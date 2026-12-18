#pragma once

#include "protocol.hpp"
#include "display_history.hpp"
#include "map_palette.hpp"
#include "contact_presentation.hpp"
#include "range_presentation.hpp"

#include <QWidget>
#include <QPointF>
#include <QTimer>
#include <QElapsedTimer>
#include <map>

class QPainter;
class QMouseEvent;
class QWheelEvent;
class QPaintEvent;

class TacticalPlotWidget final : public QWidget {
    Q_OBJECT
public:
    explicit TacticalPlotWidget(QWidget* parent = nullptr);
    void setWorldState(const SnapshotPacket& snapshot, const DisplayHistory& history);
    void setSelectedId(uint64_t id);
    bool reloadMapPalette(QString& error);
    void setMapStyle(MapStyle style);
    void setContactDisplayOptions(const ContactDisplayOptions& options);
    ContactDisplayOptions contactDisplayOptions() const { return contactDisplayOptions_; }
    void setRangeDisplayOptions(const RangeDisplayOptions& options);
    RangeDisplayOptions rangeDisplayOptions() const { return rangeDisplayOptions_; }

signals:
    void contactSelected(uint64_t id);
    void contextMenuRequested(uint64_t id, const QPoint& globalPosition);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    struct DisplayPosition { QPointF from{}; QPointF to{}; qint64 startedMs{0}; bool initialized{false}; };
    QPointF worldToScreen(float xNm, float yNm) const;
    QPointF displayedWorldPosition(const TrackState& track) const;
    uint64_t hitTest(const QPointF& point) const;
    void drawTrack(QPainter& painter, const TrackState& track, bool historical, double fadeAlpha = 1.0) const;

    ContactDisplayOptions contactDisplayOptions_{};
    RangeDisplayOptions rangeDisplayOptions_{};
    MapPalette palette_{};
    MapStyle mapStyle_{MapStyle::Tactical};
    SnapshotPacket snapshot_{};
    SnapshotPacket previousSnapshot_{};
    DisplayHistory history_{};
    QTimer renderTimer_{};
    QElapsedTimer renderClock_{};
    qint64 snapshotArrivalMs_{0};
    mutable std::map<uint64_t, DisplayPosition> displayPositions_{};
    uint64_t selectedId_{0};
    QPointF panNm_{30.0, 0.0};
    double pixelsPerNm_{6.5};
    bool panning_{false};
    QPointF lastMousePosition_{};
    QPointF rightPressPosition_{};
    bool rightDragged_{false};
};
