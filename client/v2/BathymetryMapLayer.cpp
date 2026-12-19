#include "BathymetryMapLayer.hpp"
#include <QColor>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>
#include <QPainter>
#include <QPen>
#include <QFont>
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

bool BathymetryMapLayer::load(const QString& path, const MapPalette& palette, QString& error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { error = QStringLiteral("cannot open %1: %2").arg(path, file.errorString()); return false; }
    QJsonParseError parseError{};
    const auto document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        error = QStringLiteral("%1: invalid GeoJSON: %2").arg(path, parseError.errorString()); return false;
    }

    std::vector<Contour> parsedContours;
    std::vector<Area> parsedAreas;
    const auto features=document.object().value(QStringLiteral("features")).toArray();
    for (const auto& value : features) {
        const auto feature=value.toObject();
        const double depth=feature.value(QStringLiteral("properties")).toObject()
                               .value(QStringLiteral("depth_m")).toDouble(-1);
        // Harpoon units do not operate below 1,000 m. Discard deeper source
        // geometry during load so it consumes neither memory nor draw time.
        constexpr double maximumDisplayedDepthMetres = 1000.0;
        if (!std::isfinite(depth) || depth <= 0.0 || depth > maximumDisplayedDepthMetres) continue;
        const auto geometry=feature.value(QStringLiteral("geometry")).toObject();
        const auto coordinates=geometry.value(QStringLiteral("coordinates")).toArray();
        const auto type=geometry.value(QStringLiteral("type")).toString();

        QPainterPath areaPath;
        areaPath.setFillRule(Qt::OddEvenFill);
        auto appendLine = [&](const QJsonArray& line) {
            if (line.size() < 2) return;
            QPainterPath linePath;
            bool first=true;
            QPointF firstPoint, lastPoint;
            for (const auto& value : line) {
                const auto xy=value.toArray();
                if (xy.size()<2 || !xy[0].isDouble() || !xy[1].isDouble()) return;
                const double lon=xy[0].toDouble(), lat=xy[1].toDouble();
                if (!std::isfinite(lon) || !std::isfinite(lat) || lat < -90 || lat > 90) return;
                const QPointF point(lon,lat);
                if(first){linePath.moveTo(point);firstPoint=point;first=false;}
                else linePath.lineTo(point);
                lastPoint=point;
            }
            if(first) return;
            parsedContours.push_back({depth,linePath});
            // Source rings are closed boundaries of nested Natural Earth
            // polygons. Odd-even filling retains holes within each feature.
            if (QLineF(firstPoint,lastPoint).length() < 1.0e-8) {
                linePath.closeSubpath();
                areaPath.addPath(linePath);
            }
        };

        if(type==QStringLiteral("LineString")) appendLine(coordinates);
        else if(type==QStringLiteral("MultiLineString"))
            for(const auto& line:coordinates) appendLine(line.toArray());

        if (!areaPath.isEmpty()) parsedAreas.push_back({depth,std::move(areaPath)});
    }
    if(parsedContours.empty()){error=QStringLiteral("%1: GeoJSON contains no usable depth contours").arg(path);return false;}
    if(parsedAreas.empty()){error=QStringLiteral("%1: GeoJSON contains no closed bathymetry polygon rings").arg(path);return false;}
    std::stable_sort(parsedAreas.begin(),parsedAreas.end(),
                     [](const Area& a,const Area& b){return a.depthMetres<b.depthMetres;});
    contours_=std::move(parsedContours);
    areas_=std::move(parsedAreas);
    palette_=palette;
    loaded_=true;
    error.clear();
    return true;
}

void BathymetryMapLayer::draw(QPainter& painter,const QRectF& viewport,double centerLatitude,
                              double centerLongitude,const QPointF& panNm,double pixelsPerNm) const {
    if(!loaded_ || !std::isfinite(pixelsPerNm) || pixelsPerNm<=0) return;
    const double lonScale=60.0*std::cos(centerLatitude*3.14159265358979323846/180.0);
    if(std::abs(lonScale)<1.0e-6) return;
    const QPointF center=viewport.center();
    painter.save();
    painter.setClipRect(viewport,Qt::IntersectClip);
    const double leftNm=panNm.x()-viewport.width()/(2.0*pixelsPerNm);
    const double rightNm=panNm.x()+viewport.width()/(2.0*pixelsPerNm);
    const double bottomNm=panNm.y()-viewport.height()/(2.0*pixelsPerNm);
    const double topNm=panNm.y()+viewport.height()/(2.0*pixelsPerNm);
    const double west=centerLongitude+leftNm/lonScale, east=centerLongitude+rightNm/lonScale;
    const double south=centerLatitude+bottomNm/60.0, north=centerLatitude+topNm/60.0;
    const QRectF visible(QPointF(std::min(west,east),std::min(south,north)),
                         QPointF(std::max(west,east),std::max(south,north)));
    painter.translate(center.x()-panNm.x()*pixelsPerNm,center.y()+panNm.y()*pixelsPerNm);
    painter.scale(lonScale*pixelsPerNm,-60.0*pixelsPerNm);
    painter.translate(-centerLongitude,-centerLatitude);

    // The bathymetric map background represents the 0 m layer (shallow
    // water). The 200 m and 1,000 m Natural Earth polygons overlay it
    // from shallow to deep. Deeper geometry is discarded during load.
    painter.setPen(Qt::NoPen);
    for(const auto& area:areas_){
        if(!area.path.boundingRect().intersects(visible)) continue;
        painter.setBrush(QColor(QString::fromStdString(palette_.depth_color(area.depthMetres, colorScheme_))));
        painter.drawPath(area.path);
    }

    constexpr std::array<double,2> levels{200,1000};
    std::array<bool,2> labelled{};
    std::vector<std::pair<QPointF,QString>> labels;
    for(const auto& contour:contours_){
        if(!contour.path.boundingRect().intersects(visible)) continue;
        const QColor color(QString::fromStdString(palette_.depth_color(contour.depthMetres, colorScheme_)));
        QPen pen(color);
        pen.setWidthF(contour.depthMetres==200?1.0:0.8);
        pen.setCosmetic(true);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(contour.path);
        for(size_t i=0;i<levels.size();++i){
            if(labelled[i] || std::abs(contour.depthMetres-levels[i])>0.1 || contour.path.length()<0.12) continue;
            const QPointF labelScreen=painter.transform().map(contour.path.pointAtPercent(0.5));
            if(viewport.adjusted(8,8,-8,-8).contains(labelScreen)){
                labels.emplace_back(labelScreen,QString("%1 m").arg(static_cast<int>(levels[i])));
                labelled[i]=true;
            }
            break;
        }
    }
    painter.resetTransform();
    QFont labelFont=painter.font();
    labelFont.setPointSizeF(8.0);
    painter.setFont(labelFont);
    for(const auto& [point,text]:labels){
        painter.setPen(QPen(QColor(5,25,45,220),3.0));
        painter.drawText(point+QPointF(1,1),text);
        painter.setPen(QPen(QColor(210,235,245,230),1.0));
        painter.drawText(point,text);
    }
    painter.restore();
}
