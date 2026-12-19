#include "map_palette.hpp"
#include "range_presentation.hpp"
#include <iostream>
#include <cstdio>
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " << #expr << "\n"; return 1; } } while (false)
#include <limits>
#include <chrono>

int main() {
    MapPalette p;
    std::string error;
    CHECK(p.load(HARPOON_TEST_PALETTE, error));
    std::ifstream input(HARPOON_TEST_PALETTE);
    auto root = nlohmann::json::parse(input);
    CHECK(p.water == root.at("water").get<std::string>() && p.land == root.at("land").get<std::string>());
    CHECK(p.coastline == root.at("coastline").get<std::string>());
    CHECK(p.elevation_contour == root.at("elevation_contour").get<std::string>());
    CHECK(p.depth_contour == root.at("depth_contour").get<std::string>());
    CHECK(p.no_data == root.at("no_data").get<std::string>());
    CHECK(p.base_colors(MapStyle::Tactical).water == root.at("water").get<std::string>());
    CHECK(p.base_colors(MapStyle::Tactical).land == root.at("land").get<std::string>());
    CHECK(p.base_colors(MapStyle::Topographic).water == root.at("styles").at("topographic").at("water").get<std::string>());
    CHECK(p.base_colors(MapStyle::Topographic).land == root.at("styles").at("topographic").at("land").get<std::string>());
    CHECK(p.base_colors(MapStyle::Bathymetric).water == root.at("styles").at("bathymetric").at("water").get<std::string>());
    CHECK(p.base_colors(MapStyle::Bathymetric).land == root.at("styles").at("bathymetric").at("land").get<std::string>());
    for (const auto* key : {"depth_bands", "elevation_bands"}) {
        const bool depth = std::string(key) == "depth_bands";
        const auto& bands = depth ? p.depth : p.elevation;
        const auto& expected = root.at(key);
        CHECK(!bands.empty() && bands.size() == expected.size());
        for (size_t i = 0; i < bands.size(); ++i) {
            const double boundary = expected.at(i).at("from_m").get<double>();
            const auto color = expected.at(i).at("color").get<std::string>();
            CHECK(bands[i].from_m == boundary && bands[i].color == color);
            CHECK((depth ? p.depth_color(boundary) : p.elevation_color(boundary)) == color);
            if (i) {
                const double midpoint = (boundary + bands[i-1].from_m) / 2.0;
                CHECK((depth ? p.depth_color(midpoint) : p.elevation_color(midpoint)) == bands[i-1].color);
            }
        }
        CHECK(p.band_color(bands, bands.back().from_m + 1000) == expected.back().at("color").get<std::string>());
    }
    CHECK(p.elevation_color(-1) == root.at("below_sea_level").get<std::string>());
    CHECK(p.elevation_color(std::numeric_limits<double>::quiet_NaN()) == p.no_data);
    CHECK(p.depth_color(-1) == p.no_data);
    CHECK(p.depth_color(0, MapColorScheme::ONC) == "#8FB7C8");
    CHECK(p.depth_color(200, MapColorScheme::ONC) == "#3D789B");
    CHECK(p.depth_color(1000, MapColorScheme::ONC) == "#285B7D");
    CHECK(p.depth_color(0, MapColorScheme::DefaultMap) == "#345A76");
    CHECK(p.depth.size() == 8 && p.depth.back().from_m == 6000.0);
    CHECK(p.depth_onc.size() == 8 && p.depth_onc.back().from_m == 6000.0);
    CHECK(p.band_color(p.depth, std::numeric_limits<double>::quiet_NaN()) == p.no_data);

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
    CHECK(p.base_colors(MapStyle::Bathymetric).water == root.at("styles").at("bathymetric").at("water").get<std::string>());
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
    CHECK(!p.load(temp, error) && p.elevation_color(-1) == root.at("below_sea_level").get<std::string>());
    auto legacy = root;
    legacy["schema_version"] = 1;
    legacy.erase("styles");
    legacy.erase("below_sea_level");
    write(legacy);
    CHECK(p.load(temp, error));
    CHECK(p.base_colors(MapStyle::Topographic).water == "#112233");
    CHECK(p.base_colors(MapStyle::Bathymetric).land == "#554433");
    CHECK(p.elevation_color(p.elevation.front().from_m) == root.at("elevation_bands").front().at("color").get<std::string>());
    std::filesystem::remove(temp);
    CHECK(!p.load(temp, error) && p.water == "#112233");

    // Each fitted radar and sonar has its own display ring. Radar rings remain
    // visible but are marked inactive while their transmitters are silent.
    TrackState own{};
    own.solution = ContactSolution::Exact;
    own.sensor_count = 3;
    own.sensors[0].family = SensorFamily::Radar;
    std::snprintf(own.sensors[0].name, sizeof(own.sensors[0].name), "Air Search");
    own.sensors[0].range_nm = 56.2f;
    own.sensors[0].range_requires_emission = 1;
    own.sensors[0].emitting = 0;
    own.sensors[1].family = SensorFamily::Radar;
    std::snprintf(own.sensors[1].name, sizeof(own.sensors[1].name), "Surface Search");
    own.sensors[1].range_nm = 14.1f;
    own.sensors[1].range_requires_emission = 1;
    own.sensors[1].emitting = 1;
    own.sensors[2].family = SensorFamily::Sonar;
    std::snprintf(own.sensors[2].name, sizeof(own.sensors[2].name), "Hull Sonar");
    own.sensors[2].range_nm = 3.0f;
    own.sensors[2].range_requires_emission = 1; // Active sonar has a displayable range ring.
    own.sensor_count = 4;
    own.sensors[3].family = SensorFamily::Sonar;
    std::snprintf(own.sensors[3].name, sizeof(own.sensors[3].name), "Passive Towed Array");
    own.sensors[3].range_nm = 20.0f;
    own.sensors[3].range_requires_emission = 0; // Passive sonar range rings are intentionally omitted.
    const auto rings = selected_range_rings(own);
    CHECK(rings.size() == 5);
    CHECK(rings[0].kind == RangeRingKind::Radar && std::abs(rings[0].radius_nm - 56.2) < 0.001);
    CHECK(rings[0].state == RangeRingState::Inactive);
    CHECK(!range_ring_should_draw(rings[0]));
    CHECK(rings[0].label.find("Air Search") != std::string::npos);
    CHECK(rings[1].kind == RangeRingKind::Radar && rings[1].state == RangeRingState::Available);
    CHECK(rings[2].kind == RangeRingKind::Sonar && std::abs(rings[2].radius_nm - 3.0) < 0.001);
}
