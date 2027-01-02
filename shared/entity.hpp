#pragma once
// One unit of the game and what it carries: ships, submarines, aircraft, bases and weapons in flight.
#include "player_folder.hpp"
#include "game_comms.hpp"
#include "game_coastline.hpp"
#include "game_sea_depth.hpp"
#include "game_land_height.hpp"
#include "game_land_sight.hpp"
#include "game_grounding.hpp"
#include "game_underway.hpp"
#include "game_follow.hpp"
#include "game_unmanned.hpp"
#include "game_armor.hpp"
#include "game_map_symbol.hpp"
#include "game_critical_hits.hpp"
#include "game_countermeasures.hpp"
#include "game_point_defense.hpp"
#include "game_damage.hpp"
#include "game_doctrine.hpp"
#include "game_strategy.hpp"
#include "game_route.hpp"
#include "game_weapon_path.hpp"
#include "game_vertical_motion.hpp"
#include "sensors/visual_rules.hpp"
#include "game_submarine_battery.hpp"
#include "game_ship_handling.hpp"
#include "game_collision.hpp"
#include "game_straight_torpedo.hpp"
#include "game_firing_arcs.hpp"
#include "game_flight.hpp"
#include "game_low_flight.hpp"
#include "game_air_operations.hpp"
#include "game_air_combat.hpp"
#include "game_dogfight.hpp"
#include "sensors/detectors.hpp"
#include "game_sonobuoys.hpp"
#include "game_minesweeping.hpp"
#include "naming.hpp"
#include "strike_settings.hpp"
#include "game_jamming.hpp"
#include "game_torpedo_tubes.hpp"
#include "order_log.hpp"
#include "player_log.hpp"
#include "protocol.hpp"
#include "scenario_units.hpp"
#include "contact_designator.hpp"
#include "game_horizon.hpp"
#include "sensors/esm_rules.hpp"
#include "game_sensor_environment.hpp"
#include "game_sensor_availability.hpp"
#include "game_fire_control.hpp"
#include "game_gunnery.hpp"
#include "game_missile_guidance.hpp"
#include "game_missile_reach.hpp"
#include "game_missile_flight.hpp"
#include "game_weapon_employment.hpp"
#include "game_sensor_detection.hpp"
#include "game_sensor_evidence.hpp"
#include "game_platform_knowledge.hpp"
#include "game_side_knowledge.hpp"
#include "game_track_management.hpp"
#include <nlohmann/json.hpp>
#include <vector>
#include <deque>
#include <string>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <random>
#include <algorithm>
#include <cctype>
#include <limits>
#include <filesystem>
#include <functional>
#include <fstream>
#include <stdexcept>
#include <map>
#include <memory>
#include <optional>
#include <set>

// Canonical catalogue-backed platform inventory. Countermeasures are
// deliberately separate defensive stores; ASW is represented by role and
// target domains, never by a weapon category.
enum class WeaponInventoryCategory : uint8_t { Gun = 1, Missile = 2, Torpedo = 3 };

struct WeaponInventoryItem {
    int catalogue_id = 0;
    WeaponInventoryCategory category = WeaponInventoryCategory::Missile;
    std::string name;
    std::string role;
    std::vector<std::string> target_domains;
    int quantity = 0;
    int max_quantity = 0;
    int mounts = 1, mounts_left = 1; // GR-027
    // GR-036: one entry for each mount, or empty when it can fire all round.
    std::vector<game_firing_arcs::Mount> arcs;

