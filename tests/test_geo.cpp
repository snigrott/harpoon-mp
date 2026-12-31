// GR-007: the one place for distances, bearings and movement; and nobody works them out anywhere else.
#include "geo.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
bool near(double a, double b, double by = 1e-9) { return std::abs(a - b) <= by; }
bool same_course(double a, double b, double by = 1e-9) { return std::abs(std::remainder(a - b, 360.0)) <= by; }

// Vincenty's inverse formula on the ellipsoid of WGS 84, in nautical miles: what the sphere is measured against.
double vincenty(globe::Point p, globe::Point q) {
    constexpr double a = 6378137.0, f = 1.0 / 298.257223563, b = a * (1.0 - f);
    const double L = globe::wrapped(q.lon - p.lon) * globe::Radian;
    const double u1 = std::atan((1.0 - f) * std::tan(p.lat * globe::Radian)), u2 = std::atan((1.0 - f) * std::tan(q.lat * globe::Radian));
    double lambda = L, before, sin_s = 0, cos_s = 0, sigma = 0, cos2_alpha = 0, cos_2m = 0;
    int turns = 0;
    do {
        const double sl = std::sin(lambda), cl = std::cos(lambda);
        sin_s = std::hypot(std::cos(u2) * sl, std::cos(u1) * std::sin(u2) - std::sin(u1) * std::cos(u2) * cl);
        if (sin_s == 0.0) return 0.0;
        cos_s = std::sin(u1) * std::sin(u2) + std::cos(u1) * std::cos(u2) * cl;
        sigma = std::atan2(sin_s, cos_s);
        const double sin_alpha = std::cos(u1) * std::cos(u2) * sl / sin_s;
        cos2_alpha = 1.0 - sin_alpha * sin_alpha;
        cos_2m = cos2_alpha > 0.0 ? cos_s - 2.0 * std::sin(u1) * std::sin(u2) / cos2_alpha : 0.0;
        const double C = f / 16.0 * cos2_alpha * (4.0 + f * (4.0 - 3.0 * cos2_alpha));
        before = lambda;
        lambda = L + (1.0 - C) * f * sin_alpha * (sigma + C * sin_s * (cos_2m + C * cos_s * (2.0 * cos_2m * cos_2m - 1.0)));
    } while (std::abs(lambda - before) > 1e-12 && ++turns < 200);
    CHECK(turns < 200);
    const double uu = cos2_alpha * (a * a - b * b) / (b * b);
    const double A = 1.0 + uu / 16384.0 * (4096.0 + uu * (-768.0 + uu * (320.0 - 175.0 * uu))), B = uu / 1024.0 * (256.0 + uu * (-128.0 + uu * (74.0 - 47.0 * uu)));
    const double d = B * sin_s * (cos_2m + B / 4.0 * (cos_s * (2.0 * cos_2m * cos_2m - 1.0) - B / 6.0 * cos_2m * (4.0 * sin_s * sin_s - 3.0) * (4.0 * cos_2m * cos_2m - 3.0)));
    return b * A * (sigma - d) / 1852.0;
}

void sphere() {
    const globe::Point andoya{16.144, 69.293}, severomorsk{33.249, 69.032}, bergen{5.218, 60.293}, sumburgh{-1.295, 59.879}, pearl{-157.95, 21.35}, midway{-177.38, 28.21}, wake{166.64, 19.28};
    double worst = 0.0;
    for (const auto& [p, q] : {std::pair{andoya, severomorsk}, {bergen, sumburgh}, {pearl, midway}, {midway, wake}, {andoya, pearl}, {bergen, wake}}) {
        const double nm = globe::miles(p, q), real = vincenty(p, q);
        worst = std::max(worst, std::abs(nm / real - 1.0));
        CHECK(near(nm, globe::miles(q, p)));
    }
    std::printf("the sphere is off by %.2f%% at most; Andoya to Severomorsk %.1f nm, really %.1f\n", worst * 100.0, globe::miles(andoya, severomorsk), vincenty(andoya, severomorsk));
    CHECK(worst < 0.006);
    CHECK(globe::miles(andoya, andoya) == 0.0 && near(globe::miles(globe::Point{0, 0}, globe::Point{1, 0}), 60.0) && near(globe::miles(globe::Point{179.5, 0}, globe::Point{-179.5, 0}), 60.0) && near(globe::miles(globe::Point{0, 90}, globe::Point{77, 89}), 60.0));
}

