#pragma once

#include <nlohmann/json.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

enum class MapStyle { Tactical, Topographic, Bathymetric };
enum class MapColorScheme { DefaultMap, ONC, Night, Cmo, Harpoon };

// Client presentation only. Values are not terrain data or navigation limits.
struct MapPalette {
    struct Band {
        double from_m;
        std::string color;
    };
    struct BaseColors {
        std::string water;
        std::string land;
    };
    std::string water = "#527E9C";
    std::string land = "#514735";
    std::string coastline = "#A69A82";
    std::string elevation_contour = "#B18A60";
    std::string depth_contour = "#6489A3";
    std::string no_data = "#454B50";
    BaseColors topographic{"#527E9C", "#405A3D"};
    // The 0 m depth band is the shallow-water base. Deeper Natural Earth
    // polygons are nested and overlay this color in increasing depth order.
    BaseColors bathymetric{"#345A76", "#514735"};
    std::string below_sea_level = "#344E43";
    std::vector<Band> elevation{{0,"#405A3D"},{100,"#596E45"},{200,"#747B4D"},
        {300,"#8B8857"},{600,"#A28E65"},{1200,"#927957"},{1800,"#82644B"},
        {2700,"#967A64"},{3600,"#AD9D91"},{5000,"#D7D7D7"}};
    std::vector<Band> depth{{0,"#345A76"},{10,"#2D506B"},{50,"#24445E"},
        {200,"#1B354B"},{1000,"#142B40"},{2000,"#10263A"},{3000,"#0D2233"},{6000,"#061522"}};
    std::vector<Band> depth_onc{{0,"#8FB7C8"},{10,"#79AFC4"},{50,"#5E9BB7"},
        {200,"#3D789B"},{1000,"#285B7D"},{2000,"#1D4566"},{3000,"#153650"},{6000,"#0B2238"}};

    // A chart that belongs to a client theme. Unlike the depth-only schemes
    // above it also replaces the land colors.
    struct Chart {
        std::string land, topographic_land, coastline, below_sea_level;
        std::vector<Band> elevation, depth;
    };
    Chart night{"#2D302C", "#33402F", "#7A8074", "#272C2A",
        {{0,"#2D302C"},{100,"#32342E"},{200,"#383930"},{300,"#3E3D33"},{600,"#454236"},
         {1200,"#4B473A"},{1800,"#514C3F"},{2700,"#585347"},{3600,"#625E54"},{5000,"#737069"}},
        {{0,"#203D4C"},{10,"#1D3846"},{50,"#1A3240"},{200,"#152A36"},
         {1000,"#12242F"},{2000,"#0F1F29"},{3000,"#0D1B24"},{6000,"#0A161D"}}};
    Chart cmo{"#2F3A2A", "#35462D", "#8A8F45", "#28322A",
        {{0,"#2F3A2A"},{100,"#36402C"},{200,"#3D462F"},{300,"#454B32"},{600,"#4D5036"},
         {1200,"#55543B"},{1800,"#5D5942"},{2700,"#66614B"},{3600,"#726D5B"},{5000,"#86826F"}},
        {{0,"#12305C"},{10,"#102B54"},{50,"#0E274D"},{200,"#0B2145"},
         {1000,"#091C3B"},{2000,"#071732"},{3000,"#06132B"},{6000,"#050F24"}}};
    Chart harpoon{"#3F8A3F", "#3F8A3F", "#0A2A0A", "#357535",
        {{0,"#3F8A3F"},{100,"#468E41"},{200,"#4E9243"},{300,"#579546"},{600,"#64974A"},
         {1200,"#74984F"},{1800,"#849655"},{2700,"#94955E"},{3600,"#A39B73"},{5000,"#BDB79A"}},
        {{0,"#285CBE"},{10,"#2657B6"},{50,"#2352AE"},{200,"#1E489F"},
         {1000,"#1A4092"},{2000,"#163884"},{3000,"#123077"},{6000,"#0E286A"}}};

    const Chart* chart(MapColorScheme scheme) const {
        switch (scheme) {
            case MapColorScheme::Night: return &night;
            case MapColorScheme::Cmo: return &cmo;
            case MapColorScheme::Harpoon: return &harpoon;
            default: return nullptr;
        }
    }

    // The palette with the land colors of one scheme in place.
    MapPalette for_scheme(MapColorScheme scheme) const {
        MapPalette result = *this;
        const Chart* colors = chart(scheme);
        if (!colors) return result;
        result.land = result.bathymetric.land = colors->land;
        result.topographic.land = colors->topographic_land;
        result.coastline = colors->coastline;
        result.below_sea_level = colors->below_sea_level;
        result.elevation = colors->elevation;
        return result;
    }

    const std::vector<Band>& depth_bands(MapColorScheme scheme) const {
        if (const Chart* colors = chart(scheme)) return colors->depth;
        return scheme == MapColorScheme::ONC ? depth_onc : depth;
    }

