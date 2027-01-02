#include "TacticalPlotWidget.hpp"
#include "GeographicMapLayer.hpp"
#include "BathymetryMapLayer.hpp"
#include "contact_presentation.hpp"
#include "ContactSymbolRenderer.hpp"
#include "ClassicSymbols.hpp"
#include "CellField.hpp"
#include "Graticule.hpp"
#include "sensors/esm_rules.hpp"
#include "game_strategy.hpp"
#include "StaffPicture.hpp"
#include "game_route.hpp"
#include "game_weapon_path.hpp"
#include "Theme.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QDebug>
#include <QFile>
#include <QCursor>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QPaintEvent>
#include <QFontMetricsF>
#include <QStringList>
#include <QTimer>
#include <QElapsedTimer>
#include <utility>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr double Pi = 3.14159265358979323846;

// Drawing, culling and clicking must agree on how long a line of bearing is. A
// sonar bearing has no published reach, so it is drawn to its plot anchor.
double bearing_line_nm(const TrackState& t) {
    return has_non_esm_bearing(t) ? 10.0 : std::max(5.0, static_cast<double>(t.esm_lob_max_range_nm));
}

constexpr double BearingIconClearPx = 40.0; // Keeps the icon off its own observer.
constexpr double DragThresholdPx = 8.0;
constexpr double MaxPixelsPerNm = 120.0;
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
    shownPalette_ = palette_.for_scheme(mapColorScheme_);
    if (!reloadMapPalette(error)) qWarning() << "Map palette: using built-in defaults:" << error;

    QString landPath = QStringLiteral("maps/regional/ne_10m_land.geojson");
#ifdef HARPOON_SOURCE_DIR
    if (!QFile::exists(landPath))
        landPath = QString::fromUtf8(HARPOON_SOURCE_DIR) + QStringLiteral("/maps/regional/ne_10m_land.geojson");
#endif
    QString landError;
    if (geographicMap_.load(landPath, landError))
        qInfo() << "1:10m geographic land layer loaded:" << landPath
                << "(" << geographicMap_.polygonCount() << "polygons)";
    else
        qWarning() << "1:10m geographic land layer unavailable:" << landError;

    QString elevationPath = QStringLiteral("maps/elevation");
#ifdef HARPOON_SOURCE_DIR
    if (!QFile::exists(elevationPath)) elevationPath = QString::fromUtf8(HARPOON_SOURCE_DIR) + QStringLiteral("/maps/elevation");
#endif
    QString elevationError;
    if (elevationMap_.load(elevationPath, elevationError)) qInfo() << "World land elevation loaded:" << elevationPath;
    else qWarning() << "World land elevation unavailable:" << elevationError;

    QString referencePath = QStringLiteral("maps/regional/reference.json");
#ifdef HARPOON_SOURCE_DIR
    if (!QFile::exists(referencePath)) referencePath = QString::fromUtf8(HARPOON_SOURCE_DIR) + '/' + referencePath;
#endif
    QString referenceError;
    if (!referenceMap_.load(referencePath, referenceError)) qWarning() << "Place names unavailable:" << referenceError;

    QString usePath = QStringLiteral("maps/regional/sea_use.json");
#ifdef HARPOON_SOURCE_DIR
    if (!QFile::exists(usePath)) usePath = QString::fromUtf8(HARPOON_SOURCE_DIR) + '/' + usePath;
#endif
    QString useError;
    if (!seaUse_.load(usePath, useError)) qWarning() << "Shipping lanes and military areas unavailable:" << useError;

    QString airPath = QString::fromLatin1(AirUse::MAP_FILE);
#ifdef HARPOON_SOURCE_DIR
    if (!QFile::exists(airPath)) airPath = QString::fromUtf8(HARPOON_SOURCE_DIR) + '/' + airPath;
#endif
    QString airError;
    if (!airRouteMap_.load(airPath, airError)) qWarning() << "Air routes unavailable:" << airError;

    QString depthPath = QString::fromLatin1(SeaDepths::MAP_FILE);
#ifdef HARPOON_SOURCE_DIR
    if (!QFile::exists(depthPath)) depthPath = QString::fromUtf8(HARPOON_SOURCE_DIR) + '/' + depthPath;
#endif
    QString depthError;
    if (bathymetry_.load(depthPath, depthError)) qInfo() << "World sea depths loaded:" << depthPath;
    else qWarning() << "World sea depths unavailable:" << depthError;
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
    shownPalette_ = palette_.for_scheme(mapColorScheme_);
    geography_ = overviewMap_ = QPixmap(); // Redraw them with the new colors.
    error.clear();
    qInfo() << "Map palette loaded:" << QString::fromStdString(path.string());
    update();
    return true;
}

void TacticalPlotWidget::setMapStyle(MapStyle style) {
    mapStyle_ = style;
    update();
}

void TacticalPlotWidget::setMapColorScheme(MapColorScheme scheme) {
    mapColorScheme_ = scheme;
    shownPalette_ = palette_.for_scheme(scheme);
    update();
}

void TacticalPlotWidget::setCadrgLand(bool on) {
    if (cadrgLand_ == on) return;
    cadrgLand_ = on;
    geography_ = overviewMap_ = QPixmap();
    update();
}

void TacticalPlotWidget::setSeaLanes(bool on) {
    if (seaLanes_ == on) return;
    seaLanes_ = on;
    geography_ = QPixmap();
    update();
}

void TacticalPlotWidget::setAirRoutes(bool on) {
    if (airRoutes_ == on) return;
    airRoutes_ = on;
    geography_ = QPixmap();
    depthAtNm_ = {1e9, 1e9};
    update();
}

void TacticalPlotWidget::setMilitaryAreas(bool on) {
    if (militaryAreas_ == on) return;
    militaryAreas_ = on;
    geography_ = QPixmap();
    depthAtNm_ = {1e9, 1e9};
    update();
}

QRectF TacticalPlotWidget::shownNm() const {
    const geo::Chart chart{snapshot_.map_center_lat, snapshot_.map_center_lon};
    const auto at = [&](double x, double y) { const QPointF p = screenToWorld({x * width(), y * height()}); return chart.miles({p.x(), p.y()}); };
    return QRectF(QPointF(at(0.0, 0.5).x, at(0.5, 0.0).y), QPointF(at(1.0, 0.5).x, at(0.5, 1.0).y)).normalized();
}

void TacticalPlotWidget::setReference(bool on) {
    if (reference_ == on) return;
    reference_ = on;
    geography_ = QPixmap();
    update();
}

void TacticalPlotWidget::addEffects(const std::vector<MapEffect>& effects) {
    constexpr size_t AtOnce = 200;
    for (const auto& effect : effects) effects_.push_back({effect, renderClock_.elapsed()});
    if (effects_.size() > AtOnce) effects_.erase(effects_.begin(), effects_.end() - AtOnce);
    update();
}

// GR-073. A salvo shows for a moment of real time, whatever the speed of the game: a flash at the
// ship that fires, a line to where it aims, and there water columns or a burst.
void TacticalPlotWidget::drawEffects(QPainter& p) {
    constexpr double ShownMs = 1600.0, FlashMs = 450.0;
    std::erase_if(effects_, [&](const ShownEffect& e) { return paintFrameMs_ - e.since_ms > ShownMs; });
    if (!contactDisplayOptions_.gunfire) return;
    p.save();
    for (const auto& [effect, since] : effects_) {
        const double age = std::max(0.0, paintFrameMs_ - since), left = 1.0 - age / ShownMs;
        const double scale = 1.0 + 0.45 * effect.size;
        const QPointF to = worldToScreen(effect.to_lon, effect.to_lat);
        p.setBrush(Qt::NoBrush);
        if (effect.from_known) {
            const QPointF from = worldToScreen(effect.from_lon, effect.from_lat);
            p.setPen(QPen(QColor(255, 206, 110, static_cast<int>(190 * left)), 0.8 + 0.4 * effect.size, Qt::DashLine));
            p.drawLine(from, to);
            if (age < FlashMs) {
                const double fade = 1.0 - age / FlashMs;
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 150, 40, static_cast<int>(130 * fade)));
                p.drawEllipse(from, 11.0 * scale, 11.0 * scale);
                p.setBrush(QColor(255, 244, 200, static_cast<int>(240 * fade)));
                p.drawEllipse(from, 5.0 * scale, 5.0 * scale);
            }
        }
        if (effect.hit) {
            p.setPen(QPen(QColor(255, 90, 40, static_cast<int>(255 * left)), 2.2));
            for (int ray = 0; ray < 8; ++ray) {
                const double a = ray * Pi / 4.0;
                const QPointF out(std::cos(a), std::sin(a));
                p.drawLine(to + out * 6.0 * scale, to + out * (9.0 + 7.0 * (1.0 - left)) * scale);
            }
        } else {
            // The columns stand around the aim point; which side is only a picture.
            const double turned = static_cast<double>(effect.sequence % 12) * Pi / 6.0;
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(225, 240, 250, static_cast<int>(235 * left)), 1.6));
            for (int column = 0; column < 3; ++column) {
                const double a = turned + (column - 1) * 0.55, r = (3.0 + 2.5 * (1.0 - left)) * scale;
                p.drawEllipse(to + QPointF(std::cos(a), std::sin(a)) * 15.0 * scale, r, r);
            }
        }
    }
    p.restore();
}

void TacticalPlotWidget::setSymbolFill(SymbolFill fill) {
    symbolFill_ = fill;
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
    displayMotion_.update(snapshot, renderClock_.elapsed());
    bearingMotion_.update(snapshot, renderClock_.elapsed());
    snapshot_ = snapshot;
    history_ = history;
    update();
}

void TacticalPlotWidget::setSelectedId(uint64_t id) {
    selectedId_ = id;
    update();
}

void TacticalPlotWidget::copyDisplay(const TacticalPlotWidget& from) {
    if (debugView_ != from.debugView_) setDebugView(from.debugView_);
    selectedId_ = from.selectedId_;
    group_ = from.group_;
    setControlledId(from.controlledId_);
    selectedWeapon_ = from.selectedWeapon_;
    contactDisplayOptions_ = from.contactDisplayOptions_;
    rangeDisplayOptions_ = from.rangeDisplayOptions_;
    symbolFill_ = from.symbolFill_;
    linkLines_ = from.linkLines_;
    grid_ = from.grid_;
    if (mapStyle_ != from.mapStyle_) setMapStyle(from.mapStyle_);
    if (mapColorScheme_ != from.mapColorScheme_) setMapColorScheme(from.mapColorScheme_);
    if (cadrgLand_ != from.cadrgLand_) setCadrgLand(from.cadrgLand_);
    setReference(from.reference_);
    setSeaLanes(from.seaLanes_);
    setAirRoutes(from.airRoutes_);
    setMilitaryAreas(from.militaryAreas_);
    update();
}

void TacticalPlotWidget::setSelectedWeapon(int weaponId) {
    if (selectedWeapon_ == weaponId) return;
    selectedWeapon_ = weaponId;
    update();
}

void TacticalPlotWidget::setControlledId(uint64_t id) {
    if (controlledId_ == id) return;
    if (tool_ == MapTool::PlotCourse) { // What has been drawn belongs to the former unit.
        if (!id) draft_.reset();
        setTool(MapTool::Select);
    }
    if (leftDrag_ == LeftDrag::MayBend || leftDrag_ == LeftDrag::Bending) leftDrag_ = LeftDrag::None;
    hideWeaponPath();
    controlledId_ = id;
    update();
}

// GR-007: everything has a longitude and a latitude. Only the drawing knows a flat map (MapView.hpp).
MapView TacticalPlotWidget::view() const {
    const QPointF middle = rect().center(); // In whole pixels.
    return {MapProjection(snapshot_.map_center_lat, snapshot_.map_center_lon), QRectF(middle - QPointF(width(), height()) / 2.0, QSizeF(width(), height())), panNm_, pixelsPerNm_};
}
QPointF TacticalPlotWidget::flat(const QPointF& world) const { return view().map.flat(world.x(), world.y()); }
QPointF TacticalPlotWidget::flatAt(const QPointF& screen) const { return view().toFlat(screen); }
QPointF TacticalPlotWidget::worldToScreen(double lon, double lat) const { return view().screen(lon, lat); }
QPolygonF TacticalPlotWidget::wayOnScreen(const geo::Place& from, const geo::Place& to) const { return view().way(from, to); }
std::pair<QPointF, double> TacticalPlotWidget::circleOnScreen(const geo::Place& around, double nm) const {
    const auto on = view();
    const auto circle = on.map.circle(around, nm);
    return {on.fromFlat(circle.at), circle.nm * on.pixelsPerNm};
}

void TacticalPlotWidget::setDebugView(bool enabled) {
    debugView_ = enabled;
    leftDrag_ = LeftDrag::None;
    draft_.reset();
    hideWeaponPath();
    if (tool_ == MapTool::PlotCourse) setTool(MapTool::Select);
    haveDebugTruth_ = false;
    debugTruth_ = SnapshotPacket{};
    update();
}

void TacticalPlotWidget::setDebugTruth(const SnapshotPacket& snapshot) {
    if (!debugView_ || !snapshot_is_debug_truth(snapshot) ||
        (haveDebugTruth_ && snapshot.sim_time_sec < debugTruth_.sim_time_sec)) return;
    debugTruth_ = snapshot;
    haveDebugTruth_ = true;
    debugTruthReceivedMs_ = renderClock_.elapsed();
    update();
}

