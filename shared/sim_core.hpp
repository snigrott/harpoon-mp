#pragma once
#include <variant>
#include "air_war_settings.hpp"
#include "geo.hpp"
#include "air_use.hpp"
#include "fire_control_settings.hpp"
#include "torpedo_settings.hpp"
#include "weapon_settings.hpp"
#include "entity.hpp"
#include "doctrine/civilians.hpp"
#include "doctrine/dogfight.hpp"
#include "naming.hpp"
#include "game_victory.hpp"
#include "game_civilians.hpp"
#include "game_sinking.hpp"
#include "game_track_management.hpp"

class SeaUse;

enum class TickPhase : uint8_t {
    Clock, Orders, PlatformMovement, PlannedActions, DetectionAndContacts,
    ReactionActions, WeaponResolution
};

enum class ContactProcessingPhase : uint8_t {
    DetectionAndEvidence, IndividualPlatformKnowledge, SideKnowledgeAndFusion, TrackManagement
};

// The game itself. The class is declared here; what it does is in sim/, one file for each
// part of the game, in the order of a turn (GR-014). Put new code in the part it belongs to, never here.
class Simulation {
public:
    // The most recent completed tick's phase order, for regression diagnostics.
    std::vector<TickPhase> last_tick_phases;
    std::function<void(TickPhase)> on_phase; // For tests (#16): called as each phase begins. It must not change anything.
    std::vector<ContactProcessingPhase> last_contact_phases;
    std::vector<ActiveSonarEmitter> active_sonar_emissions;

    double sim_time = 0.0;
    std::shared_ptr<const SeaDepths> sea_depths; // GR-046. Set by the server, as the coastline.
    std::shared_ptr<const Coastline> coastline; // Set by the server; empty when there is no map.
    std::shared_ptr<const AirUse> air_routes; // GR-099. The same.
    std::shared_ptr<const SeaUse> sea_use; // GR-097. Set by the server, as the coastline. For skippers and commanders only.
    geo::Chart chart() const { return {map_center_lat, map_center_lon}; }
    double map_center_lat = 0.0;
    game_visual::Conditions sighting; // GR-021 light, visibility and clouds.
    double map_center_lon = 0.0;
    bool trace_contact_pipeline = false; // Authoritative server log only.

    // Optional scenario game modifiers. No real-world propagation inference.
    double game_radar_visibility_scale = 1.0;
    double game_radar_visibility_limit_nm = std::numeric_limits<double>::infinity();
    // Zero disables the optional surface-only gameplay horizon.
    double game_surface_horizon_scale_nm = 0.0;
    int sea_state = 0;
    // D3: optional scenario abstractions, not physical weapon-effect models.
    bool search_and_rescue = false;
    struct SurvivorGroup {
        uint32_t origin_id = 0;
        Side side = Side::Neutral;
        double lon = 0.0, lat = 0.0;
        uint32_t helper_id = 0;
        double alongside_since = -1.0;
        bool recovered = false;
    };
    std::vector<SurvivorGroup> survivors;
    struct ScriptedDamage { double time_sec = 0.0; uint32_t target_id = 0; double points = 0.0; bool applied = false; };
    std::vector<ScriptedDamage> scripted_special_damage;
    std::optional<double> wind_from_deg; // GR-057. Without a direction it is calm.
    double wind_kts = 0.0;
    game_sonar::Conditions sonar_conditions; // GR-022.
    // When each platform's sonars held each target, for the alerted-operator
    // bonus and for classification. Observer first, then target.
    struct SonarMemory {
        double first_sec = -1.0, last_sec = -1.0;                 // Any sonar.
        double passive_first_sec = -1.0, passive_last_sec = -1.0; // Listening only.
    };
    std::map<std::pair<uint32_t, uint32_t>, SonarMemory> sonar_memory;
    ThermalLayer thermal_layer = ThermalLayer::None;
    static constexpr double CONTACT_HEIGHT_VALID_SEC = 60.0;
    GameHorizonCatalog game_horizon_catalog;
    GameSensorEnvironment game_sensor_environment;
    std::deque<Entity> entities; // Appending preserves references to existing entities.
    std::vector<std::string> event_log;
    std::string last_event_line;
    std::string blue_client_event_line;
    std::string red_client_event_line;
    std::string neutral_client_event_line;
    struct SideEvent {
        uint64_t sequence = 0;
        std::string text;
        bool routine = false; // GR-070: not for the player.
    };
    std::map<Side, std::deque<SideEvent>> client_event_history;
    std::map<Side, uint64_t> next_client_event_sequence;
    static constexpr size_t CLIENT_EVENT_HISTORY_LIMIT = 1000; // A turn may last a while (GR-065).
    static constexpr size_t ROUTINE_EVENT_LIMIT = 200;
    std::map<Side, size_t> routine_events;

    // One line per contact for the server console: how far each contact has
    // progressed, and what is still missing. Server-only, and like the lineage
    // below it names a platform only after the side has identified it.
    struct ContactProgress {
        Side side = Side::Neutral;
        uint32_t track_number = 0;
        ContactAffiliation affiliation = ContactAffiliation::Unknown;
        std::string text;     // CONTACT 01 > SKUNK 01 > SS Neverskink (NEUTRAL)
        std::string evidence; // Sensor families currently held, e.g. "radar, visual"
    };

    const std::deque<SideEvent>& events_for_side(Side side) const {
        const auto it = client_event_history.find(side);
        if (it != client_event_history.end()) return it->second;
        static const std::deque<SideEvent> empty;
        return empty;
    }

    uint32_t next_id = 1;
    uint32_t next_blue_contact_number = 1;
    uint32_t next_red_contact_number = 1;
    uint32_t next_neutral_contact_number = 1;
    ContactDesignationCatalog contact_designators;
    std::map<uint32_t, SideContact> blue_contacts;
    std::map<uint32_t, SideContact> red_contacts;
    std::map<uint32_t, SideContact> neutral_contacts;
    // Side -> observing platform -> target. Each platform owns its own sensor
    // log; SideContact remains the fused side-level picture published to clients.
    PlatformEvidenceStore platform_contacts;
    PlatformEvidenceLogs drone_records; // GR-043: what vehicles noted while nobody could hear them. No side knows it yet.

    std::string load_error;
    int own_records = 0; // Of the database: how many are the player's own (player_folder.hpp).

    // Deterministic, so a replay with the same orders gives the same result.
    uint32_t damage_rolls = 0;
    uint32_t defence_rolls = 0;
    std::map<Side, Doctrine> side_doctrine; // GR-029.
    std::map<Side, Strategy> side_strategy; // GR-038.
    std::map<Side, std::vector<Mission>> missions; // GR-044.
    game_strategy::Catalog doctrines; // Those a scenario may name.
    std::string scenario_title, scenario_description;
    std::map<Side, std::string> briefings;
    std::map<Side, std::map<Side, ContactAffiliation>> relations; // How a side regards ships it has identified.
    std::map<Side, std::vector<SunkMarker>> sunk; // GR-079: what each side knows to be destroyed.
    std::map<Side, std::set<uint32_t>> attackers; // Identified ships that attacked a side, which does not forget them.

