#pragma once
// The world coastline of maps/regional/ne_10m_land.geojson, for the server.
// The client draws the same file. Its scale is 1:10 million: expect errors of
// a few hundred metres, and the smallest islands to be missing.
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

class Coastline {
public:
    bool load(const std::filesystem::path& path, std::string& error) {
        try {
            std::ifstream input(path);
            if (!input) throw std::runtime_error("cannot open " + path.string());
            const auto root = nlohmann::json::parse(input);
            std::vector<Polygon> loaded;
            for (const auto& feature : root.at("features")) {
                const auto& geometry = feature.at("geometry");
                if (geometry.at("type") != "Polygon") throw std::runtime_error("expected only Polygon features");
                Polygon polygon;
                for (const auto& ring : geometry.at("coordinates")) {
                    auto& points = polygon.rings.emplace_back();
                    points.reserve(ring.size());
                    for (const auto& point : ring) {
                        const double lon = point.at(0).get<double>(), lat = point.at(1).get<double>();
                        if (!std::isfinite(lon) || !std::isfinite(lat) || std::abs(lon) > 180.0 || std::abs(lat) > 90.0)
                            throw std::runtime_error("a coordinate is out of range");
                        points.emplace_back(lon, lat);
                        polygon.west = std::min(polygon.west, lon); polygon.east = std::max(polygon.east, lon);
                        polygon.south = std::min(polygon.south, lat); polygon.north = std::max(polygon.north, lat);
                    }
                }
                loaded.push_back(std::move(polygon));
            }
            if (loaded.empty()) throw std::runtime_error("the file has no land");
            polygons_ = std::move(loaded);
            return true;
        } catch (const std::exception& e) {
            error = e.what();
            return false;
        }
    }

    size_t polygon_count() const { return polygons_.size(); }

    bool is_land(double latitude, double longitude) const {
        longitude = std::remainder(longitude, 360.0);
        for (const auto& polygon : polygons_) {
            if (latitude < polygon.south || latitude > polygon.north || longitude < polygon.west || longitude > polygon.east) continue;
            bool inside = false; // Counting every ring makes a hole water again.
            for (const auto& ring : polygon.rings)
                for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
                    const auto& [x1, y1] = ring[i];
                    const auto& [x2, y2] = ring[j];
                    if ((y1 > latitude) != (y2 > latitude) && longitude < x1 + (latitude - y1) * (x2 - x1) / (y2 - y1))
                        inside = !inside;
                }
            if (inside) return true;
        }
        return false;
    }

private:
    struct Polygon {
        std::vector<std::vector<std::pair<double, double>>> rings; // Longitude, latitude.
        double west = 180.0, east = -180.0, south = 90.0, north = -90.0;
    };
    std::vector<Polygon> polygons_;
};
