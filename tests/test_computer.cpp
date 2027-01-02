// GR-030: the computer plays by a player's rules and with a player's knowledge.
#include "miles.hpp"
#include "computer_players.hpp"
#include "game_clock.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
constexpr std::array<int, 3> nobody{0, 0, 0}, blue_player{0, 1, 0}, both_players{0, 1, 1}, spectator{1, 0, 0};

TrackState own_ship(uint32_t id, float x, float y) {
    TrackState t{};
    t.id = id; t.solution = ContactSolution::Exact; t.affiliation = ContactAffiliation::Friendly;
    to_east(t.lon) = x; to_north(t.lat) = y; t.heading_deg = t.ordered_heading_deg = 90; t.speed_kts = t.ordered_speed_kts = 15; t.dp = t.max_dp = 100;
    t.weapon_range_nm = 60; t.gun_range_nm = 8; t.esm_range_nm = 200;
    WeaponState missile{};
    missile.weapon_id = 0; missile.weapon_type = 1; missile.ammo = missile.max_ammo = 8; missile.ready = 1;
    missile.range_nm = missile.reach_nm = 60; missile.speed_kts = 550;
    t.weapons[0] = missile; t.weapon_count = 1;
    return t;
}
TrackState contact(uint64_t handle, float x, float y, ContactAffiliation label) {
    TrackState t{};
    t.id = handle; t.solution = ContactSolution::RadarTrack; t.fcs_quality = FireControlQuality::Positional;
    t.affiliation = label; t.platform_domain = PlatformDomain::Surface; t.classified = 1;
    t.platform_identified = label != ContactAffiliation::Unknown;
    to_east(t.lon) = x; to_north(t.lat) = y; t.motion_known = 1; t.speed_kts = 12; t.uncertainty_major_nm = 0.5f;
    std::snprintf(t.label, sizeof(t.label), "SKUNK-%03u", static_cast<unsigned>(handle % 1000));
    return t;
}
SnapshotPacket picture(double now, std::vector<TrackState> tracks) {
    SnapshotPacket p;
    p.side_doctrine.set_weapon_control(WeaponControlStatus::Tight);
    p.sim_time_sec = now; p.tracks = std::move(tracks);
    for (auto& t : p.tracks) if (t.solution == ContactSolution::Exact) game_doctrine::inherit(t.doctrine, t.doctrine_own, p.side_strategy, p.side_doctrine); // As the server does.
    p.track_count = static_cast<uint16_t>(p.tracks.size()); p.total_visible_tracks = p.track_count;
    return p;
}
bool releases_fire(const std::vector<CommandPacket>& orders, uint32_t unit) {
    for (const auto& o : orders)
        if (o.controlled_id == unit && (o.fire_missile || o.fire_hold == SwitchOrder::Off)) return true;
    return false;
}
double course_of(const std::vector<CommandPacket>& orders, uint32_t unit) {
    for (const auto& o : orders)
        if (o.controlled_id == unit && o.doctrine_scope == DoctrineScope::None && o.fire_hold == SwitchOrder::Preserve) return o.target_heading_deg;
    return -1.0;
}
}

// As a player would who wants to give every order to fire himself.
static void hold_fire(Simulation& sim) {
    CommandPacket hold{};
    hold.doctrine_scope = DoctrineScope::Side;
    hold.doctrine_set = doctrine_bit(DoctrineField::WeaponsAir) | doctrine_bit(DoctrineField::WeaponsSurface) | doctrine_bit(DoctrineField::WeaponsSubsurface);
    hold.doctrine.set_weapon_control(WeaponControlStatus::Hold);
    CHECK(sim.queue_command(Side::Blue, hold));
}