    std::set<std::pair<uint32_t, uint32_t>> passing_close;

    // GR-050: aircraft aboard.
    struct Stowed {
        Entity unit; uint32_t host_id = 0; game_air_operations::Work work; bool held = false; // Held: something keeps it from leaving.
        bool on_deck() const { return work.status >= game_air_operations::Status::Alerting; } // PROVISIONAL: the others are in the hangar.
    };
    std::vector<Stowed> aboard;               // Not in entities: nothing can see or hit them there.
    std::map<uint32_t, Entity> as_loaded;     // For new stores.
    struct Departure { Entity unit; double at_sec = 0.0; }; // GR-099.
    std::vector<Departure> departures;        // Not in entities before their time.
    std::set<uint32_t> civil_flights;         // They leave the map at the end of their route.
    std::vector<std::pair<uint32_t, uint32_t>> landed; // During this tick: aircraft, host.
    uint32_t next_blue_base_number = 1, next_red_base_number = 1, next_neutral_base_number = 1; // GR-052.
    std::shared_ptr<const LandHeights> land_heights; // Set by the server, as the coastline.
    mutable std::shared_ptr<LandSight> land_sight;   // Made from both when first needed.
    mutable std::pair<const void*, const void*> land_sight_of{};

    // GR-069: aiming a gun at a ship or a base.
    struct GunAim {
        game_gunnery::Aim aim = game_gunnery::Aim::None;
        double visibility = 100.0;
        bool land_clutter = false;
        std::string refusal;
        bool possible() const { return aim != game_gunnery::Aim::None; }
    };
    // GR-073: what each side sees and hears of gunfire.
    std::map<Side, map_effect::Queue> map_effects;
    std::map<Side, map_effect::FireLog> own_fire, enemy_fire;

    // What a weapon must be rated for to reach this unit.
    static const char* target_domain(const Entity& e) { return e.land_base ? "land" : domain_name(e.vertical.domain); }

    // Harpoon V 5.3: a director transmits, and can be intercepted, only while
    // it controls a weapon.
    static constexpr double DIRECTOR_EMISSION_HOLD_SEC = 20.0;

    std::map<Side, int> satellite_links; // GR-043: how many vehicles can use one at a time. No entry, no limit.

    struct LinkCheck { game_unmanned::Link via = game_unmanned::Link::None; bool jammed = false; };
    bool control_link(const Entity& e) const { return check_link(e).via != game_unmanned::Link::None; }

    // GR-041. Sides without a player keep their own ships off the shore.
    std::set<Side> unattended;

    // Network receipt only stages a copy. State is changed at the next valid tick.
    static constexpr size_t MAX_PENDING_ORDERS = 512;
    size_t pending_order_count() const { return pending_orders.size() + planned_actions.size(); }
    // Ask for a repeatable game before loading its scenario. The seed is known only to the
    // server: whoever knows it could tell which handles belong together.
    void use_seed(uint64_t seed) { chosen_seed = seed; }
    uint64_t seed() const { return game_seed; }

    order_log::Log player_orders;

    const Entity* own_unit(Side side, uint32_t id); // Null: not one of the side's, or gone.
    SnapshotPacket build_snapshot(Side viewer_side) const {
        return build_snapshot_impl(viewer_side, false);
    }

    SnapshotPacket build_debug_truth_snapshot() const {
        return build_snapshot_impl(Side::Neutral, true);
    }

    // Pure SONAR geometry result/helper is public so deterministic geometry
    // regression tests can validate it without reaching through simulation state.
    using SonarBearingFix = game_side_knowledge::SonarBearingFix;
    static SonarBearingFix select_sonar_bearing_fix(
        const std::vector<SonarObservation>& source, double now_sec) {
        return game_side_knowledge::select_sonar_bearing_fix(source, now_sec);
    }

    // ---- The turn: sim/turn.cpp ----
    std::vector<ContactProgress> contact_progress() const;
    std::vector<std::string> contact_lineage_diagnostics() const;
    void queue_side_event(Side side, const std::string& text);
    void log_event(const char* fmt, ...);
    void log_side_sensor_event(Side viewer_side,
                               const std::string& client_message,
                               const std::string& server_message);
    void tell_damage(const Entity& e, const char* category, const std::string& text);
    void side_weapon_event(Side side, const std::string& text);
    void tick(double dt_sec);
    void print_debug_telemetry() const;

    // ---- Setup: sim/setup.cpp ----
    Simulation();
    static game_air_operations::Load load_of(const Entity& e);
    void read_air_operations(Entity& e, const nlohmann::json& record, const nlohmann::json& attrs, const nlohmann::json& unit, bool starts_aboard);
    void settle_aircraft();
    void restock(Entity& e);
    void chart_bases();
    void use_land_heights(std::shared_ptr<const LandHeights> map);
    bool land_between(const Entity& a, const Entity& b) const; // GR-120.
    bool land_stops_sound(geo::Place a, geo::Place b) const;   // GR-022.
    const LandSight& sight_over_land() const;
    static std::vector<std::string> load_nationalities(const std::filesystem::path& path);
    static std::filesystem::path project_root_of(const std::filesystem::path& scenario_path);
    bool load_scenario(const char* scenario_json_path, const std::filesystem::path& data_project_root = {});
    bool load_scenario_json(nlohmann::json root, const std::filesystem::path& project_root);
    static void require_default_loadout(const nlohmann::json& unit);
    static nlohmann::json with_loadout(nlohmann::json record, const nlohmann::json& unit);
    static void load_employment_data(WeaponInventoryItem& item, const nlohmann::json& ga,
            const nlohmann::json& fire_control, const std::map<int, nlohmann::json>& weapons, bool);
    static MunitionProfile read_payload(const nlohmann::json& payload, const std::map<int, nlohmann::json>& weapons);
    static bool has_gr017_employment(const WeaponInventoryItem& item, bool has_launch_performance);
    void use_sea_depths(std::shared_ptr<const SeaDepths> map);

