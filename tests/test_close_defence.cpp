// GR-058 point defense and GR-059 countermeasures.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
namespace pd = game_point_defense;
namespace cm = game_countermeasures;

bool near(double a, double b, double by = 0.006) { return std::abs(a - b) <= by; }

// The ship under attack comes first, heading north. Its radars are on.
void load(Simulation& sim, int ship) {
    const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);
    nlohmann::json scenario;
    std::ifstream(root / "tests" / "scenarios" / "twoship.json") >> scenario;
    scenario["units"][0]["ship_id"] = ship;
    const auto path = std::filesystem::temp_directory_path() / "harpoon_close_defence.json";
    std::ofstream(path) << scenario.dump();
    CHECK(miles::load(sim, path.string().c_str(), root));
    Entity& own = sim.entities[0];
    own.side = Side::Blue; own.heading_deg = 0.0; own.radar_active = true;
    for (auto& radar : own.radars) { radar.mode_overridden = false; }
    own.doctrine.set_self_defense(DoctrinePosture::Free);
    sim.entities[1].side = Side::Neutral;
    to_east(sim.entities[1].lon) = east(own.lon) + 500.0;
}

// A missile already locked on the first ship, at a bearing and distance from it.
Entity& attack(Simulation& sim, double bearing, double range, double knots, double height = 100.0, bool reported = true) {
    const Entity& own = sim.entities[0];
    Entity m{};
    m.id = sim.next_id++; m.side = Side::Red; m.is_missile = true; m.target_id = own.id;
    m.vertical.domain = OperatingDomain::Air; m.vertical.altitude_m = height;
    m.radar_signature = RadarSignature::Small; m.missile_damage_dp = 45;
    to_east(m.lon) = east(own.lon) + range * std::sin(bearing * game_esm::rad); to_north(m.lat) = north(own.lat) + range * std::cos(bearing * game_esm::rad);
    m.heading_deg = std::fmod(bearing + 180.0, 360.0); m.speed_kts = knots; m.fuel_remaining_nm = 50.0;
    std::snprintf(m.name, sizeof(m.name), "Test missile");
    SideContact seen{}; // GR-081: guns with a director fire only at what somebody has reported.
    seen.target_id = m.id; seen.kind = ContactKind::ActiveRadar; seen.contact_type = "hostile_anti_ship_missile"; seen.classified = true;
    seen.last_update_sec = seen.last_evidence_sec = seen.last_position_sec = sim.sim_time; seen.look_interval_sec = 3600.0;
    if (reported) sim.blue_contacts[m.id] = seen;
    sim.entities.push_back(m);
    return sim.entities.back();
}
WeaponInventoryItem& gun(Entity& ship, const char* name) {
    for (auto& w : ship.weapon_inventory) if (w.name.find(name) != std::string::npos) return w;
    std::fprintf(stderr, "no gun %s\n", name); std::exit(1);
}
int attacks(const Simulation& sim) {
    int total = 0;
    for (const auto& e : sim.entities) total += e.gun_attacks;
    return total;
}
int said(const Simulation& sim, const char* text) {
    return static_cast<int>(std::count_if(sim.event_log.begin(), sim.event_log.end(),
        [&](const std::string& line) { return line.find(text) != std::string::npos; }));
}

void tables() {
    // Published examples: Phalanx at P-120s, and two guns under one director at Harpoons.
    CHECK(near(6.3 + pd::modifier({594, 60, 2, pd::Maneuver::None, false}, true, 30), 8.3) && near(pd::hit_chance(8.3), 0.78));
    CHECK(near(6.8 + pd::modifier({561, 4, 3, pd::Maneuver::Weaving, false}, true, 30), 4.8) && near(pd::hit_chance(4.8), 0.57));
    // A 76 mm gun that cannot follow a sea skimmer has no chance at all.
    CHECK(pd::hit_chance(3.9 + pd::modifier({561, 4, 3, pd::Maneuver::Unknown, false}, false, 30)) == 0.0);
    CHECK(pd::hit_chance(40.0) == 0.90 && pd::hit_chance(0.0) == 0.0);
    CHECK(pd::modifier({561, 500, 3, pd::Maneuver::Weaving, true}, true, 30) == -5.0); // Popped up: crossing.
    CHECK(pd::debris_pct(20, 2003) == 90 && pd::debris_pct(76, 561) == 0 && pd::debris_pct(0, 1600) == 30 && pd::debris_pct(57, 1000) == 40);

    CHECK(near(cm::hit_chance(2, 2, 3, false, true), 0.39, 0.03));
    CHECK(near(cm::hit_chance(1, 2, 2, false, true), 0.56, 0.03));
    CHECK(near(cm::hit_chance(2, 3, 2, true, true), 0.80));      // Homes on an older jammer.
    CHECK(near(cm::hit_chance(0, 1, 4, false, false), 0.65) && near(cm::hit_chance(4, 4, 4, false, false), 0.85));
    for (int size = 0; size < 5; ++size) for (int seeker = 1; seeker < 5; ++seeker) for (int ship = 1; ship < 5; ++ship) {
        const double none = cm::hit_chance(size, seeker, ship, false, false), decoys = cm::hit_chance(size, seeker, ship, false, true);
        const double jam = cm::hit_chance(size, seeker, ship, true, false), both = cm::hit_chance(size, seeker, ship, true, true);
        CHECK(decoys > 0.0 && decoys < none && jam <= none);
        CHECK(ship < seeker ? jam == none && both == none : jam > decoys && both < decoys);
        if (size) CHECK(decoys < cm::hit_chance(size - 1, seeker, ship, false, true));
        if (ship > 1) CHECK(decoys < cm::hit_chance(size, seeker, ship - 1, false, true));
    }
}

