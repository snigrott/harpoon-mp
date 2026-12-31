// GR-115: missiles that home on a radar. GR-116: one of a salvo flies ahead.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int BURKE = 999000244, INTRUDER = 999000125, HARM = 999000284, GRANIT = 109;

Json unit(int id, int ship, const char* side, double x, double y) {
    return {{"unit_id", id}, {"ship_id", ship}, {"name", "Unit " + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", 0.0}, {"speed_kts", 12.0}}}};
}
void load(Simulation& sim, Json units) {
    miles::map = {};
    const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}}, {"environment", {{"sea_state", 1}}}, {"units", std::move(units)}};
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity harm(uint32_t id, double y, int generation) {
    Entity m{};
    m.id = id; m.is_missile = true; m.side = Side::Blue; m.missile_launcher_id = 1; m.fired_at_id = 2; m.alive = true;
    std::snprintf(m.name, sizeof(m.name), "Test HARM");
    to_east(m.lon) = 0; to_north(m.lat) = y; m.heading_deg = 0; m.speed_kts = 1230; m.fuel_remaining_nm = 80; m.missile_initial_fuel_nm = 80;
    m.vertical.domain = OperatingDomain::Air; m.vertical.altitude_m = 9000; m.vertical.ordered_elevation_m = 9000;
    m.missile_seeker.passive_radar = true; m.missile_seeker.generation = generation; m.warhead_kg = 66;
    m.missile_launch.bearing_only = true; m.missile_launch.bearing_deg = 0; m.missile_launch.launched_sec = 0;
    return m;
}

void anti_radiation() {
    int lost = 0, damaged = 0, silent = 0, ballistic = 0, whole = 0, all = 0;
    for (int i = 0; i < 120; ++i) {
        for (const int how : {0, 1, 2}) { // On the air; switched off, second generation; switched off, first generation.
            Simulation sim; load(sim, Json::array({unit(1, BURKE, "BLUE", 0, -100), unit(2, BURKE, "RED", 0, 0)}));
            Entity& target = sim.entities[1];
            const size_t radars = target.radars.size();
            const int dp = target.dp;
            CHECK(radars > 1);
            radar_sensor::order_emcon(target, EmconMode::Active, true);
            sim.sim_time = 100.0 + i;
            Entity m = harm(static_cast<uint32_t>(1000 + i), -12, how == 2 ? 1 : 3);
            for (int s = 0; s < 80 && m.alive; ++s) {
                sim.sim_time += 1.0;
                if (s == 5) { CHECK(m.radar_known && m.target_id == 2); if (how) radar_sensor::order_emcon(target, EmconMode::Passive, true); }
                sim.steer_to_radar(m, 1.0);
                geo::put(m, geo::ahead(m, m.heading_deg, m.speed_kts / 3600.0));
            }
            whole += target.dp == dp; ++all;
            const bool hit = target.radars.size() < radars;
            if (how == 0) { CHECK(!m.alive); lost += hit; damaged += target.damage.sensors_lost > 0; }
            else if (how == 1) silent += hit;
            else { ballistic += hit; CHECK(m.alive); } // It flew on.
        }
    }
    CHECK(whole > all * 6 / 10); // Fragments do nothing to the hull; what they set off can.
    CHECK(lost > 84 && lost < 108 && damaged == lost); // 80%.
    CHECK(silent > 10 && silent < 40 && ballistic == 0); // A quarter of that.

    // Only at a target whose radar is heard.
    Json plane = unit(1, INTRUDER, "BLUE", 0, -40);
    plane["loadout"] = "harm"; plane["altitude_m"] = 8000; plane["navigation"]["speed_kts"] = 420;
    Simulation sim; load(sim, Json::array({plane, unit(2, BURKE, "RED", 0, 0)}));
    Entity& a6 = sim.entities[0];
    const auto weapon = std::find_if(a6.weapon_inventory.begin(), a6.weapon_inventory.end(), [](const auto& w) { return w.catalogue_id == HARM; });
    CHECK(weapon != a6.weapon_inventory.end() && weapon->quantity == 4 && weapon->supported_by_current_employment_model && weapon->bearing_only_launch);
    CHECK(game_missile_guidance::seeker_from_catalogue(weapon->catalogue_attributes, 80).passive_radar);
    const auto fire = [&] {
        CommandPacket cmd{}; cmd.controlled_id = 1; cmd.target_heading_deg = 0; cmd.target_speed_kts = 420; cmd.fire_missile = 1; cmd.weapon_slot = 0;
        for (const auto& [id, c] : sim.blue_contacts) if (id == 2) cmd.target_contact_handle = c.public_handle;
        const auto shots = [&] { return std::count_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.missile_seeker.passive_radar; }); };
        const auto before = shots();
        CHECK(sim.queue_command(Side::Blue, cmd)); sim.tick(1.0);
        return shots() > before;
    };
    radar_sensor::order_emcon(sim.entities[1], EmconMode::Active, true);
    const auto heard = [&] { return sim.blue_contacts.contains(2) && sim.hears_radar(sim.entities[0], sim.entities[1]); };
    for (int i = 0; i < 120 && !heard(); ++i) sim.tick(1.0);
    CHECK(heard() && fire());
    const size_t radars = sim.entities[1].radars.size();
    const uint32_t id = std::find_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.missile_seeker.passive_radar; })->id;
    const auto flies = [&] { return std::any_of(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id && e.alive && !e.missile_seeker_emitting; }); };
    CHECK(flies());
    for (int i = 0; i < 200 && flies(); ++i) sim.tick(1.0);
    CHECK(!flies() && sim.entities[1].radars.size() <= radars); // She may shoot it down, or it may miss.
    radar_sensor::order_emcon(sim.entities[1], EmconMode::Passive, true);
    for (int i = 0; i < 40; ++i) sim.tick(1.0);
    CHECK(!fire()); // Nothing to hear.
}

