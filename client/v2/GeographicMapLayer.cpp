#include "GeographicMapLayer.hpp"
#include <QFile>
#include <QBrush>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QPainter>
#include <QPen>
#include <cmath>
#include <utility>

namespace {
bool readRing(const QJsonValue& value, QVector<QPointF>& ring, QString& error) {
    if (!value.isArray()) { error = QStringLiteral("polygon ring is not an array"); return false; }
    const QJsonArray points=value.toArray();
    if (points.size()<4) { error=QStringLiteral("polygon ring has fewer than four coordinates"); return false; }
    ring.reserve(points.size());
    for (const auto& pointValue:points) {
        if (!pointValue.isArray()) { error=QStringLiteral("coordinate is not an array"); return false; }
        const QJsonArray coordinate=pointValue.toArray();
        if (coordinate.size()<2 || !coordinate[0].isDouble() || !coordinate[1].isDouble()) {
            error=QStringLiteral("coordinate must contain numeric longitude and latitude"); return false;
        }
        const double lon=coordinate[0].toDouble(), lat=coordinate[1].toDouble();
        if (!std::isfinite(lon) || !std::isfinite(lat) || lat < -90.0 || lat > 90.0) {
            error=QStringLiteral("coordinate is outside valid WGS 84 bounds"); return false;
        }
        ring.push_back(QPointF(lon,lat));
    }
    return true;
}
bool readPolygon(const QJsonValue& value, QVector<QVector<QPointF>>& rings, QString& error) {
    if (!value.isArray()) { error=QStringLiteral("polygon coordinates are not an array"); return false; }
    const QJsonArray source=value.toArray();
    if (source.isEmpty()) { error=QStringLiteral("polygon contains no rings"); return false; }
    for (const auto& ringValue:source) {
        QVector<QPointF> ring;
        if (!readRing(ringValue,ring,error)) return false;
        rings.push_back(std::move(ring));
    }
    return true;
}
}

double GeographicMapLayer::wrappedLongitudeDelta(double degrees) {
    double value=std::fmod(degrees+180.0,360.0);
    if (value<0.0) value+=360.0;
    return value-180.0;
}

bool GeographicMapLayer::load(const QString& path, QString& error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error=QStringLiteral("cannot open %1: %2").arg(path,file.errorString()); return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document=QJsonDocument::fromJson(file.readAll(),&parseError);
    if (parseError.error!=QJsonParseError::NoError || !document.isObject()) {
        error=QStringLiteral("invalid GeoJSON: %1").arg(parseError.errorString()); return false;
    }
    const QJsonObject root=document.object();
    if (root.value(QStringLiteral("type")).toString()!=QStringLiteral("FeatureCollection") ||
        !root.value(QStringLiteral("features")).isArray()) {
        error=QStringLiteral("expected a GeoJSON FeatureCollection"); return false;
    }
    std::vector<Polygon> parsed;
    for (const auto& featureValue:root.value(QStringLiteral("features")).toArray()) {
        if (!featureValue.isObject()) continue;
        const QJsonObject feature=featureValue.toObject();
        const QJsonObject properties=feature.value(QStringLiteral("properties")).toObject();
        const double elevationMinM=properties.value(QStringLiteral("elevation_min_m")).toDouble(-1.0);
        const QJsonObject geometry=feature.value(QStringLiteral("geometry")).toObject();
        const QString type=geometry.value(QStringLiteral("type")).toString();
        const QJsonValue coordinates=geometry.value(QStringLiteral("coordinates"));
        if (type==QStringLiteral("Polygon")) {
            Polygon polygon;
            if (!readPolygon(coordinates,polygon.rings,error)) return false;
            polygon.elevationMinM=elevationMinM;
            parsed.push_back(std::move(polygon));
        } else if (type==QStringLiteral("MultiPolygon")) {
            if (!coordinates.isArray()) { error=QStringLiteral("MultiPolygon coordinates are not an array"); return false; }
            for (const auto& polygonValue:coordinates.toArray()) {
                Polygon polygon;
                if (!readPolygon(polygonValue,polygon.rings,error)) return false;
                polygon.elevationMinM=elevationMinM;
                parsed.push_back(std::move(polygon));
            }
        }
    }
    if (parsed.empty()) { error=QStringLiteral("GeoJSON contains no land polygons"); return false; }
    geographicPolygons_=std::move(parsed);
    loaded_=true; originValid_=false; error.clear(); return true;
}

