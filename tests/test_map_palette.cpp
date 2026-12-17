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
    CHECK(p.band_color(p.elevation, 4000) == "#DFDAD0");
    CHECK(p.band_color(p.elevation, -1) == p.no_data);
    CHECK(p.band_color(p.depth, std::numeric_limits<double>::quiet_NaN()) == p.no_data);

    std::ifstream input(HARPOON_TEST_PALETTE);
    auto root = nlohmann::json::parse(input);
    auto temp = std::filesystem::temp_directory_path() /
        ("harpoon-map-palette-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    auto write = [&](const nlohmann::json& j) { std::ofstream out(temp); out << j; };
    root["water"] = "#112233";
    root["land"] = "#554433";
    write(root);
    CHECK(p.load(temp, error));
    CHECK(p.water == "#112233" && p.land == "#554433");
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
    std::filesystem::remove(temp);
    CHECK(!p.load(temp, error) && p.water == "#112233");
}