    // ---- Orders: sim/orders.cpp ----
    void reject_out_of_action(const Entity& ship, const WeaponInventoryItem& weapon);
    void order_follow(Entity& e, const CommandPacket& cmd);
    void set_computer_command(Entity& e, bool on);
    void order_ram(Entity& ship, uint64_t handle);
    bool order_route(Side side, const RoutePacket& order, bool by_computer = false);
    Mission* find_mission(Side side, uint8_t id);
    Strategy& orders_for(Side side, uint8_t mission);
    bool order_strategy(Side side, const StrategyPacket& order);
    void follow_orders(Side side);
    void follow_orders(Entity& e);
    void order_emcon(Entity& e, DoctrineField field, EmconModeOrder order);
    void order_flight_speed(Entity& e, double knots, bool tell = true);
    void order_refuel(Entity& e, const CommandPacket& cmd);
    void order_aircraft(Side side, const CommandPacket& cmd);
    void order_patrol(Side side, const CommandPacket& cmd);
    void order_group(Side side, const CommandPacket& cmd);
    // GR-098. By side and number. suggested: by the game, and changed by it while the group is put together.
    struct GroupName { std::string name; bool suggested = true; int kind = -1; uint64_t tries = 0; };
    std::map<std::pair<Side, uint8_t>, GroupName> group_names;
    naming::Catalog group_words;
    void name_groups(Side side);
    // GR-111.
    naming::CallsignRules callsign_rules;
    std::map<Side, uint64_t> mission_tries; // So that each suggestion differs.
    std::vector<Entity*> units_of(Side side);
    naming::Tradition tradition_of(Side side);
    std::string mission_name(Side side);
    std::string callsign_for(const Entity& e, const std::string& wanted);
    void give_callsigns();
    void steer_to_radar(Entity& missile, double dt_sec); // GR-115.
    void burst_over_radar(Entity& missile, Entity& target);
    bool hears_radar(const Entity& missile, const Entity& target) const;
    void lead_salvos(); // GR-116.
    // GR-124.
    struct HeldOrder { Side side = Side::Neutral; uint32_t unit_id = 0; std::variant<CommandPacket, RoutePacket> order; uint64_t order_id = 0; };
    bool holds_orders = false; // Of the scenario.
    std::vector<HeldOrder> held_orders;
    void find_drowned_radios();
    bool cut_off(const Entity& unit) const;
    bool hold_order(Side side, uint32_t unit_id, const std::variant<CommandPacket, RoutePacket>& order, uint64_t order_id);
    void deliver_held_orders();
    // GR-123.
    game_jamming::Settings jamming_rules;
    std::vector<uint32_t> jammers_on;
    std::vector<game_jamming::Lane> chaff_lanes;
    std::vector<game_jamming::Lure> lures;
    bool jams_radars(const Entity& e) const;
    double radar_noise(const Entity& radar, std::optional<double> course_deg) const;
    bool chaff_between(const Entity& radar, const Entity& target) const;
    void order_jamming(Entity& unit, const CommandPacket& cmd);
    void mind_jamming(double dt_sec);
    void distract_missiles();
    bool takes_the_lure(Entity& missile, const Entity& ship);
    // GR-117.
    strikes::Settings strike_rules;
    air_war::Settings air_war_rules; // GR-125.
    BasePart part_to_hit(const Entity& base, BasePart wanted, bool cuts_runways = true) const;
    void strike_part(Entity& base, BasePart part, double damage_dp, const char* with, game_critical_hits::Source source);
    bool hits_part(const Entity& weapon, const Entity& base, BasePart part, double cep_m) const;
    void land_on_base(Entity& missile, Entity& base);
    void repair_bases();
    // GR-118.
    struct FallingBombs { Entity bomb; int count = 0; double lands_sec = 0.0, cep_m = 0.0, damage_dp = 0.0; BasePart part = BasePart::Automatic; strikes::BombKind kind = strikes::BombKind::Free; double fall_sec = 0.0; };
    std::vector<FallingBombs> falling_bombs;
    bool order_bombs(Entity& plane, const Entity& target, WeaponInventoryItem* weapon, int count, BasePart part, bool automatic);
    std::optional<double> mind_bombs(Entity& plane);
    double drop_distance_nm(const Entity& plane, strikes::BombKind kind, double farthest_nm) const;
    double pilots_cep_m(const Entity& plane, const Entity& target) const;
    void drop_bombs(Entity& plane, const Entity& target, WeaponInventoryItem& weapon);
    void strafe(Entity& plane, Entity& target);
    void fragments(Entity& target, int hits, std::vector<std::string> report); // GR-115, GR-122.
    void land_bombs();
    void steer_seeker_missile(Entity& missile, double dt_sec);
    void order_tube(Side side, const CommandPacket& cmd); // GR-114.
    std::string tube_refusal(const Entity& ship, const WeaponInventoryItem& weapon) const;
    WeaponInventoryItem* weapon_in_slot(Entity& unit, uint8_t slot);
    void order_callsign(Side side, const CommandPacket& cmd);
    // GR-112.
    game_victory::Rules victory;
    std::vector<game_victory::Unit> roster; // All units at the start.
    std::optional<game_victory::Result> outcome;
    double judged_sec = 0.0;
    void read_victory(const nlohmann::json& scenario);
    void judge_victory();
    std::map<uint32_t, std::string> roster_names() const;
    void apply_helm_order(Entity& ship, const CommandPacket& cmd);
    bool queue_command(Side side, const CommandPacket& cmd, uint64_t order_id = 0);
    void take_orders();
    bool give_order(Side side, const CommandPacket& cmd);
    bool give_route(Side side, const RoutePacket& route);
    bool give_strategy(Side side, const StrategyPacket& order);

    // ---- Movement: sim/movement.cpp ----
    static void update_speed_limit(Entity& e);
    double speed_limit_kts(const Entity& e, bool lookout = true) const;
    double sea_limit_kts(const Entity& e) const;
    void pound(Entity& e, double dt_sec);
    void check_collisions();
    void follow_ram(Entity& e);
    bool followed_motion(const Entity& e, uint32_t id, game_follow::Motion& motion);
    void follow_others(Entity& e);
    void keep_formations();
    void replace_guide(Entity& lost);
    bool follows(const Entity& e, uint32_t id, int depth = 0);
    void hold_joined(Entity& e, double dt_sec);
    void follow_route(Entity& e, double dt_sec);
    void pass_point(Entity& e);
    void carry_out_point(Entity& e);
    void set_route_speed(Entity& e, double knots);
    void end_hold(Entity& e, bool resume);
    void circle_point(Entity& e);
    void circle(Entity& e, double lon, double lat, double radius);
    static double waypoint_reach_nm(const Entity& e, double dt_sec);
    void handle_ship(Entity& e, double dt_sec);
    void run_battery(Entity& e, double dt_sec);
    void obey_depth_limit(Entity& e);
    static double heading_to(const Entity& from, double lon, double lat);
    std::optional<double> shore_between(geo::Place from, geo::Place to) const;
    double sea_room_nm(double x, double y, double course_deg, double reach_nm) const;
    std::optional<DepthBand> water_at(geo::Place at) const;
    double water_depth_m(double lon, double lat) const;
    void mind_sea_floor(Entity& e, bool under_way = true);
    double room_nm(const Entity& e, double course_deg, double reach_nm, bool mines = true) const;
    void get_underway(Entity& e);
    void keep_lookout(Entity& e);
    void meet_shore(Entity& e, double from_x, double from_y);
    bool ashore(const Entity& e) const;