    // Sectors that a mount with this much ammunition can fire into.
    game_firing_arcs::Sectors arc_now(int rounds) const {
        if (arcs.empty()) return game_firing_arcs::ALL;
        game_firing_arcs::Sectors result = 0;
        for (const auto& mount : arcs) if (!mount.wrecked && mount.rounds >= rounds) result |= mount.arc;
        return result;
    }
    // Takes the ammunition from the fullest mount that bears.
    void spend(int rounds, double relative_deg) {
        quantity = std::max(0, quantity - rounds);
        game_firing_arcs::Mount* chosen = nullptr;
        for (auto& mount : arcs)
            if (!mount.wrecked && mount.rounds >= rounds && game_firing_arcs::covers(mount.arc, relative_deg) &&
                (!chosen || mount.rounds > chosen->rounds)) chosen = &mount;
        if (chosen) chosen->rounds -= rounds;
    }
    // GR-072: the fullest set of loaded tubes that bears, or none.
    game_firing_arcs::Mount* loaded_tubes(double relative_deg, double now_sec) {
        game_firing_arcs::Mount* chosen = nullptr;
        for (auto& mount : arcs)
            if (!mount.wrecked && mount.rounds > 0 && mount.ready_sec <= now_sec && game_firing_arcs::covers(mount.arc, relative_deg) &&
                (!chosen || mount.rounds > chosen->rounds)) chosen = &mount;
        return chosen;
    }
    // GR-069: every mount that bears fires one salvo. Returns how many did.
    int spend_salvo(double relative_deg) {
        if (rounds_per_salvo <= 0) return 0;
        int fired = 0;
        if (arcs.empty()) fired = std::min(mounts_left, quantity / rounds_per_salvo);
        else for (auto& mount : arcs)
            if (!mount.wrecked && mount.rounds >= rounds_per_salvo && game_firing_arcs::covers(mount.arc, relative_deg)) {
                mount.rounds -= rounds_per_salvo;
                ++fired;
            }
        quantity = std::max(0, quantity - fired * rounds_per_salvo);
        return fired;
    }
    int barrels = 1;            // Of each mount.
    bool local_control = false; // Can be aimed with its own sights (6.2.3).
    double cooldown_sec = 0.0;  // Guns.
    uint32_t sighted_id = 0;    // Last target aimed at by eye.
    double sighted_sec = -1.0e9;
    game_gunnery::Penetrating penetrating;
    std::vector<game_point_defense::Shots> mount_shots; // GR-058: self-directed mounts.
    std::vector<double> director_shots;                 // GR-058: when a director used one of the mounts.
    std::string magazine_id;
    double min_range_nm = 0.0;
    bool rail_launched = false; // GR-053: can leave an aircraft that flies very low.
    double max_range_nm = 0.0;
    double surface_range_nm = 0.0; // Against ships and land, if it differs (GR-054). Read it through surface_reach_nm().
    strikes::BombKind bomb = strikes::BombKind::None; // GR-118.
    double surface_reach_nm() const { return surface_range_nm > 0.0 ? surface_range_nm : max_range_nm; }
    double speed_kts = 0.0;
    std::optional<double> flight_altitude_m; // Game altitude (MSL); unset uses the Very Low profile.
    double terminal_speed_kts = 0.0; // Low-level attack profile; zero when the weapon has none.
    std::optional<double> terminal_altitude_m;
    double damage_dp = 0.0; // Guns: the shortest band's three-minute figure.
    std::vector<game_damage::GunDamageBand> gun_damage;
    double reload_sec = 0.0;
    int rounds_per_salvo = 0;
    bool director_required = false;
    std::string launch_solution = "unknown";
    std::vector<std::string> director_roles;
    std::string guidance;
    bool supported_by_current_employment_model = false;
    bool bearing_only_launch = false; // GR-015/GR-017: catalogue permits it and the seeker is modelled.
    // GR-017 employment data resolved from the catalogue at load.
    bool surface_to_air = false;
    double hit_probability = 0.0;
    double acoustic_seeker_range_nm = 0.0;
    bool wire_guided = false;
    uint8_t path_points = 0; // GR-047.
    bool launcher_turns = false; // GR-088: heavy seas stop it earlier.
    bool wake_homing_only = false;
    bool own_radar = false; // GR-017: its own radar takes over at the end.
    bool sea_skimmer_capable = false, sea_skimmer_partial = false;
    RadarSignature radar_signature = RadarSignature::VerySmall; // How the weapon looks to radar in flight.
    bool has_payload = false;
    double carrier_altitude_m = 0.0;
    double max_target_altitude_m = 0.0, max_target_depth_m = 0.0; // Zero: not listed.
    MunitionProfile payload; // payload_* fields only.
    nlohmann::json catalogue_attributes = nlohmann::json::object();
};

struct CountermeasureInventoryItem {
    int catalogue_id = 0;
    std::string name;
    std::string countermeasure_type;
    int quantity = 0;
    int max_quantity = 0;
    std::string magazine_id;
    nlohmann::json catalogue_attributes = nlohmann::json::object();
    bool torpedo_decoy = false; // GR-017: an underwater store that is neither chaff nor flare.
    int decoy_generation = 2;
    bool is_torpedo_decoy() const { return torpedo_decoy; }
};

