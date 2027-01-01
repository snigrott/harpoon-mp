// GR-069: surface gunnery.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
namespace g = game_gunnery;
using g::Aim; using g::Band;

bool close_to(double a, double b) { return std::abs(a - b) < 1e-9; }
int said(const Simulation& sim, const char* text) {
    return static_cast<int>(std::count_if(sim.event_log.begin(), sim.event_log.end(),
        [&](const std::string& line) { return line.find(text) != std::string::npos; }));
}
Entity& named(Simulation& sim, const char* part) {
    for (auto& e : sim.entities) if (std::strstr(e.name, part)) return e;
    std::fprintf(stderr, "no %s\n", part); std::exit(1);
}
WeaponInventoryItem& gun_of(Entity& e, const char* part) {
    for (auto& w : e.weapon_inventory) if (w.name.find(part) != std::string::npos) return w;
    std::fprintf(stderr, "no %s\n", part); std::exit(1);
}

void tables() {
    // The rulebook's example: four barrels at medium range, standard 5, size C broadside, being fired on.
    CHECK(close_to(g::chance(5, Band::Medium, g::barrel_steps(4) + g::aspect_steps(2, game_collision::Aspect::Broad)), 0.55));
    CHECK(g::damage_multiplier(4, Band::Medium) == 2);
    CHECK(close_to(g::chance(6, Band::Short, 20), 0.90) && close_to(g::chance(4, Band::Extreme, -5), 0.0));
    CHECK(close_to(g::chance(5, Band::Long, 2), 0.26)); // 3% a step from long range on.
    CHECK(g::barrel_steps(1) == 0 && g::barrel_steps(2) == 0 && g::barrel_steps(3) == 1 && g::barrel_steps(9) == 4 && g::barrel_steps(12) == 4);
    CHECK(g::damage_multiplier(9, Band::Short) == 5 && g::damage_multiplier(12, Band::Extreme) == 2 && g::damage_multiplier(8, Band::Medium) == 3);
    CHECK(g::sea_steps(4, 0) == 0 && g::sea_steps(5, 1) == -2 && g::sea_steps(6, 3) == -6 && g::sea_steps(3, 4) == -2 &&
          g::sea_steps(6, 4) == g::CANNOT_FIRE && g::sea_steps(7, 0) == g::CANNOT_FIRE);
    CHECK(g::speed_steps(0) == 2 && g::speed_steps(10) == 1 && g::speed_steps(20) == 0 && g::speed_steps(30) == -2 && g::speed_steps(45) == -3);
    CHECK(g::aspect_steps(0, game_collision::Aspect::Broad) == 2 && g::aspect_steps(1, game_collision::Aspect::Narrow) == -1 &&
          g::aspect_steps(3, game_collision::Aspect::Quarter) == -1 && g::aspect_steps(5, game_collision::Aspect::Broad) == -2);
    CHECK(g::visibility_steps(Aim::Optical, 20, false) == -4 && g::visibility_steps(Aim::Local, 40, false) == -2 &&
          g::visibility_steps(Aim::Radar, 5, false) == 0 && g::visibility_steps(Aim::Optical, 10, true) == -1);
    CHECK(g::splash_size(127) == 0 && g::splash_size(203) == 1 && g::splash_size(406) == 2);
}

// Two battleships of the default scenario, alone, side by side, and known to each other.
struct Duel {
    Simulation sim;
    uint32_t a = 0, b = 0;
    Entity* find(uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return &e; std::exit(1); }
    Entity& iowa() { return *find(a); }
    Entity& other() { return *find(b); }
    explicit Duel(double range_nm, bool radar) {
        const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);
        CHECK(miles::load(sim, (root / "tests/scenarios/norwegian_sea_large.json").string().c_str(), root));
        a = named(sim, "Iowa").id; b = named(sim, "New Jersey").id;
        sim.entities.erase(std::remove_if(sim.entities.begin(), sim.entities.end(),
            [&](const Entity& e) { return e.id != a && e.id != b; }), sim.entities.end());
        sim.game_sensor_environment.terrain_screens.clear();
        sim.sea_state = 2;
        sim.sighting.visibility_percent = 100.0;
        for (Entity* e : {&iowa(), &other()}) {
            e->heading_deg = 0.0; e->ordered_heading_deg = 0.0;
            e->speed_kts = 20.0; e->ordered_speed_kts = 20.0;
            e->radar_damaged = !radar;
            for (auto& r : e->radars) { r.mode_overridden = false; r.active_emitting = radar; }
            e->emcon_mode = radar ? EmconMode::Active : EmconMode::Passive;
            e->radar_active = radar;
        }
        geo::put(other(), geo::ahead(iowa(), 90.0, range_nm));
        know(iowa(), other());
    }
    void know(const Entity& from, const Entity& target) {
        auto& contacts = from.side == Side::Blue ? sim.blue_contacts : sim.red_contacts;
        SideContact& c = contacts[target.id];
        to_east(c.estimated_lon) = east(target.lon); to_north(c.estimated_lat) = north(target.lat);
        c.fcs_quality = FireControlQuality::Positional; c.kind = ContactKind::ActiveRadar;
        c.contact_type = "surface"; c.affiliation = ContactAffiliation::Hostile;
        c.last_evidence_sec = sim.sim_time;
    }
};

