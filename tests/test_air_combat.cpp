// GR-090: whether air-to-air missiles hit.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
namespace air = game_air_combat;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

void settings() {
    std::string problem;
    const auto s = air::load(root, problem);
    CHECK(problem.empty());
    // The table: 30 of 100 at zero, 10 for each point, flatter at the bottom.
    CHECK(near(s.chance(0.0), 0.30) && near(s.chance(2.5), 0.55) && near(s.chance(-1.0), 0.20) && near(s.chance(-3.0), 0.06) && near(s.chance(-9.0), 0.01) && near(s.chance(9.0), 0.85));
    // The rulebook's example: AIM-9L against a MiG-23ML with second-generation decoys. The radar counts by the table, not as in the example.
    air::Target flogger; flogger.evades = true; flogger.maneuver = 3.0; flogger.speed_kts = 590; flogger.size = 2; flogger.countermeasures.decoys = 2;
    CHECK(near(s.chance({3.0, 3, true, 2, 2}, flogger), 0.25) && near(s.chance({3.0, 3, true, 3, 2}, flogger), 0.35));
    // One that does not evade is easy, and its decoys do half.
    auto surprised = flogger; surprised.evades = false; CHECK(near(s.chance({3.0, 3, true, 2, 2}, surprised), 0.575));
    // Jammers against radar homing only; infrared jammers the other way round.
    air::Countermeasures jams; jams.radar_jammer = 3;
    CHECK(near(s.countermeasures(jams, false, 3), 1.5) && s.countermeasures(jams, true, 3) == 0.0);
    jams = {0, 2, 0}; CHECK(s.countermeasures(jams, false, 3) == 0.0 && near(s.countermeasures(jams, true, 3), 1.0));
    // Stealth hides from radar, not from a heat seeker.
    air::Target stealthy; stealthy.speed_kts = 600; stealthy.size = 4;
    CHECK(near(s.sum({3.0, 3, false, 3, 2}, stealthy), 2.0) && near(s.sum({3.0, 3, true, 3, 2}, stealthy), 3.0));
    // A sea-skimming missile.
    air::Target skimmer; skimmer.missile = true; skimmer.speed_kts = 560; skimmer.size = 3; skimmer.low = true;
    CHECK(near(s.sum({2.5, 3, false, 4, 2}, skimmer), 2.5 + 0.5 - 1.0 - 4.0) && near(s.sum({2.5, 3, false, 4, 0}, skimmer), 2.0));

    player_folder::elsewhere() = std::filesystem::temp_directory_path() / "harpoon_air_player";
    std::filesystem::create_directories(player_folder::elsewhere());
    const auto own = player_folder::elsewhere() / "air_combat.json";
    const auto with = [&](const char* text) { std::ofstream(own) << text; return air::load(root, problem); };
    CHECK(near(with(R"({"chance":{"at_zero_percent":50}})").chance(0.0), 0.5) && problem.empty());
    CHECK(near(with(R"({"target_size":[1]})").chance(0.0), 0.3) && !problem.empty());
    std::filesystem::remove_all(player_folder::elsewhere());
    player_folder::elsewhere().clear();
}

Json flying(int id, int aircraft, const char* side, double x, double y, double course, double altitude) {
    return {{"unit_id", id}, {"ship_id", aircraft}, {"name", "Unit " + std::to_string(id)}, {"side", side}, {"operating_domain", "AIR"}, {"altitude_m", altitude},
            {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", course}, {"speed_kts", 500}}}};
}
void load(Simulation& sim, int fighter, int target, Json environment = {{"sea_state", 1}}) {
    const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}}, {"environment", std::move(environment)},
        {"units", Json::array({flying(1, fighter, "BLUE", 0, 0, 0, 6000), flying(2, target, "RED", 0, 5, 180, 6000)})}};
    sim.use_seed(1);
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
constexpr int TOMCAT = 10, FULCRUM = 842, ORION = 149;

// Every air-to-air missile in the catalogue has a rating, and aircraft have what their records say.
void records() {
    int rated = 0;
    for (const auto& file : std::filesystem::directory_iterator(root / "database" / "weapons")) {
        Json record; std::ifstream(file.path()) >> record;
        const auto& ga = record.at("game_attributes");
        if (ga.value("role", std::string()) != "air_to_air") continue;
        CHECK(ga.contains("air_to_air_rating") && ga.contains("guidance_generation"));
        ++rated;
    }
    CHECK(rated >= 12);
    Simulation sim; miles::map = {}; load(sim, TOMCAT, FULCRUM);
    CHECK(sim.entities[0].missile_countermeasures.radar_jammer == 2 && sim.entities[1].missile_countermeasures.decoys == 2 && !sim.entities[1].missile_countermeasures.radar_jammer);
}