enum class Livelihood : uint8_t { None, Merchant, Fishing };

struct Entity {
    uint32_t id = 0;
    int platform_source_id = 0;
    int weapon_source_id = 0; // GR-077: a weapon in flight: its database record, for its picture.
    Side side = Side::Neutral;
    bool is_missile = false;
    bool is_submarine = false; // Internal search-domain eligibility; never copied to contact knowledge.
    std::string contact_type = "surface";
    bool radar_active = false;
    int combat_generation = 4;          // GR-083: 1 to 6, of the combat system.
    bool automatic_combat = false;      // GR-128: it fires at missiles by itself, as Aegis does.
    int wire_torpedoes = -1;            // How many it can control at once; -1: by its generation.
    struct SonarContact { uint32_t target_id = 0; double last_sec = 0.0, range_nm = 0.0; };
    std::vector<SonarContact> sonar_contacts; // Those its operators follow.
    double sonar_full_sec = -1.0;
    game_comms::DataLink data_link;     // GR-082.
    double voice_sent_sec = -1.0, data_sent_sec = -1.0, radio_heard_sec = -1.0, data_heard_sec = -1.0;
    game_comms::WireAntenna wire;
    uint32_t signal_group = 0;          // The lowest id among the units that read each other's lamps.
    double went_down_sec = -1.0;        // GR-080: when a ship or submarine sank.
    std::vector<uint32_t> heard_going_down; // Who has reported that already.
    bool loss_settled = false; // GR-079: every side has been told what it could know of the end.
    bool alive = true;
    // Missile-borne seeker emissions are independent of platform radar state.
    bool missile_seeker_emitting = false;
    MissileSeekerRuntime weapon_seeker{};
    MissileSeekerRuntime alt_weapon_seeker{};
    MissileSeekerRuntime missile_seeker{};
    double missile_distance_travelled_nm = 0.0;
    double missile_initial_fuel_nm = 0.0;
    // GR-015. target_id is set only while a modelled seeker holds a lock.
    MissileGuidance missile_guidance = MissileGuidance::Direct;
    MissileLaunchSolution missile_launch{};
    double missile_enable_distance_nm = 0.0;
    double missile_terminal_speed_kts = 0.0; // Applied with the altitude below when the seeker activates.
    double missile_terminal_altitude_m = 0.0;
    int missile_missed_scans = 0;
    bool radar_known = false, radar_silent = false; // GR-115: it has heard its radar; which has gone silent since. GR-116: the leader has seen a ship.
    double warhead_kg = 0.0;
    bool salvo_scout = false, scouting = false; // GR-116: of a kind that sends one ahead; this is the one.
    uint32_t missile_launcher_id = 0;
    uint32_t fired_at_id = 0; // For reports only; guidance never uses it.
    MunitionProfile munition;        // GR-017
    double sam_cooldown_sec = 0.0;   // Platform launch interval, not missile state.
    char name[32]{};
    char nationality[24]{}; // From the scenario; random for neutrals (GR-031).
    char callsign[24]{};    // GR-102.
    std::string false_name; // What it has said it is, when it lied.
    bool civilian = false, has_fired = false;
    char voyage_from[24]{}, voyage_to[24]{}; // Where a merchant comes from and goes to (GR-091).
    char class_name[32]{};  // From the platform record: NATO names for foreign types.
    std::string map_symbol; // GR-005, from the platform record.

