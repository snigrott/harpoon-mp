// GR-094: what pilots do at close range.
#include "miles.hpp"
#include "computer_players.hpp"
#include "doctrine/dogfight.hpp"
#include "doctrine/gunner.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using game_dogfight::Move;
using Json = nlohmann::json;
constexpr const char* root = HARPOON_SOURCE_DIR;
constexpr int EAGLE = 4674, FLANKER = 2156, INTRUDER = 999000125;

game_dogfight::Settings settings() { std::string problem; auto s = game_dogfight::load(root, problem); CHECK(problem.empty()); return s; }

doctrine::Pilot pilot() {
    doctrine::Pilot p;
    p.speed_kts = 480; p.best_kts = 370; p.military_kts = 600; p.top_kts = 950; p.turn_radius_nm = 0.6;
    p.may_attack = p.may_break = p.may_leave = true;
    return p;
}
doctrine::Opponent at(double x, double y, double heading, uint32_t id = 7) { const auto p = miles::at(x, y); return {id, p.lon, p.lat, heading, 480.0, 6000.0}; }

void decisions() {
    const auto s = settings();
    const auto decide = [&](const doctrine::Pilot& p, const std::vector<doctrine::Opponent>& o) { return doctrine::dogfight(p, o, s); };
    CHECK(!decide(pilot(), {}).active() && !decide(pilot(), {at(0, 12, 180)}).active()); // Too far.
    // Attacks one that comes on, at his height; behind one that flies away he does not race past.
    const auto merge = decide(pilot(), {at(0, 8, 180)});
    CHECK(merge.move == Move::Attack && merge.opponent == 7 && merge.height_m == 6000.0 && !merge.hard);
    const auto chase = decide(pilot(), {at(0, 1, 0)});
    CHECK(chase.move == Move::Attack && chase.course_deg == 0.0 && chase.speed_kts > 480.0 && chase.speed_kts < 600.0);
    // One that crosses close by: a hard turn, to behind his tail and not at him.
    const auto crossing = decide(pilot(), {at(1, 1, 270)});
    CHECK(crossing.hard && crossing.course_deg > 45.0);
    // On his tail with the nose on him: he breaks towards him, even with missiles left, unless told not to evade.
    const auto tailed = decide(pilot(), {at(0.3, -1, 350)});
    CHECK(tailed.move == Move::Break && tailed.hard);
    auto stubborn = pilot(); stubborn.may_break = false;
    CHECK(decide(stubborn, {at(0.3, -1, 350)}).move == Move::Attack);
    CHECK(decide(pilot(), {at(0.3, -1, 180)}).move == Move::Attack); // That one flies away.
    // Without missiles, short of fuel or against two he leaves; with a friend there he stays.
    auto empty = pilot(); empty.may_attack = false;
    const auto away = decide(empty, {at(0, 5, 180)});
    CHECK(away.move == Move::Leave && away.course_deg == 180.0);
    auto thirsty = pilot(); thirsty.short_of_fuel = true; thirsty.heading_deg = 180.0;
    CHECK(decide(thirsty, {at(0, 5, 180)}).move == Move::Leave && decide(thirsty, {at(0, 5, 180)}).speed_kts == 600.0); // No afterburner.
    const std::vector<doctrine::Opponent> two{at(0, 8, 180), at(1, 8, 180, 8)};
    auto helped = pilot(); helped.friends = {{9, 0, 0, 0, {}, 0}};
    CHECK(decide(pilot(), two).move == Move::Leave && decide(helped, two).move == Move::Attack);
    // He goes on until he is well clear, and off afterburner before that.
    empty.before = away; empty.heading_deg = 180.0;
    CHECK(decide(empty, {at(0, 20, 180)}).move == Move::Leave && decide(empty, {at(0, 20, 180)}).speed_kts == 600.0 && !decide(empty, {at(0, 30, 180)}).active());
    auto bomber = pilot(); bomber.may_attack = bomber.may_leave = false;
    CHECK(!decide(bomber, {at(0, 5, 180)}).active() && decide(bomber, {at(0, -1, 0)}).move == Move::Break);
}

