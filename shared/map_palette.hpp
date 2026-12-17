#pragma once

#include <nlohmann/json.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

// Client presentation only. Values are not terrain data or navigation limits.
struct MapPalette {
    struct Band {
        double from_m;
        std::string color;
    };
    std::string water = "#0B2233";
    std::string land = "#514735";
    std::string coastline = "#A69A82";
    std::string elevation_contour = "#B18A60";
    std::string depth_contour = "#6489A3";
    std::string no_data = "#454B50";
    std::vector<Band> elevation{{0,"#514735"},{100,"#665339"},{300,"#806348"},
        {600,"#947C61"},{1000,"#AB967E"},{2000,"#C5B9A6"},{4000,"#DFDAD0"}};
    std::vector<Band> depth{{0,"#527E9C"},{10,"#416B88"},{50,"#305570"},
        {200,"#23425A"},{1000,"#183247"},{3000,"#102739"},{6000,"#0B2233"}};

    static std::string read_color(const nlohmann::json& v) {
        const auto color = v.get<std::string>();
        if (color.size() != 7 || color[0] != '#' ||
            color.find_first_not_of("0123456789abcdefABCDEF",1) != std::string::npos)
            throw std::runtime_error("expected an opaque #RRGGBB color");
        return color;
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
            if (!root.is_object() || root.at("schema_version") != 1)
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
            *this = std::move(next);
            error.clear();
            return true;
        } catch (const std::exception& ex) {
            error = ex.what();
            return false; // keep last valid palette
        }
    }

    // Lower bound inclusive; no data is explicit, never converted to zero.
    const std::string& band_color(const std::vector<Band>& bands, double metres) const {
        if (!std::isfinite(metres) || metres < 0 || bands.empty()) return no_data;
        for (auto it = bands.rbegin(); it != bands.rend(); ++it)
            if (metres >= it->from_m) return it->color;
        return no_data;
    }
};