    double lon = 0.0;
    double lat = 0.0;
    double heading_deg = 0.0;
    double speed_kts = 0.0;
    double max_speed_kts = 0.0;
    double base_max_speed_kts = 0.0;
    // GR-033. Without an order the unit keeps its course and speed.
    std::optional<double> ordered_heading_deg, ordered_speed_kts;
    bool astern = false; // speed_kts is never negative.
    struct RoutePoint { double lon = 0.0, lat = 0.0; RouteOrders orders{}; };
    std::vector<RoutePoint> route; // GR-034: points still ahead.
    bool route_loop = false;
    uint8_t routes_finished = 0, route_passed = 0;
    double route_hold_until_sec = -1.0;      // Staying at the first point; negative when not.
    std::optional<double> route_resume_kts;  // Speed to take up again after a stop there.
    std::vector<uint32_t> following; // GR-045: own units, and contacts as this side knows them.
    double follow_nm = 0.0;
    Station station = Station::AnySide; // GR-089.
    double station_deg = 0.0;
    struct LeftStation { uint32_t guide = 0; double nm = 0.0, deg = 0.0; Station station = Station::AnySide; };
    std::optional<LeftStation> left_station; // While the computer has it do something more pressing.
    struct AirPatrol { // GR-092: aircraft with the same place take turns there.
        uint32_t guide = 0; double nm = 0.0, deg = 0.0; Station station = Station::Relative; int count = 1;
        bool same_place(const AirPatrol& o) const { return guide == o.guide && nm == o.nm && deg == o.deg && station == o.station; }
        PatrolState shown() const { return {guide, static_cast<float>(nm), static_cast<float>(deg), station, static_cast<uint8_t>(count)}; }
    };
    std::optional<AirPatrol> patrol;
    uint8_t group = 0; // GR-098: units its side orders together. Zero: none.
    double formation_limit_kts = -1.0;       // Of a guide: what its escorts can keep up with. Negative without any.
    uint32_t formation_slowest = 0, formation_told = 0;
    double runs_until_sec = -1.0;            // Saving itself: it waits for nobody.
    bool fire_held = false;           // GR-030: the computer waits for a better shot. Not a rule of engagement.
    bool computer_commanded = false;  // While a player commands the rest of the side.
    Livelihood livelihood = Livelihood::None; // GR-097: civilian ships.
    uint32_t ramming_id = 0; // GR-039: always steered by the side's own contact, never by the truth.
    uint32_t joined_id = 0;  // Stuck fast to this vessel after a bow collision.
    bool joined_as_striker = false;
    double aground_until_sec = -1.0;  // GR-041.
    game_underway::Readiness readiness = game_underway::Readiness::Ready; // GR-042.
    double underway_at_sec = -1.0;    // Engines ready; negative before the order.
    game_unmanned::State unmanned;    // GR-043.
    game_unmanned::Jammer link_jammer;
    game_jamming::RadarJammer radar_jammer; // GR-123.
    game_jamming::Dispenser chaff_dispenser;
    bool radio_drowned = false;        // GR-124: a jammer near by, heard louder than its friends.
    double radio_until_sec = -1.0;     // Its last report is on the air until then.
    double next_jammer_sec = 0.0, lures_ready_sec = -1.0;
    double acoustic_signal_until_sec = -1.0; // Calling an underwater vehicle.
    bool vehicle_waits() const { return unmanned.fitted && unmanned.control() != game_unmanned::Control::Direct; }
    // Harpoon V 3.2.1: a submerged boat needs a mast for radio.
    bool radio_up() const { return !submerged() || (vertical.domain == OperatingDomain::Periscope && vertical.em_mast_deployed); }
    double next_lookout_sec = 0.0;
    double lookout_course_deg = -1.0; // Steered instead of the ordered course, to clear land.
    int lookout_side = 0;
    bool lookout_backing = false;     // Making room to turn.
    double lookout_limit_kts = 0.0;   // Zero when there is room enough.
    bool land_reported = false;
    double backing_sec = 0.0;
    HelmMode helm = HelmMode::Standard;
    int rudder = 0;
    bool merchant_hull = false, controllable_pitch = false, waterjet = false;
    bool press_on = false;            // GR-033: ignores the limit the sea sets.
    double hull_depth_m = 0.0;        // Submarines: the deepest the boat itself, or the scenario, allows.
    bool small_boat = false, shoal_reported = false;
    double pounding_sec = 0.0;        // So long too fast for the sea.
    game_flight::State flight;        // GR-049. Aircraft with flight data.
    game_low_flight::State low;       // GR-053.
    game_air_combat::Countermeasures missile_countermeasures; // GR-090. Aircraft.
    game_air_operations::Load load = game_air_operations::Load::None;
    game_air_operations::Host host;   // GR-050. Ships and bases that take aircraft.
    game_armor::Protection armor;     // GR-061.
    int gunnery_standard = game_gunnery::DEFAULT_STANDARD; // GR-069.
    int optical_director = 0;         // 0 none, 1 optical, 2 electro-optical.
    std::vector<game_gunnery::Splash> splashes;            // Who has been shelling it.
    bool aviation_ship() const { return host.deck != game_air_operations::Deck::None && !land_base; }
    double flying_course_deg = -1.0, flying_speed_kts = 0.0, next_deck_sec = 0.0; // GR-057: steers this for its aircraft.
    bool land_base = false;           // GR-052.
    strikes::Field field;             // GR-117.
    // GR-118: it flies to the target and drops them.
    struct BombRun { uint32_t target_id = 0; int weapon_id = 0, count = 0; BasePart part = BasePart::Automatic; bool strafes = false; std::optional<double> height_before_m; bool goes_round = false; bool active() const { return count > 0; } } bomb_run;
    strikes::Bombsight bombsight = strikes::Bombsight::Computing;
    double length_m = 0.0, beam_m = 0.0;   // Ships.
    BasePart aim_part = BasePart::Automatic; // Missiles: which part of a base.
    double cep_m = 0.0;
    bool popup = false, popped = false; // GR-051. Missiles.
    bool air_operations_out() const { return !host.fitted() || !alive || damage.power_out || damage.abandoned() || damage.air_plot_out_until_sec >= 0.0 || massive_damage() || runways_out(); }
    bool runways_out() const { return land_base && dp * 2 <= max_dp; } // PROVISIONAL.
    double course_made_good_deg() const { return astern ? std::fmod(heading_deg + 180.0, 360.0) : heading_deg; }
    // Aircraft without flight data, and hulls of unknown size, turn and change speed at once.
    bool steers_gradually() const { return handles_as_ship() || flight.fitted(); }
    // 4.3: a helicopter standing still over the water. It can be hit and run into like a ship.
    bool hovers() const {
        return flight.spec.rotary() && !is_missile && vertical.domain == OperatingDomain::Air && speed_kts <= game_low_flight::HOVER_KTS &&
            vertical.altitude_m && *vertical.altitude_m <= game_low_flight::OVER_SEA_M;
    }
    bool handles_as_ship() const { return !is_missile && displacement_t > 0.0 && vertical.domain != OperatingDomain::Air; }
    bool submerged() const { return is_submarine && vertical.domain != OperatingDomain::Surface; }
    game_ship_handling::Hull hull() const {
        return {game_visual::size_class(displacement_t), merchant_hull, controllable_pitch, base_max_speed_kts, waterjet};
    }
    std::string country; // Of its record: who flies or sails the type.
    game_torpedo_tubes::Room torpedo_room; // GR-114. Submarines.
    game_torpedo_tubes::Stock tube_stock() const {
        game_torpedo_tubes::Stock stock;
        for (const auto& item : weapon_inventory) if (torpedo_room.holds(item.catalogue_id)) stock[item.catalogue_id] += item.quantity;
        return stock;
    }
    std::string tactical; // GR-111: its callsign on the nets of its side.
    naming::UnitType unit_type = naming::UnitType::Unknown;
    game_sonobuoys::Rack buoys; // GR-110.
    std::vector<game_mines::Stock> mines; // GR-113, with the next two.
    game_mines::Layer mine_layer = game_mines::Layer::Other;
    game_mines::Laying laying;
    std::vector<game_mines::Job> mine_jobs; // GR-129: from the scenario, the present one first.
    bool mine_job_begun = false, mine_job_waits = false; // It was interrupted: the computer says when to go on.
    std::vector<RoutePoint> after_mine_jobs;  // The way it had before, and how fast.
    double after_mine_kts = 0.0;
    uint8_t sweep_fit = 0;         // GR-127: its gear against mines, with the next two.
    bool sweeps_both = false, mines_reported = false;
    game_mines::Sweeping sweeping;
    double next_buoy_sec = 0.0, ping_until_sec = -1.0, ping_bearing_deg = 0.0;
    detectors::Fit detectors; // GR-108, GR-109.
    game_dogfight::State dogfight; // GR-094, GR-096.
    double evading_missile_until_sec = -1.0; // GR-048, aircraft only.
    double guided_on_until_sec = -1.0, guided_on_deg = 0.0;
    double wake_until_sec = -1.0, wake_bearing_deg = 0.0, wake_track_deg = 0.0, wake_range_nm = 0.0; // GR-074: torpedo tracks in sight.
    uint32_t wake_spread_id = 0;
    bool throws_off_missile(double now_sec) const { return now_sec <= evading_missile_until_sec; }
    // Nobody aboard feels a missile coming, so a drone turns away without gaining anything by it.
    bool evades_missile(double now_sec) const { return throws_off_missile(now_sec) && !unmanned.fitted; }
    bool steers_evasively() const {
        return helm == HelmMode::Evasive && handles_as_ship() && !is_submarine && !astern &&
            speed_kts >= game_ship_handling::EVASIVE_MIN_KTS && game_ship_handling::can_evade(hull().size) &&
            !damage.rudder_jammed && !damage.rudder_disabled && !damage.bridge_out;
    }
    // Individual radar performance is retained at runtime. radar_range_nm is
    // kept only as a compatibility/display maximum; detection uses radars[].
    double radar_range_nm = 0.0;
    // Compatibility/display maximum; detection uses each physical receiver.
    double esm_range_nm = 0.0;
    double esm_error_deg = 1.0;
    bool esm_share = true;
    game_esm::Generation esm_generation = game_esm::Generation::Standard;
    char esm_sensor_name[48]{};
    std::vector<ESMReceiverRuntime> esm_receivers;
    // GR-013 Step 2 target-side acoustics. Static catalogue properties are
    // separate from dynamic ultra-quiet/cavitation operating-state flags.
    PassiveAcousticNoiseClass passive_acoustic_noise_class = PassiveAcousticNoiseClass::Unknown;
    ActiveAcousticTargetStrengthClass active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Unknown;
    AcousticPropulsionType acoustic_propulsion_type = AcousticPropulsionType::Unknown;
    AcousticDataQuality acoustic_data_quality = AcousticDataQuality::Unknown;
    int towed_decoy_generation = 0; // Against torpedoes. Zero: none, or lost.
    bool anechoic_coating_known = false;
    bool anechoic_coating = false;
    bool acoustic_cavitating = false;
    double surfaced_max_speed_kts = 0.0; // Submarines; zero when not catalogued.
    bool blowing = false;    // Emergency blow, until the surface.
    // GR-037. A battery without capacity is not modelled.
    game_submarine_battery::Battery battery;
    int battery_warning = 0; // How many warnings the last discharge has brought.
    bool can_crash_dive = false, crash_diving = false;
    bool diesels_running() const {
        return battery.fitted() && (vertical.domain == OperatingDomain::Surface || vertical.snorkel_deployed);
    }
    bool labouring = false;  // Crash stop, or a submerged boat at full acceleration.
    double astern_sec = 0.0;
    int launch_noise = 0; // GR-022: noise modifier while a submarine launches a weapon.
    double launch_noise_until_sec = -1.0;
    void make_launch_noise(int modifier, double now_sec) {
        launch_noise = launch_noise_until_sec >= now_sec ? std::max(launch_noise, modifier) : modifier;
        launch_noise_until_sec = now_sec + game_radar_altitude::TACTICAL_TURN_SEC;
    }
    bool pinging_torpedo() const {
        return munition.kind == Munition::Torpedo && missile_guidance == MissileGuidance::Terminal &&
            !munition.wake_homing_only && munition.seeker_range_nm > 0.0;
    }

