#pragma once

#include "MapView.hpp"
#include "geo.hpp"
#include "link_presentation.hpp"
#include "protocol.hpp"
#include "display_history.hpp"
#include "display_motion.hpp"
#include "display_diagnostics.hpp"
#include "map_palette.hpp"
#include "GeographicMapLayer.hpp"
#include "ReferenceMapLayer.hpp"
#include "SeaUseLayer.hpp"
#include "AirRouteLayer.hpp"
#include "ElevationMapLayer.hpp"
#include "BathymetryMapLayer.hpp"
#include "contact_presentation.hpp"
#include "range_presentation.hpp"
#include "label_layout.hpp"

#include <QWidget>
#include <QPointF>
#include <QTimer>
#include <QElapsedTimer>
#include <QPixmap>
#include <QColor>
#include <vector>
#include <optional>

class QPainter;
struct MapInks;
class QMouseEvent;
class QWheelEvent;
class QKeyEvent;
class QPaintEvent;

// What the next left click on the map means.
enum class MapTool : uint8_t { Select = 0, PlotCourse = 1, Measure = 2, PickPoint = 3, PlotPath = 4, SelectBox = 5 };

// GR-047. A weapon for which a path is plotted: from its ship, or a torpedo from where it is.
struct WeaponPlot { uint64_t from{0}, target{0}; int points{0}; double range_nm{0.0}, sharpest_deg{0.0}; /* Zero: not known, no limit. */ };

// Where a side has been sent (GR-038).
struct MapArea { Strategy strategy; QColor color; QString label; };

enum class SymbolFill : uint8_t { Filled = 0, Line = 1, Classic = 2 }; // GR-005: two forms of the same MIL-STD-2525 symbols, or silhouettes.

class TacticalPlotWidget final : public QWidget {
    Q_OBJECT
public:
    explicit TacticalPlotWidget(QWidget* parent = nullptr);
    void setWorldState(const SnapshotPacket& snapshot, const DisplayHistory& history);
    void addEffects(const std::vector<MapEffect>& effects); // GR-073: drawn for a moment.
    void clearEffects() { effects_.clear(); }
    void setSelectedId(uint64_t id);
    void setGroup(const std::vector<uint64_t>& units) { group_ = units; update(); } // Own units that take orders together.
    // For the second map of Harpoon Classic: the same picture and choices, but its own place and scale.
    void copyDisplay(const TacticalPlotWidget& from);
    // The whole theater, drawn into another widget, and a click on it there.
    void paintStrategic(QPainter& painter, const QSizeF& size);
    void clickStrategic(const QPointF& at, const QSizeF& size);
    double pixelsPerNm() const { return pixelsPerNm_; }
    void setPixelsPerNm(double scale) { zoomBy(scale / pixelsPerNm_); }
    void setDebugView(bool enabled);
    void setDebugTruth(const SnapshotPacket& snapshot);
    void setControlledId(uint64_t id);
    void setSelectedWeapon(int weaponId); // -1: none.
    bool reloadMapPalette(QString& error);
    void setMapStyle(MapStyle style);
    void setMapColorScheme(MapColorScheme scheme);
    void setCadrgLand(bool on); // Paper-chart land tints instead of the scheme's own.
    void setSymbolFill(SymbolFill fill);
    SymbolFill symbolFill() const { return symbolFill_; }
    // Places are longitude and latitude, x and y, wherever a name says "world".
    QPointF screenToWorld(const QPointF& screen) const;
    uint64_t hitTest(const QPointF& point) const; // The unit there, or 0.
    void setReference(bool on); // Names of places, borders, rivers and lakes.
    void setSeaLanes(bool on); // GR-095.
    void setMilitaryAreas(bool on);
    void setAirRoutes(bool on); // GR-099.
    const AirUse* airUse() const { return airRouteMap_.data(); } // Null without a file.
    const SeaUse* seaUse() const { return seaUse_.data(); } // Null without a file.
    QRectF shownNm() const; // The part of the world on the screen, in miles from the middle of the map, south at the top as Qt counts.
    void setGrid(int minutes) { grid_ = minutes; update(); } // Of arc between the lines, or see Graticule.hpp.
    void setLinkLines(link_presentation::Lines lines) { linkLines_ = lines; update(); }
    void setContactDisplayOptions(const ContactDisplayOptions& options);
    ContactDisplayOptions contactDisplayOptions() const { return contactDisplayOptions_; }
    void setRangeDisplayOptions(const RangeDisplayOptions& options);
    RangeDisplayOptions rangeDisplayOptions() const { return rangeDisplayOptions_; }