    // ---- Flight: sim/flight.cpp ----
    static double altitude_of(const Entity& e);
    double flight_turn_rate(const Entity& e) const;
    double ordinary_turn_g(const Entity& e) const;
    double turn_hard(Entity& e, double course_deg, double dt_sec);
    static bool is_fighter(const Entity& e, bool armed);
    std::vector<doctrine::Opponent> opponents_of(const Entity& e) const;
    bool mind_dogfight(Entity& e);
    // GR-096.
    static double turn_g(const Entity& e);
    bool behind_his_back(const Entity& pilot, const Entity& other) const;
    bool keeps_eyes_on(const Entity& pilot, const Entity& other) const;
    game_vertical_motion::Limits climb_limits(const Entity& e) const;
    void trade_height(Entity& e, bool fights, double dt_sec);
    void mind_gun(Entity& e);
    void mind_gunners(Entity& e);
    void hit_by_shells(Entity& target, int hits, const game_air_gun::Gun& gun);
    static double lost_share(const Entity& aircraft);
    double turn_kept(const Entity& e, double g) const;
    void mind_damage(Entity& e);
    double turn_radius_nm(const Entity& e) const;
    bool steers_clear(const Entity& e) const;
    void handle_aircraft(Entity& e, double dt_sec);
    int aboard_count(uint32_t host_id) const;
    bool can_land(const Entity& e, const Entity& host) const;
    double deck_wind_at(double course_deg, double speed_kts) const;
    double deck_wind(const Entity& ship) const;
    double best_deck_wind(const Entity& ship) const;
    double into_wind(const Entity& ship) const;
    static bool can_turn_for_flying(const Entity& ship);
    void mind_flight_deck(Entity& ship);
    const Entity* choose_base(const Entity& e) const;
    void mind_fuel(Entity& e);
    void return_to(Entity& e, const Entity& host, const char* why);
    void stop_returning(Entity& e);
    static bool can_give_fuel(const Entity& e, const Entity& ship);
    void refuel(Entity& e);
    void take_fuel(Entity& e);
    static int safe_sea_state(const Entity& host, const game_flight::Spec& aircraft, bool landing);
    void fly_home(Entity& e);
    Stowed* find_aboard(uint32_t id);
    std::string launch_refusal(const Stowed& s, const Entity& host) const;
    void keep_watch(const Entity& host);
    void run_air_operations();
    void run_air_patrols();
    void run_air_patrol(Side side, const Entity::AirPatrol& patrol);
    static void take_patrol_station(Entity& e);
    static double patrol_minutes_left(const Entity& e);
    double next_patrol_sec = 0.0;
    void take_off(const Stowed& s, const Entity& host);
    void recover_aircraft();
    // GR-102, sim/hailing.cpp.
    struct Call { Side side; uint32_t speaker_id, target_id; std::string name; double asked_sec, answer_sec; bool heard = false, done = false; };
    std::vector<Call> calls;
    std::map<std::pair<Side, Side>, double> shots; // The first one, by who fired and at whom.
    std::map<Side, std::string> side_names;
    std::map<Side, std::string> play_styles; // GR-104: only for people to read.
    game_sonobuoys::Settings buoy_settings; // GR-110, with the rest down to ping_nm.
    game_sonobuoys::Habits buoy_habits;
    std::vector<game_sonobuoys::Buoy> buoys;
    uint32_t next_buoy = 1;
    Entity buoy_ear{}; // Stands for one buoy after another while it listens.
    std::map<uint32_t, double> ping_nm; // How near the buoy is that a boat runs from.
    detectors::Settings detector_settings; // GR-108, GR-109.
    // GR-113, sim/mines.cpp.
    game_mines::Settings mine_rules;
    std::map<int, game_mines::Type> mine_types; // By catalogue number.
    std::vector<game_mines::Field> minefields;
    std::map<std::pair<uint32_t, uint32_t>, double> sailed_in_field; // By unit and field: miles since the last attack.
    uint32_t next_field = 1, mine_throws = 0;
    struct MineAttack { uint32_t unit, field; size_t line; geo::Place at; };
    std::vector<MineAttack> mine_attacks; // Of this step.
    void set_off_mines();
    const game_mines::Type* mine_type(int id) const;
    game_mines::Field* find_field(uint32_t id);
    void read_mine_records(const std::filesystem::path& root, const std::map<int, nlohmann::json>& weapons);
    void read_mines_aboard(Entity& e, const nlohmann::json& attrs, const nlohmann::json& unit) const;
    void read_minefields(const nlohmann::json& root);
    // GR-129.
    std::map<int, MunitionProfile> mine_payloads; // Of torpedo mines, by record.
    std::vector<Entity> mine_torpedoes;           // Released in this step.
    void read_mine_jobs(Entity& e, const nlohmann::json& unit) const;
    void mind_mine_jobs(Entity& e);
    void mine_job_over(Entity& e, bool done);
    void launch_mobile_mines(Entity& e);
    void release_from_mine(const Entity& target, const game_mines::Field& f, geo::Place at, double dice);
    void switch_field(Side side, uint32_t id, bool on);
    void mind_stations();
    uint32_t add_field(game_mines::Field f);
    void order_mines(Entity& e, const CommandPacket& cmd);
    void stop_laying(Entity& e, const char* why);
    void mind_laying(Entity& e);
    double own_field_ahead_nm(const Entity& e, double course_deg, double reach_nm) const;
    // GR-127, sim/minesweeping.cpp.
    game_mines::SweepRules sweep_rules;
    std::vector<game_mines::Lane> mine_lanes;
    std::vector<game_mines::Area> mine_areas;
    uint32_t next_mine_mark = 1;
    const game_mines::Lane* find_lane(uint32_t id) const;
    void read_passages(const nlohmann::json& field, Side side);
    void mark_mines(Side side, const CommandPacket& cmd);
    bool can_tell_side(const Entity& e) const;
    void note_mine(const Entity& finder, geo::Place at);
    void report_mines();
    std::vector<game_mines::Box> mined_places(const Entity& e) const;
    std::optional<double> mined_at(const Entity& e, const game_mines::Box& box, geo::Place here, geo::Place there, double margin_nm) const;
    struct MineCourse { double course_deg = 0.0; bool in_lane = false, turns = false, waits = false; }; // waits: no way round, and no lane yet.
    MineCourse course_clear_of_mines(const Entity& e, double wanted_deg) const;
    bool mines_known() const { return !minefields.empty() || !mine_areas.empty(); }
    double lane_share(const game_mines::Field& f, size_t line, geo::Place at) const;
    double sweep_limit_kts(const Entity& e) const;
    double stream_sec(const Entity& e, uint8_t gear) const;
    void order_sweep(Entity& e, const CommandPacket& cmd);
    void place_run(game_mines::Sweeping& work) const;
    void begin_run(Entity& e);
    void end_sweep(Entity& e, const std::string& why);
    void finish_pass(Entity& e);
    void mind_sweeping(Entity& e, double dt_sec);
    void work_on_mine(Entity& e);
    bool hunts_here(const Entity& e, geo::Place at) const;
    void find_by_sonar(Entity& e, const game_mines::Field& f, size_t line, geo::Place at);
    void sail_among_mines(Entity& e, geo::Place from);
    void attack_by_mine(Entity& e, game_mines::Field& f, size_t line, geo::Place at);
    std::map<std::pair<uint32_t, uint32_t>, double> magnetic_told;
    game_hailing::Settings hailing;
    bool may_be_asked(const SideContact& contact) const;
    const Entity* speaker_for(Side side, uint32_t told, const SideContact& contact) const;
    void ask_identity(Side side, const CommandPacket& cmd);
    bool within_voice(const Entity& from, const Entity& to) const;
    void note_shot(Entity& shooter, const Entity& target);
    bool knows_of_fight(const Entity& e, Side with) const;
    void invent_identity(Entity& e) const;
    std::string true_identity(const Entity& e, bool by_voice = false) const;
    std::string identity_of(Entity& e, bool false_one, bool by_voice = false) const;
    // GR-103, sensors/transponder.cpp.
    std::optional<int> scenario_year;
    double next_signals_sec = 0.0;
    bool has_transponder(const Entity& e) const;
    game_hailing::Answer transponder_sends(const Entity& e) const;
    bool receives_signal(const Entity& from, const Entity& by) const;
    void receive_signals();
    void drop_buoy(Entity& aircraft, BuoyKind kind); // GR-110, with the next two.
    void mind_buoys();
    void hear_through_buoys(Side side, const Entity& target, const std::vector<ActiveSonarEmitter>& emissions, game_sensor_evidence::FreshObservations& fresh);
    void feel_for_steel(const Entity& aircraft, const Entity& target, double range_nm, game_sensor_detection::PairDetections& detected); // GR-108.
    void look_for_heat(const Entity& observer, const Entity& target, double range_nm, const GameDetectionEnvironment& environment, game_sensor_detection::PairDetections& detected) const; // GR-109.
    void run_calls();
    // GR-099, sim/civil_flights.cpp.
    bool awaits_departure(const Entity& e, const nlohmann::json& unit);
    void run_civil_flights();
    // GR-105. The same file. Places where there has been shooting, as civil crews can see them.
    struct Fight { double lon, lat, last_sec; bool fresh = true; double warned_sec = -1.0; std::set<uint32_t> seen_by{}; };
    std::vector<Fight> fights;
    game_civilians::Settings civilians;
    double next_civil_look_sec = 0.0;
    void note_fight(double lon, double lat);
    void watch_fights();
    bool knows_of(const Fight& fight, const Entity& crew) const;
    void keep_clear_of_fights(Entity& e);
    bool land_elsewhere(Entity& e, const std::vector<doctrine::Danger>& dangers);
    bool flies_like_an_airliner(Side side, const SideContact& c) const;
    bool turned_away(Side side, const SideContact& c) const;
    void look_for_airliners(Side side, std::map<uint32_t, SideContact>& contacts) const;
    static bool fired_anything(const Entity& e);
    DepthBand ground_at(geo::Place at) const;
    bool over_land(const Entity& e) const;
    static double minimum_kts(const Entity& e);
    bool sees_the_ground(const Entity& e) const;
    bool knows_the_way(Entity& e) const;
    double floor_ahead(const Entity& e, double ordered_m, double clearance_m) const;
    void fly_over_ground(Entity& e, double dt_sec);
    void crash(Entity& e, const char* how);

