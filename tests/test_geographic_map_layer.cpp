#include <QGuiApplication>
#include "GeographicMapLayer.hpp"
#include "ReferenceMapLayer.hpp"
#include "ElevationMapLayer.hpp"
#include "BathymetryMapLayer.hpp"

#include <QImage>
#include <QPainter>
#include <QTemporaryFile>
#include <cmath>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " << #expr << "\n"; return 1; } } while (false)

static bool loadLayer(GeographicMapLayer& layer, const QByteArray& json, QString& error) {
    QTemporaryFile file;
    if (!file.open()) { error = file.errorString(); return false; }
    if (file.write(json) != json.size()) { error = file.errorString(); return false; }
    file.flush();
    return layer.load(file.fileName(), error);
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv); // For letters.
    // A square of land with a lake in it.
    const QByteArray landJson = R"JSON({
      "type":"FeatureCollection","features":[{
        "type":"Feature","properties":{},
        "geometry":{"type":"Polygon","coordinates":[
          [[-1,-1],[1,-1],[1,1],[-1,1],[-1,-1]],
          [[-0.5,-0.5],[0.5,-0.5],[0.5,0.5],[-0.5,0.5],[-0.5,-0.5]]]}
      }]
    })JSON";
    GeographicMapLayer land;
    QString error;
    CHECK(loadLayer(land, landJson, error));
    land.setOrigin(0.0, 0.0);
    CHECK(!land.landMaskPathNm().isEmpty());
    const QRectF view(0, 0, 600, 600);
    const auto at = [&](const QPainterPath& path, double x, double y) { return path.contains(QPointF(x, y)); };
    QPainterPath path = land.visiblePath(view, {}, 1.0);
    CHECK(at(path, 345, 300) && !at(path, 300, 300) && !at(path, 370, 300));
    // Zoomed in with one edge crossing the view: cut to size, same answer.
    path = land.visiblePath(view, QPointF(60, 0), 50.0);
    CHECK(at(path, 290, 300) && !at(path, 310, 300));
    CHECK(path.boundingRect().width() < 700);
    CHECK(land.visiblePath(view, QPointF(5000, 0), 1.0).isEmpty());

    // The shipped coastline and heights, near Bergen and across the date line.
    const QString maps = QStringLiteral(HARPOON_SOURCE_DIR "/maps");
    GeographicMapLayer world;
    CHECK(world.load(maps + "/regional/ne_10m_land.geojson", error));
    ElevationMapLayer heights;
    CHECK(!heights.load(maps, error));
    CHECK(heights.load(maps + "/elevation", error));
    MapPalette palette;
    MapPalette::LandTints tints{0.0, "", palette.elevation};
    const auto height = [&](double lat, double lon, double originLon, double pixelsPerNm) {
        QImage image(100, 100, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        heights.draw(painter, QRectF(0, 0, 100, 100), lat, originLon,
            QPointF((lon - originLon) * 60.0 * std::cos(lat * 3.14159265358979 / 180.0), 0), pixelsPerNm, tints);
        painter.end();
        return image.pixelColor(50, 50);
    };
    const auto band = [&](double metres) { return QColor(QString::fromStdString(palette.elevation_color(metres))); };
    for (const double scale : {0.4, 1.0, 10.0}) {
        CHECK(height(33.0, 56.0, 60.0, scale) == band(900));    // Iran.
        CHECK(height(61.0, 2.0, 5.0, scale).alpha() == 0);      // The North Sea.
        CHECK(height(-25.0, 125.0, 130.0, scale) == band(450)); // Western Australia.
        CHECK(height(67.0, 183.0, 175.0, scale).alpha() == height(67.0, -177.0, -170.0, scale).alpha());
    }
    CHECK(world.isLoaded());
    world.setOrigin(61.0, 5.0);
    CHECK(world.isLand(QPointF(120.0, 0.0)) && !world.isLand(QPointF(-60.0, 0.0)));
    // Sea depths (GR-046) at the same places on the globe whatever the scale and origin.
    BathymetryMapLayer depths;
    CHECK(!depths.load(maps + "/none.bin", error) && !depths.isLoaded());
    CHECK(depths.load(maps + "/depth/world_depth_bands.bin", error));
    BathymetryMapLayer::Lines lines;
    const auto sea = [&](double lat, double lon, double originLon, double pixelsPerNm) {
        QImage image(100, 100, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        depths.draw(painter, QRectF(0, 0, 100, 100), lat, originLon,
            QPointF((lon - originLon) * 60.0 * std::cos(lat * 3.14159265358979 / 180.0), 0), pixelsPerNm, palette.depth, lines);
        painter.end();
        return image.pixelColor(50, 50);
    };
    for (const double scale : {0.1, 0.4, 1.0, 10.0}) {
        CHECK(sea(57.5, 1.0, 5.0, scale) == QColor(QString::fromStdString(palette.depth_color(90.0)))); // The North Sea.
        CHECK(sea(20.0, 135.0, 130.0, scale) == QColor(QString::fromStdString(palette.depth_color(5760.0))));
        CHECK(sea(30.0, 181.0, 175.0, scale) == sea(30.0, -179.0, -170.0, scale));
    }
    // A line of depth changes the picture near the shelf edge, not out on the abyssal plain.
    const QColor plain = sea(20.0, 135.0, 130.0, 10.0);
    lines = {{200, 1000}, Qt::red};
    CHECK(sea(20.0, 135.0, 130.0, 10.0) == plain);
    const auto red = [&](double lat, double lon, double pixelsPerNm) {
        QImage image(600, 600, QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        depths.draw(painter, QRectF(0, 0, 600, 600), lat, lon, {}, pixelsPerNm, {{0, "#0000FF"}}, lines);
        painter.end();
        int count = 0;
        for (int y = 0; y < 600; ++y) for (int x = 0; x < 600; ++x) count += image.pixelColor(x, y).red() > 100;
        return count;
    };
    for (const double scale : {0.2, 1.0, 6.0}) CHECK(red(62.0, 2.0, scale) > 200); // The edge of the Norwegian shelf.
    // Level ground has its own color on an ONC, whatever its height.
    tints = palette.cadrg_classic.tints(1.0);
    CHECK(!tints.level.empty() && palette.cadrg_classic.tints(12.0).level.empty());
    for (const double scale : {1.0, 6.0}) {
        CHECK(height(40.0, -100.0, -95.0, scale) == QColor(QString::fromStdString(tints.level))); // Kansas.
        CHECK(height(61.0, 8.0, 5.0, scale) != QColor(QString::fromStdString(tints.level)));      // Norway.
    }
    // Names, borders and rivers.
    ReferenceMapLayer reference;
    CHECK(!reference.load(maps + "/none.json", error) && !reference.isLoaded());
    CHECK(reference.load(maps + "/regional/reference.json", error));
    CHECK(reference.seaAt(56.5, 3.0) == "North Sea" && reference.seaAt(15.0, 115.0) == "South China Sea" && reference.seaAt(48.0, 8.0).isEmpty());
    CHECK(reference.seaAt(0.0, 185.0) == reference.seaAt(0.0, -175.0) && !reference.seaAt(0.0, 185.0).isEmpty());
    const auto drawn = [&](double lat, double lon, double originLon, double scale) {
        QImage image(400, 400, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        QPainterPath everywhere;
        everywhere.addRect(0, 0, 400, 400);
        reference.draw(painter, QRectF(0, 0, 400, 400), lat, originLon,
            QPointF((lon - originLon) * 60.0 * std::cos(lat * 3.14159265358979 / 180.0), 0), scale, everywhere, {Qt::black, Qt::white, Qt::cyan, Qt::blue, Qt::blue, Qt::magenta, Qt::yellow});
        painter.end();
        int count = 0;
        for (int y = 0; y < 400; ++y) for (int x = 0; x < 400; ++x) count += image.pixelColor(x, y).alpha() > 0;
        return count;
    };
    CHECK(drawn(50.0, 8.0, 5.0, 3.0) > 2000);          // Germany.
    CHECK(drawn(66.0, 185.0, 175.0, 3.0) == drawn(66.0, -175.0, 175.0, 3.0)); // Across the date line.
    for (const double scale : {0.02, 0.2, 40.0}) CHECK(drawn(0.0, 0.0, 0.0, scale) >= 0);
    return 0;
}
