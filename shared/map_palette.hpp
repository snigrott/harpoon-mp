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
// The numbers are kept in the client settings. CmoChart is Cmo with the land of the modern paper chart.
enum class MapColorScheme { DefaultMap, CadrgModern, Night, Cmo, Classic, CadrgClassic, CmoChart };
inline bool map_scheme_choice(int number) { return number >= 0 && number <= static_cast<int>(MapColorScheme::CmoChart); }
// Harpoon Classic remembers a choice of its own, as it does for symbols.
inline const char* map_scheme_key(bool classicTheme) { return classicTheme ? "map/classic_colors" : "map/colors"; }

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

    // Land tints for one range of the zoom. "level" is for nearly level ground at any height;
    // empty means the height tint applies there too.
    struct LandTints {
        double from_pixels_per_nm = 0.0;
        std::string level;
        std::vector<Band> elevation;
    };
    struct ReliefInks { // Shaded relief and height lines; no contour color, no lines.
        std::string relief = "#000000";
        double relief_strength = 0.11;
        std::string contour{};
        double contour_strength = 0.0;
    };
    // The look of the paper charts that CADRG was scanned from; see GR-006.
    struct PaperChart {
        std::vector<Band> sea;
        std::vector<double> depth_lines;
        std::vector<LandTints> land;
        ReliefInks inks;
        std::string coastline, depth_line, grid, text, water_text, river, border, urban;

        const LandTints& tints(double pixels_per_nm) const {
            const LandTints* chosen = &land.front();
            for (const auto& tints : land)
                if (pixels_per_nm >= tints.from_pixels_per_nm) chosen = &tints;
            return *chosen;
        }
    };
    // Modern: heights as on a TPC, level ground green as on an ONC, faint steps of depth.
    PaperChart cadrg_modern{
        {{0,"#CBE0EF"},{50,"#C1D9EB"},{200,"#B3CEE4"},{1000,"#A8C6DF"},{2000,"#9EBED9"},{3000,"#95B6D3"}},
        {50, 200, 1000, 2000, 3000, 4000, 5000, 6000},
        {{0, "#CCDDBC", {{0,"#FFFCE8"},{150,"#FFF9BE"},{300,"#FEF08C"},{600,"#FBD668"},{1500,"#F8B650"},{2700,"#F2903C"}}}},
        {"#6B4E28", 0.15, "#9A6A35", 0.55},
        "#2B3A44", "#3A76AA", "#10161A", "#1A1A1A", "#1F5FA8", "#3F7FB5", "#9A6FA8", "#F2C230"};
    // Classic: the ONC of 1:1,000,000, and closer in the older TPC of 1:500,000. The sea is one color.
    PaperChart cadrg_classic{
        {{0,"#B6CADA"}},
        {200, 2000, 4000},
        {{0, "#B4C8B4", {{0,"#DCE3D6"},{1500,"#E8E7AD"},{2700,"#E3DE93"}}},
         {10, "", {{0,"#D8C9B0"},{150,"#CFBA80"},{300,"#CDAD51"},{600,"#C89536"},{1500,"#C37422"},{2700,"#C16018"}}}},
        {"#6E524E", 0.2, "#7A5A50", 0.45},
        "#2B3A44", "#5C86A8", "#061415", "#1A1A1A", "#2968AF", "#3F7FB5", "#8A7A8E", "#E8D44E"};

    const PaperChart* paper_chart(MapColorScheme scheme) const {
        return scheme == MapColorScheme::CadrgModern ? &cadrg_modern : scheme == MapColorScheme::CadrgClassic ? &cadrg_classic : nullptr;
    }

    // The Bathymetric style: depth lines in every scheme, and land in the brown of nautical charts.
    std::string chart_land = "#C9B97A", chart_land_night = "#867B51";
    std::vector<double> chart_depth_lines{10, 50, 100, 200, 500, 1000, 2000, 3000, 4000, 5000, 6000};

    // A chart that belongs to a client theme. Unlike the depth-only schemes
    // above it also replaces the land colors.
    struct Chart {
        std::string land, topographic_land, coastline, below_sea_level;
        std::vector<Band> elevation, depth;
    };
    Chart night{"#2D302C", "#33402F", "#7A8074", "#272C2A",
        {{0,"#2D302C"},{100,"#353A2F"},{200,"#3F4233"},{300,"#4A4937"},{600,"#574F3A"},
         {1200,"#5C4B39"},{1800,"#574238"},{2700,"#625248"},{3600,"#736860"},{5000,"#8F8983"}},
        {{0,"#203D4C"},{10,"#1D3846"},{50,"#1A3240"},{200,"#152A36"},
         {1000,"#12242F"},{2000,"#0F1F29"},{3000,"#0D1B24"},{6000,"#0A161D"}}};
    Chart cmo{"#2F3A2A", "#35462D", "#8A8F45", "#28322A",
        {{0,"#2F3A2A"},{100,"#3F4F30"},{200,"#566238"},{300,"#6F7043"},{600,"#87774A"},
         {1200,"#8A6B45"},{1800,"#7D5A40"},{2700,"#8C7460"},{3600,"#A5978A"},{5000,"#CFCCC6"}},
        {{0,"#12305C"},{10,"#102B54"},{50,"#0E274D"},{200,"#0B2145"},
         {1000,"#091C3B"},{2000,"#071732"},{3000,"#06132B"},{6000,"#050F24"}}};
    // Harpoon Classic: one cyan sea at every depth. The heights are for the Topographic style only.
    Chart classic{"#808080", "#8C8458", "#404040", "#6E6E6E",
        {{0,"#6F7F45"},{100,"#7C8449"},{200,"#8C8458"},{300,"#9A8A60"},{600,"#A58E68"},
         {1200,"#A08660"},{1800,"#957A5C"},{2700,"#A8957F"},{3600,"#C4BBB0"},{5000,"#E8E6E2"}},
        {{0,"#00FFFF"}}};

    const Chart* chart(MapColorScheme scheme) const {
        switch (scheme) {
            case MapColorScheme::Night: return &night;
            case MapColorScheme::Cmo:
            case MapColorScheme::CmoChart: return &cmo;
            case MapColorScheme::Classic: return &classic;
            default: return nullptr;
        }
    }

    // The palette with the land colors of one scheme in place.
    MapPalette for_scheme(MapColorScheme scheme) const {
        MapPalette result = *this;
        const Chart* colors = chart(scheme);
        if (const PaperChart* paper = paper_chart(scheme)) result.coastline = paper->coastline;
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
        const PaperChart* paper = paper_chart(scheme);
        return paper ? paper->sea : depth;
    }

    static std::string read_color(const nlohmann::json& v) {
        const auto color = v.get<std::string>();
        if (color.size() != 7 || color[0] != '#' ||
            color.find_first_not_of("0123456789abcdefABCDEF",1) != std::string::npos)
            throw std::runtime_error("expected an opaque #RRGGBB color");
        return color;
    }

    static double read_number(const nlohmann::json& v) {
        const double number = v.get<double>();
        if (!std::isfinite(number) || number < 0.0) throw std::runtime_error("expected a number of zero or more");
        return number;
    }

    static std::vector<double> read_depths(const nlohmann::json& v) {
        std::vector<double> depths;
        for (const auto& entry : v) {
            depths.push_back(read_number(entry));
            if (depths.size() > 1 && depths.back() <= depths[depths.size() - 2]) throw std::runtime_error("depth lines must increase");
        }
        if (depths.size() > 40) throw std::runtime_error("too many depth lines");
        return depths;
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
            // Optional, so that a palette edited before these existed still loads.
            for (const auto& [key, colors] : {std::pair{"night", &next.night}, std::pair{"cmo", &next.cmo},
                                              std::pair{"classic", &next.classic}}) {
                if (!root.contains(key)) continue;
                const auto& v = root.at(key);
                colors->land = read_color(v.at("land"));
                colors->topographic_land = read_color(v.at("topographic_land"));
                colors->coastline = read_color(v.at("coastline"));
                colors->below_sea_level = read_color(v.at("below_sea_level"));
                colors->elevation = read_bands(v.at("elevation_bands"));
                colors->depth = read_bands(v.at("depth_bands"));
            }
            for (const auto& [key, chart] : {std::pair{"cadrg_modern", &next.cadrg_modern}, std::pair{"cadrg_classic", &next.cadrg_classic}}) {
                if (!root.contains(key)) continue;
                const auto& v = root.at(key);
                chart->sea = read_bands(v.at("sea_bands"));
                chart->depth_lines = read_depths(v.at("depth_lines_m"));
                chart->land.clear();
                for (const auto& tints : v.at("land"))
                    chart->land.push_back({read_number(tints.at("from_pixels_per_nm")), tints.contains("level") ? read_color(tints.at("level")) : std::string{},
                        read_bands(tints.at("elevation_bands"))});
                if (chart->land.empty()) throw std::runtime_error("a chart needs land tints");
                chart->inks = {read_color(v.at("relief")), read_number(v.at("relief_strength")), read_color(v.at("contour")), read_number(v.at("contour_strength"))};
                for (const auto& [name, color] : {std::pair{"coastline", &chart->coastline}, std::pair{"depth_line", &chart->depth_line}, std::pair{"grid", &chart->grid},
                         std::pair{"text", &chart->text}, std::pair{"water_text", &chart->water_text}, std::pair{"river", &chart->river},
                         std::pair{"border", &chart->border}, std::pair{"urban", &chart->urban}})
                    *color = read_color(v.at(name));
            }
            if (root.contains("bathymetric_chart")) {
                const auto& v = root.at("bathymetric_chart");
                next.chart_land = read_color(v.at("land"));
                next.chart_land_night = read_color(v.at("land_night"));
                next.chart_depth_lines = read_depths(v.at("depth_lines_m"));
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
