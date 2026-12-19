#include "BathymetryMapLayer.hpp"
#include <QColor>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPen>
#include <cmath>
bool BathymetryMapLayer::load(const QString& path, const MapPalette& palette, QString& error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { error = QStringLiteral("cannot open %1: %2").arg(path, file.errorString()); return false; }
    QJsonParseError parseError{};
    const auto document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        error = QStringLiteral("%1: invalid GeoJSON: %2").arg(path, parseError.errorString()); return false;
    }
    std::vector<Contour> parsed;
    auto appendLine = [&](const QJsonArray& coordinates, double depth) {
        if (coordinates.size() < 2 || !std::isfinite(depth) || depth <= 0.0) return;
        QPainterPath path; bool first = true;
        for (const auto& value : coordinates) {
            const auto xy = value.toArray();
            if (xy.size() < 2 || !xy[0].isDouble() || !xy[1].isDouble()) return;
            const double lon=xy[0].toDouble(), lat=xy[1].toDouble();
            if (!std::isfinite(lon) || !std::isfinite(lat) || lat < -90 || lat > 90) return;
            if (first) { path.moveTo(lon,lat); first=false; } else path.lineTo(lon,lat);
        }
        parsed.push_back({depth,std::move(path)});
    };
    const auto features=document.object().value(QStringLiteral("features")).toArray();
    for (const auto& value : features) {
        const auto feature=value.toObject();
        const double depth=feature.value(QStringLiteral("properties")).toObject().value(QStringLiteral("depth_m")).toDouble(-1);
        const auto geometry=feature.value(QStringLiteral("geometry")).toObject();
        const auto coordinates=geometry.value(QStringLiteral("coordinates")).toArray();
        const auto type=geometry.value(QStringLiteral("type")).toString();
        if(type==QStringLiteral("LineString")) appendLine(coordinates,depth);
        else if(type==QStringLiteral("MultiLineString")) for(const auto& line:coordinates) appendLine(line.toArray(),depth);
    }
    if(parsed.empty()){error=QStringLiteral("%1: GeoJSON contains no usable depth contours").arg(path);return false;}
    contours_=std::move(parsed); palette_=palette; loaded_=true; error.clear(); return true;
}
void BathymetryMapLayer::draw(QPainter& painter,const QRectF& viewport,double centerLatitude,
                              double centerLongitude,const QPointF& panNm,double pixelsPerNm) const {
    if(!loaded_ || !std::isfinite(pixelsPerNm) || pixelsPerNm<=0) return;
    const double lonScale=60.0*std::cos(centerLatitude*3.14159265358979323846/180.0);
    if(std::abs(lonScale)<1.0e-6) return;
    const QPointF center=viewport.center(); painter.save(); painter.setClipRect(viewport,Qt::IntersectClip);
    painter.translate(center.x()-panNm.x()*pixelsPerNm,center.y()+panNm.y()*pixelsPerNm);
    painter.scale(lonScale*pixelsPerNm,-60.0*pixelsPerNm); painter.translate(-centerLongitude,-centerLatitude);
    const QColor base(QString::fromStdString(palette_.depth_contour));
    for(const auto& contour:contours_){
        QColor color=base;
        if(contour.depthMetres>=1000) color=base.lighter(135);
        else if(contour.depthMetres<=50) color=base.darker(115);
        QPen pen(color); pen.setWidthF(contour.depthMetres==200?0.85:0.55); pen.setCosmetic(true);
        painter.setPen(pen); painter.setBrush(Qt::NoBrush); painter.drawPath(contour.path);
    }
    painter.restore();
}