// The land in view with its heights and coastline.
void TacticalPlotWidget::drawLand(QPainter& p, const MapView& view, bool names) {
    const QRectF& area = view.area;
    geographicMap_.setOrigin(view.map.lat, view.map.lon);
    const QPainterPath land = geographicMap_.visiblePath(view);
    if (land.isEmpty()) return;
    // Heights may only color what is already land, never the sea.
    const double ratio = p.device()->devicePixelRatioF();
    QImage surface((area.size() * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
    surface.setDevicePixelRatio(ratio);
    surface.fill(Qt::transparent);
    QPainter onto(&surface);
    onto.setRenderHint(QPainter::Antialiasing, true);
    onto.translate(-area.topLeft());
    const bool chartLand = mapStyle_ == MapStyle::Bathymetric; // Flat brown: the sea is what matters.
    const MapPalette::PaperChart* paper = shownPalette_.paper_chart(mapColorScheme_);
    if (!paper && cadrgLand_) paper = &shownPalette_.cadrg_modern;
    const MapPalette::LandTints tints = paper ? paper->tints(view.middleScale()) : MapPalette::LandTints{0.0, "", shownPalette_.elevation};
    const std::string base = chartLand ? mapColorScheme_ == MapColorScheme::Night ? shownPalette_.chart_land_night : shownPalette_.chart_land
        : !paper ? shownPalette_.base_colors(mapStyle_).land : tints.level.empty() ? tints.elevation.front().color : tints.level;
    const QColor ground(QString::fromStdString(base));
    onto.fillPath(land, ground);
    onto.setCompositionMode(QPainter::CompositionMode_SourceAtop);
    // Harpoon Classic had flat land; its relief came later and is the Topographic style here.
    if (!chartLand && (mapColorScheme_ != MapColorScheme::Classic || mapStyle_ == MapStyle::Topographic))
        elevationMap_.draw(onto, view, tints, paper ? paper->inks : MapPalette::ReliefInks{});
    onto.end();
    p.drawImage(area.topLeft(), surface);
    p.strokePath(land, QPen(QColor(QString::fromStdString(shownPalette_.coastline)), 0.8));
    if (!names) return;
    const QColor sea(QString::fromStdString(shownPalette_.depth_color(0.0, mapColorScheme_)));
    const bool lightLand = theme::luminance(ground) > 0.2, lightSea = theme::luminance(sea) > 0.4;
    const auto ink = [](const std::string& color) { return QColor(QString::fromStdString(color)); };
    const MapPalette::PaperChart& chart = paper ? *paper : shownPalette_.cadrg_modern;
    referenceMap_.draw(p, view, land,
        {lightLand ? ink(chart.text) : QColor(226, 228, 218), lightLand ? QColor(255, 255, 255) : QColor(20, 24, 22), sea,
         lightSea ? ink(chart.water_text) : QColor(140, 178, 212), lightLand ? ink(chart.river) : QColor(92, 130, 160),
         ink(chart.border), lightLand ? ink(chart.urban) : QColor(150, 135, 70, 130)});
}

// Lines of equal depth: those of the paper chart, those of the tints, or all of them in the Bathymetric style.
BathymetryMapLayer::Lines TacticalPlotWidget::depthLines() const {
    BathymetryMapLayer::Lines lines;
    const MapPalette::PaperChart* paper = shownPalette_.paper_chart(mapColorScheme_);
    if (mapStyle_ == MapStyle::Bathymetric) lines.depths_m = shownPalette_.chart_depth_lines;
    else if (paper) lines.depths_m = paper->depth_lines;
    else for (const auto& band : shownPalette_.depth_bands(mapColorScheme_)) if (band.from_m > 0.0) lines.depths_m.push_back(band.from_m);
    const QColor sea(QString::fromStdString(shownPalette_.depth_color(0.0, mapColorScheme_)));
    lines.ink = paper ? QColor(QString::fromStdString(paper->depth_line)) : theme::luminance(sea) > 0.4 ? QColor("#1F5F9A")
        : mapStyle_ == MapStyle::Bathymetric ? QColor("#7FA6C8") : QColor("#5F86AA");
    if (theme::luminance(sea) <= 0.4) lines.strength = mapStyle_ == MapStyle::Bathymetric ? 0.5 : 0.7; // On a dark sea the shades of depth come first; the figures stay clear.
    return lines;
}

// Sea, land and coastline change only with the view, so they are kept as a
// picture somewhat larger than the window and moved along while the map pans.
void TacticalPlotWidget::drawGeography(QPainter& p, double lat, double lon) {
    const double ratio = devicePixelRatioF(), margin = std::round(std::max(width(), height()) / 4.0);
    const GeographyView view{lat, lon, pixelsPerNm_, ratio, mapColorScheme_, mapStyle_, size()};
    // While the zoom is changing the last picture is stretched, and drawn anew once it rests.
    constexpr qint64 RestMs = 120;
    constexpr double MostStretch = 3.0;
    if (geographyScale_ != pixelsPerNm_) { geographyScale_ = pixelsPerNm_; geographyScaleMs_ = paintFrameMs_; }
    GeographyView rescaled = geographyView_;
    rescaled.pixelsPerNm = pixelsPerNm_;
    if (const double stretch = geographyView_.pixelsPerNm > 0.0 ? pixelsPerNm_ / geographyView_.pixelsPerNm : 0.0;
        !geography_.isNull() && rescaled == view && stretch != 1.0 && stretch < MostStretch && stretch > 1.0 / MostStretch && paintFrameMs_ - geographyScaleMs_ < RestMs) {
        const QSizeF size = geography_.deviceIndependentSize() * stretch;
        const QPointF middle = QPointF(width() / 2.0, height() / 2.0) + QPointF((geographyCenterNm_.x() - panNm_.x()) * pixelsPerNm_, -(geographyCenterNm_.y() - panNm_.y()) * pixelsPerNm_);
        p.drawPixmap(QRectF(middle - QPointF(size.width() / 2.0, size.height() / 2.0), size), geography_, QRectF(geography_.rect()));
        return;
    }
    QPointF shift = (geographyCenterNm_ - panNm_) * pixelsPerNm_;
    if (geography_.isNull() || view != geographyView_ || std::abs(shift.x()) > margin || std::abs(shift.y()) > margin) {
        geographyView_ = view;
        geographyCenterNm_ = panNm_;
        shift = {};
        const QRectF area(-margin, -margin, width() + 2 * margin, height() + 2 * margin);
        geography_ = QPixmap((area.size() * ratio).toSize());
        geography_.setDevicePixelRatio(ratio);
        geography_.fill(QColor(QString::fromStdString(shownPalette_.depth_color(0.0, mapColorScheme_))));
        QPainter map(&geography_);
        map.setRenderHint(QPainter::Antialiasing, true);
        map.translate(margin, margin);
        const MapView drawn{MapProjection(lat, lon), area, panNm_, pixelsPerNm_};
        bathymetry_.draw(map, drawn, shownPalette_.depth_bands(mapColorScheme_), depthLines());
        if (seaLanes_ || militaryAreas_) {
            const QColor sea(QString::fromStdString(shownPalette_.depth_color(0.0, mapColorScheme_)));
            seaUse_.draw(map, drawn, seaLanes_, militaryAreas_, theme::luminance(sea) <= 0.4, sea);
        }
        drawLand(map, drawn, reference_);
        if (airRoutes_) {
            const QColor sea(QString::fromStdString(shownPalette_.depth_color(0.0, mapColorScheme_)));
            airRouteMap_.draw(map, drawn, theme::luminance(sea) <= 0.4, sea);
        }
    }
    p.drawPixmap(QPointF(std::round(shift.x() * ratio) / ratio - margin, std::round(-shift.y() * ratio) / ratio - margin), geography_);
}

// How deep the sea is under the pointer (GR-046).
QString TacticalPlotWidget::depthText() {
    if (!bathymetry_.isLoaded()) return QStringLiteral("Sea depths unavailable");
    if (!pointerInside_ || overviewRect().contains(cursor_)) return {};
    const SnapshotPacket& shown = debugView_ && haveDebugTruth_ ? debugTruth_ : snapshot_;
    const QPointF at = screenToWorld(cursor_);
    if (at != depthAtNm_) {
        depthAtNm_ = at;
        depthOnLand_ = geographicMap_.isLand(flat(at));
        areaText_.clear();
        const QString air = airRoutes_ ? airRouteMap_.nameAt({at.x(), at.y()}, 6.0 / view().middleScale()) : QString();
        if (const SeaUse::Shape* there = militaryAreas_ && !depthOnLand_ && seaUse_.data() ? seaUse_.data()->area_at({at.x(), at.y()}) : nullptr)
            areaText_ = (there->strong ? QStringLiteral("  |  Military range: %1") : QStringLiteral("  |  Exercise area: %1")).arg(QString::fromStdString(there->name));
        if (!air.isEmpty()) areaText_ += depthOnLand_ ? air : "  |  " + air;
    }
    if (depthOnLand_) return areaText_;
    if (shown.scenario_depth_m > 0.0f) return QStringLiteral("Sea depth %1 m (set by the scenario)").arg(shown.scenario_depth_m, 0, 'f', 0) + areaText_;
    const auto band = bathymetry_.at(at.y(), at.x());
    return band ? QStringLiteral("Sea depth %1 to %2 m").arg(band->from_m, 0, 'f', 0).arg(band->to_m, 0, 'f', 0) + areaText_ : QString();
}

void TacticalPlotWidget::paintEvent(QPaintEvent*) {
    // Every draw in this frame samples interpolation at the same time.
    paintFrameMs_ = renderClock_.elapsed();
    if (followedId_ && !debugView_)
        if (const auto position = trackPosition(followedId_)) panNm_ = flat(*position);
    QPainter p(this);
    p.setBackgroundMode(Qt::TransparentMode);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor mapBackground(QString::fromStdString(
        shownPalette_.depth_color(0.0, mapColorScheme_)));
    p.fillRect(rect(), mapBackground);

    const MapView on = view();
    drawGeography(p, on.map.lat, on.map.lon);
    const MapPalette::PaperChart* paper = shownPalette_.paper_chart(mapColorScheme_);
    const bool themed = palette_.chart(mapColorScheme_) != nullptr; // A theme's own chart.
    const bool classic = mapColorScheme_ == MapColorScheme::Classic;
    const QColor paperInk = paper ? QColor(QString::fromStdString(paper->grid)) : QColor();
    const QColor gridColor = classic ? QColor(0, 90, 90, 120) : themed ? QColor(150, 175, 185, 75)
        : paper ? QColor(paperInk.red(), paperInk.green(), paperInk.blue(), 140) : QColor(242, 239, 224, 105);
    const QColor gridLabelColor = classic ? QColor(0, 70, 70) : themed ? QColor(150, 172, 182, 210) : paper ? paperInk : QColor(248, 245, 232, 190);
    p.save();
    p.setClipRect(rect());
    p.setPen(QPen(gridColor, 0.8, Qt::SolidLine));
    QFont gridFont = p.font();
    gridFont.setPointSizeF(std::max(7.0, gridFont.pointSizeF() - 1.0));
    p.setFont(gridFont);
    const QFontMetricsF gridMetrics(gridFont);
    // Lines as far apart as the player wants, with chart-like marks between them.
    const auto extent = on.extent();
    const geo::Place middle = on.place(QRectF(rect()).center());
    const double latPx = on.middleScale(), lonPx = latPx * std::cos(std::min(std::abs(middle.lat), 80.0) * Pi / 180.0); // A minute.
    const int latStep = graticule::step(grid_, latPx), lonStep = graticule::step(grid_, lonPx);
    const int latTick = graticule::ticks(latStep, latPx), lonTick = graticule::ticks(lonStep, lonPx);
    const auto spot = [&](int lon, int lat) { return on.screen(lon / 60.0, lat / 60.0); };
    const auto first = [](double from, int step) { return static_cast<int>(std::ceil(from * 60.0 / step)) * step; };
    std::vector<int> parallels, meridians;
    if (latStep) for (int at = first(extent.south, latStep); at <= extent.north * 60.0; at += latStep) if (std::abs(at) < 90 * 60) parallels.push_back(at);
    if (lonStep) for (int at = first(extent.west, lonStep); at < extent.east * 60.0; at += lonStep) meridians.push_back(at);
    // Meridians come together at a pole, so most of them stop before it.
    constexpr double Crowded = 80.0;
    QList<QLineF> lines;
    struct GridLabel { QPointF at; QString text; bool side; };
    QList<GridLabel> gridLabels;
    const QRectF window(rect());
    const auto curve = [&](const QString& text, bool parallel, double from, double to, const auto& point) {
        const double middleOfIt = (from + to) / 2.0;
        const QPointF a = point(middleOfIt), b = point(middleOfIt + 0.25);
        const int parts = std::clamp(static_cast<int>((to - from) * std::max(4.0 * std::hypot(b.x() - a.x(), b.y() - a.y()), 1.0) / 40.0), 8, 400);
        QPointF last = point(from);
        for (int i = 1; i <= parts; ++i) {
            const QPointF next = point(from + (to - from) * i / parts);
            if (QRectF(last, next).normalized().adjusted(-1, -1, 1, 1).intersects(window)) {
                lines.append(QLineF(last, next));
                // Named where it leaves the map: parallels at the sides, meridians above and below.
                for (const double edge : {0.0, static_cast<double>(parallel ? width() : height())}) {
                    const double p0 = parallel ? last.x() : last.y(), p1 = parallel ? next.x() : next.y();
                    if ((p0 < edge) == (p1 < edge)) continue;
                    const QPointF at = last + (next - last) * ((edge - p0) / (p1 - p0));
                    const double along = parallel ? at.y() : at.x(), wide = gridMetrics.horizontalAdvance(text);
                    if (along < 0.0 || along > (parallel ? height() : width())) continue;
                    gridLabels.append({parallel ? QPointF(edge > 0.0 ? width() - wide - 5.0 : 5.0, along - 3.0) : QPointF(along - wide / 2.0, edge > 0.0 ? height() - 8.0 : gridMetrics.ascent() + 4.0), text, parallel});
                }
            }
            last = next;
        }
    };
    for (const int at : parallels) curve(QString::fromStdString(graticule::latitude(at)), true, extent.west, extent.east, [&](double lon) { return on.screen(lon, at / 60.0); });
    for (const int at : meridians) {
        const double end = at % (30 * 60) == 0 ? 90.0 : Crowded;
        const double south = std::max(extent.south, -end), north = std::min(extent.north, end);
        if (south < north) curve(QString::fromStdString(graticule::longitude(at)), false, south, north, [&](double lat) { return on.screen(at / 60.0, lat); });
    }
    // Marks across the lines, along true north or east there.
    const auto length = [](int at, int tick) { return at % (tick * 2) == 0 ? 4.0 : 2.5; };
    const auto mark = [&](int lon, int lat, bool toNorth, double half) {
        const QPointF at = spot(lon, lat);
        if (!window.contains(at)) return;
        const double way = on.map.turned({lon / 60.0, lat / 60.0}) * Pi / 180.0;
        const QPointF out = (toNorth ? QPointF(std::sin(way), -std::cos(way)) : QPointF(std::cos(way), std::sin(way))) * half;
        lines.append(QLineF(at - out, at + out));
    };
    if (lonTick) for (const int row : parallels) for (int at = first(extent.west, lonTick); at < extent.east * 60.0; at += lonTick) if (at % lonStep && std::abs(row) <= Crowded * 60.0) mark(at, row, true, length(at, lonTick));
    if (latTick) for (const int column : meridians) for (int at = first(extent.south, latTick); at <= extent.north * 60.0; at += latTick) if (at % latStep && std::abs(at) <= Crowded * 60.0) mark(column, at, false, length(at, latTick));
    if (!inks().light) { // Seen on pale land; on the dark sea it does not show.
        p.setPen(QPen(QColor(0, 0, 0, 70), 0.8));
        p.drawLines(lines);
        p.setPen(QPen(gridColor, 0.8));
    }
    p.drawLines(lines);
    const QColor gridEdge = inks().light ? QColor(QString::fromStdString(shownPalette_.depth_color(0.0, mapColorScheme_))) : QColor(6, 14, 19);
    QList<QRectF> named;
    for (const auto& label : gridLabels)
        if (chart_text::take(named, gridMetrics.boundingRect(label.text).translated(label.at).adjusted(-6, 0, 6, 0))) chart_text::draw(p, label.at, label.text, gridLabelColor, gridEdge);
    p.restore();

    labels_.clear();
    labelObstacles_.clear();
    if (const QRectF overview = overviewRect(); !overview.isEmpty())
        labelObstacles_.push_back({overview.x(), overview.y(), overview.width(), overview.height()});
    hoveredId_ = !debugView_ && !panning_ && leftDrag_ != LeftDrag::Panning && underMouse() ? hitTest(cursor_) : 0;

    if (debugView_) {
        if (haveDebugTruth_) {
            for (size_t i = 0; i < debugTruth_.track_count; ++i)
                drawTrack(p, debugTruth_.tracks[i], false);
        }
        drawLabels(p);
        const QRect banner(8, 8, width() - 16, 56);
        p.fillRect(banner, QColor(6, 14, 19, 215)); // Light letters, on any map.
        p.setPen(QColor(255, 222, 140));
        QString status = "Waiting for server truth";
        if (haveDebugTruth_) {
            status = QString("T+%1 s | %2/%3 live entities | BLUE / RED / NEUTRAL (yellow)")
                .arg(debugTruth_.sim_time_sec, 0, 'f', 1)
                .arg(debugTruth_.track_count).arg(debugTruth_.total_visible_tracks);
            if (debugTruth_.truncated()) status += " | TRUNCATED";
            if (renderClock_.elapsed() - debugTruthReceivedMs_ > 2000) status += " | STALE";
        }
        p.drawText(banner.adjusted(8, 3, -8, -3), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                   "GOD MODE — SERVER TRUTH (READ ONLY) — Ctrl+Shift+G to return\n" + status);
        return;
    }

    // Normal side-view diagnostics only; debug-truth rendering returns above.
    if (const auto line = displayDiagnostics_.sample(snapshot_, displayMotion_, paintFrameMs_);
        !line.empty())
        std::fprintf(stderr, "[PICTURE PLOT] %s\n", line.c_str());

    // Grid and axis overlays are intentionally omitted. The plot remains
    // free-panning/zooming with contact symbols and weapon/sensor range rings.

    drawAreas(p);
    drawMines(p);
    for (const auto& [id, record] : history_.records) {
        if (show_historical_contact(record.current, contactDisplayOptions_)) drawTrack(p, record.track, true);
    }
    drawBuoys(p);
    if (contactDisplayOptions_.sunk_ships) for (const auto& marker : snapshot_.sunk) drawSunk(p, marker);
    // GR-074: torpedo tracks as the lookouts report them, a bearing without a range.
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        const auto& t = snapshot_.tracks[i];
        if (!t.wake_warning) continue;
        const auto at = displayMotion_.position(t, paintFrameMs_);
        const QPointF ship = worldToScreen(at.x, at.y);
        const double a = (t.wake_bearing_deg + on.map.turned({at.x, at.y})) * Pi / 180.0;
        const QPointF out(std::sin(a), -std::cos(a)), across(-out.y(), out.x());
        const double length = std::max(70.0, on.pixelsPerNmAt({at.x, at.y}));
        p.setPen(QPen(QColor(255, 95, 80, 235), 2.0, Qt::DashLine));
        p.drawLine(ship + out * 16.0, ship + out * length);
        p.setPen(QPen(QColor(255, 95, 80, 235), 2.0)); // An arrow towards the ship.
        p.drawLine(ship + out * 16.0, ship + out * 25.0 + across * 6.0);
        p.drawLine(ship + out * 16.0, ship + out * 25.0 - across * 6.0);
        p.drawText(ship + out * (length + 12.0) + QPointF(-22.0, 4.0), "Torpedo");
    }
    drawLinks(p);
    drawEffects(p); // Beneath the symbols, which stay readable.
    // Paint ordinary tracks first and missiles last. Missile symbols are small,
    // fast-moving and can otherwise be obscured by platform labels/range rings.
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        if (!snapshot_.tracks[i].is_missile) drawTrack(p, snapshot_.tracks[i], false);
    }
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        if (snapshot_.tracks[i].is_missile) drawTrack(p, snapshot_.tracks[i], false);
    }

    drawRoutes(p);
    drawLabels(p);

    drawScale(p);
    drawTools(p);
    drawOverview(p, overviewRect());

    if (const QString depth = depthText(); !depth.isEmpty()) {
        const QRect box(12, height() - 26, width() - 24, 18);
        p.setPen(inks().light ? inks().edge : QColor(10, 20, 28, 210));
        p.drawText(box.translated(1, 1), Qt::AlignLeft | Qt::AlignVCenter, depth);
        p.setPen(inks().light ? inks().line : QColor(225, 233, 238));
        p.drawText(box, Qt::AlignLeft | Qt::AlignVCenter, depth);
    }
}

