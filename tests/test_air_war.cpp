// GR-125, GR-126: the computer attacks bases, and only by what its side has sent and seen; escorts, patrols and tankers.
#include "miles.hpp"
#include "computer_players.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <set>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
using air_war::Bases;
const std::filesystem::path root = HARPOON_SOURCE_DIR;
constexpr int KEFLAVIK = 999000105, KINLOSS = 999000107, INTRUDER = 999000125, IOWA = 1169, BUYAN = 999000255, VICTOR = 240;
constexpr uint64_t BASE = 0x100000009ULL, OTHER_BASE = 0x10000000AULL;

// ---- The commander alone, with pictures made by hand ----

TrackState own(uint32_t id, double x, double y) {
    TrackState t{};
    t.id = id; t.solution = ContactSolution::Exact; t.affiliation = ContactAffiliation::Friendly;
    to_east(t.lon) = x; to_north(t.lat) = y; t.speed_kts = t.ordered_speed_kts = 15; t.dp = t.max_dp = 100;
    return t;
}
TrackState base(uint64_t handle, double x, double y, ContactAffiliation label = ContactAffiliation::Hostile) {
    TrackState t{};
    t.id = handle; t.solution = ContactSolution::PassiveFix; t.fcs_quality = FireControlQuality::Positional; t.affiliation = label;
    t.platform_domain = PlatformDomain::Land; t.classified = t.platform_identified = 1;
    to_east(t.lon) = x; to_north(t.lat) = y;
    return t;
}
WeaponState weapon(uint8_t id, uint8_t type, float reach, uint32_t ammo, uint8_t land) {
    WeaponState w{};
    w.weapon_id = id; w.weapon_type = type; w.ammo = w.max_ammo = ammo; w.ready = 1; w.range_nm = w.reach_nm = reach; w.speed_kts = 475; w.land = land; w.arc = 0x0FFF;
    return w;
}
TrackState cruiser(uint32_t id, double x, uint8_t land = LAND_CAN | LAND_ONLY) { auto t = own(id, x, 0); t.weapons[0] = weapon(0, 1, 675, 32, land); t.weapon_count = 1; return t; }
AircraftAboard plane(uint32_t id, uint8_t bombs, uint8_t guided = 0, float land_nm = 0.0f) {
    AircraftAboard a{}; a.id = id; a.host_id = 10; a.status = 4; a.armed = a.host_ready = 1; a.radius_nm = 500; a.bombs = bombs; a.guided_bombs = guided; a.land_nm = land_nm; return a;
}
SnapshotPacket picture(double now, std::vector<TrackState> tracks, std::vector<AircraftAboard> aircraft = {}, Bases rule = Bases::WithCare) {
    SnapshotPacket p;
    p.side_doctrine.set_weapon_control(WeaponControlStatus::Tight);
    p.side_doctrine[DoctrineField::AttackBases] = static_cast<uint8_t>(rule);
    p.sim_time_sec = now; p.tracks = std::move(tracks); p.aircraft = std::move(aircraft);
    for (auto& t : p.tracks) if (t.solution == ContactSolution::Exact) game_doctrine::inherit(t.doctrine, t.doctrine_own, p.side_strategy, p.side_doctrine);
    p.track_count = static_cast<uint16_t>(p.tracks.size()); p.total_visible_tracks = p.track_count;
    return p;
}
struct Fired { int count = 0; uint64_t at = 0; BasePart part = BasePart::Automatic; };
Fired fired(const std::vector<CommandPacket>& orders, uint32_t unit) {
    Fired f;
    for (const auto& o : orders) if (o.controlled_id == unit && o.fire_missile) { CHECK(o.by_computer); ++f.count; f.at = o.target_contact_handle; f.part = o.path.aim_part; }
    return f;
}
std::set<uint32_t> launched(const std::vector<CommandPacket>& orders) {
    std::set<uint32_t> ids;
    for (const auto& o : orders) if (o.air_order == AirOrder::Launch) ids.insert(o.controlled_id);
    return ids;
}
using Ids = std::set<uint32_t>;

