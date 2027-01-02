#pragma once

#include "../geo.hpp"
#include "assess.hpp"
#include "decision.hpp"
#include "../game_torpedo_wake.hpp"
#include "../game_surface_tactics.hpp"
#include "../game_doctrine.hpp"
#include "../game_strategy.hpp"
#include "../game_firing_arcs.hpp"
#include "../game_route.hpp"
#include "../game_sonobuoys.hpp"
#include "../air_war_settings.hpp"
#include "../protocol.hpp"
#include "../sea_use.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class Coastline;

// GR-030: commands one side. It is given the same picture as a player's client
// and answers with the same orders, so it cannot use anything a player in its
// place would not know. A unit's mission, or else its side's doctrine (GR-038, GR-044),
// says where to go and whom to go after. The rules of engagement (GR-029) say who may be fired on: it never allows
// itself more than its side and units are allowed.
class ComputerCommander {
public:
    static constexpr double THINK_SEC = 5.0;

    // GR-082: whether a report of a contact has reached a unit. Without it everybody knows everything.
    using Knows = std::function<bool(uint64_t unit, uint64_t contact)>;
    std::vector<CommandPacket> think(const SnapshotPacket& picture, bool handed_over_only = false, Knows knows = {});

    // GR-097: the chart, and which ships may hide in a shipping lane. Without it nobody does.
    struct Waters { const SeaUse* use = nullptr; const Coastline* coast = nullptr; std::function<bool(uint64_t)> hides; game_sonobuoys::Habits buoys{}; double highest_drop_m = 0.0; air_war::Settings air_war{}; };
    void set_waters(Waters waters) { waters_ = std::move(waters); }

    bool due(double now) const { return now >= next_think_sec_; }

    std::vector<CommandPacket> protect(const SnapshotPacket& picture, Knows knows = {});

    // What the player should be told about orders given for them.
    std::vector<RoutePacket> take_routes() { return std::exchange(routes_, {}); }
    std::vector<std::string> take_notices() { return std::exchange(notices_, {}); }
    // Why its units do what they do. For the server's log only.
    std::vector<std::string> take_reasons() { return std::exchange(reasons_, {}); }

    std::vector<CommandPacket> hand_over(const SnapshotPacket& picture);

private:
    struct Unit {
        double home_x = 0.0, home_y = 0.0, home_course = 0.0, home_speed = 0.0;
        double cruise_elevation = 0.0;
        double evade_until = -1.0, evade_course = 0.0;
        double withdraw_until = -1.0, withdraw_course = -1.0;
        int last_dp = -1;
        bool dodging = false, evading = false, withdrew = false;  // Used while protecting a player's ship.
        double ordered_course = 0.0, resume_course = 0.0, resume_speed = 0.0, hands_off_until = -1.0;
        RoutePacket resume_route;
        std::vector<uint64_t> resume_follow;
        Station station = Station::AnySide; float station_deg = 0.0f; // GR-089.
        float follow_nm = 0.0f;
        double search_bearing = 0.0;
        double quiet_speed = 100.0; // Just below where the propeller was heard to cavitate.
        double fire_again_sec = -1.0; // While waiting to see what a salvo does.
        std::map<uint8_t, int> salvo_start; // Rounds left of each weapon when the salvo began.
        bool waiting = false, holding = false;
        uint8_t routes_finished = 0;
        uint64_t looking_at = 0; double looking_since = 0.0, heard_bearing = 0.0, heard_at = -1.0;
        bool arrived = false; // Has been where doctrine sends it.
        unsigned leg = 0; // Counts the points of its beat that it has reached.
        std::string course_reason, fire_reason; // GR-081.
        Strategy orders;  // As last seen, without the rules of engagement.
        // GR-097.
        bool fought = false, hiding = false, lane_planned = false, radar_own = false;
        int dp_seen = -1;
        uint64_t told_of = 0; // The first missile of the attack this unit has heard about and answers.
        uint8_t radar_before = 0;
        double speed_before = 0.0;
        double shelled_sec = -1.0, no_missiles_until = -1.0; // GR-125.
        std::vector<std::pair<float, float>> lane_points; // Those added to its route.
        std::vector<SeaUse::Point> beat; // The lane that a patrol sails, or the way to its area.
        size_t beat_at = 0;
        bool beat_known = false, beat_travels = false, beat_back = false;
    };