    // Compatibility/display maximum; actual detection will use independent sonars[].
    double active_sonar_range_nm = 0.0;
    std::vector<SonarSensorRuntime> sonars;
    RadarSignature radar_signature = RadarSignature::Medium;
    std::vector<RadarSensorRuntime> radars;
    std::vector<VisualSensorRuntime> visual_sensors; // GR-016; catalogue platforms only.
    // GR-021 visual size, light and firing.
    double displacement_t = 0.0;       // GR-024 size displacement; zero when not catalogued.
    bool maritime_patrol = false;      // More trained observers.
    double visual_flash_until_sec = -1.0;
    int visual_flash_steps = 0;
    double shelled_sec = -1.0; // GR-028: last gunfire on or near this unit.
    int visual_size() const {
        constexpr int by_signature[5]{0, 1, 2, 4, 5};
        const int size = displacement_t > 0.0 ? game_visual::size_class(displacement_t)
            : by_signature[static_cast<size_t>(radar_signature)];
        return is_submarine && displacement_t > 0.0 ? std::min(5, size + 1) : size; // Low in the water.
    }
    void show_flash(int steps, double now_sec) {
        if (visual_flash_until_sec < now_sec) visual_flash_steps = 0;
        visual_flash_steps = std::max(visual_flash_steps, steps);
        visual_flash_until_sec = now_sec + game_visual::FLASH_SEC;
    }
    // GR-001: independent game category, never inferred from signature.
    GameHorizonCategory game_horizon_category = GameHorizonCategory::Standard;
    GameVerticalState vertical;
    game_vertical_motion::Limits vertical_limits{}; // GR-018; set for catalogue aircraft and submarines.