void settings() {
    std::string problem;
    CHECK(air_war::load(root, problem) == air_war::Settings{} && problem.empty()); // A commander without a file plays alike.
    Json file = Json::parse(std::ifstream(root / "config/air_war.json"));
    for (const auto& [key, value] : std::vector<std::pair<std::string, Json>>{{"/bases/first", Json::array({"hangar"})}, {"/bases/first", Json::array()}, {"/bases/enough/runway", -1}, {"/raids/aircraft", "four"}, {"/shelling/range_percent", 0}}) {
        Json bad = file; bad[Json::json_pointer(key)] = value;
        bool refused = false;
        try { air_war::read(bad); } catch (const std::exception&) { refused = true; }
        CHECK(refused);
    }
    // A rule of its own for each style. Without one nobody does it.
    const auto c = game_strategy::Catalog::load(root);
    const auto rule = [&](const char* style) { return static_cast<Bases>(c.side_rules(style, false)[DoctrineField::AttackBases]); };
    CHECK(rule("normal") == Bases::WithCare && rule("sneaky") == Bases::FromAfar && rule("bold") == Bases::PressHome && rule("conservative") == Bases::FromAfar);
    CHECK(static_cast<Bases>(c.side_rules("", true)[DoctrineField::AttackBases]) == Bases::Never && game_doctrine::ALL_FIELDS == 0xFFFFFFFFu);
}

void missiles_of_ships() {
    miles::map = {};
    const auto ship = cruiser(1, 0);
    { ComputerCommander c; const auto f = fired(c.think(picture(0, {ship, base(BASE, 300, 0)})), 1);
      CHECK(f.count == 2 && f.at == BASE && f.part == BasePart::Radar); }
    // Not on Hold, not when the rule says never, not at a base that is not hostile, not beyond the range that the rules allow, nothing nuclear.
    auto held = picture(0, {ship, base(BASE, 300, 0)}); held.tracks[0].doctrine.set_weapon_control(WeaponControlStatus::Hold);
    { ComputerCommander c; CHECK(fired(c.think(held), 1).count == 0); }
    { ComputerCommander c; CHECK(fired(c.think(picture(0, {ship, base(BASE, 300, 0)}, {}, Bases::Never)), 1).count == 0); }
    { ComputerCommander c; CHECK(fired(c.think(picture(0, {ship, base(BASE, 300, 0, ContactAffiliation::Unknown)})), 1).count == 0); }
    { ComputerCommander c; CHECK(fired(c.think(picture(0, {ship, base(BASE, 600, 0)})), 1).count == 0); }
    { ComputerCommander c; CHECK(fired(c.think(picture(0, {cruiser(1, 0, LAND_CAN | LAND_ONLY | LAND_NUCLEAR), base(BASE, 300, 0)})), 1).count == 0); }
    // From afar: only from there.
    { ComputerCommander c; CHECK(fired(c.think(picture(0, {ship, base(BASE, 300, 0)}, {}, Bases::FromAfar)), 1).count == 2); }
    { ComputerCommander c; CHECK(fired(c.think(picture(0, {ship, base(BASE, 20, 0)}, {}, Bases::FromAfar)), 1).count == 0); }
    // Orders that are about ships, or about somewhere else.
    { ComputerCommander c; auto p = picture(0, {ship, base(BASE, 300, 0)}); p.side_strategy.style.targets = TargetChoice::Ships; CHECK(fired(c.think(p), 1).count == 0); }
    { ComputerCommander c; auto p = picture(0, {ship, base(BASE, 300, 0)}); p.side_strategy.style.shape = DoctrineShape::Circle; p.side_strategy.radius_nm = 50; CHECK(fired(c.think(p), 1).count == 0); }
    // It waits for the salvo to come down, then takes the next part. What did not leave the ship does not count.
    ComputerCommander c;
    auto now = ship;
    CHECK(fired(c.think(picture(0, {now, base(BASE, 95, 0)})), 1).part == BasePart::Radar);
    now.weapons[0].ammo = 30;
    for (double t = 5; t < 1200; t += 5) CHECK(fired(c.think(picture(t, {now, base(BASE, 95, 0)})), 1).count == 0);
    Fired next;
    for (double t = 1200; t < 1400 && !next.count; t += 5) next = fired(c.think(picture(t, {now, base(BASE, 95, 0)})), 1);
    CHECK(next.count == 8 && next.part == BasePart::Shelters);
    // Two bases: the second gets the next salvo at once.
    ComputerCommander two;
    CHECK(fired(two.think(picture(0, {ship, base(BASE, 95, 0), base(OTHER_BASE, 200, 0)})), 1).at == BASE);
    CHECK(fired(two.think(picture(15, {now, base(BASE, 95, 0), base(OTHER_BASE, 200, 0)})), 1).at == OTHER_BASE);
}