    void setAreas(std::vector<MapArea> areas);
    // For the scenario editor: dragging the commanded unit moves it.
    void setEditing(bool on) { editing_ = on; }
    QPointF viewCenter() const { return screenToWorld(QPointF(rect().center())); }
    bool onLand(const QPointF& world); // As drawn at this scale; false without a map.
    void setTool(MapTool tool); // Leaving PlotCourse gives the route drawn so far.
    // Draws a route for the commanded unit, from its position or on from the end
    // of the given one. Nothing is ordered until it is finished with a point added.
    void startRoute(const RoutePacket& base = RoutePacket());
    void undoRoutePoint();
    // Clicks are the waypoints of a weapon; it ends at the target. Then weaponPathPlotted.
    void plotWeaponPath(const WeaponPlot& plot);
    // Shown until reset, for example while the Engage window is open.
    void showWeaponPath(const WeaponPlot& plot, const WeaponPath& path);
    void hideWeaponPath();
    MapTool tool() const { return tool_; }
    // Start measuring from a point, or from a track that may move.
    void startMeasurement(const QPointF& world, uint64_t trackId = 0);
    bool cancelDrag();       // Drops a course being dragged. False when there was none.
    bool clearMeasurement(); // False when there was nothing to clear.
    QPointF worldFromGlobal(const QPoint& globalPosition) const;
    void centerOn(const QPointF& world);
    bool centerOnTrack(uint64_t id); // False for a contact without a position.
    void ensureTrackVisible(uint64_t id);
    void setFollowedId(uint64_t id); // Zero stops following.
    uint64_t followedId() const { return followedId_; }
    void showAllUnits(double closest = 120.0); // Pixels per nautical mile, at most.
    void zoomBy(double factor);
    void panBy(double fractionX, double fractionY); // Fractions of the view; positive is east/north.
    void setOverviewVisible(bool visible);
    bool overviewVisible() const { return overviewVisible_; }

signals:
    void contactSelected(uint64_t id);
    void contactActivated(uint64_t id); // Double-clicked.
    void unitsBoxed(const std::vector<uint64_t>& own, bool add); // Own units inside a box drawn around them.
    void unitToggled(uint64_t id); // Clicked with Ctrl or Shift.
    void coursePlotted(double lon, double lat);
    void routePlotted(const RoutePacket& route); // Drawn, or changed on the map.
    void weaponPathPlotted(const WeaponPath& path); // Without points: straight there.
    void waypointActivated(int index);           // Double-clicked; of the commanded unit.
    void waypointMenuRequested(int index, const QPoint& globalPosition);
    void pointPicked(double lon, double lat);
    void toolChanged(MapTool tool);
    void followChanged(uint64_t id);
    void contextMenuRequested(uint64_t id, const QPoint& globalPosition);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    MapView view() const;
    QPolygonF wayOnScreen(const geo::Place& from, const geo::Place& to) const;
    std::pair<QPointF, double> circleOnScreen(const geo::Place& around, double nm) const;
    QPointF flat(const QPointF& world) const;    // Miles from the middle of the map, where the map is drawn.
    QPointF flatAt(const QPointF& screen) const;
    void centerOnFlat(const QPointF& nm);
    QPointF worldToScreen(double lon, double lat) const;
    std::optional<QPointF> trackPosition(uint64_t id) const;
    std::optional<QPointF> trackPosition(const TrackState& track) const;
    QColor trackColor(const TrackState& track) const;
    MapInks inks() const; // Colors that stand out from the chart in use.
    QRectF overviewRect() const;
    void drawToolLine(QPainter& painter, const QPointF& from, const QPointF& to, const QString& label) const;
    void drawToolText(QPainter& p, const QRectF& box, const QString& text, const QColor& ink) const;
    void drawScale(QPainter& p) const;
    void drawTools(QPainter& painter);
    void drawRoutes(QPainter& painter);
    void drawEffects(QPainter& painter);
    void drawRoute(QPainter& painter, const TrackState& unit, const RoutePacket& route);
    void drawWeaponPath(QPainter& painter);
    const TrackState* commandedUnit() const;
    // A point of the commanded unit's route, or a leg that ends at that point.
    struct RouteHit { int point{-1}, leg{-1}; };
    RouteHit routeHit(const QPointF& at) const;
    double minPixelsPerNm() const;
    void stayOnWorld();
    void panByPixels(const QPointF& delta);
    void updatePointer();
    void drawOverview(QPainter& painter, const QRectF& area);
    void drawAreas(QPainter& painter);
    // Where the icon of a contact known only by direction goes, on its line.
    QPointF bearingAnchor(const QPointF& origin, const QPointF& end) const;
    void drawTrack(QPainter& painter, const TrackState& track, bool historical);
    void drawSunk(QPainter& p, const SunkMarker& marker);
    void drawBuoys(QPainter& p);
    void drawMines(QPainter& p);
    void drawLabels(QPainter& painter);