// One line with nautical miles above it and kilometres below, each in round numbers.
void TacticalPlotWidget::drawScale(QPainter& p) const {
    constexpr double KmPerNm = 1.852;
    const double pixelsPerNm = view().middleScale(); // True in the middle of the window.
    const double longest = std::min(std::max({60.0 * pixelsPerNm, 150.0}), std::max(120.0, width() * 0.32));
    const auto round_length = [longest](double pixelsPerUnit) {
        for (const double candidate : {5000.0, 2000.0, 1000.0, 500.0, 200.0, 100.0, 60.0, 50.0, 40.0, 30.0, 20.0, 10.0, 5.0, 2.0, 1.0, 0.5, 0.2, 0.1})
            if (candidate * pixelsPerUnit <= longest) return candidate;
        return 0.1;
    };
    const double perKm = pixelsPerNm / KmPerNm, nm = round_length(pixelsPerNm), km = round_length(perKm);
    const double wide = std::max(nm * pixelsPerNm, km * perKm);
    const QFontMetricsF metrics(p.font());
    const double left = width() - wide - 24.0 - metrics.horizontalAdvance(QStringLiteral(" nm"));
    const double y = height() - 26.0 - metrics.height(); // Clear of the longitudes along the edge.
    if (left < 12.0 || y < 12.0 + metrics.height()) return;
    p.save();
    const QColor edge = inks().light ? inks().edge : QColor(18, 25, 30, 220);
    const QColor ink = inks().light ? inks().line : QColor(245, 244, 232, 245);
    struct Unit { double length, pixels, tick, text; const char* name; };
    const Unit units[]{{nm, pixelsPerNm, -6.0, -9.0, " nm"}, {km, perKm, 6.0, 7.0 + metrics.ascent(), " km"}};
    QList<QLineF> lines{QLineF(left, y, left + wide, y)};
    for (const Unit& unit : units)
        for (int part = 0; part <= 2; ++part) {
            const double x = left + unit.length * part / 2.0 * unit.pixels;
            lines.append(QLineF(x, y, x, y + unit.tick));
        }
    p.setPen(QPen(edge, 4.0, Qt::SolidLine, Qt::SquareCap));
    p.drawLines(lines);
    p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::SquareCap));
    p.drawLines(lines);
    for (const Unit& unit : units) {
        const double pixels = unit.length * unit.pixels;
        const auto label = [&](int part) { return QString::number(unit.length * part / 2.0) + (part == 2 ? unit.name : ""); };
        for (int part = 0; part <= 2; ++part) {
            const QString text = label(part);
            const double half = metrics.horizontalAdvance(QString::number(unit.length * part / 2.0)) / 2.0; // The figure over its mark.
            if (part == 1 && pixels / 2.0 < metrics.horizontalAdvance(text) + metrics.horizontalAdvance(label(2)) / 2.0 + 10.0) continue; // No room for it.
            chart_text::draw(p, QPointF(left + pixels * part / 2.0 - half, y + unit.text), text, ink, edge);
        }
    }
    p.restore();
}

// GR-082. Thin and pale, so that they are not taken for bearings or courses.
void TacticalPlotWidget::drawLinks(QPainter& p) {
    if (linkLines_ == link_presentation::Lines::Off) return;
    p.save();
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        const auto& t = snapshot_.tracks[i];
        if (!link_presentation::drawn(linkLines_, t, selectedId_, controlledId_)) continue;
        for (size_t k = 0; k < snapshot_.track_count; ++k) {
            const auto& other = snapshot_.tracks[k];
            if (other.id != t.linked_to || other.solution != ContactSolution::Exact) continue;
            const auto from = displayMotion_.position(t, paintFrameMs_), to = displayMotion_.position(other, paintFrameMs_);
            const bool broken = t.link_line == LinkLine::Broken;
            p.setPen(QPen(broken ? QColor(235, 120, 105, 150) : inks().light ? QColor(40, 40, 60, t.link_line == LinkLine::Net ? 90 : 140) : QColor(225, 230, 235, t.link_line == LinkLine::Net ? 70 : 120), 1.0, broken ? Qt::DashLine : Qt::SolidLine));
            p.drawLine(worldToScreen(from.x, from.y), worldToScreen(to.x, to.y));
            break;
        }
    }
    p.restore();
}

QPointF TacticalPlotWidget::bearingAnchor(const QPointF& origin, const QPointF& end) const {
    const QPointF line = end - origin;
    const double length = std::hypot(line.x(), line.y());
    if (length <= 0.0) return origin;
    const QPointF step = line / length;
    const double nearest = std::max(length * 0.18, BearingIconClearPx);
    const QRectF view = QRectF(rect()).adjusted(16, 16, -16, -16);
    // The observer may be off the map while its line crosses it.
    for (double d = nearest; d <= std::max(length, nearest); d += 8.0)
        if (const QPointF at = origin + step * d; view.contains(at) && !overviewRect().contains(at)) return at;
    return origin + step * nearest;
}