    // Minimal EMCON scheduler for periodic short radar transmissions.
    EmconMode emcon_mode = EmconMode::Passive;
    double emcon_period_sec = 60.0;
    double emcon_duration_sec = 30.0;
    double emcon_elapsed_sec = 0.0;

    // Harpoon Damage Points (DP) & Critical Degradation
    int dp = 0;
    int max_dp = 0;
    double partial_dp = 0.0; // Damage taken since the last whole point.
    bool massive_damage() const { return game_damage::massive_damage(max_dp, dp); }
    // GR-027 critical hits.
    game_critical_hits::State damage;
    // Disabled hardware remains here until repaired; lost ammunition does not.
    decltype(radars) repair_radars;
    decltype(sonars) repair_sonars;
    decltype(esm_receivers) repair_esm;
    decltype(detectors.infrared) repair_infrared;
    std::vector<std::pair<int, int>> repair_mounts; // inventory index, mount index

    // GR-035: when it last lost speed or its rudder, and how it was sailing then.
    double mobility_seen_kts = -1.0, mobility_lost_sec = -1.0e9, steady_course_deg = 0.0, steady_speed_kts = 0.0;
    bool rudder_seen_ok = true;
    int in_service_year = 1960;
    bool single_shaft = false, double_hull = false;
    std::string cargo; // Merchants only.
    char size_letter() const { return static_cast<char>('A' + (displacement_t > 0.0 ? game_visual::size_class(displacement_t) : visual_size())); }
    bool cannot_fire() const { return weapons_out() || crash_diving || vehicle_waits(); } // Harpoon V 3.2.3.
    bool weapons_out() const {
        return massive_damage() || damage.power_out || damage.magazines_flooded || damage.abandoned();
    }
    game_critical_hits::Severity severity(double percent) const {
        return game_critical_hits::severity(percent, size_letter(), in_service_year);
    }
    // Deepest order a damaged submarine can follow.
    double depth_limit_m() const {
        using game_critical_hits::Severity;
        if (massive_damage() || damage.abandoned() || severity(damage.fire_pct) >= Severity::Major ||
            severity(damage.flood_pct) >= Severity::Severe) return 0.0;
        if (severity(damage.flood_pct) >= Severity::Major) return game_critical_hits::SHALLOW_M;
        return std::numeric_limits<double>::infinity();
    }
    bool radar_damaged = false;