// The modern fighters: from which decks and runways they fly.
void homes() {
    constexpr int J_11B = 999000270, J_15 = 999000271, SUPER_HORNET = 999000272, SU_35S = 999000273, LINGSHUI = 999000274, NIMITZ = 999000118;
    Simulation sim; miles::map = {}; load(sim, SUPER_HORNET, J_15);
    const auto hornet = sim.entities[0].flight.spec, shark = sim.entities[1].flight.spec;
    const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 18.5}, {"center_lon", 110.5}}}, {"environment", {{"sea_state", 1}}}, {"units", Json::array({
        {{"unit_id", 1}, {"ship_id", LINGSHUI}, {"name", "Base"}, {"side", "RED"}, {"position", {{"latitude", 18.4963}, {"longitude", 109.9881}}}},
        {{"unit_id", 2}, {"ship_id", NIMITZ}, {"name", "Carrier"}, {"side", "BLUE"}, {"position", {{"latitude", 18.0}, {"longitude", 114.5}}}},
        {{"unit_id", 3}, {"ship_id", J_11B}, {"name", "Three"}, {"side", "RED"}, {"based_on", 1}}, {{"unit_id", 4}, {"ship_id", SU_35S}, {"name", "Four"}, {"side", "RED"}, {"based_on", 1}}})}};
    Simulation bases; miles::map = {};
    if (!miles::load_json(bases, file, root)) { std::fprintf(stderr, "%s\n", bases.load_error.c_str()); std::exit(1); }
    const auto& runway = bases.entities[0].host; const auto& deck = bases.entities[1].host;
    CHECK(runway.takes(hornet) && runway.takes(shark) && deck.takes(hornet));
    CHECK(!deck.takes(shark)); // It needs a ski-jump, not a catapult.
}

void in_flight() {
    Simulation sim; miles::map = {}; load(sim, TOMCAT, FULCRUM);
    Entity& fighter = sim.entities[0]; Entity& target = sim.entities[1];
    CHECK(Simulation::fighter_radar_generation(fighter) == 0); // Its radar is off.
    fighter.radar_active = true; fighter.doctrine[DoctrineField::Radar] = static_cast<uint8_t>(EmconMode::Active);
    CHECK(Simulation::fighter_radar_generation(fighter) == 3);

    Entity missile{};
    missile.id = 900; missile.is_missile = true; missile.side = Side::Blue; missile.missile_launcher_id = 1; missile.speed_kts = 2000;
    to_east(missile.lon) = east(target.lon); to_north(missile.lat) = north(target.lat); missile.vertical.domain = OperatingDomain::Air; missile.vertical.altitude_m = 6000; missile.target_id = 2;
    missile.missile_damage_dp = 5;
    missile.munition.kind = Munition::Sam; missile.munition.air_rating = 2.5; missile.munition.radar_generation = 3; missile.munition.guidance_generation = 3;
    target.speed_kts = 600;
    const double easy = sim.air_missile_chance(missile, target);
    target.evading_missile_until_sec = sim.sim_time + 1.0;
    const double hard = sim.air_missile_chance(missile, target);
    CHECK(near(easy, 0.6250) && near(hard, 0.15)); // 2.5 + 1, less 0.25; and less 4.5 and 0.5.

    // What the sum says is what happens.
    int hits = 0;
    const Entity fresh = target;
    for (int i = 0; i < 4000; ++i) {
        sim.sim_time = i * 3.0;
        Entity& at = sim.entities[1]; at = fresh; at.evading_missile_until_sec = sim.sim_time + 1.0;
        Entity shot = missile; shot.id = 1000u + static_cast<uint32_t>(i);
        sim.update_sam(shot, 0.1);
        hits += !at.alive || at.dp < fresh.dp;
    }
    CHECK(std::abs(hits / 4000.0 - hard) < 0.02);

    // A slow patrol aircraft is a far easier target than a fighter.
    Simulation easy_one; miles::map = {}; load(easy_one, TOMCAT, ORION);
    Entity& patrol = easy_one.entities[1]; patrol.speed_kts = 250; patrol.evading_missile_until_sec = easy_one.sim_time + 1.0;
    CHECK(easy_one.air_missile_chance(missile, patrol) > 0.75);
}