void TacticalPlotWidget::drawTrack(QPainter& p, const TrackState& t, bool historical) {
    const auto displayWorld = historical || debugView_
        ? DisplayMotion::Point{t.lon, t.lat}
        : displayMotion_.position(t, paintFrameMs_);
    const MapView on = view();
    const geo::Place place{displayWorld.x, displayWorld.y};
    QPointF pos = on.screen(place);
    const double pixelsPerNm = on.pixelsPerNmAt(place), turned = on.map.turned(place); // North is not everywhere up.
    // Salvos often share identical coordinates and trajectories. Spread only
    // coincident missile markers in screen space so every weapon remains visible.
    if (t.is_missile && !historical) {
        const SnapshotPacket& source = debugView_ && haveDebugTruth_ ? debugTruth_ : snapshot_;
        size_t peers = 0, index = 0;
        for (size_t i = 0; i < source.track_count; ++i) {
            const auto& other = source.tracks[i];
            if (!other.is_missile || other.lon != t.lon || other.lat != t.lat) continue;
            if (other.id < t.id) ++index;
            ++peers;
        }
        if (peers > 1) {
            const double angle = (2.0 * Pi * static_cast<double>(index)) / static_cast<double>(peers);
            const double spread = 10.0 + 2.0 * static_cast<double>(peers - 2);
            pos += QPointF(std::cos(angle) * spread, std::sin(angle) * spread);
        }
    }
    const bool bearingOnly = t.solution == ContactSolution::BearingOnly;
    const bool passiveFix = t.solution == ContactSolution::PassiveFix;
    const bool positional = is_positional_display_solution(t.solution);
    const bool showLobs = show_esm_geometry(t, contactDisplayOptions_);
    // Every unit shows its name. Details appear for the one being looked at.
    const bool focus = !debugView_ && (t.id == selectedId_ || t.id == hoveredId_);
    const bool fullLabel = debugView_ || focus || contactDisplayOptions_.full_labels;
    const auto addLabel = [&](const QPointF& at, double keepClear, const QStringList& lines, const QColor& ink) {
        if (!rect().contains(at.toPoint())) return;
        LabelRequest request;
        request.id = t.id;
        request.x = at.x();
        request.y = at.y();
        request.radius = keepClear;
        request.priority = t.id == selectedId_ ? 4 : t.id == hoveredId_ ? 3 : t.id == controlledId_ ? 2 : t.is_missile ? 1 : 0;
        labels_.push_back({request, lines, ink, focus, t.is_missile && !fullLabel});
    };
    const bool showArea = show_position_uncertainty(t, contactDisplayOptions_);
    const bool symbolVisible = rect().adjusted(-40, -40, 40, 40).contains(pos.toPoint());
    // An uncertainty area can remain visible even with its center off screen.
    const double areaRadius = std::max(10.0, static_cast<double>(
        std::max(t.uncertainty_major_nm, t.uncertainty_minor_nm)) * pixelsPerNm);
    const bool areaVisible = showArea &&
        QRectF(pos.x() - areaRadius, pos.y() - areaRadius, 2 * areaRadius, 2 * areaRadius)
            .intersects(QRectF(rect()));

    // A contact's positional symbol and retained bearings can be visible
    // independently. Never cull a visible symbol because a LOB is off-screen.
    auto bearingVisible = [&](double x, double y, double degrees) {
        const QPointF origin = worldToScreen(x, y);
        const auto there = geo::ahead(geo::Place{x, y}, degrees, bearing_line_nm(t));
        const QPointF end = worldToScreen(there.lon, there.lat);
        return QRectF(origin, end).normalized().adjusted(-4, -4, 4, 4)
            .united(QRectF(bearingAnchor(origin, end) - QPointF(16, 16), QSizeF(32, 32)))
            .intersects(QRectF(rect()));
    };
    const auto firstBearing = historical ? DisplayBearingMotion::raw(t, 0)
        : bearingMotion_.position(t, 0, paintFrameMs_);
    const auto secondBearing = historical ? DisplayBearingMotion::raw(t, 1)
        : bearingMotion_.position(t, 1, paintFrameMs_);
    const bool firstVisible = showLobs && (t.esm_bearing_count >= 1 || has_non_esm_bearing(t)) &&
        bearingVisible(firstBearing.x, firstBearing.y, firstBearing.degrees);
    const bool secondVisible = showLobs && t.esm_bearing_count >= 2 &&
        bearingVisible(secondBearing.x, secondBearing.y, secondBearing.degrees);
    // Rings follow the unit under command, so they stay while a contact is selected.
    const bool ownRings = own_range_ring_eligible(t, historical);
    auto ringOptions = rangeDisplayOptions_;
    ringOptions.theoretical = debugView_;
    ringOptions.selected_weapon = selectedWeapon_;
    // A larger circle than this shows no more than a corner of itself.
    const double visibleNm = std::max({std::min(pos.x(), width() - pos.x()),
                                       std::min(pos.y(), height() - pos.y()), 0.0}) / pixelsPerNm;
    const auto rings = ownRings ? map_range_rings(t, t.id == controlledId_, ringOptions, visibleNm)
        : std::vector<RangeRing>{};
    bool ringVisible = false;
    if (ownRings) {
        for (const auto& ring : rings)
            for (double nm : {ring.radius_nm, ring.nominal_nm})
                ringVisible |= ring_intersects_viewport(pos.x(), pos.y(), nm * pixelsPerNm, 0, 0, width(), height());
    }
    if (!ringVisible &&
        !contact_visible(t, symbolVisible || areaVisible, firstVisible, secondVisible, contactDisplayOptions_)) return;

    QColor color = trackColor(t);
    if (t.lost) color.setAlphaF(color.alphaF() * contact_aging::opacity(t)); // GR-078: symbol, lines, area and label alike.

    const bool classic = symbolFill_ == SymbolFill::Classic;
    const double radius = classic ? (t.is_missile ? 8.0 : 12.0) : t.is_missile ? 13.0 : 17.0;
    p.save();
    p.setPen(QPen(color, 2.0));
    p.setBrush(Qt::NoBrush);

    // GR-015: where an own weapon is looking.
    if (!historical && t.seeker != SeekerState::Silent && contactDisplayOptions_.seekers) {
        const double length = seeker_wedge_px(t.seeker_nm, pixelsPerNm, focus);
        const bool locked = t.seeker == SeekerState::Locked;
        QColor ink = locked ? QColor(255, 95, 80) : QColor(255, 205, 70);
        const QRectF around(pos.x() - length, pos.y() - length, 2.0 * length, 2.0 * length);
        const double from = 90.0 - t.heading_deg - turned - t.seeker_half_deg; // Qt counts anticlockwise from the east.
        ink.setAlpha(focus ? 28 : 60);
        p.setBrush(ink);
        ink.setAlpha(215);
        p.setPen(QPen(ink, 1.2, locked ? Qt::SolidLine : Qt::DashLine));
        p.drawPie(around, static_cast<int>(std::lround(from * 16.0)), static_cast<int>(std::lround(t.seeker_half_deg * 32.0)));
        p.setPen(QPen(color, 2.0));
        p.setBrush(Qt::NoBrush);
    }

    const auto drawSymbol = [&](const QPointF& at) {
        const ContactAffiliation affiliation = debugView_
            ? (t.side == Side::Blue ? ContactAffiliation::Friendly :
               t.side == Side::Red ? ContactAffiliation::Hostile : ContactAffiliation::Unknown)
            : t.affiliation;
        if (classic) classic_symbols::draw(p, at, color, map_contact_domain(t), t.symbol, t.is_missile != 0, t.elevation_m < 0.0f, t.motion_known || t.solution == ContactSolution::Exact ? t.heading_deg + turned : 0.0);
        else draw2525ContactSymbol(p, at, radius, symbolFill_ == SymbolFill::Line || !inks().light ? color : fill2525(affiliation, color.alpha()), affiliation, map_contact_domain(t), t.symbol, symbolFill_ == SymbolFill::Line);
    };
    const auto drawBrackets = [&](const QPointF& at) {
        // Corner brackets are distinct from a contact uncertainty ellipse.
        if (classic) { // A box around the selected one.
            p.setPen(QPen(inks().line, 1.2));
            p.drawRect(QRectF(at.x() - radius - 2, at.y() - radius - 2, 2 * radius + 4, 2 * radius + 4));
            p.setPen(QPen(color, 2.0));
            return;
        }
        p.setPen(QPen(QColor(245, 245, 245), 1.3));
        for (double sx : {-1.0, 1.0}) {
            for (double sy : {-1.0, 1.0}) {
                const QPointF corner = at + QPointF(sx * (radius + 3), sy * (radius + 3));
                p.drawLine(corner, corner + QPointF(-sx * 5, 0));
                p.drawLine(corner, corner + QPointF(0, -sy * 5));
            }
        }
        p.setPen(QPen(color, 2.0));
    };
    const bool selected = !debugView_ && selectedId_ == t.id && !historical;
    if (selected && positional) drawBrackets(pos);
    if (!debugView_ && !historical && std::find(group_.begin(), group_.end(), t.id) != group_.end()) { // Takes orders with the others.
        p.setPen(QPen(inks().line, 1.6, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(pos, radius + 8.0, radius + 8.0);
        p.setPen(QPen(color, 2.0));
    }
    if (!debugView_ && !historical && positional && t.solution == ContactSolution::Exact && link_presentation::marked_cut_off(t)) { // GR-082: a crossed-out dot.
        const QPointF at = pos + QPointF(radius * 0.85, -radius * 0.85);
        p.setPen(QPen(QColor(20, 20, 24), 1.0));
        p.setBrush(QColor(224, 69, 58));
        p.drawEllipse(at, 5.0, 5.0);
        p.setPen(QPen(Qt::white, 1.6));
        p.drawLine(at + QPointF(-3.0, 0.0), at + QPointF(3.0, 0.0));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(color, 2.0));
    }

    // Ring colors avoid the affiliation colors: yellow would read as an unknown
    // contact and red as a hostile one.
    if (ownRings) {
        struct RingAnnotation { QRectF bounds; QString text; QColor color; };
        std::vector<RingAnnotation> annotations;
        const QRectF labelViewport = QRectF(rect()).adjusted(6, 6, -6, -32);
        const QFontMetricsF metrics(p.font());
        auto drawRing = [&](double rangeNm, const std::string& category, const QPen& pen, uint16_t arc = game_firing_arcs::ALL) {
            if (!std::isfinite(rangeNm) || rangeNm <= 0.0) return;
            // A circle on the globe is one on the map, a little larger away from the middle, and not quite around its own.
            const auto [middle, r] = circleOnScreen(place, rangeNm);
            const QPointF shift = pos - on.screen(place), around = middle + shift; // Where missiles are spread apart.
            p.setPen(pen);
            if ((arc & game_firing_arcs::ALL) == game_firing_arcs::ALL) p.drawEllipse(around, r, r);
            else { // GR-036: only where the weapon can point, closed by faint lines.
                const auto open = [&](int sector) { return (arc >> ((sector + 12) % 12) & 1) != 0; };
                QColor edge = pen.color();
                edge.setAlpha(edge.alpha() / 2);
                for (int from = 0; from < 12; ++from) {
                    if (!open(from) || open(from - 1)) continue;
                    int count = 1;
                    while (open(from + count)) ++count;
                    const double start = t.heading_deg + turned + from * 30.0, end = start + count * 30.0; // Compass.
                    p.setPen(pen);
                    p.drawArc(QRectF(around.x() - r, around.y() - r, 2.0 * r, 2.0 * r), qRound((90.0 - end) * 16.0), count * 30 * 16);
                    p.setPen(QPen(edge, 1.0, Qt::DotLine));
                    for (const double side : {start, end})
                        p.drawLine(pos, around + QPointF(std::sin(side * Pi / 180.0) * r, -std::cos(side * Pi / 180.0) * r));
                }
            }

            const QString label = QString::fromStdString(map_range_ring_label(category.c_str(), rangeNm));
            const QSizeF size(metrics.horizontalAdvance(label) + 8, metrics.height() + 4);
            // Try several edges of the actual ring instead of placing every
            // annotation at the same bearing. Keep labels on screen and
            // avoid overlap with the unit's other ring annotations.
            for (double deg : {-90.0, -135.0, 135.0, 90.0, -45.0, 45.0, 180.0, 0.0,
                               -65.0, 65.0, -25.0, 25.0, 115.0, -115.0, 155.0, -155.0}) {
                if (!game_firing_arcs::covers(arc, deg + 90.0 - turned - t.heading_deg)) continue;
                const double angle = deg * Pi / 180.0;
                const QPointF anchor = around + QPointF(std::cos(angle) * r, std::sin(angle) * r);
                const QRectF bounds(anchor - QPointF(size.width() / 2, size.height() / 2), size);
                if (!labelViewport.contains(bounds) || overviewRect().intersects(bounds) ||
                    bounds.intersects(QRectF(pos.x() - 18, pos.y() - 18, 36, 36)) ||
                    std::any_of(annotations.begin(), annotations.end(),
                        [&](const RingAnnotation& used) { return used.bounds.adjusted(-3, -3, 3, 3).intersects(bounds); }))
                    continue;
                QColor labelColor = pen.color().lighter(115);
                labelColor.setAlpha(255);
                annotations.push_back({bounds, label, labelColor});
                labelObstacles_.push_back({bounds.x(), bounds.y(), bounds.width(), bounds.height()});
                break;
            }
        };
        const MapInks colors = inks();
        const auto ringInk = [](QColor ink, int alpha) { ink.setAlpha(alpha); return ink; };
        for (const auto& ring : rings) {
            // God mode: the catalogue range beside the current one.
            if (ringOptions.theoretical && std::abs(ring.nominal_nm - ring.radius_nm) > 0.05 &&
                ring_intersects_viewport(pos.x(), pos.y(), ring.nominal_nm * pixelsPerNm, 0, 0, width(), height()))
                drawRing(ring.nominal_nm, ring.label + " theoretical", QPen(QColor(190, 170, 255, 150), 1.0, Qt::DotLine));
            if (!range_ring_should_draw(ring)) continue;
            if (!ring_intersects_viewport(pos.x(), pos.y(), ring.radius_nm * pixelsPerNm,
                                          0, 0, width(), height())) continue;
            const bool inactive = ring.state == RangeRingState::Inactive;
            switch (ring.kind) {
                case RangeRingKind::Radar:
                    drawRing(ring.radius_nm, ring.label, QPen(ringInk(colors.ringRadar, 165), 1.2, Qt::DashLine)); break;
                case RangeRingKind::Sonar:
                    drawRing(ring.radius_nm, ring.label, QPen(ringInk(colors.ringSonar, inactive ? 75 : 170), 1.2, ring.listening ? Qt::DotLine : inactive ? Qt::DashLine : Qt::SolidLine)); break;
                case RangeRingKind::Gun:
                    drawRing(ring.radius_nm, ring.label, QPen(ringInk(colors.ringGun, inactive ? 95 : 200), 1.2, inactive ? Qt::DashLine : Qt::DashDotLine), ring.arc); break;
                case RangeRingKind::WeaponLimit:
                    drawRing(ring.radius_nm, ring.label, QPen(ringInk(colors.ringWeapon, inactive ? 95 : 200), 1.3, inactive ? Qt::DashLine : Qt::SolidLine), ring.arc); break;
            }
        }
        // Paint labels without a background so map features remain visible.
        for (const auto& annotation : annotations) {
            p.save();
            // A dark edge separates the text from the ring it sits on.
            p.setPen(inks().edge);
            for (const QPointF& offset : {QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1),
                                          QPointF(-2, 0), QPointF(2, 0)})
                p.drawText(annotation.bounds.translated(offset), Qt::AlignCenter, annotation.text);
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
    const bool otherBearing = has_non_esm_bearing(t);
    if (showLobs && (t.esm_bearing_count > 0 || otherBearing)) {
        const double lobNm = bearing_line_nm(t);
        const bool firstLive = !historical &&
            (otherBearing ? t.solution_age_sec <= 30.0f : t.esm_live_bearing_count >= 1);
        auto drawBearing = [&](double x, double y, double degrees, double errorDeg, bool live) {
            const QPointF origin = worldToScreen(x, y);
            const auto wayTo = [&](double course) { return on.way({x, y}, geo::ahead(geo::Place{x, y}, course, lobNm)); };
            const QPointF end = wayTo(degrees).back();
            p.setPen(QPen(geometryColor(live ? 1.0 : 0.55), live ? 1.8 : 1.3, Qt::SolidLine));
            p.drawPolyline(wayTo(degrees));
            // Angular uncertainty reported for this bearing (GR-020), distinct
            // from the center line and the positional uncertainty area.
            if (show_bearing_error_boundaries(t, contactDisplayOptions_))
            for (double sign : {-1.0, 1.0}) {
                const QPolygonF edge = wayTo(degrees + sign * (errorDeg > 0.0 ? errorDeg : 1.0));
                p.setPen(QPen(geometryColor(live ? 0.55 : 0.30), 1.0, Qt::DotLine));
                p.drawPolyline(edge);
            }
            return bearingAnchor(origin, end);
        };
        // A remaining live first LOB may coexist with a retained passive fix.
        const QPointF labelPos = drawBearing(firstBearing.x, firstBearing.y,
            firstBearing.degrees, otherBearing ? 0.0 : t.esm_bearing_error_deg, firstLive);
        if (t.esm_bearing_count >= 2)
            drawBearing(secondBearing.x, secondBearing.y,
                secondBearing.degrees, t.esm_bearing2_error_deg, !historical && t.esm_live_bearing_count >= 2);
        if (bearingOnly) {
            // GR-005: the icon says what and in which direction, not how far. Its line
            // runs on through it, and it has no area or course line, so it does not pass for a position.
            const QPointF from = worldToScreen(firstBearing.x, firstBearing.y);
            const QPointF along = labelPos - from;
            const auto there = geo::ahead(geo::Place{firstBearing.x, firstBearing.y}, firstBearing.degrees, lobNm);
            const QPointF end = worldToScreen(there.lon, there.lat), line = end - from;
            if (std::hypot(along.x(), along.y()) > std::hypot(line.x(), line.y())) { // Zoomed out: a short line still reaches it.
                p.setPen(QPen(geometryColor(firstLive ? 1.0 : 0.55), firstLive ? 1.8 : 1.3));
                p.drawLine(end, labelPos);
            }
            p.setPen(QPen(color, 2.0));
            p.setBrush(Qt::NoBrush);
            drawSymbol(labelPos);
            if (selected) drawBrackets(labelPos);
            QStringList lines{QString::fromStdString(fullLabel ? map_contact_name(t)
                                                               : map_contact_short_name(t))};
            if (fullLabel) lines << QString("BRG %1°   RNG ---").arg(t.bearing_deg, 0, 'f', 0);
            addLabel(labelPos, radius + 2.0, lines, color);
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
        // GR-083: long and thin where bearings cross, wide across the line of sight for a radar.
        p.rotate(t.uncertainty_axis_deg + turned - 90.0);
        const double major = areaRadius, minor = std::clamp(t.uncertainty_minor_nm * pixelsPerNm, 5.0, major);
        p.drawEllipse(QRectF(-major, -minor, major * 2, minor * 2));
        p.restore();
    }
    p.setPen(QPen(color, 2.0));
    p.setBrush(Qt::NoBrush);

    drawSymbol(pos);

    // Do not draw a false north-pointing vector when a hostile contact has
    // position but no measured course/speed solution yet (encoded as 0 kt).
    if (show_course_vector(t, contactDisplayOptions_)) {
        const double radians = (t.heading_deg + turned) * Pi / 180.0;
        const double vectorLength = radius + 6.0 + t.speed_kts * 0.4; // From the edge, clear of the letters inside.
        const QPointF along(std::sin(radians), -std::cos(radians));
        p.drawLine(pos + along * radius, pos + along * vectorLength);
        // Labels keep clear of the visible part of the line.
        for (double d = radius + 3.0; d < vectorLength; d += 6.0) {
            const QPointF at = pos + along * d;
            labelObstacles_.push_back({at.x() - 3.0, at.y() - 3.0, 6.0, 6.0});
        }
    }
    p.setPen(color);
    // Only the primary positional solution controls the map label.
    const QString nameLine = (debugView_ ? QString("[%1 #%2] ").arg(QString::fromLatin1(player_side_name(t.side))).arg(static_cast<qulonglong>(t.id)) : QString{}) +
        (t.is_missile && fullLabel ? QString("#%1 ").arg(static_cast<qulonglong>(t.id)) : QString{}) +
        (fullLabel ? QString::fromStdString(map_contact_name(t)) +
                     QString::fromLatin1(map_track_quality_suffix(t, historical))
                   : QString::fromStdString(map_contact_short_name(t)));
    const QString detailLine = t.is_missile
        ? QString("%1T  %2 kt").arg(t.heading_deg, 3, 'f', 0).arg(t.speed_kts, 0, 'f', 0)
        : bearingOnly
        ? (t.esm_live_bearing_count > 0
            ? QString("LOB %1°  Range UNKNOWN").arg(t.bearing_deg, 0, 'f', 0)
            : QString("Last LOB %1°  NO EMISSION").arg(t.bearing_deg, 0, 'f', 0))
        : passiveFix
            ? QString("%1 ±%2/%3 nm")
                .arg(QString::fromLatin1(passive_fix_display_label(t)))
                .arg(t.uncertainty_major_nm, 0, 'f', 2)
                .arg(t.uncertainty_minor_nm, 0, 'f', 2)
            : (t.motion_known
                ? QString("%1T  %2 kt").arg(t.heading_deg, 3, 'f', 0).arg(t.speed_kts, 0, 'f', 0)
                : QString("CRS ---   SPD ---"));
    // Height or depth is always there, so that it can be read at a glance.
    const QString level = QString::fromStdString(map_level_text(t));
    QStringList lines{nameLine};
    if (fullLabel) lines << (level.isEmpty() ? detailLine : detailLine + "  " + level);
    else if (!level.isEmpty()) lines << level;
    addLabel(pos, radius, lines, color);
    p.restore();
}

// GR-110: own sonobuoys, small, with an aerial. Filled: it hears something. Faint: no aircraft receives it. A second ring: it pings.
void TacticalPlotWidget::drawBuoys(QPainter& p) {
    if (snapshot_.buoys.empty()) return;
    TrackState own{};
    own.solution = ContactSolution::Exact; own.affiliation = ContactAffiliation::Friendly;
    const QColor color = trackColor(own);
    p.save();
    for (const auto& buoy : snapshot_.buoys) {
        const QPointF at = worldToScreen(buoy.lon, buoy.lat);
        if (!rect().adjusted(-10, -10, 10, 10).contains(at.toPoint())) continue;
        QColor ink = color;
        if (!buoy.received) ink.setAlpha(110);
        p.setPen(QPen(ink, 1.4));
        p.setBrush(buoy.contact && buoy.received ? QBrush(ink) : Qt::NoBrush);
        p.drawEllipse(at, 3.5, 3.5);
        p.drawLine(at + QPointF(0, -3.5), at + QPointF(0, -9.0));
        p.setBrush(Qt::NoBrush);
        if (buoy.kind == BuoyKind::Active) p.drawEllipse(at, 6.0, 6.0);
    }
    p.restore();
}

// GR-113: own minefields: the box, shaded, with the type and what is left of it. Dashed until all of them are armed.
void TacticalPlotWidget::drawMines(QPainter& p) {
    if (snapshot_.mines.empty()) return;
    TrackState own{};
    own.solution = ContactSolution::Exact; own.affiliation = ContactAffiliation::Friendly;
    const QColor color = trackColor(own);
    p.save();
    for (const auto& field : snapshot_.mines) {
        const geo::Place from{field.from_lon, field.from_lat}, to{field.to_lon, field.to_lat};
        const double course = geo::distance(from, to) > 0.0 ? geo::bearing(from, to) : 90.0, half = field.depth_nm / 2.0;
        QPolygonF box;
        for (const auto& [end, side] : {std::pair{from, -90.0}, std::pair{to, -90.0}, std::pair{to, 90.0}, std::pair{from, 90.0}}) {
            const auto corner = geo::ahead(end, course + side, half);
            box << worldToScreen(corner.lon, corner.lat);
        }
        const QRectF around = box.boundingRect();
        if (!QRectF(rect()).adjusted(-60, -60, 60, 60).intersects(around.adjusted(-1, -1, 1, 1))) continue;
        if (field.kind != MineMarkKind::Field) { // GR-127: a place to keep out of, hatched, or a lane: its two sides, solid once it is safe.
            TrackState hostile = own; hostile.solution = ContactSolution::RadarTrack; hostile.affiliation = ContactAffiliation::Hostile; hostile.platform_identified = hostile.classified = 1;
            const bool danger = field.kind == MineMarkKind::Danger;
            const QColor ink = danger ? trackColor(hostile) : color;
            p.setPen(QPen(ink, 1.3, danger || !field.open ? Qt::DashLine : Qt::SolidLine));
            p.setBrush(danger ? QBrush(ink, Qt::BDiagPattern) : Qt::NoBrush);
            if (danger) p.drawPolygon(box);
            else { p.drawLine(box[0], box[1]); p.drawLine(box[3], box[2]); }
            if (std::max(around.width(), around.height()) < 24.0 || (!danger && !field.begins)) continue;
            const QString name = QString::fromUtf8(field.name);
            p.drawText(QPointF(around.right() + 5.0, around.center().y() + 4.0), danger ? name : name.startsWith("Passage") ? name : name + (field.passes ? QString(": swept %1×").arg(field.passes) : QString()) + (field.open ? "" : ", not safe yet"));
            continue;
        }
        QColor shade = color;
        shade.setAlpha(field.left && field.on ? 45 : 15);
        p.setBrush(QBrush(shade));
        p.setPen(QPen(color, 1.3, field.armed ? Qt::SolidLine : Qt::DashLine));
        p.drawPolygon(box);
        if (std::max(around.width(), around.height()) < 24.0) continue; // Too small on the map for words.
        p.setPen(color);
        p.drawText(QPointF(around.right() + 5.0, around.center().y() + 4.0), QString("%1: %2 of %3 mines").arg(QString::fromUtf8(field.name)).arg(field.left).arg(field.laid) + (field.controlled ? field.on ? ", switched on" : ", switched off" : ""));
    }
    p.restore();
}

// GR-079: the place where a ship went down, or a base that is destroyed.
void TacticalPlotWidget::drawSunk(QPainter& p, const SunkMarker& marker) {
    const QPointF pos = worldToScreen(marker.lon, marker.lat);
    if (!rect().adjusted(-40, -40, 40, 40).contains(pos.toPoint())) return;
    TrackState was{};
    was.id = marker.id; was.affiliation = marker.affiliation; was.platform_domain = marker.domain;
    was.solution = marker.affiliation == ContactAffiliation::Friendly ? ContactSolution::Exact : ContactSolution::RadarTrack;
    const QColor color = trackColor(was);
    constexpr double radius = 14.0; // A little smaller than what is still afloat.
    if (symbolFill_ == SymbolFill::Classic) classic_symbols::draw(p, pos, color, marker.domain, marker.symbol, false, false, 0.0);
    else draw2525ContactSymbol(p, pos, radius, symbolFill_ == SymbolFill::Line || !inks().light ? color : fill2525(marker.affiliation, color.alpha()), marker.affiliation, marker.domain, marker.symbol, symbolFill_ == SymbolFill::Line);
    draw2525Destroyed(p, pos, radius, color);
    if (!rect().contains(pos.toPoint())) return;
    LabelRequest request;
    request.id = marker.id; request.x = pos.x(); request.y = pos.y(); request.radius = radius;
    labels_.push_back({request, {QString::fromUtf8(marker.label) + (marker.domain == PlatformDomain::Land ? " (destroyed)" : " (sunk)")}, color, false, false});
}

void TacticalPlotWidget::drawLabels(QPainter& p) {
    // A salvo flying together gets one counted label instead of a stack.
    std::vector<MapLabel> labels;
    std::vector<int> counts;
    for (auto& label : labels_) {
        size_t same = labels.size();
        if (label.missile)
            for (size_t i = 0; i < labels.size(); ++i)
                if (labels[i].missile && labels[i].lines.first() == label.lines.first() && labels[i].color == label.color &&
                    std::hypot(labels[i].request.x - label.request.x, labels[i].request.y - label.request.y) < 40.0) {
                    same = i;
                    break;
                }
        if (same < labels.size()) {
            ++counts[same];
            if (labels[same].lines != label.lines) labels[same].lines.resize(1); // Not all at the same height.
            continue;
        }
        labels.push_back(std::move(label));
        counts.push_back(1);
    }
    labels_.clear();

    p.save();
    const QFont plain = p.font();
    QFont bold = plain;
    bold.setBold(true);
    std::vector<LabelRequest> requests;
    for (size_t i = 0; i < labels.size(); ++i) {
        auto& label = labels[i];
        if (counts[i] > 1) label.lines[0] += QString(" ×%1").arg(counts[i]);
        const QFontMetricsF metrics(label.bold ? bold : plain);
        for (const QString& line : label.lines)
            label.request.w = std::max(label.request.w, metrics.horizontalAdvance(line));
        label.request.h = metrics.height() * label.lines.size();
        requests.push_back(label.request);
    }
    const LabelBox view{4.0, 4.0, width() - 8.0, height() - 8.0};
    for (const auto& placed : labelLayout_.place(requests, labelObstacles_, view)) {
        const auto& label = labels[placed.request];
        const QFontMetricsF metrics(label.bold ? bold : plain);
        const LabelBox& box = placed.box;
        if (placed.leader) {
            const QPointF from(label.request.x, label.request.y);
            const QPointF to(std::clamp(from.x(), box.x, box.x + box.w), std::clamp(from.y(), box.y, box.y + box.h));
            const double length = std::hypot(to.x() - from.x(), to.y() - from.y());
            if (length > label.request.radius + 4.0) {
                QColor line = label.color;
                line.setAlphaF(line.alphaF() * 0.6);
                p.setPen(QPen(line, 1.0));
                p.drawLine(from + (to - from) * ((label.request.radius + 1.0) / length), to);
            }
        }
        p.setFont(label.bold ? bold : plain);
        // Dark edge keeps the text readable over land, rings and light charts.
        QColor edge = inks().edge;
        edge.setAlphaF(edge.alphaF() * label.color.alphaF());
        double y = box.y + metrics.ascent();
        for (const QString& line : label.lines) {
            p.setPen(edge);
            for (const QPointF& offset : {QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1)})
                p.drawText(QPointF(box.x, y) + offset, line);
            p.setPen(label.color);
            p.drawText(QPointF(box.x, y), line);
            y += metrics.height();
        }
    }
    p.restore();
}

// Own units that can be under way together.
static bool can_join_group(const TrackState& t) {
    return t.solution == ContactSolution::Exact && !t.is_missile && !t.is_base && !t.abandoned;
}

uint64_t TacticalPlotWidget::hitTest(const QPointF& point) const {
    double best = 18.0 * 18.0;
    uint64_t found = 0;
    auto consider = [&](const TrackState& t, uint64_t id, bool historical) {
        QPointF anchor;
        if (t.solution == ContactSolution::BearingOnly) {
            if (!show_esm_geometry(t, contactDisplayOptions_) ||
                (t.esm_bearing_count == 0 && !has_non_esm_bearing(t))) return;
            const auto bearing = historical ? DisplayBearingMotion::raw(t, 0)
                : bearingMotion_.position(t, 0, renderClock_.elapsed());
            const auto there = geo::ahead(geo::Place{bearing.x, bearing.y}, bearing.degrees, bearing_line_nm(t));
            const QPointF origin = worldToScreen(bearing.x, bearing.y);
            const QPointF end = worldToScreen(there.lon, there.lat);
            anchor = bearingAnchor(origin, end);
        } else {
            const auto displayed = historical ? DisplayMotion::Point{t.lon, t.lat}
                : displayMotion_.position(t, renderClock_.elapsed());
            anchor = worldToScreen(displayed.x, displayed.y);
            if (t.is_missile && !historical) {
                const SnapshotPacket& source = debugView_ && haveDebugTruth_ ? debugTruth_ : snapshot_;
                size_t peers = 0, index = 0;
                for (size_t i = 0; i < source.track_count; ++i) {
                    const auto& other = source.tracks[i];
                    if (!other.is_missile || other.lon != t.lon || other.lat != t.lat) continue;
                    if (other.id < t.id) ++index;
                    ++peers;
                }
                if (peers > 1) {
                    const double angle = (2.0 * Pi * static_cast<double>(index)) / static_cast<double>(peers);
                    const double spread = 10.0 + 2.0 * static_cast<double>(peers - 2);
                    anchor += QPointF(std::cos(angle) * spread, std::sin(angle) * spread);
                }
            }
        }
        const QPointF d = anchor - point;
        const double distance = d.x() * d.x() + d.y() * d.y();
        if (distance < best) { best = distance; found = id; }
    };
    for (size_t i = 0; i < snapshot_.track_count; ++i)
        consider(snapshot_.tracks[i], snapshot_.tracks[i].id, false);
    for (const auto& [id, record] : history_.records) {
        if (show_historical_contact(record.current, contactDisplayOptions_)) consider(record.track, id, true);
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
        if (debugView_) { e->accept(); return; }
        cursor_ = e->position();
        if (overviewRect().contains(e->position())) {
            const QPointF offset = e->position() - overviewRect().center();
            if (overviewPixelsPerNm_ > 0.0)
                centerOnFlat(overviewCenterNm_ + QPointF(offset.x(), -offset.y()) / overviewPixelsPerNm_);
            e->accept();
            return;
        }
        if (tool_ == MapTool::PlotCourse) {
            const uint64_t onto = hitTest(e->position());
            const auto position = onto && onto != controlledId_ ? trackPosition(onto) : std::nullopt;
            const QPointF world = position ? *position : screenToWorld(e->position());
            if (draft_) game_route::insert(*draft_, draft_->count, world.x(), world.y());
            if (!draft_ || draft_->count == MAX_ROUTE_POINTS) setTool(MapTool::Select);
            update();
            e->accept();
            return;
        }
        if (tool_ == MapTool::PlotPath) {
            if (weaponPlot_ && hitTest(e->position()) != weaponPlot_->target) {
                const QPointF world = screenToWorld(e->position());
                weaponPath_.lon[weaponPath_.count] = static_cast<float>(world.x());
                weaponPath_.lat[weaponPath_.count++] = static_cast<float>(world.y());
                if (weaponPath_.count < std::min<int>(weaponPlot_->points, MAX_WEAPON_POINTS)) { update(); e->accept(); return; }
            }
            setTool(MapTool::Select); // The target is the end of it, and so is the last point it can take.
            e->accept();
            return;
        }
        if (tool_ == MapTool::PickPoint) {
            const QPointF world = screenToWorld(e->position());
            setTool(MapTool::Select);
            emit pointPicked(world.x(), world.y());
            e->accept();
            return;
        }
        if (tool_ == MapTool::Measure) {
            // Snap to a unit so the measurement follows it as it moves.
            const uint64_t onto = hitTest(e->position());
            const auto position = onto ? trackPosition(onto) : std::nullopt;
            const Anchor anchor{position ? *position : screenToWorld(e->position()), position ? onto : 0};
            if (!measureFrom_) measureFrom_ = anchor;
            else { measureTo_ = anchor; setTool(MapTool::Select); }
            update();
            e->accept();
            return;
        }
        const bool adding = e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
        if (!editing_ && (adding || tool_ == MapTool::SelectBox)) {
            leftPressPosition_ = e->position();
            boxAdds_ = e->modifiers() & Qt::ControlModifier;
            leftDrag_ = LeftDrag::MayBox;
            e->accept();
            return;
        }
        if (const RouteHit hit = routeHit(e->position()); hit.point >= 0 || hit.leg >= 0) {
            bent_ = game_route::from_track(*commandedUnit());
            bentInsert_ = hit.point < 0;
            bentPoint_ = static_cast<size_t>(bentInsert_ ? hit.leg : hit.point);
            leftPressPosition_ = e->position();
            leftDrag_ = LeftDrag::MayBend;
            e->accept();
            return;
        }
        const uint64_t id = hitTest(e->position());
        if (id) {
            selectedId_ = id;
            emit contactSelected(id); // Takes command of an own ship.
            update();
        }
        leftPressPosition_ = lastMousePosition_ = e->position();
        leftDrag_ = !id ? LeftDrag::MayPan : id == controlledId_ ? LeftDrag::MayPlot : LeftDrag::None;
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

void TacticalPlotWidget::mouseMoveEvent(QMouseEvent* e) {
    cursor_ = e->position();
    pointerInside_ = true;
    const bool far = (e->position() - leftPressPosition_).manhattanLength() > DragThresholdPx;
    if (leftDrag_ == LeftDrag::MayPlot && far) {
        leftDrag_ = LeftDrag::Plotting;
        setCursor(Qt::CrossCursor);
    } else if (leftDrag_ == LeftDrag::MayPan && far) {
        leftDrag_ = LeftDrag::Panning;
        setFollowedId(0);
        setCursor(Qt::ClosedHandCursor);
    }
    if (leftDrag_ == LeftDrag::MayBox && far) {
        leftDrag_ = LeftDrag::Boxing;
        setCursor(Qt::CrossCursor);
    }
    if (leftDrag_ == LeftDrag::Boxing) {
        update();
        e->accept();
        return;
    }
    if (leftDrag_ == LeftDrag::MayBend && far) {
        const QPointF world = screenToWorld(leftPressPosition_);
        if (bentInsert_ && !game_route::insert(bent_, bentPoint_, world.x(), world.y())) leftDrag_ = LeftDrag::None; // Full.
        else { leftDrag_ = LeftDrag::Bending; setCursor(Qt::SizeAllCursor); }
    }
    if (leftDrag_ == LeftDrag::Bending) {
        const QPointF world = screenToWorld(e->position());
        bent_.lon[bentPoint_] = static_cast<float>(world.x());
        bent_.lat[bentPoint_] = static_cast<float>(world.y());
        update();
        e->accept();
        return;
    }
    if (leftDrag_ == LeftDrag::Panning) {
        panByPixels(e->position() - lastMousePosition_);
        lastMousePosition_ = e->position();
        e->accept();
        return;
    }
    if (leftDrag_ == LeftDrag::None && !panning_) updatePointer();
    if (panning_) {
        if ((e->position() - rightPressPosition_).manhattanLength() > 4.0) rightDragged_ = true;
        if (rightDragged_) setFollowedId(0);
        panByPixels(e->position() - lastMousePosition_);
        lastMousePosition_ = e->position();
        e->accept();
        return;
    }

    // Vector isobaths are presentation-only; no raster depth sampling is performed.
    QWidget::mouseMoveEvent(e);
}

// Zoomed out as far as it goes, the quarter of the globe on each side of the middle fits in the window.
double TacticalPlotWidget::minPixelsPerNm() const { return std::clamp(std::min(width(), height()) / (2.0 * MapProjection::ACROSS), 0.02, 2.5); }

// The middle of the view stays on that half of the globe; the map gets too large beyond it.
void TacticalPlotWidget::stayOnWorld() {
    if (const double away = std::hypot(panNm_.x(), panNm_.y()); away > MapProjection::ACROSS) panNm_ *= MapProjection::ACROSS / away;
}

void TacticalPlotWidget::panByPixels(const QPointF& delta) {
    panNm_.rx() -= delta.x() / pixelsPerNm_;
    panNm_.ry() += delta.y() / pixelsPerNm_;
    stayOnWorld();
    update();
}

// A hand over a unit shows that it can be clicked.
void TacticalPlotWidget::updatePointer() {
    if (tool_ != MapTool::Select) return;
    const RouteHit route = overviewRect().contains(cursor_) ? RouteHit{} : routeHit(cursor_);
    if (route.point >= 0) setCursor(Qt::SizeAllCursor);
    else if (route.leg >= 0) setCursor(Qt::CrossCursor);
    else if (!debugView_ && !overviewRect().contains(cursor_) && hitTest(cursor_)) setCursor(Qt::PointingHandCursor);
    else unsetCursor();
}

void TacticalPlotWidget::leaveEvent(QEvent* e) {
    pointerInside_ = false;
    if (tool_ == MapTool::Select && leftDrag_ == LeftDrag::None && !panning_) unsetCursor();
    QWidget::leaveEvent(e);
}

bool TacticalPlotWidget::cancelDrag() {
    if (leftDrag_ != LeftDrag::Plotting && leftDrag_ != LeftDrag::Bending && leftDrag_ != LeftDrag::Boxing) return false;
    leftDrag_ = LeftDrag::None;
    updatePointer();
    update();
    return true;
}

void TacticalPlotWidget::startRoute(const RoutePacket& base) {
    if (!controlledId_ || debugView_) return;
    if (tool_ == MapTool::PlotCourse) setTool(MapTool::Select);
    draft_ = base;
    draft_->controlled_id = static_cast<uint32_t>(controlledId_);
    draft_->edit = base.count ? 1 : 0;
    draftKept_ = base.count;
    setTool(MapTool::PlotCourse);
}

void TacticalPlotWidget::plotWeaponPath(const WeaponPlot& plot) {
    if (debugView_ || plot.points <= 0) return;
    if (tool_ != MapTool::Select) setTool(MapTool::Select);
    weaponPlot_ = plot;
    weaponPath_ = {};
    setTool(MapTool::PlotPath);
}
void TacticalPlotWidget::showWeaponPath(const WeaponPlot& plot, const WeaponPath& path) {
    if (tool_ == MapTool::PlotPath) return;
    weaponPlot_ = plot;
    weaponPath_ = path;
    update();
}
void TacticalPlotWidget::hideWeaponPath() {
    weaponPlot_.reset(); // First: leaving the tool then gives no path.
    weaponPath_ = {};
    if (tool_ == MapTool::PlotPath) setTool(MapTool::Select);
    update();
}

void TacticalPlotWidget::undoRoutePoint() {
    if (tool_ == MapTool::PlotPath && weaponPath_.count > 0) --weaponPath_.count;
    if (draft_ && draft_->count > draftKept_) game_route::erase(*draft_, draft_->count - 1u);
    update();
}

const TrackState* TacticalPlotWidget::commandedUnit() const {
    const TrackState* unit = staff::track_with_id(snapshot_, controlledId_);
    return unit && unit->solution == ContactSolution::Exact && !debugView_ ? unit : nullptr;
}

TacticalPlotWidget::RouteHit TacticalPlotWidget::routeHit(const QPointF& at) const {
    const TrackState* unit = tool_ == MapTool::Select ? commandedUnit() : nullptr;
    const auto start = unit && unit->route_count ? trackPosition(*unit) : std::nullopt;
    if (!start) return {};
    const auto away = [&](const QPointF& point) { return std::hypot(point.x() - at.x(), point.y() - at.y()); };
    std::vector<QPointF> points;
    for (size_t i = 0; i < unit->route_count; ++i) points.push_back(worldToScreen(unit->route_lon[i], unit->route_lat[i]));
    RouteHit hit;
    double best = 9.0;
    for (size_t i = 0; i < points.size(); ++i)
        if (away(points[i]) < best) { best = away(points[i]); hit.point = static_cast<int>(i); }
    if (const uint64_t under = hitTest(at)) { // The nearer of a unit and a point.
        const auto position = trackPosition(under);
        if (hit.point < 0 || !position ||
            away(worldToScreen(position->x(), position->y())) <= best) return {};
    }
    if (hit.point >= 0) return hit;
    QPointF from = worldToScreen(start->x(), start->y());
    if (unit->route_loop) points.push_back(points.front());
    best = 5.0;
    for (size_t i = 0; i < points.size(); ++i) {
        const QPointF leg = points[i] - from;
        const double square = QPointF::dotProduct(leg, leg);
        const double along = square > 0.0 ? std::clamp(QPointF::dotProduct(at - from, leg) / square, 0.0, 1.0) : 0.0;
        if (away(from + leg * along) < best) { best = away(from + leg * along); hit.leg = static_cast<int>(i); }
        from = points[i];
    }
    return hit;
}

// Keys that belong to the route while it is drawn or pointed at, and to menus otherwise.
bool TacticalPlotWidget::event(QEvent* e) {
    if (e->type() == QEvent::ShortcutOverride) {
        const int key = static_cast<QKeyEvent*>(e)->key();
        if (((tool_ == MapTool::PlotCourse || tool_ == MapTool::PlotPath) && (key == Qt::Key_Backspace || key == Qt::Key_Return || key == Qt::Key_Enter)) ||
            (key == Qt::Key_Delete && pointerInside_ && routeHit(cursor_).point >= 0)) {
            e->accept();
            return true;
        }
    }
    return QWidget::event(e);
}

void TacticalPlotWidget::keyPressEvent(QKeyEvent* e) {
    const bool drawing = tool_ == MapTool::PlotCourse || tool_ == MapTool::PlotPath;
    if (drawing && e->key() == Qt::Key_Backspace) return undoRoutePoint();
    if (drawing && (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)) return setTool(MapTool::Select);
    if (e->key() == Qt::Key_Delete && pointerInside_)
        if (const int point = routeHit(cursor_).point; point >= 0) {
            RoutePacket route = game_route::from_track(*commandedUnit());
            route.edit = 1;
            game_route::erase(route, static_cast<size_t>(point));
            emit routePlotted(route);
            return;
        }
    QWidget::keyPressEvent(e);
}

void TacticalPlotWidget::mouseDoubleClickEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && (tool_ == MapTool::PlotCourse || tool_ == MapTool::PlotPath) && !overviewRect().contains(e->position())) {
        setTool(MapTool::Select); // The first of the two clicks has set the last point.
        e->accept();
        return;
    }
    if (e->button() != Qt::LeftButton || debugView_ || tool_ != MapTool::Select ||
        overviewRect().contains(e->position())) {
        mousePressEvent(e); // The second click of a tool or the overview counts as a click.
        return;
    }
    leftDrag_ = LeftDrag::None;
    if (const RouteHit hit = routeHit(e->position()); hit.point >= 0) emit waypointActivated(hit.point);
    else if (const uint64_t id = hitTest(e->position())) emit contactActivated(id);
    else centerOn(screenToWorld(e->position()));
    e->accept();
}

void TacticalPlotWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && leftDrag_ != LeftDrag::None) {
        const LeftDrag done = std::exchange(leftDrag_, LeftDrag::None);
        const bool plotted = done == LeftDrag::Plotting;
        cursor_ = e->position();
        updatePointer();
        update();
        if (done == LeftDrag::Boxing) {
            const QRectF box = QRectF(leftPressPosition_, e->position()).normalized();
            std::vector<uint64_t> inside;
            for (size_t i = 0; i < snapshot_.track_count; ++i) {
                const TrackState& t = snapshot_.tracks[i];
                if (!can_join_group(t)) continue;
                const auto at = displayMotion_.position(t, renderClock_.elapsed());
                if (box.contains(worldToScreen(at.x, at.y))) inside.push_back(t.id);
            }
            if (tool_ == MapTool::SelectBox) setTool(MapTool::Select);
            emit unitsBoxed(inside, boxAdds_);
        }
        if (done == LeftDrag::MayBox) {
            const uint64_t id = hitTest(e->position());
            if (tool_ == MapTool::SelectBox) setTool(MapTool::Select);
            if (id) emit unitToggled(id);
        }
        if (done == LeftDrag::Bending) {
            bent_.edit = 1;
            if (!game_route::can_repeat(bent_)) bent_.loop = 0;
            emit routePlotted(bent_);
        }
        // Letting go on the ship itself gives no order.
        if (plotted && (e->position() - leftPressPosition_).manhattanLength() > DragThresholdPx) {
            const uint64_t onto = editing_ ? 0 : hitTest(e->position());
            const auto position = onto && onto != controlledId_ ? trackPosition(onto) : std::nullopt;
            const QPointF world = position ? *position : screenToWorld(e->position());
            if (onto != controlledId_) emit coursePlotted(world.x(), world.y());
        }
        e->accept();
        return;
    }
    if (e->button() == Qt::RightButton && panning_) {
        panning_ = false;
        if (tool_ == MapTool::Select) unsetCursor(); else setCursor(Qt::CrossCursor);
        if (!rightDragged_ && tool_ != MapTool::Select) { // Right click ends a tool.
            clearMeasurement();
            setTool(MapTool::Select);
        } else if (!rightDragged_ && !debugView_ && !overviewRect().contains(e->position())) {
            const QPoint at = e->globalPosition().toPoint();
            if (const RouteHit hit = routeHit(e->position()); hit.point >= 0) emit waypointMenuRequested(hit.point, at);
            else emit contextMenuRequested(hitTest(e->position()), at);
        }
        e->accept();
        return;
    }
    QWidget::mouseReleaseEvent(e);
}

