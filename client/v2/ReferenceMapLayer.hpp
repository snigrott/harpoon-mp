#pragma once
#include <QColor>
#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <memory>
#include <vector>
class QPainter;

// Towns, names of seas, borders, rivers, lakes and built-up areas, for orientation only.
// See tools/map_import/generate_reference.py.
class ReferenceMapLayer final {
public:
    struct Inks { QColor text, text_edge, water, water_text, river, border, urban; };
    bool load(const QString& path, QString& error);
    bool isLoaded() const { return data_ != nullptr; }
    void draw(QPainter& painter, const QRectF& viewport, double centerLatitude, double centerLongitude,
              const QPointF& panNm, double pixelsPerNm, const QPainterPath& land, const Inks& inks) const;
    QString seaAt(double latitude, double longitude) const; // Empty on land.
private:
    struct Town { QString name; double zoom; double people; QPointF at; };
    struct Sea { QString name; double zoom; std::vector<QPolygonF> rings; QRectF bounds; };
    struct Shape { double zoom; bool disputed; QPolygonF points; QRectF bounds; };
    struct Data { std::vector<Town> towns; std::vector<Sea> seas; std::vector<Shape> borders, rivers, lakes, urban; };
    const Sea* find(double latitude, double longitude) const;
    std::shared_ptr<const Data> data_;
};