    // ---- Unmanned vehicles: sim/unmanned.cpp ----
    bool link_drowned(const Entity& receiver, double sender_nm) const;
    bool jamming(const Entity& e) const;
    bool navigation_jammed(const Entity& e) const;
    LinkCheck check_link(const Entity& e) const;
    bool steer_unmanned(Entity& e, const CommandPacket& cmd);
    static void steer_vehicle(Entity& e, double course);
    void come_up(Entity& e);
    const Entity* can_call_up(const Entity& e) const;
    void call_up(Entity& e);
    bool may_report(const Entity& vehicle, uint32_t target_id) const;
    void hand_over_records(Entity& e);
    std::string describe_record(const PlatformContactRecord& record) const;
    void mind_unmanned(Entity& e);
    void assign_controllers();

    // ---- Detection: sim/detection.cpp ----
    GameDetectionEnvironment evaluate_detection_environment(
            const Entity& observer, const Entity& target) const;

    // ---- Radar: sensors/radar.cpp ----
    void mind_duct_weather();

    // ---- Sonar: sensors/sonar.cpp ----
    void set_water_between(game_sonar::Conditions& sonar, double x1, double y1, double x2, double y2) const;
    bool sonar_array_ready(const Entity& platform, const SonarSensorRuntime& sonar) const;

    // ---- Eyes: sensors/visual.cpp ----
    void look_for_wake(const Entity& spread);
    bool in_sight(Side side, uint32_t target_id) const;

    // ---- Contacts: sim/contacts.cpp ----
    std::string reported_name(Side side, uint32_t id) const;
    std::string name_known(const SideContact& contact) const; // As messages of its side call it.

    // ---- Communications: sim/comms.cpp ----
    game_comms::Settings comms;
    fire_control_settings::Settings tracking; // GR-083.
    torpedo_settings::Settings torpedo_rules; // GR-087.
    weapon_settings::Settings weapon_rules; // GR-088.
    game_air_combat::Settings air_combat; // GR-090.
    game_flight::Physics flight_physics;  // GR-093.
    game_dogfight::Settings dogfights;    // GR-094.
    struct NetReport { double first_sec = -1.0, seen_sec = -1.0; game_comms::Link link = game_comms::Link::Voice; };
    struct Heard { game_comms::Link link = game_comms::Link::None; double seen_sec = -1.0e9; };
    std::map<Side, std::map<std::string, std::map<uint32_t, NetReport>>> nets; // By family of data links, "" for voice; then by target.
    std::map<uint32_t, std::map<uint32_t, Heard>> noticed; // By unit and target: seen itself, or read from a lamp. Kept as long as the side has the contact.
    bool radio_works(const Entity& e) const;
    bool hears_broadcasts(const Entity& e) const;
    void tend_wire(Entity& e);
    double report_interval_sec(const Entity& e, game_comms::Link link) const;
    bool bearings_linked(uint32_t first, uint32_t second) const;
    bool told_where_to_listen(const Entity& unit, uint32_t target_id) const;
    std::map<std::pair<uint32_t, uint32_t>, double> cued_sec; // By unit and target: when it was first told.
    void limit_sonar_contacts(Entity& sensor, const Entity& target, double range_nm, game_sensor_detection::PairDetections& detected);
    void describe_link(const Entity& e, TrackState& t) const;
    void describe_source(Side side, uint32_t target_id, TrackState& t) const;
    void find_signal_groups();
    void notice();
    void exchange_reports();
    Heard heard_of(const Entity& unit, uint32_t target_id) const;
    std::optional<SideContact> told_of(const Entity& unit, uint32_t target_id, const SideContact& contact) const;
    std::map<uint32_t, SideContact> picture_of(const Entity& unit) const;
    bool aware_of(const Entity& unit, uint32_t target_id) const; // Has a contact that is not lost.
    bool unit_knows(uint32_t unit_id, uint64_t public_handle);
    bool kept_to_itself(Side side, uint32_t target_id) const;

    // ---- Tactics: sim/tactics.cpp. The decisions are in doctrine/captain.cpp ----
    class ShipForCaptain;
    std::map<uint32_t, std::pair<std::string, uint32_t>> decisions; // GR-081: each unit's last reason, and whom it was about.
    void evaluate_defense_doctrine(Entity& ship);
    void answer_attack(Entity& ship);
    bool may_return_fire(Entity& ship);
    void evaluate_offense_doctrine(Entity& ship);