    // What has been noticed about a contact that nobody has identified. This only
    // decides who is worth a closer look, never who may be fired on.
    struct Evidence {
        double civil_since = -1.0, silent_sec = 0.0, formation_sec = 0.0, looked_sec = 0.0;
        // GR-106.
        double no_ais_sec = 0.0, wrong_way_sec = 0.0, next_chart_sec = 0.0;
        std::optional<double> course;
        bool turned_away = false, off_lane = false, by_signs = false;
        int suspicion = 0; // -1 sounds like a merchant, 1 behaves like a warship.
    };

    // Provisional game values.
    static constexpr double SILENT_SEC = 300.0;          // Merchants do not switch their radar off.
    static constexpr double SILENT_NM = 20.0;            // Near enough that a radar would have been heard.
    static constexpr double FORMATION_SEC = 240.0;       // Merchants do not keep company for long.
    static constexpr double FORMATION_NM = 15.0;
    static constexpr double LOOK_SEC = 600.0;            // An aircraft that has seen nothing by now will not.
    static constexpr double EVADE_SEC = 180.0;
    static constexpr double AIRCRAFT_ALARM_NM = 15.0;    // A missile this close to an aircraft is meant for it.
    static constexpr double QUIET_WITHDRAWAL_KTS = 10.0;
    static constexpr double ALERT_SEC = 300.0;
    static constexpr double UNKNOWN_STANDOFF_NM = 17.0;  // Ships wait here while an aircraft takes a look.
    static constexpr double LEG_SEC = 600.0;             // Time on each leg while keeping a distance.
    static constexpr double SCOUT_STANDOFF_NM = 30.0;
    static constexpr double LOOK_NM = 10.0, LOOK_ALTITUDE_M = 600.0; // Above the haze (GR-021).
    static constexpr double SHIP_STANDOFF_NM = 40.0;
    static constexpr double SUBMARINE_STANDOFF_NM = 10.0;
    static constexpr double SEARCH_RADIUS_NM = 30.0;
    static constexpr double PATROL_LIMIT_NM = 60.0;
    static constexpr double SAFE_NM = 40.0;              // A damaged ship runs until the enemy is this far away.
    static constexpr double SHADOW_NM = 15.0;            // A submarine that may not attack.
    static constexpr double WIRE_KTS = 9.5;             // Slow enough not to break the wire of a torpedo.
    static constexpr double TORPEDO_SHOT = 0.4;          // Part of the torpedo range from which it is worth firing.
    static constexpr int SALVO = 4;
    static constexpr double ROUGH_NM = 1.5;              // A position less certain than this is not worth steering for.
    static constexpr double HEARD_SEC = 900.0;           // Keeps going on a bearing it no longer hears.
    static constexpr double FOLLOW_UP_SEC = 3600.0;      // After this long on a bearing it gives up.
    static constexpr double ARC_MARGIN_DEG = 5.0;        // More than the change of course that is too small to order.
    static constexpr double EVEN_DEG = 2.0;              // Two turns this close are equally long.
    static constexpr double TRAIL_NM = 70.0;             // Somebody looks for whoever fired at us this far out from the ship attacked,
    static constexpr double TRAIL_DEG = 20.0;            // and this far to each side,
    static constexpr double TRAIL_AROUND_NM = 15.0;      // or around the place where he was last seen.
    static constexpr double ANSWERS_NM = 120.0;          // Whoever is this near to the ship attacked helps to look.
    static constexpr double LANE_LOW_KTS = 10.0, LANE_HIGH_KTS = 15.0; // As merchants sail.
    static constexpr double FOUND_OUT_NM = 10.0;         // An enemy this close sees what it is.
    static constexpr double SAME_FIGHT_NM = 60.0;        // Own missiles in the air this near mean a fight.
    static constexpr double ASK_NM = 80.0, ASK_SHIP_NM = 25.0, ASK_AGAIN_SEC = 900.0, ASK_CLOSE_NM = 12.0, ASK_CLOSE_SEC = 120.0; // Who are you? Far enough for time to think.
    static constexpr double ASK_KTS = 700.0;             // Nobody asks what flies like a missile.
    static constexpr double COMPANY_NM = 15.0, COMPANY_KEEP_NM = 4.0; // Ships this near fight together, and this near she stays.
    static constexpr double STATION_NM = 1.5;            // Near enough to a point of the beat to turn for the next.