void places() {
    struct Unit { double lon, lat; } bodo{14.4, 67.28};
    struct Point { double x, y; } north{14.4, 68.28};
    CHECK(near(geo::distance(bodo, north), 60.0) && near(geo::bearing(bodo, north), 0.0) && near(geo::bearing(north, bodo), 180.0) && geo::distance(bodo, bodo) == 0.0 && geo::bearing(bodo, bodo) == 0.0);
    // Anywhere on the globe, a few feet or half an ocean away; across 180 degrees and close to a pole too.
    for (const geo::Place a : {geo::Place{0, 0}, {3.5, 61.3}, {33.2, 69.0}, {-179.99, -45.0}, {179.9, 78.0}, {12.0, 89.0}, {-70.0, -89.5}})
        for (const double nm : {0.001, 0.5, 33.0, 700.0, 3000.0})
            for (double course = 0.0; course < 360.0; course += 7.3) {
                const auto there = geo::ahead(a, course, nm);
                CHECK(geo::valid(there) && std::abs(there.lon) <= 180.0);
                CHECK(near(geo::distance(a, there), nm, 1e-7) && same_course(geo::bearing(a, there), course, nm < 0.01 ? 1e-4 : 1e-6));
                CHECK(near(globe::miles(a, there), nm, 1e-6) && same_course(globe::bearing(a, there), geo::bearing(a, there), nm < 0.01 ? 1e-3 : 1e-5));
                CHECK(geo::bearing(a, there) >= 0.0 && geo::bearing(a, there) < 360.0);
                CHECK(geo::distance(geo::moved(a, geo::offset(a, there)), there) < 1e-7);
                CHECK(near(geo::distance(a, geo::between(a, there, 0.25)), nm / 4.0, 1e-7) && near(geo::distance(geo::between(a, there, 0.25), there), nm * 0.75, 1e-7));
                const auto seen = geo::seen_from(a, course - 90.0, there);
                CHECK(near(seen.ahead, 0.0, 1e-6) && near(seen.right, nm, 1e-6));
                // The course at the other end is the one back, turned round.
                CHECK(same_course(geo::onward(a, course, there), geo::bearing(there, a) + 180.0, nm < 0.01 ? 1e-4 : 1e-6));
                if (nm < 1.0) continue;
                const auto half = geo::between(a, there, 0.5), beside = geo::ahead(half, geo::bearing(half, there) + 90.0, 4.0);
                CHECK(near(geo::passes(a, there, beside), 4.0, 1e-6) && near(geo::passes(a, there, geo::ahead(a, course + 180.0, 3.0)), 3.0, 1e-6));
            }
    // Two who both see the same thing from far apart find it, although north is not the same way for them.
    const geo::Place one{5.0, 66.0}, two{12.0, 67.0}, thing{10.0, 70.0};
    const auto meet = geo::crossing(one, geo::bearing(one, thing), two, geo::bearing(two, thing));
    CHECK(meet && geo::distance(meet->at, thing) < 1e-6 && near(meet->from_a, geo::distance(one, thing), 1e-6) && near(meet->from_b, geo::distance(two, thing), 1e-6));
    CHECK(near(meet->sine, std::abs(std::sin((geo::bearing(thing, one) - geo::bearing(thing, two)) * geo::Radian)), 1e-9));
    CHECK(!geo::crossing(one, geo::bearing(one, thing) + 180.0, two, geo::bearing(two, thing)) && !geo::crossing(one, 0.0, one, 0.0));
    // Straight on for 300 nm, a mile at a time.
    geo::Place at = one;
    double course = 80.0;
    for (int i = 0; i < 300; ++i) { const auto next = geo::ahead(at, course, 1.0); course = geo::onward(at, course, next); at = next; }
    CHECK(geo::distance(at, geo::ahead(one, 80.0, 300.0)) < 1e-6);
    // Miles of a scenario file.
    const geo::Chart chart{61.3, 178.0};
    for (const geo::Miles p : {geo::Miles{0, 0}, {300, -200}, {-500, 700}}) {
        const auto back = chart.miles(chart.place(p.x, p.y));
        CHECK(near(back.x, p.x, 1e-6) && near(back.y, p.y, 1e-6) && std::abs(chart.place(p.x, p.y).lon) <= 180.0);
    }
}

// Whoever subtracts coordinates, or knows how long a degree is, belongs into geo.hpp.
void nobody_else() {
    const std::filesystem::path root = HARPOON_SOURCE_DIR;
    const std::regex by_hand(R"((lon|lat)\)? [-+] [\w\.\->\(\)\*\[\]:]*(lon|lat)\b|(\.|->)(lon|lat) (\+=|-=)|(lon|lat) \+ (std::sin|std::cos)|60\.0 \* std::cos\(|hypot\([^,]*(lon|lat)\b)");
    int found = 0, files = 0;
    for (const char* folder : {"shared", "server"})
        for (const auto& entry : std::filesystem::recursive_directory_iterator(root / folder)) {
            const auto name = entry.path().filename().string(), kind = entry.path().extension().string();
            if ((kind != ".hpp" && kind != ".cpp") || name == "geo.hpp" || name == "globe.hpp" || name == "sea_use.hpp" || name == "sea_way.hpp" || name == "airways.hpp" || name == "air_use.hpp" || name == "scenario_shipping.hpp" ||
                name == "game_sensor_environment.hpp") continue; // Lines of a chart file, and boxes on it, are straight there.
            ++files;
            std::ifstream input(entry.path());
            std::string line;
            for (int number = 1; std::getline(input, line); ++number)
                if (std::regex_search(line, by_hand)) { ++found; std::fprintf(stderr, "%s:%d works out a place by hand; use geo.hpp: %s\n", name.c_str(), number, line.c_str()); }
        }
    CHECK(files > 100 && found == 0);
}
}

int main() {
    sphere();
    places();
    nobody_else();
    std::puts("geo: ok");
}