    static std::string read_color(const nlohmann::json& v) {
        const auto color = v.get<std::string>();
        if (color.size() != 7 || color[0] != '#' ||
            color.find_first_not_of("0123456789abcdefABCDEF",1) != std::string::npos)
            throw std::runtime_error("expected an opaque #RRGGBB color");
        return color;
    }

    static BaseColors read_base_colors(const nlohmann::json& v) {
        return {read_color(v.at("water")), read_color(v.at("land"))};
    }

    BaseColors base_colors(MapStyle style) const {
        switch (style) {
            case MapStyle::Topographic: return topographic;
            case MapStyle::Bathymetric: return bathymetric;
            case MapStyle::Tactical: return {water, land};
        }
        return {water, land};
    }

    static const char* style_name(MapStyle style) {
        switch (style) {
            case MapStyle::Topographic: return "Topographic";
            case MapStyle::Bathymetric: return "Bathymetric";
            default: return "Tactical";
        }
    }

    static std::vector<Band> read_bands(const nlohmann::json& v) {
        if (!v.is_array() || v.empty()) throw std::runtime_error("bands must be a nonempty array");
        std::vector<Band> bands;
        for (const auto& entry : v) {
            if (!entry.at("from_m").is_number()) throw std::runtime_error("from_m must be numeric");
            const double from = entry.at("from_m").get<double>();
            if (!std::isfinite(from) || (bands.empty() ? from != 0 : from <= bands.back().from_m))
                throw std::runtime_error("bands must start at zero and increase strictly");
            bands.push_back({from, read_color(entry.at("color"))});
        }
        return bands;
    }

    bool load(const std::filesystem::path& file, std::string& error) {
        try {
            std::ifstream input(file);
            if (!input) throw std::runtime_error("cannot open " + file.string());
            nlohmann::json root;
            input >> root;
            if (!root.is_object() || (root.at("schema_version") != 1 && root.at("schema_version") != 2))
                throw std::runtime_error("unsupported map palette schema");
            MapPalette next;
            next.water = read_color(root.at("water"));
            next.land = read_color(root.at("land"));
            next.coastline = read_color(root.at("coastline"));
            next.elevation_contour = read_color(root.at("elevation_contour"));
            next.depth_contour = read_color(root.at("depth_contour"));
            next.no_data = read_color(root.at("no_data"));
            next.elevation = read_bands(root.at("elevation_bands"));
            next.depth = read_bands(root.at("depth_bands"));
            next.depth_onc = root.contains("depth_schemes") &&
                root.at("depth_schemes").contains("onc")
                    ? read_bands(root.at("depth_schemes").at("onc")) : next.depth;
            // Optional, so that a palette edited before these existed still loads.
            for (const auto& [key, colors] : {std::pair{"night", &next.night}, std::pair{"cmo", &next.cmo},
                                              std::pair{"harpoon", &next.harpoon}}) {
                if (!root.contains(key)) continue;
                const auto& v = root.at(key);
                colors->land = read_color(v.at("land"));
                colors->topographic_land = read_color(v.at("topographic_land"));
                colors->coastline = read_color(v.at("coastline"));
                colors->below_sea_level = read_color(v.at("below_sea_level"));
                colors->elevation = read_bands(v.at("elevation_bands"));
                colors->depth = read_bands(v.at("depth_bands"));
            }
            if (root.at("schema_version") == 2) {
                const auto& styles = root.at("styles");
                next.topographic = read_base_colors(styles.at("topographic"));
                next.bathymetric = read_base_colors(styles.at("bathymetric"));
                next.below_sea_level = read_color(root.at("below_sea_level"));
            } else {
                // Preserve edited v1 base colors across all modes.
                next.topographic = next.bathymetric = {next.water, next.land};
            }
            *this = std::move(next);
            error.clear();
            return true;
        } catch (const std::exception& ex) {
            error = ex.what();
            return false; // keep last valid palette
        }
    }

    // Land classification is supplied by geometry, never the sign of height.
    const std::string& elevation_color(double metres) const {
        if (!std::isfinite(metres)) return no_data;
        if (metres < 0) return below_sea_level;
        return band_color(elevation, metres);
    }

    const std::string& depth_color(double metres, MapColorScheme scheme = MapColorScheme::DefaultMap) const {
        return band_color(depth_bands(scheme), metres);
    }

    // Lower bound inclusive; no data is explicit, never converted to zero.
    const std::string& band_color(const std::vector<Band>& bands, double metres) const {
        if (!std::isfinite(metres) || metres < 0 || bands.empty()) return no_data;
        for (auto it = bands.rbegin(); it != bands.rend(); ++it)
            if (metres >= it->from_m) return it->color;
        return no_data;
    }
};