void TacticalPlotWidget::wheelEvent(QWheelEvent* e) {
    const double factor = e->angleDelta().y() > 0 ? 1.12 : 1.0 / 1.12;

    // Zoom around the mouse pointer so the detail under inspection stays put.
    const QPointF center = rect().center();
    const QPointF cursor = e->position();
    const double worldX = panNm_.x() + (cursor.x() - center.x()) / pixelsPerNm_;
    const double worldY = panNm_.y() - (cursor.y() - center.y()) / pixelsPerNm_;
    pixelsPerNm_ = std::clamp(pixelsPerNm_ * factor, minPixelsPerNm(), MaxPixelsPerNm);
    panNm_.setX(worldX - (cursor.x() - center.x()) / pixelsPerNm_);
    panNm_.setY(worldY + (cursor.y() - center.y()) / pixelsPerNm_);
    stayOnWorld();
    update();
    e->accept();
}

QPointF TacticalPlotWidget::screenToWorld(const QPointF& screen) const {
    const auto place = view().place(screen);
    return {place.lon, place.lat};
}

QPointF TacticalPlotWidget::worldFromGlobal(const QPoint& globalPosition) const {
    return screenToWorld(QPointF(mapFromGlobal(globalPosition)));
}

// Only a real position estimate counts. A bearing-only contact has none, and
// its placeholder must not be used as one.
std::optional<QPointF> TacticalPlotWidget::trackPosition(uint64_t id) const {
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        const auto& track = snapshot_.tracks[i];
        if (track.id == id) return trackPosition(track);
    }
    return std::nullopt;
}