    // ---- Launching weapons: sim/launch.cpp ----
    bool rated_against(const Entity& ship, const WeaponInventoryItem& weapon, const Entity& target) const;
    void log_weapon_domain_rejection(const char* action, const Entity& ship,
                                     const WeaponInventoryItem& weapon, const Entity& target);
    static const char* low_launch_refusal(const Entity& e, const WeaponInventoryItem& weapon);
    static const char* domain_name(OperatingDomain domain);
    static std::optional<Munition> gr017_munition(const WeaponInventoryItem& weapon, const Entity& target);
    int weapons_in_flight(Side side, uint32_t target_id) const;
    bool has_free_engagement_channel(const Entity& ship, const std::vector<std::string>& roles,
                                     uint32_t target_id, double range_nm) const;
    std::optional<double> relative_bearing(const Entity& ship, uint32_t target_id) const;
    bool bears(const Entity& ship, const WeaponInventoryItem& weapon, uint32_t target_id) const;
    std::string arc_refusal(const Entity& ship, const WeaponInventoryItem& weapon, uint32_t target_id) const;
    std::string plan_path(const Entity& ship, const WeaponInventoryItem& weapon, const SideContact* contact, const WeaponPath& path,
                          double speed_kts, double range_nm, MissileLaunchSolution& solution) const;
    static void take_path(MissileLaunchSolution& solution, const WeaponPath& path, std::vector<std::pair<double, double>> points);
    static std::string by_way_of(const MissileLaunchSolution& solution);
    std::string gr017_refusal(const Entity& ship, const Entity& target,
                              const WeaponInventoryItem& weapon, Munition kind, bool bearing_only, bool plotted = false,
                              bool* domain_mismatch = nullptr) const;
    static bool has_working_height_radar(const Entity& ship);
    void mark_director_guiding(Entity& ship, const std::vector<std::string>& roles, double range_nm);
    bool launch_gr017_weapon(Entity& ship, Entity& target, WeaponInventoryItem& weapon,
                             Munition kind, bool auto_triggered, TorpedoSpeed speed_order = TorpedoSpeed::Automatic,
                             const WeaponPath& path = {});
    std::optional<game_missile_guidance::OwnBearing> platform_bearing(const Entity& ship, uint32_t target_id) const;
    static game_missile_reach::Shooter reach_shooter(const Entity& ship);
    static double air_run_nm(const Entity& ship, const WeaponInventoryItem& weapon);
    static double air_launch_limit_nm(const Entity& ship, const WeaponInventoryItem& weapon, const SideContact& contact);
    static bool gets_there(const Entity& ship, const SideContact& contact, const WeaponInventoryItem& weapon);
    static bool gets_there(const Entity& ship, const SideContact& contact, double speed_kts, double range_nm);
    double launch_height_m(const Entity& launcher) const;
    bool launch_single_missile(Entity& ship, Entity& enemy,
                                WeaponInventoryItem& weapon, bool auto_triggered,
                                TorpedoSpeed speed_order = TorpedoSpeed::Automatic, const WeaponPath& path = {});

    // ---- Missiles: sim/missiles.cpp ----
    void mind_popup(Entity& e, const Entity* target);
    double weapon_roll(const Entity& shot, uint32_t target_id, int salt) const;
    void advance_munition(Entity& shot, double dt_sec, double made_good = 1.0);
    void update_sam(Entity& sam, double dt_sec);

    // ---- Torpedoes: sim/torpedoes.cpp ----
    static void make_torpedo_body(Entity& torpedo);
    Entity payload_torpedo(const MunitionProfile& carried, Side side, uint32_t launcher, geo::Place at, double heading, const MissileLaunchSolution& launch);
    static const TorpedoSetting& torpedo_setting(const MunitionProfile& torpedo, TorpedoSpeed speed);
    static TorpedoSpeed torpedo_speed_of(const Entity& torpedo);
    static bool set_torpedo_speed(Entity& torpedo, TorpedoSpeed speed);
    static void watch_target(MunitionProfile& torpedo, const Entity& target);
    static bool has_evaded(const Entity& torpedo, const Entity& target);
    static bool leaves_wake(const Entity& e);
    static bool follows_wake(const Entity& torpedo, const Entity& target);
    Entity* wake_crossed_by(const Entity& torpedo, const Entity& target, double dt_sec);
    void attack_with_torpedo(Entity& torpedo, Entity& target);
    bool torpedo_can_home(const Entity& torpedo, const Entity& target) const;
    double torpedo_search_depth_m(const MunitionProfile& torpedo, bool against_submarine, double at_lon, double at_lat) const;
    double torpedo_reach_nm(const Entity& torpedo, const Entity& target) const;
    void lay_wire(Entity& torpedo, const Entity& launcher);
    bool wire_holds(Entity& torpedo, const Entity* launcher);
    double interference_nm(const MunitionProfile& torpedo) const;
    std::string torpedo_ahead(const Entity& ship, const WeaponInventoryItem& weapon, Munition kind, double course_deg, double aim_lon, double aim_lat) const;
    bool meets_its_own_kind(Entity& torpedo);
    void order_search_layer(MunitionProfile& torpedo, SearchLayer layer, double at_lon, double at_lat) const;
    bool sea_stops(const Entity& ship, const WeaponInventoryItem& weapon) const;
    double air_missile_chance(const Entity& missile, const Entity& target) const;
    static int fighter_radar_generation(const Entity& aircraft);
    double reaction_left_sec(const Entity& ship, uint32_t target_id, const WeaponInventoryItem& weapon) const; // GR-128.
    static double bearing_shift_deg(const Entity& from, geo::Place target, double course_deg, double speed_kts);
    const Entity* friendly_beside(const Entity& ship, const WeaponInventoryItem& sam, const Entity& target) const;
    bool land_draws(const MissileSeekerRuntime& seeker, geo::Place from, double heading_deg, geo::Place target) const;
    std::string aim_spread(const Entity& ship, uint32_t target_id, WeaponInventoryItem& weapon, const SideContact& contact, const TorpedoSetting& setting,
                           MissileLaunchSolution& solution, bool automatic, game_firing_arcs::Mount*& tubes) const;
    bool lane_blocked(const Entity& ship, uint32_t target_id, double course_deg, const TorpedoSetting& setting, int spread) const;
    static bool struck_by_spread(const Entity& e);
    void run_spread(Entity& spread, double dt_sec);
    void attack_with_spread(Entity& spread, Entity& target, double run_nm);
    void update_torpedo(Entity& torpedo, double dt_sec);
    void deploy_torpedo_decoy(Entity& target, MunitionProfile& torpedo, bool wake);
    std::optional<Entity> update_asw_flight(Entity& shot, double dt_sec);

