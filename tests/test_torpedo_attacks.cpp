// GR-064: what happens when a homing torpedo reaches its target, and the limits of heavy damage (GR-026, GR-027).
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>
#include <functional>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
namespace rules = game_weapon_employment;
const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);

int id_of(const std::string& file) { Json r; std::ifstream(root / "database" / "ships" / file) >> r; return r.at("ship_id"); }
Json unit(int id, int record, const char* side, double x, double y, double course, double speed) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side},
            {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", course}, {"speed_kts", speed}}}};
}
Json rules_of(const char* id, const char* other, const char* defense) {
    return {{"id", id}, {"relations", {{other, "hostile"}}}, {"rules_of_engagement", {{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"self_defense", defense}, {"evade", false}}}};
}
void load(Simulation& sim, Json units, const char* blue_defense) {
    const Json file{{"schema_version", "1.1"}, {"scenario", {{"id", "t"}, {"title", "T"}}}, {"environment", {{"sea_state", 1}}}, {"map", {{"center_lat", 0.0}, {"center_lon", 0.0}}},
        {"sides", Json::array({rules_of("BLUE", "RED", blue_defense), rules_of("RED", "BLUE", "hold")})}, {"units", std::move(units)}};
    sim.use_seed(1);
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
// A torpedo about to reach entity 0.
Entity torpedo_at(Simulation& sim, bool wake, int trial) {
    const Entity& target = sim.entities[0];
    Entity t{};
    t.id = 9000 + trial; t.is_missile = true; t.side = Side::Red; t.missile_launcher_id = sim.entities[1].id;
    to_east(t.lon) = east(target.lon); to_north(t.lat) = north(target.lat) - 0.01; t.speed_kts = 45; t.fuel_remaining_nm = 9; t.missile_damage_dp = 5;
    t.munition.kind = Munition::Torpedo; t.munition.target_domains = {"surface", "subsurface"}; t.munition.hit_probability = 0.7;
    t.munition.seeker_range_nm = 1.0; t.munition.wake_homing = t.munition.wake_homing_only = wake;
    t.missile_guidance = MissileGuidance::Terminal; t.target_id = target.id;
    sim.watch_target(t.munition, target);
    return t;
}
struct Rates { double hit = 0, decoyed = 0, again = 0; };
Rates rates(bool wake, const char* defense, int decoy, const std::function<void(Entity&)>& then = {}) {
    static const int perry = id_of("oliver_hazard_perry_ffg7.json");
    Rates r;
    constexpr int TRIALS = 1500;
    Simulation sim; miles::map = {};
    load(sim, Json::array({unit(1, perry, "BLUE", 0, 0, 0, 15), unit(2, perry, "RED", 60, 0, 0, 0)}), defense);
    const Entity fresh = sim.entities[0];
    for (int i = 0; i < TRIALS; ++i) {
        sim.entities[0] = fresh; sim.sim_time = i * 7.0;
        Entity& target = sim.entities[0];
        target.towed_decoy_generation = decoy;
        Entity t = torpedo_at(sim, wake, i);
        if (then) then(target);
        const int before = target.dp;
        sim.update_torpedo(t, 0.1);
        if (target.dp < before) { ++r.hit; CHECK(!t.alive); }
        else if (!t.alive) { ++r.decoyed; CHECK(target.towed_decoy_generation == 0); }
        else { ++r.again; CHECK(t.missile_guidance == MissileGuidance::Search && t.munition.reattacks == 1); }
    }
    r.hit /= TRIALS; r.decoyed /= TRIALS; r.again /= TRIALS;
    return r;
}
bool near(double value, double wanted) { return std::abs(value - wanted) < 0.045; }

void tables() {
    // Examples printed in the rulebook, and corners of its table.
    const auto left = [](double base, int decoy, int torpedo) { return base * rules::torpedo_decoy_factor(decoy, torpedo); };
    CHECK(near(left(0.80, 3, 4), 0.64) && near(left(0.80, 3, 4) * 0.8, 0.51) && near(left(0.70, 3, 3) * 0.8, 0.31));
    CHECK(near(left(0.40, 1, 1), 0.22) && near(left(0.40, 4, 1), 0.08) && near(left(0.80, 1, 4), 0.78) && near(left(0.80, 4, 4), 0.44));
    CHECK(rules::torpedo_decoy_factor(0, 3) == 1.0);
    CHECK(rules::reattack_chance(0, false, false, false, 3) == 9 && rules::reattack_chance(1, false, true, false, 4) == 4 && rules::reattack_chance(2, false, true, false, 4) == 1);
    CHECK(rules::reattack_chance(0, true, false, true, 3) == 10 && rules::reattack_chance(3, true, false, false, 3) == 0);
    CHECK(rules::reattack_chance(0, false, false, true, 3) == 7 && rules::reattack_chance(0, false, false, true, 4) == 8);
    CHECK(rules::evades_torpedo(20, 15, 45, false) && !rules::evades_torpedo(20, 16, 45, false) && !rules::evades_torpedo(20, 15, 44, false) && rules::evades_torpedo(5, 5, 45, true));
    CHECK(rules::evades_wake_homer(25, 20, 90) && !rules::evades_wake_homer(24, 20, 90) && !rules::evades_wake_homer(25, 20, 89) && !rules::evades_wake_homer(25, 25, 90));
}

void attacks() {
    const auto run = [](Entity& ship) { ship.speed_kts = 28.0; ship.heading_deg += 100.0; };
    const auto turn = [](Entity& ship) { ship.speed_kts = 21.0; ship.heading_deg += 60.0; };
    Rates r = rates(false, "hold", 0);         CHECK(near(r.hit, 0.70) && r.decoyed == 0);
    r = rates(false, "hold", 0, turn);         CHECK(near(r.hit, 0.56));
    r = rates(false, "tight", 2);          CHECK(near(r.hit, 0.56) && near(r.decoyed, 0.14));
    r = rates(false, "tight", 2, turn);    CHECK(near(r.hit, 0.45));
    r = rates(false, "hold", 2);               CHECK(near(r.hit, 0.70)); // Told not to defend itself.
    // Wake homers: harder to evade, and only a third-generation decoy sets them off.
    r = rates(true, "hold", 0, turn);          CHECK(near(r.hit, 0.70));
    r = rates(true, "hold", 0, run);           CHECK(near(r.hit, 0.61));
    r = rates(true, "tight", 2);           CHECK(near(r.hit, 0.70) && r.decoyed == 0);
    r = rates(true, "tight", 3);           CHECK(near(r.decoyed, 1.0 - 0.39) && near(r.hit, 0.39 * 0.70));
}

void chase() {
    const int perry = id_of("oliver_hazard_perry_ffg7.json"), tanker = id_of("generic_large_oil_tanker.json");
    { // Up the wake it makes good three quarters of its speed, and burns fuel for all of it.
        Simulation sim; miles::map = {};
        load(sim, Json::array({unit(1, perry, "BLUE", 0, 0, 0, 10), unit(2, perry, "RED", 60, 0, 0, 0)}), "hold");
        for (const bool wake : {false, true}) {
            Entity t = torpedo_at(sim, wake, 1);
            to_north(t.lat) = -0.9;
            sim.update_torpedo(t, 1.0);
            CHECK(std::abs(north(t.lat) + 0.9 - 45.0 / 3600.0 * (wake ? 0.75 : 1.0)) < 1e-9 && std::abs(t.fuel_remaining_nm - (9 - 45.0 / 3600.0)) < 1e-9);
        }
    }
    { // A miss: half a mile on, a circle, and another attack if it finds the ship again.
        int hits = 0, second = 0, lost = 0;
        for (int trial = 0; trial < 60; ++trial) {
            Simulation sim; miles::map = {};
            load(sim, Json::array({unit(1, perry, "BLUE", 0, 0, 0, 6), unit(2, perry, "RED", 60, 0, 0, 0)}), "hold");
            sim.sim_time = trial * 11.0;
            Entity t = torpedo_at(sim, false, trial);
            const int before = sim.entities[0].dp;
            sim.update_torpedo(t, 0.1);
            if (sim.entities[0].dp < before) { ++hits; continue; }
            if (t.munition.lost_target_id) ++lost;
            for (int i = 0; i < 3000 && t.alive; ++i) {
                sim.sim_time += 0.25; to_north(sim.entities[0].lat) += 6.0 * 0.25 / 3600.0;
                sim.update_torpedo(t, 0.25);
            }
            CHECK(!t.alive);
            if (sim.entities[0].dp < before) { ++second; CHECK(!t.munition.lost_target_id); }
        }
        CHECK(hits > 30 && second > 5 && lost < 10);
    }
    { // A big ship crossing the wake takes most of them along; ahead of the target it does nothing.
        for (const double at : {-0.5, 0.5}) {
            int taken = 0;
            for (int trial = 0; trial < 100; ++trial) {
                Simulation sim; miles::map = {};
                load(sim, Json::array({unit(1, perry, "BLUE", 0, 0, 0, 10), unit(2, perry, "RED", 60, 0, 0, 0), unit(3, tanker, "BLUE", 0.001, at, 90, 15)}), "hold");
                sim.sim_time = trial * 7.0;
                Entity t = torpedo_at(sim, true, trial);
                to_north(t.lat) = -0.9;
                sim.update_torpedo(t, 1.0);
                taken += t.target_id == 3;
            }
            CHECK(at < 0.0 ? taken > 45 && taken < 78 : taken == 0); // 1 - 0.39 by the table.
        }
    }
}

void heavy_damage() {
    // One hit worth 60% of the ship: below, at and above.
    CHECK(!game_damage::can_break_keel(150, 89.0) && game_damage::can_break_keel(150, 90.0) && game_damage::can_break_keel(150, 91.0));
    const int perry = id_of("oliver_hazard_perry_ffg7.json");
    for (const int damage : {59, 60, 61}) for (const bool torpedo : {true, false}) {
        Simulation sim; miles::map = {};
        load(sim, Json::array({unit(1, perry, "BLUE", 0, 0, 0, 10), unit(2, perry, "RED", 60, 0, 0, 0), unit(3, perry, "BLUE", 5, 0, 0, 0)}), "hold");
        sim.entities[0].max_dp = 100;
        sim.entities[0].dp = 70; // The original points count, not those left.
        int broken = 0;
        for (int i = 0; i < 2000; ++i) {
            Entity shot = torpedo_at(sim, false, i);
            shot.missile_damage_dp = damage;
            broken += sim.breaks_keel(shot, sim.entities[0], torpedo);
        }
        CHECK(damage < 60 ? broken == 0 : near(broken / 2000.0, torpedo ? 0.8 : 0.4));
        CHECK(sim.entities[2].dp == sim.entities[2].max_dp && sim.entities[2].max_dp != 100); // Sister ships do not share damage.
    }
    // Only a torpedo that touches the hull is sure to flood it.
    for (const bool contact : {true, false}) {
        int flooded = 0;
        for (int i = 0; i < 40; ++i) {
            Simulation sim; miles::map = {};
            load(sim, Json::array({unit(1, perry, "BLUE", 0, 0, 0, 10), unit(2, perry, "RED", 60, 0, 0, 0)}), "hold");
            sim.entities[0].max_dp = sim.entities[0].dp = 1000;
            sim.sim_time = i * 13.0;
            sim.event_log.clear();
            game_critical_hits::Source source{game_critical_hits::Cause::Torpedo, 20.0, 533.0};
            source.contact_fuze = contact;
            sim.roll_critical_hits(sim.entities[0], 20.0, source);
            for (const auto& line : sim.event_log) if (line.find("looding") != std::string::npos) { ++flooded; break; }
        }
        CHECK(contact ? flooded == 40 : flooded < 30);
    }
    // Critical hits begin at 1% of the original points.
    for (const double damage : {0.99, 1.0, 1.01}) {
        int struck = 0;
        for (int i = 0; i < 40; ++i) {
            Simulation sim; miles::map = {};
            load(sim, Json::array({unit(1, perry, "BLUE", 0, 0, 0, 10), unit(2, perry, "RED", 60, 0, 0, 0)}), "hold");
            sim.entities[0].max_dp = sim.entities[0].dp = 100;
            sim.sim_time = i * 13.0;
            sim.event_log.clear();
            game_critical_hits::Source source{game_critical_hits::Cause::Missile, 20.0};
            sim.roll_critical_hits(sim.entities[0], damage, source);
            struck += !sim.event_log.empty();
        }
        CHECK(damage < 1.0 ? struck == 0 : struck > 0);
    }
}
} // namespace

int main() {
    tables(); attacks(); chase(); heavy_damage();
    std::puts("torpedo attacks: ok");
    return 0;
}