    std::vector<MapArea> areas_{};
    bool editing_{false};
    ContactDisplayOptions contactDisplayOptions_{};
    int selectedWeapon_{-1};
    RangeDisplayOptions rangeDisplayOptions_{};
    MapPalette palette_{};      // As configured.
    MapPalette shownPalette_{}; // With the colors of the chosen scheme.
    // Labels are collected while the tracks are drawn and placed afterwards,
    // so that each one can avoid all symbols and all other labels.
    struct MapLabel { LabelRequest request; QStringList lines; QColor color; bool bold; bool missile; };
    std::vector<MapLabel> labels_{};
    std::vector<LabelBox> labelObstacles_{};
    LabelLayout labelLayout_{};
    uint64_t hoveredId_{0};
    GeographicMapLayer geographicMap_{};
    ElevationMapLayer elevationMap_{};
    ReferenceMapLayer referenceMap_{};
    SeaUseLayer seaUse_{};
    AirRouteLayer airRouteMap_{};
    bool airRoutes_{false};
    bool cadrgLand_{false}, reference_{true}, seaLanes_{true}, militaryAreas_{true};
    void drawLand(QPainter& p, const MapView& view, bool names);
    BathymetryMapLayer::Lines depthLines() const;
    void drawGeography(QPainter& painter, double lat, double lon);
    struct GeographyView {
        double lat{0}, lon{0}, pixelsPerNm{0}, pixelRatio{0};
        MapColorScheme scheme{};
        MapStyle style{};
        QSize size{};
        bool operator==(const GeographyView&) const = default;
    };
    GeographyView geographyView_{};
    QPixmap geography_{};
    QPointF geographyCenterNm_{};
    double geographyScale_{0.0};
    qint64 geographyScaleMs_{0};
    BathymetryMapLayer bathymetry_{};
    MapStyle mapStyle_{MapStyle::Tactical};
    MapColorScheme mapColorScheme_{MapColorScheme::Cmo};
    SymbolFill symbolFill_{SymbolFill::Filled};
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
    struct ShownEffect { MapEffect effect; qint64 since_ms; };
    std::vector<ShownEffect> effects_{};
    DisplayDiagnosticSampler displayDiagnostics_{};
    uint64_t selectedId_{0};
    std::vector<uint64_t> group_{};
    bool boxAdds_{false};
    int grid_{0};
    uint64_t controlledId_{0};
    link_presentation::Lines linkLines_{link_presentation::Lines::Selected};
    void drawLinks(QPainter& p);
    QPointF panNm_{30.0, 0.0};
    double pixelsPerNm_{5.8};
    QString depthText();
    QPointF depthAtNm_{1e9, 1e9}; // Where depthOnLand_ was last found out.
    bool depthOnLand_{false};
    QString areaText_; // The military area there.
    bool panning_{false};
    QPointF lastMousePosition_{};
    QPointF rightPressPosition_{};
    bool rightDragged_{false};
    // Left button: a press on an own ship may become a course, and a press on
    // open water may become a pan. Neither starts until the pointer has moved.
    enum class LeftDrag : uint8_t { None, MayPlot, Plotting, MayPan, Panning, MayBend, Bending, MayBox, Boxing };
    LeftDrag leftDrag_{LeftDrag::None};
    QPointF leftPressPosition_{};
    bool pointerInside_{false};
    std::optional<WeaponPlot> weaponPlot_{};
    WeaponPath weaponPath_{};
    std::optional<RoutePacket> draft_{};  // The route being drawn.
    size_t draftKept_{0};                 // Points it began with.
    RoutePacket bent_{};                  // The route while one of its points is dragged.
    size_t bentPoint_{0};
    bool bentInsert_{false};              // The point is new, pulled out of a leg.

    struct Anchor { QPointF world; uint64_t trackId{0}; }; // Follows its track while that is held.
    MapTool tool_{MapTool::Select};
    QPointF cursor_{};
    std::optional<Anchor> measureFrom_{}, measureTo_{};
    uint64_t followedId_{0};
    bool overviewVisible_{true};
    // The overview background is redrawn only when its area changes.
    QPixmap overviewMap_{};
    QPointF overviewCenterNm_{};
    double overviewPixelsPerNm_{0.0};
    double overviewLat_{0.0}, overviewLon_{0.0}, overviewPixelRatio_{0.0};
    MapColorScheme overviewScheme_{MapColorScheme::Cmo};
    MapStyle overviewStyle_{MapStyle::Tactical};
};