std::optional<QPointF> TacticalPlotWidget::trackPosition(const TrackState& track) const {
    if (!is_positional_display_solution(track.solution)) return std::nullopt;
    const auto shown = displayMotion_.position(track, renderClock_.elapsed());
    return QPointF(shown.x, shown.y);
}

MapInks TacticalPlotWidget::inks() const {
    return theme::inks(QColor(QString::fromStdString(shownPalette_.depth_color(0.0, mapColorScheme_))));
}

QColor TacticalPlotWidget::trackColor(const TrackState& t) const {
    if (debugView_) return t.side == Side::Blue ? inks().friendly : t.side == Side::Red ? inks().hostile : inks().unknown;
    if (t.affiliation == ContactAffiliation::Friendly || (t.solution == ContactSolution::Exact && !editing_)) return inks().friendly;
    if (t.affiliation == ContactAffiliation::Hostile) return inks().hostile;
    if (t.affiliation == ContactAffiliation::Neutral) return inks().neutral;
    return inks().unknown;
}

void TacticalPlotWidget::setAreas(std::vector<MapArea> areas) {
    areas_ = std::move(areas);
    update();
}

bool TacticalPlotWidget::onLand(const QPointF& world) {
    geographicMap_.setOrigin(snapshot_.map_center_lat, snapshot_.map_center_lon);
    return geographicMap_.isLand(flat(world));
}