    double now_ = 0.0, next_think_sec_ = 0.0;
    bool has_scout_ = false; // Somebody on the same mission who can take a look first.
    uint8_t mission_ = 0;
    Strategy task_; // Of the unit being commanded at the moment.
    const TrackState* commanded_ = nullptr; // That unit.
    std::map<uint64_t, int> most_buoys_; // GR-110: passive ones each aircraft came with.
    std::vector<BuoyMark> buoys_; // GR-110: the side's own.
    std::map<uint64_t, Unit> units_;
    std::map<uint64_t, Evidence> evidence_;
    std::vector<const TrackState*> own_, contacts_; // Contacts: those that the unit being commanded knows of.
    std::vector<const TrackState*> all_contacts_;
    Knows knows_;
    Waters waters_;
    std::vector<const TrackState*> own_missiles_;
    void watch_for_fight(const TrackState& unit, Unit& memory);
    void silence(const TrackState& unit, Unit& memory, bool quiet);
    void enter_lane(const TrackState& unit, Unit& memory);
    void leave_lane(const TrackState& unit, Unit& memory, bool in_danger = false);
    bool seek_cover(const TrackState& unit, Unit& memory);
    bool walk_lane(const TrackState& unit, Unit& memory, double speed);
    void listen_to(const TrackState& unit);
    void stream_wire(const TrackState& unit);
    std::vector<const TrackState*> homeward_; // GR-049: aircraft going back to land.
    std::vector<uint64_t> investigated_;
    std::vector<CommandPacket> orders_;
    std::vector<std::string> notices_, reasons_;
    std::vector<RoutePacket> routes_;

    void give_back(const TrackState& unit);

    bool look(const SnapshotPacket& picture);

    void guard_homeward(std::optional<bool> handed_over);

    void take_up(const SnapshotPacket& picture, const TrackState& unit, Unit& memory);