void leader() {
    Simulation sim; load(sim, Json::array({unit(1, BURKE, "RED", 0, -200), unit(2, BURKE, "BLUE", 12, 0)}));
    const auto granit = [&](uint32_t id) {
        Entity m{};
        m.id = id; m.is_missile = true; m.side = Side::Red; m.missile_launcher_id = 1; m.fired_at_id = 2; m.weapon_source_id = GRANIT; m.salvo_scout = true;
        std::snprintf(m.name, sizeof(m.name), "Test Granit");
        to_east(m.lon) = 0; to_north(m.lat) = -80; m.speed_kts = 1435; m.fuel_remaining_nm = 200; m.missile_distance_travelled_nm = 120; m.missile_enable_distance_nm = 10;
        m.vertical.domain = OperatingDomain::Air; m.vertical.altitude_m = m.vertical.ordered_elevation_m = 14000;
        m.missile_guidance = MissileGuidance::Midcourse; m.missile_launch.sigma_nm = 8; m.missile_launch.launched_sec = 1;
        m.missile_seeker.active_radar = true; m.missile_seeker.activation_phase = MissileSeekerActivationPhase::TerminalAcquisition;
        m.missile_seeker.detection_range_nm = 75; m.missile_seeker.terminal_activation_range_nm = 75;
        return m;
    };
    sim.sim_time = 60;
    for (uint32_t id = 100; id < 104; ++id) sim.entities.push_back(granit(id));
    const auto step = [&] { sim.sim_time += 1; sim.lead_salvos(); for (Entity& e : sim.entities) if (e.is_missile && e.alive) { sim.steer_seeker_missile(e, 1.0); geo::put(e, geo::ahead(e, e.heading_deg, e.speed_kts / 3600.0));
        e.missile_distance_travelled_nm += e.speed_kts / 3600.0; e.update_missile_seeker_emission(game_missile_guidance::activation_distance(e.missile_launch, e.lon, e.lat, e.missile_distance_travelled_nm, 10)); } };
    const auto leaders = [&] { return std::count_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.alive && e.scouting; }); };
    for (int i = 0; i < 150 && !sim.entities[3].radar_known; ++i) { step(); CHECK(leaders() == 1); }
    CHECK(sim.entities[2].scouting && sim.entities[2].missile_seeker_emitting && !sim.entities[3].missile_seeker_emitting);
    CHECK(sim.entities[3].radar_known && miles::east(sim.entities[3].missile_launch.aim_lon) > 10); // Twelve miles off the place that they were sent to.
    sim.entities[2].alive = false; step();
    CHECK(sim.entities[3].scouting && leaders() == 1);
    // The others switch on close to the ship and find it.
    for (int i = 0; i < 200 && sim.entities[5].missile_guidance != MissileGuidance::Terminal; ++i) { step(); if (!sim.entities[5].missile_seeker_emitting) CHECK(geo::distance(sim.entities[5], sim.entities[1]) > 15); }
    step(); // The leader goes over to its own attack last.
    CHECK(sim.entities[5].missile_guidance == MissileGuidance::Terminal && sim.entities[5].target_id == 2 && leaders() == 0);
}
}

int main() { anti_radiation(); leader(); std::puts("GR-115, GR-116 seekers: ok"); }