void saturation() {
    { // Biddle: one Phalanx a side. Two shots in 30 seconds, however many missiles come.
        Simulation sim; miles::map = {}; load(sim, 999000055);
        Entity& own = sim.entities[0];
        for (auto& radar : own.radars) radar.fire_control_director = false;
        for (int i = 0; i < 8; ++i) attack(sim, 90.0, 2.0 + 0.1 * i, 594.0);
        const int before = gun(sim.entities[0], "Phalanx").quantity;
        for (int i = 0; i < 290; ++i) { sim.defend_close_in(sim.entities[0]); sim.sim_time += 0.1; }
        auto& phalanx = gun(sim.entities[0], "Phalanx");
        CHECK(attacks(sim) == 2 && phalanx.quantity == before - 2);
        CHECK(phalanx.arcs[0].rounds + phalanx.arcs[1].rounds == phalanx.quantity && phalanx.arcs[0].rounds != phalanx.arcs[1].rounds);
        CHECK(sim.entities.size() >= 10 && std::count_if(sim.entities.begin() + 2, sim.entities.end(), [](const Entity& e) { return e.alive; }) >= 6);
        for (int i = 0; i < 20; ++i) { sim.defend_close_in(sim.entities[0]); sim.sim_time += 0.1; }
        CHECK(attacks(sim) == 3);
        // The other side still has its own two.
        attack(sim, 270.0, 2.0, 594.0); attack(sim, 270.0, 2.1, 594.0);
        const int now = attacks(sim);
        for (int i = 0; i < 40; ++i) { sim.defend_close_in(sim.entities[0]); sim.sim_time += 0.1; }
        CHECK(attacks(sim) - now >= 2);
        // Fire goes on until the mount is empty, and then it is over.
        for (int i = 0; i < 4000; ++i) {
            if (i % 10 == 0) for (size_t k = 2; k < sim.entities.size(); ++k) sim.entities[k].alive = true;
            sim.defend_close_in(sim.entities[0]); sim.sim_time += 0.1;
        }
        CHECK(gun(sim.entities[0], "Phalanx").quantity == 0 && said(sim, "Phalanx") > 0);
        const int dry = attacks(sim);
        CHECK(dry == before);
        for (size_t k = 2; k < sim.entities.size(); ++k) sim.entities[k].alive = true;
        sim.sim_time += 60.0; sim.defend_close_in(sim.entities[0]);
        CHECK(attacks(sim) == dry);
    }
    { // Two guns, one director: one attack with both, then nothing for 30 seconds.
        Simulation sim; miles::map = {}; load(sim, 999000057);
        const Entity fresh = sim.entities[0];
        for (int i = 0; i < 4; ++i) attack(sim, 180.0, 2.0 + 0.1 * i, 561.0);
        for (int i = 0; i < 290; ++i) { sim.defend_close_in(sim.entities[0]); sim.sim_time += 0.1; }
        CHECK(attacks(sim) == 1 && said(sim, "AK-176") == 1 && said(sim, " and ") >= 1);
        CHECK(gun(sim.entities[0], "AK-630").quantity == 4 && gun(sim.entities[0], "AK-176").quantity == 152 - 20);
        { // Nobody has reported these. Only a mount with a radar of its own finds them.
            Simulation dark; miles::map = {}; load(dark, 999000057); attack(dark, 180.0, 2.0, 561.0, 100.0, false); dark.defend_close_in(dark.entities[0]);
            CHECK(attacks(dark) == 0);
            Simulation alone; miles::map = {}; load(alone, 999000055); for (auto& radar : alone.entities[0].radars) radar.fire_control_director = false;
            attack(alone, 90.0, 2.0, 594.0, 100.0, false); alone.defend_close_in(alone.entities[0]);
            CHECK(attacks(alone) == 1);
        }
        // Nothing without the director, and nothing dead ahead, where the guns do not point.
        for (const bool blind : {true, false}) {
            Simulation other; miles::map = {}; load(other, 999000057);
            if (blind) other.entities[0].radars.clear();
            attack(other, blind ? 180.0 : 0.0, 2.0, 561.0);
            other.defend_close_in(other.entities[0]);
            CHECK(attacks(other) == 0);
        }
    }
    { // Three directors, three missiles at once: Sovremenny.
        Simulation sim; miles::map = {}; load(sim, 999000090);
        for (int i = 0; i < 9; ++i) attack(sim, 90.0, 2.0 + 0.1 * i, 561.0);
        for (int i = 0; i < 290; ++i) { sim.defend_close_in(sim.entities[0]); sim.sim_time += 0.1; }
        CHECK(attacks(sim) == 3);
        CHECK(std::count_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.gun_attacks == 1; }) == 3);
    }
    { // A director that guides a missile cannot aim a gun.
        Simulation sim; miles::map = {}; load(sim, 1769);
        Entity& own = sim.entities[0];
        gun(own, "Phalanx").quantity = 0;
        int guides = 0;
        const WeaponInventoryItem* sam = nullptr;
        for (const auto& w : own.weapon_inventory) if (w.surface_to_air) sam = &w;
        CHECK(sam && !sam->director_roles.empty());
        const auto roles = sam->director_roles;
        for (const auto& radar : own.radars) if (game_fire_control::director_roles_match(radar, roles, 0.0)) guides += radar.engagement_channels;
        CHECK(guides > 0);
        for (int i = 0; i < guides; ++i) {
            Entity shot{};
            shot.id = sim.next_id++; shot.is_missile = true; shot.side = Side::Blue; shot.missile_launcher_id = sim.entities[0].id;
            shot.munition.kind = Munition::Sam; shot.munition.director_roles = roles; shot.munition.intended_target_id = 9000 + i;
            sim.entities.push_back(shot);
        }
        attack(sim, 90.0, 2.0, 594.0);
        sim.defend_close_in(sim.entities[0]);
        const int busy = attacks(sim);
        for (auto& e : sim.entities) if (e.munition.kind == Munition::Sam) e.alive = false;
        sim.defend_close_in(sim.entities[0]);
        CHECK(busy == 0 && attacks(sim) == 1);
    }
}

