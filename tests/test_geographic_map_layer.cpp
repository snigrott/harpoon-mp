#include "GeographicMapLayer.hpp"

#include <QImage>
#include <QPainter>
#include <QTemporaryFile>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " << #expr << "\\n"; return 1; } } while (false)

static bool loadLayer(GeographicMapLayer& layer, const QByteArray& json, QString& error) {
    QTemporaryFile file;
    if (!file.open()) { error = file.errorString(); return false; }
    if (file.write(json) != json.size()) { error = file.errorString(); return false; }
    file.flush();
    return layer.load(file.fileName(), error);
}

int main() {
    // The elevation polygon deliberately extends well beyond the land polygon.
    // Only the part over land may be painted by the elevation layer.
    const QByteArray landJson = R"JSON({
      "type":"FeatureCollection","features":[{
        "type":"Feature","properties":{},
        "geometry":{"type":"Polygon","coordinates":[[
          [-1,-1],[1,-1],[1,1],[-1,1],[-1,-1]
        ]]}
      }]
    })JSON";
    const QByteArray elevationJson = R"JSON({
      "type":"FeatureCollection","features":[{
        "type":"Feature","properties":{"elevation_min_m":200},
        "geometry":{"type":"Polygon","coordinates":[[
          [-2,-2],[2,-2],[2,2],[-2,2],[-2,-2]
        ]]}
      }]
    })JSON";

    GeographicMapLayer land;
    GeographicMapLayer elevation;
    QString error;
    CHECK(loadLayer(land, landJson, error));
    CHECK(loadLayer(elevation, elevationJson, error));
    land.setOrigin(0.0, 0.0);
    elevation.setOrigin(0.0, 0.0);
    CHECK(!land.landMaskPathNm().isEmpty());

    constexpr int size = 600;
    const QColor water("#8FB7C8");
    const QColor landBase("#514735");
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(water);
    QPainter painter(&image);
    MapPalette palette;
    elevation.draw(painter, QRectF(0,0,size,size), QPointF(0,0), 1.0,
                   landBase, QColor(0,0,0,0), palette, true,
                   &land.landMaskPathNm());
    painter.end();

    // At x=210 the point is inside the oversized elevation polygon but
    // outside the authoritative land polygon. It must remain water-colored.
    CHECK(image.pixelColor(210, 300) == water);
    // The center point is inside both polygons and receives its elevation band.
    CHECK(image.pixelColor(300, 300) == QColor(QString::fromStdString(palette.elevation_color(200))));
    return 0;
}