void raids() {
    miles::map = {};
    auto home = own(10, 0, 0); home.is_base = 1; home.air_aboard = 8;
    const std::vector<AircraftAboard> wing{plane(21, 12), plane(22, 12), plane(23, 4, 4)};
    { ComputerCommander c; CHECK((launched(c.think(picture(0, {home, base(BASE, 300, 0)}, wing))) == Ids{21, 22, 23})); }
    { ComputerCommander c; CHECK(launched(c.think(picture(0, {home, base(BASE, 600, 0)}, wing))).empty()); }           // Too far.
    { ComputerCommander c; CHECK(launched(c.think(picture(0, {home, base(BASE, 300, 0)}, wing, Bases::FromAfar))).empty()); }
    { ComputerCommander c; CHECK((launched(c.think(picture(0, {home, base(BASE, 300, 0)}, {plane(31, 0, 0, 60)}, Bases::FromAfar))) == Ids{31})); }
    { ComputerCommander c; CHECK(launched(c.think(picture(0, {home, base(BASE, 300, 0)}, wing), true)).empty()); }     // A player launches their own.
    { ComputerCommander c; auto p = picture(0, {home, base(BASE, 300, 0)}, wing); p.tracks[0].doctrine.set_weapon_control(WeaponControlStatus::Hold); CHECK(launched(c.think(p)).empty()); }

    // The first waits in the air for the second. Then a course, and near the base one order to drop, aimed at the part.
    const auto flight = [&](bool shot_at) {
        ComputerCommander c;
        auto jet = own(23, 280, 0); jet.is_aircraft = 1; jet.weapons[0] = weapon(0, 1, 8, 4, LAND_CAN); jet.weapons[0].bomb = 2; jet.weapon_count = 1; jet.cruise_kts = 400; jet.military_kts = 500;
        if (shot_at) { // One of ours is on a radar that stands where the base is.
            auto scout = own(40, 270, 0); scout.is_aircraft = 1; scout.missile_warning = 1; scout.missile_warning_deg = 90;
            c.think(picture(0, {home, scout, base(BASE, 300, 0)}));
        }
        const auto orders = c.think(picture(30, {home, base(BASE, 300, 0)}, {plane(21, 12), plane(23, 4, 4)}));
        CHECK((launched(orders) == (shot_at ? Ids{23} : Ids{21, 23}))); // With care, the guided bombs go first against the batteries.
        auto aboard = plane(21, 12); aboard.launch_ordered = 1;
        const auto waits = c.think(picture(60, {home, jet, base(BASE, 300, 0)}, {aboard}));
        CHECK((fired(waits, 23).count == 0) == !shot_at);
        const auto attack = shot_at ? waits : c.think(picture(65, {home, jet, base(BASE, 300, 0)}));
        const auto drop = fired(attack, 23);
        CHECK(drop.count == 4 && drop.at == BASE && drop.part == (shot_at ? BasePart::Defences : BasePart::Radar)); // The free bombs go for the runway.
        for (double t = 70; t < 300; t += 5) for (const auto& o : c.think(picture(t, {home, jet, base(BASE, 300, 0)}))) CHECK(!o.new_course); // That would end the run.
        jet.weapons[0].ammo = 0;
        bool home_again = false;
        for (const auto& o : c.think(picture(305, {home, jet, base(BASE, 300, 0)}))) home_again |= o.air_order == AirOrder::Return && o.controlled_id == 23;
        CHECK(home_again);
    };
    flight(false); flight(true);

    // What makes no hole in a runway is not sent at one.
    const auto cluster = [&](AircraftAboard a) { a.light_bombs = a.bombs; return a; };
    { ComputerCommander c; c.think(picture(0, {home, base(BASE, 300, 0)}, {cluster(plane(21, 6))}));
      const auto why = c.take_reasons(); CHECK(why.size() == 1 && why[0].find("shelters") != std::string::npos); }

    // Fired at by the nearer base, the next raid goes to the other one.
    { auto scout = own(40, 270, 0); scout.is_aircraft = 1; scout.missile_warning = 1; scout.missile_warning_deg = 90;
      auto near = base(BASE, 300, 0), other = base(OTHER_BASE, 0, 400); std::snprintf(near.label, sizeof(near.label), "Near"); std::snprintf(other.label, sizeof(other.label), "Other");
      const auto attacks = [&](Bases rule) { ComputerCommander one; one.think(picture(0, {home, scout, near, other}, {plane(23, 4, 4)}, rule)); for (const auto& why : one.take_reasons()) if (why.find("launched to attack") != std::string::npos) return why.find("Other") != std::string::npos;
          CHECK(false); return false; };
      CHECK(attacks(Bases::WithCare) && !attacks(Bases::PressHome)); }

    // Aircraft seen over the base: its runway.
    ComputerCommander c;
    TrackState fighter{};
    fighter.id = 0x10000000FULL; fighter.solution = ContactSolution::RadarTrack; fighter.affiliation = ContactAffiliation::Hostile; fighter.platform_domain = PlatformDomain::Air;
    fighter.aging = static_cast<uint8_t>(contact_aging::Kind::Aircraft); to_east(fighter.lon) = 310; to_north(fighter.lat) = 0; fighter.motion_known = 1; fighter.speed_kts = 400;
    CHECK(fired(c.think(picture(0, {cruiser(1, 0), base(BASE, 300, 0), fighter})), 1).part == BasePart::Runway);
}