    // radar_active is the current emission state, not merely a requested mode.
    // The tick's pre-detection EMCON/damage phase clears it before sensors run.
    bool has_current_radar_emission() const {
        return radar_sensor::has_current_radar_emission(*this);
    }

    // Activation remains latched once the seeker begins radiating and ends
    // only when the missile is destroyed or otherwise removed from the phase.
    void update_missile_seeker_emission(double target_range_nm) {
        if (!alive || !is_missile || !missile_seeker.active_radar) {
            missile_seeker_emitting = false;
            return;
        }
        if (missile_launch.seeker_ordered) { // GR-047: the player's word instead of the catalogue's.
            missile_seeker_emitting = missile_seeker_emitting || target_range_nm <= missile_launch.seeker_nm;
            return;
        }
        // On a path it waits for the last leg, or it would cut the corners it was given.
        if (!missile_launch.path.empty() && missile_seeker.activation_phase != MissileSeekerActivationPhase::Launch) return;
        switch (missile_seeker.activation_phase) {
            case MissileSeekerActivationPhase::Launch:
                missile_seeker_emitting = true;
                break;
            case MissileSeekerActivationPhase::Midcourse:
                missile_seeker_emitting = missile_distance_travelled_nm + 1e-9 >=
                    missile_seeker.midcourse_activation_distance_nm ||
                    (missile_guidance != MissileGuidance::Direct && (missile_seeker_emitting ||
                     target_range_nm <= missile_seeker.terminal_activation_range_nm + 1e-9));
                break;
            case MissileSeekerActivationPhase::TerminalAcquisition:
                if (std::isfinite(target_range_nm) && target_range_nm >= 0.0 &&
                    target_range_nm <= missile_seeker.terminal_activation_range_nm + 1e-9)
                    missile_seeker_emitting = true;
                break;
            case MissileSeekerActivationPhase::Never:
            case MissileSeekerActivationPhase::Unknown:
                missile_seeker_emitting = false;
                break;
        }
    }

