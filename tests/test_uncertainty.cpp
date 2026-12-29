// GR-083: the uncertainty of a position is an ellipse that settles while a target is tracked.
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace gu = game_uncertainty;
namespace track = game_track_management;
namespace {
const std::filesystem::path root = HARPOON_SOURCE_DIR;
bool near(double a, double b, double by = 1e-6) { return std::abs(a - b) <= by; }

void ellipses() {
    for (const double axis : {0.0, 30.0, 90.0, 135.0, 179.0}) {
        const auto e = gu::ellipse(gu::covariance({4.0, 1.0, axis}));
        CHECK(near(e.major_nm, 4.0) && near(e.minor_nm, 1.0) && near(std::remainder(e.axis_deg - axis, 180.0), 0.0));
    }
    const auto radar = gu::polar(60.0, 40.0, 0.1, 1.0); // Wide across the line of sight.
    CHECK(near(radar.major_nm, 60.0 * gu::RAD) && near(radar.minor_nm, 0.1) && near(radar.axis_deg, 130.0));
    CHECK(near(gu::between(350.0, 10.0), 0.0, 1e-3) || near(gu::between(350.0, 10.0), 180.0, 1e-3));
    CHECK(near(gu::between(80.0, 100.0), 90.0));
}

// Two looks from different sides leave only what they have in common.
void crossing() {
    SideContact c; c.kind = ContactKind::ActiveRadar;
    track::correct_position(c, 0.0, 0.0, gu::Ellipse{5.0, 0.2, 0.0}, 1.0);
    CHECK(near(c.uncertainty_major_nm, 5.0) && near(c.uncertainty_minor_nm, 0.2));
    track::correct_position(c, 0.0, 0.0, gu::Ellipse{5.0, 0.2, 90.0}, 1.0);
    CHECK(c.uncertainty_major_nm < 0.21 && c.uncertainty_minor_nm < 0.21);
}

struct Watch {
    std::map<uint32_t, SideContact> tracks;
    double now = 0.0;
    SideContact& contact() { return tracks[1]; }
    void look(double range, double settle, double seconds) {
        for (double end = now + seconds; now < end; now += 5.0) {
            track::predict(tracks, now);
            track::apply_measurement(contact(), ContactKind::ActiveRadar, 0.0, range, gu::polar(range, 0.0, 0.12, 0.12), now, {settle, {0.03 * range, 0.015 * range, 90.0}});
        }
    }
    void wait(double seconds) { for (double end = now + seconds; now < end; now += 5.0) track::predict(tracks, now); }
    double size() { return contact().uncertainty_major_nm; }
};

void settling() {
    Watch far, old, near_by;
    far.look(80.0, 260.0, 5.0); old.look(80.0, 340.0, 5.0); near_by.look(15.0, 0.0, 5.0);
    const double first = far.size();
    CHECK(first > 2.3 && near(first, old.size()) && near_by.size() < 0.2);
    double last = first;
    for (int minute = 0; minute < 5; ++minute) { far.look(80.0, 260.0, 60.0); old.look(80.0, 340.0, 60.0); CHECK(far.size() < last); CHECK(far.size() < old.size() || old.size() < 0.1); last = far.size(); }
    CHECK(far.size() < 0.1 && far.contact().unsettled_share == 0.0 && far.contact().motion_known);
    // Lost: it grows, and what was gained is lost again.
    last = far.size();
    for (int minute = 0; minute < 5; ++minute) { far.wait(60.0); CHECK(far.size() > last); last = far.size(); }
    CHECK(far.contact().unsettled_share > 0.5 && far.size() > 1.5);
}

// The meeting point is right also for a target nearly as fast as the weapon.
void lead() {
    const auto [x, y] = game_missile_guidance::predicted_aim_point(0.0, 0.0, 3.0, 0.4, true, 0.0, 30.0, 33.5);
    CHECK(near(std::hypot(x, y) / 33.5, (y - 0.4) / 30.0, 1e-3) && std::hypot(x, y) > 8.0);
}

void settings() {
    std::string problem;
    const auto s = fire_control_settings::load(root, problem);
    CHECK(problem.empty() && s.active.seconds(20.0, 1) == 0.0 && s.active.seconds(80.0, 4) > 200.0);
    CHECK(s.active.seconds(120.0, 4) > s.active.seconds(80.0, 4) && s.active.seconds(80.0, 1) > s.active.seconds(80.0, 6) && s.passive.seconds(80.0, 4) > s.active.seconds(80.0, 4));
    CHECK(s.active.seconds(80.0, 0) == s.active.seconds(80.0, 1) && s.active.seconds(80.0, 9) == s.active.seconds(80.0, 6));
    player_folder::elsewhere() = std::filesystem::temp_directory_path() / "harpoon_uncertainty_player";
    std::filesystem::create_directories(player_folder::elsewhere());
    const auto own = player_folder::elsewhere() / "fire_control.json";
    const auto with = [&](const char* text) { std::ofstream(own) << text; return fire_control_settings::load(root, problem); };
    CHECK(with(R"({"active": {"free_nm": 40}})").active.free_nm == 40.0 && problem.empty());
    for (const char* bad : {"[", R"({"active": {"sec_per_nm": -1}})", R"({"passive": {"by_generation": [1, 2]}})", R"({"active": 3})"}) CHECK(with(bad).active.free_nm == s.active.free_nm && !problem.empty());
    std::filesystem::remove_all(player_folder::elsewhere());
}

// Whole: a radar's contact reaches the client as an ellipse across the line of sight.
void on_the_map() {
    using Json = nlohmann::json;
    const auto unit = [](int id, int ship, const char* side, double x, double y) {
        return Json{{"unit_id", id}, {"ship_id", ship}, {"name", std::string("Unit ") + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", 0.0}, {"speed_kts", 0.0}}}};
    };
    Json seer = unit(1, 999000244, "BLUE", 0, 0);
    seer["emcon"] = Json::object({{"radar", "active"}});
    Simulation sim;
    CHECK(sim.load_scenario_json({{"schema_version", "1.1"}, {"map", {{"center_lat", 61.0}, {"center_lon", 2.0}}}, {"environment", Json::object({{"visibility_percent", 100}})}, {"units", Json::array({seer, unit(2, 999000001, "RED", 0, 15)})}}, root));
    CHECK(sim.entities[0].combat_generation == 5);
    for (int i = 0; i < 40; ++i) sim.tick(0.25);
    const auto view = sim.build_snapshot(Side::Blue);
    bool seen = false;
    for (size_t i = 0; i < view.track_count; ++i) if (const auto& t = view.tracks[i]; t.solution != ContactSolution::Exact) {
        seen = true;
        CHECK(t.uncertainty_major_nm >= t.uncertainty_minor_nm && t.uncertainty_minor_nm > 0.0f && t.settling_sec == 0.0f);
    }
    CHECK(seen);
}
}

int main() { ellipses(); crossing(); settling(); lead(); settings(); on_the_map(); std::puts("uncertainty: ok"); }
