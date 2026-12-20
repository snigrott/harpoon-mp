#pragma once

#include "protocol.hpp"
#include "display_history.hpp"
#include "display_motion.hpp"
#include "display_diagnostics.hpp"
#include "map_palette.hpp"
#include "GeographicMapLayer.hpp"
#include "BathymetryMapLayer.hpp"
#include "contact_presentation.hpp"
#include "range_presentation.hpp"

#include <QWidget>
#include <QPointF>
#include <QTimer>
#include <QElapsedTimer>

class QPainter;
class QMouseEvent;
class QWheelEvent;
class QPaintEvent;

enum class ContactSymbolStyle : uint8_t { Existing = 0, MilStd2525 = 1 };

class TacticalPlotWidget final : public QWidget {
    Q_OBJECT
public:
    explicit TacticalPlotWidget(QWidget* parent = nullptr);
    void setWorldState(const SnapshotPacket& snapshot, const DisplayHistory& history);
    void setSelectedId(uint64_t id);
    void setDebugView(bool enabled);
    void setDebugTruth(const SnapshotPacket& snapshot);
    void setControlledId(uint64_t id);
    bool reloadMapPalette(QString& error);
    void setMapStyle(MapStyle style);
    void setMapColorScheme(MapColorScheme scheme);
    void setContactSymbolStyle(ContactSymbolStyle style);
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
    QPointF worldToScreen(float xNm, float yNm) const;
    uint64_t hitTest(const QPointF& point) const;
    void drawTrack(QPainter& painter, const TrackState& track, bool historical, double fadeAlpha = 1.0) const;

    ContactDisplayOptions contactDisplayOptions_{};
    RangeDisplayOptions rangeDisplayOptions_{};
    MapPalette palette_{};
    GeographicMapLayer geographicMap_{};
    GeographicMapLayer elevationMap_{};
    BathymetryMapLayer bathymetry_{};
    MapStyle mapStyle_{MapStyle::Tactical};
    MapColorScheme mapColorScheme_{MapColorScheme::ONC};
    ContactSymbolStyle contactSymbolStyle_{ContactSymbolStyle::MilStd2525};
    SnapshotPacket snapshot_{};
    SnapshotPacket debugTruth_{};
    bool debugView_{false};
    bool haveDebugTruth_{false};
    qint64 debugTruthReceivedMs_{0};
    DisplayMotion displayMotion_{};
    DisplayBearingMotion bearingMotion_{};
    DisplayHistory history_{};
    QTimer renderTimer_{};
    QElapsedTimer renderClock_{};
    double paintFrameMs_ = 0.0;
    DisplayDiagnosticSampler displayDiagnostics_{};
    uint64_t selectedId_{0};
    uint64_t controlledId_{0};
    QPointF panNm_{30.0, 0.0};
    double pixelsPerNm_{5.8};
    QString depthStatus_{QStringLiteral("Depth: dataset unavailable")};
    bool panning_{false};
    QPointF lastMousePosition_{};
    QPointF rightPressPosition_{};
    bool rightDragged_{false};
};