    static double wrap(double course) { course = std::fmod(course, 360.0); return course < 0.0 ? course + 360.0 : course; }
    static double turn(double from, double to) { return std::remainder(to - from, 360.0); }
    static double distance(const TrackState& a, const TrackState& b) { return geo::distance(b, a); }
    static double bearing(double from_x, double from_y, double to_x, double to_y) {
        return wrap(geo::bearing(geo::Place{from_x, from_y}, geo::Place{to_x, to_y}));
    }
    static double bearing(const TrackState& from, const TrackState& to) { return bearing(from.lon, from.lat, to.lon, to.lat); }
    static bool plotted(const TrackState& c) { return c.solution != ContactSolution::BearingOnly; }
    static bool fast(const TrackState& c) { return doctrine::flies(c); }
    static bool shootable(const WeaponState& w) { return w.ammo > 0 && w.ready && (w.weapon_type == 1 || w.weapon_type == 2 || w.weapon_type == 4); }
    static bool armed(const TrackState& unit) {
        return std::any_of(unit.weapons, unit.weapons + unit.weapon_count, shootable);
    }
    static float maximum_speed() { return 1000.0f; } // The server holds an order to what the unit can do.
    static bool torpedo(const TrackState& c) { return c.known_torpedo != 0; }
    bool concerns(const TrackState& c) const;
    bool chased_too_far(const TrackState& unit) const;
    // For the unit being steered: still on its way to the area, or flying ahead of those who are.
    bool travelling_ = false, scouting_ = false;
    bool may_look_ = true; // Doctrine and rules together: at whoever nobody has identified yet.
    const DoctrineStyle& style() const { return task_.style; }
    double cruise_speed(const Unit& memory) const { return style().patrol_kts > 0.0f ? style().patrol_kts : std::max(memory.home_speed, 12.0); }
    // The enemies doctrine lets a unit go after.
    bool quarry(const TrackState& c) const { return style().enemy != EnemyAction::Ignore && game_strategy::about(style(), c.platform_domain) && hostile_vessel(c) && concerns(c); }
    // Something that could be a ship or submarine and still has to be told apart.
    bool unknown_vessel(const TrackState& c) const {
        return plotted(c) && !c.platform_identified && c.affiliation == ContactAffiliation::Unknown &&
            c.platform_domain != PlatformDomain::Air && !fast(c) && !torpedo(c);
    }
    bool hostile_vessel(const TrackState& c) const {
        return plotted(c) && c.affiliation == ContactAffiliation::Hostile &&
            c.platform_domain != PlatformDomain::Air && !fast(c) && !torpedo(c);
    }
    bool hostile_aircraft(const TrackState& c) const {
        return plotted(c) && c.affiliation == ContactAffiliation::Hostile && c.platform_domain == PlatformDomain::Air &&
            !c.is_missile && c.aging == static_cast<uint8_t>(contact_aging::Kind::Aircraft);
    }
    // GR-126 (air_support.cpp): worth sending a fighter to, and how near he goes. Whom he may fire at is another matter.
    bool suspect_aircraft(const TrackState& c) const;
    double closes_to_nm(const TrackState& unit, const TrackState& c, double reach_nm) const;
    template<class Wanted>
    const TrackState* nearest(const TrackState& unit, Wanted wanted) const {
        const TrackState* best = nullptr;
        for (const TrackState* c : contacts_)
            if (wanted(*c) && (!best || distance(unit, *c) < distance(unit, *best))) best = c;
        return best;
    }

    static bool civil_radar(const std::string& name);

    bool in_company(const TrackState& a, const TrackState& b) const;

    void note(const TrackState& c);
    // GR-102.
    struct Asked { double first_sec = 0.0, last_sec = 0.0; uint64_t by = 0; };
    std::map<uint64_t, Asked> asked_;
    void ask_who(const TrackState& unit);
    // GR-106 (investigate.cpp): somebody finds out what a contact is. goes: an own ship or aircraft, zero while nobody can.
    struct Inquiry { double since_sec = 0.0, seen_sec = 0.0; uint64_t goes = 0; bool by_air = false, air_failed = false, for_carrier = false; };
    std::map<uint64_t, Inquiry> inquiries_;
    std::map<uint64_t, double> looked_into_; // In vain, and when.
    static bool is_carrier(const TrackState& unit);
    bool escorts_carrier(const Unit& memory) const;
    bool unanswered(const TrackState& c) const;
    int odd_signs(const TrackState& c, Evidence& e, std::string& why);
    bool may_go(const SnapshotPacket& picture, const TrackState& unit, const TrackState& c, bool handed_over_only);
    void investigate(const SnapshotPacket& picture, bool handed_over_only);
    const Inquiry* inquiry_into(const TrackState& c) const;
    const TrackState* sent_to(const TrackState& unit) const;
    Evidence evidence(const TrackState& c) const;

    int interest(const TrackState& c) const;

    // The unidentified contact most worth a closer look.
    template<class Wanted>
    const TrackState* most_suspicious(const TrackState& unit, Wanted wanted) const {
        const TrackState* best = nullptr;
        if (style().look_first == LookFirst::Nobody || !may_look_) return nullptr;
        for (const TrackState* c : contacts_) {
            if (!unknown_vessel(*c) || !game_strategy::about(style(), c->platform_domain) || !concerns(*c) || !wanted(*c)) continue;
            const int now = interest(*c), before = best ? interest(*best) : -2;
            if (!best || now > before || (now == before && distance(unit, *c) < distance(unit, *best))) best = c;
        }
        return best;
    }