void shelling() {
    miles::map = {};
    const auto ship = [](double x) { auto t = own(1, x, 0); t.weapons[0] = weapon(2, 2, 20, 100, LAND_CAN); t.weapon_count = 1; t.gun_range_nm = 20; return t; };
    const auto shells = [&](TrackState unit, Bases rule, std::vector<TrackState> others = {}) {
        ComputerCommander c; others.push_back(unit); others.push_back(base(BASE, 100, 0));
        return fired(c.think(picture(0, others, {}, rule)), 1).count; };
    CHECK(shells(ship(90), Bases::WithCare) == 1 && shells(ship(90), Bases::FromAfar) == 0 && shells(ship(90), Bases::Never) == 0 && shells(ship(70), Bases::PressHome) == 0);
    auto low = ship(90); low.weapons[0].ammo = 50; // The rest is for ships.
    CHECK(shells(low, Bases::WithCare) == 0);
    TrackState enemy{};
    enemy.id = 0x10000000BULL; enemy.solution = ContactSolution::RadarTrack; enemy.affiliation = ContactAffiliation::Hostile; enemy.platform_domain = PlatformDomain::Surface; to_east(enemy.lon) = 75; to_north(enemy.lat) = 0;
    CHECK(shells(ship(90), Bases::WithCare, {enemy}) == 0);
    // Who has nothing else to do goes there, if it is not far.
    const auto course = [&](double x, Bases rule, std::vector<TrackState> others = {}) {
        ComputerCommander c; others.push_back(ship(x)); others.push_back(base(BASE, 100, 0));
        for (const auto& o : c.think(picture(0, others, {}, rule))) if (o.controlled_id == 1 && o.new_course) return static_cast<double>(o.target_heading_deg);
        return -1.0; };
    CHECK(std::abs(course(70, Bases::WithCare) - 90.0) < 1.0 && std::abs(course(50, Bases::WithCare) - 90.0) > 1.0 && std::abs(course(50, Bases::PressHome) - 90.0) < 1.0);
    to_east(enemy.lon) = 70; to_north(enemy.lat) = 25;
    CHECK(std::abs(course(70, Bases::WithCare, {enemy}) - 90.0) > 1.0);
}

AircraftAboard fighter(uint32_t id, uint8_t gear = 0) { AircraftAboard a{}; a.id = id; a.host_id = 10; a.status = 4; a.armed = a.host_ready = 1; a.radius_nm = 450; a.intercept_nm = 40; a.radar = 1; a.takes_fuel = gear; return a; }
TrackState jet(uint32_t id, double x, double y) {
    auto t = own(id, x, y); t.is_aircraft = 1; t.speed_kts = t.cruise_kts = 400; t.military_kts = 520; t.max_elevation_m = 15000; t.fuel_pct = 80; t.heading_deg = t.ordered_heading_deg = 180;
    t.weapons[0] = weapon(0, 1, 40, 4, 0); t.weapons[0].air_run_nm = 40; t.weapon_count = 1; return t; }