// "battle": the long fight in three regions alone, which runs at night.
int main(int argc, char** argv) {
    const bool battle = argc > 1 && std::string(argv[1]) == "battle";
    const std::string scenario = std::string(HARPOON_SOURCE_DIR) + "/tests/scenarios/norwegian_sea_large.json";

    // GR-036: with launchers fixed forward, it turns towards the enemy to fire while keeping its distance.
    {
        const auto course = [](uint16_t arc) {
            ComputerCommander c;
            auto ship = own_ship(1, 0, 0); ship.weapons[0].arc = arc;
            const auto enemy = contact(0x100000009ULL, 20, 0, ContactAffiliation::Hostile); // Too close: it opens the range.
            double last = -1.0;
            for (double now = 0.0; now <= 12.0; now += 4.0)
                if (const double ordered = course_of(c.think(picture(now, {ship, enemy})), 1); ordered >= 0.0) last = ordered;
            return last;
        };
        const double open = course(0x0FFF), forward = course(game_firing_arcs::named("PB") | game_firing_arcs::named("SB"));
        CHECK(std::abs(std::remainder(open - 90.0, 360.0)) > 95.0);
        CHECK(forward >= 0.0 && std::abs(std::remainder(forward - 90.0, 360.0)) <= 90.0);
    }

    // K1: a ship whose missiles do not reach stays beside one whose missiles do. Alone she closes.
    {
        const auto course = [](bool company, uint8_t captain, float reach) {
            ComputerCommander c;
            auto ship = own_ship(1, 0, 0), big = own_ship(2, -8, 0);
            ship.heading_deg = ship.ordered_heading_deg = 0;
            ship.weapon_range_nm = reach; ship.weapons[0].reach_nm = ship.weapons[0].range_nm = reach; ship.doctrine[DoctrineField::Aggressiveness] = captain;
            big.weapon_range_nm = 200.0f;
            const auto enemy = contact(0x100000009ULL, 60, 0, ContactAffiliation::Hostile);
            std::vector<TrackState> all{ship, enemy}; if (company) all.push_back(big);
            double last = -1.0;
            for (double now = 0.0; now <= 12.0; now += 4.0)
                if (const double ordered = course_of(c.think(picture(now, all)), 1); ordered >= 0.0) last = ordered;
            return std::abs(std::remainder(last - 90.0, 360.0)); // From the bearing to the enemy.
        };
        CHECK(course(true, 1, 22.0f) > 170.0);  // To her companion, astern.
        CHECK(course(true, 2, 22.0f) > 170.0 && course(false, 1, 22.0f) < 45.0);
    }

    // GR-048: a ship that withdraws from missiles first turns enough to fire back, if it may and can. Without launchers that need it, it just runs.
    {
        const auto course = [](uint16_t arc, float uncertainty, bool lost) {
            ComputerCommander c;
            auto ship = own_ship(1, 0, 0); ship.weapons[0].arc = arc; ship.heading_deg = ship.ordered_heading_deg = 0;
            auto enemy = contact(0x100000009ULL, 40, 0, ContactAffiliation::Hostile); enemy.uncertainty_major_nm = uncertainty; enemy.lost = lost;
            auto missile = contact(0x10000000AULL, 20, 0, ContactAffiliation::Hostile); missile.speed_kts = 550; missile.heading_deg = 270; missile.platform_domain = PlatformDomain::Air;
            missile.aging = static_cast<uint8_t>(contact_aging::Kind::Missile); std::snprintf(missile.label, sizeof(missile.label), "VAMPIRE-010");
            double last = -1.0;
            for (double now = 0.0; now <= 20.0; now += 5.0) {
                if (const double ordered = course_of(c.think(picture(now, {ship, enemy, missile})), 1); ordered >= 0.0) last = ordered;
                if (last >= 0.0) ship.ordered_heading_deg = static_cast<float>(last);
            }
            return last;
        };
        const auto off = [](double ordered) { return std::abs(std::remainder(ordered - 90.0, 360.0)); }; // From the bearing to the enemy.
        const uint16_t forward = game_firing_arcs::named("PB") | game_firing_arcs::named("SB");
        CHECK(off(course(forward, 0.5f, false)) <= 90.0);
        // With the enemy right astern both sides are as good: she turns to the nearer one, and does not change her mind.
        for (const float heading : {330.0f, 200.0f}) {
            ComputerCommander c;
            auto ship = own_ship(1, 0, 0); ship.weapons[0].arc = forward; ship.heading_deg = ship.ordered_heading_deg = heading;
            const auto enemy = contact(0x100000009ULL, 40, 0, ContactAffiliation::Hostile);
            auto missile = contact(0x10000000AULL, 20, 0, ContactAffiliation::Hostile); missile.speed_kts = 550; missile.heading_deg = 270; missile.platform_domain = PlatformDomain::Air;
            missile.aging = static_cast<uint8_t>(contact_aging::Kind::Missile); std::snprintf(missile.label, sizeof(missile.label), "VAMPIRE-010");
            double last = -1.0;
            for (double now = 0.0; now <= 40.0; now += 5.0)
                if (const double ordered = course_of(c.think(picture(now, {ship, enemy, missile})), 1); ordered >= 0.0) last = ordered;
            CHECK(last >= 0.0 && std::abs(std::remainder(last - heading, 360.0)) < 60.0);
        }
        CHECK(off(course(0x0FFF, 0.5f, false)) > 170.0 && off(course(forward, 20.0f, false)) > 170.0 && off(course(forward, 0.5f, true)) > 170.0);
    }
    // GR-030: missiles from nobody on the plot. An aircraft searches where they came from, once it has heard of them, and then stays with the enemy.
    {
        const auto search = [](bool told, std::vector<TrackState> others) {
            ComputerCommander c;
            auto ship = own_ship(1, 0, 0), scout = own_ship(2, -5, 0);
            scout.is_aircraft = 1; std::snprintf(scout.label, sizeof(scout.label), "Scout"); scout.weapon_count = 0; scout.speed_kts = scout.ordered_speed_kts = 80; scout.heading_deg = scout.ordered_heading_deg = 270;
            auto missile = contact(0x10000000AULL, 20, 20, ContactAffiliation::Hostile); missile.speed_kts = 550; missile.heading_deg = 225; missile.platform_domain = PlatformDomain::Air;
            missile.aging = static_cast<uint8_t>(contact_aging::Kind::Missile); std::snprintf(missile.label, sizeof(missile.label), "VAMPIRE-010");
            const auto knows = [told](uint64_t unit, uint64_t id) { return told || unit != 2 || id != 0x10000000AULL; };
            std::vector<TrackState> all{ship, scout, missile}; all.insert(all.end(), others.begin(), others.end());
            c.think(picture(0.0, all), false, knows);
            all.erase(all.begin() + 2); // Shot down. The aircraft was busy saving itself.
            std::string why;
            for (double now = 5.0; now <= 600.0; now += 5.0) {
                c.think(picture(now, all), false, knows);
                for (const auto& reason : c.take_reasons()) if (reason.find("Scout") != std::string::npos) why = reason;
            }
            return why;
        };
        const auto said = [](const std::string& why, const char* text) { return why.find(text) != std::string::npos; };
        const auto suspect = contact(0x100000009ULL, 30, 28, ContactAffiliation::Unknown), elsewhere = contact(0x10000000BULL, -10, 0, ContactAffiliation::Unknown);
        CHECK(said(search(true, {}), "searches where the missiles came from"));
        CHECK(!said(search(false, {}), "searches where"));
        CHECK(said(search(true, {elsewhere, suspect}), (std::string("may have fired at us, takes a look at ") + suspect.label).c_str()));
        CHECK(said(search(true, {elsewhere, contact(0x100000009ULL, 30, 28, ContactAffiliation::Hostile)}), "keeps an eye on"));

        // K2: nobody is in the air. A helicopter is launched for it once, and only from a ship that has heard of the attack.
        const auto launches = [](bool told, bool airborne) {
            ComputerCommander c;
            auto ship = own_ship(1, 0, 0), scout = own_ship(2, -5, 0);
            ship.air_aboard = 2; scout.is_aircraft = 1; scout.weapon_count = 0; scout.speed_kts = scout.ordered_speed_kts = 80;
            auto missile = contact(0x10000000AULL, 20, 20, ContactAffiliation::Hostile); missile.speed_kts = 550; missile.heading_deg = 225; missile.platform_domain = PlatformDomain::Air;
            missile.aging = static_cast<uint8_t>(contact_aging::Kind::Missile); std::snprintf(missile.label, sizeof(missile.label), "VAMPIRE-010");
            AircraftAboard jet, helicopter;
            jet.id = 50; helicopter.id = 51; helicopter.rotary = 1;
            for (auto* plane : {&jet, &helicopter}) { plane->host_id = 1; plane->host_ready = 1; plane->status = 4; plane->radius_nm = 200.0f; }
            std::vector<uint32_t> launched;
            for (double now = 0.0; now <= 600.0; now += 5.0) {
                std::vector<TrackState> all{ship};
                if (airborne) all.push_back(scout);
                if (now < 20.0) all.push_back(missile);
                auto p = picture(now, all); p.aircraft = {jet, helicopter};
                for (const auto& order : c.think(p, false, [told](uint64_t, uint64_t) { return told; })) if (order.air_order == AirOrder::Launch) launched.push_back(order.controlled_id);
            }
            return launched;
        };
        CHECK(launches(true, false) == std::vector<uint32_t>{51} && launches(false, false).empty() && launches(true, true).empty());
        // K3: it does not fly the same line again. Each time it turns, it looks farther to the side.
        {
            ComputerCommander c;
            auto ship = own_ship(1, 0, 0), scout = own_ship(2, 0, 1);
            scout.is_aircraft = 1; scout.weapon_count = 0;
            auto missile = contact(0x10000000AULL, 0, 20, ContactAffiliation::Hostile); missile.speed_kts = 550; missile.heading_deg = 180; missile.platform_domain = PlatformDomain::Air;
            missile.aging = static_cast<uint8_t>(contact_aging::Kind::Missile); std::snprintf(missile.label, sizeof(missile.label), "VAMPIRE-010");
            double widest = 0.0, first = 0.0, course = 0.0;
            for (double now = 0.0; now <= 5400.0; now += 5.0) {
                std::vector<TrackState> all{ship, scout};
                if (now < 20.0) all.push_back(missile);
                if (const double ordered = course_of(c.think(picture(now, all)), 2); ordered >= 0.0) course = ordered;
                const auto on = geo::ahead(scout, course, 200.0 * 5.0 / 3600.0); // At 200 knots.
                geo::put(scout, on); scout.heading_deg = scout.ordered_heading_deg = static_cast<float>(course);
                const double aside = std::abs(geo::offset(ship, scout).east);
                if (now <= 1000.0) first = std::max(first, aside);
                widest = std::max(widest, aside);
            }
            CHECK(first < 5.0 && widest > 20.0);
        }

        // It goes on, even after an hour and with a stranger near, until the enemy is seen to sink. The captain's setting says whether a ship runs or goes there too.
        const auto fight = [](uint8_t how, bool found, bool sunk) {
            ComputerCommander c;
            auto ship = own_ship(1, 0, 0), scout = own_ship(2, -5, 0);
            std::snprintf(ship.label, sizeof(ship.label), "Ship"); std::snprintf(scout.label, sizeof(scout.label), "Scout");
            ship.doctrine[DoctrineField::Aggressiveness] = how; ship.doctrine_own = doctrine_bit(DoctrineField::Aggressiveness);
            scout.is_aircraft = 1; scout.weapon_count = 0;
            auto missile = contact(0x10000000AULL, 20, 20, ContactAffiliation::Hostile); missile.speed_kts = 550; missile.heading_deg = 225; missile.platform_domain = PlatformDomain::Air;
            missile.aging = static_cast<uint8_t>(contact_aging::Kind::Missile); std::snprintf(missile.label, sizeof(missile.label), "VAMPIRE-010");
            const auto enemy = contact(0x100000009ULL, 30, 28, ContactAffiliation::Hostile), stranger = contact(0x10000000BULL, -10, 0, ContactAffiliation::Unknown);
            std::array<std::string, 2> why;
            for (double now = 0.0; now <= 4000.0; now += 5.0) {
                std::vector<TrackState> all{ship, scout, stranger};
                if (now < 20.0) all.push_back(missile);
                if (found && now >= 20.0 && now < 60.0) all.push_back(enemy);
                auto p = picture(now, all);
                if (sunk && now >= 60.0) { SunkMarker marker; marker.id = enemy.id; marker.affiliation = ContactAffiliation::Hostile; p.sunk.push_back(marker); }
                c.think(p);
                for (const auto& reason : c.take_reasons()) if (reason.find("RULES") == std::string::npos) why[reason.find("Scout") != std::string::npos] = reason;
            }
            return why;
        };
        const auto cautious = fight(0, false, false), press = fight(2, false, false), lost = fight(2, true, false), over = fight(2, true, true);
        CHECK(said(press[0], "goes after whoever fired") && !said(cautious[0], "goes after"));
        CHECK(said(press[1], "searches where the missiles came from") && said(cautious[1], "searches where the missiles came from"));
        CHECK(said(lost[0], "goes where the enemy was last seen") && said(lost[1], "searches where the enemy was last seen"));
        CHECK(!said(over[0], "enemy") && !said(over[1], "enemy"));
    }

    // GR-081: one answer to each shared question, whether a ship asks or the commander.
    {
        using namespace doctrine;
        Report m; m.kind = Kind::Missile; m.plotted = true; m.range_nm = 20.0;
        CHECK(!missile_attack(m)); // Not known to be hostile or on its way to us.
        m.vampire = true; CHECK(missile_attack(m));
        m.range_nm = 31.0; CHECK(!missile_attack(m));
        m.range_nm = 20.0; m.lost = true; CHECK(!missile_attack(m));
        m = Report{}; m.kind = Kind::Aircraft; m.plotted = m.motion_known = true; m.range_nm = 20.0; m.speed_kts = 500.0; m.affiliation = ContactAffiliation::Hostile;
        CHECK(missile_attack(m)); m.off_deg = 40.0; CHECK(!missile_attack(m)); m.off_deg = 0.0; m.speed_kts = 200.0; CHECK(!missile_attack(m));
        m = Report{}; m.vampire = true; CHECK(!missile_attack(m)); m.heard = true; CHECK(missile_attack(m)); // A bearing counts for the ship that hears it.
        Report t; t.kind = Kind::Torpedo; t.plotted = true; t.range_nm = 7.0;
        CHECK(torpedo_attack(t)); t.motion_known = true; t.off_deg = 80.0; CHECK(torpedo_attack(t));
        t.off_deg = 120.0; CHECK(!torpedo_attack(t)); t.off_deg = 0.0; t.range_nm = 9.0; CHECK(!torpedo_attack(t));
        for (const bool free : {false, true}) {
            CHECK(to_be_spared(ContactAffiliation::Friendly, free) && to_be_spared(ContactAffiliation::Neutral, free));
            CHECK(!to_be_spared(ContactAffiliation::Hostile, free) && to_be_spared(ContactAffiliation::Unknown, free) == !free);
        }
        TrackState seen = contact(0x100000009ULL, 20, 0, ContactAffiliation::Unknown);
        CHECK(!flies(seen)); seen.speed_kts = 80; CHECK(!flies(seen)); seen.speed_kts = 120; CHECK(flies(seen));
        seen.aging = static_cast<uint8_t>(Kind::Ship); CHECK(!flies(seen));
        seen.lost = 1; CHECK(!current(seen)); seen.esm_live_bearing_count = 1; CHECK(current(seen)); // Still heard.
        // A ship and the picture of its side come to the same answer about the same contact.
        SideContact side{}; side.kind = ContactKind::ActiveRadar; side.classified = side.motion_known = true; side.contact_type = "torpedo";
        to_east(side.estimated_lon) = 5.0; side.estimated_heading_deg = 270.0; side.estimated_speed_kts = 40.0; side.look_interval_sec = 1.0;
        TrackState drawn{}; drawn.known_torpedo = 1; drawn.solution = ContactSolution::RadarTrack; to_east(drawn.lon) = 5.0f; drawn.heading_deg = 270.0f; drawn.speed_kts = 40.0f; drawn.motion_known = 1;
        TrackState us = own_ship(1, 0, 0);
        const Report a = report(side, 0.0, 0.0, 0.0, false), b = report(drawn, us);
        CHECK(torpedo_attack(a) && torpedo_attack(b) && std::abs(a.off_deg) < 1e-3 && std::abs(b.off_deg) < 1e-3 && a.range_nm == b.range_nm);
        // An enemy that has only been heard is a ship, unless it flies.
        SideContact heard{}; heard.contact_type = "emitter"; heard.kind = ContactKind::PassiveFix;
        CHECK(game_doctrine::target_kind(heard) == game_doctrine::TargetKind::Unknown);
        heard.affiliation = ContactAffiliation::Hostile; CHECK(game_doctrine::target_kind(heard) == game_doctrine::TargetKind::Surface);
        heard.motion_known = true; heard.estimated_speed_kts = 500.0; CHECK(game_doctrine::target_kind(heard) == game_doctrine::TargetKind::Unknown);
        heard.kind = ContactKind::EsmLob; heard.motion_known = false; CHECK(game_doctrine::target_kind(heard) == game_doctrine::TargetKind::Unknown);
    }

    // GR-081: every decision has a reason, said once. Decisions never look at the game itself.
    {
        ComputerCommander c;
        const auto ship = own_ship(1, 0, 0), enemy = contact(0x100000009ULL, 50, 0, ContactAffiliation::Hostile);
        const auto said = [](const std::vector<std::string>& reasons, const char* text) {
            return std::count_if(reasons.begin(), reasons.end(), [&](const std::string& r) { return r.find(text) != std::string::npos; }); };
        c.think(picture(0.0, {ship, enemy}));
        CHECK(said(c.take_reasons(), "FIGHT: attacks SKUNK-") == 1);
        c.think(picture(5.0, {ship, enemy}));
        CHECK(said(c.take_reasons(), "attacks") == 0);
        c.think(picture(10.0, {ship}));
        CHECK(said(c.take_reasons(), "MISSION: carries out its orders") == 1);
        int files = 0;
        for (const auto& file : std::filesystem::directory_iterator(std::string(HARPOON_SOURCE_DIR) + "/shared/doctrine")) {
            std::ifstream in(file.path());
            const std::string text((std::istreambuf_iterator<char>(in)), {});
            CHECK(!text.empty() && text.find("sim_core.hpp") == std::string::npos);
            ++files;
        }
        CHECK(files >= 8);
    }

    // Without an area, a fight far away is left to others, but not one its own missiles reach.
    {
        const auto goes_after = [](float nm, float reach) {
            ComputerCommander c;
            auto ship = own_ship(1, 0, 0); ship.heading_deg = ship.ordered_heading_deg = 0; ship.weapon_range_nm = reach;
            const auto enemy = contact(0x100000009ULL, nm, 0, ContactAffiliation::Hostile);
            bool went = false;
            for (double now = 0.0; now <= 12.0; now += 4.0)
                if (const double ordered = course_of(c.think(picture(now, {ship, enemy})), 1); ordered >= 0.0) went = went || std::abs(std::remainder(ordered - 90.0, 360.0)) < 45.0;
            return went;
        };
        CHECK(goes_after(190, 60) && !goes_after(210, 60) && goes_after(210, 300));
    }
    // The three regions of the large scenario: BLUE has a player who gives no orders but one, to shell the base.
    if (battle) {
        Simulation sim; miles::map = {};
        CHECK(miles::load(sim, scenario.c_str()));
        const auto at = [&](uint32_t id) -> Entity& { return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; }); };
        const auto rounds = [&](uint32_t id, const char* name) { for (const auto& w : at(id).weapon_inventory) if (w.name.find(name) != std::string::npos) return w.quantity; return -1; };
        const auto known = [](const auto& contacts, uint32_t id) { const auto c = contacts.find(id); return c != contacts.end() && c->second.affiliation == ContactAffiliation::Hostile && is_positional(c->second.kind); };
        const std::vector<uint32_t> first{1, 2, 3, 4}, carriers{20, 21, 22, 23, 30, 31, 32, 33}, battleships{40, 41};
        // Out of reach of each other's missiles.
        const auto apart = [&](const auto& some, const auto& others) { double nm = 1e9; for (auto a : some) for (auto b : others) nm = std::min(nm, geo::distance(at(a), at(b))); return nm; };
        CHECK(apart(first, carriers) > 300.0 && apart(first, battleships) > 300.0 && apart(carriers, battleships) > 300.0);
        CHECK(rounds(40, "Harpoon") == 16 && rounds(40, "TASM") == 16 && rounds(40, "TLAM") == 16 && rounds(40, "16-inch") == 1220);
        CHECK(rounds(41, "Harpoon") == 16 && rounds(41, "TASM") == -1 && rounds(41, "TLAM") == 32); // GR-019: land attack.
        CHECK(sim.find_aboard(372) && sim.find_aboard(372)->host_id == 40);
        CHECK(at(20).computer_commanded && !at(40).computer_commanded && !at(1).computer_commanded);
        CHECK(at(1).doctrine[DoctrineField::WeaponsSurface] == static_cast<uint8_t>(WeaponControlStatus::Tight)); // GR-104: ready to fight without a word from anybody.
        hold_fire(sim);
        ComputerPlayers computer(true);
        const int harpoons = rounds(1, "Harpoon"), sandbox = rounds(30, "SS-N-12");
        bool iowa_hit = false, jersey_hit = false, petrov = false, slava = false, ivanator = false, nimitz = false;
        for (double t = 0.0; t < 4800.0; t += 0.5) {
            computer.update(sim, blue_player); sim.tick(0.5);
            if (std::fmod(t, 30.0) == 0.0 && at(203).alive && at(203).dp * 2 >= at(203).max_dp) { // Until it is a wreck: it must still see Iowa for the bombers below.
                CommandPacket shell{};
                shell.controlled_id = 40; shell.fire_gun = 1; shell.weapon_slot = 0;
                shell.target_heading_deg = static_cast<float>(at(40).heading_deg); shell.target_speed_kts = static_cast<float>(at(40).speed_kts);
                const auto view = sim.build_snapshot(Side::Blue);
                for (size_t i = 0; i < view.track_count; ++i) {
                    const auto& track = view.tracks[i];
                    if (track.platform_domain == PlatformDomain::Land && geo::distance(track, at(203)) < 0.1) shell.target_contact_handle = track.id;
                    if (track.id == 40) for (size_t w = 0; w < track.weapon_count; ++w) if (std::string(track.weapons[w].name).find("16-inch") != std::string::npos) shell.weapon_slot = track.weapons[w].weapon_id;
                }
                CHECK(sim.queue_command(Side::Blue, shell));
            }
            iowa_hit = iowa_hit || at(40).dp < at(40).max_dp; jersey_hit = jersey_hit || at(41).dp < at(41).max_dp;
            petrov = petrov || known(sim.blue_contacts, 3); slava = slava || known(sim.blue_contacts, 4); ivanator = ivanator || known(sim.red_contacts, 2);
            nimitz = nimitz || known(sim.red_contacts, 20) || known(sim.red_contacts, 21);
            if (t == 1200.0) CHECK(!at(203).alive || at(203).dp * 2 < at(203).max_dp); // The base is a wreck before New Jersey arrives. The rest is luck.
            // BLUE's frigates have been told to hold their fire, and do while others of their side fight, until they are attacked.
            if (t == 1500.0) CHECK(rounds(1, "Harpoon") == harpoons && known(sim.blue_contacts, 30));
        }
        CHECK(petrov && slava && ivanator); // The first fight goes on as before.
        CHECK(nimitz && rounds(30, "SS-N-12") < sandbox); // Kiev has fired at the Nimitz group.
        CHECK(iowa_hit && jersey_hit);
        // GR-086: RED's bombers come for Iowa by themselves. BLUE's player launches their own.
        const auto lines = [&](const char* a, const char* b) { return std::count_if(sim.event_log.begin(), sim.event_log.end(), [&](const std::string& line) { return line.find(a) != std::string::npos && line.find(b) != std::string::npos; }); };
        CHECK(lines("Severomorsk Backfire 1", "launched to strike") == 1 && lines("Severomorsk Backfire 1", "airborne") >= 1);
        CHECK(lines("fired #", "AS-4 Kitchen") >= 2 && lines("Severomorsk Backfire 1", "goes home") >= 1);
        CHECK(lines("Nimitz Intruder", "launched to") == 0 && lines("Nimitz Intruder", "airborne") == 0);
        for (const auto& line : sim.event_log) CHECK(line.find("fired #") == std::string::npos || line.find("TLAM") == std::string::npos); // Against bases, and only by order.
    }
    if (battle) return 0;

    // The frigates fire from beyond RED's radar, and none of RED has seen them: RED finds out who it was and fires back.
    {
        Simulation sim; miles::map = {};
        CHECK(miles::load(sim, scenario.c_str()));
        std::erase_if(sim.entities, [](const Entity& e) { return std::abs(north(e.lat)) > 150.0 || std::abs(east(e.lon)) > 100.0; }); // Only this fight.
        ComputerPlayers computer(true);
        int fired = 0; bool answered = false;
        for (double t = 0.0; t < 1200.0 && !answered; t += 0.5) {
            computer.update(sim, blue_player);
            if (t >= 240.0 && fired < 4 && std::fmod(t, 5.0) == 0.0) {
                const auto view = sim.build_snapshot(Side::Blue);
                const auto petrov = std::find_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.id == 3; });
                for (size_t i = 0; i < view.track_count; ++i) {
                    const auto& track = view.tracks[i];
                    if (track.solution == ContactSolution::Exact || track.solution == ContactSolution::BearingOnly || geo::distance(track, *petrov) > 2.5) continue;
                    CommandPacket shot{}; shot.controlled_id = 2; shot.fire_missile = 1; shot.target_contact_handle = track.id; shot.target_heading_deg = 225; shot.target_speed_kts = 12;
                    CHECK(sim.queue_command(Side::Blue, shot)); ++fired; break;
                }
            }
            sim.tick(0.5);
            answered = std::any_of(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.is_missile && e.missile_launcher_id == 4 && e.munition.kind == Munition::AntiShip; });
        }
        CHECK(fired == 4 && answered);
        // It then waits for the result of its salvo, although it is under attack.
        std::set<uint32_t> salvo;
        for (double t = 0.0; t < 45.0; t += 0.5) {
            computer.update(sim, blue_player); sim.tick(0.5);
            for (const Entity& e : sim.entities) if (e.is_missile && e.missile_launcher_id == 4 && e.munition.kind == Munition::AntiShip) salvo.insert(e.id);
        }
        CHECK(salvo.size() == 4);
    }

    // GR-086: who is sent, against whom, and only on what the base has been told.
    {
        auto base = own_ship(10, 0, 0); base.is_base = 1; base.air_aboard = 3; base.weapon_count = 0;
        const auto plane = [](uint32_t id, float strike, float intercept) {
            AircraftAboard a{}; a.id = id; a.host_id = 10; a.status = 4; a.armed = a.host_ready = 1; a.strike_nm = strike; a.intercept_nm = intercept; a.radius_nm = 1000.0f; return a; };
        const auto ship = contact(0x100000009ULL, 300, 0, ContactAffiliation::Hostile);
        auto jet = contact(0x10000000AULL, 100, 0, ContactAffiliation::Hostile);
        jet.platform_domain = PlatformDomain::Air; jet.speed_kts = 450; jet.aging = static_cast<uint8_t>(contact_aging::Kind::Aircraft);
        const auto launched = [&](std::vector<TrackState> tracks, std::vector<AircraftAboard> aircraft, bool handed_over = false, bool told = true) {
            ComputerCommander c;
            auto p = picture(0.0, std::move(tracks)); p.aircraft = std::move(aircraft);
            std::set<uint32_t> ids;
            for (const auto& o : c.think(p, handed_over, [told](uint64_t, uint64_t) { return told; })) if (o.air_order == AirOrder::Launch) { CHECK(o.by_computer); ids.insert(o.controlled_id); }
            return ids;
        };
        const auto bomber = plane(21, 248, 0), fighter = plane(22, 0, 40), short_arm = plane(23, 5, 5);
        using Ids = std::set<uint32_t>;
        CHECK((launched({base, ship}, {bomber, fighter, short_arm}) == Ids{21}));
        CHECK((launched({base, jet}, {bomber, fighter}) == Ids{22}));
        CHECK((launched({base, ship, jet}, {bomber, fighter}) == Ids{21, 22}));
        CHECK(launched({base, ship}, {bomber}, true).empty());         // Its player launches them.
        CHECK(launched({base, ship}, {bomber}, false, false).empty()); // Nobody has told the base.
        CHECK(launched({base, contact(0x100000009ULL, 300, 0, ContactAffiliation::Unknown)}, {bomber}).empty());
        CHECK(launched({base, contact(0x100000009ULL, 1200, 0, ContactAffiliation::Hostile)}, {bomber}).empty()); // Too far.
        auto unarmed = bomber; unarmed.armed = 0; CHECK(launched({base, ship}, {unarmed}).empty());
        auto closed = bomber; closed.host_ready = 0; CHECK(launched({base, ship}, {closed}).empty());
        std::vector<AircraftAboard> wing; for (uint32_t id = 31; id < 39; ++id) wing.push_back(plane(id, 248, 0));
        CHECK(launched({base, ship}, wing).size() == 4); // No more for one target.
        base.doctrine.set_weapon_control(WeaponControlStatus::Hold); base.doctrine_own = ~0u;
        CHECK(launched({base, ship, jet}, {bomber, fighter}).empty());
    }

    // Who commands: only an empty side, only when somebody is there, and after a pause.
    {
        Simulation sim; miles::map = {};
        const std::filesystem::path root = HARPOON_SOURCE_DIR;
        CHECK(miles::load(sim, (root / "tests/scenarios/norwegian_sea_large.json").string().c_str(), root));
        std::erase_if(sim.entities, [](const Entity& e) { return e.id > 2; }); // Only the two that keep station.
        const auto at = [&](uint32_t id) -> Entity& { return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; }); };
        const auto run = [&](double seconds) { for (double t = 0.0; t < seconds; t += 0.5) sim.tick(0.5); };
        const auto steer = [&](uint32_t id, float course) {
            CommandPacket cmd{};
            cmd.controlled_id = id; cmd.new_course = 1; cmd.target_heading_deg = course;
            cmd.target_speed_kts = static_cast<float>(at(id).ordered_speed_kts.value_or(at(id).speed_kts));
            CHECK(sim.queue_command(Side::Blue, cmd)); sim.tick(0.5);
        };
        // GR-089: a station on its bow. It gets there from the other side, and turns with it.
        const auto station = [&](float nm, float deg, Station how) {
            CommandPacket cmd{};
            cmd.controlled_id = 2; cmd.set_follow = 1; cmd.follow_count = 1; cmd.follow[0] = 1; cmd.follow_nm = nm; cmd.station = how; cmd.station_deg = deg;
            const bool taken = sim.queue_command(Side::Blue, cmd); sim.tick(0.5);
            return taken;
        };
        const auto off = [&](float nm, float deg, Station how) {
            return geo::distance(at(2), geo::ahead(at(1), deg + (how == Station::Relative ? at(1).heading_deg : 0.0), nm));
        };
        CHECK(station(4.0f, 45.0f, Station::Relative)); run(4500.0);
        CHECK(off(4.0f, 45.0f, Station::Relative) < 0.4 && std::abs(at(2).speed_kts - at(1).speed_kts) < 1.5);
        steer(1, 180.0f); run(4500.0);
        CHECK(off(4.0f, 45.0f, Station::Relative) < 0.4);
        CHECK(station(4.0f, 0.0f, Station::True)); run(4500.0);
        CHECK(off(4.0f, 0.0f, Station::True) < 0.4);
        const auto told = sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < told.track_count; ++i) if (told.tracks[i].id == 2) CHECK(told.tracks[i].station == Station::True && told.tracks[i].station_deg == 0.0f && told.tracks[i].follow_nm == 4.0f);
        station(9.0f, 360.0f, Station::True); station(9.0f, 10.0f, static_cast<Station>(3)); // Neither is an order.
        CHECK(at(2).station == Station::True && at(2).station_deg == 0.0 && at(2).follow_nm == 4.0);
        CHECK(station(3.0f, 0.0f, Station::AnySide) && at(2).station == Station::AnySide && at(2).following.size() == 1); // Plain following.
    }
    // GR-098: groups.
    {
        Simulation sim; miles::map = {};
        const std::filesystem::path root = HARPOON_SOURCE_DIR;
        CHECK(miles::load(sim, (root / "tests/scenarios/norwegian_sea_large.json").string().c_str(), root));
        std::vector<uint32_t> blue;
        uint32_t red = 0, base = 0;
        for (const Entity& e : sim.entities) {
            if (e.land_base) base = e.side == Side::Blue ? e.id : base;
            else if (e.side == Side::Blue) blue.push_back(e.id);
            else if (e.side == Side::Red) red = e.id;
        }
        CHECK(blue.size() >= 5 && red && base && !sim.aboard.empty());
        const auto plane = std::find_if(sim.aboard.begin(), sim.aboard.end(), [](const auto& s) { return s.unit.side == Side::Blue; });
        CHECK(plane != sim.aboard.end());
        const auto group = [&](uint32_t id) { for (const Entity& e : sim.entities) if (e.id == id) return int(e.group); return int(plane->unit.id == id ? plane->unit.group : 0); };
        const auto send = [&](Side side, uint32_t id, GroupOrder order, uint32_t with = 0) {
            CommandPacket cmd{}; cmd.controlled_id = id; cmd.group_order = order; cmd.group_with = with;
            CHECK(sim.queue_command(side, cmd)); sim.take_orders(); // At once, also while time stands still.
        };
        const auto speed = [&](uint32_t id) { for (const Entity& e : sim.entities) if (e.id == id) return e.ordered_speed_kts; return std::optional<double>{}; };
        const auto before = speed(blue[0]);
        send(Side::Blue, blue[0], GroupOrder::Join, blue[0]); CHECK(group(blue[0]) == 1);
        send(Side::Blue, blue[1], GroupOrder::Join, blue[0]); send(Side::Blue, plane->unit.id, GroupOrder::Join, blue[0]);
        CHECK(group(blue[1]) == 1 && group(plane->unit.id) == 1 && speed(blue[0]) == before); // Also one on deck; and nothing else changes.
        // It has a name at once, in the way of its side. A player can ask for another, or give it one, which then stays.
        const auto called = [&](uint8_t number) { const auto p = sim.build_snapshot(Side::Blue); for (const auto& t : p.tracks) if (t.group == number) return std::string(t.group_name); return std::string(); };
        const auto rename = [&](const char* text) {
            CommandPacket cmd{}; cmd.controlled_id = blue[0]; cmd.group_order = GroupOrder::Name; std::snprintf(cmd.name, sizeof(cmd.name), "%s", text);
            CHECK(sim.queue_command(Side::Blue, cmd)); sim.take_orders();
            return called(1);
        };
        const std::string first = called(1), second = rename("");
        CHECK(!first.empty() && !second.empty() && first != second && first.find("KUG") == std::string::npos);
        CHECK(rename("  Hunter\n Killers ") == "Hunter Killers");
        send(Side::Blue, blue[2], GroupOrder::Join, blue[0]); CHECK(called(1) == "Hunter Killers");
        send(Side::Blue, blue[2], GroupOrder::Leave);
        send(Side::Blue, blue[2], GroupOrder::Join, blue[3]); CHECK(group(blue[2]) == 2 && group(blue[3]) == 2); // Another one, begun by its first member.
        send(Side::Blue, red, GroupOrder::Join, blue[0]); send(Side::Blue, base, GroupOrder::Join, blue[0]); send(Side::Red, blue[4], GroupOrder::Join, blue[4]);
        send(Side::Blue, blue[4], GroupOrder::Join, red); send(Side::Blue, blue[4], GroupOrder::Join, 999999);
        CHECK(!group(red) && !group(base) && !group(blue[4]));
        const auto enemy = sim.build_snapshot(Side::Red);
        CHECK(std::none_of(enemy.tracks.begin(), enemy.tracks.end(), [](const TrackState& t) { return t.group != 0 || t.group_name[0]; })); // Not for the enemy.
        const auto seen = sim.build_snapshot(Side::Blue);
        CHECK(std::count_if(seen.tracks.begin(), seen.tracks.end(), [](const TrackState& t) { return t.group == 1; }) == 2);
        send(Side::Blue, blue[3], GroupOrder::Join, blue[0]); CHECK(group(blue[3]) == 1 && group(blue[2]) == 0); // The one left behind is no group.
        send(Side::Blue, blue[1], GroupOrder::Leave); CHECK(!group(blue[1]) && group(blue[0]) == 1);
        send(Side::Blue, blue[0], GroupOrder::Split); CHECK(!group(blue[0]) && !group(blue[3]) && !group(plane->unit.id));
        CommandPacket wrong{}; wrong.controlled_id = blue[0]; wrong.group_order = static_cast<GroupOrder>(9);
        sim.queue_command(Side::Blue, wrong); sim.take_orders(); CHECK(!group(blue[0]));
        // GR-111: every unit of BLUE and RED has a tactical callsign of its own, which only its side is told.
        const auto tactical = [&](uint32_t id) { for (Entity* e : sim.units_of(Side::Blue)) if (e->id == id) return e->tactical; return std::string(); };
        std::set<std::string> called_by;
        for (const Side side : {Side::Blue, Side::Red}) for (const Entity* e : sim.units_of(side)) CHECK(e->civilian || (!e->tactical.empty() && called_by.insert(std::string(player_side_name(side)) + e->tactical).second));
        for (const Entity* e : sim.units_of(Side::Blue)) if (std::string(e->class_name).starts_with("F-14")) CHECK(e->tactical.starts_with("EAGLE-"));
        for (const auto& t : enemy.tracks) CHECK(t.side == Side::Red || !t.tactical[0]);
        const auto callsign = [&](Side side, uint32_t id, const char* text) {
            CommandPacket cmd{}; cmd.controlled_id = id; cmd.set_callsign = 1; std::snprintf(cmd.name, sizeof(cmd.name), "%s", text);
            CHECK(sim.queue_command(side, cmd)); sim.take_orders();
        };
        const std::string by_rule = tactical(blue[0]);
        callsign(Side::Blue, blue[0], "PIKE-[num]"); callsign(Side::Blue, blue[1], "PIKE-[num]"); callsign(Side::Blue, plane->unit.id, "PIKE-[num]");
        CHECK(tactical(blue[0]) == "PIKE-1" && tactical(blue[1]) == "PIKE-2" && tactical(plane->unit.id) == "PIKE-3");
        callsign(Side::Red, blue[0], "SPY"); CHECK(tactical(blue[0]) == "PIKE-1");
        callsign(Side::Blue, blue[0], ""); CHECK(tactical(blue[0]) == by_rule);
        // A mission without a name gets one, another each time.
        StrategyPacket mission; mission.mission = NEW_MISSION; mission.strategy = sim.side_strategy[Side::Blue];
        const size_t missions = sim.missions[Side::Blue].size();
        CHECK(sim.order_strategy(Side::Blue, mission) && sim.order_strategy(Side::Blue, mission) && sim.missions[Side::Blue].size() == missions + 2);
        CHECK(sim.missions[Side::Blue][missions].name[0] && std::string(sim.missions[Side::Blue][missions].name) != sim.missions[Side::Blue][missions + 1].name);
        // From the scenario.
        nlohmann::json file = nlohmann::json::parse(std::ifstream(root / "tests/scenarios/norwegian_sea_large.json"));
        for (auto& u : file["units"]) if (u["unit_id"] == blue[0] || u["unit_id"] == blue[1]) u["group"] = 7, u["group_name"] = "TG 60.1";
        file["sides"][0]["callsigns"] = nlohmann::json::parse(R"([{"type":"warship","callsign":"PIKE-[num]"}])");
        Simulation loaded; miles::map = {};
        CHECK(miles::load_json(loaded, file, root) && std::count_if(loaded.entities.begin(), loaded.entities.end(), [](const Entity& e) { return e.group == 7; }) == 2);
        CHECK(loaded.group_names.at({Side::Blue, 7}).name == "TG 60.1");
        for (const Entity* e : loaded.units_of(Side::Blue)) if (naming::warship(e->unit_type)) CHECK(e->tactical.starts_with("PIKE-"));
        file["units"][0]["group"] = 100; Simulation refused; CHECK(!miles::load_json(refused, file, root));
    }
    // GR-089: the guide goes at the pace of its escorts, and another takes over when it is lost.
    {
        using game_follow::recount;
        const auto place = recount({4.0, 270.0, true}, {4.0, 90.0, true}, 30.0); // From port of the old guide to port of the new.
        CHECK(std::abs(place.nm - 8.0) < 0.01 && place.deg == 270.0 && place.relative);
        const auto mixed = recount({3.0, 0.0, false}, {3.0, 180.0, true}, 90.0); // The new guide was west of the old one, this one north.
        CHECK(std::abs(mixed.nm - std::sqrt(18.0)) < 0.01 && mixed.deg == 45.0 && !mixed.relative);
        CHECK(recount({4.0, 90.0, true}, {4.0, 90.0, true}, 0.0).nm == game_follow::MIN_NM);
        const game_follow::Motion north{0.0, 0.0, 0.0, 0.0, 0.0};
        CHECK(game_follow::guide_limit_kts(20.0, 0.0, 0.1, north) == 20.0 && game_follow::guide_limit_kts(20.0, 0.0, -3.0, north) == 16.0);
        CHECK(game_follow::guide_limit_kts(20.0, 0.0, 3.0, north) == 20.0 && game_follow::guide_limit_kts(5.5, 0.0, -3.0, north) == 5.0);

        Simulation sim; miles::map = {};
        const std::filesystem::path root = HARPOON_SOURCE_DIR;
        CHECK(miles::load(sim, (root / "tests/scenarios/norwegian_sea_large.json").string().c_str(), root));
        std::erase_if(sim.entities, [](const Entity& e) { return e.side == Side::Red || (e.id != 1 && e.id != 2); });
        const auto at = [&](uint32_t id) -> Entity& { return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; }); };
        { // A third ship like the second.
            Entity third = at(2);
            third.id = 77; std::snprintf(third.name, sizeof(third.name), "Third");
            third.max_dp += 1000; third.dp = third.max_dp;
            sim.entities.push_back(third);
        }
        const auto run = [&](double seconds) { for (double t = 0.0; t < seconds; t += 0.5) sim.tick(0.5); };
        const auto put = [&](uint32_t id, double x, double y) { Entity& e = at(id); to_east(e.lon) = east(at(1).lon) + x; to_north(e.lat) = miles::north(at(1).lat) + y; e.heading_deg = 0.0; e.following.clear(); e.route.clear(); };
        const auto send = [&](CommandPacket cmd) { CHECK(sim.queue_command(Side::Blue, cmd)); sim.tick(0.5); };
        const auto station = [&](uint32_t id, float nm, float deg) {
            CommandPacket cmd{};
            cmd.controlled_id = id; cmd.set_follow = 1; cmd.follow_count = 1; cmd.follow[0] = 1; cmd.follow_nm = nm; cmd.station = Station::Relative; cmd.station_deg = deg;
            send(cmd);
        };
        const auto steer = [&](uint32_t id, float course, float speed, bool computer = false, bool runs = false) {
            CommandPacket cmd{};
            cmd.controlled_id = id; cmd.new_course = 1; cmd.target_heading_deg = course; cmd.target_speed_kts = speed;
            if (!computer) return send(cmd);
            cmd.by_computer = 1; cmd.evading_missile = runs;
            sim.queue_command(Side::Blue, cmd); sim.tick(0.5);
        };
        sim.sea_state = 0;
        const auto slow = [&](Entity& e, double knots) { e.base_max_speed_kts = e.max_speed_kts = knots; };
        put(1, 0.0, 0.0); put(2, 3.0, 0.0); put(77, -3.0, 0.0);
        slow(at(2), 14.0);
        steer(1, 0.0f, 25.0f); station(2, 3.0f, 90.0f); station(77, 3.0f, 270.0f);
        run(2400.0);
        CHECK(at(1).speed_kts > 12.5 && at(1).speed_kts < 14.6 && at(1).ordered_speed_kts == 25.0); // The order is kept.
        CHECK(std::hypot(east(at(2).lon) - east(at(1).lon) - 3.0, miles::north(at(2).lat) - miles::north(at(1).lat)) < 0.6);
        slow(at(2), 9.0); run(900.0); CHECK(at(1).speed_kts < 9.6); // Damaged: slower still.
        slow(at(2), 3.0); run(900.0); CHECK(at(1).speed_kts > 20.0); // Left behind.
        slow(at(2), 14.0); run(900.0); CHECK(at(1).speed_kts < 14.6);
        steer(1, 0.0f, 24.0f, true, true); run(600.0); CHECK(at(1).speed_kts > 20.0); // Runs for its life.
        steer(1, 0.0f, 25.0f); run(900.0); CHECK(at(1).speed_kts < 14.6);

        // The guide is lost while one escort is dodging: the strongest takes over course, speed and route.
        put(2, 3.0, 0.0); put(77, -3.0, 0.0); station(2, 3.0f, 90.0f); station(77, 3.0f, 270.0f);
        RoutePacket route{}; route.controlled_id = 1; route.count = 1;
        to_east(route.lon[0]) = static_cast<float>(east(at(1).lon)); to_north(route.lat[0]) = static_cast<float>(miles::north(at(1).lat) + 200.0);
        CHECK(sim.order_route(Side::Blue, route)); sim.tick(0.5);
        steer(2, 120.0f, 14.0f, true);
        CHECK(at(2).following.empty() && at(2).left_station);
        at(1).alive = false; sim.tick(0.5);
        CHECK(at(77).following.empty() && at(77).route.size() == 1 && at(77).ordered_speed_kts == 25.0);
        CommandPacket back{};
        back.controlled_id = 2; back.by_computer = 1; back.set_follow = 1; back.follow_count = 1; back.follow[0] = 1; back.follow_nm = 3.0f; back.station = Station::Relative; back.station_deg = 90.0f;
        sim.queue_command(Side::Blue, back); sim.tick(0.5);
        CHECK(at(2).following == std::vector<uint32_t>{77} && std::abs(at(2).follow_nm - 6.0) < 0.05 && at(2).station_deg == 90.0);
        run(3600.0);
        CHECK(std::abs(east(at(2).lon) - east(at(77).lon) - 6.0) < 0.7 && at(77).speed_kts < 14.6);
        at(77).alive = false; sim.tick(0.5); CHECK(at(2).following.empty() && at(2).route.size() == 1); // The last one goes on alone.
    }
    // GR-045: following others, and handing single units to the computer.
    {
        const auto still = game_follow::steer(miles::at(0.0, 0.0).lon, miles::at(0.0, 0.0).lat, 90.0, {miles::at(0.0, 5.0).lon, miles::at(0.0, 5.0).lat, 0.0, 0.0}, 2.0, 240.0, 30.0);
        CHECK(still.course_deg == 0.0 && still.speed_kts == 30.0); // Three miles to make up.
        const auto there = game_follow::steer(miles::at(0.0, 3.0).lon, miles::at(0.0, 3.0).lat, 90.0, {miles::at(0.0, 5.0).lon, miles::at(0.0, 5.0).lat, 12.0, 0.0}, 2.0, 240.0, 30.0);
        CHECK(there.course_deg == 90.0 && there.speed_kts == 12.0); // In place: the same course and speed.
        CHECK(game_follow::steer(miles::at(0.0, 3.0).lon, miles::at(0.0, 3.0).lat, 45.0, {miles::at(0.0, 5.0).lon, miles::at(0.0, 5.0).lat, 0.0, 0.0}, 2.0, 240.0, 30.0).speed_kts == 0.0);
        CHECK(game_follow::steer(miles::at(0.0, 0.0).lon, miles::at(0.0, 0.0).lat, 90.0, {miles::at(0.0, 9.0).lon, miles::at(0.0, 9.0).lat, 0.0, 6.0}, 2.0, 240.0, 30.0, 5.0).speed_kts == 11.0);

        Simulation sim; miles::map = {};
        const std::filesystem::path root = HARPOON_SOURCE_DIR;
        CHECK(miles::load(sim, (root / "tests/scenarios/norwegian_sea_large.json").string().c_str(), root));
        const auto at = [&](uint32_t id) -> Entity& { return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; }); };
        const auto apart = [&](uint32_t a, uint32_t b) { return geo::distance(at(a), at(b)); };
        const auto run = [&](double seconds) { for (double t = 0.0; t < seconds; t += 0.5) sim.tick(0.5); };
        const auto order = [&](uint32_t id, std::vector<uint64_t> whom, float nm) {
            CommandPacket cmd{};
            cmd.controlled_id = id; cmd.set_follow = 1; cmd.follow_nm = nm;
            for (const auto one : whom) cmd.follow[cmd.follow_count++] = one;
            CHECK(sim.queue_command(Side::Blue, cmd)); sim.tick(0.5);
        };
        const auto steer = [&](uint32_t id, float course) {
            CommandPacket cmd{};
            cmd.controlled_id = id; cmd.new_course = 1; cmd.target_heading_deg = course;
            cmd.target_speed_kts = static_cast<float>(at(id).ordered_speed_kts.value_or(at(id).speed_kts));
            CHECK(sim.queue_command(Side::Blue, cmd)); sim.tick(0.5);
        };
        std::erase_if(sim.entities, [](const Entity& e) { return e.side == Side::Red || (e.side == Side::Neutral && e.id >= 300); /* The merchants of GR-091 only cost time here. */ });
        CHECK(at(10).computer_commanded && !at(1).computer_commanded);

        // A ship closes in and then keeps the distance, also through a turn.
        order(2, {1}, 3.0f);
        CHECK(at(2).following == std::vector<uint32_t>{1});
        run(3000.0);
        CHECK(std::abs(apart(1, 2) - 3.0) < 0.3 && std::abs(at(2).speed_kts - at(1).speed_kts) < 1.5);
        steer(1, 90.0f); run(1500.0);
        CHECK(std::abs(apart(1, 2) - 3.0) < 0.5 && std::abs(std::remainder(at(2).heading_deg - 90.0, 360.0)) < 5.0);
        // Not in a circle, not itself, and not more than there are.
        order(1, {2}, 1.0f); CHECK(at(1).following.empty());
        order(1, {1}, 1.0f); CHECK(at(1).following.empty());
        order(1, {987654321987ull}, 1.0f); CHECK(at(1).following.empty());
        // The helicopter stays with the middle of both. That takes it back from the computer.
        at(10).flight.fuel_nm = at(10).flight.capacity_nm(); // GR-049: it would have to land meanwhile.
        order(10, {1, 2}, 1.0f);
        CHECK(!at(10).computer_commanded && at(10).following.size() == 2);
        run(3600.0);
        const double middle_x = (east(at(1).lon) + east(at(2).lon)) / 2.0, middle_y = (north(at(1).lat) + north(at(2).lat)) / 2.0;
        CHECK(std::abs(std::hypot(east(at(10).lon) - middle_x, north(at(10).lat) - middle_y) - 1.0) < 0.2);
        auto view = sim.build_snapshot(Side::Blue);
        for (size_t i = 0; i < view.track_count; ++i)
            if (view.tracks[i].id == 10) CHECK(view.tracks[i].follow_count == 2 && view.tracks[i].follow_nm == 1.0f && view.tracks[i].follow[1] == 2);
        // One of them is lost: it goes on with the other. A new course ends it.
        at(1).alive = false; sim.tick(0.5);
        CHECK(at(10).following == std::vector<uint32_t>{2} && at(2).following.empty());
        steer(10, 0.0f); CHECK(at(10).following.empty());
        order(10, {2}, 5.0f); CHECK(at(10).following.size() == 1);
        order(10, {}, 5.0f); CHECK(at(10).following.empty());

        // A contact is followed by what the side knows of it, and only through its handle.
        to_east(at(5).lon) = east(at(2).lon) + 8.0; to_north(at(5).lat) = north(at(2).lat); run(120.0);
        view = sim.build_snapshot(Side::Blue);
        uint64_t handle = 0;
        for (size_t i = 0; i < view.track_count; ++i)
            if (view.tracks[i].solution != ContactSolution::Exact && geo::distance(view.tracks[i], at(5)) < 1.0) handle = view.tracks[i].id;
        CHECK(handle != 0);
        order(2, {5}, 2.0f); CHECK(at(2).following.empty()); // Not by its true number.
        order(2, {handle}, 2.0f); CHECK(at(2).following == std::vector<uint32_t>{5});
        run(3000.0);
        CHECK(std::abs(apart(2, 5) - 2.0) < 0.6);
        CHECK(sim.blue_contacts.erase(5) == 1);
        to_east(at(5).lon) += 500.0; sim.tick(0.5);
        CHECK(at(2).following.empty());
    }
    {
        // The computer flies a player's helicopter, and only that.
        Simulation sim; miles::map = {};
        const std::filesystem::path root = HARPOON_SOURCE_DIR;
        CHECK(miles::load(sim, (root / "tests/scenarios/norwegian_sea_large.json").string().c_str(), root));
        miles::only_near(sim, 1);
        hold_fire(sim); // Nobody disturbs the ships.
        const auto at = [&](uint32_t id) -> Entity& { return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; }); };
        ComputerPlayers computer(true);
        std::array<int, 3> players{}; players[static_cast<size_t>(Side::Blue)] = players[static_cast<size_t>(Side::Red)] = 1;
        const auto run = [&](double seconds) { for (double t = 0.0; t < seconds; t += 0.5) { computer.update(sim, players); sim.tick(0.5); } };
        run(840.0);
        CHECK(!computer.commands(Side::Blue));
        CHECK(geo::distance(at(10), at(3)) < 20.0); // On its way to the Russian ships.
        CHECK(at(1).ordered_heading_deg.value_or(at(1).heading_deg) == 225.0 && at(1).speed_kts > 11.0); // The player's.
        // Switching a sensor does not take it back, a new course does.
        CommandPacket cmd{};
        cmd.controlled_id = 10; cmd.target_heading_deg = 0.0f; cmd.target_speed_kts = static_cast<float>(at(10).speed_kts);
        cmd.emcon_order = EmconModeOrder::Passive;
        sim.queue_command(Side::Blue, cmd); run(1.0);
        CHECK(at(10).computer_commanded && !at(10).radar_active);
        cmd.emcon_order = EmconModeOrder::Preserve; cmd.new_course = 1; cmd.target_heading_deg = 45.0f;
        sim.queue_command(Side::Blue, cmd); run(60.0);
        CHECK(!at(10).computer_commanded && at(10).heading_deg == 45.0);
        // And back to the computer.
        CommandPacket hand{};
        hand.controlled_id = 10; hand.computer_order = SwitchOrder::On; hand.target_heading_deg = 45.0f; hand.target_speed_kts = 90.0f;
        sim.queue_command(Side::Blue, hand); run(60.0);
        CHECK(at(10).computer_commanded && at(10).heading_deg != 45.0);
        CommandPacket theirs = hand; theirs.computer_order = SwitchOrder::Off;
        sim.queue_command(Side::Red, theirs); run(1.0);
        CHECK(at(10).computer_commanded); // Not theirs.
    }
    {
        // On every side: a computer's ship keeps company until doctrine wants something else of it.
        const std::filesystem::path root = HARPOON_SOURCE_DIR;
        const auto play = [&](const char* side, WeaponControlStatus surface, uint8_t look_on_hold, uint32_t hunter, uint32_t leader) {
            Simulation sim; miles::map = {};
            CHECK(miles::load(sim, (root / "tests/scenarios/norwegian_sea_large.json").string().c_str(), root));
            const auto at = [&](uint32_t id) -> Entity& { return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; }); };
            const Side own = std::string(side) == "BLUE" ? Side::Blue : Side::Red;
            std::erase_if(sim.entities, [&](const Entity& e) { return e.id != hunter && e.id != leader && e.id != 5; });
            Entity& ship = at(hunter); ship.following = {leader}; ship.follow_nm = 2.0; ship.computer_commanded = true;
            to_east(at(leader).lon) = 0.0; to_north(at(leader).lat) = 0.0; to_east(ship.lon) = 0.0; to_north(ship.lat) = -4.0;
            to_east(at(5).lon) = 200.0; to_north(at(5).lat) = 200.0;
            auto& orders = sim.side_strategy[own];
            orders.style.look_on_hold = look_on_hold;
            for (Entity* e : {&at(hunter)}) { e->doctrine[DoctrineField::WeaponsSurface] = static_cast<uint8_t>(surface); e->doctrine_own |= doctrine_bit(DoctrineField::WeaponsSurface); }
            ComputerPlayers computer(true);
            const std::array<int, 3> players{1, 1, 1};
            const auto run = [&](double seconds) { for (double t = 0.0; t < seconds; t += 0.5) { computer.update(sim, players); sim.tick(0.5); } };
            run(1500.0);
            CHECK(at(hunter).following.size() == 1 && std::abs(geo::distance(at(hunter), at(leader)) - 2.0) < 0.6);
            // A silent stranger that nobody can recognize yet, 12 nm away.
            to_east(at(5).lon) = east(at(hunter).lon) + 12.0; to_north(at(5).lat) = north(at(hunter).lat); at(5).speed_kts = 0.0; at(5).ordered_speed_kts = 0.0;
            for (auto& sensor : at(5).radars) sensor.active_emitting = false;
            bool left = false, came_back = false, known = false;
            for (int i = 0; i < 1000; ++i) {
                run(10.0);
                const auto& contacts = own == Side::Blue ? sim.blue_contacts : sim.red_contacts;
                const auto contact = contacts.find(5);
                known = known || (contact != contacts.end() && contact->second.platform_identified);
                left = left || at(hunter).following.empty();
                came_back = came_back || (left && !at(hunter).following.empty());
            }
            return std::array<bool, 3>{left, came_back, known};
        };
        const auto tight = play("RED", WeaponControlStatus::Tight, 1, 3, 4);
        const auto hold = play("BLUE", WeaponControlStatus::Hold, 1, 2, 1);
        const auto stays = play("BLUE", WeaponControlStatus::Hold, 0, 2, 1);
        CHECK(tight[0] && tight[1] && tight[2] && hold[0] && hold[1] && hold[2] && !stays[0]);
    }
    {
        Simulation sim; miles::map = {}; CHECK(miles::load(sim, scenario.c_str()));
        ComputerPlayers computer(true);
        const auto run = [&](const std::array<int, 3>& players, double seconds) {
            for (double t = 0.0; t < seconds; t += 0.5) { computer.update(sim, players); sim.tick(0.5); }
        };
        run(nobody, 60); CHECK(!computer.commands(Side::Red) && !computer.commands(Side::Blue));
        run(blue_player, 10); CHECK(!computer.commands(Side::Red));
        run(both_players, 60); CHECK(!computer.commands(Side::Red));
        const auto before = sim.build_snapshot(Side::Red);
        run(blue_player, 40); CHECK(computer.commands(Side::Red) && !computer.commands(Side::Blue));
        const auto during = sim.build_snapshot(Side::Red);
        // Doctrine sets the rules of engagement; the computer does not rewrite them.
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) CHECK(during.side_doctrine.value[i] == before.side_doctrine.value[i]);
        // A player who joins finds the rules of engagement as they were.
        run(both_players, 5); CHECK(!computer.commands(Side::Red));
        const auto after = sim.build_snapshot(Side::Red);
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) CHECK(after.side_doctrine.value[i] == before.side_doctrine.value[i]);
        for (size_t i = 0; i < after.track_count; ++i)
            for (size_t j = 0; j < before.track_count; ++j)
                if (after.tracks[i].solution == ContactSolution::Exact && before.tracks[j].id == after.tracks[i].id) CHECK(after.tracks[i].doctrine_own == before.tracks[j].doctrine_own);
        run(spectator, 30); CHECK(computer.commands(Side::Red) && computer.commands(Side::Blue));

        Simulation other; miles::map = {}; CHECK(miles::load(other, scenario.c_str()));
        ComputerPlayers off(false);
        for (int i = 0; i < 200; ++i) { off.update(other, blue_player); other.tick(0.5); }
        CHECK(!off.commands(Side::Red));
    }

    // A game against somebody who does nothing. It fires only at ships it has
    // positively identified as hostile, never harms neutral shipping, and every
    // order concerns its own units and contacts it holds.
    {
        Simulation sim; miles::map = {}; CHECK(miles::load(sim, scenario.c_str()));
        miles::only_near(sim, 1);
        ComputerCommander red;
        std::set<uint32_t> seen;
        int launches = 0;
        std::set<uint32_t> blamed;
        for (double t = 0.0; t < 2700.0; t += 0.5) {
            const auto view = sim.build_snapshot(Side::Red);
            for (const auto& order : red.think(view)) {
                bool mine = order.doctrine_scope == DoctrineScope::Side, held = order.target_contact_handle == 0;
                for (size_t i = 0; i < view.track_count; ++i) {
                    const auto& track = view.tracks[i];
                    if (track.solution == ContactSolution::Exact) mine |= track.id == order.controlled_id;
                    else held |= track.id == order.target_contact_handle;
                }
                for (const auto& plane : view.aircraft) mine |= order.air_order == AirOrder::Launch && plane.id == order.controlled_id; // GR-086.
                CHECK(mine && held);
                CHECK(!order.set_contact_affiliation); // Labels come from identification alone.
                CHECK(sim.queue_command(Side::Red, order));
            }
            sim.tick(0.5);
            for (const auto& e : sim.entities) {
                if (!e.is_missile || e.side != Side::Red || !seen.insert(e.id).second) continue;
                if (e.munition.kind == Munition::Sam) continue;
                const auto target = sim.red_contacts.find(e.target_id);
                if (target == sim.red_contacts.end()) continue; // Not locked on to anything yet.
                CHECK(target->second.affiliation == ContactAffiliation::Hostile);
                ++launches;
            }
            // A side can take a merchant for the one that fired at it (GR-028), but nobody fires at one that nobody took for an enemy.
            for (const auto* contacts : {&sim.blue_contacts, &sim.red_contacts}) for (const auto& [id, c] : *contacts) if (c.affiliation == ContactAffiliation::Hostile) blamed.insert(id);
            for (const auto& e : sim.entities) if (e.side == Side::Neutral && e.dp != e.max_dp) CHECK(blamed.contains(e.id));
        }
        CHECK(launches > 0 || seen.size() > 0);
    }

    // GR-034: time runs as fast as every player agrees to, and slows down when something happens.
    {
        GameClock clock;
        CHECK(clock.rate(blue_player) == 1);
        clock.request(Side::Blue, 10); clock.request(Side::Blue, 31); clock.request(Side::Blue, 0); CHECK(clock.rate(blue_player) == 10); // 30 is the limit.
        CHECK(GameClock::next(1, 1) == 5 && GameClock::next(30, 1) == 30 && GameClock::next(1, -1) == 1);
        CHECK(GameClock::next(10, 1) == 15 && GameClock::next(10, -1) == 5); // From a speed that is not offered.
        CHECK(clock.rate(both_players) == 1); // Red has not agreed.
        clock.request(Side::Red, 5); CHECK(clock.rate(both_players) == 5);
        CHECK(clock.rate({1, 1, 1}) == 5); // An observer has no say.
        CHECK(clock.rate(blue_player) == 10 && clock.rate(both_players) == 1); // Red left and came back.
        clock.request(Side::Neutral, 30); CHECK(clock.rate(spectator) == 30);

        GameClock solo;
        auto ship = own_ship(1, 0, 0);
        const auto known = contact(502, 5, 5, ContactAffiliation::Unknown);
        const auto look = [&](std::vector<TrackState> tracks) { solo.request(Side::Blue, 10); return solo.watch(Side::Blue, picture(1, std::move(tracks))); };
        CHECK(!look({ship, known})); // The picture at the start is not news.
        CHECK(!look({ship, known}) && solo.rate(blue_player) == 10);
        auto fresh = contact(503, 9, 9, ContactAffiliation::Unknown);
        CHECK(look({ship, known, fresh}) && solo.rate(blue_player) == 1);
        CHECK(!look({ship, known, fresh}) && solo.rate(blue_player) == 10); // The player may speed up again.
        fresh.inbound = InboundThreat::Inbound; CHECK(look({ship, known, fresh}) && !look({ship, known, fresh}));
        ship.route_count = 1; CHECK(!look({ship, known})); ship.route_count = 0; CHECK(!look({ship, known})); ship.routes_finished = 1; CHECK(look({ship, known}));
        ship.dp = 60; CHECK(look({ship, known}));
        CHECK(look({known})); // Lost.
    }

    // A route and following end each other, a stay at a waypoint included (GR-034, GR-045).
    {
        Simulation sim; miles::map = {}; CHECK(miles::load(sim, scenario.c_str()));
        Entity& ship = *std::find_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.id == 2; });
        CommandPacket follow{}; follow.controlled_id = 2; follow.set_follow = 1; follow.follow_nm = 3.0f; follow.follow_count = 1; follow.follow[0] = 1;
        const auto order = [&] { sim.queue_command(Side::Blue, follow); sim.tick(0.5); sim.tick(0.5); };
        order(); CHECK(ship.following.size() == 1);
        RoutePacket route; route.controlled_id = 2;
        game_route::insert(route, 0, ship.lon, ship.lat); miles::insert(route, 1, east(ship.lon), north(ship.lat) + 9);
        route.orders[0].set_speed = 1; route.orders[0].hold_min = 60; // Lies still.
        CHECK(sim.order_route(Side::Blue, route) && ship.following.empty()); sim.tick(0.5);
        CHECK(ship.route_hold_until_sec > 0.0 && *ship.ordered_speed_kts == 0.0);
        order(); CHECK(ship.route.empty() && ship.route_hold_until_sec < 0.0 && *ship.ordered_speed_kts > 5.0);
        // The computer may give a route without giving the unit back; a player's takes it back.
        ship.computer_commanded = true;
        CHECK(sim.order_route(Side::Blue, route, true) && ship.computer_commanded);
        CHECK(sim.order_route(Side::Blue, route) && !ship.computer_commanded);
    }

    // GR-034: routes.
    {
        Simulation sim; miles::map = {}; CHECK(miles::load(sim, scenario.c_str()));
        std::erase_if(sim.entities, [](const Entity& e) { return e.id > 2; });
        Entity& ship = *std::find_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.side == Side::Blue && e.handles_as_ship() && !e.is_submarine; });
        ship.heading_deg = 0.0; ship.speed_kts = 20.0;
        const double x = east(ship.lon), y = north(ship.lat);
        RoutePacket route; route.controlled_id = ship.id; route.count = 3;
        const double px[]{x, x + 3, x + 3}, py[]{y + 3, y + 3, y};
        for (int i = 0; i < 3; ++i) { to_east(route.lon[i]) = static_cast<float>(px[i]); to_north(route.lat[i]) = static_cast<float>(py[i]); }
        CHECK(!sim.order_route(Side::Red, route)); // Not theirs.
        CHECK(sim.order_route(Side::Blue, route) && ship.route.size() == 3);
        double nearest[]{99, 99, 99}; double seconds = 0.0;
        while (!ship.route.empty() && seconds < 4000) {
            sim.tick(0.5); seconds += 0.5;
            for (int i = 0; i < 3; ++i) nearest[i] = std::min(nearest[i], std::hypot(east(ship.lon) - px[i], north(ship.lat) - py[i]));
            if (seconds == 60.0) { // A speed or firing order with an old course leaves the route alone.
                CommandPacket order{}; order.controlled_id = ship.id; order.target_heading_deg = 270.0f; order.target_speed_kts = 20.0f;
                sim.queue_command(Side::Blue, order);
            }
        }
        for (const double miss : nearest) CHECK(miss < 0.3);
        CHECK(seconds > 1400 && seconds < 1900); // Nine miles at 20 knots, less the corners.
        CHECK(sim.order_route(Side::Blue, route));
        CommandPacket turn{}; turn.controlled_id = ship.id; turn.target_heading_deg = 270.0f; turn.target_speed_kts = 20.0f; turn.new_course = 1;
        sim.queue_command(Side::Blue, turn); sim.tick(0.5);
        CHECK(ship.route.empty() && ship.ordered_heading_deg == 270.0);
        route.append = 1; route.count = MAX_ROUTE_POINTS; CHECK(sim.order_route(Side::Blue, route) && !sim.order_route(Side::Blue, route)); // Full.
        route.append = 0; route.count = 1; to_east(route.lon[0]) = std::numeric_limits<float>::infinity(); CHECK(!sim.order_route(Side::Blue, route) && ship.route.size() == MAX_ROUTE_POINTS);
        // A point beside the ship does not make it circle for ever.
        route.count = 1; to_east(route.lon[0]) = static_cast<float>(east(ship.lon) + 0.3); to_north(route.lat[0]) = static_cast<float>(north(ship.lat));
        ship.heading_deg = 0.0; CHECK(sim.order_route(Side::Blue, route));
        for (int i = 0; i < 1200 && !ship.route.empty(); ++i) sim.tick(0.5);
        CHECK(ship.route.empty());
    }

    // GR-034: orders at the points of a route.
    {
        Simulation sim; miles::map = {}; CHECK(miles::load(sim, scenario.c_str()));
        Entity& ship = *std::find_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.side == Side::Blue && e.handles_as_ship() && !e.is_submarine; });
        for (auto& e : sim.entities) if (e.id != ship.id) e.alive = false; // Nobody to fight.
        ship.heading_deg = 0.0; ship.speed_kts = 20.0; ship.ordered_speed_kts = 20.0;
        const double x = east(ship.lon), y = north(ship.lat);
        const auto run = [&](double seconds, auto&& until) { for (double t = 0; t < seconds; t += 0.5) { if (until()) return true; sim.tick(0.5); } return until(); };
        const auto shown = [&] { const auto s = sim.build_snapshot(Side::Blue); for (size_t i = 0; i < s.track_count; ++i) if (s.tracks[i].id == ship.id) return s.tracks[i]; return TrackState{}; };
        const auto put = [](RoutePacket& r, double px, double py) { miles::insert(r, r.count, px, py); };
        RoutePacket plan; plan.controlled_id = ship.id;
        put(plan, x, y + 3); put(plan, x, y + 6); put(plan, x, y + 9);
        plan.orders[0].set_speed = 1; plan.orders[0].speed_kts = 10.0f; plan.orders[0].radar = EmconModeOrder::Passive;
        plan.orders[1].radar = EmconModeOrder::Active; plan.orders[1].set_speed = 1; plan.orders[1].hold_min = 20; // Stop and look.
        CHECK(sim.order_route(Side::Blue, plan));
        CommandPacket on{}; on.controlled_id = ship.id; on.target_speed_kts = 20.0f; on.emcon_order = EmconModeOrder::Active;
        sim.queue_command(Side::Blue, on); sim.tick(0.5);
        CHECK(ship.radar_active && *ship.ordered_speed_kts == 20.0 && ship.route.size() == 3);
        CHECK(run(1200, [&] { return ship.route.size() == 2; }));
        CHECK(!ship.radar_active && *ship.ordered_speed_kts == 10.0); // Not before it got there.
        for (const auto& radar : ship.radars) CHECK(!radar.active_emitting);
        CHECK(run(2400, [&] { return ship.route_hold_until_sec >= 0.0; }));
        CHECK(ship.radar_active && *ship.ordered_speed_kts == 0.0 && ship.route.size() == 2 && shown().route_hold_min > 19.0f);
        const double since = sim.sim_time;
        // A change further along leaves the stay alone; so does speed for another unit.
        auto change = game_route::from_track(shown()); change.edit = 1; to_east(change.lon[1]) += 1.0f;
        CHECK(sim.order_route(Side::Blue, change) && ship.route_hold_until_sec >= 0.0 && *ship.ordered_speed_kts == 0.0);
        CHECK(run(1300, [&] { return ship.route.size() == 1; }));
        CHECK(std::abs(sim.sim_time - since - 1200.0) < 2.0 && *ship.ordered_speed_kts == 10.0); // Under way again.
        CHECK(run(3000, [&] { return ship.route.empty(); }) && ship.routes_finished == 1 && ship.route_passed == 3);

        // Taking away the point it lies at sends it on as well.
        RoutePacket wait; wait.controlled_id = ship.id;
        put(wait, east(ship.lon), north(ship.lat)); put(wait, east(ship.lon), north(ship.lat) + 5);
        wait.orders[0].set_speed = 1; wait.orders[0].hold_min = 60;
        CHECK(sim.order_route(Side::Blue, wait)); sim.tick(0.5);
        CHECK(*ship.ordered_speed_kts == 0.0);
        auto on_way = game_route::from_track(shown()); on_way.edit = 1; game_route::erase(on_way, 0);
        CHECK(sim.order_route(Side::Blue, on_way) && *ship.ordered_speed_kts == 10.0 && ship.route.size() == 1);
        // A new course ends a stay for good: a later route does not change the speed.
        CHECK(sim.order_route(Side::Blue, wait)); sim.tick(0.5);
        CommandPacket turn{}; turn.controlled_id = ship.id; turn.target_heading_deg = 90.0f; turn.new_course = 1;
        sim.queue_command(Side::Blue, turn); sim.tick(0.5); sim.tick(0.5);
        CHECK(ship.route.empty() && shown().route_hold_min == 0.0f);
        CHECK(sim.order_route(Side::Blue, on_way) && *ship.ordered_speed_kts == 0.0);

        // Holding with way on circles the point.
        ship.speed_kts = 15.0; ship.ordered_speed_kts = 15.0;
        RoutePacket station; station.controlled_id = ship.id;
        const double cx = east(ship.lon), cy = north(ship.lat) + 3;
        put(station, cx, cy); station.orders[0].hold_min = 120;
        CHECK(sim.order_route(Side::Blue, station) && run(1500, [&] { return ship.route_hold_until_sec >= 0.0; }));
        double farthest = 0.0, sailed = 0.0;
        for (int i = 0; i < 7000; ++i) { sim.tick(1.0); farthest = std::max(farthest, std::hypot(east(ship.lon) - cx, north(ship.lat) - cy)); sailed += ship.speed_kts / 3600.0; }
        CHECK(farthest < 3.0 && sailed > 25.0 && ship.route.size() == 1);

        // A repeated route goes round, orders and all. An edit based on an older picture
        // does not send the unit back to a point it has just passed.
        RoutePacket patrol; patrol.controlled_id = ship.id; patrol.loop = 1;
        put(patrol, cx, cy + 5); put(patrol, cx + 5, cy + 5); put(patrol, cx + 5, cy);
        CHECK(sim.order_route(Side::Blue, patrol));
        const auto old_picture = game_route::from_track(shown());
        CHECK(run(4000, [&] { return static_cast<uint8_t>(ship.route_passed - old_picture.based_on) == 1; }));
        auto edited = old_picture; edited.edit = 1; edited.orders[2].hold_min = 1;
        CHECK(sim.order_route(Side::Blue, edited) && ship.route_loop && ship.route.size() == 3);
        CHECK(east(ship.route[0].lon) == east(edited.lon[1]) && ship.route[1].orders.hold_min == 1 && north(ship.route[2].lat) == north(edited.lat[0]));
        const uint8_t finished = ship.routes_finished, passed = ship.route_passed;
        CHECK(run(20000, [&] { return static_cast<uint8_t>(ship.route_passed - passed) == 7; }) && ship.routes_finished == finished);

        // Refused: too small to repeat, or orders out of range.
        RoutePacket bad; bad.controlled_id = ship.id; bad.loop = 1; put(bad, cx, cy); put(bad, cx + 0.5, cy);
        CHECK(!sim.order_route(Side::Blue, bad));
        bad.loop = 0; bad.orders[0].speed_kts = std::numeric_limits<float>::quiet_NaN(); CHECK(!sim.order_route(Side::Blue, bad));
        bad.orders[0] = {}; bad.orders[0].speed_kts = -5.0f; CHECK(!sim.order_route(Side::Blue, bad));
        bad.orders[0] = {}; bad.orders[0].radar = static_cast<EmconModeOrder>(5); CHECK(!sim.order_route(Side::Blue, bad));
        bad.orders[0] = {}; bad.orders[0].hold_min = 2000; CHECK(!sim.order_route(Side::Blue, bad));
        CHECK(ship.route.size() == 3);

        // The bridge gives speed orders, so without it only the sensors obey.
        RoutePacket dark; dark.controlled_id = ship.id; put(dark, east(ship.lon), north(ship.lat)); put(dark, east(ship.lon), north(ship.lat) + 9);
        dark.orders[0].set_speed = 1; dark.orders[0].speed_kts = 5.0f; dark.orders[0].radar = EmconModeOrder::Passive;
        CHECK(sim.order_route(Side::Blue, dark));
        const double kept = *ship.ordered_speed_kts;
        ship.damage.bridge_out = true; ship.damage.bridge_out_until_sec = 1e9; sim.tick(0.5);
        CHECK(ship.route.size() == 1 && *ship.ordered_speed_kts == kept && !ship.radar_active);
    }
    // A submarine changes depth and uses its sonar at a point.
    {
        Simulation sim; miles::map = {}; CHECK(miles::load(sim, (std::string(HARPOON_SOURCE_DIR) + "/tests/scenarios/kilo_patrol.json").c_str()));
        Entity& boat = *std::find_if(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.is_submarine; });
        for (auto& e : sim.entities) if (e.id != boat.id) e.alive = false;
        boat.speed_kts = 5.0; boat.ordered_speed_kts = 5.0;
        RoutePacket plan; plan.controlled_id = boat.id;
        game_route::insert(plan, 0, boat.lon, boat.lat); miles::insert(plan, 1, east(boat.lon), north(boat.lat) + 9);
        plan.orders[0].set_elevation = 1; plan.orders[0].elevation_m = -120.0f; plan.orders[0].sonar = EmconModeOrder::Active;
        CHECK(sim.order_route(boat.side, plan)); sim.tick(0.5);
        CHECK(boat.route.size() == 1 && boat.vertical.ordered_elevation_m && *boat.vertical.ordered_elevation_m == -120.0);
        bool active = false;
        for (const auto& sonar : boat.sonars) { active = active || sonar.active_emitting; CHECK(sonar.active_capable || !sonar.active_emitting); }
        CHECK(active && !boat.radar_active);
    }

    // Holds fire while somebody else is near the target, or nobody is identified.
    {
        const auto hostile = [](float x) { return contact(501, x, 30, ContactAffiliation::Hostile); };
        ComputerCommander c;
        auto ship = own_ship(1, 0, 0);
        CHECK(!releases_fire(c.think(picture(10, {ship, contact(501, 0, 30, ContactAffiliation::Unknown)})), 1));
        CHECK(!releases_fire(c.think(picture(20, {ship, hostile(0), contact(502, 2, 31, ContactAffiliation::Neutral)})), 1));
        CHECK(!releases_fire(c.think(picture(30, {ship, hostile(0), contact(502, 2, 31, ContactAffiliation::Unknown)})), 1));
        CHECK(!releases_fire(c.think(picture(40, {ship, hostile(0), own_ship(2, 2, 29)})), 1));
        CHECK(releases_fire(c.think(picture(50, {ship, hostile(0), contact(502, 25, 0, ContactAffiliation::Neutral)})), 1));
        // Shielded target, but another one is clear: an ordinary fire order at that one.
        ComputerCommander d;
        const auto orders = d.think(picture(10, {ship, hostile(0), contact(502, 1, 31, ContactAffiliation::Neutral), contact(503, 40, 0, ContactAffiliation::Hostile)}));
        int rounds = 0;
        for (const auto& o : orders) if (o.fire_missile) { CHECK(o.target_contact_handle == 503); ++rounds; }
        CHECK(rounds == Doctrine{}[DoctrineField::RoundsSurface]);
    }

    // On Hold it neither fires nor lifts the hold, however good the shot.
    {
        ComputerCommander c;
        auto view = picture(10, {own_ship(1, 0, 0), contact(501, 0, 30, ContactAffiliation::Hostile)});
        view.side_doctrine.set_weapon_control(WeaponControlStatus::Hold); view.tracks[0].doctrine = view.side_doctrine;
        for (const auto& o : c.think(view)) CHECK(!o.fire_missile && !o.doctrine_set && !o.doctrine_reset && o.fire_hold == SwitchOrder::Preserve);
    }

    // GR-017: low and slow for the torpedo, and not before the last miles.
    {
        const auto ordered = [](float away) {
            ComputerCommander c;
            auto plane = own_ship(1, 0, 0); plane.is_aircraft = 1; plane.speed_kts = plane.ordered_speed_kts = plane.cruise_kts = 206; plane.military_kts = 350; plane.minimum_kts = 133;
            plane.heading_deg = plane.ordered_heading_deg = 0; plane.elevation_controllable = 1; plane.ordered_elevation_m = 1000;
            plane.fuel_pct = 80; plane.max_elevation_m = 9000; plane.weapons[0].weapon_type = 4;
            auto boat = contact(601, away, 0, ContactAffiliation::Hostile); boat.platform_domain = PlatformDomain::Subsurface;
            for (const auto& o : c.think(picture(10, {plane, boat}))) if (o.controlled_id == 1 && o.new_course) return std::pair<float, float>{o.target_speed_kts, o.target_elevation_m};
            return std::pair{-1.0f, -1.0f};
        };
        const auto near = ordered(3), far = ordered(20);
        CHECK(near.first == 175.0f && near.second == 60.0f);
        CHECK(far.first != -1.0f && far.first != 175.0f && far.second != 60.0f);
    }

    // GR-017: a submarine closes at 12 kt, but at 9.5 once its missiles reach the target, or it could not fire them.
    {
        const auto ordered = [](float missile_nm) {
            ComputerCommander c;
            auto boat = own_ship(1, 0, 0); boat.is_submarine = 1; boat.heading_deg = boat.ordered_heading_deg = 0; boat.speed_kts = boat.ordered_speed_kts = 5;
            boat.weapons[0].range_nm = missile_nm; boat.weapons[0].reach_nm = 0; boat.weapons[0].limit = WeaponLimit::LaunchSpeed;
            boat.weapons[1] = boat.weapons[0]; boat.weapons[1].weapon_id = 1; boat.weapons[1].weapon_type = 4;
            boat.weapons[1].range_nm = boat.weapons[1].reach_nm = 10; boat.weapons[1].limit = WeaponLimit::None; boat.weapon_count = 2;
            for (const auto& o : c.think(picture(10, {boat, contact(601, 50, 0, ContactAffiliation::Hostile)}))) if (o.controlled_id == 1 && o.new_course) return o.target_speed_kts;
            return -1.0f;
        };
        CHECK(ordered(60) == 9.5f);
        CHECK(ordered(30) == 12.0f);
    }

    // Turns away from a torpedo, and withdraws when badly damaged.
    {
        ComputerCommander c;
        auto torpedo = contact(601, 0, 4, ContactAffiliation::Unknown);
        torpedo.platform_domain = PlatformDomain::Subsurface; torpedo.heading_deg = 180; torpedo.speed_kts = 45;
        std::snprintf(torpedo.label, sizeof(torpedo.label), "Mk48 Mod 7"); torpedo.known_torpedo = 1; // Identified by name: still a torpedo.
        CHECK(std::abs(course_of(c.think(picture(10, {own_ship(1, 0, 0), torpedo})), 1) - 180.0) < 1.0);
        ComputerCommander d;
        auto hurt = own_ship(1, 0, 0); hurt.dp = 20;
        CHECK(std::abs(course_of(d.think(picture(10, {hurt, contact(501, 20, 0, ContactAffiliation::Hostile)})), 1) - 270.0) < 1.0);
    }
    // A player's ship saves itself in the same way, goes back to its course, and
    // obeys the player who steers it meanwhile.
    {
        auto torpedo = contact(601, 0, 4, ContactAffiliation::Unknown);
        torpedo.platform_domain = PlatformDomain::Subsurface; torpedo.heading_deg = 180; torpedo.speed_kts = 45;
        std::snprintf(torpedo.label, sizeof(torpedo.label), "Mk48 Mod 7"); torpedo.known_torpedo = 1; // Identified by name: still a torpedo.
        auto ship = own_ship(1, 0, 0);
        ComputerCommander quiet;
        CHECK(quiet.protect(picture(10, {ship, contact(501, 0, 30, ContactAffiliation::Hostile)})).empty()); // Nothing to fear yet.
        ComputerCommander c;
        CHECK(std::abs(course_of(c.protect(picture(10, {ship, torpedo})), 1) - 180.0) < 1.0);
        CHECK(!c.take_notices().empty());
        auto turning = ship; turning.ordered_heading_deg = 180; turning.ordered_speed_kts = 29; turning.heading_deg = 100;
        CHECK(c.protect(picture(20, {turning, torpedo})).empty()); // Still coming round: nobody took the helm.
        auto turned = turning; turned.heading_deg = 180; turned.speed_kts = 29;
        CHECK(std::abs(course_of(c.protect(picture(300, {turned})), 1) - 90.0) < 1.0); // Over: back to 090.
        ComputerCommander d;
        d.protect(picture(10, {ship, torpedo}));
        auto steered = ship; steered.ordered_heading_deg = 45;
        CHECK(d.protect(picture(20, {steered, torpedo})).empty());
        // A route is taken up again, and a new one counts as steering.
        auto routed = ship; routed.route_count = 1; to_east(routed.route_lon[0]) = 40; to_north(routed.route_lat[0]) = 5;
        ComputerCommander r;
        CHECK(std::abs(course_of(r.protect(picture(10, {routed, torpedo})), 1) - 180.0) < 1.0);
        CHECK(r.take_routes().empty());
        auto away = ship; away.ordered_heading_deg = away.heading_deg = 180;
        for (const auto& o : r.protect(picture(300, {away}))) CHECK(!o.new_course);
        const auto routes = r.take_routes();
        CHECK(routes.size() == 1 && routes[0].count == 1 && std::abs(east(routes[0].lon[0]) - 40) < 1e-3 && routes[0].controlled_id == 1);
        ComputerCommander n;
        n.protect(picture(10, {ship, torpedo}));
        // Its orders and the repeat come back with it. One that lay still at a
        // waypoint gets its speed back, or it would never return there.
        ComputerCommander w; auto waiting = routed; waiting.ordered_speed_kts = waiting.speed_kts = 12;
        waiting.route_loop = 1; waiting.route_orders[0].hold_min = 30; waiting.route_orders[0].set_speed = 1;
        CHECK(w.protect(picture(0, {waiting})).empty());
        waiting.ordered_speed_kts = waiting.speed_kts = 0; waiting.route_hold_min = 25;
        CHECK(!w.protect(picture(10, {waiting, torpedo})).empty());
        auto fled = away; fled.route_count = 0;
        w.take_routes();
        std::vector<CommandPacket> back;
        double when = 20; for (; when < 3000 && back.empty() ; when += 10) { auto o = w.protect(picture(when, {fled})); if (auto r2 = w.take_routes(); !r2.empty()) { CHECK(r2[0].loop == 1 && r2[0].orders[0].hold_min == 30); back = o; } }
        CHECK(!back.empty() && back.back().target_speed_kts == 12.0f);
        auto rerouted = away; rerouted.route_count = 1;
        CHECK(n.protect(picture(20, {rerouted, torpedo})).empty());
        ComputerCommander e;
        ship.doctrine[DoctrineField::Evade] = 0; ship.doctrine_own = doctrine_bit(DoctrineField::Evade);
        CHECK(e.protect(picture(10, {ship, torpedo})).empty());
    }

    // GR-048: aircraft throw off missiles and then keep away; submarines slip off when crippled.
    {
        auto helicopter = own_ship(1, 0, 0); helicopter.is_aircraft = 1; helicopter.ordered_heading_deg = helicopter.heading_deg = 0; helicopter.speed_kts = helicopter.ordered_speed_kts = 100;
        auto missile = contact(700, 0, 10, ContactAffiliation::Hostile); missile.platform_domain = PlatformDomain::Air; missile.speed_kts = 1600; missile.heading_deg = 180;
        const auto enemy = contact(501, 0, 20, ContactAffiliation::Hostile);
        const auto evading = [](const std::vector<CommandPacket>& orders) { return std::any_of(orders.begin(), orders.end(), [](const auto& o) { return o.evading_missile == 1; }); };
        ComputerCommander c;
        auto orders = c.protect(picture(10, {helicopter, missile, enemy}));
        CHECK(evading(orders) && std::abs(std::abs(std::remainder(course_of(orders, 1), 360.0)) - 90.0) < 1.0);
        auto turned = helicopter; turned.ordered_heading_deg = turned.heading_deg = static_cast<float>(course_of(orders, 1));
        orders = c.protect(picture(15, {turned, missile, enemy}));
        CHECK(evading(orders)); for (const auto& o : orders) CHECK(!o.new_course); // Goes on as long as the missile does.
        orders = c.protect(picture(40, {turned, enemy}));
        CHECK(!evading(orders) && std::abs(course_of(orders, 1) - 180.0) < 1.0); // Then away from the enemy.
        auto warned = helicopter; warned.missile_warning = 1; warned.missile_warning_deg = 90; // Only the radar, no contact.
        ComputerCommander w; orders = w.protect(picture(10, {warned}));
        CHECK(evading(orders) && std::abs(std::remainder(course_of(orders, 1), 180.0)) < 1.0);
        auto far_off = missile; to_north(far_off.lat) = 25;
        ComputerCommander d; CHECK(d.protect(picture(10, {helicopter, far_off})).empty());
        auto told = helicopter; told.doctrine[DoctrineField::Evade] = 0; told.doctrine_own = doctrine_bit(DoctrineField::Evade);
        ComputerCommander e; CHECK(e.protect(picture(10, {told, missile, enemy})).empty());

        auto boat = own_ship(2, 0, 0); boat.is_submarine = 1; boat.dp = 30; boat.speed_kts = boat.ordered_speed_kts = 5; boat.heading_deg = boat.ordered_heading_deg = 0;
        ComputerCommander f; orders = f.protect(picture(10, {boat, enemy}));
        CHECK(std::abs(course_of(orders, 2) - 180.0) < 1.0 && orders.front().target_speed_kts == 10.0f); // Quietly.
        boat.doctrine[DoctrineField::WithdrawBelow] = 0; boat.doctrine_own = doctrine_bit(DoctrineField::WithdrawBelow);
        ComputerCommander g; CHECK(g.protect(picture(10, {boat, enemy})).empty());
        // The two settings are separate: a crippled ship told not to evade still withdraws.
        auto ship = own_ship(3, 0, 0); ship.dp = 30; ship.doctrine[DoctrineField::Evade] = 0; ship.doctrine_own = doctrine_bit(DoctrineField::Evade);
        ComputerCommander h; CHECK(!h.protect(picture(10, {ship, enemy})).empty());
    }

    // GR-029: a player who holds fire still sees their ships shoot back when the
    // computer attacks, and only then. Switched off, Hold means Hold.
    for (const bool return_fire : {true, false}) {
        Simulation sim; miles::map = {}; CHECK(miles::load(sim, scenario.c_str()));
        miles::only_near(sim, 1);
        hold_fire(sim);
        for (auto& e : sim.entities) if (e.side == Side::Blue) { e.doctrine[DoctrineField::ReturnFire] = return_fire; e.doctrine_own |= doctrine_bit(DoctrineField::ReturnFire); }
        ComputerPlayers computer(true);
        double red_fired = -1.0, blue_answered = -1.0, blue_sam = -1.0;
        std::set<uint32_t> seen;
        std::set<uint32_t> blamed;
        for (double t = 0.0; t < 4800.0; t += 0.5) { // Long enough for distant targets to settle (GR-083).
            computer.update(sim, blue_player);
            sim.tick(0.5);
            for (const auto& e : sim.entities) {
                if (!e.is_missile || !seen.insert(e.id).second) continue;
                if (e.missile_launcher_id == 40) continue; // Iowa: her mission is on Tight, not on Hold.
                if (e.side == Side::Red && red_fired < 0.0) red_fired = sim.sim_time;
                if (e.side == Side::Blue) (e.munition.kind == Munition::Sam ? blue_sam : blue_answered) = sim.sim_time;
                if (e.side == Side::Blue) CHECK(red_fired >= 0.0); // Never opens fire by itself.
            }
            // A side can take a merchant for the one that fired at it (GR-028), but nobody fires at one that nobody took for an enemy.
            for (const auto* contacts : {&sim.blue_contacts, &sim.red_contacts}) for (const auto& [id, c] : *contacts) if (c.affiliation == ContactAffiliation::Hostile) blamed.insert(id);
            for (const auto& e : sim.entities) if (e.side == Side::Neutral && e.dp != e.max_dp) CHECK(blamed.contains(e.id));
        }
        CHECK(red_fired >= 0.0);
        CHECK(blue_sam >= 0.0);
        CHECK((blue_answered >= 0.0) == return_fire);
    }

    // GR-028: a neutral that attacks one side becomes hostile to that side alone,
    // even when it had been identified as neutral. It is not forgotten.
    {
        nlohmann::json root;
        { std::ifstream in(scenario); in >> root; }
        nlohmann::json armed;
        for (const auto& unit : root["units"]) if (unit["unit_id"] == 1) armed = unit;
        armed["unit_id"] = 50; armed["name"] = "Neutral Frigate"; armed["side"] = "NEUTRAL";
        armed["position"] = {{"x_nm", 22.0}, {"y_nm", 24.0}};
        root["units"].push_back(armed);
        const auto path = std::filesystem::temp_directory_path() / "harpoon_test_neutral.json";
        { std::ofstream out(path); out << root; }
        Simulation sim; miles::map = {}; CHECK(miles::load(sim, path.string().c_str(), HARPOON_SOURCE_DIR));
        miles::only_near(sim, 1);
        hold_fire(sim);
        std::filesystem::remove(path);
        const auto label = [](const std::map<uint32_t, SideContact>& contacts, uint32_t id) {
            const auto found = contacts.find(id);
            return found == contacts.end() ? ContactAffiliation::Unknown : found->second.affiliation;
        };
        const auto run_until = [&](double limit, auto&& done) {
            while (sim.sim_time < limit && !done()) sim.tick(0.1);
            return done();
        };
        CHECK(run_until(1200, [&] { return label(sim.blue_contacts, 50) == ContactAffiliation::Neutral; }));
        CHECK(run_until(1500, [&] {
            const auto held = sim.neutral_contacts.find(1);
            return held != sim.neutral_contacts.end() && is_positional(held->second.kind) &&
                held->second.fcs_quality >= FireControlQuality::Positional;
        }));
        for (const auto& e : sim.entities) CHECK(!(e.is_missile && e.side == Side::Blue)); // Peace until now.
        const auto entity = [&](uint32_t id) {
            return *std::find_if(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.id == id; });
        };
        const Entity frigate = entity(50);
        // With radars on BLUE plots the missiles at once. A rough passive fix may
        // leave open who fired.
        for (const uint32_t id : {1u, 2u}) {
            CommandPacket radar{};
            radar.controlled_id = id; radar.emcon_order = EmconModeOrder::Active;
            radar.target_heading_deg = static_cast<float>(entity(id).heading_deg); radar.target_speed_kts = static_cast<float>(entity(id).speed_kts);
            CHECK(sim.queue_command(Side::Blue, radar));
        }
        for (int i = 0; i < 300; ++i) sim.tick(0.1);
        CommandPacket shot{};
        shot.controlled_id = 50; shot.fire_missile = 1; shot.weapon_slot = 0;
        shot.target_heading_deg = static_cast<float>(frigate.heading_deg); shot.target_speed_kts = static_cast<float>(frigate.speed_kts);
        shot.target_contact_handle = sim.neutral_contacts.at(1).public_handle;
        for (int i = 0; i < 4; ++i) CHECK(sim.queue_command(Side::Neutral, shot));
        CHECK(run_until(sim.sim_time + 120, [&] { return label(sim.blue_contacts, 50) == ContactAffiliation::Hostile; }));
        CHECK(label(sim.red_contacts, 50) != ContactAffiliation::Hostile); // RED has no quarrel with it.
        for (const uint32_t merchant : {5u, 6u}) CHECK(label(sim.blue_contacts, merchant) != ContactAffiliation::Hostile);

        // A lost and regained contact is still the ship that attacked.
        sim.blue_contacts.erase(50);
        CHECK(run_until(sim.sim_time + 1200, [&] { return label(sim.blue_contacts, 50) == ContactAffiliation::Hostile; }));
        // Unless the player decides otherwise.
        CommandPacket forgive{};
        forgive.controlled_id = 1; forgive.set_contact_affiliation = 1; forgive.contact_affiliation = ContactAffiliation::Neutral;
        forgive.target_heading_deg = static_cast<float>(entity(1).heading_deg);
        forgive.target_contact_handle = sim.blue_contacts.at(50).public_handle;
        CHECK(sim.queue_command(Side::Blue, forgive));
        sim.tick(0.1);
        CHECK(label(sim.blue_contacts, 50) == ContactAffiliation::Neutral && !sim.attackers[Side::Blue].count(50));
    }

    std::puts("test_computer passed");
    return 0;
}