void aiming() {
    Duel d(8.0, true);
    auto& main = gun_of(d.iowa(), "16-inch");
    CHECK(main.barrels == 3 && main.local_control && main.penetrating.type == "AP" && d.iowa().optical_director == 1 && d.iowa().gunnery_standard == 5);
    CHECK(d.sim.aim_gun(d.iowa(), main, d.other(), 8.0).aim == Aim::Radar);
    Duel dark(8.0, false);
    auto& guns = gun_of(dark.iowa(), "16-inch");
    const auto aim = [&] { return dark.sim.aim_gun(dark.iowa(), guns, dark.other(), 8.0).aim; };
    CHECK(aim() == Aim::Optical);
    dark.iowa().optical_director = 0; CHECK(aim() == Aim::Local);
    guns.local_control = false; CHECK(aim() == Aim::None);
    guns.local_control = true; dark.iowa().optical_director = 1;
    dark.sim.sighting.visibility_percent = 10.0; CHECK(aim() == Aim::None); // Out of sight.
    guns.sighted_id = dark.b; guns.sighted_sec = dark.sim.sim_time; CHECK(aim() == Aim::DeadReckoning);
    guns.sighted_sec -= 200.0; CHECK(aim() == Aim::None);
    dark.sim.sighting.visibility_percent = 100.0; dark.sim.sea_state = 7; CHECK(aim() == Aim::None);
}

void modifiers() {
    Duel d(8.0, false);
    auto& gun = gun_of(d.iowa(), "16-inch");
    const auto steps = [&](Band band = Band::Medium) {
        return d.sim.gun_hit_steps(d.iowa(), d.other(), gun, d.sim.aim_gun(d.iowa(), gun, d.other(), 8.0), band, 8.0, 9); };
    d.iowa().shelled_sec = -1.0;
    CHECK(steps() == 4 + 1 + 2); // Barrels, nobody shoots back, large and broadside.
    d.iowa().shelled_sec = d.sim.sim_time; CHECK(steps() == 6);
    d.other().speed_kts = 32.0; CHECK(steps() == 4);
    d.other().heading_deg = 90.0; CHECK(steps() == 2);
    // Two other battleships and a destroyer shell the same target.
    d.other().splashes = {{77, 2, d.sim.sim_time}, {78, 2, d.sim.sim_time}, {79, 0, d.sim.sim_time}, {80, 2, d.sim.sim_time - 500.0}};
    CHECK(steps() == 2 && steps(Band::Long) == 0);
}

void salvoes() {
    Duel d(8.0, true);
    auto& iowa = d.iowa();
    auto& main = gun_of(iowa, "16-inch");
    auto& secondary = gun_of(iowa, "5-inch");
    const int shells = main.quantity, small = secondary.quantity;
    d.sim.fire_gun_salvo(iowa, d.other(), main, 8.0, true);
    CHECK(shells - main.quantity == 9 && main.cooldown_sec == 30.0 && secondary.cooldown_sec == 0.0);
    d.sim.fire_gun_salvo(iowa, d.other(), secondary, 8.0, true);
    CHECK(small - secondary.quantity == 6); // Three twin mounts on this side.
    // Right ahead only the two forward turrets bear.
    iowa.heading_deg = 90.0;
    const int before = main.quantity;
    d.sim.fire_gun_salvo(iowa, d.other(), main, 8.0, true);
    CHECK(before - main.quantity == 6);
    CHECK(said(d.sim, "9 barrels, medium range, radar, AP") == 1 && said(d.sim, "6 barrels, medium range, radar, AP") == 1);
}

void penetration() {
    Duel d(8.0, true);
    auto& gun = gun_of(d.iowa(), "16-inch");
    auto& target = d.other();
    const auto lost = [&](bool piercing, Band band, double nm, bool near = false) {
        target.dp = target.max_dp; target.partial_dp = 0.0;
        const int whole = target.dp;
        for (int i = 0; i < 6; ++i) { target.dp = target.max_dp - (whole - target.dp); d.sim.land_shells(target, gun, band, nm, 9, piercing, near); }
        return whole - target.dp;
    };
    // Three minutes of nine guns at medium range: 34 x 4 through the belt, half of 39 x 4 against it.
    const int through = lost(true, Band::Medium, 8.0), stopped = lost(false, Band::Medium, 8.0);
    CHECK(through >= 134 && stopped >= 77 && through > stopped);
    CHECK(d.sim.loads_armor_piercing(d.iowa(), gun, target, Band::Medium)); // Class unknown.
    d.sim.blue_contacts[target.id].platform_identified = d.sim.red_contacts[target.id].platform_identified = true;
    CHECK(d.sim.loads_armor_piercing(d.iowa(), gun, target, Band::Medium));
    target.armor.belt_cm = target.armor.deck_cm = 0.0;
    CHECK(!d.sim.loads_armor_piercing(d.iowa(), gun, target, Band::Medium)); // High explosive does more to thin plate.
}