    // Notes a unit's reason when it changes. Its course and its fire have one each.
    void because(const TrackState& unit, doctrine::Stage stage, const char* why, const TrackState* about = nullptr);

    void remember(const TrackState& unit, Unit& memory) const;

    // Orders

    static CommandPacket blank(const TrackState* unit);
    void hold_fire(const TrackState& unit, bool hold);
    void go(const TrackState& unit, double course, double speed, std::optional<double> elevation = {});
    // What was last asked of a unit. The server holds it to what the unit can do,
    // so asking again for more achieves nothing.
    std::map<uint64_t, double> ordered_speed_;
    bool asked_for(const TrackState& unit, double speed) const;

    static WeaponControlStatus allowed(const TrackState& unit, bool submarine = false);
    static double share(const TrackState& unit, double wanted, bool submarine = false);

    bool clear_shot(const TrackState& shooter, const TrackState& target, double weapon_speed) const;

    static bool bears(const TrackState& unit, const WeaponState& w, const TrackState& target);

    void pace_fire(const TrackState& unit, Unit& memory);

    // Aircraft aboard (GR-086)

    struct AirTask { uint64_t target = 0; bool strike = false; double ordered_sec = 0.0, seen_sec = 0.0, lon = 0.0, lat = 0.0; bool look = false, launched = true;
        // GR-125: the target is a base. weapons: what it sets out with for it, until they are gone.
        BasePart part = BasePart::Automatic; unsigned raid = 0; int weapons = 0; double run_sec = -1.0; int runs = 0;
        // GR-126. fuelled: it has met the tanker of its raid.
        enum class Role : uint8_t { Strike, Escort, Tanker, Jammer }; Role role = Role::Strike; bool fuelled = false; double at_tanker_sec = -1.0; };
    std::map<uint64_t, AirTask> air_tasks_; // By aircraft, from the order to launch until it turns for home.
    double next_air_plan_sec_ = 0.0;
    void launch_aircraft(const SnapshotPacket& picture);
    void launch_searchers(const SnapshotPacket& picture);
    bool fly_task(const TrackState& unit);
    bool fly_look(const TrackState& unit, AirTask& task);

    // Mines (GR-129, mines.cpp).
    struct Clearing { geo::Place from, to; uint8_t ordered = 0, now = 0; uint64_t by = 0; };
    std::vector<MineMark> mine_marks_;
    std::map<uint32_t, Clearing> clearing_;   // By the number of the marked area.
    std::map<uint64_t, double> mines_told_;   // When a unit was last told to go on.
    bool works_on_mines(const TrackState& unit);
    bool clear_the_way(const TrackState& unit);
    void mind_controlled();