void debris() {
    int struck = 0;
    constexpr int games = 200;
    Simulation sim; miles::map = {}; load(sim, 1769);
    const Entity fresh = sim.entities[0];
    for (int n = 0; n < games; ++n) {
        sim.entities.resize(2); sim.entities[0] = fresh; sim.sim_time += 1.0;
        Entity missile = attack(sim, 90.0, 1.0, 2003.0);
        missile.alive = false;
        const size_t lines = sim.event_log.size();
        sim.strike_with_debris(missile, 20.0);
        struck += sim.event_log.size() > lines;
        CHECK(sim.entities[0].dp == fresh.dp && sim.entities[0].alive); // Things break; the hull does not.
    }
    CHECK(struck > games * 80 / 100 && struck < games * 98 / 100);
    // Too far away, or not coming for a ship: nothing.
    const size_t lines = sim.event_log.size();
    for (int n = 0; n < 40; ++n) {
        Entity missile = attack(sim, 90.0, 5.0, 2003.0); sim.strike_with_debris(missile, 20.0);
        to_east(missile.lon) = east(sim.entities[0].lon); missile.missile_guidance = MissileGuidance::Search; sim.strike_with_debris(missile, 20.0);
    }
    CHECK(sim.event_log.size() == lines);
}

void deception() {
    Simulation sim; miles::map = {}; load(sim, 1769);
    Entity missile = attack(sim, 90.0, 0.1, 561.0);
    missile.missile_guidance = MissileGuidance::Terminal;
    Entity& ship = sim.entities[0];
    ship.jammer_fitted = false; ship.ecm_generation = 3; ship.radar_signature = RadarSignature::Small;
    const auto rate = [&](int seeker, bool cloud) {
        missile.missile_seeker.generation = seeker;
        ship.chaff_timer_sec = cloud ? 10.0 : 0.0;
        int hits = 0;
        for (int n = 0; n < 4000; ++n) hits += sim.missile_hits(missile, ship);
        return hits / 4000.0;
    };
    CHECK(near(rate(2, false), 0.75, 0.03) && near(rate(4, false), 0.85, 0.03));
    CHECK(near(rate(2, true), 0.39, 0.04) && rate(4, true) > 0.6);
    ship.jammer_fitted = true;
    CHECK(rate(2, true) < 0.35 && near(rate(4, true), 0.85, 0.03));
    ship.doctrine.set_self_defense(DoctrinePosture::Hold);
    CHECK(near(rate(2, false), 0.75, 0.03));
    missile.missile_guidance = MissileGuidance::Direct; // Nothing to deceive: only its guidance counts (GR-128).
    CHECK(near(rate(1, true), 0.80, 0.03));

    // One throw for each ship, whatever the tick. A missile that misses flies on, never
    // comes back to the ship it missed, and may take another behind it.
    for (const double dt : {0.1, 0.02}) {
        int missed = 0, second = 0;
        for (int game = 0; game < 40; ++game) {
            Simulation other; miles::map = {};
            Entity a{}; a.id = 1; a.side = Side::Blue; a.dp = a.max_dp = 1000; a.radar_signature = RadarSignature::Small;
            a.ecm_generation = 4; a.jammer_fitted = true; a.chaff_timer_sec = 60.0;
            Entity b = a; b.id = 2; to_east(b.lon) = -2.5; b.jammer_fitted = false; b.chaff_timer_sec = 0.0;
            other.entities = {a, b}; other.next_id = 100 + game;
            Entity& shot = attack(other, 90.0, 1.0, 561.0, 10.0);
            shot.missile_guidance = MissileGuidance::Terminal; shot.fuel_remaining_nm = 12.0; shot.missile_launcher_id = 50;
            shot.missile_seeker.active_radar = true; shot.missile_seeker.generation = 2; shot.missile_seeker.detection_range_nm = 15.0;
            shot.missile_seeker.activation_phase = MissileSeekerActivationPhase::Launch; shot.missile_seeker_emitting = true;
            to_east(shot.missile_launch.aim_lon) = 0.0; shot.missile_launch.aim_reached = true;
            for (int i = 0; i < 90.0 / dt && other.entities.back().alive; ++i) other.tick(dt);
            CHECK(!other.entities.back().alive);
            const auto throws = said(other, "SEEKER HIT") + said(other, "SEEKER MISS");
            CHECK(throws >= 1 && throws <= 2);
            if (other.entities[0].dp < 1000) { CHECK(throws == 1 && other.entities[1].dp == 1000); continue; }
            ++missed;
            CHECK(said(other, "SEEKER MISS") >= 1 && other.entities[0].dp == 1000);
            second += other.entities[1].dp < 1000;
        }
        CHECK(missed > 20 && second > 5);
    }
}