// A fighter defends itself against a missile that comes at it, from an aircraft or from a ship: with
// what can hit it, and otherwise only by evading.
void missile_against_missile() {
    const auto fires = [](int fighter, double kts, const char* without, Munition kind = Munition::Sam) {
        Simulation sim; miles::map = {}; load(sim, fighter, FULCRUM);
        Entity& own = sim.entities[0]; Entity& target = sim.entities[1];
        own.radar_active = true;
        for (auto& weapon : own.weapon_inventory) if (*without && weapon.name.find(without) != std::string::npos) weapon.quantity = 0;
        target.is_missile = true; target.munition.kind = kind; target.speed_kts = kts;
        SideContact contact{}; contact.classified = true; contact.contact_type = "hostile_anti_ship_missile"; contact.fcs_quality = FireControlQuality::Positional; contact.kind = ContactKind::ActiveRadar;
        to_north(contact.estimated_lat) = 5; contact.last_evidence_sec = contact.last_position_sec = sim.sim_time; contact.motion_known = true; contact.estimated_speed_kts = kts; contact.estimated_heading_deg = 180;
        sim.blue_contacts[2] = contact;
        const size_t before = sim.entities.size();
        sim.evaluate_defense_doctrine(own);
        return sim.entities.size() > before ? std::string(sim.entities.back().name) : std::string();
    };
    CHECK(fires(TOMCAT, 1434, "").find("AIM-9") != std::string::npos); // A Sidewinder's speed. Not with the Phoenix, though it reaches farther.
    CHECK(fires(TOMCAT, 1434, "AIM-9").find("AIM-7") != std::string::npos);
    CHECK(fires(TOMCAT, 2500, "").empty());                             // Too fast: it only evades.
    CHECK(!fires(TOMCAT, 2100, "", Munition::AntiShip).empty());        // A missile against ships flies for minutes.
    CHECK(fires(TOMCAT, 3500, "AIM-9", Munition::AntiShip).empty());    // But this one it would hardly ever hit.
}

// 7.4.2: infrared missiles do not see through clouds; radar does.
void clouds() {
    const auto refused = [](double low, double high, const char* name) {
        Simulation sim; miles::map = {}; load(sim, TOMCAT, FULCRUM, {{"sea_state", 1}, {"clouds", Json::array({{{"base_m", low}, {"top_m", high}, {"cover", "solid"}}})}});
        Entity& fighter = sim.entities[0]; Entity& target = sim.entities[1];
        SideContact contact{}; contact.classified = true; contact.contact_type = "air"; contact.fcs_quality = FireControlQuality::Positional;
        to_north(contact.estimated_lat) = 5; contact.last_evidence_sec = sim.sim_time; contact.motion_known = true; contact.estimated_heading_deg = 180; contact.estimated_speed_kts = 500;
        sim.blue_contacts[2] = contact;
        for (auto& weapon : fighter.weapon_inventory) if (weapon.name.find(name) != std::string::npos)
            return sim.gr017_refusal(fighter, target, weapon, Munition::Sam, false).find("clouds") != std::string::npos;
        CHECK(false); return false;
    };
    CHECK(refused(5000, 7000, "AIM-9") && !refused(5000, 7000, "AIM-7") && !refused(1000, 2000, "AIM-9"));
}
// A crew notices the radar that guides a missile onto them, but not one that only follows them: then
// the first sign is the missile's own radar, in the last miles.
void warning() {
    const auto noticed = [](std::vector<std::string> roles, double missile_y) {
        Simulation sim; miles::map = {}; load(sim, TOMCAT, FULCRUM);
        Entity& fighter = sim.entities[0]; Entity& target = sim.entities[1];
        fighter.radar_active = true; fighter.doctrine[DoctrineField::Radar] = static_cast<uint8_t>(EmconMode::Active);
        to_north(target.lat) = 40;
        Entity shot{};
        shot.id = 900; shot.is_missile = true; shot.side = Side::Blue; shot.missile_launcher_id = 1; shot.target_id = 2; shot.speed_kts = 2000; shot.fuel_remaining_nm = 60; to_north(shot.lat) = missile_y;
        shot.vertical.domain = OperatingDomain::Air; shot.vertical.altitude_m = 6000;
        shot.munition.kind = Munition::Sam; shot.munition.own_radar = true; shot.munition.director_roles = std::move(roles);
        sim.update_sam(shot, 0.1);
        CHECK(shot.alive);
        return target.guided_on_until_sec > sim.sim_time;
    };
    CHECK(noticed({"air_tracking", "radar_illumination"}, 10)); // Like the Phoenix.
    CHECK(!noticed({"air_tracking"}, 10));                      // Like the AMRAAM, PL-12 and R-77.
    CHECK(noticed({"air_tracking"}, 35));                       // Now on its own radar.
}
} // namespace

int main() {
    settings();
    records();
    homes();
    in_flight();
    clouds();
    missile_against_missile();
    warning();
    std::puts("GR-090 air-to-air missiles: ok");
}
