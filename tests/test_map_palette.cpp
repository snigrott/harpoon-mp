#include "map_palette.hpp"
#include <iostream>
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " << #expr << "\n"; return 1; } } while (false)
#include <limits>
#include <chrono>

int main() {
    MapPalette p;
    std::string error;
    CHECK(p.load(HARPOON_TEST_PALETTE, error));
    CHECK(p.water == "#0B2233" && p.land == "#514735");
    CHECK(p.band_color(p.depth, 0) == "#527E9C");
    CHECK(p.band_color(p.depth, 9.99) == "#527E9C");
    CHECK(p.band_color(p.depth, 10) == "#416B88");
    CHECK(p.band_color(p.depth, 9000) == p.water);
    CHECK(p.base_colors(MapStyle::Tactical).water == "#0B2233");
    CHECK(p.base_colors(MapStyle::Topographic).water == "#132C3E");
    CHECK(p.base_colors(MapStyle::Bathymetric).land == "#514735");
    const std::vector<double> bounds{0,100,200,300,600,1200,1800,2700,3600,5000};
    CHECK(p.elevation.size() == bounds.size());
    for (size_t i = 0; i < bounds.size(); ++i) {
        CHECK(p.elevation[i].from_m == bounds[i]);
        CHECK(p.elevation_color(bounds[i]) == p.elevation[i].color);
        if (i) CHECK(p.elevation_color(bounds[i] - 0.01) == p.elevation[i-1].color);
    }
    CHECK(p.elevation_color(9000) == "#D7D7D7");
    CHECK(p.elevation_color(-1) == "#344E43");
    CHECK(p.elevation_color(std::numeric_limits<double>::quiet_NaN()) == p.no_data);
    CHECK(p.depth_color(-1) == p.no_data);
    CHECK(p.band_color(p.depth, std::numeric_limits<double>::quiet_NaN()) == p.no_data);

    std::ifstream input(HARPOON_TEST_PALETTE);
    auto root = nlohmann::json::parse(input);
    auto temp = std::filesystem::temp_directory_path() /
        ("harpoon-map-palette-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    auto write = [&](const nlohmann::json& j) { std::ofstream out(temp); out << j; };
    root["water"] = "#112233";
    root["land"] = "#554433";
    root["styles"]["topographic"]["water"] = "#223344";
    write(root);
    CHECK(p.load(temp, error));
    CHECK(p.water == "#112233" && p.land == "#554433");
    CHECK(p.base_colors(MapStyle::Tactical).water == "#112233");
    CHECK(p.base_colors(MapStyle::Topographic).water == "#223344");
    CHECK(p.base_colors(MapStyle::Bathymetric).water == "#0B2233");
    auto bad = root;
    bad["water"] = "blue";
    write(bad);
    CHECK(!p.load(temp, error) && !error.empty() && p.water == "#112233");
    bad = root;
    bad["depth_bands"][1]["from_m"] = 0;
    write(bad);
    CHECK(!p.load(temp, error) && p.water == "#112233");
    bad = root;
    bad.erase("land");
    write(bad);
    CHECK(!p.load(temp, error) && p.land == "#554433");
    bad = root;
    bad["styles"]["topographic"]["water"] = "invalid";
    write(bad);
    CHECK(!p.load(temp, error) && p.base_colors(MapStyle::Topographic).water == "#223344");
    bad = root;
    bad["below_sea_level"] = "invalid";
    write(bad);
    CHECK(!p.load(temp, error) && p.elevation_color(-1) == "#344E43");
    auto legacy = root;
    legacy["schema_version"] = 1;
    legacy.erase("styles");
    legacy.erase("below_sea_level");
    write(legacy);
    CHECK(p.load(temp, error));
    CHECK(p.base_colors(MapStyle::Topographic).water == "#112233");
    CHECK(p.base_colors(MapStyle::Bathymetric).land == "#554433");
    CHECK(p.elevation_color(200) == "#747B4D");
    std::filesystem::remove(temp);
    CHECK(!p.load(temp, error) && p.water == "#112233");
}
