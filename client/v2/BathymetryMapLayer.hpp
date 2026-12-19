#pragma once

#include "map_palette.hpp"

#include <QImage>
#include <QPainterPath>
#include <QRectF>
#include <QPointF>
#include <QString>
#include <vector>

class QPainter;

// Client-only hydrographic presentation layer. Never used by simulation logic.
class BathymetryMapLayer final {
public:
    bool load(const QString& elevationPath, const QString& tidPath,
              const MapPalette& palette, QString& error);
    void draw(QPainter& painter, const QRectF& viewport,
              double centerLatitude, double centerLongitude,
              const QPointF& panNm, double pixelsPerNm) const;
    bool sampleAt(double latitude, double longitude,
                  double& elevationMetres, int& tid) const;
    bool isLoaded() const { return loaded_; }
    int columns() const { return columns_; }
    int rows() const { return rows_; }
    static const char* sourceDescription(int tid);

private:
    struct AsciiGrid {
        int columns{0};
        int rows{0};
        double xllcorner{0.0};
        double yllcorner{0.0};
        double cellSize{0.0};
        double noData{-32767.0};
        std::vector<double> values;
    };

    static bool readAsciiGrid(const QString& path, AsciiGrid& grid, QString& error);
    void rebuildPresentation(const MapPalette& palette);
    void rebuildContours();

    int columns_{0};
    int rows_{0};
    double xllcorner_{0.0};
    double yllcorner_{0.0};
    double cellSize_{0.0};
    double elevationNoData_{-32767.0};
    double tidNoData_{255.0};
    std::vector<double> elevations_;
    std::vector<double> tids_;
    QImage colorized_;
    std::vector<QPainterPath> contours_;
    MapPalette palette_{};
    bool loaded_{false};
};
