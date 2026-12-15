#pragma once

#include "protocol.hpp"
#include "display_history.hpp"

#include <QWidget>
#include <QPointF>

class QPainter;
class QMouseEvent;
class QWheelEvent;
class QPaintEvent;

class TacticalPlotWidget final : public QWidget {
    Q_OBJECT
public:
    explicit TacticalPlotWidget(QWidget* parent = nullptr);
    void setWorldState(const SnapshotPacket& snapshot, const DisplayHistory& history);
    void setSelectedId(uint32_t id);

signals:
    void contactSelected(uint32_t id);
    void contextMenuRequested(uint32_t id, const QPoint& globalPosition);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    QPointF worldToScreen(float xNm, float yNm) const;
    uint32_t hitTest(const QPointF& point) const;
    void drawTrack(QPainter& painter, const TrackState& track, bool historical, double fadeAlpha = 1.0) const;

    SnapshotPacket snapshot_{};
    DisplayHistory history_{};
    uint32_t selectedId_{0};
    QPointF panNm_{30.0, 0.0};
    double pixelsPerNm_{6.5};
    bool panning_{false};
    QPointF lastMousePosition_{};
    QPointF rightPressPosition_{};
    bool rightDragged_{false};
};