    // ---- Gunnery: sim/gunnery.cpp ----
    double gun_sight_nm(const Entity& ship) const;
    static double gun_number(const WeaponInventoryItem& gun, const char* key);
    GunAim aim_gun(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm) const;
    const Entity* in_line_of_fire(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target) const;
    bool gun_can_fire_at(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm);
    bool gun_held_back(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm);
    int gun_hit_steps(const Entity& ship, const Entity& target, const WeaponInventoryItem& gun, const GunAim& aim,
                      game_gunnery::Band band, double range_nm, int barrels) const;
    bool loads_armor_piercing(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, game_gunnery::Band band) const;
    void land_shells(Entity& target, const WeaponInventoryItem& gun, game_gunnery::Band band, double range_nm, int barrels,
                     bool armor_piercing, bool point_blank);
    void fire_surface_salvo(Entity& ship, Entity& target, WeaponInventoryItem& gun, double range_nm, bool automatic);
    void endanger_neighbours(Entity& ship, Entity& target, const WeaponInventoryItem& gun, const GunAim& aim,
                             game_gunnery::Band band, double range_nm, int barrels, bool piercing);
    void report_gunfire(const Entity& ship, const Entity& target, double caliber_mm, double range_nm, bool hit);
    void summarize_gunfire();
    bool gun_can_engage(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm);
    const RadarSensorRuntime* free_gun_director(const Entity& ship, const WeaponInventoryItem& gun, uint32_t target_id, double range_nm) const;
    void fire_gun_salvo(Entity& ship, Entity& enemy, WeaponInventoryItem& weapon,
                        double d, bool auto_triggered);

    // ---- Close defence: sim/close_defence.cpp ----
    double defence_roll(const Entity& unit);
    static double catalogue_number(const WeaponInventoryItem& item, const char* key);
    static bool catalogue_flag(const WeaponInventoryItem& item, const char* key);
    static bool is_anti_air_gun(const WeaponInventoryItem& item);
    static bool homes_on_ship(const Entity& missile);
    std::vector<int> channels_guiding(const Entity& ship) const;
    static double strength_against(const Entity& missile, double strength, bool sea_skimmer_capable);
    static bool guns_could_hit(const Entity& missile, const std::vector<WeaponInventoryItem*>& guns);
    bool gun_attack(Entity& ship, Entity& missile, double strength, bool sea_skimmer_capable, double caliber_mm, const std::string& guns);
    void spend_on_missile(Entity& ship, WeaponInventoryItem& gun, double relative_deg);
    void defend_close_in(Entity& ship);
    static bool jammer_works(const Entity& ship);
    void run_jammers();
    int mounts_aimed(const WeaponInventoryItem& gun) const;
    size_t free_directors(const Entity& ship, const std::vector<int>& busy, size_t radar_index, size_t channel_index) const;
    void strike_with_debris(const Entity& missile, double caliber_mm);
    bool missile_hits(Entity& missile, const Entity& ship);
    void fly_past(Entity& missile, const Entity& ship);
    bool try_deploy_chaff(Entity& ship, bool respect_reserve, bool auto_triggered);

    // ---- Damage: sim/damage.cpp ----
    bool breaks_keel(const Entity& shot, const Entity& target, bool torpedo) const;
    double damage_past_armor(Entity& tgt, double damage, game_critical_hits::Source& source);
    static bool shielded(const Entity& e, game_critical_hits::Hit hit, double penetration_cm);
    void hit_flight_deck(Entity& e, bool penetrates, double& secondary_dp, std::vector<std::string>& report);
    void hit_aircraft(Entity& e, int count, bool on_deck, double& secondary_dp, std::vector<std::string>& report);
    void hit_aviation_stores(Entity& e, double& secondary_dp, std::vector<std::string>& report);
    game_critical_hits::Source impact_source(const Entity& shot, const Entity& target) const;
    int damage_die(const Entity& e, int sides);
    void sink(Entity& e, const char* why);
    void begin_sinking(Entity& e);
    void damage_base(Entity& base, int damage);
    void engineering_hit(Entity& e, std::vector<std::string>& report);
    void apply_hull_damage(Entity& tgt, double damage, const char* source_name,
                           game_critical_hits::Source source = {});
    void roll_critical_hits(Entity& tgt, double damage, const game_critical_hits::Source& source);
    static int sensor_count(const Entity& e);
    static bool has_decoys(const Entity& e);
    static bool has_cameras(const Entity& e); // GR-121.
    static void sensors_changed(Entity& e);
    static void weapons_changed(Entity& e);
    void start_casualty(Entity& e, bool fire, double percent, bool at_once, double& secondary_dp,
                        std::vector<std::string>& report);
    void lose_radars(Entity& e, bool navigation);
    void rupture_pressure_hull(Entity& e, int rise_pct = 50);
    void apply_critical_hit(Entity& e, game_critical_hits::Hit hit, double share, bool underwater,
                            double& secondary_dp, std::vector<std::string>& report);
    void hit_weapon(Entity& e, double& secondary_dp, std::vector<std::string>& report, double penetration_cm = 1000.0, bool may_explode = true);
    void update_damage(Entity& e, double dt_sec);
    void repair_equipment(Entity& e);
    void record_survivors(const Entity& e);
    void recover_survivors();
    void run_scripted_damage();
    void fight_casualties(Entity& e);

    // ---- Snapshots: sim/snapshot.cpp ----
    void describe_flight(const Entity& e, TrackState& t) const;
    void describe_aboard(Side side, SnapshotPacket& snap) const;
    static uint8_t for_land(const WeaponInventoryItem& item);

private:
    static constexpr double RUNNING_SEC = 900.0; // Until the next order, at most.
    static constexpr double EVADING_SEC = 8.0; // The computer thinks every five seconds.
    struct PendingOrder { Side side; CommandPacket command; uint64_t id = 0; }; // Zero: not a player's.
    std::optional<order_log::Answer> answer; // While a player's order is carried out.

    template <class Give> bool written(Side side, std::string unit, const std::string& what, Give&& give) {
        const uint64_t id = player_orders.add(side, sim_time, std::move(unit), what);
        answer = order_log::Answer{side};
        const bool accepted = give();
        player_orders.finish(side, id, accepted ? order_log::Status::Done : order_log::Status::Refused,
            !answer->text.empty() ? answer->text : accepted ? "" : "It cannot be carried out");
        answer.reset();
        return accepted;
    }
    std::deque<PendingOrder> pending_orders;
    std::vector<PendingOrder> planned_actions;
    std::optional<uint64_t> chosen_seed;
    uint64_t game_seed = 0;
    std::mt19937_64 game_random; // Flags and contact handles. Dice are drawn from identity and time.

    // Retain issued handles after contact expiry so a stale client reference
    // can never be reassigned to a different contact during this simulation.
    std::set<uint64_t> issued_contact_handles;

    // GR-023: how far each system reaches now, against a typical target. These
    // use only the unit's own state and the published weather. Land is left
    // out: a ring that shrank near a terrain screen would reveal it.
    struct RingRange { double current_nm = 0.0; double nominal_nm = 0.0; RangeBasis basis = RangeBasis::None; };
    static constexpr double RING_AIRCRAFT_ALTITUDE_M = 3000.0;
    static constexpr double RING_CONTACT_KTS = 8.0;

    // How far a weapon can be used now, by the same rules as a launch, and what
    // holds it back. Zero reach when it cannot be fired at all.
    struct WeaponReach { double nm = 0.0; WeaponLimit limit = WeaponLimit::None; };