TrackState stranger(uint64_t id, double x, double y, ContactAffiliation label) {
    TrackState t{};
    t.id = id; t.solution = ContactSolution::RadarTrack; t.affiliation = label; t.platform_domain = PlatformDomain::Air; t.aging = static_cast<uint8_t>(contact_aging::Kind::Aircraft);
    to_east(t.lon) = x; to_north(t.lat) = y; t.motion_known = 1; t.speed_kts = 400; t.heading_deg = 180; return t; }

void support() {
    miles::map = {};
    auto home = own(10, 0, 0); home.is_base = 1; home.air_aboard = 8;
    const auto raid = [&](int fighters, std::vector<AircraftAboard> others = {}, double away = 300) {
        ComputerCommander c;
        std::vector<AircraftAboard> all{plane(21, 12), plane(22, 12)};
        for (int i = 0; i < fighters; ++i) all.push_back(fighter(31 + static_cast<uint32_t>(i)));
        all.insert(all.end(), others.begin(), others.end());
        return launched(c.think(picture(0, {home, base(BASE, away, 0)}, all))); };
    CHECK((raid(2) == Ids{21, 22}) && (raid(3) == Ids{21, 22, 31})); // Two stay at home.
    auto prowler = plane(45, 0); prowler.jammer = 1; prowler.strike_nm = 80; // Its HARM do not make it a striker.
    CHECK((raid(3, {prowler}) == Ids{21, 22, 31, 45}));
    // Out of reach: with a tanker that has the right gear, and not too far for that either.
    auto tanker = plane(41, 0); tanker.gives_fuel = 4; tanker.radius_nm = 3000;
    const auto far = [&](double away, uint8_t gear, bool with) {
        ComputerCommander c; auto bomber = plane(21, 12); bomber.takes_fuel = gear;
        std::vector<AircraftAboard> all{bomber}; if (with) all.push_back(tanker);
        return launched(c.think(picture(0, {home, base(BASE, away, 0)}, all))); };
    CHECK(far(600, 4, false).empty() && far(600, 2, true).empty() && far(800, 4, true).empty() && (far(600, 4, true) == Ids{21, 41}) && (far(400, 4, true) == Ids{21}));

    // The escort goes with them, turns to who comes near, and has a look at a stranger. An airliner is left alone.
    const auto course = [&](std::vector<TrackState> others) {
        ComputerCommander c;
        c.think(picture(0, {home, base(BASE, 300, 0)}, {plane(21, 12), plane(22, 12), fighter(31), fighter(32), fighter(33)}));
        auto bomber = jet(21, 100, 0); bomber.weapons[0] = weapon(0, 1, 5, 12, LAND_CAN); bomber.weapons[0].bomb = 1; bomber.heading_deg = 90;
        others.insert(others.end(), {home, base(BASE, 300, 0), bomber, jet(31, 90, 0)});
        double last = -1.0;
        for (const auto& o : c.think(picture(60, others))) if (o.controlled_id == 31 && o.new_course) last = o.target_heading_deg;
        return last; };
    const auto points = [](double course_deg, double wanted) { return std::abs(std::remainder(course_deg - wanted, 360.0)) < 25.0; };
    CHECK(points(course({}), 90) && points(course({stranger(0x100000020ULL, 90, 45, ContactAffiliation::Hostile)}), 0) && points(course({stranger(0x100000020ULL, 90, 45, ContactAffiliation::Unknown)}), 0));
    auto liner = stranger(0x100000020ULL, 90, 45, ContactAffiliation::Unknown); std::snprintf(liner.signal, sizeof(liner.signal), "Airliner"); liner.signal_military = 0;
    CHECK(points(course({liner}), 90) && points(course({stranger(0x100000020ULL, 90, 70, ContactAffiliation::Hostile)}), 90)); // Too far away.

    // A carrier keeps a patrol up while there is an enemy to expect, a base only after somebody came near.
    const auto patrols = [&](TrackState host, std::vector<TrackState> others) {
        ComputerCommander c; others.push_back(host); int n = 0;
        for (const auto& o : c.think(picture(0, others, {fighter(31), fighter(32), fighter(33), fighter(34)})))
            if (o.air_order == AirOrder::Patrol) { CHECK(o.follow_count == 1 && o.follow[0] == 10 && o.patrol_count == 1 && std::abs(o.station_deg - 90.0) < 2.0); ++n; }
        return n; };
    auto carrier = home; carrier.is_base = 0; carrier.catapults = 4; carrier.arresting_gear = 1;
    CHECK(patrols(carrier, {base(BASE, 500, 0)}) == 2 && patrols(carrier, {}) == 0 && patrols(home, {base(BASE, 500, 0)}) == 0);
    CHECK(patrols(home, {stranger(0x100000020ULL, 240, 0, ContactAffiliation::Hostile)}) == 2);

    // A helicopter low on fuel goes to a ship near by, not to one that is as far as home.
    const auto refuels = [&](double ship_x, uint8_t state) {
        ComputerCommander c; auto helo = jet(50, 100, 0); helo.weapon_count = 0; helo.fuel_state = state; helo.can_refuel = 1; helo.home_nm = 60; helo.speed_kts = helo.cruise_kts = 110;
        for (const auto& o : c.think(picture(0, {helo, own(1, ship_x, 0)}))) if (o.air_order == AirOrder::Refuel) { CHECK(o.base_id == 1 && o.controlled_id == 50); return true; }
        return false; };
    CHECK(refuels(90, 1) && !refuels(90, 0) && !refuels(150, 1));
}