// GR-085: the player sees the jammer and what it does, and the other side's ESM hears it.
void jammer_shown() {
    const auto row = [](const Simulation& sim) -> std::optional<SensorState> {
        const auto view = sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i) if (view.tracks[i].id == sim.entities[0].id)
            for (size_t n = 0; n < view.tracks[i].sensor_count; ++n) if (view.tracks[i].sensors[n].family == SensorFamily::Jammer) return view.tracks[i].sensors[n];
        return std::nullopt;
    };
    Simulation sim; miles::map = {}; load(sim, 1169); // Iowa.
    sim.entities[0].doctrine.set_self_defense(DoctrinePosture::Free);
    sim.tick(0.1);
    CHECK(row(sim) && std::string(row(sim)->name) == "AN/SLQ-32(V)3" && row(sim)->mode == EmconMode::Active && !row(sim)->emitting);
    const auto on_air = [&] {
        radar_sensor::Emissions heard;
        radar_sensor::prepare(sim.entities[0], true, sim.sim_time, heard);
        for (const auto& e : heard[sim.entities[0].id]) if (e.name == "Deception jammer") return true;
        return false;
    };
    CHECK(!on_air());
    Entity& shot = attack(sim, 90.0, 20.0, 561.0);
    shot.missile_guidance = MissileGuidance::Midcourse;
    sim.run_jammers();
    CHECK(!row(sim)->emitting); // On its way, but not locked on.
    shot.missile_guidance = MissileGuidance::Terminal;
    sim.run_jammers(); sim.run_jammers();
    CHECK(row(sim)->emitting && on_air() && said(sim, "JAMMING: [") == 1); // Said once.
    sim.entities[0].damage.power_out = true;
    sim.run_jammers();
    CHECK(!row(sim)->emitting && row(sim)->mode == EmconMode::Passive && !on_air());
    sim.entities[0].damage.power_out = false;
    sim.entities[0].doctrine.set_self_defense(DoctrinePosture::Hold);
    sim.run_jammers();
    CHECK(!row(sim)->emitting);
    // The short-hull Perry has a set that only listens.
    Simulation frigate; miles::map = {}; load(frigate, 1769);
    CHECK(!row(frigate));
}
} // namespace

int main() {
    tables(); saturation(); debris(); deception(); jammer_shown();
    std::puts("close defence: ok");
}