// GR-119: up and down, and wingmen.
void height_and_wingmen() {
    const auto s = settings();
    auto p = pilot(); p.height_m = 6000.0;
    // Racing up behind him he goes high instead of past; too slow to turn well he goes down for speed, but not into the sea.
    auto fast = p; fast.speed_kts = 600.0;
    CHECK(*doctrine::dogfight(fast, {at(0, 1.5, 0)}, s).height_m == 6000.0 + s.climb_m);
    auto slow = p; slow.speed_kts = 300.0;
    CHECK(*doctrine::dogfight(slow, {at(1, 1, 270)}, s).height_m == 6000.0 - s.dive_m && *doctrine::dogfight(slow, {at(0.3, -1, 350)}, s).height_m == 6000.0 - s.dive_m);
    auto low = at(0.3, -1, 350); low.height_m = slow.height_m = 500.0;
    CHECK(*doctrine::dogfight(slow, {low}, s).height_m == s.lowest_m);
    CHECK(*doctrine::dogfight(p, {at(1, 1, 270)}, s).height_m == 6000.0);
    // One 1,800 m above him, a mile behind, is not on his tail.
    auto above = at(0.3, -0.7, 340); above.height_m = 9500.0;
    CHECK(doctrine::dogfight(p, {at(0.3, -0.7, 340)}, s).move == Move::Break && doctrine::dogfight(p, {above}, s).move != Move::Break);
    // Two against two: each takes one. The friend is nearer to the first.
    const auto w = miles::at(-1, 1);
    p.friends = {{9, w.lon, w.lat, 0.0, 6000.0, 7}};
    CHECK(doctrine::dogfight(p, {at(0, 5, 180), at(3, 6, 180, 8)}, s).opponent == 8);
    CHECK(doctrine::dogfight(p, {at(0, 5, 180)}, s).opponent == 7); // The only one: both.
    // Somebody on the friend's tail comes before the nearest.
    const auto help = doctrine::dogfight(p, {at(2, 2, 180), at(-1, -0.2, 0, 8)}, s);
    CHECK(help.move == Move::Attack && help.opponent == 8 && help.helps == 9);
}

