#include "map_palette.hpp"
#include "range_presentation.hpp"
#include "contact_presentation.hpp"
#include "label_layout.hpp"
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
    // Both paper charts: the file and the built-in values agree.
    const MapPalette builtin;
    for (const auto& [key, scheme] : {std::pair{"cadrg_modern", MapColorScheme::CadrgModern}, std::pair{"cadrg_classic", MapColorScheme::CadrgClassic}}) {
        const auto& chart = *p.paper_chart(scheme);
        const auto& own = *builtin.paper_chart(scheme);
        const auto same = [](const auto& a, const auto& b) {
            if (a.size() != b.size()) return false;
            for (size_t i = 0; i < a.size(); ++i) if (a[i].from_m != b[i].from_m || a[i].color != b[i].color) return false;
            return true;
        };
        CHECK(same(chart.sea, own.sea) && chart.depth_lines == own.depth_lines && chart.land.size() == own.land.size());
        CHECK(p.depth_color(0, scheme) == root.at(key).at("sea_bands").at(0).at("color").get<std::string>());
        for (size_t i = 0; i < chart.land.size(); ++i)
            CHECK(same(chart.land[i].elevation, own.land[i].elevation) && chart.land[i].level == own.land[i].level &&
                  &chart.tints(chart.land[i].from_pixels_per_nm + 0.01) == &chart.land[i]);
        CHECK(chart.inks.relief == own.inks.relief && chart.inks.contour == own.inks.contour && chart.inks.relief_strength == own.inks.relief_strength);
        for (const auto field : {&MapPalette::PaperChart::coastline, &MapPalette::PaperChart::depth_line, &MapPalette::PaperChart::grid, &MapPalette::PaperChart::text,
                                 &MapPalette::PaperChart::water_text, &MapPalette::PaperChart::river, &MapPalette::PaperChart::border, &MapPalette::PaperChart::urban})
            CHECK(chart.*field == own.*field);
        CHECK(p.for_scheme(scheme).coastline == chart.coastline);
    }
    CHECK(p.chart_land == builtin.chart_land && p.chart_land_night == builtin.chart_land_night && p.chart_depth_lines == builtin.chart_depth_lines);
    CHECK(map_scheme_choice(1) && map_scheme_choice(5) && !map_scheme_choice(4) && !map_scheme_choice(-1) && !map_scheme_choice(6));
    CHECK(p.elevation_color(-1) == root.at("below_sea_level").get<std::string>());
    CHECK(p.elevation_color(std::numeric_limits<double>::quiet_NaN()) == p.no_data);
    CHECK(p.depth_color(-1) == p.no_data);
    CHECK(p.depth_color(0, MapColorScheme::DefaultMap) == "#345A76");
    for (const auto& [key, scheme] : {std::pair{"cmo", MapColorScheme::Cmo}, std::pair{"classic", MapColorScheme::Classic}}) {
        CHECK(p.depth_color(0, scheme) == root.at(key).at("depth_bands").at(0).at("color").get<std::string>());
        CHECK(p.for_scheme(scheme).land == root.at(key).at("land").get<std::string>());
        CHECK(p.for_scheme(scheme).land == MapPalette{}.for_scheme(scheme).land); // File and built-in agree.
    }
    // Night comes from its own section and replaces the land colors too.
    CHECK(p.depth_color(200, MapColorScheme::Night) == root.at("night").at("depth_bands").at(3).at("color").get<std::string>());
    CHECK(p.for_scheme(MapColorScheme::CadrgModern).land == p.land);
    CHECK(p.for_scheme(MapColorScheme::Night).land == root.at("night").at("land").get<std::string>());
    CHECK(p.for_scheme(MapColorScheme::Night).elevation_color(150) ==
          root.at("night").at("elevation_bands").at(1).at("color").get<std::string>());
    CHECK(p.depth.size() == 8 && p.depth.back().from_m == 6000.0);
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
    bad["night"]["land"] = "invalid";
    write(bad);
    CHECK(!p.load(temp, error));
    bad = root;
    bad["cadrg_modern"]["depth_lines_m"] = {200, 50};
    write(bad);
    CHECK(!p.load(temp, error));
    auto without = root;
    without.erase("cadrg_modern"); // Nor the charts.
    without.erase("bathymetric_chart");
    without.erase("night"); // A palette file from before the Night scheme.
    write(without);
    CHECK(p.load(temp, error) && p.for_scheme(MapColorScheme::Night).land == MapPalette{}.night.land);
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
    own.sensors[3].range_requires_emission = 0; // Listening range has a ring of its own (GR-023).
    const auto rings = selected_range_rings(own);
    CHECK(rings.size() == 6 && rings[3].listening);
    CHECK(rings[0].kind == RangeRingKind::Radar && std::abs(rings[0].radius_nm - 56.2) < 0.001);
    CHECK(rings[0].state == RangeRingState::Inactive);
    CHECK(!range_ring_should_draw(rings[0]));
    CHECK(rings[0].label.find("Air Search") != std::string::npos);
    CHECK(rings[1].kind == RangeRingKind::Radar && rings[1].state == RangeRingState::Available);
    CHECK(rings[2].kind == RangeRingKind::Sonar && std::abs(rings[2].radius_nm - 3.0) < 0.001);

    // The map shows one ring per category for the unit under command only.
    own.gun_range_nm = 8.8f;
    own.sensors[0].emitting = 1;
    CHECK(map_range_rings(own, false).empty());
    auto shown = map_range_rings(own, true);
    CHECK(shown.size() == 3); // Longest radar, sonar and gun.
    CHECK(shown[0].label == "Air Search" && std::abs(shown[0].radius_nm - 56.2) < 0.001);
    // Zoomed in, the longest ring that still reaches the view is the useful one.
    CHECK(std::abs(map_range_rings(own, true, {}, 40.0)[0].radius_nm - 14.1) < 0.001);
    CHECK(short_ring_label({RangeRingKind::Radar, "RADAR: AN/STIR (Modified SPG-60)", 48.0, RangeRingState::Available}) == "AN/STIR");
    own.sensors[0].emitting = 0; // A silent radar gives way to the transmitting one.
    CHECK(std::abs(map_range_rings(own, true)[0].radius_nm - 14.1) < 0.001);
    own.sensors[0].emitting = 1;
    RangeDisplayOptions all;
    all.all_units = all.every_sensor = true;
    shown = map_range_rings(own, false, all);
    CHECK(shown.size() == 5 && shown[1].label.find("Surface Search") != std::string::npos);

    // Labels say what the distance applies to; god mode keeps a ring that has no reach now.
    own.sensors[1].range_basis = RangeBasis::Ship;
    CHECK(map_range_rings(own, true, {}, 40.0)[0].label == "Surface Search vs ship");
    TrackState silent = own;
    for (auto& sensor : silent.sensors) { sensor.range_nm = 0.0f; sensor.nominal_range_nm = 0.0f; }
    silent.gun_range_nm = 0.0f; silent.nominal_gun_range_nm = 8.8f;
    CHECK(map_range_rings(silent, true).empty());
    RangeDisplayOptions theory;
    theory.theoretical = true;
    CHECK(map_range_rings(silent, true, theory).size() == 1);

    // Short labels still mark a position that is no longer being updated.
    TrackState contact{};
    std::snprintf(contact.label, sizeof(contact.label), "SKUNK-001");
    contact.solution = ContactSolution::RadarTrack;
    CHECK(map_contact_short_name(contact) == "SKUNK-001");
    contact.solution_age_sec = 90.0f; contact.lost = 1;
    CHECK(map_contact_short_name(contact) == "SKUNK-001 (lost 90 s)");
    contact.solution_age_sec = 750.0f;
    CHECK(map_contact_short_name(contact) == "SKUNK-001 (lost 12 min)");

    // Height or depth beside the name, only when the side knows it.
    TrackState high{};
    high.solution = ContactSolution::RadarTrack; high.is_aircraft = 1; high.elevation_m = 3048.0f;
    CHECK(map_level_text(high).empty());
    high.elevation_known = 1;
    CHECK(map_level_text(high) == "10,000 ft");
    high.elevation_m = 30.0f; high.vertical_rate_mps = 5.0f;
    CHECK(map_level_text(high) == "100 ft \xE2\x86\x91");
    high.solution = ContactSolution::BearingOnly;
    CHECK(map_level_text(high).empty());
    TrackState deep{};
    deep.solution = ContactSolution::Exact; deep.is_submarine = 1; deep.elevation_known = 1; deep.elevation_m = -120.0f; deep.vertical_rate_mps = -1.0f;
    CHECK(map_level_text(deep) == "120 m deep \xE2\x86\x93");
    deep.elevation_m = 0.0f; deep.vertical_rate_mps = 0.0f;
    CHECK(map_level_text(deep) == "surfaced");
    TrackState ship{};
    ship.solution = ContactSolution::Exact; ship.elevation_known = 1; ship.platform_domain = PlatformDomain::Surface;
    CHECK(map_level_text(ship).empty());

    // Labels in a crowd cover neither each other nor any symbol.
    LabelLayout layout;
    std::vector<LabelRequest> crowd;
    for (uint64_t i = 0; i < 9; ++i)
        crowd.push_back({i + 1, 400.0 + 22.0 * static_cast<double>(i % 3), 300.0 + 22.0 * static_cast<double>(i / 3),
                         10.0, 90.0, 16.0, i == 4 ? 4 : 0});
    const LabelBox view{0, 0, 800, 600};
    const LabelBox blocked{430, 200, 100, 60};
    const auto placed = layout.place(crowd, {blocked}, view);
    CHECK(placed.size() == crowd.size() && placed.front().request == 4);
    for (size_t i = 0; i < placed.size(); ++i) {
        CHECK(label_overlap(placed[i].box, blocked) == 0.0);
        for (size_t j = 0; j < i; ++j) CHECK(label_overlap(placed[i].box, placed[j].box) == 0.0);
        for (const auto& r : crowd) CHECK(label_overlap(placed[i].box, {r.x - 10, r.y - 10, 20, 20}) == 0.0);
    }
    // A small movement does not make them jump.
    for (auto& r : crowd) r.x += 0.5;
    const auto moved = layout.place(crowd, {blocked}, view);
    for (size_t i = 0; i < moved.size(); ++i)
        CHECK(moved[i].request == placed[i].request && std::abs(moved[i].box.x - placed[i].box.x - 0.5) < 0.001);
    // Near an edge the label turns inward.
    const auto edge = LabelLayout{}.place({{1, 795, 300, 10, 90, 16, 0}}, {}, view);
    CHECK(edge[0].box.x + edge[0].box.w <= 800.0);
}
