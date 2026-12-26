#include "GeographicMapLayer.hpp"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <algorithm>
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
        const QJsonObject geometry=feature.value(QStringLiteral("geometry")).toObject();
        const QString type=geometry.value(QStringLiteral("type")).toString();
        const QJsonValue coordinates=geometry.value(QStringLiteral("coordinates"));
        if (type==QStringLiteral("Polygon")) {
            Polygon polygon;
            if (!readPolygon(coordinates,polygon.rings,error)) return false;
            parsed.push_back(std::move(polygon));
        } else if (type==QStringLiteral("MultiPolygon")) {
            if (!coordinates.isArray()) { error=QStringLiteral("MultiPolygon coordinates are not an array"); return false; }
            for (const auto& polygonValue:coordinates.toArray()) {
                Polygon polygon;
                if (!readPolygon(polygonValue,polygon.rings,error)) return false;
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
    projected_.clear();
    landMaskPathNm_ = QPainterPath{};
    landMaskPathNm_.setFillRule(Qt::OddEvenFill);
    if (!loaded_ || !originValid_) return;
    // Exactly matches the existing scenario-centered NM display approximation.
    const double lonScale=60.0*std::cos(centerLatitude_*3.14159265358979323846/180.0);
    projected_.reserve(geographicPolygons_.size());
    for (const Polygon& polygon:geographicPolygons_) {
        Projected shape;
        for (const QVector<QPointF>& ring:polygon.rings) {
            double previousRaw=ring.front().x();
            double unwrapped=centerLongitude_+wrappedLongitudeDelta(previousRaw-centerLongitude_);
            QPolygonF points; points.reserve(ring.size());
            for (const QPointF& point:ring) {
                unwrapped+=wrappedLongitudeDelta(point.x()-previousRaw); previousRaw=point.x();
                points.push_back({(unwrapped-centerLongitude_)*lonScale,(point.y()-centerLatitude_)*60.0});
            }
            landMaskPathNm_.addPolygon(points);
            landMaskPathNm_.closeSubpath();
            shape.ringsNm.push_back(std::move(points));
        }
        shape.boundsNm=shape.ringsNm.front().boundingRect();
        projected_.push_back(std::move(shape));
    }
}

namespace {
// Cut a ring to one side of a line: axis 0 is x, 1 is y.
void cut(QPolygonF& ring,QPolygonF& scratch,int axis,double limit,bool keepBelow) {
    scratch.clear();
    const auto value=[axis](const QPointF& p) { return axis ? p.y() : p.x(); };
    const auto inside=[&](const QPointF& p) { return keepBelow ? value(p)<=limit : value(p)>=limit; };
    for (qsizetype i=0;i<ring.size();++i) {
        const QPointF& a=ring[i ? i-1 : ring.size()-1];
        const QPointF& b=ring[i];
        if (inside(a)!=inside(b)) scratch.push_back(a+(b-a)*((limit-value(a))/(value(b)-value(a))));
        if (inside(b)) scratch.push_back(b);
    }
    ring.swap(scratch);
}
}

QPainterPath GeographicMapLayer::visiblePath(const QRectF& viewport,const QPointF& panNm,double pixelsPerNm) const {
    QPainterPath path; path.setFillRule(Qt::OddEvenFill); // interior rings remain water
    if (!loaded_ || !originValid_ || !std::isfinite(pixelsPerNm) || pixelsPerNm<=0.0) return path;
    constexpr double Margin=8.0;      // Pixels; hides the edges made by cutting.
    constexpr double Detail=0.6;      // Pixels; points closer than this look the same.
    const QRectF area=viewport.adjusted(-Margin,-Margin,Margin,Margin);
    const double left=viewport.center().x()-panNm.x()*pixelsPerNm, top=viewport.center().y()+panNm.y()*pixelsPerNm;
    QPolygonF points,scratch;
    for (const Projected& shape:projected_) {
        const QRectF& b=shape.boundsNm;
        const QRectF bounds(left+b.left()*pixelsPerNm,top-b.bottom()*pixelsPerNm,b.width()*pixelsPerNm,b.height()*pixelsPerNm);
        if (!bounds.intersects(area) || std::max(bounds.width(),bounds.height())<Detail) continue;
        for (const QPolygonF& ring:shape.ringsNm) {
            points.clear();
            for (const QPointF& nm:ring) {
                const QPointF p(left+nm.x()*pixelsPerNm,top-nm.y()*pixelsPerNm);
                if (points.isEmpty() || std::abs(p.x()-points.back().x())+std::abs(p.y()-points.back().y())>=Detail) points.push_back(p);
            }
            if (!area.contains(bounds)) {
                cut(points,scratch,0,area.left(),false); cut(points,scratch,0,area.right(),true);
                cut(points,scratch,1,area.top(),false); cut(points,scratch,1,area.bottom(),true);
            }
            if (points.size()<3) continue;
            path.addPolygon(points);
            path.closeSubpath();
        }
    }
    return path;
}

bool GeographicMapLayer::isLand(const QPointF& placeNm) const {
    for (const auto& polygon : projected_) {
        if (!polygon.boundsNm.contains(placeNm)) continue;
        bool inside = false; // Counting every ring makes a lake water again.
        for (const auto& ring : polygon.ringsNm)
            if (ring.containsPoint(placeNm, Qt::OddEvenFill)) inside = !inside;
        if (inside) return true;
    }
    return false;
}