    // Hostile bases (GR-125, bases.cpp). Where they are is on the chart. All else is what the side itself has sent and seen.
    struct BaseNotes {
        double shot_sec = -1.0, flew_sec = -1.0;                // Somebody near it was fired at; aircraft were seen over it.
        std::array<int, static_cast<size_t>(BasePart::Count)> sent{};      // Own weapons, by the part they were meant for,
        std::array<double, static_cast<size_t>(BasePart::Count)> arrive{}; // and when the last of them were due.
        double again_sec = 0.0, salvo_sec = -1.0;
        int rounds = 0; // How often all of its parts have had enough.
        int& at(BasePart part) { return sent[static_cast<size_t>(part)]; }
        int at(BasePart part) const { return sent[static_cast<size_t>(part)]; }
        double& due(BasePart part) { return arrive[static_cast<size_t>(part)]; }
    };
    struct Shot { uint64_t unit = 0, base = 0; uint8_t weapon = 0; uint32_t before = 0; int count = 0; BasePart part = BasePart::Automatic; double sec = 0.0; };
    struct Raid {
        uint64_t base = 0; double go_by_sec = 0.0; std::vector<uint64_t> strikers; bool under_way = false;
        std::vector<uint64_t> escorts; uint64_t tanker = 0, jammer = 0; double meet_lon = 0.0, meet_lat = 0.0; bool fuelled = false; // GR-126.
    };
    std::vector<const TrackState*> bases_;
    std::map<uint64_t, BaseNotes> base_notes_;
    std::vector<Shot> shots_; // Orders to fire at a base whose outcome is not known yet.
    std::map<uint64_t, geo::Place> flying_; // Own aircraft a moment ago.
    std::vector<uint64_t> leaving_;         // Aircraft aboard that have been told to launch.
    std::map<unsigned, Raid> raids_;
    unsigned last_raid_ = 0;
    bool has_bombers_ = false, has_guided_ = false;
    void note_bases(const SnapshotPacket& picture);
    static air_war::Bases rule_for_bases(const TrackState& unit);
    bool may_attack_base(const TrackState& unit, const Strategy& orders, const TrackState& base) const;
    bool base_shoots(const TrackState& base) const;
    int still_wanted(const TrackState& base, BasePart part) const;
    enum class Attack : uint8_t { Missiles, GuidedBombs, FreeBombs, LightWeapons };
    std::optional<BasePart> part_to_attack(const TrackState& base, Attack with, bool careful);
    void count_sent(uint64_t base, BasePart part, int weapons, double arrives_sec);
    std::pair<const TrackState*, BasePart> base_to_attack(const TrackState& from, const Strategy& orders, Attack with, const std::function<bool(const TrackState&)>& reached);
    void fire_at_bases(const TrackState& unit, Unit& memory);
    void shell_base(const TrackState& unit, Unit& memory);
    bool go_and_shell(const TrackState& unit, const Unit& memory);
    double shelling_reach(const TrackState& unit) const;
    void launch_strike(const SnapshotPacket& picture, const TrackState& host);
    void launch_interceptors(const SnapshotPacket& picture, const TrackState& host);
    void launch_raid(const SnapshotPacket& picture, const TrackState& host);
    std::vector<const AircraftAboard*> ready_aboard(const SnapshotPacket& picture, const TrackState& host, const std::function<bool(const AircraftAboard&)>& wanted) const;
    bool fly_raid(const TrackState& unit, AirTask& task);
    bool order_home(const TrackState& unit, const char* why);
    void mind_raids();
    // What flies with a strike, and patrols (GR-126, air_support.cpp).
    struct Tanker { const AircraftAboard* plane = nullptr; const TrackState* host = nullptr; geo::Place meet; };
    std::vector<const TrackState*> hosts_; // Own ships and bases with aircraft.
    std::map<uint64_t, uint64_t> after_, after_before_; // Who goes after which hostile aircraft, in this round of thinking.
    std::map<uint64_t, double> no_patrol_until_, threatened_sec_;
    static bool is_fighter(const AircraftAboard& a);
    void order_launch(const AircraftAboard& a, unsigned raid, const AirTask& task, const std::string& what);
    std::optional<Tanker> find_tanker(const SnapshotPacket& picture, const TrackState& host, geo::Place target, const AircraftAboard& thirsty) const;
    double with_tanker_nm(const Tanker& tanker, const TrackState& host, const AircraftAboard& a) const;
    void support_raid(const SnapshotPacket& picture, const TrackState& host, unsigned number, const Tanker* tanker, geo::Place target, double& last_min);
    void keep_patrol(const SnapshotPacket& picture, const TrackState& host);
    bool fly_escort(const TrackState& unit, AirTask& task);
    bool fly_jammer(const TrackState& unit, AirTask& task);
    const TrackState* charge_of(const TrackState& unit, const Raid& raid) const;
    bool fly_tanker(const TrackState& unit, AirTask& task);
    bool meet_tanker(const TrackState& unit, AirTask& task);
    bool fly_patrol(const TrackState& unit, Unit& memory);
    bool go_after(const TrackState& unit, const TrackState& around, double within_nm);
    bool take_fuel_near(const TrackState& unit);

    // Movement