// The area a side has been sent to, and how far beyond it contacts are followed.
void TacticalPlotWidget::drawAreas(QPainter& p) {
    for (const auto& area : areas_) {
        const Strategy& s = area.strategy;
        if (!game_strategy::bounded(s) || !game_strategy::problem(s).empty()) continue;
        p.save();
        const geo::Place from = geo::place(s), onto{s.to_lon, s.to_lat};
        const double nm = s.style.shape == DoctrineShape::Line ? game_strategy::line_radius_nm(s) : s.radius_nm;
        const QPointF at = worldToScreen(s.lon, s.lat), to = worldToScreen(s.to_lon, s.to_lat);
        const QPolygonF way = wayOnScreen(from, onto);
        const auto [ring, radius] = circleOnScreen(from, nm);
        const auto [limitRing, limitRadius] = circleOnScreen(from, nm + s.pursuit_nm);
        QColor line = area.color, fill = area.color, faint = area.color;
        line.setAlpha(190); fill.setAlpha(22); faint.setAlpha(80);
        const QPen edge(line, 1.6), limit(faint, 1.0, Qt::DashLine);
        QPointF label = at;
        if (s.style.shape == DoctrineShape::Route) {
            const double wide = view().pixelsPerNmAt(geo::between(from, onto, 0.5));
            const auto band = [&](double width) {
                QPainterPath path;
                path.addPolygon(way);
                QPainterPathStroker stroker;
                stroker.setWidth(2.0 * width);
                stroker.setCapStyle(Qt::RoundCap);
                stroker.setCurveThreshold(0.01);
                return stroker.createStroke(path).simplified();
            };
            p.setPen(edge); p.setBrush(fill); p.drawPath(band(wide * nm));
            p.setPen(limit); p.setBrush(Qt::NoBrush); p.drawPath(band(wide * (nm + s.pursuit_nm)));
            p.setPen(QPen(line, 1.2, Qt::DashDotLine)); p.drawPolyline(way);
            label = way[way.size() / 2];
        } else if (s.style.shape == DoctrineShape::Line) {
            const double middle = geo::bearing(from, onto) + view().map.turned(from);
            const int start = static_cast<int>(std::lround((90.0 - middle - s.style.arc_deg) * 16.0));
            const int span = static_cast<int>(std::lround(s.style.arc_deg * 32.0));
            p.setPen(Qt::NoPen); p.setBrush(fill); p.drawPie(QRectF(ring.x() - radius, ring.y() - radius, 2 * radius, 2 * radius), start, span);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(line, 3.0)); p.drawArc(QRectF(ring.x() - radius, ring.y() - radius, 2 * radius, 2 * radius), start, span);
            p.setPen(limit); p.drawEllipse(limitRing, limitRadius, limitRadius);
            p.setPen(edge); p.drawRect(QRectF(at.x() - 4, at.y() - 4, 8, 8));
            label = (at + to) / 2.0;
        } else {
            p.setPen(edge); p.setBrush(fill); p.drawEllipse(ring, radius, radius);
            p.setPen(limit); p.setBrush(Qt::NoBrush); p.drawEllipse(limitRing, limitRadius, limitRadius);
            p.setPen(edge); p.drawLine(at - QPointF(5, 0), at + QPointF(5, 0)); p.drawLine(at - QPointF(0, 5), at + QPointF(0, 5));
        }
        const QFontMetricsF metrics(p.font());
        const QPointF corner = label + QPointF(-metrics.horizontalAdvance(area.label) / 2.0, metrics.height() + 6.0);
        p.setPen(inks().edge);
        for (const QPointF& offset : {QPointF(-1, 0), QPointF(1, 0), QPointF(0, -1), QPointF(0, 1)}) p.drawText(corner + offset, area.label);
        line.setAlpha(255);
        p.setPen(line);
        p.drawText(corner, area.label);
        p.restore();
    }
}

void TacticalPlotWidget::setTool(MapTool tool) {
    if (tool == MapTool::Measure) measureFrom_.reset(), measureTo_.reset();
    if (tool == MapTool::Select) {
        if (!measureTo_) measureFrom_.reset(); // Abandoned before its second point.
        unsetCursor();
    } else {
        setCursor(Qt::CrossCursor);
        cursor_ = mapFromGlobal(QCursor::pos());
    }
    const bool changed = tool_ != tool, plotted = changed && tool_ == MapTool::PlotPath && weaponPlot_;
    tool_ = tool;
    if (changed) emit toolChanged(tool);
    if (tool != MapTool::PlotCourse)
        if (const auto drawn = std::exchange(draft_, std::nullopt); drawn && drawn->count > draftKept_) emit routePlotted(*drawn);
    if (plotted) {
        const WeaponPath path = std::exchange(weaponPath_, {});
        weaponPlot_.reset();
        emit weaponPathPlotted(path);
    }
    update();
}

void TacticalPlotWidget::startMeasurement(const QPointF& world, uint64_t trackId) {
    setTool(MapTool::Measure);
    measureFrom_ = Anchor{world, trackId};
}

bool TacticalPlotWidget::clearMeasurement() {
    const bool had = measureFrom_.has_value();
    measureFrom_.reset();
    measureTo_.reset();
    update();
    return had;
}

void TacticalPlotWidget::centerOn(const QPointF& world) {
    centerOnFlat(flat(world));
}

void TacticalPlotWidget::centerOnFlat(const QPointF& nm) {
    setFollowedId(0);
    panNm_ = nm;
    stayOnWorld();
    update();
}

bool TacticalPlotWidget::centerOnTrack(uint64_t id) {
    const auto position = trackPosition(id);
    if (!position) return false;
    if (id != followedId_) centerOn(*position);
    return true;
}

void TacticalPlotWidget::ensureTrackVisible(uint64_t id) {
    const auto position = trackPosition(id);
    if (position && !rect().adjusted(40, 40, -40, -40).contains(worldToScreen(position->x(), position->y()).toPoint()))
        centerOn(*position);
}

void TacticalPlotWidget::setFollowedId(uint64_t id) {
    if (followedId_ == id) return;
    followedId_ = id;
    emit followChanged(id);
    update();
}

void TacticalPlotWidget::showAllUnits(double closest) {
    QRectF bounds;
    bool any = false;
    // Bases can be far behind the scene of action. They count only when there is nothing else.
    const auto base = [](const TrackState& t) { return t.is_base || t.platform_domain == PlatformDomain::Land; };
    const bool all = std::all_of(snapshot_.tracks.begin(), snapshot_.tracks.begin() + snapshot_.track_count, base);
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        const auto position = trackPosition(snapshot_.tracks[i]);
        if (!position || (!all && base(snapshot_.tracks[i]))) continue;
        const QRectF point(flat(*position), QSizeF(1e-6, 1e-6)); // united() ignores empty rectangles.
        bounds = any ? bounds.united(point) : point;
        any = true;
    }
    if (!any) return;
    centerOnFlat(bounds.center());
    // Leave room for symbols and labels at the edges.
    pixelsPerNm_ = std::clamp(std::min(std::max(100.0, width() - 220.0) / std::max(10.0, bounds.width()),
                                       std::max(100.0, height() - 160.0) / std::max(10.0, bounds.height())),
                              minPixelsPerNm(), std::min(closest, MaxPixelsPerNm));
}

void TacticalPlotWidget::zoomBy(double factor) {
    pixelsPerNm_ = std::clamp(pixelsPerNm_ * factor, minPixelsPerNm(), MaxPixelsPerNm);
    update();
}

void TacticalPlotWidget::panBy(double fractionX, double fractionY) {
    centerOnFlat(panNm_ + QPointF(fractionX * width(), fractionY * height()) / pixelsPerNm_);
}

void TacticalPlotWidget::drawToolLine(QPainter& p, const QPointF& from_, const QPointF& to_,
                                      const QString& label) const {
    const QPolygonF way = wayOnScreen({from_.x(), from_.y()}, {to_.x(), to_.y()});
    const QPointF to = way.back();
    p.setPen(QPen(inks().edge, 3.5));
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(way);
    p.setPen(QPen(inks().line, 1.5, Qt::DashLine));
    p.drawPolyline(way);
    const QFontMetricsF metrics(p.font());
    QRectF box(to + QPointF(14, -metrics.height() - 14),
               QSizeF(metrics.horizontalAdvance(label) + 12, metrics.height() + 6));
    // Keep the label readable when the pointer is near an edge.
    if (box.right() > width() - 4) box.moveRight(to.x() - 14);
    if (box.top() < 4) box.moveTop(to.y() + 14);
    drawToolText(p, box, label, inks().line);
}

// In a box of the map's own light or dark, whichever sets the letters off.
void TacticalPlotWidget::drawToolText(QPainter& p, const QRectF& box, const QString& text, const QColor& ink) const {
    QColor paper = inks().edge, frame = ink;
    paper.setAlpha(240);
    frame.setAlpha(150);
    p.save();
    p.setBrush(paper);
    p.setPen(QPen(frame, 1.0));
    p.drawRect(box);
    p.setPen(ink);
    p.drawText(box, Qt::AlignCenter, text);
    p.restore();
}