    // Doctrines (Defensive + Offensive WRA)
    Doctrine doctrine{};       // In effect now (GR-029).
    uint32_t doctrine_own = 0; // Settings made for this unit; the rest follow its mission, then its side.
    bool radar_alarm = false;  // Radars are on because of an attack, not by EMCON.
    uint8_t mission = 0;       // GR-044. 0: the side's own doctrine.
    EmconMode radar_followed = EmconMode::Passive, sonar_followed = EmconMode::Passive; // Last taken from the above.
    double attacked_sec = -1.0; // Last sign of an attack on this unit.
    double return_fire_sec = -1.0; // The same, torpedoes included.
    double struck_sec = -1.0;
    double salvo_cooldown_sec = 0.0; // Prevents rippling entire magazine on consecutive ticks

    // Terminal Defenses (Harpoon V point-defense + chaff)
    int chaff_count = 0;
    double chaff_timer_sec = 0.0; // > 0 means chaff bloom active
    std::vector<CountermeasureInventoryItem> countermeasure_inventory;
    // Runtime expenditure only. Capacities and initial allocations remain in platform JSON.
    std::map<std::string, int> magazine_expenditures;
    void record_magazine_expenditure(const std::string& magazine_id, int rounds) { if (!magazine_id.empty() && rounds > 0) magazine_expenditures[magazine_id] += rounds; }
    int ecm_generation = game_countermeasures::DEFAULT_GENERATION; // GR-059.
    bool jammer_fitted = false;
    char jammer_name[48]{};
    bool jamming = false;      // A missile has locked on to this ship and the jammer is at work.
    double jammed_sec = -1.0;  // When it last was.

    // Naval Gun Battery (short-range surface gunfire)
    char gun_name[32]{};
    int gun_catalogue_id = -1; // Display slots are matched by ID: names are truncated.
    double gun_range_nm = 0.0;
    double gun_reload_sec = 0.0;
    double gun_cooldown_sec = 0.0;
    int gun_rounds_per_salvo = 0;
    int gun_ammo = 0;
    int gun_max_ammo = 0;

    // Primary weapon
    char weapon_name[32]{};
    int weapon_catalogue_id = -1;
    double weapon_range_nm = 0.0;
    double weapon_speed_kts = 0.0;
    int weapon_damage_dp = 0;
    int ammo = 0;
    int max_ammo = 0;
    bool weapon_director_required = false;
    std::string weapon_launch_solution = "unknown";
    std::vector<std::string> weapon_director_roles;
    std::vector<std::string> weapon_target_domains;

    // Secondary weapon (heavy Russian anti-ship missile for Red)
    char alt_weapon_name[32]{};
    int alt_weapon_catalogue_id = -1;
    double alt_weapon_range_nm = 0.0;
    double alt_weapon_speed_kts = 0.0;
    int alt_weapon_damage_dp = 0;
    int alt_ammo = 0;
    int alt_max_ammo = 0;
    bool alt_weapon_director_required = false;
    std::string alt_weapon_launch_solution = "unknown";
    std::vector<std::string> alt_weapon_director_roles;
    std::vector<std::string> alt_weapon_target_domains;

    // Canonical inventory populated from every gun, missile, and torpedo fit.
    // Legacy firing slots remain as compatibility adapters until later steps.
    std::vector<WeaponInventoryItem> weapon_inventory;
    // Legacy snapshot adapter for weapons not yet supported by the current
    // surface engagement engine.
    std::vector<WeaponState> inventory_only_weapons;

    // Missile flight attributes
    int missile_damage_dp = 0;
    double fuel_remaining_nm = 0.0;
    uint32_t target_id = 0;
    game_point_defense::Maneuver maneuver = game_point_defense::Maneuver::Unknown; // GR-058: in its last miles.
    int gun_attacks = 0;
    std::vector<uint32_t> passed_ids; // GR-059: ships it missed.

};