void others_nearby() {
    Duel d(8.0, true);
    Entity escort = d.other();
    escort.id = 9001; geo::put(escort, geo::ahead(d.iowa(), 90.0, 8.5));
    std::snprintf(escort.name, sizeof(escort.name), "Escort");
    d.sim.entities.push_back(escort);
    for (int i = 0; i < 200 && !said(d.sim, "GUNFIRE ASTRAY"); ++i) {
        d.other().dp = d.other().max_dp;
        d.sim.fire_gun_salvo(d.iowa(), d.other(), gun_of(d.iowa(), "16-inch"), 8.0, true);
    }
    CHECK(said(d.sim, "GUNFIRE ASTRAY") > 0);
    // The same ship as a friend in between stops the guns.
    auto& friendly = *d.find(9001);
    auto& gun = gun_of(d.iowa(), "5-inch");
    friendly.side = d.iowa().side; to_east(friendly.lon) = east(d.iowa().lon) + 4.0; friendly.alive = true;
    CHECK(d.sim.in_line_of_fire(d.iowa(), gun, d.other()) == &friendly && !d.sim.gun_can_fire_at(d.iowa(), gun, d.other(), 8.0));
    to_north(friendly.lat) += 1.0;
    CHECK(!d.sim.in_line_of_fire(d.iowa(), gun, d.other()));
}

void battle() { // By eye alone, and with both batteries.
    Duel d(8.0, false);
    for (Entity* e : {&d.iowa(), &d.other()}) {
        e->doctrine[DoctrineField::WeaponsSurface] = static_cast<uint8_t>(WeaponControlStatus::Free);
        e->doctrine[DoctrineField::AutoGuns] = 1;
    }
    for (int i = 0; i < 6000 && said(d.sim, "optical, AP") < 4; ++i) d.sim.tick(0.1);
    CHECK(said(d.sim, "16-inch/50 Mk 7 scored") + said(d.sim, "16-inch/50 Mk 7 bracketed") > 0);
    CHECK(said(d.sim, "5-inch/38 Mk 12 scored") + said(d.sim, "5-inch/38 Mk 12 bracketed") > 0);
    CHECK(said(d.sim, "Phalanx") == 0 || said(d.sim, "Phalanx Blk 0 CIWS Burst [300 rnds] scored") == 0);
}

void history() { // GR-071: the battles of the Second World War begin as they should.
    const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);
    const auto start = [&](Simulation& sim, const char* battle) { sim.use_seed(1); CHECK(miles::load(sim, (root / "scenarios" / battle).string().c_str(), root)); };
    {
        Simulation sim; miles::map = {}; start(sim, "denmark_strait_1941.json");
        for (int i = 0; i < 3000; ++i) sim.tick(0.1); // Five minutes: all four ships fire, and by eye.
        for (const char* gun : {"15-inch/42 Mk I ", "14-inch/45 Mk VII (quadruple) ", "38 cm/52 SK C/34 ", "20.3 cm/60 SK C/34 "}) CHECK(said(sim, gun) > 0);
        CHECK(said(sim, "range, optical") > 0 && said(sim, "range, radar") == 0);
    }
    {
        Simulation sim; miles::map = {}; start(sim, "guadalcanal_1942.json");
        CHECK(sim.sighting.is_night(sim.sim_time, sim.map_center_lat, sim.map_center_lon));
        for (int i = 0; i < 300; ++i) sim.tick(0.1); // The Americans fire first, by radar.
        CHECK(said(sim, "GUNFIRE") > 0 && said(sim, "range, optical") == 0 && said(sim, "16-inch/45 Mk 6 ") > 0);
        for (int i = 0; i < 4500; ++i) sim.tick(0.1); // Kirishima comes behind her escorts.
        CHECK(said(sim, "36 cm/45 41st Year Type ") > 0 && said(sim, "range, optical") > 0); // At the flashes.
    }
    {
        Simulation sim; miles::map = {}; start(sim, "guadalcanal_first_night_1942.json");
        CHECK(sim.sighting.is_night(sim.sim_time, sim.map_center_lat, sim.map_center_lon));
        for (int i = 0; i < 3000; ++i) sim.tick(0.1); // Five minutes: battleships, cruisers and destroyers of both sides.
        for (const char* gun : {"8-inch/55 Mk 9 ", "6-inch/47 Mk 16 ", "5-inch/38 Mk 12 ", "36 cm/45 41st Year Type ", "14 cm/50 3rd Year Type ", "12.7 cm/50 3rd Year Type (twin) ", "10 cm/65 Type 98 "}) CHECK(said(sim, gun) > 0);
    }
}
} // namespace

int main() {
    tables(); aiming(); modifiers(); salvoes(); penetration(); others_nearby(); battle(); history();
    std::puts("gunnery tests passed");
}