void TacticalPlotWidget::drawRoute(QPainter& p, const TrackState& unit, const RoutePacket& route) {
    const auto start = trackPosition(unit);
    if (!start || route.count == 0) return;
    const bool commanded = unit.id == controlledId_;
    QPolygonF line;
    line << worldToScreen(start->x(), start->y());
    for (size_t i = 0; i < route.count; ++i) line << worldToScreen(route.lon[i], route.lat[i]);
    const auto ways = view();
    QPolygonF drawn;
    geo::Place last{start->x(), start->y()};
    for (size_t i = 0; i < route.count + (route.loop ? 1u : 0u); ++i) {
        const geo::Place next{route.lon[i % route.count], route.lat[i % route.count]};
        drawn << ways.way(last, next);
        last = next;
    }
    QColor ink = inks().line;
    ink.setAlpha(commanded ? 220 : 90);
    p.setPen(QPen(ink, 1.3, Qt::DotLine));
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(drawn);
    p.setPen(QPen(ink, 1.3));
    const auto times = commanded ? staff::route_minutes(unit, start->x(), start->y(), route) : std::vector<double>{};
    for (size_t i = 0; i < route.count; ++i) {
        const QPointF at = line[static_cast<qsizetype>(i) + 1];
        const RouteOrders orders = route.orders[i];
        p.setPen(QPen(ink, 1.3));
        p.setBrush(game_route::any(orders) ? QBrush(ink) : QBrush(Qt::NoBrush)); // Filled: something happens there.
        p.drawEllipse(at, 4.0, 4.0);
        if (!commanded) continue;
        QStringList lines{QString::number(i + 1)};
        const bool pointed = pointerInside_ && std::hypot(at.x() - cursor_.x(), at.y() - cursor_.y()) < 9.0;
        if ((pointed || i + 1u == route.count) && times[i] >= 0.0 && !editing_)
            lines[0] += QString("   in %1 h %2 min").arg(static_cast<int>(times[i]) / 60).arg(static_cast<int>(times[i]) % 60, 2, 10, QChar('0'));
        if (i == 0 && unit.route_hold_min > 0.0f) lines[0] += QString("   %1 min left here").arg(std::ceil(unit.route_hold_min), 0, 'f', 0);
        if (game_route::any(orders)) lines << QString::fromStdString(game_route::describe(orders, unit.is_aircraft != 0));
        // Placed with the units' names, so that neither hides the other.
        labelObstacles_.push_back({at.x() - 4.0, at.y() - 4.0, 8.0, 8.0});
        if (!rect().contains(at.toPoint())) continue;
        LabelRequest request;
        request.id = (uint64_t{1} << 63) + i;
        request.x = at.x(); request.y = at.y();
        request.radius = 6.0;
        request.priority = 1;
        labels_.push_back({request, lines, inks().line, false, false});
    }
    p.setBrush(Qt::NoBrush);
}

void TacticalPlotWidget::drawRoutes(QPainter& p) {
    p.save();
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        const auto& unit = snapshot_.tracks[i];
        if (unit.solution != ContactSolution::Exact || unit.route_count == 0 || debugView_) continue;
        if (unit.id == controlledId_ && (draft_ || leftDrag_ == LeftDrag::Bending)) continue; // Shown as it will be.
        drawRoute(p, unit, game_route::from_track(unit));
    }
    if (const TrackState* unit = commandedUnit(); unit && (draft_ || leftDrag_ == LeftDrag::Bending)) drawRoute(p, *unit, draft_ ? *draft_ : bent_);
    p.restore();
}

// From the weapon's launcher over its waypoints to the target, or to the pointer first
// while it is drawn. In the warning color when the weapon could not do it.
void TacticalPlotWidget::drawWeaponPath(QPainter& p) {
    if (!weaponPlot_) return;
    const auto from = trackPosition(weaponPlot_->from), target = trackPosition(weaponPlot_->target);
    if (!from || !target) return;
    WeaponPath path = weaponPath_;
    const bool drawing = tool_ == MapTool::PlotPath;
    if (drawing && hitTest(cursor_) != weaponPlot_->target && path.count < MAX_WEAPON_POINTS) {
        const QPointF world = screenToWorld(cursor_);
        path.lon[path.count] = static_cast<float>(world.x()); path.lat[path.count++] = static_cast<float>(world.y());
    }
    const auto shape = game_weapon_path::measure(path, from->x(), from->y(), target->x(), target->y());
    const std::string problem = game_weapon_path::problem(path, shape, weaponPlot_->points, weaponPlot_->range_nm, weaponPlot_->sharpest_deg);
    const QColor ink = problem.empty() ? inks().line : inks().warning;
    QPolygonF line;
    line << worldToScreen(from->x(), from->y());
    for (size_t i = 0; i < path.count; ++i) line << worldToScreen(path.lon[i], path.lat[i]);
    line << worldToScreen(target->x(), target->y());
    QPolygonF drawn;
    geo::Place last{from->x(), from->y()};
    for (size_t i = 0; i <= path.count; ++i) {
        const geo::Place next = i < path.count ? geo::Place{path.lon[i], path.lat[i]} : geo::Place{target->x(), target->y()};
        drawn << wayOnScreen(last, next);
        last = next;
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(inks().edge, 3.5));
    p.drawPolyline(drawn);
    p.setPen(QPen(ink, 1.5, Qt::DashLine));
    p.drawPolyline(drawn);
    p.setPen(QPen(ink, 1.5));
    const QFontMetricsF metrics(p.font());
    const auto text = [&](const QPointF& at, const QString& words) {
        QRectF box(at + QPointF(12, 10), QSizeF(metrics.horizontalAdvance(words) + 12, metrics.height() + 4));
        if (box.right() > width() - 4) box.moveRight(at.x() - 12);
        drawToolText(p, box, words, ink);
    };
    for (int i = 0; i < weaponPath_.count; ++i) { p.drawEllipse(line[i + 1], 4.0, 4.0); text(line[i + 1], QString::number(i + 1)); }
    if (!drawing) return;
    QString words = QString("%1 nm to the target").arg(shape.length_nm, 0, 'f', 1);
    if (weaponPlot_->range_nm > 0.0) words += QString(", range %1").arg(weaponPlot_->range_nm, 0, 'f', 1);
    if (!problem.empty()) words = QString::fromStdString("It " + problem);
    text(cursor_, words);
}

void TacticalPlotWidget::drawTools(QPainter& p) {
    if (leftDrag_ == LeftDrag::Boxing) {
        p.save();
        QColor fill = inks().line;
        fill.setAlpha(28);
        p.setBrush(fill);
        p.setPen(QPen(inks().line, 1.2, Qt::DashLine));
        p.drawRect(QRectF(leftPressPosition_, cursor_).normalized());
        p.restore();
    }
    p.save();
    drawWeaponPath(p);
    const auto describe = [](const QPointF& from, const QPointF& to) {
        const auto line = staff::range_bearing(from.x(), from.y(), to.x(), to.y());
        return QString("%1°   %2 nm").arg(staff::orderable_course(line.bearing_deg), 5, 'f', 1, QChar('0'))
            .arg(line.range_nm, 0, 'f', 1);
    };
    if ((tool_ == MapTool::PlotCourse || leftDrag_ == LeftDrag::Plotting) && controlledId_) {
        auto from = trackPosition(controlledId_);
        const auto ship = from;
        const bool continued = draft_ && draft_->count;
        if (from && continued) from = QPointF(draft_->lon[draft_->count - 1], draft_->lat[draft_->count - 1]);
        if (from) {
            const uint64_t onto = editing_ ? 0 : hitTest(cursor_);
            const auto snapped = onto && onto != controlledId_ ? trackPosition(onto) : std::nullopt;
            const QPointF to = snapped ? *snapped : screenToWorld(cursor_);
            const bool moving = editing_ && leftDrag_ == LeftDrag::Plotting;
            QString label = moving ? "Move here" : describe(*from, to);
            for (size_t i = 0; i < snapshot_.track_count && !moving; ++i) {
                if (snapshot_.tracks[i].id != controlledId_) continue;
                double minutes = staff::travel_minutes(
                    staff::range_bearing(from->x(), from->y(), to.x(), to.y()).range_nm, snapshot_.tracks[i].speed_kts);
                if (continued) { // The whole way, at the speeds planned.
                    RoutePacket whole = *draft_;
                    if (!game_route::insert(whole, whole.count, to.x(), to.y())) break;
                    minutes = staff::route_minutes(snapshot_.tracks[i], ship->x(), ship->y(), whole).back();
                    label += "   total";
                }
                if (minutes >= 0.0) label += QString("   %1 h %2 min").arg(static_cast<int>(minutes) / 60)
                    .arg(static_cast<int>(minutes) % 60);
            }
            drawToolLine(p, *from, to, label);
        }
    }
    if (measureFrom_) {
        const auto resolve = [this](Anchor& anchor) {
            if (anchor.trackId)
                if (const auto position = trackPosition(anchor.trackId)) anchor.world = *position;
            return anchor.world;
        };
        const QPointF from = resolve(*measureFrom_);
        QPointF to;
        if (measureTo_) to = resolve(*measureTo_);
        else {
            const uint64_t onto = hitTest(cursor_);
            const auto snapped = onto ? trackPosition(onto) : std::nullopt;
            to = snapped ? *snapped : screenToWorld(cursor_);
        }
        drawToolLine(p, from, to, describe(from, to));
    }
    p.restore();
}

void TacticalPlotWidget::setOverviewVisible(bool visible) {
    overviewVisible_ = visible;
    update();
}

QRectF TacticalPlotWidget::overviewRect() const {
    // Hide it when it would cover a large part of a small map.
    if (!overviewVisible_ || debugView_ || width() < 560 || height() < 420) return {};
    return QRectF(10, height() - 30 - 150, 200, 150);
}

void TacticalPlotWidget::paintStrategic(QPainter& painter, const QSizeF& size) {
    if (!debugView_ && !size.isEmpty()) drawOverview(painter, QRectF(QPointF(0, 0), size));
}

void TacticalPlotWidget::clickStrategic(const QPointF& at, const QSizeF& size) {
    if (debugView_ || overviewPixelsPerNm_ <= 0.0) return;
    const QPointF offset = at - QPointF(size.width() / 2.0, size.height() / 2.0);
    centerOnFlat(overviewCenterNm_ + QPointF(offset.x(), -offset.y()) / overviewPixelsPerNm_);
}

void TacticalPlotWidget::drawOverview(QPainter& p, const QRectF& area) {
    if (area.isEmpty()) return;
    const bool classic = mapColorScheme_ == MapColorScheme::Classic;
    QRectF bounds(panNm_ - QPointF(0.5, 0.5), QSizeF(1, 1));
    for (size_t i = 0; i < snapshot_.track_count; ++i)
        if (const auto position = trackPosition(snapshot_.tracks[i]))
            bounds = bounds.united(QRectF(flat(*position), QSizeF(1e-6, 1e-6)));
    // Step the scale and center so that the picture does not creep with every
    // ship movement and the background can be reused.
    const double wanted = std::max({bounds.width() / area.width(), bounds.height() / area.height(), 0.5}) * 1.3;
    const double nmPerPixel = 0.5 * std::pow(1.5, std::ceil(std::log(wanted / 0.5) / std::log(1.5)));
    const double step = nmPerPixel * 15.0;
    const QPointF center(std::round(bounds.center().x() / step) * step, std::round(bounds.center().y() / step) * step);
    const double ratio = devicePixelRatioF();
    if (overviewMap_.isNull() || center != overviewCenterNm_ || overviewPixelsPerNm_ != 1.0 / nmPerPixel ||
        overviewLat_ != snapshot_.map_center_lat || overviewLon_ != snapshot_.map_center_lon ||
        overviewScheme_ != mapColorScheme_ || overviewStyle_ != mapStyle_ || overviewPixelRatio_ != ratio ||
        overviewMap_.size() != (area.size() * ratio).toSize()) {
        overviewCenterNm_ = center;
        overviewPixelsPerNm_ = 1.0 / nmPerPixel;
        overviewLat_ = snapshot_.map_center_lat;
        overviewLon_ = snapshot_.map_center_lon;
        overviewScheme_ = mapColorScheme_;
        overviewStyle_ = mapStyle_;
        overviewPixelRatio_ = ratio;
        overviewMap_ = QPixmap((area.size() * ratio).toSize());
        overviewMap_.setDevicePixelRatio(ratio);
        overviewMap_.fill(QColor(QString::fromStdString(shownPalette_.depth_color(0.0, mapColorScheme_))).darker(125));
        QPainter map(&overviewMap_);
        map.setRenderHint(QPainter::Antialiasing, true);
        const QRectF whole(QPointF(0, 0), area.size());
        const MapView small{MapProjection(snapshot_.map_center_lat, snapshot_.map_center_lon), whole, center, overviewPixelsPerNm_};
        if (classic) { // Black land in a cyan sea.
            map.fillRect(whole, QColor(QString::fromStdString(shownPalette_.depth_color(0.0, mapColorScheme_))));
            geographicMap_.setOrigin(snapshot_.map_center_lat, snapshot_.map_center_lon);
            map.fillPath(geographicMap_.visiblePath(small), Qt::black);
        } else {
        bathymetry_.draw(map, small, shownPalette_.depth_bands(mapColorScheme_), {});
        map.fillRect(whole, QColor(0, 0, 0, 50));
        drawLand(map, small, false);
        }
    }
    const auto place = [&](const QPointF& world) {
        const QPointF offset = (world - overviewCenterNm_) * overviewPixelsPerNm_;
        return area.center() + QPointF(offset.x(), -offset.y());
    };
    p.save();
    p.drawPixmap(area.topLeft(), overviewMap_);
    p.setClipRect(area);
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        const auto& track = snapshot_.tracks[i];
        const auto position = trackPosition(track);
        if (!position) continue;
        const bool missile = track.is_missile || staff::is_missile_contact(track);
        p.setPen(missile ? QPen(Qt::NoPen) : QPen(QColor(0, 0, 0, 160), 1.0));
        p.setBrush(trackColor(track));
        p.drawEllipse(place(flat(*position)), missile ? 1.8 : 3.2, missile ? 1.8 : 3.2);
    }
    const QPointF topLeft = place(flatAt(QPointF(0, 0)));
    const QPointF bottomRight = place(flatAt(QPointF(width(), height())));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(classic ? QColor(0, 160, 0) : inks().line, classic ? 2.0 : 1.2));
    p.drawRect(QRectF(topLeft, bottomRight));
    p.setClipping(false);
    p.setPen(QPen(QColor(10, 25, 35), 1.5));
    p.drawRect(area);
    p.restore();
}