Json unit(int id, int record, const char* side, double x, double y, double heading) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"heading_deg", heading}, {"speed_kts", 480}}}, {"altitude_m", 6000}};
}
void load(Simulation& sim, Json units, const char* weapons = "free") {
    const Json rules{{"weapons_air", weapons}, {"radar", "active"}};
    const Json file{{"schema_version", "1.1"}, {"environment", {{"sea_state", 1}}}, {"units", std::move(units)}, {"sides", Json::array({
        {{"id", "BLUE"}, {"relations", {{"RED", "hostile"}}}, {"rules_of_engagement", rules}}, {{"id", "RED"}, {"relations", {{"BLUE", "hostile"}}}, {"rules_of_engagement", rules}}})}};
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
void run(Simulation& sim, double seconds, bool may_fire = false) {
    for (const double end = sim.sim_time + seconds; sim.sim_time < end;) {
        if (!may_fire) for (auto& e : sim.entities) e.sam_cooldown_sec = 1.0e9;
        sim.tick(1.0);
    }
}
Entity& at(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }

void no_shells(Simulation& sim) { for (auto& e : sim.entities) e.dogfight.rounds = 0; }

void in_flight() {
    // He leaves his orders for the fight, and goes back to them afterwards.
    Simulation sim; miles::map = {}; load(sim, Json::array({unit(1, EAGLE, "BLUE", 0, 0, 0), unit(2, FLANKER, "RED", 1, 8, 180)})); no_shells(sim);
    at(sim, 1).ordered_heading_deg = 270.0; at(sim, 1).ordered_speed_kts = 450.0; at(sim, 1).vertical.ordered_elevation_m = 3000.0;
    run(sim, 40.0);
    Entity& eagle = at(sim, 1);
    CHECK(eagle.dogfight.plan.move == Move::Attack && eagle.ordered_heading_deg == 270.0 && eagle.ordered_speed_kts == 450.0 && *eagle.vertical.ordered_elevation_m > 4000.0);
    // They do not lose each other in clear daylight, and stay close.
    double farthest = 0.0;
    for (int i = 0; i < 120; ++i) { run(sim, 1.0); farthest = std::max(farthest, geo::distance(at(sim, 1), at(sim, 2))); }
    CHECK(farthest < 6.0 && at(sim, 1).dogfight.plan.move == Move::Attack && at(sim, 2).dogfight.plan.move == Move::Attack);
    // The player's order comes first, for a while.
    CommandPacket order{};
    order.controlled_id = 1; order.new_course = 1; order.target_heading_deg = 90.0f; order.target_speed_kts = 500.0f;
    sim.queue_command(Side::Blue, order);
    run(sim, 3.0);
    CHECK(!at(sim, 1).dogfight.plan.active() && at(sim, 1).ordered_heading_deg == 90.0);
    CHECK(*at(sim, 1).vertical.ordered_elevation_m == 3000.0);
}

void who_does_not() {
    // Weapons held, and nobody behind him: he keeps to his orders. So does a bomber.
    for (const int record : {EAGLE, INTRUDER}) {
        Simulation sim; miles::map = {}; load(sim, Json::array({unit(1, record, "BLUE", 0, 0, 0), unit(2, FLANKER, "RED", 1, 8, 180)}), record == EAGLE ? "hold" : "free");
        run(sim, 5.0);
        CHECK(at(sim, 1).dogfight.plan.move != Move::Attack && (record == EAGLE || !at(sim, 1).dogfight.plan.active()));
    }
}

// GR-096.
void gun_physics() {
    namespace gun = game_air_gun;
    const auto skill = settings().gun;
    // Farther off, or at one that turns, fewer shells hit; from the side it is a bigger target.
    const double near = gun::share_of_hits(skill, 300, 0.3, 1, 7), far = gun::share_of_hits(skill, 800, 0.8, 1, 7);
    CHECK(near > 3.0 * far && gun::share_of_hits(skill, 800, 0.8, 7, 7) < far);
    CHECK(gun::area_m2(19, 13, 4.7, 0, 1) < 7.0 && gun::area_m2(19, 13, 4.7, 90, 1) > 30.0 && gun::area_m2(19, 13, 4.7, 90, 6) > gun::area_m2(19, 13, 4.7, 90, 1));
    CHECK(gun::shell_dp(skill, 0.39) > 2.0 * gun::shell_dp(skill, 0.1));
    double sum = 0.0;
    for (int i = 0; i < 1000; ++i) sum += gun::hits(4.0, (i + 0.5) / 1000.0);
    CHECK(std::abs(sum / 1000.0 - 4.0) < 0.05 && gun::hits(0.0, 0.99) == 0);
}

void no_missiles(Simulation& sim, uint32_t id) { for (auto& w : at(sim, id).weapon_inventory) w.quantity = 0; }

void guns() {
    // Close behind an aircraft that suspects nothing: a few bursts bring it down, and use up shells.
    Simulation sim; miles::map = {}; load(sim, Json::array({unit(1, EAGLE, "BLUE", 0, 0, 0), unit(2, INTRUDER, "RED", 0, 1.0, 0)}));
    no_missiles(sim, 1);
    CHECK(at(sim, 1).dogfight.gun.name == "M61A1" && at(sim, 1).dogfight.rounds == 940);
    for (int i = 0; i < 180 && at(sim, 2).alive; ++i) run(sim, 1.0);
    CHECK(!at(sim, 2).alive && at(sim, 1).dogfight.rounds < 940 && at(sim, 1).dogfight.rounds % 100 == 40);
    // Far off he does not go after anybody with the gun alone, and with his weapons held not at all.
    Simulation far; miles::map = {}; load(far, Json::array({unit(1, EAGLE, "BLUE", 0, 0, 0), unit(2, INTRUDER, "RED", 0, 7.0, 0)}));
    no_missiles(far, 1); run(far, 5.0);
    CHECK(at(far, 1).dogfight.plan.move == Move::Leave);
    Simulation held; miles::map = {}; load(held, Json::array({unit(1, EAGLE, "BLUE", 0, 0, 0), unit(2, INTRUDER, "RED", 0, 0.3, 0)}), "hold");
    run(held, 30.0);
    CHECK(at(held, 1).dogfight.rounds == 940);
}

// GR-100: 1941. A floatplane with cannon in its wings goes after a flying boat close by, a Hudson with its two machine guns after the floatplane.
void of_1941() {
    constexpr int ARADO = 999000231, WALRUS = 999000230, HUDSON = 999000233, SUNDERLAND = 999000232;
    const auto fight = [](int hunter, int prey) {
        Simulation sim; miles::map = {}; load(sim, Json::array({unit(1, hunter, "BLUE", 0, 0, 0), unit(2, prey, "RED", 0, 0.8, 0)}));
        for (auto& e : sim.entities) { e.vertical.altitude_m = 1000.0; e.vertical.ordered_elevation_m = 1000.0; e.speed_kts = e.id == 1 ? 160.0 : 90.0; e.ordered_speed_kts = e.speed_kts; }
        const int full = at(sim, 1).dogfight.rounds;
        for (int i = 0; i < 300 && at(sim, 2).alive; ++i) run(sim, 1.0);
        std::printf("1941: %d after %d: %s, %d of %d rounds left\n", hunter, prey, at(sim, 2).alive ? "got away" : "shot down", at(sim, 1).dogfight.rounds, full);
        return std::pair{!at(sim, 2).alive, full - at(sim, 1).dogfight.rounds};
    };
    fight(ARADO, SUNDERLAND); CHECK(fight(HUDSON, ARADO).first); // With its fixed guns or its turret.
    CHECK(fight(SUNDERLAND, WALRUS).second == 0); // It has no fixed gun, and does not try.
}

// GR-107: turrets, tail guns, and what damage does.
void gunners() {
    using doctrine::gunner_fires_at;
    using W = WeaponControlStatus;
    const std::vector<doctrine::InHisArc> two{{5, 400, 120}, {6, 500, 3}};
    CHECK(gunner_fires_at(two, W::Free, 30) == 5 && gunner_fires_at(two, W::Tight, 30) == 5); // The nearest,
    CHECK(gunner_fires_at(two, W::Hold, 30) == 6 && gunner_fires_at({{5, 400, 120}}, W::Hold, 30) == 0 && gunner_fires_at({}, W::Free, 30) == 0); // on Hold only who attacks.

    constexpr int ARADO = 999000231, SUNDERLAND = 999000232, BACKFIRE = 999000248;
    const auto load_two = [](Simulation& sim, int first, int second, double behind_nm, const char* weapons) {
        miles::map = {}; load(sim, Json::array({unit(1, first, "BLUE", 0, 0, 0), unit(2, second, "RED", 0, behind_nm, 0)}), weapons);
        for (auto& e : sim.entities) { e.vertical.altitude_m = 1000.0; e.vertical.ordered_elevation_m = 1000.0; }
    };
    // On Hold the tail gun still fires at a fighter behind it that points at it; not at one ahead, which it cannot reach.
    for (const double where : {-0.7, 0.7}) {
        Simulation sim; load_two(sim, BACKFIRE, EAGLE, where, "hold");
        no_missiles(sim, 2);
        at(sim, 2).doctrine[DoctrineField::WeaponsAir] = static_cast<uint8_t>(W::Free); // He means it.
        CHECK(at(sim, 1).dogfight.mounts.size() == 1 && at(sim, 1).dogfight.mounts[0].rounds == 250);
        run(sim, 30.0);
        CHECK((at(sim, 1).dogfight.mounts[0].rounds < 250) == (where < 0.0));
    }
    // Damaged: slower, turns wider, and goes home. The player can order it on. Repairs come before the next flight.
    Simulation sim; miles::map = {};
    load(sim, Json::array({unit(1, EAGLE, "BLUE", 0, 0, 0), {{"unit_id", 3}, {"ship_id", 999000105}, {"name", "Base"}, {"side", "BLUE"}, {"position", {{"x_nm", 0}, {"y_nm", 60}}}}}));
    Entity& eagle = at(sim, 1);
    run(sim, 2.0);
    const double fast = sim.speed_limit_kts(eagle), turns = sim.flight_turn_rate(eagle);
    CHECK(!eagle.flight.returning_to && sim.lost_share(eagle) == 0.0);
    eagle.dogfight.shell_damage = 0.2 * eagle.max_dp; run(sim, 6.0);
    CHECK(sim.speed_limit_kts(eagle) < fast && sim.flight_turn_rate(eagle) < turns && !eagle.flight.returning_to);
    eagle.dogfight.shell_damage = 0.5 * eagle.max_dp; run(sim, 6.0);
    CHECK(std::abs(sim.speed_limit_kts(eagle) / fast - (1.0 - 0.5 * settings().speed_lost)) < 0.02 && eagle.flight.returning_to == 3);
    CommandPacket order{}; order.controlled_id = 1; order.new_course = 1; order.target_heading_deg = 90.0f; order.target_speed_kts = 500.0f;
    sim.queue_command(Side::Blue, order); run(sim, 10.0);
    CHECK(!eagle.flight.returning_to);
    sim.return_to(eagle, at(sim, 3), "returning to ");
    for (int i = 0; i < 4000 && sim.aboard.empty(); ++i) sim.tick(1.0);
    CHECK(sim.aboard.size() == 1 && sim.aboard[0].unit.dogfight.shell_damage == 0.0 && sim.aboard[0].work.minutes_left(sim.sim_time, sim.aboard[0].unit.load, sim.aboard[0].unit.flight.spec) > 300.0);

    // How it ends, 20 times each: who starts close behind whom.
    const auto many = [&](int hunter, int prey, double kts) {
        int down = 0, lost = 0, home = 0;
        for (int n = 0; n < 20; ++n) { // Throws depend on the numbers of the units.
            const uint32_t a = 11 + 2 * n, b = a + 1;
            Simulation fight; miles::map = {};
            load(fight, Json::array({unit(a, hunter, "BLUE", 0, 0, 0), unit(b, prey, "RED", 0, 0.6 + 0.02 * n, 0)}));
            for (auto& e : fight.entities) {
                e.vertical.altitude_m = 1000.0; e.vertical.ordered_elevation_m = 1000.0;
                e.speed_kts = e.id == a ? kts : 90.0; e.ordered_speed_kts = e.speed_kts;
            }
            for (int i = 0; i < 600 && at(fight, a).alive && at(fight, b).alive; ++i) run(fight, 1.0);
            down += !at(fight, b).alive; lost += !at(fight, a).alive; home += at(fight, a).alive && fight.lost_share(at(fight, a)) >= settings().goes_home_from;
        }
        std::printf("20 fights, %d behind %d: %d shot down, %d attackers lost, %d damaged\n", hunter, prey, down, lost, home);
        return std::pair{down, lost + home};
    };
    const auto big = many(ARADO, SUNDERLAND, 160.0);
    many(ARADO, 999000233, 160.0); many(999000233, ARADO, 160.0); many(ARADO, 999000230, 150.0);
    CHECK(big.first < 19 && big.second > 0);
}

// GR-119 in the game: heights of a fight, and energy.
void heights() {
    Simulation sim; miles::map = {}; load(sim, Json::array({unit(1, EAGLE, "BLUE", 0, 0, 0), unit(2, FLANKER, "RED", 1, 8, 180)})); no_shells(sim);
    double low = 1e9, high = 0.0, steepest = 0.0;
    for (int i = 0; i < 300; ++i) {
        run(sim, 1.0);
        for (auto& e : sim.entities) if (e.alive) { low = std::min(low, *e.vertical.altitude_m); high = std::max(high, *e.vertical.altitude_m); steepest = std::max(steepest, std::abs(e.dogfight.climb_mps)); }
    }
    std::printf("a fight between %.0f and %.0f m, at most %.0f m/s up or down\n", low, high, steepest);
    CHECK(low >= settings().lowest_m - 60.0 && high - low > 1000.0 && steepest > 60.0 && steepest < 260.0);
    // 1,000 m down are worth speed, as much as physics says.
    Entity& e = at(sim, 1);
    e.speed_kts = 300.0; e.vertical.altitude_m = 5000.0; e.dogfight.height_before_m = 5100.0;
    sim.trade_height(e, true, 1.0);
    CHECK(std::abs(e.speed_kts - 300.0 - 9.80665 * 100.0 / units::knots_to_mps(300.0) / units::knots_to_mps(1.0)) < 0.1);
    // The page of the unit has its shells.
    Simulation page; miles::map = {}; load(page, Json::array({unit(1, EAGLE, "BLUE", 0, 0, 0), unit(3, 999000248, "BLUE", 5, 0, 0)}));
    at(page, 1).dogfight.rounds = 840;
    const auto view = page.build_snapshot(Side::Blue);
    int guns = 0;
    for (size_t i = 0; i < view.track_count; ++i) for (size_t w = 0; w < view.tracks[i].weapon_count; ++w)
        if (const auto& g = view.tracks[i].weapons[w]; g.weapon_type == 6) { ++guns; CHECK(view.tracks[i].id == 3 ? g.ammo == 250 : g.ammo == 840 && g.max_ammo == 940 && std::string(g.name) == "M61A1"); }
    CHECK(guns == 2);
}

// For the rule page: who sits behind whom.
void compare(bool two) {
    const auto fight = [&](int first, int second) {
        double behind[2]{}, lost[2]{};
        for (int n = 0; n < 20; ++n) {
            Simulation sim; miles::map = {};
            const int a = 11 + 4 * n;
            Json units = Json::array({unit(a, first, "BLUE", 0, 0, 0), unit(a + 1, second, "RED", 0.1 * n, two ? 30 : 9, 180)});
            if (two) { units.push_back(unit(a + 2, first, "BLUE", 2, 0, 0)); units.push_back(unit(a + 3, second, "RED", 2 + 0.1 * n, 30, 180)); }
            load(sim, units);
            if (!two) no_shells(sim);
            for (int i = 0; i < (two ? 900 : 400); ++i) {
                run(sim, 1.0, two);
                if (!two) for (int k = 0; k < 2; ++k) {
                    const Entity &me = sim.entities[k], &him = sim.entities[1 - k];
                    const double there = geo::bearing(me, him);
                    if (me.alive && him.alive && geo::distance(me, him) < 3.0 && std::abs(std::remainder(there - me.heading_deg, 360.0)) < 30.0 && std::abs(std::remainder(there - him.heading_deg, 360.0)) < 60.0) behind[k] += 0.05;
                }
            }
            if (two) for (int id = a; id < a + 4; ++id) if (!std::any_of(sim.entities.begin(), sim.entities.end(), [&](const Entity& e) { return int(e.id) == id && e.alive; })) lost[(id - a) % 2] += 0.05;
        }
        std::printf("%d / %d: %s %.2f / %.2f\n", first, second, two ? "2 against 2, lost" : "seconds behind", two ? lost[0] : behind[0], two ? lost[1] : behind[1]);
    };
    fight(EAGLE, FLANKER); fight(999000272, 999000270); fight(EAGLE, 999000273);
}

void nose_and_back() {
    // A Sidewinder needs the target near the nose; the newest can be fired far to the side.
    Simulation sim; miles::map = {}; load(sim, Json::array({unit(1, EAGLE, "BLUE", 0, 0, 0), unit(2, FLANKER, "RED", 0, 6, 180), unit(3, 999000272, "BLUE", 0, 0, 0)}));
    run(sim, 5.0);
    const auto refusal = [&](uint32_t id, double heading, int weapon) {
        Entity& e = at(sim, id);
        e.heading_deg = sim.heading_to(e, at(sim, 2).lon, at(sim, 2).lat) + heading; e.sam_cooldown_sec = 0.0;
        for (auto& w : e.weapon_inventory) if (w.catalogue_id == weapon) return sim.gr017_refusal(e, at(sim, 2), w, Munition::Sam, false);
        return std::string("not carried");
    };
    constexpr int AIM_9M = 1384, AIM_9X = 999000260;
    CHECK(refusal(1, 0, AIM_9M).empty() && refusal(1, 45, AIM_9M) == "needs the target closer to the nose");
    CHECK(refusal(3, 45, AIM_9X).empty() && !refusal(3, 120, AIM_9X).empty());
    // Nobody looks through his own tail.
    Entity& eagle = at(sim, 1);
    const double there = sim.heading_to(eagle, at(sim, 2).lon, at(sim, 2).lat);
    eagle.heading_deg = there + 180.0;
    CHECK(sim.behind_his_back(eagle, at(sim, 2)) && !sim.keeps_eyes_on(eagle, at(sim, 2)));
    eagle.heading_deg = there + 120.0;
    CHECK(!sim.behind_his_back(eagle, at(sim, 2)));
}
} // namespace

int main(int argc, char** argv) {
    if (argc > 1) { compare(false); compare(true); return 0; }
    decisions();
    in_flight();
    who_does_not();
    gun_physics();
    guns();
    of_1941();
    gunners();
    height_and_wingmen();
    heights();
    nose_and_back();
    std::puts("GR-094, GR-096 dogfights: ok");
}
