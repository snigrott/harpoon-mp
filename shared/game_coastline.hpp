#pragma once
// The world coastline of maps/regional/ne_10m_land.geojson, for the server.
// The client draws the same file. Its scale is 1:10 million: expect errors of
// a few hundred metres, and the smallest islands to be missing.
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <unordered_map>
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
            index_shores();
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

    // Land or sea in one degree by one, in cells from the southwest: is_land for the middle of each, for much less work.
    void draw(int south, int west, int cells, std::vector<uint8_t>& out) const {
        const size_t side = static_cast<size_t>(cells);
        std::vector<uint8_t> turns(side * (side + 1), 0); // Where counting the rings from the east changes sides.
        const auto middle = [&](int from, int cell) { return from + (cell + 0.5) / cells; };
        for (const auto& polygon : polygons_) {
            if (south > polygon.north || south + 1 < polygon.south || west > polygon.east || west + 1 < polygon.west) continue;
            for (const auto& ring : polygon.rings)
                for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
                    const auto& [x1, y1] = ring[i];
                    const auto& [x2, y2] = ring[j];
                    const double low = std::min(y1, y2), high = std::max(y1, y2);
                    if (high < south || low > south + 1 || std::max(x1, x2) < west) continue;
                    for (int row = std::max(0, static_cast<int>(std::floor((low - south) * cells)) - 1); row < cells && middle(south, row) <= high; ++row) {
                        const double latitude = middle(south, row);
                        if ((y1 > latitude) == (y2 > latitude)) continue;
                        const double shore = x1 + (latitude - y1) * (x2 - x1) / (y2 - y1);
                        int column = std::clamp(static_cast<int>(std::floor((shore - west) * cells)) - 1, 0, cells);
                        while (column < cells && middle(west, column) < shore) ++column; // The first cell east of it.
                        turns[static_cast<size_t>(row) * (side + 1) + static_cast<size_t>(column)] ^= 1;
                    }
                }
        }
        out.assign(side * side, 0);
        for (size_t row = 0; row < side; ++row) {
            uint8_t inside = 0;
            for (size_t column = side; column-- > 0;) out[row * side + column] = inside ^= turns[row * (side + 1) + column + 1];
        }
    }

    // How much of a short straight way can be gone before the shore is met, from 0 to 1.
    // Longitudes may run past the date line. Nothing when the way is clear.
    std::optional<double> shore_between(double lat1, double lon1, double lat2, double lon2) const {
        const double start = std::remainder(lon1, 360.0);
        lon2 += start - lon1; lon1 = start;
        std::optional<double> first;
        const int south = cell(std::min(lat1, lat2)), north = cell(std::max(lat1, lat2));
        const int west = cell(std::min(lon1, lon2)), east = cell(std::max(lon1, lon2));
        for (int y = south; y <= north; ++y)
            for (int x = west; x <= east; ++x) {
                const int wrapped = x < -Half ? x + 2 * Half : x >= Half ? x - 2 * Half : x;
                const auto found = shores_.find(key(wrapped, y));
                if (found == shores_.end()) continue;
                const double shift = (x - wrapped) * Cell;
                for (const Shore& shore : found->second) {
                    const double ax = shore.lon1 + shift - lon1, ay = shore.lat1 - lat1, bx = shore.lon2 - shore.lon1, by = shore.lat2 - shore.lat1;
                    const double dx = lon2 - lon1, dy = lat2 - lat1, cross = dx * by - dy * bx;
                    if (cross == 0.0) continue; // Alongside.
                    const double along = (ax * by - ay * bx) / cross, on_shore = (ax * dy - ay * dx) / cross;
                    if (along >= 0.0 && along <= 1.0 && on_shore >= 0.0 && on_shore <= 1.0 && (!first || along < *first)) first = along;
                }
            }
        return first;
    }

private:
    static constexpr double Cell = 0.25; // Degrees.
    static constexpr int Half = 720;     // Cells in 180 degrees.
    struct Shore { double lon1, lat1, lon2, lat2; };
    std::unordered_map<int, std::vector<Shore>> shores_; // By the cells they pass through.
    static int cell(double degrees) { return static_cast<int>(std::floor(degrees / Cell)); }
    static int key(int x, int y) { return y * 4096 + x; }
    void index_shores() {
        shores_.clear();
        for (const auto& polygon : polygons_)
            for (const auto& ring : polygon.rings)
                for (size_t i = 1; i < ring.size(); ++i) {
                    const auto& [x1, y1] = ring[i - 1];
                    const auto& [x2, y2] = ring[i];
                    if (std::abs(x1) == 180.0 && x1 == x2) continue; // Where the map is cut, not a shore.
                    for (int y = cell(std::min(y1, y2)); y <= cell(std::max(y1, y2)); ++y)
                        for (int x = cell(std::min(x1, x2)); x <= cell(std::max(x1, x2)); ++x)
                            shores_[key(std::min(x, Half - 1), y)].push_back({x1, y1, x2, y2});
                }
    }
    struct Polygon {
        std::vector<std::vector<std::pair<double, double>>> rings; // Longitude, latitude.
        double west = 180.0, east = -180.0, south = 90.0, north = -90.0;
    };
    std::vector<Polygon> polygons_;
};