// ---- Whole games ----

Json unit(int id, int ship, const char* side, double x, double y) {
    return {{"unit_id", id}, {"ship_id", ship}, {"name", std::string(side) + " " + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}}};
}
Json aboard(int id, int type, const char* side, int host, const char* loadout, const char* status = "ready") {
    Json u = unit(id, type, side, 0, 0); u.erase("position"); u["based_on"] = host; u["aircraft_status"] = status;
    if (loadout[0]) u["loadout"] = loadout;
    return u;
}
std::unique_ptr<Simulation> play(Json units, double minutes, const char* blue_style = "normal", Json blue_rules = Json::object(), const std::function<void(Simulation&)>& each = {}) {
    auto sim = std::make_unique<Simulation>();
    const Json file{{"schema_version", "1.1"}, {"map", {{"center_lat", 0.0}, {"center_lon", -30.0}}}, {"environment", {{"sea_state", 1}}},
        {"sides", {{{"id", "BLUE"}, {"play_style", blue_style}, {"rules_of_engagement", std::move(blue_rules)}, {"relations", {{"RED", "hostile"}}}}, {{"id", "RED"}, {"relations", {{"BLUE", "hostile"}}}}}}, {"units", std::move(units)}};
    if (!miles::load_json(*sim, file, root)) { std::fprintf(stderr, "%s\n", sim->load_error.c_str()); std::exit(1); }
    ComputerPlayers computer(true);
    for (double t = 0; t < minutes * 60.0; t += 1.0) { computer.update(*sim, {1, 0, 0}); sim->tick(1.0); if (each) each(*sim); }
    return sim;
}
const Entity* find(const Simulation& sim, uint32_t id) { for (const auto& e : sim.entities) if (e.id == id) return &e; return nullptr; }
bool in_hangar(const Simulation& sim, uint32_t id) { return std::any_of(sim.aboard.begin(), sim.aboard.end(), [&](const auto& s) { return s.unit.id == id; }); }