    // Phase-local metadata identifies a successful physical radar without
    // choosing a primary solution until side contact processing. References
    // are valid because entities/equipment are not mutated between these phases.
    using TargetEvidenceReport = game_side_knowledge::TargetEvidenceReport<Entity>;
    using DetectionEvidencePhase = std::map<Side, std::vector<TargetEvidenceReport>>;
    using SideKnowledgePhase = std::map<Side, game_side_knowledge::SideReports<Entity>>;
    static constexpr double CONTACT_DROP_SEC = game_track_management::contact_retention_sec;

    // Diagnostic evidence counters, not inputs to detection or tracking.
    struct ContactTraceCount {
        size_t radar = 0, esm = 0, sonar = 0, active_sonar = 0;
        size_t esm_eligible = 0, esm_fused = 0;
        size_t radar_esm_candidates = 0, radar_esm_matched = 0;
    };
    std::map<Side, std::map<uint32_t, ContactTraceCount>> contact_trace_counts;
    double next_contact_trace_sec = 15.0;

    static const char* posture_str(DoctrinePosture p) {
        if (p == DoctrinePosture::Hold)      return "HOLD";
        if (p == DoctrinePosture::Tight) return "TIGHT";
        return "FREE";
    }
    static const char* side_str(Side s) {
        if (s == Side::Blue) return "BLUE";
        if (s == Side::Red)  return "RED";
        return "NEUT";
    }

    const SideContact* contact_for(Side viewer_side, uint32_t target_id) const {
        const auto& contacts = viewer_side == Side::Blue ? blue_contacts :
            viewer_side == Side::Red ? red_contacts : neutral_contacts;
        const auto it = contacts.find(target_id);
        return it == contacts.end() ? nullptr : &it->second;
    }

    static double distance(const Entity& a, const Entity& b) {
        return geo::distance(b, a);
    }
    Entity* find_by_id(uint32_t id) {
        for (auto& e : entities) if (e.id == id) return &e;
        return nullptr;
    }
    const Entity* find_by_id(uint32_t id) const {
        for (const auto& e : entities) if (e.id == id) return &e;
        return nullptr;
    }
    Entity* find_ship(Side s) {
        for (auto& e : entities) if (!e.is_missile && e.side == s) return &e;
        return nullptr;
    }
    const Entity* find_ship(Side s) const {
        for (const auto& e : entities) if (!e.is_missile && e.side == s) return &e;
        return nullptr;
    }
    Entity* find_enemy_ship(Side s) {
        for (auto& e : entities) if (!e.is_missile && e.side != s && e.alive) return &e;
        return nullptr;
    }

    // ---- The turn: sim/turn.cpp ----
    void enter(TickPhase phase);

    // ---- Setup: sim/setup.cpp ----
    static RadarSignature radar_signature_from_string(const std::string& value);

    // ---- Orders: sim/orders.cpp ----
    std::string contact_name(Side side, uint64_t handle);
    void listen(const PendingOrder& order);
    void conclude(const PendingOrder& order);
    void order_torpedo_speed(Side side, const CommandPacket& cmd);
    void apply_doctrine_order(Side side, const CommandPacket& cmd);
    Entity* apply_order_state(Side side, const CommandPacket& cmd);
    void apply_vertical_order(Entity& unit, const CommandPacket& cmd);
    void apply_planned_actions(Side side, const CommandPacket& cmd);

    // ---- Detection: sim/detection.cpp ----
    DetectionEvidencePhase collect_detection_evidence();
    void evaluate_sensors();

    // ---- Radar: sensors/radar.cpp ----
    void radar_conditions(const Entity& observer, const Entity& target, const GameHorizonPath& horizon,
        GameDetectionEnvironment& result) const;
    double radar_ring_nm(const Entity& e, const RadarSensorRuntime& radar, size_t signature, bool aircraft) const;
    RingRange radar_ring(const Entity& e, const RadarSensorRuntime& radar) const;

    // ---- Sonar: sensors/sonar.cpp ----
    void sonar_conditions_between(const Entity& observer, const Entity& target, GameDetectionEnvironment& result) const;
    void find_masked_sonar_contacts(game_sensor_availability::Phase& availability) const;
    void listen_for_sinking(const game_sensor_availability::Phase& availability);
    void remember_sonar_contact(uint32_t observer_id, uint32_t target_id,
                                const game_sensor_detection::PairDetections& detected);
    RingRange sonar_ring(const Entity& e, const SonarSensorRuntime& sonar, bool active) const;

    // ---- Eyes: sensors/visual.cpp ----
    void sight_conditions(const Entity& observer, const Entity& target, bool land_clear, GameDetectionEnvironment& result) const;

    // ---- Contacts: sim/contacts.cpp ----
    SideKnowledgePhase prepare_side_knowledge(const DetectionEvidencePhase& reports) const;
    void process_side_contacts(const SideKnowledgePhase& reports);
    void trace_contact_reports(const SideKnowledgePhase& shared);
    std::string known_symbol(const Entity& e, bool friendly, const SideContact* contact, const std::string& domain) const;
    void apply_side_knowledge(Side side, const game_side_knowledge::Assessments& knowledge,
                              std::map<uint32_t, SideContact>& contacts);
    void describe_threat(Side side, const SideContact& contact, TrackState& t) const;
    void settle_losses();
    std::string sunk_name(const Entity& e, const SideContact& contact) const;
    void mark_sunk(Side side, const Entity& e, SideContact* contact);
    void learn_of_sinking(const Entity& listener, const Entity& hull, const SonarObservation& heard);
    std::map<uint32_t, SideContact>& contacts_of(Side side) { return side == Side::Blue ? blue_contacts : side == Side::Red ? red_contacts : neutral_contacts; }
    const std::map<uint32_t, SideContact>& contacts_of(Side side) const { return const_cast<Simulation*>(this)->contacts_of(side); }
    SideContact* contact_for_handle(Side viewer_side, uint64_t public_handle);
    Entity* resolve_contact_target(Side viewer_side, uint64_t public_handle, bool allow_missiles = false);
    uint64_t allocate_public_handle();
    void log_contact_solution_rejection(const char* action, Side viewer_side,
                                        uint32_t target_id);
    FireControlQuality side_fcs_quality(Side viewer_side, const Entity& target) const;
    double contact_range_nm(Side viewer_side, const Entity& observer, const Entity& target) const;

    // ---- Missiles: sim/missiles.cpp ----
    bool within_radio_horizon(const Entity& launcher, const Entity& target) const;
    bool steer_by_command(Entity& missile, double dt_sec);

    // ---- Snapshots: sim/snapshot.cpp ----
    static void describe_seeker(const Entity& e, TrackState& t);
    SnapshotPacket build_snapshot_impl(Side viewer_side, bool debug_truth) const;
    GameDetectionEnvironment ring_environment(const Entity& observer, const Entity& target) const;
    WeaponReach weapon_reach(const Entity& ship, const WeaponInventoryItem& weapon) const;
    double gun_reach_nm(const Entity& ship) const;
    double anti_ship_reach_nm(const Entity& ship) const;
};