    void steer(const TrackState& unit, Unit& memory);

    bool survive(const TrackState& unit, Unit& memory);

    const TrackState* missile_at_aircraft(const TrackState& unit) const;

    bool evade_missile(const TrackState& unit, Unit& memory);

    double clear_of_others(const TrackState& unit, double course) const;

    const TrackState* incoming_missile(const TrackState& unit) const;

    bool evade_torpedo(const TrackState& unit, Unit& memory);

    double course_to_range(const TrackState& unit, const TrackState& c, double wanted_nm, double speed) const;

    std::optional<double> own_bearing(const TrackState& unit, const TrackState& c) const;
    static bool rough(const TrackState& c);
    std::optional<double> line_to(const TrackState& unit, Unit& memory, const TrackState& c) const;
    double course_to_look(const TrackState& unit, Unit& memory, const TrackState& c, double wanted_nm, double speed) const;
    std::optional<double> still_looking(const TrackState& unit, Unit& memory) const;

    double unmask(const TrackState& unit, const Unit& memory, const TrackState& target, double course, bool answers = false) const;
    bool can_answer(const TrackState& unit, const TrackState& enemy) const;

    void hold_station(const TrackState& unit, Unit& memory, double speed, std::optional<double> elevation = {});

    bool back_on_route(const TrackState& unit, const Unit& memory);

    void start_route(const TrackState& unit, double speed);

    bool saves_itself(const TrackState& unit, Unit& memory);
    bool keep_company(const TrackState& unit, Unit& memory);
    static CommandPacket follow_order(const TrackState& unit, const Unit& memory);

    void patrol(const TrackState& unit, Unit& memory, double speed);

    static game_surface_tactics::Aggressiveness aggressiveness(const TrackState& unit);
    bool fight(const TrackState& unit, const TrackState& enemy);
    void lay_buoys(const TrackState& unit);
    bool stay_with_group(const TrackState& unit, const TrackState& enemy);

    void sail(const TrackState& unit, Unit& memory);

    bool cross_bearing(const TrackState& unit, double speed, std::optional<double> depth = {});

    bool hunt_submarine(const TrackState& unit, const Unit& memory);
    bool fair_game(const TrackState& unit, const TrackState& c) const;

    void stalk(const TrackState& unit, Unit& memory);

    void fly(const TrackState& unit, Unit& memory);

    // An attack that has to be answered: the direction the missiles came from, and once an enemy ship has been found
    // there, where it was last. It stands until that ship is seen to sink or the unit gets other orders.
    struct Trail {
        uint64_t missile = 0, scout = 0, enemy = 0;
        double x = 0.0, y = 0.0, bearing_deg = 0.0, alarm = 0.0, seen_x = 0.0, seen_y = 0.0;
        bool back = false; // The aircraft has been to the end of the line and searches it the other way.
        int legs = 0;      // K3: how often it has turned without finding anybody. The search widens with it.
        uint64_t launched = 0; double launched_sec = 0.0; // K2: sent up to search.
        // Out to one side of the line, then to the other, each time farther from it.
        double aside_deg() const { const int n = std::min(legs, 6); return (n % 2 ? 1.0 : -1.0) * ((n + 1) / 2) * TRAIL_DEG; }
        double widest_deg() const { return (std::min(legs, 6) + 1) / 2 * TRAIL_DEG; }
        double around_nm() const { return TRAIL_AROUND_NM * (1.0 + 0.5 * std::min(legs / 6, 6)); }
    };
    std::vector<Trail> trails_; // One for each fight.
    std::vector<uint64_t> sunk_; // Enemies known to have gone down.
    Trail* trail_of(const TrackState& unit, const Unit& memory);
    const TrackState* enemy_on(Trail& trail, const TrackState& unit);
    const TrackState* suspect_on(const Trail& trail, const TrackState& unit) const;
    bool pursue_attacker(const TrackState& unit, Unit& memory);
    void note_attack(const TrackState& unit, Unit& memory);
    bool find_attacker(const TrackState& unit, Unit& memory);
};