void games() {
    // Four Intruders with bombs, 200 nm from a base that has nothing to shoot with. They hit it and come home.
    const auto raid = [](const char* style, Json rules) {
        return play({unit(1, KEFLAVIK, "BLUE", 0, 0), unit(2, KINLOSS, "RED", 200, 0), aboard(11, INTRUDER, "BLUE", 1, "mk82"), aboard(12, INTRUDER, "BLUE", 1, "mk82"),
            aboard(13, INTRUDER, "BLUE", 1, "gbu12"), aboard(14, INTRUDER, "BLUE", 1, "gbu12")}, 120, style, std::move(rules)); };
    { const auto sim = raid("normal", Json::object());
      CHECK(find(*sim, 2) && find(*sim, 2)->dp < find(*sim, 2)->max_dp && in_hangar(*sim, 11) && in_hangar(*sim, 12)); }
    for (const auto& [style, rules] : {std::pair<const char*, Json>{"normal", {{"attack_bases", "never"}}}, {"bold", {{"weapons_surface", "hold"}}}, {"sneaky", Json::object()}}) {
        const auto sim = raid(style, rules);
        CHECK(find(*sim, 2)->dp == find(*sim, 2)->max_dp && in_hangar(*sim, 11));
    }
    // With free bombs it comes down only near the base: low all the way, a MiG-29 had to turn back before it could drop them.
    { const auto sim = play({unit(1, KEFLAVIK, "BLUE", 0, 0), unit(2, KINLOSS, "RED", 240, 0), aboard(11, 842, "BLUE", 1, "fab250"), aboard(12, 842, "BLUE", 1, "fab250")}, 100);
      CHECK(std::any_of(sim->event_log.begin(), sim->event_log.end(), [](const std::string& line) { return line.find("BOMBS: [BLUE]") != std::string::npos; }) && in_hangar(*sim, 11) && in_hangar(*sim, 12)); }
    // Missiles of a corvette of the other side, and the guns and missiles of a battleship. The nuclear missile of the submarine stays aboard.
    { const auto sim = play({unit(1, KEFLAVIK, "BLUE", 0, 0), unit(2, BUYAN, "RED", 300, 0), unit(3, KINLOSS, "RED", 500, 0), unit(4, VICTOR, "RED", 300, 50)}, 90);
      CHECK(find(*sim, 1) && find(*sim, 1)->dp < find(*sim, 1)->max_dp && find(*sim, 1)->dp > 0); }
    { const auto sim = play({unit(1, IOWA, "BLUE", 0, 0), unit(2, KINLOSS, "RED", 15, 0), unit(3, KEFLAVIK, "BLUE", -300, 0)}, 30);
      CHECK(!find(*sim, 2) || find(*sim, 2)->dp < find(*sim, 2)->max_dp); }
    // GR-126. 620 nm: they meet a tanker on the way, hit the base and are back with fuel left.
    { Json tanker = aboard(41, 999000117, "BLUE", 1, ""); tanker["refuelling_gear"] = "drogue";
      const auto sim = play({unit(1, KEFLAVIK, "BLUE", 0, 0), unit(2, KINLOSS, "RED", 620, 0), aboard(11, 999000272, "BLUE", 1, "jdam"), aboard(12, 999000272, "BLUE", 1, "jdam"), tanker}, 240);
      CHECK((!find(*sim, 2) || find(*sim, 2)->dp < find(*sim, 2)->max_dp) && in_hangar(*sim, 11) && in_hangar(*sim, 12) && in_hangar(*sim, 41)); }
    // Nimitz keeps a Tomcat up, by turns, 40 nm towards the enemy.
    { int minutes = 0, all = 0;
      Json deck = unit(1, 999000119, "BLUE", 0, 0); deck["navigation"] = {{"heading_deg", 0}, {"speed_kts", 25}};
      std::ifstream input(root / "tests/scenarios/two_carriers.json"); const Json ships = Json::parse(input);
      for (const auto& u : ships.at("units")) if (u.at("name") == "USS Nimitz") deck["ship_id"] = u.at("ship_id");
      Json wing = Json::array({deck, unit(2, KINLOSS, "RED", 500, 0)});
      for (int i = 0; i < 6; ++i) wing.push_back(aboard(11 + i, 10, "BLUE", 1, "", i < 2 ? "ready" : "armed"));
      play(wing, 300, "normal", Json::object(), [&](Simulation& sim) {
          if (std::fmod(sim.sim_time, 60.0) >= 1.0 || sim.sim_time < 1800.0) return;
          ++all;
          const Entity* ship = find(sim, 1);
          minutes += std::any_of(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return e.alive && e.patrol && !e.flight.returning_to && std::abs(geo::distance(e, *ship) - 40.0) < 15.0; }); });
      std::printf("a Tomcat on patrol for %d of %d minutes\n", minutes, all);
      CHECK(minutes * 10 >= all * 8); }
}
}

int main() { settings(); missiles_of_ships(); raids(); shelling(); support(); games(); std::puts("GR-125, GR-126 air war: ok"); }