void GeographicMapLayer::setOrigin(double latitude,double longitude) {
    if (!std::isfinite(latitude) || !std::isfinite(longitude) ||
        latitude < -90.0 || latitude > 90.0) return;
    longitude=wrappedLongitudeDelta(longitude);
    if (originValid_ && centerLatitude_==latitude && centerLongitude_==longitude) return;
    centerLatitude_=latitude; centerLongitude_=longitude; originValid_=true;
    rebuildProjectedPaths();
}

void GeographicMapLayer::rebuildProjectedPaths() {
    paths_.clear();
    pathBoundsNm_.clear();
    pathElevationMinM_.clear();
    landMaskPathNm_ = QPainterPath{};
    landMaskPathNm_.setFillRule(Qt::OddEvenFill);
    if (!loaded_ || !originValid_) return;
    // Exactly matches the existing scenario-centered NM display approximation.
    const double lonScale=60.0*std::cos(centerLatitude_*3.14159265358979323846/180.0);
    paths_.reserve(geographicPolygons_.size());
    for (const Polygon& polygon:geographicPolygons_) {
        QPainterPath path; path.setFillRule(Qt::OddEvenFill); // interior rings remain water
        for (const QVector<QPointF>& ring:polygon.rings) {
            if (ring.size()<4) continue;
            double previousRaw=ring.front().x();
            double unwrapped=centerLongitude_+wrappedLongitudeDelta(previousRaw-centerLongitude_);
            for (int i=0;i<ring.size();++i) {
                const QPointF point=ring[i];
                if (i>0) { unwrapped+=wrappedLongitudeDelta(point.x()-previousRaw); previousRaw=point.x(); }
                const double xNm=(unwrapped-centerLongitude_)*lonScale;
                const double yNm=(point.y()-centerLatitude_)*60.0;
                if (i==0) path.moveTo(xNm,yNm); else path.lineTo(xNm,yNm);
            }
            path.closeSubpath();
        }
        if (!path.isEmpty()) {
            pathBoundsNm_.push_back(path.boundingRect());
            pathElevationMinM_.push_back(polygon.elevationMinM);
            landMaskPathNm_.addPath(path);
            paths_.push_back(std::move(path));
        }
    }
}

void GeographicMapLayer::draw(QPainter& painter,const QRectF& viewport,const QPointF& panNm,
                              double pixelsPerNm,const QColor& landColor,
                              const QColor& coastlineColor,
                              const MapPalette& palette, bool fillPolygons,
                              const QPainterPath* clipPathNm) const {
    if (!loaded_ || !originValid_ || paths_.empty() ||
        !std::isfinite(pixelsPerNm) || pixelsPerNm<=0.0) return;
    painter.save();
    painter.setClipRect(viewport,Qt::IntersectClip);
    painter.translate(viewport.center().x()-panNm.x()*pixelsPerNm,
                      viewport.center().y()+panNm.y()*pixelsPerNm);
    painter.scale(pixelsPerNm,-pixelsPerNm);
    // An elevation overlay must be constrained by the authoritative land
    // polygons. Keep the mask in the same scenario-relative NM coordinates
    // as both layers so pan/zoom and projection remain exactly aligned.
    if (clipPathNm && !clipPathNm->isEmpty())
        painter.setClipPath(*clipPathNm, Qt::IntersectClip);
    const QRectF visibleNm(panNm.x()-viewport.width()/(2.0*pixelsPerNm),
                           panNm.y()-viewport.height()/(2.0*pixelsPerNm),
                           viewport.width()/pixelsPerNm,
                           viewport.height()/pixelsPerNm);
    QPen coast(coastlineColor); coast.setWidthF(0.65); coast.setCosmetic(true);
    painter.setPen(coast); painter.setBrush(landColor);
    for (size_t i=0;i<paths_.size();++i) {
        if (!pathBoundsNm_[i].intersects(visibleNm)) continue;
        const double elevationMinM=pathElevationMinM_[i];
        const QColor fill=elevationMinM>=0.0
            ? QColor(QString::fromStdString(palette.elevation_color(elevationMinM)))
            : landColor;
        painter.setBrush(fillPolygons ? QBrush(fill) : QBrush(Qt::NoBrush));
        painter.drawPath(paths_[i]);
    }
    painter.restore();
}
