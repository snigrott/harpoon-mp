#pragma once
// GR-120: whether land stands between two places, for radar, radio and eyes, and for sound in the water (GR-022). Heights come from the map of
// GR-053, one value for each square mile, and the coastline says what of it is sea: it knows fjords and
// sounds that the heights call land.
#include "game_coastline.hpp"
#include "game_horizon.hpp"
#include "game_land_height.hpp"
#include "geo.hpp"
#include <array>
#include <limits>
#include <map>
#include <memory>
#include <unordered_map>

class LandSight {
public:
    static constexpr double STEP_NM = 0.25;      // How closely it looks where there is land.
    static constexpr double AT_SEA_NM = 0.3;     // So near to a ship nothing counts: the coastline is no better than that.
    static constexpr double OVER_LAND_NM = 1.0;  // The same for a base, or an aircraft over land: one height stands for a whole mile.

    static constexpr double LOWLAND_M = 10.0;    // The lowest band is mostly flat shore: its middle would be too high.
    static constexpr double BASE_NM = 3.0;       // How far from its runway a base puts its antennas.

    LandSight(std::shared_ptr<const LandHeights> heights, std::shared_ptr<const Coastline> coastline)
        : heights_(std::move(heights)), coastline_(std::move(coastline)) {}

    // Above the sea; zero at sea.
    double ground_m(geo::Place p) const {
        const Tile& tile = tile_at(p);
        return tile.cells.empty() ? 0.0 : tile.cells[tile.cell(p)];
    }

    // The highest ground around a base: its radars and lookouts stand there, not on the runway.
    double highest_near_m(geo::Place p) const {
        const auto key = std::pair{std::lround(p.lon * 1000.0), std::lround(p.lat * 1000.0)};
        const auto [found, made] = hilltops_.try_emplace(key, 0.0);
        if (made)
            for (double east = -BASE_NM; east <= BASE_NM; east += 0.5)
                for (double north = -BASE_NM; north <= BASE_NM; north += 0.5)
                    if (const geo::Offset to{east, north}; to.nm() <= BASE_NM) found->second = std::max(found->second, ground_m(geo::moved(p, to)));
        return found->second;
    }

    // The line between a height of from_m at one place and of to_m at another. horizon_nm is how far away the sea
    // hides from REFERENCE_HEIGHT_M: that curves the Earth as the rest of the game does (GR-001). Zero: it is flat.
    bool blocked(geo::Place from, double from_m, geo::Place to, double to_m, double horizon_nm) const {
        const double nm = geo::distance(from, to);
        const double ground_from = ground_m(from), ground_to = ground_m(to);
        from_m = std::max(from_m, ground_from); to_m = std::max(to_m, ground_to);
        const double begin = ground_from > 0.0 ? OVER_LAND_NM : AT_SEA_NM, end = nm - (ground_to > 0.0 ? OVER_LAND_NM : AT_SEA_NM);
        if (begin >= end) return false;
        const double curve = horizon_nm > 0.0 ? GAME_HORIZON_REFERENCE_HEIGHT_M / (horizon_nm * horizon_nm) : 0.0;
        const double slope = (to_m - from_m) / nm;
        const auto line_m = [&](double at) { return from_m + slope * at - curve * at * (nm - at); };
        const double lowest = std::min({from_m, to_m, line_m(curve > 0.0 ? std::clamp((nm - slope / curve) / 2.0, 0.0, nm) : 0.0)});
        const auto way = geo::offset(from, to);
        for (double at = begin; at <= end;) {
            const geo::Place here = geo::moved(from, way * (at / nm));
            const Tile& tile = tile_at(here);
            // Nothing in this tile reaches up to the line: on to its edge.
            if (tile.highest_m <= std::max(0.0, lowest)) { at += std::max(STEP_NM, tile.to_edge_nm(here)); continue; }
            const double ground = tile.cells[tile.cell(here)];
            if (ground > 0.0 && ground > line_m(at)) return true;
            at += STEP_NM;
        }
        return false;
    }

    // Sound in the water: height does not matter, any land stops it. It bends round rocks and islets, which the map does not
    // know well either, so the land has to be this wide on the way.
    static constexpr double STOPS_SOUND_NM = 0.5;
    bool stops_sound(geo::Place from, geo::Place to) const {
        const double nm = geo::distance(from, to);
        const double begin = ground_m(from) > 0.0 ? OVER_LAND_NM : AT_SEA_NM, end = nm - (ground_m(to) > 0.0 ? OVER_LAND_NM : AT_SEA_NM);
        const auto way = geo::offset(from, to);
        double land_since = -1.0;
        for (double at = begin; at <= end;) {
            const geo::Place here = geo::moved(from, way * (at / nm));
            const Tile& tile = tile_at(here);
            if (tile.cells.empty()) { land_since = -1.0; at += std::max(STEP_NM, tile.to_edge_nm(here)); continue; }
            if (tile.cells[tile.cell(here)] == 0) land_since = -1.0;
            else if (land_since < 0.0) land_since = at;
            else if (at - land_since >= STOPS_SOUND_NM) return true;
            at += STEP_NM;
        }
        return false;
    }

private:
    static constexpr int CELLS = 120; // In a degree.
    struct Tile {
        int west = 0, south = 0;
        double highest_m = 0.0;
        std::vector<uint16_t> cells; // Metres, from the southwest. Empty where all is sea.
        size_t cell(geo::Place p) const {
            const auto part = [](double degrees, int edge) { return std::clamp(static_cast<int>((degrees - edge) * CELLS), 0, CELLS - 1); };
            return static_cast<size_t>(part(p.lat, south) * CELLS + part(p.lon, west));
        }
        // No way out of the tile is shorter.
        double to_edge_nm(geo::Place p) const {
            const double lon = p.lon < west + 0.5 ? west : west + 1.0, lat = p.lat < south + 0.5 ? south : south + 1.0;
            return 0.99 * std::min(geo::distance(p, geo::Place{lon, p.lat}), geo::distance(p, geo::Place{p.lon, lat}));
        }
    };

    // Made when first asked for, and kept: a game stays in one part of the world.
    const Tile& tile_at(geo::Place p) const {
        const int west = std::clamp(static_cast<int>(std::floor(p.lon)), -180, 179), south = std::clamp(static_cast<int>(std::floor(p.lat)), -90, 89);
        if (last_ && last_->west == west && last_->south == south) return *last_;
        auto [found, made] = tiles_.try_emplace(south * 360 + west);
        if (made) fill(found->second, west, south);
        return *(last_ = &found->second);
    }
    void fill(Tile& tile, int west, int south) const {
        tile.west = west; tile.south = south;
        if (!heights_ || !heights_->loaded()) return;
        std::vector<uint8_t> land;
        if (coastline_) {
            coastline_->draw(south, west, CELLS, land);
            if (std::none_of(land.begin(), land.end(), [](uint8_t l) { return l != 0; })) return;
        }
        std::vector<uint16_t> cells(static_cast<size_t>(CELLS) * CELLS);
        for (int y = 0; y < CELLS; ++y)
            for (int x = 0; x < CELLS; ++x) {
                const size_t i = static_cast<size_t>(y * CELLS + x);
                if (coastline_ && !land[i]) continue;
                auto band = heights_->at(south + (y + 0.5) / CELLS, west + (x + 0.5) / CELLS);
                if (band.to_m <= 0.0) { if (!coastline_) continue; band = heights_->lowest(); } // A shore that the heights call sea.
                cells[i] = static_cast<uint16_t>(std::lround(band.from_m > 0.0 ? band.middle_m() : std::min(LOWLAND_M, band.middle_m())));
                tile.highest_m = std::max(tile.highest_m, static_cast<double>(cells[i]));
            }
        if (tile.highest_m > 0.0) tile.cells = std::move(cells);
    }

    std::shared_ptr<const LandHeights> heights_;
    std::shared_ptr<const Coastline> coastline_;
    mutable std::unordered_map<int, Tile> tiles_; // References into it stay good when it grows.
    mutable const Tile* last_ = nullptr;
    mutable std::map<std::pair<long, long>, double> hilltops_;
};
