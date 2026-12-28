#pragma once
#include "player_folder.hpp"
#include "game_coastline.hpp"
#include "game_sea_depth.hpp"
#include "game_land_height.hpp"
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
#include "game_visual.hpp"
#include "game_submarine_battery.hpp"
#include "game_ship_handling.hpp"
#include "game_collision.hpp"
#include "game_straight_torpedo.hpp"
#include "game_firing_arcs.hpp"
#include "game_flight.hpp"
#include "game_low_flight.hpp"
#include "game_air_operations.hpp"
#include "order_log.hpp"
#include "player_log.hpp"
#include "protocol.hpp"
#include "scenario_units.hpp"
#include "contact_designator.hpp"
#include "game_horizon.hpp"
#include "game_esm.hpp"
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

struct Entity {
    uint32_t id = 0;
    int platform_source_id = 0;
    Side side = Side::Neutral;
    bool is_missile = false;
    bool is_submarine = false; // Internal search-domain eligibility; never copied to contact knowledge.
    std::string contact_type = "surface";
    bool radar_active = false;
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
    uint32_t missile_launcher_id = 0;
    uint32_t fired_at_id = 0; // For reports only; guidance never uses it.
    MunitionProfile munition;        // GR-017
    double sam_cooldown_sec = 0.0;   // Platform launch interval, not missile state.
    char name[32]{};
    char nationality[24]{}; // From the scenario; random for neutrals (GR-031).
    char class_name[32]{};  // From the platform record: NATO names for foreign types.
    std::string map_symbol; // GR-005, from the platform record.

    double x_nm = 0.0;
    double y_nm = 0.0;
    double heading_deg = 0.0;
    double speed_kts = 0.0;
    double max_speed_kts = 0.0;
    double base_max_speed_kts = 0.0;
    // GR-033. Without an order the unit keeps its course and speed.
    std::optional<double> ordered_heading_deg, ordered_speed_kts;
    bool astern = false; // speed_kts is never negative.
    struct RoutePoint { double x_nm = 0.0, y_nm = 0.0; RouteOrders orders{}; };
    std::vector<RoutePoint> route; // GR-034: points still ahead.
    bool route_loop = false;
    uint8_t routes_finished = 0, route_passed = 0;
    double route_hold_until_sec = -1.0;      // Staying at the first point; negative when not.
    std::optional<double> route_resume_kts;  // Speed to take up again after a stop there.
    std::vector<uint32_t> following; // GR-045: own units, and contacts as this side knows them.
    double follow_nm = 0.0;
    bool fire_held = false;           // GR-030: the computer waits for a better shot. Not a rule of engagement.
    bool computer_commanded = false;  // While a player commands the rest of the side.
    uint32_t ramming_id = 0; // GR-039: always steered by the side's own contact, never by the truth.
    uint32_t joined_id = 0;  // Stuck fast to this vessel after a bow collision.
    bool joined_as_striker = false;
    double aground_until_sec = -1.0;  // GR-041.
    game_underway::Readiness readiness = game_underway::Readiness::Ready; // GR-042.
    double underway_at_sec = -1.0;    // Engines ready; negative before the order.
    game_unmanned::State unmanned;    // GR-043.
    game_unmanned::Jammer link_jammer;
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
    game_air_operations::Load load = game_air_operations::Load::None;
    game_air_operations::Host host;   // GR-050. Ships and bases that take aircraft.
    game_armor::Protection armor;     // GR-061.
    int gunnery_standard = game_gunnery::DEFAULT_STANDARD; // GR-069.
    int optical_director = 0;         // 0 none, 1 optical, 2 electro-optical.
    std::vector<game_gunnery::Splash> splashes;            // Who has been shelling it.
    bool aviation_ship() const { return host.deck != game_air_operations::Deck::None && !land_base; }
    double flying_course_deg = -1.0, flying_speed_kts = 0.0, next_deck_sec = 0.0; // GR-057: steers this for its aircraft.
    bool land_base = false;           // GR-052.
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
        return game_sensor_availability::has_current_radar_emission(*this);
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

enum class TickPhase : uint8_t {
    Clock, Orders, PlatformMovement, PlannedActions, DetectionAndContacts,
    ReactionActions, WeaponResolution
};

enum class ContactProcessingPhase : uint8_t {
    DetectionAndEvidence, IndividualPlatformKnowledge, SideKnowledgeAndFusion, TrackManagement
};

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


    // Server-only readout of the current side-owned contact knowledge lineage.
    // This is diagnostic presentation only: it does not assess, mutate, or
    // share contact knowledge and never reads target truth unless PID is set.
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
    std::vector<ContactProgress> contact_progress() const {
        std::vector<ContactProgress> result;
        for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            const auto& contacts = side == Side::Blue ? blue_contacts :
                side == Side::Red ? red_contacts : neutral_contacts;
            const auto side_logs = platform_contacts.find(side);
            const size_t first = result.size();
            for (const auto& [target_id, contact] : contacts) {
                if (contact.contact_type == "land") continue; // Bases are on the map, not found.
                const auto designation = [&](const std::string& type) {
                    const std::string full = contact_designators.format(type, contact.track_number);
                    char number[16]{};
                    std::snprintf(number, sizeof(number), " %02u", contact.track_number);
                    return full.substr(0, full.rfind('-')) + number;
                };
                ContactProgress progress;
                progress.side = side;
                progress.track_number = contact.track_number;
                progress.affiliation = contact.affiliation;
                progress.text = designation("unknown") + " > " +
                    (contact.classified && contact.contact_type != "unknown"
                        ? designation(contact.contact_type) : std::string("unclassified"));
                const Entity* target = contact.platform_identified ? find_by_id(target_id) : nullptr;
                progress.text += std::string(" > ") + (target ? target->name :
                    contact.platform_identified ? "identified" : "not identified");
                progress.text += contact.affiliation == ContactAffiliation::Friendly ? " (FRIENDLY)" :
                    contact.affiliation == ContactAffiliation::Neutral ? " (NEUTRAL)" :
                    contact.affiliation == ContactAffiliation::Hostile ? " (HOSTILE)" : " (UNKNOWN)";
                bool radar = false, esm = false, sonar = false, echo = false,
                     intercept = false, visual = false;
                if (side_logs != platform_contacts.end())
                    for (const auto& [observer_id, targets] : side_logs->second) {
                        (void)observer_id;
                        const auto local = targets.find(target_id);
                        if (local == targets.end()) continue;
                        radar |= !local->second.radar_observations.empty();
                        esm |= !local->second.esm_observations.empty();
                        echo |= !local->second.active_sonar_observations.empty();
                        visual |= !local->second.visual_observations.empty();
                        for (const auto& sample : local->second.sonar_observations)
                            (sample.kind == SonarObservationKind::AcousticIntercept ? intercept : sonar) = true;
                    }
                for (const auto& [held, name] : {std::pair{radar, "radar"}, {esm, "ESM"},
                        {sonar, "sonar"}, {echo, "echo"}, {intercept, "intercept"}, {visual, "visual"}})
                    if (held) progress.evidence += (progress.evidence.empty() ? "" : ", ") + std::string(name);
                result.push_back(std::move(progress));
            }
            std::sort(result.begin() + static_cast<std::ptrdiff_t>(first), result.end(),
                [](const ContactProgress& a, const ContactProgress& b) {
                    return a.track_number < b.track_number;
                });
        }
        return result;
    }

    std::vector<std::string> contact_lineage_diagnostics() const {
        std::vector<std::string> lines;
        for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            const auto& contacts = side == Side::Blue ? blue_contacts :
                side == Side::Red ? red_contacts : neutral_contacts;
            const auto side_logs = platform_contacts.find(side);
            for (const auto& [target_id, contact] : contacts) {
                std::ostringstream line;
                const std::string initial = contact_designators.format("unknown", contact.track_number);
                line << "[LINEAGE " << player_side_name(side) << "] " << initial;
                if (contact.classified && contact.contact_type != "unknown")
                    line << " > " << contact_designators.format(contact.contact_type, contact.track_number);
                switch (contact.affiliation) {
                    case ContactAffiliation::Friendly: line << " > FRIENDLY"; break;
                    case ContactAffiliation::Neutral: line << " > NEUTRAL"; break;
                    case ContactAffiliation::Hostile: line << " > HOSTILE"; break;
                    case ContactAffiliation::Unknown: break;
                }
                if (contact.affiliation != ContactAffiliation::Unknown &&
                    contact.affiliation_manually_assigned)
                    line << "[operator]";
                if (contact.platform_identified) {
                    const auto target = std::find_if(entities.begin(), entities.end(),
                        [target_id](const Entity& entity) { return entity.id == target_id; });
                    line << " > ";
                    if (target != entities.end() && target->name[0] != '\0')
                        line << target->name;
                    else
                        line << "IDENTIFIED PLATFORM";
                }

                // Classification provenance is observer-local and records the
                // actual evidence role that supported each knowledge transition.
                if (side_logs != platform_contacts.end()) {
                    for (const auto& [observer_id, targets] : side_logs->second) {
                        const auto local = targets.find(target_id);
                        if (local == targets.end()) continue;
                        if (!local->second.classification_history.empty()) {
                            for (const auto& transition : local->second.classification_history)
                                line << " | HISTORY[observer#" << observer_id << "]{" << transition << "}";
                        }
                        if (local->second.classified && !local->second.classification_reason.empty())
                            line << " | CLASSIFIED_BY[observer#" << observer_id << "]{"
                                 << local->second.classification_reason << "}";
                        if (local->second.platform_identified)
                            line << " | IDENTIFIED_BY[observer#" << observer_id << "]{"
                                 << local->second.identification_reason << "}";
                    }
                }

                // Show all recorded observation families separately from the
                // evidence that actually supported classification.
                std::vector<std::string> sources;
                if (side_logs != platform_contacts.end()) {
                    for (const auto& [observer_id, targets] : side_logs->second) {
                        const auto local = targets.find(target_id);
                        if (local == targets.end()) continue;
                        for (const auto& sample : local->second.radar_observations)
                            sources.push_back("RADAR#" + std::to_string(sample.sensor_id) +
                                              "@" + std::to_string(observer_id));
                        for (const auto& sample : local->second.esm_observations)
                            sources.push_back("ESM#" + std::to_string(sample.receiver_sensor_id) +
                                              "@" + std::to_string(observer_id));
                        for (const auto& sample : local->second.sonar_observations)
                            sources.push_back((sample.kind == SonarObservationKind::AcousticIntercept
                                                  ? "INTERCEPT#" : "SONAR-P#") + std::to_string(sample.sensor_id) +
                                              "@" + std::to_string(observer_id));
                        for (const auto& sample : local->second.active_sonar_observations)
                            sources.push_back("SONAR-A#" + std::to_string(sample.sensor_id) +
                                              "@" + std::to_string(observer_id));
                        for (const auto& sample : local->second.visual_observations)
                            sources.push_back("VISUAL#" + std::to_string(sample.sensor_id) +
                                              "@" + std::to_string(observer_id));
                    }
                }
                line << " | EVIDENCE{";
                if (sources.empty()) line << "none";
                else {
                    const size_t shown = std::min<size_t>(sources.size(), 8);
                    for (size_t i = 0; i < shown; ++i) {
                        if (i) line << ",";
                        line << sources[i];
                    }
                    if (sources.size() > shown) line << ",+" << (sources.size() - shown);
                }
                line << "}";
                lines.push_back(line.str());
            }
        }
        return lines;
    }

    const std::deque<SideEvent>& events_for_side(Side side) const {
        const auto it = client_event_history.find(side);
        if (it != client_event_history.end()) return it->second;
        static const std::deque<SideEvent> empty;
        return empty;
    }

    void queue_side_event(Side side, const std::string& text) {
        if (answer && answer->side == side) answer->hear(text);
        auto& backlog = client_event_history[side];
        // Sensors report so often that they would push out what matters to somebody who
        // comes back later (GR-065).
        const bool routine = player_log::routine(text); // GR-070.
        backlog.push_back({++next_client_event_sequence[side], text, routine});
        size_t& reports = routine_events[side];
        reports += routine;
        const auto drop = [&](auto entry) { reports -= entry->routine; backlog.erase(entry); };
        if (reports > ROUTINE_EVENT_LIMIT) drop(std::find_if(backlog.begin(), backlog.end(), [](const SideEvent& e) { return e.routine; }));
        if (backlog.size() - reports > CLIENT_EVENT_HISTORY_LIMIT) drop(std::find_if(backlog.begin(), backlog.end(), [](const SideEvent& e) { return !e.routine; }));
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

    Simulation() {
        std::string ignored_error;
#ifdef HARPOON_SOURCE_DIR
        contact_designators.load(
            std::filesystem::path(HARPOON_SOURCE_DIR) / "config" / "contact_designators.json",
            ignored_error);
#else
        contact_designators.load("config/contact_designators.json", ignored_error);
#endif
    }

    void log_event(const char* fmt, ...) {
        char msg[256];
        va_list args;
        va_start(args, fmt);
        std::vsnprintf(msg, sizeof(msg), fmt, args);
        va_end(args);

        char full[300];
        std::snprintf(full, sizeof(full), "[T+%06.1fs] %s", sim_time, msg);
        event_log.emplace_back(full);
        last_event_line = full;
        if (answer && std::string_view(msg).rfind("HELM", 0) == 0 &&
            std::string_view(msg).find(std::string("[") + side_str(answer->side) + "]") != std::string_view::npos) answer->hear(msg); // About the unit itself.
        else if (answer && std::string_view(msg).find("REJECTED: ") != std::string_view::npos) answer->refused = true;

        // Only side-owned, non-target-disclosing system messages may be
        // forwarded verbatim. Enemy launches, impacts, seeker identities and
        // authoritative target names stay on the server. Explicitly authored
        // side-safe events carry those observations separately.
        const std::string body(msg);
        const bool safe_own_event =
            body.rfind("DEFENSE DOCTRINE:", 0) == 0 ||
            body.rfind("OFFENSE WRA:", 0) == 0 ||
            body.rfind("EMCON:", 0) == 0 ||
            body.rfind("SYSTEMS:", 0) == 0 ||
            body.rfind("COUNTERMEASURES:", 0) == 0 ||
            body.rfind("GUNFIRE REJECTED:", 0) == 0 ||
            body.rfind("WEAPON RELEASE REJECTED:", 0) == 0 ||
            body.rfind("LAUNCH REJECTED:", 0) == 0;
        if (safe_own_event) {
            for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
                const std::string tag = std::string("[") + side_str(side) + "]";
                if (body.find(tag) != std::string::npos) {
                    // Rejection diagnostics may mention an authoritative
                    // "target #<entity-id>". Replace it with the viewer's
                    // side-local designation before forwarding.
                    std::string client_line(full);
                    const std::string marker = "target #";
                    const auto at = client_line.find(marker);
                    if (at != std::string::npos) {
                        const size_t first = at + marker.size();
                        size_t end = first;
                        while (end < client_line.size() &&
                               client_line[end] >= '0' && client_line[end] <= '9')
                            ++end;
                        if (end > first) {
                            uint32_t entity_id = 0;
                            try { entity_id = static_cast<uint32_t>(
                                std::stoul(client_line.substr(first, end - first)));
                            } catch (...) { entity_id = 0; }
                            const SideContact* observed = contact_for(side, entity_id);
                            const std::string replacement = observed
                                ? contact_designators.format(observed->contact_type,
                                                             observed->track_number)
                                : "unavailable contact";
                            client_line.replace(at, end - at, replacement);
                        }
                    }
                    queue_side_event(side, client_line);
                }
            }
        }
    }

    void log_side_sensor_event(Side viewer_side,
                               const std::string& client_message,
                               const std::string& server_message) {
        char client_full[384]{};
        char server_full[512]{};
        std::snprintf(client_full, sizeof(client_full), "[T+%06.1fs] %s",
                      sim_time, client_message.c_str());
        std::snprintf(server_full, sizeof(server_full), "[T+%06.1fs] %s",
                      sim_time, server_message.c_str());
        event_log.emplace_back(server_full);
        last_event_line = server_full;
        if (viewer_side == Side::Blue) blue_client_event_line = client_full;
        else if (viewer_side == Side::Red) red_client_event_line = client_full;
        else neutral_client_event_line = client_full;
        queue_side_event(viewer_side, client_full);
    }

    void reject_out_of_action(const Entity& ship, const WeaponInventoryItem& weapon) {
        log_event("LAUNCH REJECTED: [%s] %s %s %s", side_str(ship.side), ship.name, weapon.name.c_str(),
            ship.crash_diving ? "cannot fire during a crash dive" : ship.vehicle_waits() ? "can only be fired under direct control" : "is out of action");
    }

    // Harpoon V 14.1.2: one torpedo or missile worth 60% of a ship can break its keel.
    bool breaks_keel(const Entity& shot, const Entity& target, bool torpedo) const {
        return !target.is_submarine && target.vertical.domain == OperatingDomain::Surface &&
            game_damage::can_break_keel(target.max_dp, shot.missile_damage_dp) &&
            weapon_roll(shot, target.id, 6) < (torpedo ? game_damage::TORPEDO_KEEL_BREAK : game_damage::MISSILE_KEEL_BREAK);
    }

    #include "sim_armor.inc"

    game_critical_hits::Source impact_source(const Entity& shot, const Entity& target) const {
        using game_critical_hits::Cause;
        const bool torpedo = shot.munition.kind == Munition::Torpedo;
        const bool rocket = shot.munition.kind == Munition::AswRocket;
        game_critical_hits::Source source{torpedo ? Cause::Torpedo : rocket ? Cause::Rocket : Cause::Missile, static_cast<double>(shot.missile_damage_dp),
                shot.munition.caliber_mm, torpedo && follows_wake(shot, target), !rocket && breaks_keel(shot, target, torpedo)};
        if (source.cause == Cause::Missile) {
            source.penetration_cm = shot.munition.penetration_cm;
            source.on_deck = shot.popped || shot.vertical.altitude_m.value_or(0.0) > game_vertical_motion::VERY_LOW_ALTITUDE_M;
        }
        source.contact_fuze = shot.munition.contact_fuze;
        source.from_bow_deg = heading_to(target, shot.x_nm, shot.y_nm) - target.heading_deg;
        return source;
    }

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
    std::map<Side, std::set<uint32_t>> attackers; // Identified ships that attacked a side, which does not forget them.
    int damage_die(const Entity& e, int sides) {
        const double roll = game_radar_detection_roll(e.id, ++damage_rolls, 0x270000, sim_time);
        return std::min(sides, 1 + static_cast<int>(roll * sides));
    }

    void tell_damage(const Entity& e, const char* category, const std::string& text) {
        const std::string line = std::string(category) + ": [" + side_str(e.side) + "] " + e.name + ": " + text;
        char own[384]{};
        std::snprintf(own, sizeof(own), "[T+%06.1fs] %s", sim_time, line.c_str());
        queue_side_event(e.side, own);
        log_event("%s", line.c_str());
    }

    void sink(Entity& e, const char* why) {
        e.dp = 0;
        e.alive = false;
        tell_damage(e, "IMPACT", std::string(why) + (e.is_submarine ? " — SUBMARINE SUNK!" : " — SHIP SUNK!"));
    }

    // Top speed after hull damage, propulsion hits, steering, flooding and power loss.
    static void update_speed_limit(Entity& e) {
        double fraction = e.max_dp > 0 ? game_damage::speed_fraction(e.max_dp, e.max_dp - e.dp) : 1.0;
        fraction = std::max(0.0, fraction - 0.25 * e.damage.engineering * (e.single_shaft ? 2 : 1));
        if (e.damage.rudder_disabled) fraction = std::min(fraction, 1.0 / 3.0);
        fraction *= std::pow(game_collision::BOW_DAMAGE_SPEED, e.damage.bows_damaged);
        if (e.damage.power_out || e.damage.abandoned()) fraction = 0.0;
        e.max_speed_kts = e.base_max_speed_kts * fraction;
        if (e.severity(e.damage.flood_pct) >= game_critical_hits::Severity::Major)
            e.max_speed_kts = std::min(e.max_speed_kts, 15.0);
        if (!e.handles_as_ship()) e.speed_kts = std::min(e.speed_kts, e.max_speed_kts);
    }

    double speed_limit_kts(const Entity& e, bool lookout = true) const {
        if (e.joined_id || e.aground_until_sec >= 0.0) return 0.0;
        if (e.flight.fitted())
            return std::min(e.max_speed_kts, game_flight::top_speed_kts(e.flight.spec, e.vertical.altitude_m.value_or(0.0), e.flight.tanks > 0, e.low.where == game_low_flight::Where::Hills));
        if (!e.handles_as_ship()) return e.max_speed_kts;
        double limit = e.max_speed_kts;
        if (e.readiness == game_underway::Readiness::ColdIron) return 0.0;
        if (e.readiness == game_underway::Readiness::InportSteaming) limit = std::min(limit, e.base_max_speed_kts * game_underway::INPORT_SPEED);
        if (e.is_submarine && !e.submerged() && e.surfaced_max_speed_kts > 0.0) limit = std::min(limit, e.surfaced_max_speed_kts);
        if (!e.diesels_running()) limit = game_submarine_battery::limit_kts(e.battery, limit);
        if (lookout && e.lookout_limit_kts > 0.0) limit = std::min(limit, e.lookout_limit_kts);
        return e.press_on ? limit : std::min(limit, sea_limit_kts(e));
    }
    double sea_limit_kts(const Entity& e) const {
        return game_ship_handling::sea_limit_kts(e.hull(), e.is_submarine, e.submerged(), sea_state);
    }

    // GR-033: what the sea does to a ship that will not slow down.
    void pound(Entity& e, double dt_sec) {
        namespace handling = game_ship_handling;
        const double limit = sea_limit_kts(e);
        const bool heave_to = handling::must_heave_to(e.base_max_speed_kts, limit);
        if (!e.press_on || e.speed_kts <= (heave_to ? handling::HEAVE_TO_MAX_KTS : limit + 0.05)) { e.pounding_sec = 0.0; return; }
        if (e.pounding_sec == 0.0)
            tell_damage(e, "HELM", heave_to ? "must heave to, or it will be lost in 3 min" : "pounding in heavy seas");
        e.pounding_sec += dt_sec;
        if (e.pounding_sec < handling::TURN_SEC) return;
        e.pounding_sec = dt_sec; // The next three minutes, without another warning.
        if (heave_to) { sink(e, "foundered in heavy seas"); return; }
        if (damage_die(e, 100) > std::lround(handling::pounding_chance(e.speed_kts, limit, e.base_max_speed_kts) * 100.0)) return;
        std::vector<std::string> report;
        double secondary_dp = 0.0;
        const auto dome = std::find_if(e.sonars.begin(), e.sonars.end(), [](const SonarSensorRuntime& sonar) { return sonar.array_type == SonarArrayType::Hull; });
        const auto part = handling::pounding_damage(damage_die(e, 6));
        if (part == handling::Pounding::SonarDome && dome != e.sonars.end()) {
            report.push_back(std::string(dome->name) + " lost");
            e.sonars.erase(dome);
            sensors_changed(e);
        } else if (part == handling::Pounding::Steering) {
            apply_critical_hit(e, game_critical_hits::Hit::Rudder, 1.0, false, secondary_dp, report);
        } else {
            report.push_back("hull plates buckled");
            apply_critical_hit(e, game_critical_hits::Hit::Flooding, 1.0, false, secondary_dp, report);
        }
        if (!e.alive) return;
        update_speed_limit(e);
        std::string text = "heavy seas";
        for (const auto& item : report) text += (&item == &report.front() ? ": " : ", ") + item;
        tell_damage(e, "DAMAGE", text);
        if (secondary_dp > 0.0) apply_hull_damage(e, secondary_dp, "Flooding");
    }

    // GR-035: 250 yards, or 100 with small craft, is too close. One throw each
    // time two vessels come that near.
    void check_collisions() {
        namespace crash = game_collision;
        std::vector<Entity*> afloat;
        for (auto& e : entities)
            if (e.alive && (e.hovers() || (e.handles_as_ship() &&
                (e.vertical.domain == OperatingDomain::Surface || e.vertical.domain == OperatingDomain::Periscope)))) afloat.push_back(&e);
        std::set<std::pair<uint32_t, uint32_t>> close;
        for (Entity* e : afloat) {
            const bool rudder_ok = !e->damage.rudder_jammed && !e->damage.rudder_disabled;
            if (e->mobility_seen_kts > e->max_speed_kts + 1e-6 || (e->rudder_seen_ok && !rudder_ok)) e->mobility_lost_sec = sim_time;
            e->mobility_seen_kts = e->max_speed_kts; e->rudder_seen_ok = rudder_ok;
            if (sim_time - e->mobility_lost_sec <= crash::CASUALTY_SEC) continue; // Keep how it sailed before.
            e->steady_course_deg = e->course_made_good_deg(); e->steady_speed_kts = e->speed_kts;
        }
        for (size_t i = 0; i < afloat.size(); ++i)
            for (size_t k = i + 1; k < afloat.size(); ++k) {
                Entity& a = *afloat[i]; Entity& b = *afloat[k];
                Entity* rammer = a.ramming_id == b.id ? &a : b.ramming_id == a.id ? &b : nullptr;
                if (a.is_submarine && b.is_submarine && a.submerged() != b.submerged()) continue;
                if (a.is_submarine && b.is_submarine && a.submerged() && !rammer) continue; // Only by ramming on purpose.
                const bool helicopter = a.hovers() || b.hovers(); // GR-053. As near as small craft.
                const double range = distance(a, b), danger = helicopter ? crash::distance_nm(5, 5) : crash::distance_nm(a.hull().size, b.hull().size);
                const auto pair = std::minmax(a.id, b.id);
                const bool already = passing_close.contains(pair);
                if (range > danger * (already ? 1.5 : 1.0)) continue;
                close.insert(pair);
                if (already || !a.alive || !b.alive) continue;
                const auto vessel = [&](const Entity& own, const Entity& other) {
                    return crash::Vessel{own.hull().size, own.speed_kts, own.course_made_good_deg(), heading_to(own, other.x_nm, other.y_nm),
                        static_cast<double>(own.max_dp), own.merchant_hull, own.damage.bridge_out, own.damage.rudder_jammed || own.damage.rudder_disabled};
                };
                const auto one = vessel(a, b), two = vessel(b, a);
                const double visibility = sighting.visibility(sighting.is_night(sim_time, map_center_lat, map_center_lon), game_sensor_environment.rain, sim_time);
                const bool casualty = a.side == b.side && std::max(a.mobility_lost_sec, b.mobility_lost_sec) >= sim_time - crash::CASUALTY_SEC &&
                    crash::in_company(a.steady_course_deg, a.steady_speed_kts, b.steady_course_deg, b.steady_speed_kts);
                const int modifiers = !rammer ? crash::modifiers(one, two, visibility, casualty)
                    : rammer == &a ? crash::ram_modifiers(one, two, b.submerged()) : crash::ram_modifiers(two, one, a.submerged());
                const int throw_total = damage_die(a, 10) + damage_die(b, 10) + modifiers;
                if (rammer) {
                    // Whoever sees it coming knows it was no accident.
                    Entity& target = rammer == &a ? b : a;
                    auto& seen = target.side == Side::Blue ? blue_contacts : target.side == Side::Red ? red_contacts : neutral_contacts;
                    if (const auto it = seen.find(rammer->id); it != seen.end()) it->second.automatic.attacked_us = true;
                }
                if (throw_total < crash::COLLISION_TOTAL) {
                    tell_damage(a, "HELM", "near collision");
                    if (b.side != a.side) tell_damage(b, "HELM", "near collision");
                    continue;
                }
                const auto dice = [&](Entity& e) { return damage_die(e, 10) + damage_die(e, 10) + damage_die(e, 10); };
                const int percent_a = dice(a), percent_b = dice(b);
                const auto result = crash::resolve(one, two, percent_a, percent_b);
                const auto suffer = [&](Entity& e, double damage, double kept, bool bow, bool locked) {
                    if (e.hovers()) return this->crash(e, "was run into while it hovered");
                    if (helicopter) return apply_hull_damage(e, damage, "Collision", {game_critical_hits::Cause::Collision});
                    tell_damage(e, "DAMAGE", bow ? "rammed another vessel" : "collided with another vessel");
                    if (bow) ++e.damage.bows_damaged;
                    e.speed_kts *= kept;
                    if (locked && e.speed_kts > 0.0) { e.helm = HelmMode::CrashStop; e.route.clear(); }
                    update_speed_limit(e);
                    apply_hull_damage(e, damage, "Collision", {game_critical_hits::Cause::Collision});
                };
                a.ramming_id = b.ramming_id = 0;
                suffer(a, result.damage_a, result.speed_a, result.bow_a, result.locked);
                suffer(b, result.damage_b, result.speed_b, result.bow_b, result.locked);
                if (!result.locked || helicopter) continue;
                Entity& striker = result.bow_a ? a : b;
                Entity& struck = result.bow_a ? b : a;
                if (!striker.alive || !struck.alive) {
                    // Cut in two: the striker carries on, a quarter slower.
                    if (striker.alive && striker.helm == HelmMode::CrashStop) striker.helm = HelmMode::Standard;
                    striker.speed_kts *= 0.75;
                    continue;
                }
                striker.joined_id = struck.id; struck.joined_id = striker.id;
                striker.joined_as_striker = true; struck.joined_as_striker = false;
                striker.backing_sec = 0.0;
                tell_damage(striker, "HELM", "stuck in the other vessel; order astern to pull clear");
                if (struck.side != striker.side) tell_damage(struck, "HELM", "held fast by the other vessel");
            }
        passing_close = std::move(close);
    }
    std::set<std::pair<uint32_t, uint32_t>> passing_close;

    // GR-039: steers to meet the target where the side's contact says it will be.
    void follow_ram(Entity& e) {
        if (!e.ramming_id) return;
        const SideContact* contact = contact_for(e.side, e.ramming_id);
        const char* why = e.damage.bridge_out ? "the bridge is out of action" :
            !contact || !is_positional(contact->kind) ? "the contact is lost" : nullptr;
        if (why) {
            e.ramming_id = 0;
            tell_damage(e, "HELM", std::string("ram broken off: ") + why);
            return;
        }
        double x = contact->estimated_x_nm - e.x_nm, y = contact->estimated_y_nm - e.y_nm;
        const double course = contact->estimated_heading_deg, speed = contact->motion_known ? contact->estimated_speed_kts : 0.0;
        const double seconds = game_missile_guidance::intercept_seconds(x, y, course, speed, e.speed_kts);
        if (seconds > 0.0) {
            x += std::sin(course * game_esm::rad) * speed * seconds / 3600.0;
            y += std::cos(course * game_esm::rad) * speed * seconds / 3600.0;
        }
        e.ordered_heading_deg = std::fmod(std::atan2(x, y) / game_esm::rad + 360.0, 360.0);
    }

    // GR-045. False when it is no longer there, or no longer known where.
    bool followed_motion(const Entity& e, uint32_t id, game_follow::Motion& motion) {
        double course = 0.0, speed = 0.0;
        if (const Entity* unit = find_by_id(id); unit && unit->side == e.side) {
            if (!unit->alive) return false;
            motion.x_nm = unit->x_nm; motion.y_nm = unit->y_nm;
            course = unit->course_made_good_deg(); speed = unit->speed_kts;
        } else {
            const SideContact* contact = contact_for(e.side, id);
            if (!contact || !is_positional(contact->kind)) return false;
            motion.x_nm = contact->estimated_x_nm; motion.y_nm = contact->estimated_y_nm;
            if (contact->motion_known) { course = contact->estimated_heading_deg; speed = contact->estimated_speed_kts; }
        }
        motion.east_kts = std::sin(course * game_esm::rad) * speed;
        motion.north_kts = std::cos(course * game_esm::rad) * speed;
        return true;
    }
    void follow_others(Entity& e) {
        if (e.following.empty()) return;
        const auto stop = [&](const char* why) { e.following.clear(); tell_damage(e, "HELM", std::string("stops following: ") + why); };
        if (e.damage.bridge_out) return stop("the bridge is out of action");
        if (e.unmanned.fitted && !e.unmanned.link) return stop("no control link");
        game_follow::Motion middle{};
        const size_t before = e.following.size();
        std::erase_if(e.following, [&](uint32_t id) {
            game_follow::Motion one{};
            if (!followed_motion(e, id, one)) return true;
            middle.x_nm += one.x_nm; middle.y_nm += one.y_nm; middle.east_kts += one.east_kts; middle.north_kts += one.north_kts;
            return false;
        });
        if (e.following.empty()) return stop("lost sight of it, holding course");
        if (e.following.size() < before) tell_damage(e, "HELM", "has lost one of those it follows");
        const double count = static_cast<double>(e.following.size());
        middle.x_nm /= count; middle.y_nm /= count; middle.east_kts /= count; middle.north_kts /= count;
        const bool ship = e.handles_as_ship();
        // An aircraft keeps up without afterburner.
        const double fastest = e.flight.fitted() ? std::min(speed_limit_kts(e), e.flight.spec.bands[game_flight::band_index(e.vertical.altitude_m.value_or(0.0))].military)
            : ship ? speed_limit_kts(e) : e.max_speed_kts;
        const auto helm = game_follow::steer(e.x_nm, e.y_nm, e.heading_deg, middle, e.follow_nm,
            ship ? game_follow::SHIP_CLOSING_SEC : game_follow::AIRCRAFT_CLOSING_SEC, fastest,
            e.is_submarine ? game_follow::SUBMARINE_CLOSING_KTS : 1.0e9);
        e.ordered_speed_kts = helm.speed_kts;
        // GR-049: too slow to stay beside it, an aeroplane flies circles around it.
        if (e.flight.fitted() && helm.speed_kts < minimum_kts(e)) {
            e.ordered_speed_kts = game_flight::LOITER_SPEED * e.flight.spec.bands[game_flight::band_index(altitude_of(e))].cruise;
            return circle(e, middle.x_nm, middle.y_nm, std::max(1.0, e.follow_nm));
        }
        if (e.steers_gradually()) { e.ordered_heading_deg = helm.course_deg; return; }
        if (!e.damage.rudder_jammed) e.heading_deg = helm.course_deg;
        e.ordered_heading_deg = e.heading_deg;
        e.speed_kts = helm.speed_kts;
    }
    bool follows(const Entity& e, uint32_t id, int depth = 0) {
        return depth < 32 && std::any_of(e.following.begin(), e.following.end(), [&](uint32_t next) {
            const Entity* other = next == id ? nullptr : find_by_id(next);
            return next == id || (other && other->side == e.side && follows(*other, id, depth + 1)); });
    }
    void order_follow(Entity& e, const CommandPacket& cmd) {
        const auto refuse = [&](const char* why) { tell_damage(e, "HELM", std::string("cannot follow: ") + why); };
        if (cmd.follow_count == 0) {
            if (!e.following.empty()) { e.following.clear(); tell_damage(e, "HELM", "stops following, holding course"); }
            return;
        }
        if (e.land_base) return refuse("a base stays where it is");
        if (e.damage.bridge_out) return refuse("the bridge is out of action");
        std::vector<uint32_t> wanted; std::string names;
        for (size_t i = 0; i < cmd.follow_count; ++i) {
            const Entity* own = cmd.follow[i] <= std::numeric_limits<uint32_t>::max() ? find_by_id(static_cast<uint32_t>(cmd.follow[i])) : nullptr;
            uint32_t id = 0; std::string name;
            if (own && own->side == e.side) {
                if (own->id == e.id || !own->alive || own->is_missile) return refuse("no such unit");
                if (follows(*own, e.id)) return refuse((std::string(own->name) + " follows it").c_str());
                id = own->id; name = own->name;
            } else {
                const SideContact* contact = contact_for_handle(e.side, cmd.follow[i]);
                if (!contact) return refuse("no such contact");
                if (!is_positional(contact->kind)) return refuse("the contact has no position");
                const Entity* target = find_by_id(contact->target_id);
                id = contact->target_id;
                name = contact->platform_identified && target ? target->name : contact_designators.format(contact->contact_type, contact->track_number);
            }
            if (std::find(wanted.begin(), wanted.end(), id) != wanted.end()) continue;
            wanted.push_back(id);
            names += (names.empty() ? "" : ", ") + name;
        }
        e.following = std::move(wanted);
        e.follow_nm = std::clamp<double>(cmd.follow_nm, game_follow::MIN_NM, game_follow::MAX_NM);
        e.route.clear(); e.ramming_id = 0;
        stop_returning(e);
        if (e.unmanned.waiting) { e.unmanned.waiting.reset(); e.unmanned.direct_at_sec = -1.0; }
        char distance[24]; std::snprintf(distance, sizeof(distance), " at %.3g nm", e.follow_nm);
        tell_damage(e, "HELM", "follows " + names + distance);
    }
    void set_computer_command(Entity& e, bool on) {
        if (e.computer_commanded == on) return;
        e.computer_commanded = on;
        if (on) e.press_on = false;
        e.fire_held = false;
        if (!unattended.contains(e.side)) tell_damage(e, "HELM", on ? "now under the computer's command" : "back under your command");
    }

    // Joined ships part when one sinks or the striker has backed down for a turn.
    void hold_joined(Entity& e, double dt_sec) {
        if (!e.joined_id) return;
        Entity* other = find_by_id(e.joined_id);
        if (other && other->alive) {
            // Submarines have no astern order, so any speed will do for them.
            const double ordered = e.ordered_speed_kts.value_or(0.0);
            const bool backing = e.joined_as_striker && !e.damage.power_out && (e.is_submarine ? ordered > 0.0 : ordered < 0.0);
            e.backing_sec = backing ? e.backing_sec + dt_sec : 0.0;
            if (e.backing_sec < game_collision::BREAK_FREE_SEC) return;
            other->joined_id = 0;
            tell_damage(*other, "HELM", "clear of the other vessel");
        }
        e.joined_id = 0;
        tell_damage(e, "HELM", "clear of the other vessel");
    }

    void order_ram(Entity& ship, uint64_t handle) {
        const SideContact* contact = contact_for_handle(ship.side, handle);
        const Entity* target = resolve_contact_target(ship.side, handle);
        const char* why = !target ? "no such contact" : !ship.handles_as_ship() ? "this unit cannot ram" :
            ship.damage.bridge_out ? "the bridge is out of action" : ship.joined_id ? "it is stuck in another vessel" :
            ship.aground_until_sec >= 0.0 ? "it is aground" :
            ship.readiness != game_underway::Readiness::Ready ? "its engines are not ready" :
            !is_positional(contact->kind) ? "the contact has no position" :
            target->vertical.domain == OperatingDomain::Air ? "the contact is an aircraft" :
            target->land_base ? "the contact is on land" : nullptr;
        if (why) { tell_damage(ship, "HELM", std::string("cannot ram: ") + why); return; }
        ship.ramming_id = target->id;
        ship.route.clear(); ship.following.clear();
        tell_damage(ship, "HELM", "steering to ram");
    }

    // GR-034: true when the route was accepted.
    bool order_route(Side side, const RoutePacket& order, bool by_computer = false) {
        Entity* unit = order.protocol_version == NETWORK_PROTOCOL_VERSION && order.count <= MAX_ROUTE_POINTS &&
            order.append <= 1 && order.loop <= 1 && order.edit <= 1 ? find_by_id(order.controlled_id) : nullptr;
        if (!unit || !unit->alive || unit->is_missile || unit->land_base || unit->side != side) return false;
        if (by_computer && (unit->flight.returning_to || unit->flight.refuel_from)) return false; // GR-049: it is going home for fuel.
        for (size_t i = 0; i < order.count; ++i)
            if (!std::isfinite(order.x_nm[i]) || !std::isfinite(order.y_nm[i]) ||
                std::hypot(order.x_nm[i], order.y_nm[i]) > 10000.0 || !game_route::valid(order.orders[i])) return false;
        if (unit->damage.bridge_out) {
            log_event("HELM REJECTED: [%s] %s bridge is out of action", side_str(side), unit->name);
            return false;
        }
        if (unit->unmanned.fitted && !unit->unmanned.link) {
            tell_damage(*unit, "HELM", "no control link, route not received");
            return false;
        }
        if (unit->unmanned.waiting) { unit->unmanned.waiting.reset(); unit->unmanned.direct_at_sec = -1.0; }
        if (unit->route.size() * order.append + order.count > MAX_ROUTE_POINTS) {
            log_event("HELM REJECTED: [%s] %s route is full", side_str(side), unit->name);
            return false;
        }
        if (order.loop && !order.append && !game_route::can_repeat(order)) {
            log_event("HELM REJECTED: [%s] %s route is too small to repeat", side_str(side), unit->name);
            return false;
        }
        std::vector<Entity::RoutePoint> next;
        if (order.append) next = unit->route;
        for (size_t i = 0; i < order.count; ++i) next.push_back({order.x_nm[i], order.y_nm[i], order.orders[i]});
        const bool loop = order.append && !unit->route.empty() ? unit->route_loop : order.loop && !order.append;
        if (order.edit && !order.append)
            for (uint8_t passed = static_cast<uint8_t>(unit->route_passed - order.based_on); passed && !next.empty(); --passed) {
                if (loop) next.push_back(next.front());
                next.erase(next.begin());
            }
        // A stay goes on unless its point was changed.
        const bool same = !next.empty() && !unit->route.empty() && next.front().x_nm == unit->route.front().x_nm &&
            next.front().y_nm == unit->route.front().y_nm && game_route::same(next.front().orders, unit->route.front().orders);
        if (!same) end_hold(*unit, !next.empty() && !unit->route.empty());
        unit->route = std::move(next);
        unit->route_loop = loop;
        unit->ramming_id = 0; unit->following.clear();
        if (order.count) stop_returning(*unit);
        if (!by_computer) set_computer_command(*unit, false);
        if (unit->handles_as_ship() && !unattended.contains(side)) {
            double x = unit->x_nm, y = unit->y_nm;
            auto legs = unit->route;
            if (loop && !legs.empty()) legs.push_back(legs.front());
            for (const auto& point : legs) {
                if (shore_between(x, y, point.x_nm, point.y_nm)) { tell_damage(*unit, "HELM", "the route crosses land"); break; }
                x = point.x_nm; y = point.y_nm;
            }
        }
        return true;
    }

    Mission* find_mission(Side side, uint8_t id) {
        for (auto& mission : missions[side]) if (mission.id == id) return &mission;
        return nullptr;
    }
    // GR-044: the orders a unit carries out.
    Strategy& orders_for(Side side, uint8_t mission) {
        Mission* own = find_mission(side, mission);
        return own ? own->orders : side_strategy[side];
    }

    // GR-038, GR-044: what the side, or one of its missions, is to do from now on;
    // or an end to a mission; or who carries it out.
    bool order_strategy(Side side, const StrategyPacket& order) {
        if (order.protocol_version != NETWORK_PROTOCOL_VERSION) return false;
        auto& list = missions[side];
        if (order.order == MissionOrder::Assign) {
            Entity* unit = find_by_id(order.unit);
            Mission* mission = find_mission(side, order.mission);
            if (!unit || !unit->alive || unit->is_missile || unit->side != side || (order.mission && !mission)) return false;
            if (unit->mission == order.mission) return true;
            unit->mission = order.mission;
            side_weapon_event(side, std::string("MISSION: ") + unit->name + (mission ? std::string(" joins ") + mission->name : std::string(" has no mission")));
            follow_orders(side);
            return true;
        }
        if (order.order == MissionOrder::Delete) {
            Mission* mission = find_mission(side, order.mission);
            if (!mission) return false;
            side_weapon_event(side, std::string("MISSION: ") + mission->name + " is ended");
            for (auto& e : entities) if (e.side == side && e.mission == order.mission) e.mission = 0;
            std::erase_if(list, [&](const Mission& m) { return m.id == order.mission; });
            follow_orders(side);
            return true;
        }
        if (order.order != MissionOrder::Set || !game_strategy::problem(order.strategy).empty()) return false;
        Strategy orders = order.strategy;
        game_doctrine::tidy_rules(orders);
        if (order.mission == 0) {
            if (side_strategy[side] == orders) return true;
            side_strategy[side] = orders;
            log_event("DOCTRINE: [%s] %s", side_str(side), orders.style.name);
            follow_orders(side);
            return true;
        }
        if (std::memchr(order.name, '\0', sizeof(order.name)) == nullptr || !order.name[0]) return false;
        Mission* mission = find_mission(side, order.mission);
        if (order.mission == NEW_MISSION) {
            if (list.size() >= MAX_MISSIONS) return false;
            Mission fresh;
            for (fresh.id = 1; find_mission(side, fresh.id);) ++fresh.id;
            list.push_back(fresh);
            mission = &list.back();
        }
        if (!mission) return false;
        // Scenario files and players tell missions apart by name.
        game_strategy::set_text(mission->name, order.name);
        for (int n = 2; std::any_of(list.begin(), list.end(), [&](const Mission& m) { return &m != mission && std::string(mission->name) == m.name; }); ++n)
            game_strategy::number_name(mission->name, order.name, n);
        mission->orders = orders;
        side_weapon_event(side, std::string("MISSION: ") + mission->name + ": " + orders.style.name);
        follow_orders(side);
        return true;
    }

    // GR-044: brings every unit of a side up to date with its mission and its side.
    void follow_orders(Side side) {
        for (auto& e : entities) if (e.side == side && !e.is_missile) follow_orders(e);
    }
    void follow_orders(Entity& e) {
        game_doctrine::inherit(e.doctrine, e.doctrine_own, orders_for(e.side, e.mission), side_doctrine[e.side]);
        // Only a change is acted on, so that a radar switched on under attack stays on.
        const auto radar = static_cast<EmconMode>(e.doctrine[DoctrineField::Radar]), sonar = static_cast<EmconMode>(e.doctrine[DoctrineField::Sonar]);
        if (radar != e.radar_followed) set_radar_emcon(e, radar, false);
        if (sonar != e.sonar_followed) set_sonar_emcon(e, sonar, false);
        e.radar_followed = radar; e.sonar_followed = sonar;
    }

    // An order to the whole unit also covers sensors that were set one by one; a
    // change further up leaves those alone.
    void set_radar_emcon(Entity& ship, EmconMode mode, bool every_one) {
        ship.radar_alarm = false;
        const bool changed = mode != ship.emcon_mode;
        ship.emcon_mode = mode;
        if (changed && mode == EmconMode::Intermittent) ship.emcon_elapsed_sec = 0.0;
        for (auto& radar : ship.radars) {
            if (radar.mode_overridden && !every_one) continue;
            radar.mode_overridden = false;
            radar.operating_mode = mode;
            radar.active_emitting = !ship.radar_damaged &&
                (mode == EmconMode::Active ||
                 (mode == EmconMode::Intermittent && ship.emcon_duration_sec >= ship.emcon_period_sec));
        }
        if (mode != EmconMode::Intermittent) ship.radar_active = mode == EmconMode::Active && !ship.radar_damaged;
        else if (changed) ship.radar_active = false;
        if (ship.radar_damaged) ship.radar_active = false;
    }
    // Passive-only arrays remain passive receivers and are never rewritten.
    void set_sonar_emcon(Entity& ship, EmconMode mode, bool every_one) {
        for (auto& sonar : ship.sonars) {
            if (!sonar.active_capable || (sonar.mode_overridden && !every_one)) continue;
            sonar.mode_overridden = false;
            if (sonar.operating_mode != mode) sonar.emcon_elapsed_sec = 0.0;
            sonar.operating_mode = mode;
            sonar.active_emitting = mode == EmconMode::Active ||
                (mode == EmconMode::Intermittent && sonar.emcon_period_sec > 0.0 && sonar.emcon_duration_sec >= sonar.emcon_period_sec);
        }
    }

    // Steers for the next point. A ship needs room to turn, so it counts as there
    // once it is within its turning radius, or has the point abeam near by.
    void follow_route(Entity& e, double dt_sec) {
        if (e.route.empty()) return end_hold(e, false); // Ended by a new course, for example.
        if (e.unmanned.lost) return; // GR-043: it does not know where it is.
        if (e.route_hold_until_sec >= 0.0) {
            if (sim_time < e.route_hold_until_sec) return circle_point(e);
            end_hold(e, true);
            pass_point(e);
        }
        // Once round at most: a repeated route never runs out of points.
        for (size_t left = e.route.size(); left > 0 && !e.route.empty(); --left) {
            const double dx = e.route.front().x_nm - e.x_nm, dy = e.route.front().y_nm - e.y_nm;
            const double range = std::hypot(dx, dy), step = e.speed_kts * dt_sec / 3600.0;
            double radius = 0.0;
            if (e.handles_as_ship())
                radius = units::m_to_nm(game_ship_handling::turning(e.hull(), e.submerged(), e.helm == HelmMode::Hard).advance_yd *
                    game_ship_handling::YARD_M * 4.0 / 3.14159265358979323846);
            else if (e.flight.fitted()) radius = turn_radius_nm(e);
            const double course = std::fmod(std::atan2(dx, dy) / game_esm::rad + 360.0, 360.0);
            const bool abeam = range < 2.5 * radius &&
                std::abs(game_ship_handling::turn_between(e.heading_deg, course)) > 60.0;
            if (range > std::max({0.05, radius, step * 1.5}) && !abeam) {
                steer_vehicle(e, course);
                return;
            }
            carry_out_point(e);
            if (e.route_hold_until_sec >= 0.0) return;
            pass_point(e);
        }
    }

    void pass_point(Entity& e) {
        ++e.route_passed;
        if (e.route_loop) { std::rotate(e.route.begin(), e.route.begin() + 1, e.route.end()); return; }
        e.route.erase(e.route.begin());
        if (!e.route.empty()) return;
        ++e.routes_finished;
        tell_damage(e, "HELM", "end of the route, holding course");
    }

    // The orders planned for the point just reached. They are the unit's own, so an
    // unmanned vehicle needs no operator for them (GR-043).
    void carry_out_point(Entity& e) {
        const RouteOrders planned = e.route.front().orders;
        if (!game_route::any(planned)) return;
        if (!e.unmanned.fitted || e.unmanned.link)
            tell_damage(e, "HELM", "at its waypoint: " + game_route::describe(planned, e.vertical.domain == OperatingDomain::Air));
        if ((planned.set_speed || planned.set_elevation) && e.damage.bridge_out)
            log_event("HELM REJECTED: [%s] %s bridge is out of action", side_str(e.side), e.name);
        else {
            if (planned.set_speed) {
                const double before = e.steers_gradually() ? e.ordered_speed_kts.value_or(e.speed_kts) : e.speed_kts;
                if (planned.hold_min && planned.speed_kts <= 0.0f && before > 0.0) e.route_resume_kts = before;
                set_route_speed(e, planned.speed_kts);
            }
            CommandPacket order{};
            order.set_elevation = planned.set_elevation;
            order.target_elevation_m = planned.elevation_m;
            apply_vertical_order(e, order); // Also lowers a mast that the new speed would damage.
        }
        order_emcon(e, DoctrineField::Radar, planned.radar);
        order_emcon(e, DoctrineField::Sonar, planned.sonar);
        if (planned.rules_set || planned.rules_follow) { // GR-044: above its mission and side, like radar and sonar.
            for (size_t i = 0; i < DOCTRINE_FIELDS; ++i)
                if (planned.rules_set & (1u << i)) e.doctrine.value[i] = planned.rules.value[i];
            e.doctrine_own = (e.doctrine_own | planned.rules_set) & ~planned.rules_follow;
            follow_orders(e);
        }
        if (planned.hold_min) e.route_hold_until_sec = sim_time + planned.hold_min * 60.0;
    }

    // GR-044: the unit's own from now on, above its mission and side, until told to
    // follow them again.
    void order_emcon(Entity& e, DoctrineField field, EmconModeOrder order) {
        if (order == EmconModeOrder::Preserve) return;
        const uint32_t bit = doctrine_bit(field);
        if (order == EmconModeOrder::Follow) {
            e.doctrine_own &= ~bit;
            e.doctrine[field] = game_doctrine::inherited(field, orders_for(e.side, e.mission), side_doctrine[e.side]);
        } else {
            e.doctrine_own |= bit;
            e.doctrine[field] = static_cast<uint8_t>(static_cast<uint8_t>(order) - 1);
        }
        const auto mode = static_cast<EmconMode>(e.doctrine[field]);
        if (field == DoctrineField::Radar) { set_radar_emcon(e, mode, true); e.radar_followed = mode; }
        else { set_sonar_emcon(e, mode, true); e.sonar_followed = mode; }
    }

    void set_route_speed(Entity& e, double knots) {
        if (e.flight.fitted()) { order_flight_speed(e, knots); return; }
        if (!e.handles_as_ship()) { e.speed_kts = std::clamp(knots, 0.0, e.max_speed_kts); return; }
        CommandPacket order{};
        order.target_heading_deg = static_cast<float>(e.ordered_heading_deg.value_or(e.heading_deg));
        order.target_speed_kts = static_cast<float>(knots);
        apply_helm_order(e, order);
    }

    void end_hold(Entity& e, bool resume) {
        const auto speed = std::exchange(e.route_resume_kts, std::nullopt);
        e.route_hold_until_sec = -1.0;
        // Not when somebody has ordered another speed since.
        if (resume && speed && !e.damage.bridge_out && (e.steers_gradually() ? e.ordered_speed_kts.value_or(e.speed_kts) : e.speed_kts) == 0.0)
            set_route_speed(e, *speed);
    }

    // Keeps going round the point, at a distance it can turn in.
    void circle_point(Entity& e) {
        if (e.speed_kts < 0.5 || e.astern) return;
        circle(e, e.route.front().x_nm, e.route.front().y_nm, 1.0);
    }
    void circle(Entity& e, double x_nm, double y_nm, double radius) {
        if (e.handles_as_ship())
            radius = std::max(radius, 2.0 * units::m_to_nm(game_ship_handling::turning(e.hull(), e.submerged(), false).advance_yd * game_ship_handling::YARD_M));
        else if (e.flight.fitted()) radius = std::max(radius, 2.0 * turn_radius_nm(e));
        const double dx = x_nm - e.x_nm, dy = y_nm - e.y_nm;
        const double course = std::fmod(std::atan2(dx, dy) / game_esm::rad + 90.0 * std::min(1.5, radius / std::max(0.01, std::hypot(dx, dy))) + 360.0, 360.0);
        steer_vehicle(e, course);
    }

#include "sim_air_operations.inc"
#include "sim_low_flight.inc"
#include "sim_gunnery.inc"
#include "sim_fire_reports.inc"
#include "sim_torpedo_wake.inc"
#include "sim_close_defence.inc"

    // GR-033: the helm answers over time.
    void handle_ship(Entity& e, double dt_sec) {
        namespace handling = game_ship_handling;
        const double limit = speed_limit_kts(e);
        if (!e.ordered_speed_kts && e.speed_kts > limit) e.ordered_speed_kts = e.astern ? -e.speed_kts : e.speed_kts;
        const bool crash = e.helm == HelmMode::CrashStop;
        handling::Helm helm;
        helm.course_deg = e.lookout_course_deg >= 0.0 ? e.lookout_course_deg : e.ordered_heading_deg.value_or(e.heading_deg);
        helm.speed_kts = e.ordered_speed_kts.value_or(e.astern ? -e.speed_kts : e.speed_kts);
        if (e.flying_course_deg >= 0.0 && e.lookout_course_deg < 0.0 && !crash) { helm.course_deg = e.flying_course_deg; helm.speed_kts = e.flying_speed_kts; } // GR-057.
        if (e.lookout_backing) helm.speed_kts = -game_grounding::BACKING_KTS;
        helm.limit_kts = limit;
        helm.hard = e.helm == HelmMode::Hard;
        helm.crash_stop = crash;
        helm.coasting = e.damage.power_out || e.damage.abandoned();
        helm.quiet = e.submerged() && !helm.hard && !crash;
        helm.submerged = e.submerged();
        helm.jammed = e.damage.rudder_jammed;
        helm.steering_disabled = e.damage.rudder_disabled;
        handling::Motion motion{e.heading_deg, e.astern ? -e.speed_kts : e.speed_kts, e.rudder};
        const double before = std::abs(motion.speed_kts);
        handling::advance(motion, e.hull(), helm, dt_sec);
        e.heading_deg = motion.heading_deg;
        e.rudder = motion.rudder;
        e.astern = motion.speed_kts < 0.0;
        e.speed_kts = std::abs(motion.speed_kts);
        // Reversed or hard-driven propellers are heard.
        e.labouring = e.blowing || (crash && before > 0.0) || (e.submerged() && helm.hard && e.speed_kts > before);
        if (crash && e.speed_kts <= 0.0) {
            e.helm = HelmMode::Standard;
            e.ordered_speed_kts = 0.0;
        }
        if (e.vertical.em_mast_deployed && e.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS) {
            e.vertical.em_mast_deployed = false;
            log_event("HELM: [%s] %s mast lowered above %.0f kt", side_str(e.side), e.name,
                game_vertical_motion::MAX_MAST_SPEED_KTS);
        }
        if (e.vertical.snorkel_deployed && e.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS) {
            e.vertical.snorkel_deployed = false;
            tell_damage(e, "HELM", "snorkel lowered above 15 kt, diesels stopped");
        }
        if (!e.astern) { e.astern_sec = 0.0; return; }
        // A cable astern of the ship ends up under it.
        const auto towed = std::find_if(e.sonars.begin(), e.sonars.end(), [&](const SonarSensorRuntime& sonar) {
            return (sonar.array_type == SonarArrayType::Towed || sonar.array_type == SonarArrayType::VariableDepth) &&
                sonar_array_ready(e, sonar); });
        if (towed == e.sonars.end()) return;
        e.astern_sec += dt_sec;
        if (e.astern_sec < handling::TURN_SEC) return;
        e.astern_sec = 0.0;
        if (damage_die(e, 100) <= handling::TOWED_LOSS_CHANCE * 100) {
            tell_damage(e, "HELM", std::string(towed->name) + " lost: going astern cut its cable");
            e.sonars.erase(towed);
            sensors_changed(e);
        }
        if (damage_die(e, 100) <= handling::TOWED_FOULS_CHANCE * 100) {
            std::vector<std::string> report;
            engineering_hit(e, report);
            update_speed_limit(e);
            tell_damage(e, "HELM", "propeller fouled by the sonar cable");
        }
    }

    // Engine damage without the fire that a weapon would start.
    void engineering_hit(Entity& e, std::vector<std::string>& report) {
        const int nth = ++e.damage.engineering;
        report.push_back("engineering hit");
        if (damage_die(e, 6) > (nth == 1 ? 1 : nth == 2 ? 3 : 5)) return;
        e.damage.power_out = e.radar_damaged = true;
        e.radar_active = false;
        e.damage.power_out_until_sec = std::max(e.damage.power_out_until_sec, sim_time) +
            damage_die(e, 6) * game_critical_hits::CONTROL_SEC;
        report.push_back("all power lost");
    }

    void apply_helm_order(Entity& ship, const CommandPacket& cmd) {
        namespace handling = game_ship_handling;
        const bool turning = std::abs(handling::turn_between(ship.heading_deg, cmd.target_heading_deg)) > 0.05;
        const bool new_course = turning && ship.ordered_heading_deg.value_or(ship.heading_deg) != cmd.target_heading_deg;
        if (!ship.damage.rudder_jammed) ship.ordered_heading_deg = cmd.target_heading_deg;
        else if (new_course) log_event("HELM REJECTED: [%s] %s rudder is jammed", side_str(ship.side), ship.name);
        const double ordered = std::clamp(static_cast<double>(cmd.target_speed_kts),
            ship.is_submarine ? 0.0 : -handling::ASTERN_SPEED * ship.base_max_speed_kts, ship.base_max_speed_kts);
        const bool new_speed = ordered != ship.ordered_speed_kts.value_or(ship.astern ? -ship.speed_kts : ship.speed_kts);
        ship.ordered_speed_kts = ordered;

        const bool was_hard = ship.helm == HelmMode::Hard;
        if (ship.helm == HelmMode::CrashStop && new_speed && cmd.helm == HelmMode::Preserve) ship.helm = HelmMode::Standard;
        if (cmd.helm != HelmMode::Preserve && cmd.helm != ship.helm) {
            if (cmd.helm == HelmMode::Evasive && (ship.is_submarine || !handling::can_evade(ship.hull().size))) {
                log_event("HELM REJECTED: [%s] %s cannot steer evasively", side_str(ship.side), ship.name);
            } else {
                ship.helm = cmd.helm;
                if (cmd.helm == HelmMode::CrashStop) {
                    if (ship.speed_kts > 0.0) tell_damage(ship, "HELM", "engines full astern");
                    if (ship.speed_kts > 0.0 && damage_die(ship, 100) <= handling::CRASH_STOP_DAMAGE_CHANCE * 100) {
                        std::vector<std::string> report;
                        engineering_hit(ship, report);
                        update_speed_limit(ship);
                        tell_damage(ship, "HELM", "crash stop damaged the engines" + std::string(report.size() > 1 ? ", all power lost" : ""));
                    }
                }
            }
        }
        // Rudder hard over: each new turn risks jamming it.
        if (ship.helm == HelmMode::Hard && turning && (new_course || !was_hard) && ship.speed_kts > 0.0 && !ship.damage.rudder_jammed &&
            damage_die(ship, 100) <= handling::HARD_RUDDER_JAM_CHANCE * 100) {
            ship.rudder = handling::turn_between(ship.heading_deg, cmd.target_heading_deg) < 0.0 ? -1 : 1;
            ship.damage.rudder_jammed = ship.damage.jammed_by_helm = true;
            ship.damage.unjam_attempts = 0;
            ship.damage.next_unjam_sec = sim_time + game_damage::GUN_TURN_SEC;
            tell_damage(ship, "HELM", "rudder jammed hard over; the ship is circling");
        }
    }

    // GR-037: the battery runs down under water and fills while the diesels run.
    void run_battery(Entity& e, double dt_sec) {
        namespace power = game_submarine_battery;
        if (!e.battery.fitted()) return;
        const bool diesels = e.diesels_running() && !e.damage.power_out;
        const bool was_exhausted = e.battery.exhausted, was_full = e.battery.charge >= e.battery.capacity;
        const bool had_aip = e.battery.aip_left > 0.0;
        power::advance(e.battery, e.speed_kts, e.base_max_speed_kts, diesels, dt_sec);
        if (had_aip && e.battery.aip_left <= 0.0) tell_damage(e, "BATTERY", "air-independent power used up");
        if (diesels && !was_full && e.battery.charge >= e.battery.capacity) tell_damage(e, "BATTERY", "fully charged");
        if (e.battery.exhausted && !was_exhausted)
            tell_damage(e, "BATTERY", e.battery.aip_left > 0.0 ? "empty; air-independent power gives 6 kt at most"
                : "empty; the boat drifts until it snorkels or surfaces");
        constexpr double WARN_AT[]{0.5, 0.25, 0.1};
        int warning = 0;
        for (const double level : WARN_AT) if (e.battery.level() < level) ++warning;
        if (warning > e.battery_warning && !diesels && !e.battery.exhausted)
            tell_damage(e, "BATTERY", "below " + std::to_string(static_cast<int>(WARN_AT[warning - 1] * 100.0 + 0.5)) + "%");
        e.battery_warning = warning;
    }

    void obey_depth_limit(Entity& e) {
        if (!e.is_submarine || !e.vertical_limits.controllable || e.vertical.domain == OperatingDomain::Air) return;
        const double deepest = e.depth_limit_m();
        const double wanted = e.vertical.ordered_elevation_m.value_or(-e.vertical.depth_m);
        if (-wanted <= deepest) return;
        e.vertical.ordered_elevation_m = deepest > 0.0 ? -deepest : 0.0;
        tell_damage(e, "HELM", deepest > 0.0 ? "must come shallow" : "must surface");
    }

    // GR-026. A burst of gunfire can be worth a fraction of a point, so
    // fractions add up until a whole point is lost.
    void apply_hull_damage(Entity& tgt, double damage, const char* source_name,
                           game_critical_hits::Source source = {}) {
        using game_critical_hits::Cause;
        const bool aircraft = tgt.vertical.domain == OperatingDomain::Air && !tgt.is_missile;
        int dmg_dp = 0;
        if (!aircraft && !tgt.land_base && !source.keel_broken) damage = damage_past_armor(tgt, damage, source);
        if (source.cause == Cause::Gun && !aircraft && !tgt.land_base) {
            // Published gunfire critical hits are rolled for three minutes of fire.
            auto& state = tgt.damage;
            if (state.gun_until_sec < 0.0) state.gun_until_sec = sim_time + game_damage::GUN_TURN_SEC;
            state.gun_dp += damage;
            state.gun_caliber_mm = std::max(state.gun_caliber_mm, source.caliber_mm);
            state.gun_penetration_cm = std::max(state.gun_penetration_cm, source.penetration_cm);
            state.gun_penetrated = state.gun_penetrated || source.penetrates;
            state.gun_deck_pct = std::max(state.gun_deck_pct, source.deck_pct);
        }
        if (aircraft) { // Harpoon V 14.1: an aircraft that is hit is out of play.
            dmg_dp = tgt.dp;
        } else if (source.keel_broken) {
            log_event("KEEL BROKEN: [%s] %s", side_str(tgt.side), tgt.name);
            dmg_dp = tgt.dp;
        } else {
            tgt.partial_dp += std::max(0.0, damage);
            dmg_dp = static_cast<int>(std::floor(tgt.partial_dp + 1e-9));
            if (dmg_dp <= 0) return;
            tgt.partial_dp = std::max(0.0, tgt.partial_dp - dmg_dp);
        }
        const bool weapons_were_out = tgt.massive_damage();
        tgt.dp = std::max(0, tgt.dp - dmg_dp);
        const bool lost = tgt.dp <= 0;
        const bool weapons_lost = !lost && !weapons_were_out && tgt.massive_damage();
        if (!lost) update_speed_limit(tgt);
        const char* destroyed = aircraft ? " — AIRCRAFT DESTROYED!" : tgt.land_base ? " — BASE DESTROYED!" :
            tgt.is_submarine ? " — SUBMARINE SUNK!" : " — SHIP SUNK!";
        char limits[96]{};
        if (!lost && tgt.land_base) std::snprintf(limits, sizeof(limits), "%s", tgt.runways_out() ? ", no flying" : "");
        else if (!lost) std::snprintf(limits, sizeof(limits), ", max speed %.0f kt%s", tgt.max_speed_kts,
                                 weapons_lost ? ", weapons out of action" : "");
        // Own ship's measured damage is known to its side. The attacker
        // identity is not: use a generic weapons-impact description.
        char own_hit[384]{};
        std::snprintf(own_hit, sizeof(own_hit),
                      "[T+%06.1fs] IMPACT: [%s] %s took %d DP%s (Remaining DP: %d/%d%s)%s",
                      sim_time, side_str(tgt.side), tgt.name, dmg_dp, source.penetrates ? "" : ", armor held", tgt.dp, tgt.max_dp, limits,
                      lost ? destroyed : "");
        queue_side_event(tgt.side, own_hit);
        if (lost) {
            tgt.alive = false;
            log_event("IMPACT: %s hit #%u %s for %d DP%s",
                      source_name, tgt.id, tgt.name, dmg_dp, destroyed);
            return;
        }
        log_event("IMPACT: %s hit #%u %s for %d DP%s (Remaining DP: %d/%d%s)",
                  source_name, tgt.id, tgt.name, dmg_dp, source.penetrates ? "" : ", stopped by armor", tgt.dp, tgt.max_dp, limits);
        if (source.cause != Cause::None) tgt.struck_sec = sim_time;
        if (tgt.land_base) { damage_base(tgt, dmg_dp); return; }
        if (source.cause != Cause::None && source.cause != Cause::Gun) roll_critical_hits(tgt, dmg_dp, source);
        if (tgt.alive) obey_depth_limit(tgt);
    }

    // GR-027: how many critical hits, and what each one breaks.
    void roll_critical_hits(Entity& tgt, double damage, const game_critical_hits::Source& source) {
        namespace crit = game_critical_hits;
        using crit::Cause; using crit::Hit; using crit::Column;
        if (tgt.max_dp <= 0 || damage * 100.0 < tgt.max_dp) return;
        const bool submerged = tgt.is_submarine && tgt.vertical.domain != OperatingDomain::Surface;
        const bool underwater = source.cause == Cause::Torpedo || source.cause == Cause::Rocket || source.cause == Cause::Collision;
        if (tgt.damage.sensors_fitted < 0) tgt.damage.sensors_fitted = sensor_count(tgt);

        // 14.2.3: a hull opened by an underwater hit is noisy.
        if (underwater && damage * 10.0 >= tgt.max_dp &&
            game_sensor_detection::acoustic_noise_rank(tgt.passive_acoustic_noise_class) <
                game_sensor_detection::acoustic_noise_rank(PassiveAcousticNoiseClass::Noisy)) {
            tgt.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Noisy;
            tgt.anechoic_coating = false;
        }

        std::vector<std::string> report;
        double secondary_dp = 0.0; // Explosions and flooding that count at once.
        const int size = std::min(3, std::max(0, tgt.size_letter() - 'A' - (tgt.size_letter() >= 'D' ? 1 : 0)));
        if (tgt.is_submarine && underwater && source.cause != Cause::Collision) {
            const int chance = source.cause == Cause::Torpedo
                ? crit::torpedo_penetration_pct(source.caliber_mm, tgt.double_hull, size)
                : crit::rocket_penetration_pct(tgt.double_hull, size);
            if (damage_die(tgt, 100) <= chance) { rupture_pressure_hull(tgt); return; }
        }
        // 14.1.2: for small craft the original points count, not those left.
        const bool small_craft = !tgt.is_submarine && tgt.displacement_t > 0.0 && game_visual::size_class(tgt.displacement_t) >= 5;
        int hits = crit::count(damage, small_craft ? tgt.max_dp : tgt.dp, damage_die(tgt, 6));
        // 14.1.2: this much damage at once leaves a wreck.
        if (damage >= 3.0 * tgt.dp) {
            tgt.dp = std::max(1, std::min(tgt.dp, tgt.max_dp / 10));
            update_speed_limit(tgt);
        }
        if (source.cause == Cause::Missile) {
            hits += crit::missile_extra(source.weapon_dp, damage_die(tgt, 6));
            if (source.weapon_dp >= 10.0) start_casualty(tgt, true, damage_die(tgt, 6), false, secondary_dp, report);
        }
        if (source.cause == Cause::Torpedo && source.contact_fuze && !submerged) // 14.1.2: not one that explodes below the keel.
            start_casualty(tgt, false, damage_die(tgt, 6) * source.flooding, true, secondary_dp, report);
        if (tgt.aviation_ship() && source.penetrates && source.deck_pct > 0 && damage_die(tgt, 100) <= source.deck_pct)
            hit_flight_deck(tgt, true, secondary_dp, report);
        const Column column = submerged ? Column::SubmarineMajor : underwater ? Column::Underwater
            : tgt.aviation_ship() ? Column::Aviation : !tgt.cargo.empty() ? Column::Merchant : source.cause == Cause::Missile ? Column::GuidedVsCombatant
            : tgt.in_service_year < 1955 ? Column::Pre1955Combatant : Column::Combatant;
        const double caliber = source.cause == Cause::Gun ? source.caliber_mm : 0.0;
        for (int n = 0; n < hits && tgt.alive; ++n) {
            const Hit hit = source.cause == Cause::Torpedo && source.wake_homing && n < 2
                ? (n == 0 ? Hit::Rudder : Hit::Engineering)
                : source.stern_hit && n < 2 ? (n == 0 ? Hit::Engineering : Hit::Rudder)
                : source.cause == Cause::Collision && n == 0 ? Hit::Flooding : crit::roll(column, damage_die(tgt, 100));
            if (source.cause == Cause::Burning && hit == Hit::HullPenetration) continue;
            if (!crit::gun_can_cause(caliber, hit) || (!source.penetrates && crit::needs_penetration(hit)) ||
                shielded(tgt, hit, source.penetration_cm)) continue;
            const double share = (crit::light_gun(caliber) ? 0.5 : 1.0) * (source.penetrates ? 1.0 : 0.5);
            if (hit == Hit::Weapon) hit_weapon(tgt, secondary_dp, report, source.penetration_cm);
            else apply_critical_hit(tgt, hit, share, underwater, secondary_dp, report);
        }
        if (!tgt.alive) return;
        update_speed_limit(tgt);
        std::string text;
        for (auto item = report.begin(); item != report.end(); ++item)
            if (item->ends_with('%') || std::find(report.begin(), item, *item) == item) // What is destroyed is told once.
                text += (text.empty() ? "" : ", ") + *item;
        if (!text.empty()) tell_damage(tgt, "DAMAGE", text);
        if (secondary_dp > 0.0) apply_hull_damage(tgt, secondary_dp, "Flooding and explosions");
    }

    static int sensor_count(const Entity& e) {
        return static_cast<int>(e.radars.size() + e.sonars.size() + e.esm_receivers.size()) + (has_decoys(e) ? 1 : 0);
    }
    static bool has_decoys(const Entity& e) {
        return e.chaff_count > 0 || std::any_of(e.countermeasure_inventory.begin(), e.countermeasure_inventory.end(),
            [](const CountermeasureInventoryItem& store) { return store.quantity > 0; });
    }

    // Losses leave no trace in the sensor lists, so nothing can use them by mistake.
    static void sensors_changed(Entity& e) {
        if (e.radars.empty()) { e.damage.radars_lost = e.radar_damaged = true; e.radar_active = false; e.radar_range_nm = 0.0; }
        if (e.sonars.empty()) e.active_sonar_range_nm = 0.0;
        if (e.esm_receivers.empty()) e.esm_range_nm = 0.0;
        if (e.damage.sensors_fitted >= 0) e.damage.sensors_lost = std::max(0, e.damage.sensors_fitted - sensor_count(e));
    }

    // Losing a weapon also changes the display slots.
    static void weapons_changed(Entity& e) {
        for (const auto& item : e.weapon_inventory) {
            if (item.catalogue_id == e.weapon_catalogue_id) e.ammo = item.quantity;
            if (item.catalogue_id == e.alt_weapon_catalogue_id) e.alt_ammo = item.quantity;
            if (item.catalogue_id == e.gun_catalogue_id) e.gun_ammo = item.quantity;
        }
    }

    // Percent is of the original hull points. Fire and most flooding take
    // effect over the next nine minutes; underwater flooding at once.
    void start_casualty(Entity& e, bool fire, double percent, bool at_once, double& secondary_dp,
                        std::vector<std::string>& report) {
        if (percent <= 0.0) return;
        namespace crit = game_critical_hits;
        (fire ? e.damage.fire_pct : e.damage.flood_pct) += percent;
        const double points = percent / 100.0 * e.max_dp;
        if (at_once) secondary_dp += points;
        else e.damage.burns.push_back({points, points, sim_time + crit::FIRST_LOSS_SEC});
        if (e.damage.next_control_sec < 0.0) e.damage.next_control_sec = sim_time + crit::FIRST_LOSS_SEC;
        char text[48]{};
        std::snprintf(text, sizeof(text), "%s %.0f%%", fire ? "fire" : "flooding", percent);
        report.push_back(text);
    }

    void lose_radars(Entity& e, bool navigation) {
        e.radars.erase(std::remove_if(e.radars.begin(), e.radars.end(),
            [&](const RadarSensorRuntime& radar) { return radar.navigation == navigation; }), e.radars.end());
        sensors_changed(e);
    }

    void rupture_pressure_hull(Entity& e) {
        const bool can_rise = e.vertical.depth_m <= game_critical_hits::INTERMEDIATE_1_M && damage_die(e, 2) == 1;
        if (!can_rise) { sink(e, "pressure hull ruptured"); return; }
        e.damage.sinking_at_sec = sim_time + damage_die(e, 10) * 2 * game_damage::GUN_TURN_SEC;
        e.vertical.ordered_elevation_m = 0.0;
        update_speed_limit(e);
        tell_damage(e, "DAMAGE", "pressure hull ruptured; surfacing to abandon ship");
    }

    void apply_critical_hit(Entity& e, game_critical_hits::Hit hit, double share, bool underwater,
                            double& secondary_dp, std::vector<std::string>& report) {
        using game_critical_hits::Hit;
        const auto small_fire = [&](int modifier) {
            start_casualty(e, true, (damage_die(e, 6) + modifier) * share, false, secondary_dp, report);
        };
        switch (hit) {
        case Hit::Fire: small_fire(0); return;
        case Hit::Flooding:
            start_casualty(e, false, damage_die(e, 6) * share, underwater, secondary_dp, report);
            return;
        case Hit::Weapon: hit_weapon(e, secondary_dp, report); return;
        case Hit::Sensor: {
            // Roll among everything first fitted: a hit on a wreck changes nothing.
            const int fitted = std::max(1, e.damage.sensors_fitted);
            size_t pick = static_cast<size_t>(damage_die(e, fitted) - 1);
            const auto take = [&](auto& list) {
                if (pick >= list.size()) { pick -= list.size(); return false; }
                report.push_back(std::string(list[pick].name) + " lost");
                list.erase(list.begin() + static_cast<std::ptrdiff_t>(pick));
                return true;
            };
            if (!take(e.radars) && !take(e.sonars) && !take(e.esm_receivers) && pick == 0 && has_decoys(e)) {
                e.chaff_count = 0;
                for (auto& store : e.countermeasure_inventory) store.quantity = 0;
                report.push_back("decoys lost");
            }
            sensors_changed(e);
            return;
        }
        case Hit::Cic:
            if (!e.cargo.empty()) { apply_critical_hit(e, Hit::Cargo, share, underwater, secondary_dp, report); return; }
            // Only guns that aim themselves and the bridge radar still work.
            for (auto& item : e.weapon_inventory) {
                const auto local = item.catalogue_attributes.find("autonomous_ciws");
                if (local != item.catalogue_attributes.end() && *local == true) continue;
                item.mounts_left = item.quantity = 0;
            }
            weapons_changed(e);
            e.jammer_fitted = false;
            e.sonars.clear(); e.esm_receivers.clear();
            lose_radars(e, false);
            report.push_back("CIC destroyed");
            return;
        case Hit::Engineering: {
            small_fire(-2);
            engineering_hit(e, report);
            return;
        }
        case Hit::Bridge:
            if (e.aviation_ship() && damage_die(e, 6) >= 4) { apply_critical_hit(e, Hit::AirPlot, share, underwater, secondary_dp, report); return; }
            e.damage.bridge_out = true;
            e.damage.bridge_out_until_sec = sim_time + (damage_die(e, 6) + 1) / 2 * game_damage::GUN_TURN_SEC;
            small_fire(-2);
            lose_radars(e, true);
            if (e.is_submarine && e.vertical_limits.controllable && e.vertical.depth_m > game_vertical_motion::PERISCOPE_DEPTH_M)
                e.vertical.ordered_elevation_m = -game_vertical_motion::PERISCOPE_DEPTH_M;
            report.push_back(e.is_submarine ? "control room hit" : "bridge hit");
            return;
        case Hit::Control:
            apply_critical_hit(e, Hit::Bridge, share, underwater, secondary_dp, report);
            apply_critical_hit(e, Hit::Cic, share, underwater, secondary_dp, report);
            return;
        case Hit::Rudder:
            if (damage_die(e, 6) <= 3) {
                if (!e.damage.rudder_jammed) {
                    e.damage.unjam_attempts = 0;
                    e.damage.next_unjam_sec = sim_time + damage_die(e, 6) * game_damage::GUN_TURN_SEC;
                }
                // It stays where it was. A weaving ship could have it anywhere.
                if (!e.damage.rudder_jammed && e.steers_evasively()) e.rudder = (damage_die(e, 6) + 1) / 2 - 2;
                e.damage.rudder_jammed = true;
                e.damage.jammed_by_helm = false;
                report.push_back(e.rudder ? "rudder jammed, circling" : "rudder jammed");
            } else {
                e.damage.rudder_disabled = true;
                report.push_back("steering disabled");
            }
            return;
        case Hit::Cargo:
            report.push_back("cargo hit");
            if (e.cargo == "crude_oil") small_fire(1);
            return;
        case Hit::AirPlot:
            e.damage.air_plot_out_until_sec = sim_time + (damage_die(e, 6) + 1) / 2 * game_damage::GUN_TURN_SEC;
            small_fire(-2);
            report.push_back("air plot hit, no flying");
            return;
        case Hit::FlightDeck: hit_flight_deck(e, true, secondary_dp, report); return;
        case Hit::Hangar:
            report.push_back("hangar hit");
            hit_aircraft(e, damage_die(e, 6), false, secondary_dp, report);
            return;
        case Hit::AviationStores: hit_aviation_stores(e, secondary_dp, report); return;
        case Hit::HullPenetration: rupture_pressure_hull(e); return;
        case Hit::Battery:
            if (e.battery.fitted()) {
                const int lost = damage_die(e, 6) * 5;
                game_submarine_battery::lose_cells(e.battery, lost / 100.0);
                report.push_back("battery hit, " + std::to_string(lost) + "% of its cells lost");
            }
            return;
        case Hit::None: return;
        }
    }

    void hit_weapon(Entity& e, double& secondary_dp, std::vector<std::string>& report, double penetration_cm = 1000.0, bool may_explode = true) {
        int fitted = 0;
        for (const auto& item : e.weapon_inventory) fitted += item.mounts;
        if (fitted <= 0) return;
        int pick = damage_die(e, fitted) - 1;
        for (auto& item : e.weapon_inventory) {
            if (pick >= item.mounts) { pick -= item.mounts; continue; }
            if (item.mounts_left <= 0) return; // All lost with the CIC.
            if (e.armor.covers_weapon(item.catalogue_id) && !game_armor::goes_through(penetration_cm, e.armor.component_cm)) return;
            if (item.arcs.empty() ? pick >= item.mounts_left : item.arcs[static_cast<size_t>(pick)].wrecked) return;
            if (item.director_required && damage_die(e, 10) <= 2) {
                const auto director = std::find_if(e.radars.begin(), e.radars.end(), [&](const RadarSensorRuntime& radar) {
                    return game_fire_control::director_roles_match(radar, item.director_roles, 0.0); });
                if (director == e.radars.end()) return;
                report.push_back(std::string(director->name) + " lost");
                e.radars.erase(director);
                sensors_changed(e);
                return;
            }
            const int stored = item.quantity;
            int share = (item.quantity + item.mounts_left - 1) / item.mounts_left;
            if (!item.arcs.empty()) {
                auto& mount = item.arcs[static_cast<size_t>(pick)];
                share = std::min(item.quantity, std::exchange(mount.rounds, 0));
                mount.wrecked = true;
            }
            item.quantity -= share;
            if (--item.mounts_left == 0) item.quantity = 0;
            report.push_back(item.name + (item.mounts_left > 0 ? " mount lost" : " lost"));
            weapons_changed(e);
            if (!may_explode || stored <= 0 || damage_die(e, 10) < 10) return;
            // Its ammunition goes up. Magazines are below decks; tubes and canisters are not.
            const auto caliber = item.catalogue_attributes.find("caliber_mm");
            const bool gun = item.category == WeaponInventoryCategory::Gun;
            const bool shells = gun && caliber != item.catalogue_attributes.end() && caliber->is_number() && caliber->get<double>() >= 57.0;
            if (shells || item.surface_to_air) { sink(e, (item.name + " magazine exploded").c_str()); return; }
            if (gun) return;
            secondary_dp += std::max(item.damage_dp, item.payload.payload_damage_dp) * std::max(1, std::min(share, 4) / 2);
            report.push_back("its ammunition exploded");
            return;
        }
    }

    // One tick of fire, flooding, damage control and repairs.
    void update_damage(Entity& e, double dt_sec) {
        namespace crit = game_critical_hits;
        auto& state = e.damage;
        if (state.gun_until_sec >= 0.0 && sim_time >= state.gun_until_sec) {
            const double damage = std::exchange(state.gun_dp, 0.0);
            crit::Source source{crit::Cause::Gun, damage, std::exchange(state.gun_caliber_mm, 0.0)};
            source.penetration_cm = std::exchange(state.gun_penetration_cm, 0.0);
            source.penetrates = std::exchange(state.gun_penetrated, false);
            source.deck_pct = std::exchange(state.gun_deck_pct, 0);
            state.gun_until_sec = -1.0;
            roll_critical_hits(e, damage, source);
            if (e.alive) obey_depth_limit(e);
            if (!e.alive) return;
        }
        if (state.abandoned() && sim_time >= state.sinking_at_sec) { sink(e, "abandoned"); return; }
        if (state.bridge_out && sim_time >= state.bridge_out_until_sec) {
            state.bridge_out = false;
            tell_damage(e, "DAMAGE CONTROL", "bridge manned again");
        }
        if (state.air_plot_out_until_sec >= 0.0 && sim_time >= state.air_plot_out_until_sec) {
            state.air_plot_out_until_sec = -1.0;
            tell_damage(e, "DAMAGE CONTROL", "air plot manned again");
        }
        if (state.power_out && sim_time >= state.power_out_until_sec) {
            state.power_out = false;
            e.radar_damaged = state.radars_lost;
            update_speed_limit(e);
            tell_damage(e, "DAMAGE CONTROL", "power restored");
        }
        if (state.rudder_jammed && state.next_unjam_sec >= 0.0 && sim_time >= state.next_unjam_sec) {
            ++state.unjam_attempts;
            state.next_unjam_sec = state.unjam_attempts < 3 || state.jammed_by_helm ? sim_time + game_damage::GUN_TURN_SEC : -1.0;
            if (state.jammed_by_helm ? damage_die(e, 100) <= game_ship_handling::UNJAM_CHANCE * 100
                                     : damage_die(e, 10) <= 2 * state.unjam_attempts) {
                state.rudder_jammed = state.jammed_by_helm = false;
                if (e.handles_as_ship()) e.ordered_heading_deg = e.heading_deg; // Steady as she goes.
                state.next_unjam_sec = -1.0;
                tell_damage(e, "DAMAGE CONTROL", "rudder freed");
            } else if (state.unjam_attempts == 3 && !state.jammed_by_helm) tell_damage(e, "DAMAGE CONTROL", "rudder cannot be freed");
        }
        if (state.burns.empty() && state.next_control_sec < 0.0) return;

        double finished = 0.0;
        for (auto& burn : state.burns) {
            const double left = burn.until_sec - (sim_time - dt_sec);
            const double loss = left <= dt_sec ? burn.points : burn.points * dt_sec / left;
            burn.points -= loss;
            e.partial_dp += loss;
            if (sim_time >= burn.until_sec) finished += burn.start_points;
        }
        state.burns.erase(std::remove_if(state.burns.begin(), state.burns.end(),
            [&](const crit::Burn& burn) { return sim_time >= burn.until_sec; }), state.burns.end());
        if (const int points = static_cast<int>(std::floor(e.partial_dp + 1e-9)); points > 0) {
            e.partial_dp = std::max(0.0, e.partial_dp - points);
            const bool weapons_were_out = e.massive_damage();
            e.dp = std::max(0, e.dp - points);
            if (e.dp <= 0) { sink(e, state.flood_pct > state.fire_pct ? "lost to flooding" : "lost to fire"); return; }
            update_speed_limit(e);
            if (!weapons_were_out && e.massive_damage()) tell_damage(e, "DAMAGE", "weapons out of action");
            obey_depth_limit(e);
        }
        if (finished > 0.0) {
            roll_critical_hits(e, finished, {crit::Cause::Burning});
            if (!e.alive) return;
        }
        if (state.next_control_sec >= 0.0 && sim_time >= state.next_control_sec) fight_casualties(e);
    }

    void fight_casualties(Entity& e) {
        namespace crit = game_critical_hits;
        auto& state = e.damage;
        const auto level = e.severity(state.fire_pct + state.flood_pct);
        const auto fight = [&](double percent, int modifier) {
            if (percent <= 0.0) return 0.0;
            const int dice = crit::control_dice(level, damage_die(e, 10) + modifier);
            for (int n = 0; n < std::abs(dice); ++n) percent += (dice > 0 ? 1 : -1) * damage_die(e, 6);
            return std::max(0.0, percent);
        };
        const int no_power = state.power_out ? 2 : 0;
        // A serious fire is fanned by speed unless the ship slows down.
        const int fanned = !e.is_submarine && e.speed_kts > 15.0 && e.severity(state.fire_pct) >= crit::Severity::Major ? 2 : 0;
        state.fire_pct = fight(state.fire_pct, no_power + fanned + (state.fuel_fire ? 2 : 0));
        if (state.fuel_fire && e.severity(state.fire_pct) == crit::Severity::Overwhelmed) {
            state.fuel_purged = true; // The last resort against burning aviation fuel.
            state.fire_pct = 0.0;
            tell_damage(e, "DAMAGE", "aviation fuel and magazines flooded: fire out, no more fuelling or arming of aircraft");
        }
        if (state.fire_pct <= 0.0) state.fuel_fire = false;
        state.flood_pct = fight(state.flood_pct, no_power);
        const double total = state.fire_pct + state.flood_pct;
        if (total <= 0.0) {
            state.next_control_sec = -1.0;
            update_speed_limit(e);
            tell_damage(e, "DAMAGE CONTROL", "fire and flooding under control");
            return;
        }
        char text[96]{};
        std::snprintf(text, sizeof(text), "fire %.0f%%, flooding %.0f%% (%s)", state.fire_pct, state.flood_pct,
                      crit::severity_name(e.severity(total)));
        tell_damage(e, "DAMAGE CONTROL", text);
        if (e.severity(state.flood_pct) == crit::Severity::Overwhelmed && damage_die(e, 4) == 1) { sink(e, "capsized"); return; }
        if (e.severity(state.fire_pct) == crit::Severity::Overwhelmed && !state.magazines_flooded) {
            state.magazines_flooded = true; // Otherwise the magazines would explode.
            tell_damage(e, "DAMAGE", "fire out of control; magazines flooded, weapons out of action");
        }
        const double points = total / 100.0 * e.max_dp;
        state.burns.push_back({points, points, sim_time + crit::CONTROL_SEC});
        state.next_control_sec = sim_time + crit::CONTROL_SEC;
        update_speed_limit(e);
        obey_depth_limit(e);
    }

    // Load scenario-owned state from JSON. Ship definitions are resolved from
    // database/ships by ship_id; runtime data is JSON-only.
    static std::vector<std::string> load_nationalities(const std::filesystem::path& path) {
        std::ifstream input(path);
        if (!input) return {}; // Optional: neutrals then have none.
        nlohmann::json root;
        input >> root;
        auto list = root.at("nationalities").get<std::vector<std::string>>();
        for (const auto& name : list)
            if (name.empty() || name.size() >= sizeof(Entity::nationality)) throw std::runtime_error("invalid nationality '" + name + "' in " + path.string());
        return list;
    }

    // The folder that holds database/ and config/ for a scenario file: the nearest
    // one above it, so that scenarios may be kept in folders of their own.
    static std::filesystem::path project_root_of(const std::filesystem::path& scenario_path) {
        const auto usual = scenario_path.parent_path().parent_path();
        std::error_code error;
        auto folder = std::filesystem::absolute(scenario_path, error).parent_path();
        for (int level = 0; level < 4 && folder.has_relative_path(); ++level, folder = folder.parent_path())
            if (std::filesystem::is_directory(folder / "database", error) && std::filesystem::is_directory(folder / "config", error)) return folder;
        return usual;
    }

    bool load_scenario(const char* scenario_json_path, const std::filesystem::path& data_project_root = {}) {
        try {
            const std::filesystem::path path(scenario_json_path);
            std::ifstream input(path);
            if (!input) throw std::runtime_error("cannot open scenario JSON: " + path.string());
            nlohmann::json root;
            input >> root;
            return load_scenario_json(std::move(root), data_project_root.empty() ? project_root_of(path) : data_project_root);
        } catch (const std::exception& error) { load_error = error.what(); entities.clear(); return false; }
    }

    bool load_scenario_json(nlohmann::json root, const std::filesystem::path& project_root) {
        contact_trace_counts.clear(); next_contact_trace_sec = 15.0;
        load_error.clear(); pending_orders.clear(); planned_actions.clear(); player_orders = {}; answer.reset(); last_tick_phases.clear(); last_contact_phases.clear(); active_sonar_emissions.clear(); entities.clear(); blue_contacts.clear(); red_contacts.clear(); neutral_contacts.clear(); platform_contacts.clear(); drone_records.clear(); aboard.clear(); as_loaded.clear(); next_id = 1;
        next_blue_base_number = next_red_base_number = next_neutral_base_number = 1; landed.clear();
        next_blue_contact_number = 1; next_red_contact_number = 1; next_neutral_contact_number = 1; sim_time = 0.0;
        event_log.clear(); last_event_line.clear();
        blue_client_event_line.clear(); red_client_event_line.clear(); neutral_client_event_line.clear();
        damage_rolls = defence_rolls = 0; side_doctrine.clear(); side_strategy.clear(); missions.clear(); relations.clear(); briefings.clear(); scenario_title.clear(); scenario_description.clear(); attackers.clear(); client_event_history.clear(); map_effects.clear(); own_fire.clear(); enemy_fire.clear(); routine_events.clear(); next_client_event_sequence.clear(); issued_contact_handles.clear();
        game_radar_visibility_scale = 1.0;
        game_radar_visibility_limit_nm = std::numeric_limits<double>::infinity();
        game_surface_horizon_scale_nm = 0.0;
        sea_state = 0;
        wind_from_deg.reset(); wind_kts = 0.0;
        sonar_conditions = {};
        sonar_memory.clear();
        thermal_layer = ThermalLayer::None;
        game_sensor_environment = {};
        satellite_links.clear();
        try {
            if (!root.is_object()) throw std::runtime_error("scenario JSON root must be an object");
            scenario_units::adapt_scenario(root);
            if (!root.contains("units") || !root["units"].is_array() || root["units"].empty())
                throw std::runtime_error("scenario JSON must contain a non-empty units array");
            doctrines = game_strategy::Catalog::load(project_root);
            if (!doctrines.user_problem.empty()) log_event("[WARN] Own doctrines not read: %s", doctrines.user_problem.c_str());
            if (root.contains("sides") && root.at("sides").is_array())
                for (const auto& entry : root.at("sides")) {
                    if (!entry.is_object() || !(entry.contains("doctrine") || entry.contains("rules_of_engagement") ||
                                                entry.contains("relations") || entry.contains("briefing") || entry.contains("missions") ||
                                                entry.contains("satellite_links"))) continue;
                    const auto side_named = [](const std::string& id) {
                        if (id != "BLUE" && id != "RED" && id != "NEUTRAL") throw std::runtime_error("unknown side '" + id + "'");
                        return id == "BLUE" ? Side::Blue : id == "RED" ? Side::Red : Side::Neutral;
                    };
                    const Side side = side_named(entry.value("id", std::string{}));
                    briefings[side] = entry.value("briefing", std::string{});
                    if (entry.contains("satellite_links")) {
                        const int links = entry.at("satellite_links").get<int>();
                        if (links < 0) throw std::runtime_error("satellite_links must not be negative");
                        satellite_links[side] = links;
                    }
                    if (entry.contains("doctrine")) {
                        // Rules of engagement used to be kept here and still may be.
                        auto doctrine = entry.at("doctrine");
                        side_strategy[side] = game_strategy::read(doctrine, doctrines);
                        game_doctrine::read(doctrine, side_doctrine[side]);
                    }
                    if (entry.contains("rules_of_engagement")) game_doctrine::read(entry.at("rules_of_engagement"), side_doctrine[side]);
                    if (entry.contains("missions")) missions[side] = game_strategy::read_missions(entry.at("missions"), doctrines);
                    if (!entry.contains("relations")) continue;
                    for (const auto& [other, view] : entry.at("relations").items()) {
                        const std::string word = view.is_string() ? view.get<std::string>() : std::string{};
                        if (word != "hostile" && word != "neutral" && word != "friendly")
                            throw std::runtime_error("relations must be hostile, neutral or friendly");
                        relations[side][side_named(other)] = word == "hostile" ? ContactAffiliation::Hostile
                            : word == "neutral" ? ContactAffiliation::Neutral : ContactAffiliation::Friendly;
                    }
                }
            const auto environment = root.value("environment", nlohmann::json::object());
            if (environment.contains("game_sensor_environment"))
                game_sensor_environment = GameSensorEnvironment::parse(
                    environment.at("game_sensor_environment"));
            sighting = game_visual::Conditions::parse(environment, root.value("time", nlohmann::json::object()));
            if (environment.contains("game_radar_visibility_scale") && !environment["game_radar_visibility_scale"].is_null())
                game_radar_visibility_scale = environment["game_radar_visibility_scale"].get<double>();
            if (environment.contains("game_radar_visibility_limit_nm") && !environment["game_radar_visibility_limit_nm"].is_null())
                game_radar_visibility_limit_nm = environment["game_radar_visibility_limit_nm"].get<double>();
            if (environment.contains("game_surface_horizon_scale_nm") &&
                !environment["game_surface_horizon_scale_nm"].is_null())
                game_surface_horizon_scale_nm = environment.at("game_surface_horizon_scale_nm").get<double>();
            if (!std::isfinite(game_surface_horizon_scale_nm) || game_surface_horizon_scale_nm < 0.0)
                throw std::runtime_error("invalid game surface horizon scale");
            if (environment.contains("sea_state") && !environment["sea_state"].is_null()) {
                if (!environment["sea_state"].is_number_integer())
                    throw std::runtime_error("sea_state must be a whole number from 0 to 9");
                sea_state = environment["sea_state"].get<int>();
                if (sea_state < 0 || sea_state > 9)
                    throw std::runtime_error("sea_state must be a whole number from 0 to 9");
            }
            if (environment.contains("wind_from_deg") && !environment["wind_from_deg"].is_null()) {
                wind_from_deg = environment["wind_from_deg"].get<double>();
                const bool named = environment.contains("wind_kts") && !environment["wind_kts"].is_null();
                wind_kts = named ? environment["wind_kts"].get<double>() : game_air_operations::usual_wind_kts(sea_state);
                if (!(*wind_from_deg >= 0.0 && *wind_from_deg <= 360.0) || !(wind_kts >= 0.0 && wind_kts <= 100.0))
                    throw std::runtime_error("wind_from_deg must be from 0 to 360 and wind_kts from 0 to 100");
            } else if (environment.contains("wind_kts") && !environment["wind_kts"].is_null())
                throw std::runtime_error("wind_kts needs wind_from_deg");
            if (environment.contains("thermal_layer") && !environment["thermal_layer"].is_null()) {
                thermal_layer = game_acoustic_layer::parse_layer(
                    environment["thermal_layer"].get<std::string>());
                if (thermal_layer != ThermalLayer::None && sea_state >= 6)
                    throw std::runtime_error("no thermal_layer can form at sea state 6 or above");
            }
            const auto map_place = root.value("map", nlohmann::json::object());
            sonar_conditions = game_sonar::Conditions::parse(environment, game_sensor_environment.rain,
                map_place.value("center_lat", 0.0));
            if (thermal_layer == ThermalLayer::Deep && sonar_conditions.shallow())
                throw std::runtime_error("no deep thermal_layer can form in water of 200 m or less");
            if (thermal_layer != ThermalLayer::None && sonar_conditions.ice != game_sonar::Ice::None)
                throw std::runtime_error("no thermal_layer can form under ice");
            mind_duct_weather();
            if (!std::isfinite(game_radar_visibility_scale) || game_radar_visibility_scale < 0.0 ||
                game_radar_visibility_scale > 1.0 || std::isnan(game_radar_visibility_limit_nm) ||
                game_radar_visibility_limit_nm < 0.0)
                throw std::runtime_error("invalid scenario radar visibility modifier");
            const std::string schema_version = root.value("schema_version", std::string{});
            // 1.1 extends the JSON-owned sensor/EMCON data used by the current
            // 2.4 scenario while retaining the 1.0 unit layout accepted here.
            if (schema_version != "1.0" && schema_version != "1.1")
                throw std::runtime_error("unsupported scenario JSON schema version: " + schema_version);
            std::string scenario_name = "unnamed";
            if (root.contains("scenario") && root["scenario"].is_object())
                scenario_name = root["scenario"].value("title", root["scenario"].value("id", scenario_name));
            scenario_title = scenario_name;
            if (root.contains("scenario") && root["scenario"].is_object()) scenario_description = root["scenario"].value("description", std::string{});
            const auto map = root.value("map", nlohmann::json::object());
            const double center_lat = map.value("center_lat", 0.0), center_lon = map.value("center_lon", 0.0);
            if (!std::isfinite(center_lat) || center_lat < -90.0 || center_lat > 90.0 ||
                !std::isfinite(center_lon) || center_lon < -180.0 || center_lon > 180.0)
                throw std::runtime_error("scenario map center latitude/longitude is invalid");
            map_center_lat = center_lat;
            map_center_lon = center_lon;
            const double lon_nm_per_deg = 60.0 * std::cos(center_lat * 3.14159265358979323846 / 180.0);
            std::string designator_error;
            if (!contact_designators.load(project_root / "config" / "contact_designators.json", designator_error))
                throw std::runtime_error("contact designator catalog: " + designator_error);
            // GR-031: neutral shipping sails under a different flag in every game.
            const auto nationalities = load_nationalities(project_root / "config" / "neutral_nationalities.json");
            // The same seed, scenario and orders give the same game.
            if (chosen_seed) game_seed = *chosen_seed;
            else { std::random_device entropy; game_seed = (static_cast<uint64_t>(entropy()) << 32) | entropy(); }
            game_random.seed(game_seed);
            const auto data_root = project_root / "database";
            game_horizon_catalog.load(data_root / "game_horizon_classes.json");
            const auto ships_dir = data_root / "ships";
            const auto sensors_dir = data_root / "sensors";
            const auto weapons_dir = data_root / "weapons";
            std::map<int, nlohmann::json> ships, aircraft, facilities, sensors, weapons;
            // One bad file must not stop the game: it matters only to a scenario that
            // needs its record, and then says so. Of two files with the same ID neither is used.
            std::map<std::pair<std::string, int>, std::string> unusable;
            std::string unreadable;
            const auto why_missing = [&](const char* id_key, int id) {
                const auto known = unusable.find({id_key, id});
                return known != unusable.end() ? ": " + known->second : unreadable.empty() ? std::string{} : ". Files that cannot be read: " + unreadable;
            };
            auto load_folder = [&](const std::filesystem::path& dir, const char* id_key, std::map<int, nlohmann::json>& out) {
                if (!std::filesystem::is_directory(dir)) throw std::runtime_error("JSON catalog directory not found: " + dir.string());
                std::map<int, std::string> from;
                for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                    if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
                    const std::string file = entry.path().filename().string();
                    try {
                        std::ifstream input(entry.path()); nlohmann::json record; input >> record;
                        if (!record.is_object() || !record.contains(id_key) || !record[id_key].is_number_integer())
                            throw std::runtime_error("catalog JSON missing integer " + std::string(id_key));
                        const int id = record[id_key].get<int>();
                        if (const auto [other, first] = from.emplace(id, file); !first) {
                            out.erase(id);
                            unusable[{id_key, id}] = "the files " + other->second + " and " + file + " have the same ID";
                            std::fprintf(stderr, "Database: %s and %s both have the ID %d. Neither is used.\n", other->second.c_str(), file.c_str(), id);
                        } else out.emplace(id, std::move(record));
                    } catch (const std::exception& problem) {
                        unreadable += (unreadable.empty() ? "" : ", ") + file;
                        std::fprintf(stderr, "Database: %s was left out: %s\n", file.c_str(), problem.what());
                    }
                }
            };
            // A player's own records come on top: new ones, and own versions of the game's.
            own_records = 0;
            auto load_catalog = [&](const std::filesystem::path& dir, const char* id_key, std::map<int, nlohmann::json>& out) {
                load_folder(dir, id_key, out);
                const auto own = player_folder::database(project_root) / dir.filename();
                if (!std::filesystem::is_directory(own)) return;
                std::map<int, nlohmann::json> added;
                load_folder(own, id_key, added);
                own_records += static_cast<int>(added.size());
                for (auto& [id, record] : added) out[id] = std::move(record);
            };
            load_catalog(ships_dir, "ship_id", ships);
            load_catalog(data_root / "aircraft", "aircraft_id", aircraft);
            if (std::filesystem::is_directory(data_root / "facilities")) load_catalog(data_root / "facilities", "facility_id", facilities);
            load_catalog(sensors_dir, "sensor_id", sensors);
            load_catalog(weapons_dir, "weapon_id", weapons);
            std::set<uint32_t> reserved_ids;
            for (const auto& unit : root["units"])
                if (unit.contains("unit_id")) reserved_ids.insert(unit.at("unit_id").get<uint32_t>());
            for (const auto& unit : root["units"]) {
                if (!unit.is_object()) throw std::runtime_error("scenario unit must be an object");
                require_default_loadout(unit);
                const auto& ship_key = unit.at("ship_id");
                if (!ship_key.is_number_integer() || ship_key.get<double>() < 1 ||
                    ship_key.get<double>() > std::numeric_limits<int>::max())
                    throw std::runtime_error("ship_id must be a positive integer");
                const int ship_id = ship_key.get<int>();
                const auto ship_it = ships.find(ship_id);
                const auto aircraft_it = aircraft.find(ship_id);
                nlohmann::json aircraft_as_platform;
                const nlohmann::json* platform_record = nullptr;
                if (ship_it != ships.end()) {
                    platform_record = &ship_it->second;
                } else if (aircraft_it != aircraft.end()) {
                    // Aircraft share the authoritative Entity movement/contact pipeline.
                    aircraft_as_platform = aircraft_it->second;
                    aircraft_as_platform["contact_type"] = "air";
                    aircraft_as_platform["ship_type"] = "Aircraft";
                    platform_record = &aircraft_as_platform;
                } else if (const auto base = facilities.find(ship_id); base != facilities.end()) {
                    aircraft_as_platform = base->second;
                    aircraft_as_platform["contact_type"] = "land";
                    aircraft_as_platform["ship_type"] = "Air Base";
                    platform_record = &aircraft_as_platform;
                } else {
                    throw std::runtime_error("scenario references missing ship_id/aircraft_id " + std::to_string(ship_id) +
                        (unusable.count({"ship_id", ship_id}) ? why_missing("ship_id", ship_id) : unusable.count({"facility_id", ship_id}) ? why_missing("facility_id", ship_id) : why_missing("aircraft_id", ship_id)));
                }
                const nlohmann::json chosen = with_loadout(*platform_record, unit);
                const auto& ship = chosen;
                Entity ent{};
                if (unit.contains("unit_id")) ent.id = unit.at("unit_id").get<uint32_t>();
                else {
                    while (next_id < std::numeric_limits<uint32_t>::max() && reserved_ids.count(next_id)) ++next_id;
                    if (next_id == std::numeric_limits<uint32_t>::max())
                        throw std::runtime_error("scenario unit ID space exhausted");
                    ent.id = next_id++;
                    reserved_ids.insert(ent.id);
                }
                ent.platform_source_id = ship_id;
                const std::string ship_type_for_domain = ship.value("ship_type", std::string{});
                std::string normalized_ship_type = ship_type_for_domain;
                std::transform(normalized_ship_type.begin(), normalized_ship_type.end(),
                    normalized_ship_type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                ent.is_submarine = normalized_ship_type.find("submarine") != std::string::npos;
                ent.contact_type = ship.value("contact_type",
                    ship.value("platform_domain", ship.value("domain", std::string("surface"))));
                if (!contact_designators.contains(ent.contact_type))
                    throw std::runtime_error("ship " + std::to_string(ship_id) +
                        " uses unknown contact_type/domain '" + ent.contact_type + "'");
                if (ent.contact_type == "submarine" || ent.contact_type == "subsurface") ent.is_submarine = true;
                const std::string side = unit.value("side", std::string("NEUTRAL"));
                if (side == "BLUE") ent.side = Side::Blue; else if (side == "RED") ent.side = Side::Red;
                else if (side == "NEUTRAL") ent.side = Side::Neutral; else throw std::runtime_error("invalid scenario side: " + side);
                const std::string name = unit.value("name", ship.value("name", std::string("Unit")));
                std::snprintf(ent.name, sizeof(ent.name), "%s", name.c_str());
                const auto class_name = ship.find("class_name");
                const std::string type_name = class_name != ship.end() && class_name->is_string() ? class_name->get<std::string>()
                    : ship.value("name", std::string{});
                std::snprintf(ent.class_name, sizeof(ent.class_name), "%s", type_name.substr(0, type_name.find(" [")).c_str());
                ent.computer_commanded = unit.value("computer", false);
                std::string nationality = unit.value("nationality", std::string{});
                if (nationality.size() >= sizeof(ent.nationality)) throw std::runtime_error("nationality is too long: " + nationality);
                if (nationality.empty() && ent.side == Side::Neutral && !nationalities.empty())
                    nationality = nationalities[static_cast<size_t>(game_random() % nationalities.size())];
                std::snprintf(ent.nationality, sizeof(ent.nationality), "%s", nationality.c_str());
                ent.land_base = ent.contact_type == "land" && facilities.contains(ship_id);
                const bool based = unit.contains("based_on");
                if (based && ent.contact_type != "air") throw std::runtime_error("only an aircraft can be based_on another unit: " + name);
                const bool starts_aboard = based && !unit.contains("altitude_m") && unit.value("operating_domain", std::string{}) != "AIR" &&
                    unit.value("navigation", nlohmann::json::object()).value("speed_kts", 0.0) <= 0.0;
                nlohmann::json position = unit.value("position", nlohmann::json::object());
                if (position.empty() && starts_aboard) position = {{"x_nm", 0.0}, {"y_nm", 0.0}}; // Where its host is.
                if (position.empty() && ent.land_base) position = ship.at("location");
                if (position.empty()) throw std::runtime_error("unit requires position: " + name);
                if (position.contains("x_nm") && position.contains("y_nm")) { ent.x_nm = position.at("x_nm").get<double>(); ent.y_nm = position.at("y_nm").get<double>(); }
                else { const double lat = position.at("latitude").get<double>(), lon = position.at("longitude").get<double>(); ent.y_nm = (lat-center_lat)*60.0; ent.x_nm = (lon-center_lon)*lon_nm_per_deg; }
                const auto nav = unit.value("navigation", nlohmann::json::object()); ent.heading_deg = nav.value("heading_deg", nav.value("course_deg",0.0)); ent.speed_kts = nav.value("speed_kts",0.0);
                const auto attrs = ship.value("game_attributes", nlohmann::json::object());
                ent.esm_share = unit.value("esm_share", true);
                // Initial vertical state is authoritative simulation state, not
                // a contact classification or an electromagnetic height category.
                ent.vertical.domain = ent.is_submarine ? OperatingDomain::Submerged :
                    (ent.contact_type == "air" ? OperatingDomain::Air : OperatingDomain::Surface);
                if (unit.contains("operating_domain"))
                    ent.vertical.domain = parse_operating_domain(unit.at("operating_domain").get<std::string>());
                if ((ent.vertical.domain == OperatingDomain::Periscope ||
                     ent.vertical.domain == OperatingDomain::Submerged) && !ent.is_submarine)
                    throw std::runtime_error("underwater operating domain requires a submarine");
                if (ent.is_submarine && ent.vertical.domain == OperatingDomain::Air)
                    throw std::runtime_error("submarine cannot use AIR operating domain");
                if (unit.contains("altitude_m")) {
                    scenario_units::validate_number(unit, "altitude_m", 0.0,
                        std::numeric_limits<double>::infinity());
                    if (ent.vertical.domain != OperatingDomain::Air)
                        throw std::runtime_error("altitude_m requires AIR operating domain");
                    ent.vertical.altitude_m = unit.at("altitude_m").get<double>();
                }
                if (ent.is_submarine) {
                    double max_depth = game_vertical_motion::DEFAULT_MAX_DEPTH_M;
                    if (attrs.contains("max_depth_m") && !attrs["max_depth_m"].is_null())
                        max_depth = attrs["max_depth_m"].get<double>();
                    if (!std::isfinite(max_depth) || max_depth <= game_vertical_motion::PERISCOPE_LIMIT_M)
                        throw std::runtime_error("invalid max_depth_m for ship " + std::to_string(ship_id));
                    ent.small_boat = ent.displacement_t > 0.0 && game_visual::size_class(ent.displacement_t) >= 4;
                    max_depth = std::min(max_depth, game_vertical_motion::deepest_above_bottom(sonar_conditions.water_depth_m, ent.small_boat));
                    if (ent.vertical.domain != OperatingDomain::Surface && max_depth <= 0.0)
                        throw std::runtime_error("water_depth_m is too shallow for a submerged submarine: " + name);
                    ent.vertical_limits = game_vertical_motion::submarine_limits(max_depth);
                    ent.hull_depth_m = max_depth;
                    if (unit.contains("depth_m")) {
                        scenario_units::validate_number(unit, "depth_m", 0.0, max_depth);
                        ent.vertical.depth_m = unit.at("depth_m").get<double>();
                        const auto domain = game_vertical_motion::domain_at_depth(ent.vertical.depth_m);
                        if (unit.contains("operating_domain") && domain != ent.vertical.domain)
                            throw std::runtime_error("depth_m does not match operating_domain");
                        ent.vertical.domain = domain;
                    } else {
                        ent.vertical.depth_m =
                            ent.vertical.domain == OperatingDomain::Surface ? 0.0 :
                            ent.vertical.domain == OperatingDomain::Periscope
                                ? game_vertical_motion::PERISCOPE_DEPTH_M
                                : std::min(max_depth, game_vertical_motion::DEFAULT_SUBMERGED_DEPTH_M);
                    }
                } else if (unit.contains("depth_m")) {
                    throw std::runtime_error("depth_m requires a submarine");
                }
                if (ent.vertical.domain == OperatingDomain::Air) {
                    double ceiling = game_vertical_motion::DEFAULT_CEILING_M, climb = game_vertical_motion::DEFAULT_CLIMB_MPS;
                    if (attrs.contains("max_altitude_ft") && attrs["max_altitude_ft"].is_number())
                        ceiling = attrs["max_altitude_ft"].get<double>() * 0.3048;
                    if (attrs.contains("climb_rate_mps") && attrs["climb_rate_mps"].is_number())
                        climb = attrs["climb_rate_mps"].get<double>();
                    if (!std::isfinite(ceiling) || ceiling <= game_vertical_motion::MIN_FLIGHT_ALTITUDE_M ||
                        !std::isfinite(climb) || climb <= 0.0)
                        throw std::runtime_error("invalid ceiling or climb rate for aircraft " + std::to_string(ship_id));
                    ent.vertical_limits = game_vertical_motion::aircraft_limits(
                        std::max(ceiling, ent.vertical.altitude_m.value_or(0.0)), climb);
                }
                ent.vertical.em_mast_deployed = unit.value("em_mast_deployed", false);
                if (ent.vertical.em_mast_deployed && ent.vertical.domain != OperatingDomain::Periscope)
                    throw std::runtime_error("em_mast_deployed requires PERISCOPE operating domain");
                if (unit.contains("game_horizon_elevation"))
                    throw std::runtime_error("game_horizon_elevation retired; use game_horizon_category");
                if (ent.vertical.domain == OperatingDomain::Surface) {
                    // The same catalog applies to every surfaced platform.
                    ent.game_horizon_category = resolve_game_horizon_category(attrs, unit);
                } else if (ent.is_submarine) {
                    ent.game_horizon_category = resolve_game_horizon_category(attrs, unit); // For surfacing.
                } else if (unit.contains("game_horizon_category")) {
                    // Validate explicit legacy data, but it does not set the
                    // operating height for AIR, PERISCOPE or SUBMERGED.
                    (void)parse_game_horizon_category(unit.at("game_horizon_category").get<std::string>());
                }
                if (attrs.contains("max_speed_kts") && !attrs["max_speed_kts"].is_null()) ent.base_max_speed_kts = attrs["max_speed_kts"].get<double>();
                if (attrs.contains("damage_points") && !attrs["damage_points"].is_null()) ent.max_dp = attrs["damage_points"].get<int>();
                ent.surfaced_max_speed_kts = attrs.value("surfaced_max_speed_kts", 0.0);
                ent.can_crash_dive = ent.is_submarine && attrs.value("crash_dive", false);
                if (const auto cells = attrs.find("battery"); cells != attrs.end()) {
                    if (!ent.is_submarine) throw std::runtime_error("battery requires a submarine: " + name);
                    ent.battery.capacity = cells->at("charge_units").get<double>();
                    if (!std::isfinite(ent.battery.capacity) || ent.battery.capacity <= 0.0)
                        throw std::runtime_error("invalid battery for ship " + std::to_string(ship_id));
                    ent.battery.old_technology = cells->value("old_technology", false);
                    ent.battery.lithium = cells->value("lithium", false);
                    ent.battery.aip_capacity = ent.battery.aip_left = !cells->value("air_independent", false) ? 0.0
                        : cells->value("air_independent_units", game_submarine_battery::AIP_TOTAL_UNITS);
                    const double percent = unit.value("battery_pct", 100.0);
                    if (!std::isfinite(percent) || percent < 0.0 || percent > 100.0)
                        throw std::runtime_error("battery_pct must be 0 to 100: " + name);
                    ent.battery.charge = ent.battery.capacity * percent / 100.0;
                } else if (unit.contains("battery_pct")) throw std::runtime_error("battery_pct requires a battery: " + name);
                ent.vertical.snorkel_deployed = unit.value("snorkeling", false);
                if (ent.vertical.snorkel_deployed && (!ent.battery.fitted() || ent.vertical.domain != OperatingDomain::Periscope))
                    throw std::runtime_error("snorkeling requires a diesel submarine at periscope depth: " + name);
                ent.max_speed_kts=ent.base_max_speed_kts; ent.dp=ent.max_dp;
                ent.in_service_year = attrs.value("in_service_year", 1960);
                ent.single_shaft = attrs.value("single_shaft", false);
                ent.merchant_hull = attrs.contains("cargo");
                ent.map_symbol = ship.value("map_symbol", std::string{});
                if (!game_map_symbol::valid(ent.map_symbol))
                    ent.map_symbol = game_map_symbol::from_type(ship.value("category", std::string{}), ent.contact_type, ent.merchant_hull);
                ent.double_hull = attrs.value("double_hull", false);
                ent.cargo = attrs.value("cargo", std::string{});
                if (const auto body = ship.find("characteristics"); body != ship.end() && body->is_object()) {
                    const auto tonnes = [&](const char* key) {
                        return body->contains(key) && (*body)[key].is_number() ? (*body)[key].get<double>() : 0.0;
                    };
                    if (const auto engines = body->find("propulsion"); engines != body->end() && engines->is_object()) {
                        const auto pitch = engines->find("controllable_pitch");
                        ent.controllable_pitch = pitch != engines->end() && pitch->is_boolean() && pitch->get<bool>();
                        ent.waterjet = engines->value("waterjet", false);
                    }
                    ent.displacement_t = game_visual::size_displacement_t(tonnes("displacement_standard_t"),
                        tonnes("displacement_full_t"), tonnes("displacement_empty_t"), ent.is_submarine);
                }
                read_air_operations(ent, ship, attrs, unit, starts_aboard);
                ent.armor = game_armor::read(attrs);
                ent.gunnery_standard = attrs.value("gunnery_standard", ent.gunnery_standard);
                if (ent.gunnery_standard < 4 || ent.gunnery_standard > 6) throw std::runtime_error("invalid gunnery_standard");
                ent.maritime_patrol = attrs.contains("role") && attrs["role"].is_string() &&
                    attrs["role"].get<std::string>() == "maritime_patrol";
                if (const auto towed = attrs.find("towed_torpedo_decoy"); towed != attrs.end() && towed->is_object()) // GR-064.
                    ent.towed_decoy_generation = towed->at("generation").get<int>();
                if (const auto ecm = attrs.find("electronic_countermeasures"); ecm != attrs.end() && ecm->is_object()) { // GR-059.
                    ent.ecm_generation = ecm->at("generation").get<int>();
                    ent.jammer_fitted = ecm->value("jammer", false);
                    if (ent.ecm_generation < 1 || ent.ecm_generation > 4) throw std::runtime_error("invalid electronic_countermeasures generation");
                }
                // GR-024: size sets the radar and sonar echo unless the record gives an exception.
                if (attrs.contains("radar_signature") || ent.displacement_t <= 0.0)
                    ent.radar_signature = radar_signature_from_string(
                        attrs.value("radar_signature", std::string("medium")));
                else
                    ent.radar_signature = radar_signature_for_hull(ent.displacement_t, ent.is_submarine);
                if (ent.displacement_t > 0.0 && ent.vertical.domain != OperatingDomain::Air)
                    ent.active_acoustic_target_strength_class = echo_strength_for_hull(ent.displacement_t);

                // Missing acoustic data remains Unknown. Dynamic cavitation
                // and ultra-quiet state are never inferred from catalogue data.
                const auto acoustic = attrs.value("acoustic_model", nlohmann::json::object());
                if (!acoustic.is_object())
                    throw std::runtime_error("ship " + std::to_string(ship_id) + " acoustic_model must be an object");
                if (acoustic.contains("passive_noise_class"))
                    ent.passive_acoustic_noise_class = passive_acoustic_noise_class_from_string(acoustic.at("passive_noise_class").get<std::string>());
                if (acoustic.contains("active_target_strength_class"))
                    ent.active_acoustic_target_strength_class = active_acoustic_target_strength_from_string(acoustic.at("active_target_strength_class").get<std::string>());
                if (acoustic.contains("propulsion_type"))
                    ent.acoustic_propulsion_type = acoustic_propulsion_type_from_string(acoustic.at("propulsion_type").get<std::string>());
                ent.readiness = game_underway::readiness_from_string(unit.value("engine_readiness", std::string("ready")));
                if (ent.readiness != game_underway::Readiness::Ready) {
                    if (!ent.handles_as_ship() || (ent.is_submarine && ent.vertical.domain != OperatingDomain::Surface))
                        throw std::runtime_error(std::string(ent.name) + ": only a surfaced vessel can have its engines shut down");
                    if (ent.speed_kts > 0.0) throw std::runtime_error(std::string(ent.name) + ": a vessel with its engines shut down must have speed 0");
                    if (ent.readiness == game_underway::Readiness::InportSteaming && !game_underway::raises_steam(ent.acoustic_propulsion_type))
                        throw std::runtime_error(std::string(ent.name) + ": in-port steaming needs a steam or nuclear plant");
                }
                if (acoustic.contains("data_quality"))
                    ent.acoustic_data_quality = acoustic_data_quality_from_string(acoustic.at("data_quality").get<std::string>());
                if (acoustic.contains("anechoic_coating") && !acoustic.at("anechoic_coating").is_null()) {
                    if (!acoustic.at("anechoic_coating").is_boolean())
                        throw std::runtime_error("ship " + std::to_string(ship_id) + " acoustic_model.anechoic_coating must be boolean or null");
                    ent.anechoic_coating_known = true;
                    ent.anechoic_coating = acoustic.at("anechoic_coating").get<bool>();
                }

                // Optional catalog numbers may explicitly be null when source data is unknown.
                // Preserve the source record and use the same runtime fallback as an absent field.
                auto optional_number = [](const nlohmann::json& obj, const char* key, auto fallback) {
                    const auto it = obj.find(key);
                    if (it == obj.end() || it->is_null()) return fallback;
                    if (!it->is_number())
                        throw std::runtime_error(std::string("invalid numeric catalog field: ") + key);
                    return it->template get<decltype(fallback)>();
                };
                // Minimal Harpoon V runtime fit: derive usable search/ESM ranges and
                // surface-combat weapons from the ship's referenced JSON records.
                VisualSensorRuntime lookout{};
                std::snprintf(lookout.name, sizeof(lookout.name), "Lookout");
                if (!ship.contains("control_link")) ent.visual_sensors.push_back(lookout); // Nobody is aboard an unmanned vehicle.
                for (const auto& ref : ship.value("sensors", nlohmann::json::array())) {
                    const int sensor_id = ref.at("sensor_id").get<int>();
                    const auto it = sensors.find(sensor_id);
                    if (it == sensors.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " references missing sensor_id " + std::to_string(sensor_id) + why_missing("sensor_id", sensor_id));
                    const auto& sensor = it->second;
                    const auto ga = sensor.value("game_attributes", nlohmann::json::object());
                    const double range = optional_number(ga, "max_range_nm", 0.0);
                    const std::string category = sensor.value("category", std::string{});
                    if (category == "radar" && ga.value("active", false)) {
                        const auto source = sensor.value("source_parameters", nlohmann::json::object());
                        const auto capabilities = source.value("capabilities", nlohmann::json::array());
                        auto has = [&](const char* value) {
                            return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
                        };
                        RadarSensorRuntime runtime{};
                        runtime.sensor_id = sensor_id;
                        runtime.nominal_range_nm = range;
                        runtime.surface_search = has("surface_search") || has("navigation");
                        runtime.air_search = has("air_search");
                        runtime.height_finding = has("3d") || has("altitude_information") || has("height_finding");
                        if (source.contains("generation") && source["generation"].is_string())
                            runtime.generation = game_radar_altitude::generation_from_text(
                                source["generation"].get<std::string>());
                        runtime.generation = optional_number(ga, "radar_generation", runtime.generation);
                        if (runtime.generation < 1 || runtime.generation > 6)
                            throw std::runtime_error("invalid radar_generation for sensor " + std::to_string(sensor_id));
                        runtime.fire_control_director = has("fire_control") && has("weapon_director");
                        runtime.navigation = has("navigation");
                        runtime.low_altitude_search = has("low_altitude_search");
                        runtime.targeting = has("targeting_complex");
                        runtime.isar = has("isar");
                        runtime.arc_deg = optional_number(ga, "arc_deg", 360.0);
                        if (!std::isfinite(runtime.arc_deg) || runtime.arc_deg <= 0.0 || runtime.arc_deg > 360.0)
                            throw std::runtime_error("invalid arc_deg for sensor " + std::to_string(sensor_id));
                        auto add_role = [&](const char* role) {
                            if (std::find(runtime.fire_control_roles.begin(),
                                    runtime.fire_control_roles.end(), role) == runtime.fire_control_roles.end())
                                runtime.fire_control_roles.emplace_back(role);
                        };
                        const char* explicit_roles[] = {
                            "surface_tracking", "air_tracking", "radar_illumination",
                            "command_guidance", "gun", "asw_fire_control", "torpedo_control"
                        };
                        for (const char* role : explicit_roles)
                            if (has(role)) add_role(role);
                        if (has("surface_to_surface")) add_role("surface_tracking");
                        if (has("surface_to_air")) add_role("air_tracking");
                        if (has("gun_fire_control")) add_role("gun");
                        runtime.emission = game_esm::emission(ga.value("esm_emission",
                            std::string(has("navigation") ? "navigation"
                                : runtime.air_search && range >= game_esm::LONG_RANGE_AIR_SEARCH_NM
                                    ? "long_range_air_search" : "standard")));
                        const auto interval = source.find("scan_interval_sec");
                        if (interval != source.end() && !interval->is_null())
                            runtime.scan_interval_sec = interval->get<double>();
                        if (!std::isfinite(runtime.scan_interval_sec) || runtime.scan_interval_sec <= 0.0)
                            throw std::runtime_error("invalid radar scan interval for sensor " + std::to_string(sensor_id));
                        const std::string sensor_name = sensor.value("name", std::string("Radar"));
                        std::snprintf(runtime.name, sizeof(runtime.name), "%s", sensor_name.c_str());
                        const auto derived = sensor.value("derived_attributes", nlohmann::json::object());
                        const auto status = derived.value("status", std::string{});
                        const bool rated = status == "calculated" || status == "published";
                        const auto table = derived.value("surface_detection_range_nm", nlohmann::json::object());
                        auto read_envelope = [&](const nlohmann::json& envelope, double (&ranges)[5]) {
                            const char* names[] = {"large", "medium", "small", "very_small", "stealthy"};
                            for (size_t k = 0; k < 5; ++k) {
                                ranges[k] = envelope.at(names[k]).get<double>();
                                if (!std::isfinite(ranges[k]) || ranges[k] < 0.0)
                                    throw std::runtime_error("invalid game radar envelope for sensor " + std::to_string(sensor_id));
                            }
                        };
                        if (runtime.surface_search && rated && !table.empty()) {
                            // Preserve the existing provisional gameplay envelope; do not recalibrate source data.
                            read_envelope(table, runtime.surface_detection_nm);
                        } else if (runtime.surface_search) {
                            std::fprintf(stderr, "SENSOR DATA WARNING: ship %d (%s) carries %s without a surface detection envelope; it cannot find ships\n",
                                ship_id, ent.name, runtime.name);
                        }
                        // Air and surface detection envelopes are both calculated
                        // performance data. Keep them together under derived_attributes;
                        // game_attributes contains operational settings only.
                        if (runtime.air_search && rated &&
                            derived.contains("air_detection_range_nm") &&
                            derived["air_detection_range_nm"].is_object())
                            read_envelope(derived["air_detection_range_nm"], runtime.air_detection_nm);
                        else if (rated && derived.contains("low_altitude_detection_range_nm") && !runtime.air_search) {
                            // 5.2.4: finds low and medium flyers, and sea-skimmers without extra clutter.
                            read_envelope(derived["low_altitude_detection_range_nm"], runtime.air_detection_nm);
                            runtime.air_search = runtime.low_altitude_search = true;
                            runtime.air_ceiling_m = game_flight::MEDIUM_M;
                        } else if (runtime.air_search)
                            std::fprintf(stderr, "SENSOR DATA WARNING: ship %d (%s) carries %s without an air detection envelope; it cannot find aircraft\n",
                                ship_id, ent.name, runtime.name);
                        if (runtime.surface_search)
                            ent.radar_range_nm = std::max(ent.radar_range_nm, runtime.surface_detection_nm[0]);
                        // GR-017: one platform entry may stand for several identical
                        // directors, each able to guide on several targets at once.
                        const int channels = optional_number(ga, "engagement_channels", 1);
                        if (channels < 1) throw std::runtime_error("invalid engagement_channels for sensor " + std::to_string(sensor_id));
                        runtime.engagement_channels = channels * std::max(1, optional_number(ref, "quantity", 1));
                        ent.radars.push_back(runtime);
                    }
                    if (category == "esm" && ga.value("passive", false)) {
                        ESMReceiverRuntime receiver{};
                        receiver.sensor_id = sensor_id;
                        const auto esm_generation = ga.find("esm_generation");
                        receiver.generation = esm_generation == ga.end() || esm_generation->is_null()
                            ? game_esm::Generation::Standard
                            : esm_generation->is_number_integer()
                                ? game_esm::generation(esm_generation->get<int>())
                                : game_esm::generation(esm_generation->get<std::string>());
                        receiver.bearing_error_deg = optional_number(ga, "bearing_error_deg",
                            game_esm::default_bearing_error_deg(receiver.generation));
                        receiver.nominal_range_nm = range;
                        const auto source = sensor.value("source_parameters", nlohmann::json::object());
                        receiver.scan_interval_sec = optional_number(source, "scan_interval_sec", 1.0);
                        if (!std::isfinite(receiver.bearing_error_deg) ||
                            receiver.bearing_error_deg <= 0 || receiver.bearing_error_deg >= 90 ||
                            !std::isfinite(range) || range < 0 ||
                            !std::isfinite(receiver.scan_interval_sec) ||
                            receiver.scan_interval_sec <= 0.0)
                            throw std::runtime_error("invalid ESM range, bearing_error_deg, or scan interval for sensor " + std::to_string(sensor_id));
                        const auto capabilities = source.value("capabilities", nlohmann::json::array());
                        const auto listed = [&](const char* value) {
                            return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
                        };
                        receiver.radar_band = !listed("hf_df") ||
                            listed("radar_warning") || listed("emitter_detection");
                        receiver.targeting = listed("targeting_complex");
                        // Sets that also list emitter detection are full receivers.
                        receiver.warning_only = listed("radar_warning") &&
                            !listed("emitter_detection") && !listed("direction_finding");
                        const std::string esm_name = sensor.value("name", std::string("ESM"));
                        std::snprintf(receiver.name, sizeof(receiver.name), "%s", esm_name.c_str());
                        ent.esm_receivers.push_back(receiver);
                        // Retain the maximum only for legacy status/display fields.
                        if (receiver.radar_band && range >= ent.esm_range_nm) {
                            ent.esm_error_deg = receiver.bearing_error_deg;
                            ent.esm_generation = receiver.generation;
                            ent.esm_range_nm = range;
                            std::snprintf(ent.esm_sensor_name, sizeof(ent.esm_sensor_name), "%s", esm_name.c_str());
                        }
                    }
                    if (const std::string optics = ga.value("optical_director", std::string{}); !optics.empty()) {
                        if (optics != "optical" && optics != "electro_optical") throw std::runtime_error("invalid optical_director: " + optics);
                        ent.optical_director = std::max(ent.optical_director, optics == "optical" ? 1 : 2);
                    }
                    if (category == "electro_optical") {
                        // Only general visual search; director cameras need a cue.
                        const auto source = sensor.value("source_parameters", nlohmann::json::object());
                        const auto capabilities = source.value("capabilities", nlohmann::json::array());
                        if (std::find(capabilities.begin(), capabilities.end(), "visual_search") != capabilities.end()) {
                            VisualSensorRuntime optic{};
                            optic.sensor_id = sensor_id;
                            optic.lookout = false;
                            optic.night_vision = std::any_of(capabilities.begin(), capabilities.end(),
                                [](const nlohmann::json& value) { return value == "lltv" || value == "llltv"; });
                            optic.max_range_nm = range;
                            optic.scan_interval_sec = optional_number(source, "scan_interval_sec", 10.0);
                            if (!std::isfinite(range) || range < 0.0 ||
                                !std::isfinite(optic.scan_interval_sec) || optic.scan_interval_sec <= 0.0)
                                throw std::runtime_error("invalid optic range or scan interval for sensor " + std::to_string(sensor_id));
                            std::snprintf(optic.name, sizeof(optic.name), "%s",
                                sensor.value("name", std::string("Optic")).c_str());
                            ent.visual_sensors.push_back(optic);
                        }
                    }
                    if (category == "sonar") {
                        SonarSensorRuntime runtime{};
                        runtime.sensor_id = sensor_id;
                        runtime.active_capable = ga.value("active", false);
                        runtime.passive_capable = ga.value("passive", false);
                        const auto source = sensor.value("source_parameters", nlohmann::json::object());
                        const double interval = optional_number(source, "scan_interval_sec", 1.0);
                        if (!std::isfinite(interval) || interval <= 0.0 ||
                            !std::isfinite(range) || range < 0.0)
                            throw std::runtime_error("invalid sonar range or scan interval for sensor " + std::to_string(sensor_id));
                        runtime.scan_interval_sec = interval;
                        runtime.bearing_error_deg = optional_number(ga, "bearing_error_deg", 1.0);
                        if (!std::isfinite(runtime.bearing_error_deg) ||
                            runtime.bearing_error_deg <= 0.0 || runtime.bearing_error_deg >= 90.0)
                            throw std::runtime_error("invalid sonar bearing_error_deg for sensor " + std::to_string(sensor_id));
                        const auto capabilities = source.value("capabilities", nlohmann::json::array());
                        auto has_capability = [&](const char* value) {
                            return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
                        };
                        runtime.surface_search = has_capability("surface_search");
                        runtime.submarine_search = has_capability("submarine_search");
                        runtime.acoustic_intercept = has_capability("acoustic_intercept");
                        if (!runtime.surface_search && !runtime.submarine_search && !runtime.acoustic_intercept)
                            throw std::runtime_error("sonar " + std::to_string(sensor_id) + " names nothing it can hear in source_parameters.capabilities");
                        if (has_capability("hull_mounted")) runtime.array_type = SonarArrayType::Hull;
                        else if (has_capability("towed_array")) runtime.array_type = SonarArrayType::Towed;
                        else if (has_capability("flank_array")) runtime.array_type = SonarArrayType::Flank;
                        else if (has_capability("variable_depth")) runtime.array_type = SonarArrayType::VariableDepth;
                        else if (has_capability("dipping")) runtime.array_type = SonarArrayType::Dipping;
                        else if (has_capability("sonobuoy")) runtime.array_type = SonarArrayType::Sonobuoy;
                        read_sonar_ratings(ga, runtime);
                        runtime.can_range_passively = ga.value("passive_ranging", false);
                        const std::string sonar_name = sensor.value("name", std::string("Sonar"));
                        std::snprintf(runtime.name, sizeof(runtime.name), "%s", sonar_name.c_str());
                        ent.sonars.push_back(runtime);
                        if (runtime.active_capable)
                            ent.active_sonar_range_nm = std::max(ent.active_sonar_range_nm, runtime.active_range_nm);
                    }
                }
                // Database-owned magazine capacities and initial allocations; runtime tracks expenditure only.
                std::map<int, std::string> weapon_magazine_ids;
                const auto equipment_fit = ship.value("equipment_fit", nlohmann::json::object());
                std::set<std::string> declared_magazine_ids;
                for (const auto& magazine : equipment_fit.value("magazines", nlohmann::json::array())) {
                    if (!magazine.contains("magazine_id")) continue;
                    if (!magazine.at("magazine_id").is_string() || magazine.at("magazine_id").get<std::string>().empty()) throw std::runtime_error("ship " + std::to_string(ship_id) + " has invalid magazine_id");
                    const std::string magazine_id = magazine.at("magazine_id").get<std::string>();
                    if (!declared_magazine_ids.insert(magazine_id).second) throw std::runtime_error("ship " + std::to_string(ship_id) + " has duplicate magazine_id " + magazine_id);
                    if (!magazine.contains("capacity") || !magazine.at("capacity").is_number_integer() || magazine.at("capacity").get<int>() < 0) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " has invalid capacity");
                    const int capacity = magazine.at("capacity").get<int>(); int allocated = 0;
                    if (!magazine.contains("caliber_mm") || !magazine.at("caliber_mm").is_number() || magazine.at("caliber_mm").get<double>() <= 0.0)
                        throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " requires a positive database caliber_mm");
                    const auto allowed_categories = magazine.value("compatible_categories", nlohmann::json::array());
                    if (!allowed_categories.is_array() || allowed_categories.empty())
                        throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " requires compatible_categories");
                    for (const auto& content : magazine.value("contents", nlohmann::json::array())) {
                        if (!content.contains("weapon_id") || !content.at("weapon_id").is_number_integer() || !content.contains("quantity") || !content.at("quantity").is_number_integer() || content.at("quantity").get<int>() < 0) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " content requires weapon_id and non-negative quantity");
                        const int weapon_id = content.at("weapon_id").get<int>(); const int quantity = content.at("quantity").get<int>();
                        const auto weapon_it = weapons.find(weapon_id);
                        if (weapon_it == weapons.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " references missing weapon_id " + std::to_string(weapon_id) + why_missing("weapon_id", weapon_id));
                        const std::string weapon_category = weapon_it->second.value("category", std::string{});
                        const auto weapon_attributes = weapon_it->second.value("game_attributes", nlohmann::json::object());
                        if (magazine.contains("caliber_mm")) {
                            if (!weapon_attributes.contains("caliber_mm") || !weapon_attributes.at("caliber_mm").is_number() ||
                                std::abs(weapon_attributes.at("caliber_mm").get<double>() - magazine.at("caliber_mm").get<double>()) > 0.01)
                                throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id +
                                    " caliber is incompatible with weapon " + std::to_string(weapon_id));
                        }
                        if (!allowed_categories.empty() && std::find(allowed_categories.begin(), allowed_categories.end(), weapon_category) == allowed_categories.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " incompatible weapon category " + weapon_category);
                        allocated += quantity;
                        if (allocated > capacity) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " load " + std::to_string(allocated) + " exceeds database capacity " + std::to_string(capacity));
                        const auto prior = weapon_magazine_ids.find(weapon_id);
                        if (prior != weapon_magazine_ids.end() && prior->second != magazine_id) throw std::runtime_error("ship " + std::to_string(ship_id) + " weapon assigned to multiple magazines");
                        weapon_magazine_ids[weapon_id] = magazine_id;
                        int platform_quantity = -1;
                        for (const auto& platform_ref : ship.value("weapons", nlohmann::json::array())) if (platform_ref.value("weapon_id", 0) == weapon_id) { platform_quantity = optional_number(platform_ref, "quantity", 0); break; }
                        if (platform_quantity != quantity) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " allocation for weapon " + std::to_string(weapon_id) + " does not match platform weapons quantity");
                    }
                }
                for (const auto& platform_ref : ship.value("weapons", nlohmann::json::array())) {
                    const int weapon_id = platform_ref.at("weapon_id").get<int>();
                    if (platform_ref.contains("magazine_id")) {
                        if (!platform_ref.at("magazine_id").is_string() || !declared_magazine_ids.count(platform_ref.at("magazine_id").get<std::string>())) throw std::runtime_error("ship " + std::to_string(ship_id) + " weapon " + std::to_string(weapon_id) + " references undeclared magazine");
                        const std::string declared = platform_ref.at("magazine_id").get<std::string>();
                        if (!weapon_magazine_ids.count(weapon_id) || weapon_magazine_ids.at(weapon_id) != declared) throw std::runtime_error("ship " + std::to_string(ship_id) + " weapon " + std::to_string(weapon_id) + " magazine assignment mismatch");
                    }
                }
                auto validate_mount_magazine = [&](const nlohmann::json& mounts, const char* field) {
                    for (const auto& mount : mounts) if (mount.contains("magazine_id")) {
                        const auto& id = mount.at("magazine_id");
                        if (!id.is_string() || !declared_magazine_ids.count(id.get<std::string>()))
                            throw std::runtime_error("ship " + std::to_string(ship_id) + " " + field + " references undeclared magazine");
                    }
                };
                validate_mount_magazine(ship.value("mounts", nlohmann::json::array()), "mount");
                validate_mount_magazine(equipment_fit.value("launchers", nlohmann::json::array()), "launcher");
                int missile_slot = 0;
                for (const auto& ref : ship.value("weapons", nlohmann::json::array())) {
                    const int weapon_id = ref.at("weapon_id").get<int>();
                    const auto it = weapons.find(weapon_id);
                    if (it == weapons.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " references missing weapon_id " + std::to_string(weapon_id) + why_missing("weapon_id", weapon_id));
                    const auto& weapon = it->second;
                    const auto ga = weapon.value("game_attributes", nlohmann::json::object());
                    const std::string category = weapon.value("category", std::string{});
                    if (category != "gun" && category != "missile" &&
                        category != "torpedo" && category != "countermeasure") {
                        throw std::runtime_error("weapon " + std::to_string(weapon_id) +
                            " (" + weapon.value("name", std::string("unnamed")) +
                            ") has unsupported category '" + category +
                            "'; expected gun, missile, torpedo, or countermeasure");
                    }
                    const int quantity = optional_number(ref, "quantity", 0);
                    const auto domains = ga.value("target_domains", nlohmann::json::array());
                    const bool surface_capable = std::find(domains.begin(), domains.end(), "surface") != domains.end();
                    const std::string wname = weapon.value("name", std::string{});
                    const auto fire_control = ga.value("fire_control", nlohmann::json::object());
                    const bool director_required =
                        fire_control.contains("director_required") &&
                        fire_control.at("director_required").is_boolean() &&
                        fire_control.at("director_required").get<bool>();
                    const std::string launch_solution =
                        fire_control.value("launch_solution", std::string("unknown"));

                    // Unknown source performance is not zero performance: carry the
                    // weapon as inventory only rather than inventing a value or
                    // rejecting the whole platform.
                    const auto catalogued = [&](const char* key) {
                        return ga.contains(key) && !ga.at(key).is_null();
                    };
                    const bool has_launch_performance =
                        catalogued("max_range_nm") && catalogued("speed_kts") && catalogued("damage_dp");
                    if (category == "missile" && surface_capable && !has_launch_performance)
                        std::fprintf(stderr,
                            "WEAPON DATA WARNING: ship %d (%s) carries %s without catalogued range/speed/damage; inventory only, not launchable\n",
                            ship_id, ent.name, wname.c_str());

                    if (category == "countermeasure") {
                        CountermeasureInventoryItem store{};
                        store.catalogue_id = weapon_id;
                        store.name = wname;
                        store.countermeasure_type =
                            ga.contains("countermeasure_type") &&
                            ga.at("countermeasure_type").is_string()
                                ? ga.at("countermeasure_type").get<std::string>() : "unknown";
                        store.quantity = quantity;
                        store.max_quantity = quantity;
                        if (weapon_magazine_ids.count(weapon_id)) store.magazine_id = weapon_magazine_ids.at(weapon_id);
                        store.catalogue_attributes = ga;
                        store.decoy_generation = ga.value("torpedo_decoy_generation", 2);
                        store.torpedo_decoy = store.countermeasure_type == "other" &&
                            std::find(domains.begin(), domains.end(), "subsurface") != domains.end();
                        ent.countermeasure_inventory.push_back(std::move(store));
                    } else {
                        WeaponInventoryItem item{};
                        item.catalogue_id = weapon_id;
                        item.category = category == "gun"
                            ? WeaponInventoryCategory::Gun
                            : category == "torpedo"
                                ? WeaponInventoryCategory::Torpedo
                                : WeaponInventoryCategory::Missile;
                        item.name = wname;
                        item.role = ga.contains("role") && ga.at("role").is_string()
                            ? ga.at("role").get<std::string>() : std::string{};
                        item.target_domains.reserve(domains.size());
                        for (const auto& domain : domains)
                            if (domain.is_string())
                                item.target_domains.push_back(domain.get<std::string>());
                        item.quantity = quantity;
                        item.max_quantity = quantity;
                        item.mounts = item.mounts_left = std::max(1, optional_number(ref, "mounts", 1));
                        if (weapon_magazine_ids.count(weapon_id)) item.magazine_id = weapon_magazine_ids.at(weapon_id);
                        item.min_range_nm = optional_number(ga, "min_range_nm", 0.0);
                        item.max_range_nm = optional_number(ga, "max_range_nm", 0.0);
                        item.surface_range_nm = optional_number(ga, "surface_range_nm", 0.0);
                        if (!std::isfinite(item.surface_range_nm) || item.surface_range_nm < 0.0 || item.surface_range_nm > item.max_range_nm)
                            throw std::runtime_error("invalid surface_range_nm for weapon " + std::to_string(weapon_id));
                        item.speed_kts = optional_number(ga, "speed_kts", 0.0);
                        item.damage_dp = optional_number(ga, "damage_dp", 0.0);
                        for (const auto& band : ga.value("damage_by_range", nlohmann::json::array())) {
                            const game_damage::GunDamageBand entry{band.at("to_nm").get<double>(), band.at("damage_dp").get<double>()};
                            if (!std::isfinite(entry.to_nm) || !std::isfinite(entry.damage_dp) || entry.damage_dp < 0.0 ||
                                entry.to_nm <= (item.gun_damage.empty() ? 0.0 : item.gun_damage.back().to_nm))
                                throw std::runtime_error("invalid damage_by_range for weapon " + std::to_string(weapon_id));
                            item.gun_damage.push_back(entry);
                        }
                        if (!item.gun_damage.empty()) item.damage_dp = item.gun_damage.front().damage_dp;
                        item.reload_sec = optional_number(ga, "reload_sec", 0.0);
                        item.rounds_per_salvo = optional_number(ga, "rounds_per_salvo", 0);
                        item.barrels = std::max(1, optional_number(ga, "barrels", 1));
                        item.penetrating = game_gunnery::read_penetrating(ga);
                        item.local_control = fire_control.value("local_control", false);
                        item.director_required = director_required;
                        item.launch_solution = launch_solution;
                        item.guidance = ga.contains("guidance") && ga.at("guidance").is_string()
                            ? ga.at("guidance").get<std::string>() : std::string{};
                        item.catalogue_attributes = ga;
                        item.radar_signature = radar_signature_from_string(
                            ga.value("radar_signature", std::string("very_small")));
                        if (ga.contains("flight_altitude_m") && !ga.at("flight_altitude_m").is_null()) {
                            const double altitude = optional_number(ga, "flight_altitude_m", 0.0);
                            if (!std::isfinite(altitude) || altitude < 0.0)
                                throw std::runtime_error("invalid flight_altitude_m for weapon " + std::to_string(weapon_id));
                            item.flight_altitude_m = altitude;
                        }
                        if (ga.contains("terminal_profile")) {
                            const auto& profile = ga.at("terminal_profile");
                            item.terminal_speed_kts = profile.at("speed_kts").get<double>();
                            if (profile.contains("altitude_m") && !profile.at("altitude_m").is_null())
                                item.terminal_altitude_m = profile.at("altitude_m").get<double>();
                            if (!std::isfinite(item.terminal_speed_kts) || item.terminal_speed_kts <= 0.0 ||
                                (item.terminal_altitude_m && (!std::isfinite(*item.terminal_altitude_m) ||
                                                              *item.terminal_altitude_m < 0.0)))
                                throw std::runtime_error("invalid terminal_profile for weapon " + std::to_string(weapon_id));
                        }
                        if (fire_control.contains("director_roles") &&
                            fire_control.at("director_roles").is_array()) {
                            for (const auto& role : fire_control.at("director_roles"))
                                if (role.is_string())
                                    item.director_roles.push_back(role.get<std::string>());
                        }
                        load_employment_data(item, ga, fire_control, weapons, has_launch_performance);
                        const bool anti_ship_role =
                            item.role == "anti_ship" || item.role == "dual_role";
                        item.supported_by_current_employment_model =
                            has_gr017_employment(item, has_launch_performance) ||
                            (item.category == WeaponInventoryCategory::Gun &&
                             surface_capable && item.max_range_nm > 0.0) ||
                            (item.category == WeaponInventoryCategory::Missile &&
                             surface_capable && anti_ship_role && has_launch_performance) ||
                            (item.category == WeaponInventoryCategory::Missile && // GR-052: against bases.
                             game_weapon_employment::lists(item.target_domains, "land") && has_launch_performance &&
                             !game_missile_guidance::has_modelled_seeker(game_missile_guidance::seeker_from_catalogue(ga, item.max_range_nm)));
                        item.bearing_only_launch = item.supported_by_current_employment_model &&
                            (item.category == WeaponInventoryCategory::Missile
                                ? game_missile_guidance::supports_bearing_only_launch(ga, item.max_range_nm)
                                : item.category == WeaponInventoryCategory::Torpedo &&
                                  fire_control.contains("bearing_only_launch") &&
                                  fire_control.at("bearing_only_launch").is_boolean() &&
                                  fire_control.at("bearing_only_launch").get<bool>());
                        if (item.supported_by_current_employment_model && item.wire_guided) item.path_points = game_weapon_path::WIRE_POINTS;
                        else if (item.supported_by_current_employment_model && item.category == WeaponInventoryCategory::Missile &&
                                 game_missile_guidance::has_modelled_seeker(game_missile_guidance::seeker_from_catalogue(ga, item.max_range_nm)))
                            item.path_points = static_cast<uint8_t>(std::min<double>(optional_number(ga, "waypoints", 0), MAX_WEAPON_POINTS));
                        if (ref.contains("firing_arc")) {
                            const double offset = item.category == WeaponInventoryCategory::Torpedo
                                ? (item.wire_guided ? game_firing_arcs::WIRE_OFFSET_DEG : item.payload.straight
                                    ? optional_number(ga, "gyro_angle_deg", game_straight_torpedo::GYRO_OFFSET_DEG) : game_firing_arcs::HOMING_OFFSET_DEG)
                                : optional_number(ga, "waypoints", 0) * game_firing_arcs::WAYPOINT_TURN_DEG;
                            const auto arcs = game_firing_arcs::parse(ref.at("firing_arc").get<std::string>(), item.mounts);
                            for (int i = 0; i < item.mounts; ++i)
                                item.arcs.push_back({game_firing_arcs::widened(arcs[static_cast<size_t>(i)], offset),
                                    quantity / item.mounts + (i < quantity % item.mounts ? 1 : 0), false, arcs[static_cast<size_t>(i)]});
                        }
                        if (item.payload.straight) { // GR-072.
                            const int tubes = ref.value("tubes", 0);
                            if (tubes < 1 || tubes > game_straight_torpedo::MAX_SPREAD || item.arcs.empty())
                                throw std::runtime_error(item.name + " needs a firing_arc and 1 to 6 tubes for each mount");
                            for (auto& mount : item.arcs) mount.tubes = tubes;
                        }
                        ent.weapon_inventory.push_back(std::move(item));
                    }

                    std::vector<std::string> director_roles;
                    if (fire_control.contains("director_roles") &&
                        fire_control.at("director_roles").is_array()) {
                        for (const auto& role : fire_control.at("director_roles"))
                            if (role.is_string()) director_roles.push_back(role.get<std::string>());
                    }
                    if (category == "countermeasure" && ga.value("countermeasure_type", std::string{}) == "chaff") {
                        ent.chaff_count += quantity;
                    } else if (category == "gun" && surface_capable && optional_number(ga, "max_range_nm", 0.0) > ent.gun_range_nm) {
                        std::snprintf(ent.gun_name, sizeof(ent.gun_name), "%s", wname.c_str());
                        ent.gun_catalogue_id = weapon_id;
                        ent.gun_range_nm = optional_number(ga, "max_range_nm", 0.0);
                        ent.gun_reload_sec = optional_number(ga, "reload_sec", 0.0);
                        ent.gun_rounds_per_salvo = optional_number(ga, "rounds_per_salvo", 0);
                        ent.gun_ammo = ent.gun_max_ammo = quantity;
                    } else if (category == "missile" &&
                               surface_capable &&
                               (ga.value("role", std::string{}) == "anti_ship" ||
                                ga.value("role", std::string{}) == "dual_role") &&
                               has_launch_performance && missile_slot < 2) {
                        const double weapon_range_nm = optional_number(ga, "max_range_nm", 0.0);
                        const double weapon_speed_kts = optional_number(ga, "speed_kts", 0.0);
                        if (!std::isfinite(weapon_range_nm) || weapon_range_nm <= 0.0 ||
                            !std::isfinite(weapon_speed_kts) || weapon_speed_kts <= 0.0) {
                            throw std::runtime_error("launchable surface weapon " +
                                std::to_string(weapon_id) + " (" + wname +
                                ") requires positive max_range_nm and speed_kts");
                        }
                        char* dst_name = missile_slot == 0 ? ent.weapon_name : ent.alt_weapon_name;
                        std::snprintf(dst_name, 32, "%s", wname.c_str());
                        (missile_slot == 0 ? ent.weapon_catalogue_id : ent.alt_weapon_catalogue_id) = weapon_id;
                        if (missile_slot == 0) {
                            ent.weapon_range_nm=weapon_range_nm; ent.weapon_speed_kts=weapon_speed_kts;
                            ent.weapon_damage_dp=static_cast<int>(std::lround(optional_number(ga, "damage_dp", 0.0))); ent.ammo=ent.max_ammo=quantity;
                            ent.weapon_director_required = director_required;
                            ent.weapon_launch_solution = launch_solution;
                            ent.weapon_director_roles = director_roles;
                            ent.weapon_target_domains.clear();
                            for (const auto& domain : domains)
                                if (domain.is_string()) ent.weapon_target_domains.push_back(domain.get<std::string>());
                            ent.weapon_seeker = game_missile_guidance::seeker_from_catalogue(ga, weapon_range_nm);
                        } else {
                            ent.alt_weapon_range_nm=weapon_range_nm; ent.alt_weapon_speed_kts=weapon_speed_kts;
                            ent.alt_weapon_damage_dp=static_cast<int>(std::lround(optional_number(ga, "damage_dp", 0.0))); ent.alt_ammo=ent.alt_max_ammo=quantity;
                            ent.alt_weapon_director_required = director_required;
                            ent.alt_weapon_launch_solution = launch_solution;
                            ent.alt_weapon_director_roles = director_roles;
                            ent.alt_weapon_target_domains.clear();
                            for (const auto& domain : domains)
                                if (domain.is_string()) ent.alt_weapon_target_domains.push_back(domain.get<std::string>());
                            ent.alt_weapon_seeker = game_missile_guidance::seeker_from_catalogue(ga, weapon_range_nm);
                        }
                        ++missile_slot;
                    } else if (category == "missile" && !wname.empty() &&
                               ent.inventory_only_weapons.size() + 3 < MAX_TRACK_WEAPONS) {
                        // Standard surface-to-air missiles (and other missile
                        // roles without an implemented engagement model) are
                        // still physically aboard. Do not silently drop them
                        // from the client inventory or map them onto anti-ship
                        // firing slots. weapon_type=3 means inventory-only.
                        WeaponState info{};
                        info.weapon_id = static_cast<uint8_t>(3 + ent.inventory_only_weapons.size());
                        info.weapon_type = 3;
                        info.ammo = static_cast<uint32_t>(std::max(quantity, 0));
                        info.max_ammo = static_cast<uint32_t>(std::max(quantity, 0));
                        info.ready = 0;
                        info.range_nm = static_cast<float>(optional_number(ga, "max_range_nm", 0.0));
                        std::snprintf(info.name, sizeof(info.name), "%s", wname.c_str());
                        ent.inventory_only_weapons.push_back(info);
                    }
                }
                // Audit explicit external-director requirements against the
                // actual sensor fit. Warn rather than aborting scenario load:
                // incomplete catalogue fits remain inspectable, while launch
                // authorization still refuses an incompatible weapon.
                for (const auto& ref : ship.value("weapons", nlohmann::json::array())) {
                    const int weapon_id = ref.at("weapon_id").get<int>();
                    const auto weapon_it = weapons.find(weapon_id);
                    if (weapon_it == weapons.end()) continue;
                    const auto weapon_ga = weapon_it->second.value(
                        "game_attributes", nlohmann::json::object());
                    const std::string weapon_category =
                        weapon_it->second.value("category", std::string{});
                    const auto fc = weapon_ga.value(
                        "fire_control", nlohmann::json::object());
                    const bool requires_director =
                        fc.contains("director_required") &&
                        fc.at("director_required").is_boolean() &&
                        fc.at("director_required").get<bool>();
                    if (!requires_director || weapon_category != "missile") continue;
                    std::vector<std::string> required_roles;
                    if (fc.contains("director_roles") && fc.at("director_roles").is_array())
                        for (const auto& role : fc.at("director_roles"))
                            if (role.is_string()) required_roles.push_back(role.get<std::string>());
                    if (!game_fire_control::has_fitted_compatible_director(
                            ent.radars, required_roles, 0.0)) {
                        const std::string weapon_name =
                            weapon_it->second.value("name", std::string("unknown weapon"));
                        std::fprintf(stderr,
                            "FIRE CONTROL FIT WARNING: ship %d (%s) carries %s but has no fitted director matching its required roles\n",
                            ship_id, ent.name, weapon_name.c_str());
                    }
                }
                const auto emcon = unit.value("emcon", nlohmann::json::object());
                const std::string radar = emcon.value("radar", std::string("passive"));
                const auto radar_overrides = emcon.value("radars", nlohmann::json::object());
                if (!radar_overrides.is_object())
                    throw std::runtime_error("emcon.radars must be an object keyed by physical sensor ID for unit " + name);
                const std::string sonar_mode = emcon.value("sonar", std::string("passive"));
                const double sonar_period = emcon.value("sonar_period_sec", 60.0);
                const double sonar_on = emcon.value("sonar_on_sec", 30.0);
                if (sonar_mode != "active" && sonar_mode != "passive" &&
                    sonar_mode != "intermittent")
                    throw std::runtime_error("invalid sonar EMCON mode for unit " + name + ": " + sonar_mode);
                if (!std::isfinite(sonar_period) || !std::isfinite(sonar_on) ||
                    sonar_period <= 0.0 || sonar_on <= 0.0 || sonar_on > sonar_period)
                    throw std::runtime_error("invalid intermittent sonar timing for unit " + name);
                const auto sonar_overrides = emcon.value("sonars", nlohmann::json::object());
                if (!sonar_overrides.is_object())
                    throw std::runtime_error("emcon.sonars must be an object keyed by physical sensor ID for unit " + name);
                auto parse_sonar_mode = [&](const std::string& mode) {
                    if (mode == "active") return EmconMode::Active;
                    if (mode == "passive") return EmconMode::Passive;
                    if (mode == "intermittent") return EmconMode::Intermittent;
                    throw std::runtime_error("invalid sonar EMCON mode for unit " + name + ": " + mode);
                };
                std::set<std::string> matched_sonar_overrides;
                for (auto& sonar : ent.sonars) {
                    const std::string sensor_key = std::to_string(sonar.sensor_id);
                    const std::string selected_mode = sonar_overrides.value(
                        sensor_key, sonar_mode);
                    if (sonar_overrides.contains(sensor_key))
                        matched_sonar_overrides.insert(sensor_key);
                    const EmconMode sonar_operating_mode = parse_sonar_mode(selected_mode);
                    sonar.operating_mode = sonar_operating_mode;
                    sonar.mode_overridden = sonar_overrides.contains(sensor_key);
                    sonar.emcon_period_sec = sonar_period;
                    sonar.emcon_duration_sec = sonar_on;
                    sonar.emcon_elapsed_sec = 0.0;
                    sonar.active_emitting = sonar.active_capable &&
                        (sonar_operating_mode == EmconMode::Active ||
                         (sonar_operating_mode == EmconMode::Intermittent &&
                          sonar_on == sonar_period));
                }
                if (matched_sonar_overrides.size() != sonar_overrides.size())
                    throw std::runtime_error("emcon.sonars references an unknown physical sonar ID for unit " + name);
                ent.emcon_period_sec=emcon.value("radar_period_sec", 60.0);
                ent.emcon_duration_sec=emcon.value("radar_on_sec", 30.0);
                if (!std::isfinite(ent.emcon_period_sec) || !std::isfinite(ent.emcon_duration_sec) ||
                    ent.emcon_period_sec <= 0.0 || ent.emcon_duration_sec <= 0.0 ||
                    ent.emcon_duration_sec > ent.emcon_period_sec)
                    throw std::runtime_error("invalid intermittent radar timing for unit "+name);
                auto parse_radar_mode = [&](const std::string& mode) {
                    if (mode == "active" || mode == "continuous") return EmconMode::Active;
                    if (mode == "passive" || mode == "off" || mode == "silent") return EmconMode::Passive;
                    if (mode == "intermittent") return EmconMode::Intermittent;
                    throw std::runtime_error("invalid radar EMCON mode for unit " + name + ": " + mode);
                };
                ent.emcon_mode = parse_radar_mode(radar);
                ent.radar_active = ent.emcon_mode == EmconMode::Active ||
                    (ent.emcon_mode == EmconMode::Intermittent &&
                     ent.emcon_duration_sec == ent.emcon_period_sec);
                std::set<std::string> matched_radar_overrides;
                for (auto& fitted_radar : ent.radars) {
                    const std::string sensor_key = std::to_string(fitted_radar.sensor_id);
                    fitted_radar.operating_mode = ent.emcon_mode;
                    fitted_radar.mode_overridden = radar_overrides.contains(sensor_key);
                    if (fitted_radar.mode_overridden) {
                        matched_radar_overrides.insert(sensor_key);
                        fitted_radar.operating_mode = parse_radar_mode(
                            radar_overrides.at(sensor_key).get<std::string>());
                    }
                    fitted_radar.emcon_period_sec = ent.emcon_period_sec;
                    fitted_radar.emcon_duration_sec = ent.emcon_duration_sec;
                    fitted_radar.emcon_elapsed_sec = 0.0;
                    fitted_radar.active_emitting = fitted_radar.mode_overridden
                        ? (fitted_radar.operating_mode == EmconMode::Active ||
                           (fitted_radar.operating_mode == EmconMode::Intermittent &&
                            fitted_radar.emcon_duration_sec == fitted_radar.emcon_period_sec))
                        : ent.radar_active;
                }
                if (matched_radar_overrides.size() != radar_overrides.size())
                    throw std::runtime_error("emcon.radars references an unknown physical radar ID for unit " + name);
                if (!std::isfinite(ent.x_nm)||!std::isfinite(ent.y_nm)||!std::isfinite(ent.heading_deg)||!std::isfinite(ent.speed_kts)||ent.heading_deg<0.0||ent.heading_deg>=360.0||ent.speed_kts<0.0) throw std::runtime_error("scenario unit has invalid position or navigation state: "+name);
                ent.doctrine_own = 0;
                for (const char* key : {"doctrine", "rules_of_engagement"}) // The first is the older name.
                    if (unit.contains(key)) ent.doctrine_own |= game_doctrine::read(unit.at(key), ent.doctrine);
                if (unit.contains("route")) {
                    if (!unit.at("route").is_array() || unit.at("route").size() > MAX_ROUTE_POINTS)
                        throw std::runtime_error("route must be a list of at most " + std::to_string(MAX_ROUTE_POINTS) + " points for unit " + name);
                    for (const auto& point : unit.at("route")) {
                        const double x = point.at("x_nm").get<double>(), y = point.at("y_nm").get<double>();
                        if (!std::isfinite(x) || !std::isfinite(y) || std::hypot(x, y) > game_strategy::MAX_COORDINATE_NM)
                            throw std::runtime_error("route point out of range for unit " + name);
                        ent.route.push_back({x, y, game_route::read(point)});
                    }
                    if (unit.value("route_repeat", false)) {
                        if (!game_route::can_repeat(ent.route)) throw std::runtime_error("route is too small to repeat for unit " + name);
                        ent.route_loop = true;
                    }
                }
                if (unit.contains("mission")) {
                    const std::string wanted = unit.at("mission").is_string() ? unit.at("mission").get<std::string>() : std::string{};
                    for (const auto& mission : missions[ent.side]) if (wanted == mission.name) ent.mission = mission.id;
                    if (!ent.mission) throw std::runtime_error("unknown mission '" + wanted + "' for unit " + name);
                }
                // "emcon" says how the unit starts. Where that is what it is told anyway,
                // it goes on following its mission and side; otherwise it is its own.
                ent.radar_followed = ent.emcon_mode;
                ent.sonar_followed = parse_sonar_mode(sonar_mode);
                for (const auto& [field, given, mode] : {std::tuple{DoctrineField::Radar, emcon.contains("radar"), ent.radar_followed},
                                                         std::tuple{DoctrineField::Sonar, emcon.contains("sonar"), ent.sonar_followed}}) {
                    const auto value = static_cast<uint8_t>(mode);
                    if (!given || (ent.doctrine_own & doctrine_bit(field)) ||
                        value == game_doctrine::inherited(field, orders_for(ent.side, ent.mission), side_doctrine[ent.side])) continue;
                    ent.doctrine[field] = value;
                    ent.doctrine_own |= doctrine_bit(field);
                }
                follow_orders(ent);
                if (ship.contains("control_link")) {
                    const auto& link = ship.at("control_link");
                    ent.unmanned.fitted = true;
                    ent.unmanned.range_nm = link.value("line_of_sight_nm", 0.0);
                    ent.unmanned.satellite = link.value("satellite", false);
                    ent.unmanned.shore = link.value("shore_station", false);
                    ent.unmanned.acoustic_nm = link.value("acoustic_modem_nm", 0.0);
                    if (ent.unmanned.acoustic_nm > 0.0 && !ent.is_submarine)
                        throw std::runtime_error(std::string(ent.name) + ": only an underwater vehicle has an acoustic modem");
                    if (ent.unmanned.shore ? !ent.unmanned.satellite : !(ent.unmanned.range_nm > 0.0) && !ent.unmanned.satellite)
                        throw std::runtime_error(std::string(ent.name) + ": its control link is incomplete");
                    ent.unmanned.controller_id = unit.value("controller_id", 0u);
                } else if (unit.contains("controller_id"))
                    throw std::runtime_error(std::string(ent.name) + ": only an unmanned vehicle has a controller_id");
                if (const auto jammer = unit.find("link_jammer"); jammer != unit.end()) {
                    ent.link_jammer.fitted = true;
                    ent.link_jammer.on = jammer->value("on", false);
                    ent.link_jammer.reach_ratio = jammer->at("reach_ratio").get<double>();
                    ent.link_jammer.navigation_nm = jammer->value("navigation_nm", 0.0);
                    if (!(ent.link_jammer.reach_ratio > 0.0 && ent.link_jammer.reach_ratio <= game_unmanned::MAX_REACH_RATIO) ||
                        !std::isfinite(ent.link_jammer.navigation_nm) || ent.link_jammer.navigation_nm < 0.0)
                        throw std::runtime_error(std::string(ent.name) + ": invalid link_jammer");
                }
                if (unit.contains("follow")) { // GR-045.
                    const auto& follow = unit.at("follow");
                    ent.following = follow.at("units").get<std::vector<uint32_t>>();
                    ent.follow_nm = follow.value("distance_nm", 2.0);
                    if (ent.following.empty() || ent.following.size() > MAX_FOLLOWED || !(ent.follow_nm >= game_follow::MIN_NM && ent.follow_nm <= game_follow::MAX_NM))
                        throw std::runtime_error(std::string(ent.name) + ": follow needs 1 to 4 units and a distance of 0.5 to 50 nm");
                    if (!ent.route.empty()) throw std::runtime_error(std::string(ent.name) + ": has both a route and somebody to follow");
                }
                if (ent.flight.fitted()) { ent.load = load_of(ent); as_loaded[ent.id] = ent; }
                if (starts_aboard) {
                    if (!ent.route.empty() || !ent.following.empty()) throw std::runtime_error(std::string(ent.name) + ": an aircraft on deck cannot have a route yet");
                    Stowed stowed{ent, ent.flight.home_id, {}};
                    const std::string state = unit.value("aircraft_status", std::string("parked"));
                    if (state != "parked" && state != "armed" && state != "ready") throw std::runtime_error("aircraft_status must be parked, armed or ready: " + name);
                    stowed.work.armed = state != "parked";
                    if (state == "ready") { stowed.work.prepare = true; stowed.work.alert_done_sec = 0.0; stowed.work.advance(0.0, ent.flight.spec); }
                    aboard.push_back(std::move(stowed));
                    continue;
                }
                if (unit.contains("aircraft_status")) throw std::runtime_error("aircraft_status is only for an aircraft on deck: " + name);
                entities.push_back(ent);
                log_event("SCENARIO: [%s] %s at (%.2f, %.2f) HDG %.1f SPD %.1f kts",side_str(ent.side),ent.name,ent.x_nm,ent.y_nm,ent.heading_deg,ent.speed_kts);
            }
            if (!reserved_ids.empty()) next_id = std::max(next_id, *reserved_ids.rbegin() + 1);
            for (const Entity& e : entities) for (const uint32_t id : e.following) {
                const Entity* other = find_by_id(id);
                if (!other || other->side != e.side || other->id == e.id || follows(*other, e.id))
                    throw std::runtime_error(std::string(e.name) + ": cannot follow unit " + std::to_string(id) + "; it must be another of its side that does not follow it");
            }
            assign_controllers();
            settle_aircraft();
            chart_bases();
            log_event("ENVIRONMENT: scenario-wide game rain=%s | sea state=%d %s visibility=%.0f%% radar duct=%s | terrain screens=%zu",
                      game_sensor_environment.rain.c_str(),
                      sea_state, sighting.is_night(0, map_center_lat, map_center_lon) ? "night" : "day",
                      sighting.visibility(sighting.is_night(0, map_center_lat, map_center_lon), game_sensor_environment.rain, 0),
                      game_sensor_environment.duct == game_radar_altitude::RadarDuct::Surface ? "surface"
                          : game_sensor_environment.duct == game_radar_altitude::RadarDuct::Evaporative
                              ? "evaporative" : "none",
                      game_sensor_environment.terrain_screens.size());
            log_event("JSON: loaded scenario '%s' with %zu unit(s) and %zu aircraft on deck",scenario_name.c_str(),entities.size(),aboard.size()); return true;
        } catch (const std::exception& error) { load_error=error.what(); entities.clear(); aboard.clear(); return false; }
    }

    bool try_deploy_chaff(Entity& ship, bool respect_reserve, bool auto_triggered) {
        if (respect_reserve && ship.chaff_count <= static_cast<int>(ship.doctrine[DoctrineField::ChaffReserve])) {
            return false;
        }
        if (ship.chaff_count > 0 && ship.chaff_timer_sec <= 0.0) {
            ship.chaff_count--;
            for (auto& store : ship.countermeasure_inventory) if (store.countermeasure_type == "chaff" && store.quantity > 0) { --store.quantity; ship.record_magazine_expenditure(store.magazine_id, 1); break; }
            ship.chaff_timer_sec = 25.0;
            log_event("COUNTERMEASURES%s: [%s] %s deployed CHAFF SALVO (%d remaining)",
                      auto_triggered ? " [AUTO]" : "",
                      side_str(ship.side), ship.name, ship.chaff_count);
            return true;
        }
        return false;
    }

    // ---- GR-017: SAMs, torpedoes and anti-submarine weapons ----

    // GR-019: every unit starts with the stores in its catalogue record. Refuse a
    // scenario that asks for others, rather than silently starting without them.
    static void require_default_loadout(const nlohmann::json& unit) {
        const std::string name = unit.value("name", std::string("unnamed"));
        for (const char* key : {"weapons", "magazines", "stores", "ammo", "countermeasures"})
            if (unit.contains(key))
                throw std::runtime_error("scenario unit '" + name + "' sets '" + key +
                    "'; units start with the default loadout from the database");
    }

    // Harpoon V 2.5.2: sensors and weapons of an unmanned vehicle are chosen before launch.
    static nlohmann::json with_loadout(nlohmann::json record, const nlohmann::json& unit) {
        if (!unit.contains("loadout") || unit.at("loadout") == "default") return record;
        const auto& wanted = unit.at("loadout");
        for (const auto& loadout : record.value("loadouts", nlohmann::json::array()))
            if (wanted.is_string() && loadout.at("id") == wanted) {
                for (const char* key : {"sensors", "weapons"}) if (loadout.contains(key)) record[key] = loadout.at(key);
                return record;
            }
        throw std::runtime_error("scenario unit '" + unit.value("name", std::string("unnamed")) +
            "' has an unsupported loadout; its database record has no such one");
    }

    static void load_employment_data(WeaponInventoryItem& item, const nlohmann::json& ga,
            const nlohmann::json& fire_control, const std::map<int, nlohmann::json>& weapons, bool) {
        namespace rules = game_weapon_employment;
        const auto number = [](const nlohmann::json& object, const char* key, double fallback) {
            const auto it = object.find(key);
            if (it == object.end() || it->is_null()) return fallback;
            const double value = it->get<double>();
            if (!std::isfinite(value) || value <= 0.0)
                throw std::runtime_error(std::string("invalid weapon field: ") + key);
            return value;
        };
        const auto listed = [&](const char* key, const char* value) {
            const auto it = fire_control.find(key);
            return it != fire_control.end() && it->is_array() &&
                std::find(it->begin(), it->end(), value) != it->end();
        };
        item.surface_to_air = item.category == WeaponInventoryCategory::Missile &&
            (item.role == "surface_to_air" || item.role == "air_to_air") && rules::lists(item.target_domains, "air");
        const bool torpedo = item.category == WeaponInventoryCategory::Torpedo;
        item.hit_probability = number(ga, "hit_probability",
            torpedo ? rules::TORPEDO_HIT_PROBABILITY : rules::SAM_HIT_PROBABILITY);
        if (item.hit_probability > 1.0) throw std::runtime_error("invalid weapon field: hit_probability");
        item.acoustic_seeker_range_nm = number(ga, "acoustic_seeker_range_nm", rules::TORPEDO_SEEKER_RANGE_NM);
        item.payload.caliber_mm = number(ga, "caliber_mm", 0.0);
        item.payload.penetration_cm = ga.contains("armor_penetration_cm") ? number(ga, "armor_penetration_cm", 0.0)
            : game_armor::missile_cm(number(ga, "damage_dp", 0.0), item.surface_to_air);
        item.payload.contact_fuze = ga.value("contact_fuze", false);
        item.payload.infrared = listed("terminal_seeker", "infrared");
        item.payload.wake_homing = listed("terminal_seeker", "wake");
        item.payload.guidance_generation = ga.value("guidance_generation", 3);
        item.payload.submarine_damage_dp = number(ga, "submarine_damage_dp", 0.0);
        item.wire_guided = listed("post_launch_support", "wire_guidance");
        item.payload.straight = torpedo && listed("terminal_seeker", "none");
        if (torpedo) item.payload.wake = game_torpedo_wake::parse(ga.value("wake", std::string("none")));
        if (const auto profile = ga.find("range_speed_profile"); torpedo && profile != ga.end() && !profile->is_null()) {
            // GR-040: two or three paired settings, and the record's own figures are the slowest.
            if (!profile->is_array() || profile->size() < 2 || profile->size() > 3) throw std::runtime_error("range_speed_profile needs two or three settings");
            std::vector<TorpedoSetting> settings;
            for (const auto& entry : *profile) {
                const std::string noise = entry.value("noise", std::string("noisy"));
                if (noise != "noisy" && noise != "quiet" && noise != "very_quiet") throw std::runtime_error("range_speed_profile: unknown noise " + noise);
                settings.push_back({number(entry, "speed_kts", 0.0), number(entry, "range_nm", 0.0), noise == "noisy" ? 3 : noise == "quiet" ? 0 : -3});
            }
            std::sort(settings.begin(), settings.end(), [](const auto& a, const auto& b) { return a.kts < b.kts; });
            for (size_t i = 0; i < settings.size(); ++i)
                if (settings[i].kts <= 0.0 || settings[i].range_nm <= 0.0 ||
                    (i && (settings[i].kts <= settings[i - 1].kts || settings[i].range_nm >= settings[i - 1].range_nm)))
                    throw std::runtime_error("range_speed_profile: a faster setting must run less far: " + item.name);
            if (settings.front().kts != item.speed_kts || settings.front().range_nm != item.max_range_nm)
                throw std::runtime_error("range_speed_profile does not match speed_kts and max_range_nm: " + item.name);
            item.payload.slow = settings.front(); item.payload.fast = settings.back();
            if (settings.size() == 3) item.payload.medium = settings[1];
        }
        item.wake_homing_only = listed("terminal_seeker", "wake") &&
            !listed("terminal_seeker", "active_acoustic") && !listed("terminal_seeker", "passive_acoustic");
        item.rail_launched = ga.value("rail_launched", false);
        item.own_radar = listed("terminal_seeker", "active_radar");
        item.max_target_altitude_m = number(ga, "target_altitude_max_m", 0.0);
        item.max_target_depth_m = number(ga, "target_depth_max_m", 0.0);
        item.sea_skimmer_capable = ga.contains("sea_skimmer_capable") &&
            ga.at("sea_skimmer_capable").is_boolean() && ga.at("sea_skimmer_capable").get<bool>();
        item.sea_skimmer_partial = ga.value("sea_skimmer_partial", false);
        const auto payload = ga.find("payload");
        if (payload == ga.end() || payload->is_null()) return;
        const int payload_id = payload->at("weapon_id").get<int>();
        const auto record = weapons.find(payload_id);
        if (record == weapons.end() || record->second.value("category", std::string{}) != "torpedo")
            throw std::runtime_error("weapon payload " + std::to_string(payload_id) + " is not a catalogued torpedo");
        const auto attributes = record->second.value("game_attributes", nlohmann::json::object());
        item.payload.payload_name = record->second.value("name", std::string("Torpedo"));
        item.payload.payload_speed_kts = number(attributes, "speed_kts", 0.0);
        item.payload.payload_damage_dp = number(attributes, "damage_dp", 0.0);
        item.payload.payload_caliber_mm = number(attributes, "caliber_mm", 0.0);
        item.payload.payload_contact_fuze = attributes.value("contact_fuze", false);
        item.payload.payload_submarine_damage_dp = number(attributes, "submarine_damage_dp", 0.0);
        item.payload.payload_seeker_range_nm =
            number(attributes, "acoustic_seeker_range_nm", rules::TORPEDO_SEEKER_RANGE_NM);
        item.payload.payload_guidance_generation = attributes.value("guidance_generation", 3);
        item.payload.payload_hit_probability =
            std::min(1.0, number(attributes, "hit_probability", rules::TORPEDO_HIT_PROBABILITY));
        item.payload.payload_max_target_depth_m = number(attributes, "target_depth_max_m", 0.0);
        for (const auto& domain : attributes.value("target_domains", nlohmann::json::array()))
            if (domain.is_string()) item.payload.payload_target_domains.push_back(domain.get<std::string>());
        item.payload.payload_run_nm = number(*payload, "run_nm", 0.0);
        // GR-040: a released torpedo is close to its target. It uses the fastest setting that covers its run.
        for (const auto& setting : attributes.value("range_speed_profile", nlohmann::json::array()))
            if (number(setting, "range_nm", 0.0) >= item.payload.payload_run_nm)
                item.payload.payload_speed_kts = std::max(item.payload.payload_speed_kts, number(setting, "speed_kts", 0.0));
        item.carrier_altitude_m = number(*payload, "carrier_altitude_m", 0.0);
        item.has_payload = item.payload.payload_speed_kts > 0.0 && item.payload.payload_damage_dp > 0.0 &&
            item.payload.payload_run_nm > 0.0 && item.carrier_altitude_m > 0.0;
    }

    static bool has_gr017_employment(const WeaponInventoryItem& item, bool has_launch_performance) {
        if (item.max_range_nm <= 0.0 || item.speed_kts <= 0.0) return false;
        if (item.category == WeaponInventoryCategory::Torpedo) return has_launch_performance;
        if (item.category != WeaponInventoryCategory::Missile) return false;
        const bool subsurface = game_weapon_employment::lists(item.target_domains, "subsurface");
        return (item.surface_to_air && has_launch_performance) || (subsurface && item.has_payload) ||
            (subsurface && item.role == "asw" && has_launch_performance);
    }

    static const char* domain_name(OperatingDomain domain) {
        switch (domain) {
            case OperatingDomain::Air: return "air";
            case OperatingDomain::Surface: return "surface";
            case OperatingDomain::Periscope:
            case OperatingDomain::Submerged: return "subsurface";
        }
        return "unknown";
    }

    // What a weapon must be rated for to reach this unit.
    static const char* target_domain(const Entity& e) { return e.land_base ? "land" : domain_name(e.vertical.domain); }

    // Weapons handled here rather than by the anti-ship launch path. A
    // dual-role carrier is one only when it is fired at a submarine.
    static std::optional<Munition> gr017_munition(const WeaponInventoryItem& weapon, const Entity& target) {
        if (weapon.category == WeaponInventoryCategory::Torpedo) return Munition::Torpedo;
        if (weapon.category != WeaponInventoryCategory::Missile) return std::nullopt;
        if (weapon.surface_to_air) return Munition::Sam;
        if (weapon.role == "asw" || std::string(domain_name(target.vertical.domain)) == "subsurface")
            return weapon.has_payload ? Munition::AswCarrier : Munition::AswRocket;
        return std::nullopt;
    }

    int weapons_in_flight(Side side, uint32_t target_id) const {
        return static_cast<int>(std::count_if(entities.begin(), entities.end(), [&](const Entity& e) {
            return e.alive && e.is_missile && e.side == side && e.munition.intended_target_id == target_id;
        }));
    }

    // Can one more target be guided? Counts distinct targets this ship already
    // supports with the same director roles.
    bool has_free_engagement_channel(const Entity& ship, const std::vector<std::string>& roles,
                                     uint32_t target_id, double range_nm) const {
        int channels = 0;
        const auto relative = relative_bearing(ship, target_id);
        for (const auto& radar : ship.radars)
            if (game_fire_control::director_roles_match(radar, roles, range_nm, relative) &&
                game_sensor_availability::radar_transmitting(ship, radar))
                channels += radar.engagement_channels;
        std::set<uint32_t> engaged;
        for (const auto& e : entities)
            if (e.alive && e.is_missile && e.missile_launcher_id == ship.id &&
                !e.munition.director_roles.empty() && e.munition.director_roles == roles)
                engaged.insert(e.munition.intended_target_id);
        return engaged.count(target_id) || static_cast<int>(engaged.size()) < channels;
    }

    // Empty when the weapon may be released. Automatic doctrine asks first so
    // it does not log a rejection on every tick.
    // GR-036: where the side believes the target to be, relative to the bow.
    std::optional<double> relative_bearing(const Entity& ship, uint32_t target_id) const {
        const SideContact* contact = contact_for(ship.side, target_id);
        if (contact && contact->fcs_quality >= FireControlQuality::Positional)
            return heading_to(ship, contact->estimated_x_nm, contact->estimated_y_nm) - ship.heading_deg;
        if (const auto bearing = platform_bearing(ship, target_id)) return bearing->degrees - ship.heading_deg;
        return std::nullopt;
    }
    bool bears(const Entity& ship, const WeaponInventoryItem& weapon, uint32_t target_id) const {
        return arc_refusal(ship, weapon, target_id).empty();
    }
    std::string arc_refusal(const Entity& ship, const WeaponInventoryItem& weapon, uint32_t target_id) const {
        const auto relative = weapon.arcs.empty() ? std::nullopt : relative_bearing(ship, target_id);
        if (!relative) return {};
        const auto arc = weapon.arc_now(weapon.category == WeaponInventoryCategory::Gun ? std::max(1, weapon.rounds_per_salvo) : 1);
        if (game_firing_arcs::covers(arc, *relative)) return {};
        return arc ? "cannot bear on the target: " + game_firing_arcs::turn_text(game_firing_arcs::turn_to_bear(arc, *relative))
            : std::string("has no mount with enough ammunition left");
    }

    // GR-047: works out the way to the target over the points of a path, from what the
    // side knows. Returns why it cannot be done.
    std::string plan_path(const Entity& ship, const WeaponInventoryItem& weapon, const SideContact* contact, const WeaponPath& path,
                          double speed_kts, double range_nm, MissileLaunchSolution& solution) const {
        if (weapon.path_points == 0) return "cannot follow a plotted path";
        if (!contact || !is_positional(contact->kind) || solution.bearing_only) return "needs a positional track for a plotted path";
        std::vector<std::pair<double, double>> points;
        double x = ship.x_nm, y = ship.y_nm, before = 0.0;
        for (size_t i = 0; i < path.count; ++i) {
            before += std::hypot(path.x_nm[i] - x, path.y_nm[i] - y);
            points.emplace_back(x = path.x_nm[i], y = path.y_nm[i]);
        }
        std::tie(solution.aim_x_nm, solution.aim_y_nm) = game_missile_guidance::predicted_aim_point(x, y, contact->estimated_x_nm,
            contact->estimated_y_nm, contact->motion_known, contact->estimated_heading_deg, contact->estimated_speed_kts, speed_kts, before);
        const bool torpedo = weapon.category == WeaponInventoryCategory::Torpedo;
        if (auto why = game_weapon_path::problem(path, game_weapon_path::measure(path, ship.x_nm, ship.y_nm, solution.aim_x_nm, solution.aim_y_nm),
                weapon.path_points, range_nm, torpedo ? 0.0 : game_weapon_path::SHARPEST_TURN_DEG); !why.empty()) return why;
        // It leaves along the first leg. A missile may use turns it has left over for that.
        const double first_x = points.empty() ? solution.aim_x_nm : points.front().first, first_y = points.empty() ? solution.aim_y_nm : points.front().second;
        solution.bearing_deg = std::fmod(std::atan2(first_x - ship.x_nm, first_y - ship.y_nm) / game_esm::rad + 360.0, 360.0);
        if (!weapon.arcs.empty()) {
            game_firing_arcs::Sectors arc = 0;
            for (const auto& mount : weapon.arcs)
                if (!mount.wrecked && mount.rounds > 0)
                    arc |= torpedo ? mount.arc : game_firing_arcs::widened(mount.launcher, (weapon.path_points - path.count) * game_firing_arcs::WAYPOINT_TURN_DEG);
            const double relative = std::fmod(solution.bearing_deg - ship.heading_deg + 720.0, 360.0);
            if (!game_firing_arcs::covers(arc, relative))
                return arc ? "cannot leave towards its first waypoint: " + game_firing_arcs::turn_text(game_firing_arcs::turn_to_bear(arc, relative))
                    : std::string("has no mount with enough ammunition left");
        }
        take_path(solution, path, std::move(points));
        return {};
    }
    static void take_path(MissileLaunchSolution& solution, const WeaponPath& path, std::vector<std::pair<double, double>> points) {
        solution.path = std::move(points);
        solution.aim_reached = false;
        solution.seeker_ordered = path.seeker_at != SEEKER_AUTOMATIC;
        solution.seeker_nm = path.seeker_at == SEEKER_AT_DISTANCE ? path.seeker_nm : 0.0;
        solution.seeker_point = path.seeker_at == SEEKER_AT_DISTANCE ? 0 : path.seeker_at;
    }
    static std::string by_way_of(const MissileLaunchSolution& solution) {
        return solution.path.empty() ? std::string() : ", by way of " + std::to_string(solution.path.size()) + (solution.path.size() == 1 ? " waypoint" : " waypoints");
    }

    std::string gr017_refusal(const Entity& ship, const Entity& target,
                              const WeaponInventoryItem& weapon, Munition kind, bool bearing_only, bool plotted = false) const {
        namespace rules = game_weapon_employment;
        if (ship.crash_diving) return "cannot fire during a crash dive";
        if (ship.weapons_out() || weapon.mounts_left <= 0) return "is out of action";
        if (ship.throws_off_missile(sim_time)) return "cannot be aimed while evading a missile";
        if (weapon.quantity <= 0) return "is out of ammunition";
        if (!weapon.supported_by_current_employment_model) return "has no usable performance data";
        if (kind != Munition::Torpedo && (ship.vertical.domain == OperatingDomain::Periscope ||
                                          ship.vertical.domain == OperatingDomain::Submerged))
            return "cannot be launched while submerged";
        if (const char* low = low_launch_refusal(ship, weapon)) return low;
        if (kind == Munition::Torpedo && ship.vertical.domain == OperatingDomain::Air &&
            ship.vertical.altitude_m.value_or(0.0) > rules::TORPEDO_DROP_ALTITUDE_M)
            return "can only be dropped at 150 m or lower";
        const SideContact* contact = contact_for(ship.side, target.id);
        if (!contact) return "has no contact to engage";
        if (bearing_only) {
            // Use only what the side knows: anything else would reveal it.
            if (contact->classified && contact->contact_type != "emitter" &&
                !rules::lists(weapon.target_domains, game_auto_classification::domain_of(contact->contact_type).c_str()))
                return "is not rated for a contact classified " + contact->contact_type;
            return arc_refusal(ship, weapon, target.id);
        }
        if (!rules::lists(weapon.target_domains, target_domain(target)))
            return std::string("is not rated for ") + target_domain(target) + " targets";
        if (contact->fcs_quality < FireControlQuality::Positional) return "needs a positional track";
        const double range = contact_range_nm(ship.side, ship, target);
        if (range > (kind != Munition::Sam ? weapon.max_range_nm : target.vertical.domain == OperatingDomain::Air
                ? air_launch_limit_nm(ship, weapon, *contact) : weapon.surface_reach_nm()) + 0.01) return "is out of range";
        if (kind != Munition::Torpedo && range + 0.01 < weapon.min_range_nm) return "is inside minimum range";
        if (kind == Munition::Sam) {
            if (ship.sam_cooldown_sec > 0.0) return "launcher is reloading";
            // Refuse on height only when this side has measured it.
            if (weapon.max_target_altitude_m > 0.0 && contact->height_time_sec >= 0.0 &&
                sim_time - contact->height_time_sec <= CONTACT_HEIGHT_VALID_SEC &&
                contact->height_m > weapon.max_target_altitude_m) return "cannot reach that altitude";
            // Harpoon V 5.2.4: a firing ship needs its own three-dimensional or
            // height-finding radar for long-range shots.
            if (range > game_radar_altitude::SAM_WITHOUT_HEIGHT_RADAR_NM &&
                !has_working_height_radar(ship))
                return "needs a radiating height-finding radar beyond 15 nm";
            if (weapon.director_required) {
                if (!game_fire_control::has_compatible_director(ship, weapon.director_roles, range, relative_bearing(ship, target.id)))
                    return game_fire_control::has_compatible_director(ship, weapon.director_roles, range)
                        ? "needs the target inside the arc of its fire-control radar" : "requires a radiating fire-control director that covers the target";
                // The radar looks where the contact should be. A rough passive position can be far off, and
                // then it finds nothing to guide on: the missile would be lost as it leaves.
                if (!game_fire_control::has_compatible_director(ship, weapon.director_roles, distance(ship, target),
                        heading_to(ship, target.x_nm, target.y_nm) - ship.heading_deg))
                    return "cannot find the target with its fire-control radar";
                if (!has_free_engagement_channel(ship, weapon.director_roles, target.id, range))
                    return "has no free guidance channel";
            }
        }
        if (plotted || weapon.payload.straight) return {}; // It leaves along its path or to the meeting point, which is looked at separately.
        return arc_refusal(ship, weapon, target.id);
    }

    static bool has_working_height_radar(const Entity& ship) {
        return !ship.radar_damaged && std::any_of(ship.radars.begin(), ship.radars.end(),
            [&](const RadarSensorRuntime& radar) {
                return radar.height_finding &&
                    game_sensor_availability::radar_transmitting(ship, radar);
            });
    }

    // Harpoon V 5.3: a director transmits, and can be intercepted, only while
    // it controls a weapon.
    static constexpr double DIRECTOR_EMISSION_HOLD_SEC = 20.0;
    void mark_director_guiding(Entity& ship, const std::vector<std::string>& roles, double range_nm) {
        for (auto& radar : ship.radars)
            if (game_fire_control::director_roles_match(radar, roles, range_nm) &&
                game_sensor_availability::radar_transmitting(ship, radar)) {
                radar.guiding_until_sec = sim_time + DIRECTOR_EMISSION_HOLD_SEC;
                return;
            }
    }

    bool launch_gr017_weapon(Entity& ship, Entity& target, WeaponInventoryItem& weapon,
                             Munition kind, bool auto_triggered, TorpedoSpeed speed_order = TorpedoSpeed::Automatic,
                             const WeaponPath& path = {}) {
        namespace rules = game_weapon_employment;
        const SideContact* contact = contact_for(ship.side, target.id);
        const bool bearing_only = kind == Munition::Torpedo && weapon.bearing_only_launch && contact &&
            contact->fcs_quality == FireControlQuality::BearingOnly;
        const bool plotted = game_weapon_path::given(path);
        std::string refusal = gr017_refusal(ship, target, weapon, kind, bearing_only, plotted);
        if (refusal.empty() && kind == Munition::Torpedo && ship.steers_evasively())
            refusal = "cannot be aimed while steering evasively";
        MissileLaunchSolution solution{};
        solution.origin_x_nm = ship.x_nm; solution.origin_y_nm = ship.y_nm;
        solution.launched_sec = sim_time;
        if (refusal.empty() && bearing_only) {
            if (const auto bearing = platform_bearing(ship, target.id)) {
                solution.bearing_only = true;
                solution.bearing_deg = bearing->degrees;
                solution.bearing_sigma_deg = bearing->sigma_deg;
            } else refusal = "needs a current line of bearing from this platform";
        }
        // GR-040: slow reaches farther, and is safer when the range is not known.
        TorpedoSetting setting = weapon.payload.slow.kts > 0.0 ? weapon.payload.slow : TorpedoSetting{weapon.speed_kts, weapon.max_range_nm};
        if (refusal.empty() && kind == Munition::Torpedo && weapon.payload.fast.kts > 0.0 && speed_order != TorpedoSpeed::Slow) {
            const auto& fast = weapon.payload.fast;
            const auto& medium = weapon.payload.medium;
            const TorpedoSetting ordered = speed_order == TorpedoSpeed::Fast ? fast : speed_order == TorpedoSpeed::Medium && medium.kts > 0.0 ? medium : TorpedoSetting{};
            if (bearing_only) setting = ordered.kts > 0.0 ? ordered : medium.kts > 0.0 ? medium : weapon.payload.slow;
            else if (ordered.kts > 0.0) {
                if (contact_range_nm(ship.side, ship, target) > ordered.range_nm + 0.01)
                    refusal = ordered == fast ? "is out of range at its fast setting" : "is out of range at its medium setting";
                else setting = ordered;
            } else for (const auto& option : {fast, medium}) { // The fastest that gets there with something to spare.
                if (option.kts <= 0.0) continue;
                const auto [x, y] = game_missile_guidance::predicted_aim_point(ship.x_nm, ship.y_nm, contact->estimated_x_nm,
                    contact->estimated_y_nm, contact->motion_known, contact->estimated_heading_deg, contact->estimated_speed_kts, option.kts);
                if (game_weapon_path::measure(path, ship.x_nm, ship.y_nm, x, y).length_nm > option.range_nm * rules::TORPEDO_FAST_MARGIN) continue;
                setting = option;
                break;
            }
        }
        if (refusal.empty() && plotted) refusal = plan_path(ship, weapon, contact, path, setting.kts, setting.range_nm, solution);
        const bool straight = weapon.payload.straight;
        game_firing_arcs::Mount* tubes = nullptr;
        if (refusal.empty() && straight) refusal = aim_spread(ship, target.id, weapon, *contact, setting, solution, auto_triggered, tubes);
        if (!refusal.empty()) {
            if (!auto_triggered)
                log_event("LAUNCH REJECTED: [%s] %s %s", side_str(ship.side), weapon.name.c_str(), refusal.c_str());
            return false;
        }

        if (kind != Munition::Torpedo) ship.show_flash(3, sim_time);
        if (ship.is_submarine) // 5.4.6.5 launch transients: Noisy for a torpedo, Loud for a missile.
            ship.make_launch_noise(kind == Munition::Torpedo ? 3 : 6, sim_time);
        const int fired = tubes ? std::min(tubes->tubes, tubes->rounds) : 1;
        if (tubes) {
            weapon.quantity = std::max(0, weapon.quantity - fired);
            tubes->rounds -= fired;
            tubes->ready_sec = sim_time + std::min(tubes->tubes, tubes->rounds) * (weapon.reload_sec > 0.0 ? weapon.reload_sec : game_straight_torpedo::TUBE_RELOAD_SEC);
        } else weapon.spend(1, plotted ? solution.bearing_deg - ship.heading_deg : relative_bearing(ship, target.id).value_or(0.0));
        ship.record_magazine_expenditure(weapon.magazine_id, fired);
        if (weapon.catalogue_id == ship.weapon_catalogue_id) ship.ammo = weapon.quantity;
        if (weapon.catalogue_id == ship.alt_weapon_catalogue_id) ship.alt_ammo = weapon.quantity;

        Entity shot{};
        shot.id = next_id++;
        shot.side = ship.side;
        shot.is_missile = true;
        shot.radar_signature = weapon.radar_signature;
        shot.contact_type = "unknown_missile";
        std::snprintf(shot.name, sizeof(shot.name), "%s", weapon.name.c_str());
        shot.x_nm = ship.x_nm; shot.y_nm = ship.y_nm;
        shot.speed_kts = setting.kts;
        // A fractional warhead value still counts as a hit.
        shot.missile_damage_dp = std::max(1, static_cast<int>(std::lround(weapon.damage_dp)));
        shot.fuel_remaining_nm = shot.missile_initial_fuel_nm =
            kind != Munition::Sam ? setting.range_nm : target.vertical.domain == OperatingDomain::Air ? air_run_nm(ship, weapon) : weapon.surface_reach_nm(); // 3.5.2 and 4.10: not a mile more.
        shot.missile_launcher_id = ship.id;
        shot.fired_at_id = target.id;
        shot.munition = weapon.payload;
        shot.munition.kind = kind;
        shot.munition.spread = straight ? fired : 0;
        shot.munition.intended_target_id = target.id;
        shot.munition.target_domains = weapon.target_domains;
        shot.munition.hit_probability = weapon.hit_probability;
        shot.munition.seeker_range_nm = weapon.acoustic_seeker_range_nm;
        shot.munition.wire_guided = weapon.wire_guided && !bearing_only;
        shot.munition.wake_homing_only = weapon.wake_homing_only;
        shot.munition.own_radar = weapon.own_radar;
        shot.munition.sea_skimmer_capable = weapon.sea_skimmer_capable;
        shot.munition.sea_skimmer_partial = weapon.sea_skimmer_partial;
        shot.munition.max_target_altitude_m = weapon.max_target_altitude_m;
        shot.munition.max_target_depth_m = weapon.max_target_depth_m;
        if (!bearing_only) solution.sigma_nm = contact->uncertainty_major_nm;
        if (!bearing_only && !plotted && !straight) {
            std::tie(solution.aim_x_nm, solution.aim_y_nm) = game_missile_guidance::predicted_aim_point(
                ship.x_nm, ship.y_nm, contact->estimated_x_nm, contact->estimated_y_nm, contact->motion_known,
                contact->estimated_heading_deg, contact->estimated_speed_kts, setting.kts);
            solution.bearing_deg = std::fmod(std::atan2(solution.aim_x_nm - ship.x_nm,
                solution.aim_y_nm - ship.y_nm) / game_esm::rad + 360.0, 360.0);
        }
        shot.missile_launch = solution;
        shot.heading_deg = solution.bearing_deg;
        shot.missile_guidance = MissileGuidance::Midcourse;
        if (kind == Munition::Torpedo) {
            make_torpedo_body(shot);
            shot.passive_acoustic_noise_class = static_cast<PassiveAcousticNoiseClass>(setting.noise);
            watch_target(shot.munition, target);
            shot.vertical.depth_m = std::max(ship.vertical.depth_m, game_vertical_motion::TORPEDO_RUN_DEPTH_M);
            // Only what the side holds decides the depth; anything else would reveal it.
            shot.munition.search_depth_m = torpedo_search_depth_m(shot.munition,
                contact->contact_type == "submarine" || contact->contact_type == "subsurface", solution.aim_x_nm, solution.aim_y_nm);
        } else {
            shot.vertical.domain = OperatingDomain::Air;
            shot.vertical.altitude_m = launch_height_m(ship);
            shot.vertical.ordered_elevation_m = kind == Munition::AswCarrier ? weapon.carrier_altitude_m
                : weapon.flight_altitude_m ? *weapon.flight_altitude_m
                : game_horizon_catalog.height_m(GameHorizonCategory::High);
        }
        if (kind == Munition::Sam) {
            shot.missile_guidance = MissileGuidance::Direct;
            shot.target_id = target.id;
            if (weapon.director_required) {
                shot.munition.director_roles = weapon.director_roles;
                mark_director_guiding(ship, weapon.director_roles, distance(ship, target));
            }
            ship.sam_cooldown_sec = weapon.reload_sec > 0.0 ? weapon.reload_sec : rules::SAM_LAUNCH_INTERVAL_SEC;
        }
        const std::string designation = contact_designators.format(contact->contact_type, contact->track_number);
        char where[96]{};
        if (bearing_only) std::snprintf(where, sizeof(where), "down bearing %03.0f", solution.bearing_deg);
        else std::snprintf(where, sizeof(where), "est range %.1f nm", contact_range_nm(ship.side, ship, target));
        const std::string number = straight ? std::to_string(fired) + " x " : std::string();
        log_event("LAUNCH%s: [%s] %s fired #%u %s%s at #%u %s (%s, Ammo left: %d)",
                  auto_triggered ? " [AUTO]" : "", side_str(ship.side), ship.name, shot.id, number.c_str(), shot.name,
                  target.id, target.name, where, weapon.quantity);
        side_weapon_event(ship.side, std::string(auto_triggered ? "LAUNCH [AUTO]: " : "LAUNCH: ") + ship.name +
            " fired " + number + shot.name + " at " + designation + " (" + where + by_way_of(solution) + ", Ammo left: " +
            std::to_string(weapon.quantity) + ")");
        entities.push_back(std::move(shot));
        return true;
    }

    // GR-022: Harpoon V sonar ratings (Annex K) as recorded in the catalogue.
    static void read_sonar_ratings(const nlohmann::json& attributes, SonarSensorRuntime& runtime) {
        const std::string which = "sonar " + std::to_string(runtime.sensor_id);
        if (!attributes.contains("sonar") || !attributes.at("sonar").is_object())
            throw std::runtime_error(which + " needs game_attributes.sonar (GR-022)");
        const auto& ratings = attributes.at("sonar");
        const auto positive = [&](const nlohmann::json& value) {
            const double number = value.get<double>();
            if (!std::isfinite(number) || number <= 0.0) throw std::runtime_error(which + " has an invalid range");
            return number;
        };
        runtime.generation = ratings.at("generation").get<int>();
        if (runtime.generation < 1 || runtime.generation > 7)
            throw std::runtime_error(which + " generation must be 1 to 7");
        runtime.mounting = game_sonar::parse_mounting(ratings.value("mounting", std::string("all_round")));
        runtime.high_speed_array = ratings.value("high_speed_array", false);
        if (runtime.active_capable) {
            runtime.active_range_nm = positive(ratings.at("active_range_nm"));
            runtime.band = game_sonar::parse_band(ratings.at("active_band").get<std::string>());
        }
        const auto passive = ratings.value("passive_range_nm", nlohmann::json::object());
        for (const auto& [band, half_range] : passive.items()) {
            runtime.passive_bands.push_back({game_sonar::parse_band(band), positive(half_range)});
            runtime.passive_range_nm = std::max(runtime.passive_range_nm, runtime.passive_bands.back().half_range_nm);
        }
        if (runtime.passive_capable && !runtime.acoustic_intercept && runtime.passive_bands.empty())
            throw std::runtime_error(which + " is passive but lists no passive_range_nm");
        if (!runtime.active_capable && !runtime.passive_bands.empty()) runtime.band = runtime.passive_bands.front().band;
    }

    static void make_torpedo_body(Entity& torpedo) {
        torpedo.vertical.domain = OperatingDomain::Submerged;
        torpedo.vertical.altitude_m = 0.0;
        torpedo.contact_type = "subsurface";
        torpedo.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Noisy;
        torpedo.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::VerySmall;
    }

    void side_weapon_event(Side side, const std::string& text) {
        char line[384]{};
        std::snprintf(line, sizeof(line), "[T+%06.1fs] %s", sim_time, text.c_str());
        queue_side_event(side, line);
    }

    std::optional<game_missile_guidance::OwnBearing> platform_bearing(const Entity& ship, uint32_t target_id) const {
        const auto side = platform_contacts.find(ship.side);
        if (side == platform_contacts.end()) return std::nullopt;
        const auto observer = side->second.find(ship.id);
        if (observer == side->second.end()) return std::nullopt;
        const auto custody = observer->second.find(target_id);
        if (custody == observer->second.end()) return std::nullopt;
        return game_missile_guidance::own_bearing(custody->second, sim_time);
    }

    // Deterministic, so a replay with the same orders gives the same result.
    double weapon_roll(const Entity& shot, uint32_t target_id, int salt) const {
        return game_radar_detection_roll(target_id, shot.id, 0x470000 + salt, sim_time);
    }

    // GR-054: missiles against aircraft and missiles.
    static game_missile_reach::Shooter reach_shooter(const Entity& ship) {
        return {ship.x_nm, ship.y_nm, ship.speed_kts, ship.vertical.altitude_m.value_or(0.0), ship.vertical.domain == OperatingDomain::Air};
    }
    static double air_run_nm(const Entity& ship, const WeaponInventoryItem& weapon) {
        return weapon.max_range_nm * game_missile_reach::run_factor(reach_shooter(ship));
    }
    static double air_launch_limit_nm(const Entity& ship, const WeaponInventoryItem& weapon, const SideContact& contact) {
        return game_missile_reach::launch_limit_nm(reach_shooter(ship), {contact.estimated_x_nm, contact.estimated_y_nm,
            contact.estimated_heading_deg, contact.estimated_speed_kts, contact.motion_known}, air_run_nm(ship, weapon), weapon.speed_kts);
    }

    // Whether the weapon still gets there when the target keeps its course, from what the side knows.
    static bool gets_there(const Entity& ship, const SideContact& contact, const WeaponInventoryItem& weapon) {
        const auto& torpedo = weapon.payload;
        if (torpedo.slow.kts <= 0.0) return gets_there(ship, contact, weapon.speed_kts, weapon.max_range_nm);
        for (const auto& setting : {torpedo.fast, torpedo.medium, torpedo.slow})
            if (setting.kts > 0.0 && gets_there(ship, contact, setting.kts, setting.range_nm)) return true;
        return false;
    }
    static bool gets_there(const Entity& ship, const SideContact& contact, double speed_kts, double range_nm) {
        if (speed_kts <= 0.0 || (contact.motion_known && contact.estimated_speed_kts >= speed_kts)) return true; // No telling.
        const auto [x, y] = game_missile_guidance::predicted_aim_point(ship.x_nm, ship.y_nm, contact.estimated_x_nm, contact.estimated_y_nm,
            contact.motion_known, contact.estimated_heading_deg, contact.estimated_speed_kts, speed_kts);
        return std::hypot(x - ship.x_nm, y - ship.y_nm) <= range_nm;
    }

    // Launch SAMs at tracked incoming anti-ship missiles. Radar EMCON stays the
    // player's decision: with the director silent, nothing is launched.
    void evaluate_missile_defense(Entity& ship) {
        namespace rules = game_weapon_employment;
        if (ship.sam_cooldown_sec > 0.0) return;
        struct Threat { Entity* missile; double range; };
        std::vector<Threat> threats;
        for (auto& missile : entities) {
            if (!missile.alive || missile.side == ship.side) continue;
            // GR-028: only what this side has recognized as a missile. One that
            // is not closing on us is engaged only when defending freely.
            const SideContact* contact = contact_for(ship.side, missile.id);
            if (!contact || !(ship.doctrine.self_defense() == DoctrinePosture::Free
                    ? game_auto_classification::is_missile(contact->contact_type)
                    : game_auto_classification::is_vampire(contact->contact_type)) || contact->fcs_quality < FireControlQuality::Positional ||
                sim_time - contact->last_evidence_sec > rules::SAM_TRACK_MAX_AGE_SEC) continue;
            if (weapons_in_flight(ship.side, missile.id) >= ship.doctrine[DoctrineField::RoundsMissile]) continue;
            threats.push_back({&missile, contact_range_nm(ship.side, ship, missile)});
        }
        std::sort(threats.begin(), threats.end(), [](const Threat& a, const Threat& b) {
            return a.range != b.range ? a.range < b.range : a.missile->id < b.missile->id;
        });
        for (const auto& threat : threats) {
            WeaponInventoryItem* chosen = nullptr;
            for (auto& weapon : ship.weapon_inventory)
                if (weapon.surface_to_air &&
                    gr017_refusal(ship, *threat.missile, weapon, Munition::Sam, false).empty() &&
                    (!chosen || weapon.max_range_nm > chosen->max_range_nm)) chosen = &weapon;
            if (chosen && launch_gr017_weapon(ship, *threat.missile, *chosen, Munition::Sam, true)) return;
        }
    }

    // GR-040: the share of the run still left stays the same at the new speed.
    static const TorpedoSetting& torpedo_setting(const MunitionProfile& torpedo, TorpedoSpeed speed) {
        return speed == TorpedoSpeed::Fast ? torpedo.fast : speed == TorpedoSpeed::Medium ? torpedo.medium : torpedo.slow;
    }
    static TorpedoSpeed torpedo_speed_of(const Entity& torpedo) {
        return torpedo.speed_kts == torpedo.munition.fast.kts ? TorpedoSpeed::Fast
            : torpedo.speed_kts == torpedo.munition.medium.kts ? TorpedoSpeed::Medium : TorpedoSpeed::Slow;
    }
    static bool set_torpedo_speed(Entity& torpedo, TorpedoSpeed speed) {
        const auto& to = torpedo_setting(torpedo.munition, speed);
        const auto& from = torpedo_setting(torpedo.munition, torpedo_speed_of(torpedo));
        if (to.kts <= 0.0 || torpedo.speed_kts == to.kts) return false;
        torpedo.fuel_remaining_nm *= to.range_nm / from.range_nm;
        torpedo.speed_kts = to.kts;
        torpedo.passive_acoustic_noise_class = static_cast<PassiveAcousticNoiseClass>(to.noise);
        return true;
    }
    // GR-048: remembers what a target was doing, to tell later whether it has evaded.
    static void watch_target(MunitionProfile& torpedo, const Entity& target) {
        torpedo.watched_id = target.id;
        torpedo.watched_heading_deg = target.heading_deg;
        torpedo.watched_speed_kts = target.speed_kts;
        torpedo.watched_depth_level = game_acoustic_layer::depth_band(target.vertical.depth_m);
    }
    static bool has_evaded(const Entity& torpedo, const Entity& target) {
        namespace rules = game_weapon_employment;
        const auto& watched = torpedo.munition;
        if (watched.watched_id != target.id) return false;
        const double turned = std::remainder(target.heading_deg - watched.watched_heading_deg, 360.0);
        if (follows_wake(torpedo, target)) return rules::evades_wake_homer(target.speed_kts, watched.watched_speed_kts, turned);
        return rules::evades_torpedo(target.speed_kts, watched.watched_speed_kts, turned,
            game_acoustic_layer::depth_band(target.vertical.depth_m) != watched.watched_depth_level);
    }
    static bool leaves_wake(const Entity& e) {
        return !e.land_base && e.vertical.domain == OperatingDomain::Surface && e.speed_kts >= game_weapon_employment::WAKE_MIN_TARGET_KTS;
    }
    static bool follows_wake(const Entity& torpedo, const Entity& target) { return torpedo.munition.wake_homing && leaves_wake(target); }

    // GR-064: another ship that crosses the wake between the torpedo and its target may take the torpedo along.
    Entity* wake_crossed_by(const Entity& torpedo, const Entity& target, double dt_sec) {
        const double ax = torpedo.x_nm, ay = torpedo.y_nm, bx = target.x_nm - ax, by = target.y_nm - ay;
        for (auto& other : entities) {
            if (other.id == target.id || other.id == torpedo.missile_launcher_id || !other.alive || other.is_missile || !leaves_wake(other)) continue;
            const double run = other.speed_kts * dt_sec / 3600.0, course = other.course_made_good_deg() * game_esm::rad;
            const double now_x = other.x_nm - ax, now_y = other.y_nm - ay, was_x = now_x - std::sin(course) * run, was_y = now_y - std::cos(course) * run;
            const double now = bx * now_y - by * now_x, was = bx * was_y - by * was_x;
            if ((now > 0.0) == (was > 0.0) || now == was) continue;
            const double t = was / (was - now), x = was_x + t * (now_x - was_x), y = was_y + t * (now_y - was_y);
            const double along = (x * bx + y * by) / std::max(1e-12, bx * bx + by * by);
            if (along > 0.0 && along < 1.0) return &other;
        }
        return nullptr;
    }

    // GR-064. The attack at the end of the run: a hit, a decoy that takes the torpedo, or a
    // miss, after which the torpedo runs on, turns and searches again.
    void attack_with_torpedo(Entity& torpedo, Entity& target) {
        namespace rules = game_weapon_employment;
        auto& profile = torpedo.munition;
        const bool evaded = has_evaded(torpedo, target), wake = follows_wake(torpedo, target);
        const double decoyed = rules::torpedo_decoy_factor(profile.decoy_generation, profile.guidance_generation);
        double chance = profile.hit_probability;
        bool seduced = false;
        if (wake) { // Only a newer towed decoy sets it off; otherwise it attacks as if there were none.
            seduced = profile.decoy_generation >= 3 && weapon_roll(torpedo, target.id, 7) >= chance * decoyed;
            if (evaded) chance = chance * rules::EVADING_TORPEDO_FACTOR + rules::EVADING_WAKE_BONUS;
        } else if (evaded) chance *= rules::EVADING_TORPEDO_FACTOR;
        const double roll = weapon_roll(torpedo, target.id, 3);
        const bool hit = !seduced && roll < (wake ? chance : chance * decoyed);
        if (!hit && !wake && roll < chance) seduced = true;
        if (seduced) {
            log_event("TORPEDO DECOYED: #%u %s by %s", torpedo.id, torpedo.name, target.name);
            torpedo.alive = false;
            if (profile.decoy_towed) {
                target.towed_decoy_generation = 0;
                side_weapon_event(target.side, std::string("COUNTERMEASURES: ") + target.name + " lost its towed decoy to a torpedo");
            }
            side_weapon_event(torpedo.side, std::string("TORPEDO MISS: ") + torpedo.name + " detonated without hitting");
            return;
        }
        log_event("TORPEDO %s: #%u %s vs #%u %s%s", hit ? "HIT" : "MISS",
                  torpedo.id, torpedo.name, target.id, target.name, evaded ? " (evading)" : "");
        side_weapon_event(torpedo.side, std::string(hit ? "TORPEDO HIT: " : "TORPEDO MISS: ") + torpedo.name +
            (hit ? " detonated (damage unconfirmed)" : " passed its target"));
        if (hit) {
            torpedo.alive = false;
            // GR-032: a charge under the keel hurts a ship more than a submarine.
            if (target.is_submarine && profile.submarine_damage_dp > 0.0)
                torpedo.missile_damage_dp = std::max(1, static_cast<int>(std::lround(profile.submarine_damage_dp)));
            apply_hull_damage(target, torpedo.missile_damage_dp, torpedo.name, impact_source(torpedo, target));
            return;
        }
        if (evaded || profile.decoy_generation > 0) ++profile.solution_lost;
        ++profile.reattacks;
        const double water = water_depth_m(target.x_nm, target.y_nm);
        const int in_ten = rules::reattack_chance(profile.solution_lost, wake, target.is_submarine && target.anechoic_coating,
            water > 0.0 && water < game_weapon_employment::SHALLOW_WATER_M, profile.guidance_generation);
        profile.lost_target_id = weapon_roll(torpedo, target.id, 8) * 10.0 < in_ten ? 0 : target.id;
        profile.decoy_attempted = false; profile.decoy_generation = 0;
        const double on = wake ? rules::WAKE_REATTACK_NM : rules::REATTACK_NM, course = torpedo.heading_deg * game_esm::rad;
        auto& launch = torpedo.missile_launch;
        launch.path.clear(); launch.bearing_only = false; launch.aim_reached = false;
        launch.aim_x_nm = torpedo.x_nm + std::sin(course) * on; launch.aim_y_nm = torpedo.y_nm + std::cos(course) * on;
        torpedo.missile_guidance = MissileGuidance::Search;
        torpedo.target_id = 0;
    }

    void advance_munition(Entity& shot, double dt_sec, double made_good = 1.0) {
        const double run = shot.speed_kts * dt_sec / 3600.0, step = run * made_good;
        if (shot.munition.kind == Munition::Torpedo && sea_room_nm(shot.x_nm, shot.y_nm, shot.heading_deg, step) < step) {
            log_event("WEAPON EXPENDED: #%u %s ran ashore", shot.id, shot.name);
            shot.alive = false;
            return;
        }
        shot.x_nm += std::sin(shot.heading_deg * game_esm::rad) * step;
        shot.y_nm += std::cos(shot.heading_deg * game_esm::rad) * step;
        shot.missile_distance_travelled_nm += step;
        shot.fuel_remaining_nm -= run;
        if (shot.fuel_remaining_nm <= 0.0) {
            log_event("WEAPON EXPENDED: #%u %s reached the end of its run", shot.id, shot.name);
            shot.alive = false;
        }
    }

    static double heading_to(const Entity& from, double x_nm, double y_nm) {
        return std::fmod(std::atan2(x_nm - from.x_nm, y_nm - from.y_nm) / game_esm::rad + 360.0, 360.0);
    }

    void update_sam(Entity& sam, double dt_sec) {
        namespace rules = game_weapon_employment;
        Entity* target = find_by_id(sam.target_id);
        if (!target || !target->alive) {
            log_event("SAM SELF-DESTRUCT: #%u %s target gone", sam.id, sam.name);
            sam.alive = false;
            return;
        }
        target->low.under_fire_sec = sim_time;
        if (!sam.munition.director_roles.empty()) {
            Entity* launcher = find_by_id(sam.missile_launcher_id);
            // 9.5.1: an aircraft that evades loses what it guides, except missiles with a radar of their own.
            const bool evades = launcher && launcher->throws_off_missile(sim_time);
            if (sam.munition.own_radar && (evades || distance(sam, *target) <= rules::OWN_RADAR_NM)) {
                sam.munition.director_roles.clear(); // From here on it needs nobody.
                log_event("SAM ON ITS OWN RADAR: #%u %s", sam.id, sam.name);
            }
            else if (evades || !launcher || !game_fire_control::has_compatible_director(*launcher,
                    sam.munition.director_roles, distance(*launcher, *target),
                    heading_to(*launcher, target->x_nm, target->y_nm) - launcher->heading_deg)) {
                log_event("SAM GUIDANCE LOST: #%u %s has no director support%s", sam.id, sam.name, evades ? ", its launcher evades" : "");
                side_weapon_event(sam.side, std::string("GUIDANCE LOST: ") + sam.name + " lost director support");
                sam.alive = false;
                return;
            }
        }
        if (Entity* launcher = sam.munition.director_roles.empty() ? nullptr : find_by_id(sam.missile_launcher_id)) {
            mark_director_guiding(*launcher, sam.munition.director_roles, distance(*launcher, *target));
            // The crew notices the radar on them. A missile without one comes as a surprise.
            if (!target->is_missile && target->vertical.domain == OperatingDomain::Air && !target->unmanned.fitted) {
                target->guided_on_until_sec = sim_time + 1.0;
                target->guided_on_deg = heading_to(*target, launcher->x_nm, launcher->y_nm);
            }
        }
        const double closing = (sam.speed_kts + target->speed_kts) * dt_sec / 3600.0;
        if (distance(sam, *target) > std::max(0.1, closing)) {
            sam.heading_deg = heading_to(sam, target->x_nm, target->y_nm);
            if (target->vertical.altitude_m)
                sam.vertical.ordered_elevation_m = sam.munition.max_target_altitude_m > 0.0
                    ? std::min(*target->vertical.altitude_m, sam.munition.max_target_altitude_m)
                    : *target->vertical.altitude_m;
            game_vertical_motion::advance_missile(sam.vertical, units::knots_to_mps(sam.speed_kts), dt_sec,
                sam.speed_kts > 0.0 ? distance(sam, *target) / sam.speed_kts * 3600.0 : -1.0);
            advance_munition(sam, dt_sec);
            return;
        }
        sam.alive = false;
        const bool airborne = target->vertical.domain == OperatingDomain::Air;
        const bool out_of_reach = airborne && sam.munition.max_target_altitude_m > 0.0 &&
            target->vertical.altitude_m.value_or(0.0) > sam.munition.max_target_altitude_m;
        double p = out_of_reach ? 0.0 : airborne ? rules::sam_hit_probability(sam.munition.hit_probability,
            target->vertical.altitude_m.value_or(0.0), target->speed_kts, sam.munition.sea_skimmer_capable,
            sam.munition.sea_skimmer_partial)
            : sam.munition.hit_probability;
        const bool evading = airborne && !target->is_missile && target->evades_missile(sim_time);
        if (airborne && !target->is_missile && !evading && p > 0.0) p = std::max(p, std::min(0.95, p + rules::NOT_EVADING_SAM_BONUS));
        const bool hit = weapon_roll(sam, target->id, 1) < p;
        log_event("SAM %s: #%u %s vs #%u %s (Ph %.0f%%)", hit ? "HIT" : "MISS",
                  sam.id, sam.name, target->id, target->name, p * 100.0);
        const SideContact* contact = contact_for(sam.side, target->id);
        side_weapon_event(sam.side, std::string("SAM ") + (hit ? "INTERCEPT: " : "MISS: ") + sam.name + " vs " +
            (contact ? contact_designators.format(contact->contact_type, contact->track_number) : "contact"));
        if (!hit) return;
        if (target->is_missile) {
            target->alive = false;
            side_weapon_event(target->side, std::string("WEAPON LOST: ") + target->name + " shot down");
            strike_with_debris(*target, 0.0);
        } else {
            apply_hull_damage(*target, sam.missile_damage_dp, sam.name, impact_source(sam, *target));
        }
    }

    bool torpedo_can_home(const Entity& torpedo, const Entity& target) const {
        namespace rules = game_weapon_employment;
        if (!target.alive || target.is_missile || target.id == torpedo.missile_launcher_id ||
            target.vertical.domain == OperatingDomain::Air ||
            !rules::lists(torpedo.munition.target_domains, target_domain(target))) return false;
        if (torpedo.munition.max_target_depth_m > 0.0 &&
            target.vertical.depth_m > torpedo.munition.max_target_depth_m) return false;
        return !torpedo.munition.wake_homing_only ||
            (target.vertical.domain == OperatingDomain::Surface && target.speed_kts >= rules::WAKE_MIN_TARGET_KTS);
    }

    // GR-025: search on the target's side of the layer. Zero without a layer.
    double torpedo_search_depth_m(const MunitionProfile& torpedo, bool against_submarine, double at_x_nm, double at_y_nm) const {
        namespace rules = game_weapon_employment;
        if (thermal_layer == ThermalLayer::None) return 0.0;
        if (!against_submarine && rules::lists(torpedo.target_domains, "surface"))
            return game_vertical_motion::TORPEDO_RUN_DEPTH_M;
        double depth = game_acoustic_layer::layer_depth_m(thermal_layer) + rules::TORPEDO_BELOW_LAYER_M;
        if (torpedo.max_target_depth_m > 0.0) depth = std::min(depth, torpedo.max_target_depth_m);
        const double water = water_depth_m(at_x_nm, at_y_nm);
        return water > 0.0 ? std::min(depth, water) : depth;
    }
    double torpedo_reach_nm(const Entity& torpedo, const Entity& target) const {
        const bool hears = !torpedo.munition.wake_homing_only; // A wake is followed, not heard.
        return torpedo.munition.seeker_range_nm * (hears && game_acoustic_layer::cross_layer(thermal_layer,
            torpedo.vertical.depth_m, target.vertical.depth_m) ? 0.5 : 1.0);
    }

    // GR-072. Points a spread at the place where it meets the target, from what the side knows,
    // and finds the tubes for it. Returns why it cannot be done.
    std::string aim_spread(const Entity& ship, uint32_t target_id, WeaponInventoryItem& weapon, const SideContact& contact, const TorpedoSetting& setting,
                           MissileLaunchSolution& solution, bool automatic, game_firing_arcs::Mount*& tubes) const {
        namespace straight = game_straight_torpedo;
        if (!solution.bearing_only) {
            std::tie(solution.aim_x_nm, solution.aim_y_nm) = game_missile_guidance::predicted_aim_point(ship.x_nm, ship.y_nm,
                contact.estimated_x_nm, contact.estimated_y_nm, contact.motion_known, contact.estimated_heading_deg, contact.estimated_speed_kts, setting.kts);
            solution.bearing_deg = heading_to(ship, solution.aim_x_nm, solution.aim_y_nm);
            const double run = std::hypot(solution.aim_x_nm - ship.x_nm, solution.aim_y_nm - ship.y_nm);
            if (run > setting.range_nm + 0.01) return "would stop before it meets the target";
            if (automatic && run > straight::AUTOMATIC_RUN_NM) return "is kept for a shorter run";
        }
        const double relative = std::fmod(solution.bearing_deg - ship.heading_deg + 720.0, 360.0);
        tubes = weapon.loaded_tubes(relative, sim_time);
        if (!tubes) {
            const auto arc = weapon.arc_now(1);
            if (!arc) return "has no tubes with torpedoes left";
            if (!game_firing_arcs::covers(arc, relative))
                return "cannot leave towards the meeting point: " + game_firing_arcs::turn_text(game_firing_arcs::turn_to_bear(arc, relative));
            return "is being reloaded";
        }
        if (automatic && lane_blocked(ship, target_id, solution.bearing_deg, setting, std::min(tubes->tubes, tubes->rounds)))
            return "would endanger somebody else";
        return {};
    }
    // Whether a spread would pass close to a friendly ship or, unless on Free, to somebody not known to be hostile.
    bool lane_blocked(const Entity& ship, uint32_t target_id, double course_deg, const TorpedoSetting& setting, int spread) const {
        const double sx = std::sin(course_deg * game_esm::rad), sy = std::cos(course_deg * game_esm::rad);
        const auto in_lane = [&](double at_x, double at_y, double course, double kts) {
            const double vx = kts * std::sin(course * game_esm::rad), vy = kts * std::cos(course * game_esm::rad);
            const double x = at_x - ship.x_nm, y = at_y - ship.y_nm, closing = setting.kts - (vx * sx + vy * sy);
            const double hours = closing > 0.0 ? (x * sx + y * sy) / closing : -1.0, run = hours * setting.kts;
            if (hours <= 0.0 || run > setting.range_nm) return false;
            return std::abs((x + vx * hours) * sy - (y + vy * hours) * sx) <= 1.5 * game_straight_torpedo::danger_nm(spread, run);
        };
        if (std::any_of(entities.begin(), entities.end(), [&](const Entity& e) {
                return e.id != ship.id && e.side == ship.side && struck_by_spread(e) && in_lane(e.x_nm, e.y_nm, e.course_made_good_deg(), e.speed_kts); })) return true;
        if (ship.doctrine[DoctrineField::WeaponsSurface] == static_cast<uint8_t>(WeaponControlStatus::Free)) return false;
        const auto& contacts = ship.side == Side::Blue ? blue_contacts : ship.side == Side::Red ? red_contacts : neutral_contacts;
        return std::any_of(contacts.begin(), contacts.end(), [&](const auto& entry) {
            const SideContact& c = entry.second;
            if (entry.first == target_id || c.affiliation == ContactAffiliation::Hostile || !is_positional(c.kind) ||
                game_auto_classification::is_missile(c.contact_type) || c.contact_type == "torpedo" || c.contact_type == "air" || c.contact_type == "land" ||
                c.contact_type == "subsurface") return false;
            return in_lane(c.estimated_x_nm, c.estimated_y_nm, c.estimated_heading_deg, c.motion_known ? c.estimated_speed_kts : 0.0);
        });
    }
    static bool struck_by_spread(const Entity& e) {
        return e.alive && !e.is_missile && !e.land_base && !e.hovers() &&
            (e.vertical.domain == OperatingDomain::Surface || e.vertical.domain == OperatingDomain::Periscope);
    }
    // GR-072: the spread runs on, and attacks each ship at the moment it draws level with it.
    void run_spread(Entity& spread, double dt_sec) {
        namespace straight = game_straight_torpedo;
        auto& profile = spread.munition;
        advance_munition(spread, dt_sec);
        const double run = spread.missile_distance_travelled_nm;
        const double sx = std::sin(spread.heading_deg * game_esm::rad), sy = std::cos(spread.heading_deg * game_esm::rad);
        std::vector<std::pair<double, Entity*>> level;
        for (auto& ship : entities) {
            if (ship.id == spread.missile_launcher_id || !struck_by_spread(ship) ||
                std::find(profile.passed.begin(), profile.passed.end(), ship.id) != profile.passed.end()) continue;
            const double x = ship.x_nm - spread.x_nm, y = ship.y_nm - spread.y_nm, ahead = x * sx + y * sy;
            if (ahead > 0.0 || ahead < -2.0 * (spread.speed_kts + ship.speed_kts) * dt_sec / 3600.0) continue;
            profile.passed.push_back(ship.id);
            if (run >= straight::ARMING_NM && std::abs(x * sy - y * sx) <= straight::danger_nm(profile.spread, run)) level.push_back({ahead, &ship});
        }
        std::sort(level.begin(), level.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second->id < b.second->id; });
        for (const auto& [ahead, ship] : level) {
            if (profile.spread <= 0) break;
            attack_with_spread(spread, *ship, run);
        }
        if (profile.spread <= 0) spread.alive = false;
    }
    void attack_with_spread(Entity& spread, Entity& target, double run_nm) {
        namespace straight = game_straight_torpedo;
        auto& profile = spread.munition;
        game_collision::Vessel seen{};
        seen.course_deg = target.heading_deg;
        seen.bearing_deg = spread.heading_deg + 180.0; // Where they come from.
        const double length = straight::effective_length(target.hull().size, game_collision::aspect(seen));
        const double run = straight::run_against(run_nm, target.speed_kts);
        int hits = 0;
        if (!profile.scattered) hits = straight::hits(weapon_roll(spread, target.id, 9), profile.spread, run, length);
        else for (int n = 0; n < profile.spread; ++n) hits += straight::hits(weapon_roll(spread, target.id, 10 + n), 1, run, length);
        log_event("TORPEDO SPREAD: #%u %s passed #%u %s after %.1f nm: %d of %d hit", spread.id, spread.name, target.id, target.name, run_nm, hits, profile.spread);
        if (hits == 0) return;
        profile.spread -= hits;
        profile.scattered = true;
        const SideContact* contact = contact_for(spread.side, target.id);
        side_weapon_event(spread.side, "TORPEDO HIT: " + std::to_string(hits) + " x " + spread.name + " vs " +
            (contact ? contact_designators.format(contact->contact_type, contact->track_number) : target.side == spread.side ? target.name : std::string("a ship")));
        for (int n = 0; n < hits && target.alive; ++n)
            apply_hull_damage(target, spread.missile_damage_dp, spread.name, impact_source(spread, target));
    }

    void update_torpedo(Entity& torpedo, double dt_sec) {
        look_for_wake(torpedo);
        if (torpedo.munition.straight) return run_spread(torpedo, dt_sec);
        namespace rules = game_weapon_employment;
        auto& launch = torpedo.missile_launch;
        auto& profile = torpedo.munition;
        if (torpedo.missile_guidance == MissileGuidance::Terminal) {
            Entity* target = find_by_id(torpedo.target_id);
            if (!target || !torpedo_can_home(torpedo, *target) ||
                distance(torpedo, *target) > profile.seeker_range_nm * 1.5) {
                log_event("TORPEDO LOST CONTACT: #%u %s searching again", torpedo.id, torpedo.name);
                torpedo.missile_guidance = MissileGuidance::Search;
                torpedo.target_id = 0;
            } else {
                const double range = distance(torpedo, *target);
                const bool wake = follows_wake(torpedo, *target);
                if (wake) if (Entity* other = wake_crossed_by(torpedo, *target, dt_sec)) {
                    const int size = game_visual::size_class(other->displacement_t), like = size <= 1 ? 3 : size == 2 ? 2 : 1;
                    if (weapon_roll(torpedo, other->id, 2) >= profile.hit_probability * rules::torpedo_decoy_factor(like, profile.guidance_generation)) {
                        log_event("TORPEDO FOLLOWS ANOTHER WAKE: #%u %s turned to #%u %s", torpedo.id, torpedo.name, other->id, other->name);
                        torpedo.target_id = other->id;
                        watch_target(profile, *other);
                        return;
                    }
                }
                if (!profile.decoy_attempted && range <= rules::DECOY_RANGE_NM) {
                    profile.decoy_attempted = true;
                    deploy_torpedo_decoy(*target, profile, wake);
                }
                if (range <= std::max(rules::TORPEDO_FUZE_NM,
                        (torpedo.speed_kts + target->speed_kts) * dt_sec / 3600.0)) {
                    attack_with_torpedo(torpedo, *target);
                    return;
                }
                torpedo.heading_deg = heading_to(torpedo, target->x_nm, target->y_nm);
                game_vertical_motion::advance_torpedo(torpedo.vertical, target->vertical.depth_m,
                    units::knots_to_mps(torpedo.speed_kts), dt_sec);
                advance_munition(torpedo, dt_sec, wake ? rules::WAKE_SPEED_MADE_GOOD : 1.0);
                return;
            }
        }

        // Wire guidance steers on the side's own track, never on true position.
        if (profile.wire_guided) {
            const Entity* launcher = find_by_id(torpedo.missile_launcher_id);
            const SideContact* contact = contact_for(torpedo.side, profile.intended_target_id);
            if (!launcher || !launcher->alive) profile.wire_guided = false;
            else if (contact && contact->fcs_quality >= FireControlQuality::Positional &&
                     contact->last_evidence_sec > launch.launched_sec) {
                double from_x = torpedo.x_nm, from_y = torpedo.y_nm, before = 0.0;
                for (const auto& [x, y] : launch.path) { before += std::hypot(x - from_x, y - from_y); from_x = x; from_y = y; }
                std::tie(launch.aim_x_nm, launch.aim_y_nm) = game_missile_guidance::predicted_aim_point(
                    from_x, from_y, contact->estimated_x_nm, contact->estimated_y_nm,
                    contact->motion_known, contact->estimated_heading_deg, contact->estimated_speed_kts, torpedo.speed_kts, before);
                launch.aim_reached = false;
            }
        }
        const auto leg = game_missile_guidance::follow_path(launch, torpedo.x_nm, torpedo.y_nm, torpedo.speed_kts * dt_sec / 3600.0);
        if (leg) torpedo.heading_deg = *leg;
        const double to_aim = game_missile_guidance::remaining_nm(launch, torpedo.x_nm, torpedo.y_nm);
        if (!leg && !launch.bearing_only && !launch.aim_reached) {
            if (to_aim <= torpedo.speed_kts * dt_sec / 3600.0) launch.aim_reached = true;
            else torpedo.heading_deg = heading_to(torpedo, launch.aim_x_nm, launch.aim_y_nm);
        }
        if (torpedo.missile_guidance == MissileGuidance::Midcourse &&
            (launch.bearing_only ? torpedo.missile_distance_travelled_nm >= rules::TORPEDO_ENABLE_DISTANCE_NM
                                 : launch.aim_reached || to_aim <= (launch.seeker_ordered ? launch.seeker_nm : launch.path.empty() ? 2.0 * profile.seeker_range_nm : -1.0))) {
            torpedo.missile_guidance = MissileGuidance::Search;
            log_event("TORPEDO SEARCHING: #%u %s", torpedo.id, torpedo.name);
        }
        if (torpedo.missile_guidance == MissileGuidance::Search) {
            // Circle once at the datum; a bearing-only shot keeps running out.
            if (launch.aim_reached && !launch.bearing_only)
                torpedo.heading_deg = std::fmod(torpedo.heading_deg +
                    rules::TORPEDO_SEARCH_TURN_DEG_PER_SEC * dt_sec, 360.0);
            if ((!profile.reattacks || launch.aim_reached) && sim_time + 1e-9 >= profile.next_seeker_scan_sec) {
                profile.next_seeker_scan_sec = sim_time + 1.0;
                const Entity* chosen = nullptr;
                double best = std::numeric_limits<double>::infinity();
                for (const auto& target : entities) {
                    if (target.id == profile.lost_target_id || !torpedo_can_home(torpedo, target)) continue;
                    const double range = distance(torpedo, target);
                    if (range > best || range > torpedo_reach_nm(torpedo, target) || std::abs(std::remainder(heading_to(torpedo, target.x_nm, target.y_nm) -
                            torpedo.heading_deg, 360.0)) > rules::TORPEDO_SEEKER_HALF_ANGLE_DEG) continue;
                    if (weapon_roll(torpedo, target.id, 4) >= rules::TORPEDO_ACQUISITION_PROBABILITY) continue;
                    chosen = &target; best = range;
                }
                if (chosen) {
                    torpedo.missile_guidance = MissileGuidance::Terminal;
                    torpedo.target_id = chosen->id;
                    profile.wire_guided = false;
                    set_torpedo_speed(torpedo, TorpedoSpeed::Fast);
                    if (profile.watched_id != chosen->id) watch_target(profile, *chosen);
                    log_event("TORPEDO HOMING: #%u %s acquired #%u %s at %.2f nm",
                              torpedo.id, torpedo.name, chosen->id, chosen->name, best);
                }
            }
        }
        if (profile.search_depth_m > 0.0 && torpedo.missile_guidance != MissileGuidance::Terminal)
            game_vertical_motion::advance_torpedo(torpedo.vertical, profile.search_depth_m,
                units::knots_to_mps(torpedo.speed_kts), dt_sec);
        advance_munition(torpedo, dt_sec);
    }

    // Towed decoys are used up only by a torpedo. Noise makers do nothing to a torpedo in a wake.
    void deploy_torpedo_decoy(Entity& target, MunitionProfile& torpedo, bool wake) {
        torpedo.decoy_generation = 0; torpedo.decoy_towed = false;
        if (target.doctrine.self_defense() == DoctrinePosture::Hold || !target.doctrine[DoctrineField::AutoChaff]) return;
        if (target.towed_decoy_generation > 0 && target.speed_kts > 0.0) {
            torpedo.decoy_generation = target.towed_decoy_generation; torpedo.decoy_towed = true;
            return;
        }
        if (!wake) for (auto& store : target.countermeasure_inventory) {
            if (store.quantity <= 0 || !store.is_torpedo_decoy()) continue;
            --store.quantity;
            target.record_magazine_expenditure(store.magazine_id, 1);
            log_event("COUNTERMEASURES: [%s] %s released %s (Remaining: %d)",
                      side_str(target.side), target.name, store.name.c_str(), store.quantity);
            torpedo.decoy_generation = store.decoy_generation;
            return;
        }
    }

    // Returns a torpedo to add after the weapon loop: adding one during it
    // would invalidate the loop.
    // GR-018: a weapon starts at the height of whatever launches it.
    double launch_height_m(const Entity& launcher) const {
        const double deck = game_horizon_catalog.height_m(GameHorizonCategory::VeryLow);
        return launcher.vertical.domain == OperatingDomain::Air ? launcher.vertical.altitude_m.value_or(deck) : deck;
    }

    std::optional<Entity> update_asw_flight(Entity& shot, double dt_sec) {
        namespace rules = game_weapon_employment;
        auto& launch = shot.missile_launch;
        const double to_aim = std::hypot(launch.aim_x_nm - shot.x_nm, launch.aim_y_nm - shot.y_nm);
        if (to_aim > shot.speed_kts * dt_sec / 3600.0) {
            shot.heading_deg = heading_to(shot, launch.aim_x_nm, launch.aim_y_nm);
            game_vertical_motion::advance_missile(shot.vertical, units::knots_to_mps(shot.speed_kts), dt_sec, -1.0);
            advance_munition(shot, dt_sec);
            return std::nullopt;
        }
        shot.alive = false;
        shot.x_nm = launch.aim_x_nm; shot.y_nm = launch.aim_y_nm;
        if (shot.munition.kind == Munition::AswRocket) {
            bool hit_any = false;
            for (auto& target : entities) {
                if (!target.alive || target.is_missile || target.id == shot.missile_launcher_id ||
                    target.vertical.domain == OperatingDomain::Air ||
                    !rules::lists(shot.munition.target_domains, target_domain(target))) continue;
                const double p = rules::rocket_hit_probability(distance(shot, target));
                if (p <= 0.0 || weapon_roll(shot, target.id, 5) >= p) continue;
                hit_any = true;
                apply_hull_damage(target, shot.missile_damage_dp, shot.name, impact_source(shot, target));
            }
            log_event("ASW ROCKETS: #%u %s detonated at the datum (%s)", shot.id, shot.name, hit_any ? "hit" : "no hit");
            side_weapon_event(shot.side, std::string("ASW ROCKETS: ") + shot.name +
                (hit_any ? " — explosion heard at the datum" : " — no result"));
            return std::nullopt;
        }
        Entity torpedo{};
        torpedo.id = next_id++;
        torpedo.side = shot.side;
        torpedo.is_missile = true;
        torpedo.radar_signature = RadarSignature::VerySmall;
        std::snprintf(torpedo.name, sizeof(torpedo.name), "%s", shot.munition.payload_name.c_str());
        torpedo.x_nm = shot.x_nm; torpedo.y_nm = shot.y_nm;
        torpedo.heading_deg = shot.heading_deg;
        torpedo.speed_kts = shot.munition.payload_speed_kts;
        torpedo.missile_damage_dp = std::max(1, static_cast<int>(std::lround(shot.munition.payload_damage_dp)));
        torpedo.fuel_remaining_nm = torpedo.missile_initial_fuel_nm = shot.munition.payload_run_nm;
        torpedo.missile_launcher_id = shot.missile_launcher_id;
        torpedo.fired_at_id = shot.fired_at_id;
        torpedo.missile_launch = launch;
        torpedo.missile_launch.aim_reached = true;
        torpedo.missile_guidance = MissileGuidance::Search;
        torpedo.munition.kind = Munition::Torpedo;
        torpedo.munition.caliber_mm = shot.munition.payload_caliber_mm;
        torpedo.munition.contact_fuze = shot.munition.payload_contact_fuze;
        torpedo.munition.submarine_damage_dp = shot.munition.payload_submarine_damage_dp;
        torpedo.munition.intended_target_id = shot.munition.intended_target_id;
        torpedo.munition.target_domains = shot.munition.payload_target_domains;
        torpedo.munition.hit_probability = shot.munition.payload_hit_probability;
        torpedo.munition.max_target_depth_m = shot.munition.payload_max_target_depth_m;
        torpedo.munition.seeker_range_nm = shot.munition.payload_seeker_range_nm;
        torpedo.munition.guidance_generation = shot.munition.payload_guidance_generation;
        make_torpedo_body(torpedo);
        if (const Entity* aimed = find_by_id(torpedo.munition.intended_target_id)) watch_target(torpedo.munition, *aimed);
        torpedo.vertical.depth_m = game_vertical_motion::TORPEDO_RUN_DEPTH_M;
        torpedo.munition.search_depth_m = torpedo_search_depth_m(torpedo.munition, true, torpedo.x_nm, torpedo.y_nm);
        log_event("ASW PAYLOAD: #%u %s released #%u %s", shot.id, shot.name, torpedo.id, torpedo.name);
        side_weapon_event(shot.side, std::string("ASW PAYLOAD: ") + torpedo.name + " in the water");
        return torpedo;
    }

    bool gun_can_engage(const Entity& ship, const WeaponInventoryItem& gun, const Entity& target, double range_nm) {
        return gun.category == WeaponInventoryCategory::Gun && gun.rounds_per_salvo > 0 &&
            gun.quantity >= gun.rounds_per_salvo && range_nm + 0.01 >= gun.min_range_nm &&
            range_nm <= gun.max_range_nm &&
            rated_against(ship, gun, target);
    }

    // A gun whose record requires a director needs one that is radiating and covers the target.
    static bool gun_has_director(const Entity& ship, const WeaponInventoryItem& gun, double range_nm) {
        return !gun.director_required ||
            game_fire_control::has_compatible_director(ship, gun.director_roles, range_nm);
    }

    void fire_gun_salvo(Entity& ship, Entity& enemy, WeaponInventoryItem& weapon,
                        double d, bool auto_triggered) {
        enemy.low.under_fire_sec = sim_time;
        if (ship.cannot_fire() || weapon.mounts_left <= 0) {
            if (!auto_triggered) reject_out_of_action(ship, weapon);
            return;
        }
        if (weapon.quantity < weapon.rounds_per_salvo || weapon.rounds_per_salvo <= 0) return;
        weapon.cooldown_sec = std::max(0.0, weapon.reload_sec);
        const double caliber = gun_number(weapon, "caliber_mm");
        ship.show_flash(caliber >= 75.0 ? 3 : 2, sim_time);
        if (enemy.vertical.domain != OperatingDomain::Air) {
            fire_surface_salvo(ship, enemy, weapon, d, auto_triggered);
            enemy.shelled_sec = sim_time;
            return;
        }
        // Aircraft: one mount, with the game's own hit chance.
        weapon.spend(weapon.rounds_per_salvo, relative_bearing(ship, enemy.id).value_or(0.0));
        ship.record_magazine_expenditure(weapon.magazine_id, weapon.rounds_per_salvo);
        if (weapon.catalogue_id == ship.gun_catalogue_id) ship.gun_ammo = weapon.quantity; // Compatibility/display adapter.
        if (weapon.director_required) mark_director_guiding(ship, weapon.director_roles, d);
        enemy.shelled_sec = sim_time;
        const double range = weapon.max_range_nm;
        const double hit_prob = std::clamp(0.35 + (range > 0.0 ? 1.0 - d / (range * 1.25) : -1.0) * 0.50, 0.25, 0.85);
        const bool hit = defence_roll(ship) <= hit_prob;
        log_event("GUNFIRE %s%s: [%s] %s %s %s at %.1f nm (Ammo: %d)", hit ? "HIT" : "MISS",
                  auto_triggered ? " [AUTO]" : "", side_str(ship.side), weapon.name.c_str(),
                  hit ? "scored direct hits on" : "bracketed", enemy.name, d, weapon.quantity);
        report_gunfire(ship, enemy, caliber, d, hit);
        if (!hit) return;
        game_critical_hits::Source source{game_critical_hits::Cause::Gun, weapon.damage_dp, caliber};
        source.penetration_cm = game_armor::shell(caliber, range > 0.0 ? d / range : 0.0).belt_cm;
        apply_hull_damage(enemy, game_damage::gun_burst_damage(weapon.gun_damage, d, weapon.reload_sec), weapon.name.c_str(), source);
    }

    bool launch_single_missile(Entity& ship, Entity& enemy,
                                WeaponInventoryItem& weapon, bool auto_triggered,
                                TorpedoSpeed speed_order = TorpedoSpeed::Automatic, const WeaponPath& path = {}) {
        if (ship.cannot_fire() || weapon.mounts_left <= 0) {
            if (!auto_triggered) reject_out_of_action(ship, weapon);
            return false;
        }
        if (const auto kind = gr017_munition(weapon, enemy))
            return launch_gr017_weapon(ship, enemy, weapon, *kind, auto_triggered, speed_order, path);
        if (weapon.category != WeaponInventoryCategory::Missile || weapon.quantity <= 0 ||
            weapon.max_range_nm <= 0.0 || weapon.speed_kts <= 0.0) return false;
        if (auto_triggered && ship.unmanned.fitted) return false; // Harpoon V 2.5: no reaction fire.
        if (ship.vertical.depth_m > game_vertical_motion::MAX_MISSILE_LAUNCH_DEPTH_M) {
            if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s is too deep to fire missiles (%.0f m, limit %.0f m)",
                      side_str(ship.side), ship.name, ship.vertical.depth_m,
                      game_vertical_motion::MAX_MISSILE_LAUNCH_DEPTH_M);
            return false;
        }

        const FireControlQuality quality = side_fcs_quality(ship.side, enemy);
        const bool bearing_only = quality == FireControlQuality::BearingOnly && weapon.bearing_only_launch;
        const SideContact* contact = contact_for(ship.side, enemy.id);
        MissileLaunchSolution solution{};
        solution.origin_x_nm = ship.x_nm;
        solution.origin_y_nm = ship.y_nm;
        solution.launched_sec = sim_time;
        if (bearing_only) {
            // Decide only on what this side knows: refusing because of the
            // target's true domain or range would reveal it.
            if (contact->classified && contact->contact_type != "surface" &&
                contact->contact_type != "emitter") {
                if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s is not rated for a contact classified %s",
                          side_str(ship.side), weapon.name.c_str(), contact->contact_type.c_str());
                return false;
            }
            std::optional<game_missile_guidance::OwnBearing> bearing;
            if (const auto side = platform_contacts.find(ship.side); side != platform_contacts.end())
                if (const auto observer = side->second.find(ship.id); observer != side->second.end())
                    if (const auto custody = observer->second.find(enemy.id); custody != observer->second.end())
                        bearing = game_missile_guidance::own_bearing(custody->second, sim_time);
            if (!bearing) {
                if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s holds no current line of bearing of its own to this contact",
                          side_str(ship.side), ship.name);
                return false;
            }
            solution.bearing_only = true;
            solution.bearing_deg = bearing->degrees;
            solution.bearing_sigma_deg = bearing->sigma_deg;
        }

        const char* rated_for = target_domain(enemy);
        if (!bearing_only && !rated_against(ship, weapon, enemy)) {
            if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s is not rated for %s targets",
                      side_str(ship.side), weapon.name.c_str(), rated_for);
            return false;
        }

        const double d = contact_range_nm(ship.side, ship, enemy);
        if (!bearing_only && (quality < FireControlQuality::Positional ||
            d > weapon.surface_reach_nm() + 0.01)) return false;
        if (!bearing_only && d + 0.01 < weapon.min_range_nm) {
            if (!auto_triggered)
                log_event("LAUNCH REJECTED: [%s] %s is inside minimum range", side_str(ship.side), weapon.name.c_str());
            return false;
        }
        if (weapon.director_required &&
            !game_fire_control::has_compatible_director(ship, weapon.director_roles, d, relative_bearing(ship, enemy.id))) {
            std::string roles;
            for (const auto& role : weapon.director_roles) {
                if (!roles.empty()) roles += ", ";
                roles += role;
            }
            if (roles.empty()) roles = "director role not catalogued";
            if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s requires an active compatible fire-control director (%s)",
                      side_str(ship.side), weapon.name.c_str(), roles.c_str());
            return false;
        }
        const bool plotted = game_weapon_path::given(path);
        if (const auto refusal = plotted ? plan_path(ship, weapon, contact, path, weapon.speed_kts, weapon.surface_reach_nm(), solution)
                                         : arc_refusal(ship, weapon, enemy.id); !refusal.empty()) {
            if (!auto_triggered)
                log_event("LAUNCH REJECTED: [%s] %s %s", side_str(ship.side), weapon.name.c_str(), refusal.c_str());
            return false;
        }
        const MissileSeekerRuntime seeker = game_missile_guidance::seeker_from_catalogue(
            weapon.catalogue_attributes, weapon.max_range_nm);
        const auto reject = [&](const std::string& why) { // Only a player's order needs an answer; it reaches the side from here.
            if (!auto_triggered) log_event("LAUNCH REJECTED: [%s] %s %s", side_str(ship.side), weapon.name.c_str(), why.c_str());
            return false;
        };
        if (const char* low = low_launch_refusal(ship, weapon)) return reject(low);
        if (enemy.land_base && game_missile_guidance::has_modelled_seeker(seeker)) return reject("has a seeker that only finds ships");
        if (!bearing_only && !game_missile_guidance::has_modelled_seeker(seeker) && !within_radio_horizon(ship, enemy))
            return reject("must be steered, and the target is beyond the horizon");
        const auto pop_up = game_missile_flight::pop_up(weapon.catalogue_attributes); // GR-051.
        if (path.popup && pop_up == game_missile_flight::PopUp::None) return reject("cannot make a pop-up attack");
        if (weapon.director_required) mark_director_guiding(ship, weapon.director_roles, d);
        ship.show_flash(3, sim_time);
        if (ship.is_submarine) ship.make_launch_noise(6, sim_time); // A missile motor is Loud.

        weapon.spend(1, plotted ? solution.bearing_deg - ship.heading_deg : relative_bearing(ship, enemy.id).value_or(0.0));
        ship.record_magazine_expenditure(weapon.magazine_id, 1);
        // Keep the legacy primary/alternate quantities synchronized only as
        // compatibility fields; canonical inventory remains authoritative.
        if (weapon.catalogue_id == ship.weapon_catalogue_id) ship.ammo = weapon.quantity;
        if (weapon.catalogue_id == ship.alt_weapon_catalogue_id) ship.alt_ammo = weapon.quantity;

        Entity missile{};
        missile.id = next_id++;
        missile.side = ship.side;
        missile.is_missile = true;
        missile.vertical.domain = OperatingDomain::Air;
        // Launched missiles obey the radar/ESM horizon. Without authored data
        // use the existing Very Low game profile, matching the VLow assumption
        // in point defence; weapon records may set flight_altitude_m.
        missile.vertical.ordered_elevation_m = weapon.flight_altitude_m.value_or(game_horizon_catalog.height_m(GameHorizonCategory::VeryLow));
        missile.vertical.altitude_m = ship.vertical.domain == OperatingDomain::Air ? launch_height_m(ship)
            : std::min(launch_height_m(ship), *missile.vertical.ordered_elevation_m);
        missile.contact_type = "unknown_missile";
        missile.radar_active = false;
        missile.missile_seeker = seeker;
        missile.radar_signature = weapon.radar_signature;
        std::snprintf(missile.name, sizeof(missile.name), "%s", weapon.name.c_str());
        missile.x_nm = ship.x_nm;
        missile.y_nm = ship.y_nm;
        missile.speed_kts = weapon.speed_kts;
        missile.missile_damage_dp = static_cast<int>(std::lround(weapon.damage_dp));
        missile.munition.penetration_cm = weapon.payload.penetration_cm;
        missile.fuel_remaining_nm = weapon.surface_reach_nm();
        missile.missile_initial_fuel_nm = missile.fuel_remaining_nm;
        missile.missile_launcher_id = ship.id;
        missile.fired_at_id = enemy.id;
        const auto maneuver = weapon.catalogue_attributes.value("terminal_maneuver", std::string{});
        missile.maneuver = maneuver == "weaving" ? game_point_defense::Maneuver::Weaving
            : maneuver == "none" ? game_point_defense::Maneuver::None : game_point_defense::Maneuver::Unknown;
        missile.popup = path.popup || pop_up == game_missile_flight::PopUp::Always;
        if (game_missile_guidance::has_modelled_seeker(missile.missile_seeker)) {
            // The missile takes the launch solution, never the target entity.
            missile.missile_guidance = MissileGuidance::Midcourse;
            missile.missile_enable_distance_nm = std::max(2.0, weapon.min_range_nm);
            missile.missile_terminal_speed_kts = weapon.terminal_speed_kts;
            missile.missile_terminal_altitude_m = weapon.terminal_altitude_m
                ? *weapon.terminal_altitude_m
                : game_horizon_catalog.height_m(GameHorizonCategory::VeryLow);
            if (!bearing_only) solution.sigma_nm = contact->uncertainty_major_nm;
            if (!bearing_only && !plotted) {
                std::tie(solution.aim_x_nm, solution.aim_y_nm) = game_missile_guidance::predicted_aim_point(
                    ship.x_nm, ship.y_nm, contact->estimated_x_nm, contact->estimated_y_nm,
                    contact->motion_known, contact->estimated_heading_deg,
                    contact->estimated_speed_kts, weapon.speed_kts);
                solution.bearing_deg = std::fmod(std::atan2(solution.aim_x_nm - ship.x_nm,
                    solution.aim_y_nm - ship.y_nm) / game_esm::rad + 360.0, 360.0);
            }
            missile.missile_launch = solution;
            missile.heading_deg = solution.bearing_deg;
            missile.update_missile_seeker_emission(game_missile_guidance::activation_distance(
                solution, missile.x_nm, missile.y_nm, 0.0, missile.missile_enable_distance_nm));
        } else {
            missile.target_id = enemy.id;
            missile.munition.infrared = weapon.payload.infrared;
            if (!steer_by_command(missile, 0.0)) {
                missile.missile_launch.aim_x_nm = contact->estimated_x_nm;
                missile.missile_launch.aim_y_nm = contact->estimated_y_nm;
                missile.heading_deg = heading_to(missile, contact->estimated_x_nm, contact->estimated_y_nm);
            }
            missile.update_missile_seeker_emission(d);
        }
        entities.push_back(missile);
        if (bearing_only) {
            log_event("LAUNCH: [%s] %s fired #%u %s down bearing %03.0f at #%u %s (bearing-only, Ammo left: %d)",
                      side_str(ship.side), ship.name, missile.id, missile.name, solution.bearing_deg,
                      enemy.id, enemy.name, weapon.quantity);
            char safe[384]{};
            std::snprintf(safe, sizeof(safe),
                          "[T+%06.1fs] LAUNCH: [%s] %s fired %s down bearing %03.0f at %s (range unknown; seeker searches from %.0f nm, Ammo left: %d)",
                          sim_time, side_str(ship.side), ship.name, missile.name, solution.bearing_deg,
                          contact_designators.format(contact->contact_type, contact->track_number).c_str(),
                          missile.missile_enable_distance_nm, weapon.quantity);
            queue_side_event(ship.side, safe);
            return true;
        }
        log_event("LAUNCH%s: [%s] %s fired #%u %s at #%u %s (Range: %.1f nm, Ammo left: %d)",
                  auto_triggered ? " [AUTO]" : "", side_str(ship.side), ship.name,
                  missile.id, missile.name, enemy.id, enemy.name, d, weapon.quantity);
        const SideContact* observed_target = contact_for(ship.side, enemy.id);
        const std::string designation = observed_target
            ? contact_designators.format(observed_target->contact_type, observed_target->track_number)
            : "CONTACT-UNKNOWN";
        char safe_launch[384]{};
        std::snprintf(safe_launch, sizeof(safe_launch),
                      "[T+%06.1fs] LAUNCH%s: [%s] %s fired %s at %s (Est Range: %.1f nm%s, Ammo left: %d)",
                      sim_time, auto_triggered ? " [AUTO]" : "", side_str(ship.side),
                      ship.name, missile.name, designation.c_str(), d, by_way_of(solution).c_str(), weapon.quantity);
        queue_side_event(ship.side, safe_launch);
        return true;
    }

    void evaluate_defense_doctrine(Entity& ship) {
        if (!ship.alive || ship.is_missile) return;
        if (ship.doctrine.self_defense() == DoctrinePosture::Hold) return;

        evaluate_missile_defense(ship);

        if (ship.doctrine[DoctrineField::AutoChaff] && ship.chaff_timer_sec <= 0.0) {
            const double chaff_trigger_nm =
                (ship.doctrine.self_defense() == DoctrinePosture::Free) ? 4.0 : 3.0;

            for (const auto& m : entities) {
                if (!m.alive || m.side == ship.side) continue;
                const SideContact* contact = contact_for(ship.side, m.id);
                if (!contact || !game_auto_classification::is_missile(contact->contact_type) ||
                    sim_time - contact->last_evidence_sec > game_weapon_employment::SAM_TRACK_MAX_AGE_SEC) continue;
                // A seeker heard without a range is reason enough when defending freely.
                const bool near = is_positional(contact->kind)
                    ? game_auto_classification::is_vampire(contact->contact_type) &&
                        contact_range_nm(ship.side, ship, m) <= chaff_trigger_nm
                    : ship.doctrine.self_defense() == DoctrinePosture::Free && platform_bearing(ship, m.id).has_value();
                if (near) {
                    if (try_deploy_chaff(ship, true, true)) {
                        break;
                    }
                }
            }
        }
    }

    // Position error the weapon can absorb.
    static double weapon_tolerance_nm(const WeaponInventoryItem& weapon) {
        if (weapon.category == WeaponInventoryCategory::Gun) return game_doctrine::GUN_TOLERANCE_NM;
        if (weapon.surface_to_air) return game_doctrine::SAM_TOLERANCE_NM;
        return weapon.category == WeaponInventoryCategory::Torpedo || weapon.payload.payload_damage_dp > 0.0
            ? game_doctrine::TORPEDO_TOLERANCE_NM : game_doctrine::HOMING_MISSILE_TOLERANCE_NM;
    }

    // GR-029: signs of an attack that the unit itself can see, and the radar order they trigger.
    void answer_attack(Entity& ship) {
        const double hit = std::max(ship.struck_sec, ship.shelled_sec);
        bool attacked = hit >= 0.0 && hit >= sim_time - 1.0;
        const auto& contacts = ship.side == Side::Blue ? blue_contacts : ship.side == Side::Red ? red_contacts : neutral_contacts;
        for (const auto& [id, contact] : contacts) {
            if (attacked) break;
            if (!game_auto_classification::is_vampire(contact.contact_type) ||
                sim_time - contact.last_evidence_sec > game_auto_classification::EVIDENCE_AGE_SEC) continue;
            attacked = is_positional(contact.kind)
                ? std::hypot(contact.estimated_x_nm - ship.x_nm, contact.estimated_y_nm - ship.y_nm) <= game_doctrine::ATTACK_WARNING_NM
                : platform_bearing(ship, id).has_value();
        }
        // Radars are no help against a torpedo, but the ship may still shoot back.
        const bool torpedo = !attacked && std::any_of(contacts.begin(), contacts.end(), [&](const auto& entry) {
            const SideContact& contact = entry.second;
            if (contact.contact_type != "torpedo" || sim_time - contact.last_evidence_sec > game_auto_classification::EVIDENCE_AGE_SEC) return false;
            return is_positional(contact.kind)
                ? std::hypot(contact.estimated_x_nm - ship.x_nm, contact.estimated_y_nm - ship.y_nm) <= game_doctrine::TORPEDO_WARNING_NM
                : platform_bearing(ship, entry.first).has_value();
        });
        if (attacked || torpedo) {
            const bool begins = ship.return_fire_sec < 0.0 || sim_time - ship.return_fire_sec > game_doctrine::ATTACK_OVER_SEC;
            ship.return_fire_sec = sim_time;
            if (begins && ship.doctrine[DoctrineField::ReturnFire])
                side_weapon_event(ship.side, std::string("DOCTRINE: ") + ship.name + " is under attack; returning fire at hostile contacts");
        }
        // The exception ends with the attack; then the unit's EMCON applies again.
        if (!attacked && ship.radar_alarm && sim_time - ship.attacked_sec > game_doctrine::ATTACK_OVER_SEC) {
            // Radars somebody has set one by one keep that, from during the attack or before it.
            set_radar_emcon(ship, static_cast<EmconMode>(ship.doctrine[DoctrineField::Radar]), false);
            for (auto& radar : ship.radars) if (!radar.mode_overridden && radar.own_mode_before_alarm) {
                radar.operating_mode = *radar.own_mode_before_alarm;
                radar.active_emitting = radar.operating_mode == EmconMode::Active && !ship.radar_damaged;
                radar.mode_overridden = true;
            }
            side_weapon_event(ship.side, std::string("EMCON: ") + ship.name + ": attack over, radars as ordered");
        }
        if (!attacked) return;
        const bool new_attack = ship.attacked_sec < 0.0 || sim_time - ship.attacked_sec > game_doctrine::ATTACK_OVER_SEC;
        ship.attacked_sec = sim_time;
        // Once for each attack, so the player can still order silence.
        if (!new_attack || !ship.doctrine[DoctrineField::RadarWhenAttacked] || ship.radar_damaged || ship.radars.empty() ||
            !ship.vertical.electromagnetic_exposed()) return;
        ship.radar_alarm = ship.doctrine[DoctrineField::Radar] != static_cast<uint8_t>(EmconMode::Active);
        ship.emcon_mode = EmconMode::Active;
        ship.radar_active = true;
        for (auto& radar : ship.radars) {
            radar.own_mode_before_alarm = radar.mode_overridden ? std::optional(radar.operating_mode) : std::nullopt;
            radar.mode_overridden = false;
            radar.operating_mode = EmconMode::Active;
            radar.active_emitting = true;
        }
        side_weapon_event(ship.side, std::string("EMCON: ") + ship.name + " is under attack; radars on");
    }

    // GR-029: an attack on one is answered by every unit of the side in the same fight whose own rules say so.
    bool may_return_fire(const Entity& ship) const {
        if (!ship.doctrine[DoctrineField::ReturnFire]) return false;
        const auto attacked = [&](const Entity& e) {
            return e.return_fire_sec >= 0.0 && sim_time - e.return_fire_sec <= game_doctrine::ATTACK_OVER_SEC;
        };
        if (attacked(ship)) return true;
        return std::any_of(entities.begin(), entities.end(), [&](const Entity& e) {
            return e.side == ship.side && !e.is_missile && attacked(e) && distance(e, ship) <= game_doctrine::SAME_FIGHT_NM;
        });
    }

    // Could a homing weapon find somebody else near the target? Uses the side's
    // own picture: anyone not known to be hostile counts.
    bool bystander_near(const Entity& ship, uint32_t target_id, const SideContact& target, double range_nm, double weapon_speed_kts) const {
        const double hours = weapon_speed_kts > 0.0 ? range_nm / weapon_speed_kts : 0.0;
        const auto near = [&](double x, double y, double speed) {
            return std::hypot(x - target.estimated_x_nm, y - target.estimated_y_nm) <=
                game_doctrine::bystander_distance_nm(target.uncertainty_major_nm, speed, hours);
        };
        for (const Entity& e : entities)
            if (e.alive && !e.is_missile && e.side == ship.side && e.id != ship.id && !e.is_submarine && !e.land_base && !e.vertical.altitude_m &&
                near(e.x_nm, e.y_nm, e.speed_kts)) return true;
        const auto& contacts = ship.side == Side::Blue ? blue_contacts : ship.side == Side::Red ? red_contacts : neutral_contacts;
        return std::any_of(contacts.begin(), contacts.end(), [&](const auto& entry) {
            const SideContact& c = entry.second;
            if (entry.first == target_id || c.affiliation == ContactAffiliation::Hostile || !is_positional(c.kind) ||
                game_auto_classification::is_missile(c.contact_type) || c.contact_type == "torpedo" || c.contact_type == "air" || c.contact_type == "land" ||
                c.contact_type == "subsurface") return false;
            return near(c.estimated_x_nm, c.estimated_y_nm, c.motion_known ? c.estimated_speed_kts : 20.0);
        });
    }

    // GR-029: who may be engaged depends on what the side knows, never on the truth.
    void evaluate_offense_doctrine(Entity& ship) {
        if (!ship.alive || ship.is_missile) return;
        const bool return_fire = may_return_fire(ship);
        Doctrine rules = ship.doctrine;
        if (ship.fire_held) rules[DoctrineField::WeaponsSurface] = static_cast<uint8_t>(WeaponControlStatus::Hold);
        struct Candidate {
            Entity* target;
            const SideContact* contact;
            game_doctrine::TargetKind kind;
            double range;
        };
        std::vector<Candidate> candidates;
        for (auto& target : entities) {
            if (!target.alive || target.side == ship.side || target.land_base) continue; // GR-052: bases only by order.
            const SideContact* contact = contact_for(ship.side, target.id);
            // Weapon release requires a side-owned positional solution.
            if (!contact || side_fcs_quality(ship.side, target) < FireControlQuality::Positional) continue;
            const auto permission = game_doctrine::may_engage(rules, *contact, return_fire);
            if (!permission.allowed) continue;
            candidates.push_back({&target, contact, permission.kind, contact_range_nm(ship.side, ship, target)});
        }
        if (candidates.empty()) return;
        // GR-029: a ship that is itself under attack does not wait for a hostile ship to come closer.
        const bool answers_far = ship.doctrine[DoctrineField::ReturnFire] && ship.contact_type == "surface" &&
            ship.return_fire_sec >= 0.0 && sim_time - ship.return_fire_sec <= game_doctrine::ATTACK_OVER_SEC;

        // Contacts known to be hostile first, then the closest.
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            const bool hostile_a = a.contact->affiliation == ContactAffiliation::Hostile;
            const bool hostile_b = b.contact->affiliation == ContactAffiliation::Hostile;
            return hostile_a != hostile_b ? hostile_a : a.range < b.range;
        });
        // A weapon must suit the target as it is believed to be, and as it is:
        // the launch itself would fail otherwise.
        const auto suits = [&](const Candidate& candidate, const WeaponInventoryItem& weapon) {
            const char* believed = game_doctrine::domain_name(candidate.kind);
            return std::string(believed) == domain_name(candidate.target->vertical.domain) &&
                game_weapon_employment::lists(weapon.target_domains, believed) &&
                game_doctrine::position_good_enough(ship.doctrine, *candidate.contact, weapon_tolerance_nm(weapon));
        };

        if (ship.doctrine[DoctrineField::AutoGuns])
            for (auto& gun : ship.weapon_inventory) { // GR-069: each kind of gun picks its own target.
                if (gun.category != WeaponInventoryCategory::Gun || gun.cooldown_sec > 0.0) continue;
                const auto candidate = std::find_if(candidates.begin(), candidates.end(), [&](const Candidate& c) {
                    return c.target->alive && !c.target->is_missile && suits(c, gun) && gun_can_fire_at(ship, gun, *c.target, c.range) &&
                        !gun_held_back(ship, gun, *c.target, c.range);
                });
                if (candidate != candidates.end()) fire_gun_salvo(ship, *candidate->target, gun, candidate->range, true);
            }

        if (ship.salvo_cooldown_sec > 0.0) return;
        const int reserve = ship.doctrine[DoctrineField::MissileReserve];
        for (const auto& candidate : candidates) {
            Entity& target = *candidate.target;
            const int salvo_size = game_doctrine::rounds(ship.doctrine, candidate.kind);
            double range_fraction = game_doctrine::range_fraction(ship.doctrine, candidate.kind);
            if (answers_far && candidate.kind == game_doctrine::TargetKind::Surface && candidate.contact->affiliation == ContactAffiliation::Hostile)
                range_fraction = std::max(range_fraction, game_doctrine::range_fraction(Doctrine{}, candidate.kind));
            int fired = 0;
            for (auto& weapon : ship.weapon_inventory) {
                if (weapon.category == WeaponInventoryCategory::Gun ||
                    !weapon.supported_by_current_employment_model ||
                    weapon.quantity <= reserve || weapon.max_range_nm <= 0.0 || !suits(candidate, weapon)) continue;
                const bool straight = weapon.payload.straight; // GR-072: aimed at where the target will be, so that must be known.
                if (straight && (!candidate.contact->motion_known ||
                    !game_doctrine::position_good_enough(ship.doctrine, *candidate.contact, game_straight_torpedo::AUTOMATIC_TOLERANCE_NM))) continue;
                // A torpedo with several speeds is fired automatically only where its fast one gets there:
                // a target that is awake outruns the others.
                const bool at_air = weapon.surface_to_air && candidate.kind == game_doctrine::TargetKind::Air;
                const double reach = at_air ? air_launch_limit_nm(ship, weapon, *candidate.contact)
                    : weapon.payload.fast.range_nm > 0.0 && !straight ? weapon.payload.fast.range_nm : candidate.kind == game_doctrine::TargetKind::Air ? weapon.max_range_nm : weapon.surface_reach_nm(); // GR-072 has its own limit.
                if (candidate.range > reach * range_fraction + 0.01 ||
                    !(at_air ? gets_there(ship, *candidate.contact, weapon.speed_kts, air_run_nm(ship, weapon) + 0.01)
                             : gets_there(ship, *candidate.contact, weapon))) continue;
                // Nobody ordered this shot, so it must not endanger others, unless on Free.
                if (rules[game_doctrine::control_for(candidate.kind)] != static_cast<uint8_t>(WeaponControlStatus::Free) &&
                    candidate.kind != game_doctrine::TargetKind::Air && !straight && // It looks along its lane instead.
                    bystander_near(ship, target.id, *candidate.contact, candidate.range, weapon.speed_kts)) continue;
                if (const auto kind = gr017_munition(weapon, target)) {
                    // One weapon type per target, topped up to the salvo size.
                    // SAMs are kept for air targets unless ordered manually.
                    if (*kind == Munition::Sam && candidate.kind != game_doctrine::TargetKind::Air) continue;
                    // Each ship fires its own spreads; most of one will miss.
                    if (straight ? std::count_if(entities.begin(), entities.end(), [&](const Entity& e) {
                            return e.alive && e.is_missile && e.missile_launcher_id == ship.id && e.munition.straight && e.munition.intended_target_id == target.id; }) >= salvo_size
                        : weapons_in_flight(ship.side, target.id) >= salvo_size) { if (straight) continue; break; }
                    if (launch_gr017_weapon(ship, target, weapon, *kind, true)) { ++fired; break; }
                    continue;
                }
                if (target.is_missile) continue;
                const int rounds = std::min(salvo_size, weapon.quantity - reserve);
                for (int n = 0; n < rounds; ++n)
                    if (launch_single_missile(ship, target, weapon, true)) ++fired;
            }
            if (fired > 0) {
                ship.salvo_cooldown_sec = 20.0;
                break;
            }
        }
    }

    std::map<Side, int> satellite_links; // GR-043: how many vehicles can use one at a time. No entry, no limit.

    // GR-043. Whether a jammer of another side drowns what `receiver` should hear from `sender_nm` away.
    bool link_drowned(const Entity& receiver, double sender_nm) const {
        return std::any_of(entities.begin(), entities.end(), [&](const Entity& jammer) {
            return jamming(jammer) && jammer.side != receiver.side &&
                game_unmanned::drowned(distance(jammer, receiver), sender_nm, jammer.link_jammer.reach_ratio) &&
                distance(jammer, receiver) <= evaluate_detection_environment(jammer, receiver).horizon_nm;
        });
    }

    bool jamming(const Entity& e) const {
        return e.link_jammer.fitted && e.link_jammer.on && e.alive && !e.damage.power_out && !e.damage.abandoned() && !e.submerged();
    }

    bool navigation_jammed(const Entity& e) const {
        return std::any_of(entities.begin(), entities.end(), [&](const Entity& jammer) {
            return jamming(jammer) && jammer.side != e.side && distance(jammer, e) <= jammer.link_jammer.navigation_nm &&
                distance(jammer, e) <= evaluate_detection_environment(jammer, e).horizon_nm;
        });
    }

    struct LinkCheck { game_unmanned::Link via = game_unmanned::Link::None; bool jammed = false; };
    LinkCheck check_link(const Entity& e) const {
        using game_unmanned::Link;
        const auto& u = e.unmanned;
        LinkCheck result;
        const Entity* controller = nullptr;
        double range = 0.0;
        if (!u.shore) {
            const auto found = std::find_if(entities.begin(), entities.end(), [&](const Entity& o) { return o.id == u.controller_id; });
            if (found == entities.end() || !found->alive || found->damage.power_out || found->damage.abandoned()) return result;
            controller = &*found;
            range = distance(*controller, e);
        }
        const bool radio = e.radio_up() && (!controller || controller->radio_up()) &&
            (!e.submerged() || (e.vertical.mast_exposed_sec >= game_unmanned::MAST_UP_SEC && sim_time >= u.radio_from_sec));
        if (radio && controller && range <= u.range_nm && range <= evaluate_detection_environment(*controller, e).horizon_nm) {
            // Orders are drowned at the vehicle, reports at the ship.
            result.jammed = link_drowned(e, range) || link_drowned(*controller, range);
            if (!result.jammed) { result.via = Link::LineOfSight; return result; }
        }
        if (radio && u.satellite) {
            const auto limit = satellite_links.find(e.side);
            const auto in_use = std::count_if(entities.begin(), entities.end(), [&](const Entity& o) {
                return o.id != e.id && o.alive && o.side == e.side && o.unmanned.fitted && o.unmanned.via == Link::Satellite; });
            if (limit == satellite_links.end() || in_use < limit->second) { result.via = Link::Satellite; return result; }
        }
        if (controller && u.acoustic_nm > 0.0 && range <= u.acoustic_nm) result.via = Link::Acoustic;
        return result;
    }
    bool control_link(const Entity& e) const { return check_link(e).via != game_unmanned::Link::None; }

    // Whether the operator can steer it now. If not, the order waits for the operator.
    bool steer_unmanned(Entity& e, const CommandPacket& cmd) {
        auto& u = e.unmanned;
        if (u.direct) return true;
        const double course = u.waiting ? u.waiting->target_heading_deg : e.ordered_heading_deg.value_or(e.heading_deg);
        const double speed = u.waiting ? u.waiting->target_speed_kts : e.ordered_speed_kts.value_or(e.speed_kts);
        const double height = u.waiting && u.waiting->set_elevation ? u.waiting->target_elevation_m
            : e.vertical.ordered_elevation_m.value_or(game_vertical_motion::elevation_m(e.vertical));
        const bool turning = (cmd.new_course || e.route.empty()) && std::abs(std::remainder(cmd.target_heading_deg - course, 360.0)) > 0.6;
        const bool climbing = cmd.set_elevation && std::abs(cmd.target_elevation_m - height) > 1.0;
        if (!turning && !climbing && std::abs(cmd.target_speed_kts - speed) <= 0.6) return false;
        for (const auto& other : entities)
            if (other.id != e.id && other.alive && other.unmanned.fitted && !u.shore && other.unmanned.controller_id == u.controller_id &&
                other.unmanned.direct_at_sec >= 0.0) {
                if (!unattended.contains(e.side)) tell_damage(e, "HELM", std::string("the operator is busy taking over ") + other.name);
                return false;
            }
        for (auto& other : entities)
            if (other.id != e.id && other.unmanned.fitted && !u.shore && other.unmanned.controller_id == u.controller_id && other.unmanned.direct) {
                other.unmanned.direct = false;
                tell_damage(other, "HELM", "now flies by itself");
            }
        CommandPacket order{};
        order.controlled_id = e.id;
        order.target_heading_deg = turning ? cmd.target_heading_deg : static_cast<float>(course);
        order.target_speed_kts = cmd.target_speed_kts;
        order.new_course = turning || (u.waiting && u.waiting->new_course);
        if (climbing || (u.waiting && u.waiting->set_elevation)) {
            order.set_elevation = 1;
            order.target_elevation_m = climbing ? cmd.target_elevation_m : u.waiting->target_elevation_m;
        }
        u.waiting = order;
        if (u.direct_at_sec < 0.0) {
            u.direct_at_sec = sim_time + game_unmanned::TAKE_OVER_SEC;
            tell_damage(e, "HELM", "operator takes over in 3 min");
        }
        return false;
    }

    static void steer_vehicle(Entity& e, double course) {
        if (e.steers_gradually()) e.ordered_heading_deg = course; else e.heading_deg = course;
    }

    void come_up(Entity& e) {
        e.vertical.ordered_elevation_m = -game_vertical_motion::PERISCOPE_DEPTH_M;
        if (e.vertical.domain != OperatingDomain::Periscope) return;
        if (e.route.empty()) e.ordered_speed_kts = 0.0;
        if (e.speed_kts <= game_vertical_motion::MAX_MAST_SPEED_KTS) e.vertical.em_mast_deployed = true;
    }

    // Whether a signal from its controller would reach a submerged vehicle.
    const Entity* can_call_up(const Entity& e) const {
        if (!e.unmanned.fitted || !e.submerged() || e.unmanned.shore || !(e.unmanned.acoustic_nm > 0.0)) return nullptr;
        for (const auto& o : entities)
            if (o.id == e.unmanned.controller_id)
                return o.alive && !o.damage.power_out && !o.damage.abandoned() && distance(o, e) <= game_unmanned::CALL_NM ? &o : nullptr;
        return nullptr;
    }

    void call_up(Entity& e) {
        const Entity* controller = can_call_up(e);
        if (!controller || e.unmanned.coming_up) {
            tell_damage(e, "HELM", e.unmanned.coming_up ? "is already coming up" : "cannot be called: it must be submerged, within 20 nm of its ship");
            return;
        }
        find_by_id(controller->id)->acoustic_signal_until_sec = sim_time + game_unmanned::CALL_SIGNAL_SEC;
        e.unmanned.coming_up = true;
        e.unmanned.radio_from_sec = sim_time + (damage_die(e, 6) + damage_die(e, 6)) * game_unmanned::TURN_SEC;
        tell_damage(e, "HELM", "called by acoustic signal, answers in 6 to 36 min");
    }

    // Over the modem a vehicle reports one contact for three minutes, then the next one it holds.
    bool may_report(const Entity& vehicle, uint32_t target_id) const {
        const auto& u = vehicle.unmanned;
        if (u.via != game_unmanned::Link::Acoustic) return true;
        if (sim_time < u.reported_until_sec) return target_id == u.reported_id;
        return target_id > u.reported_id || sim_time >= u.reported_until_sec + 2.0 * game_unmanned::CHECK_SEC;
    }

    // Once a vehicle has a link that can carry them, it sends its records. What is fresh
    // enough for the plot goes there; all of it is told as text, newest first.
    void hand_over_records(Entity& e) {
        const auto found = drone_records.find(e.id);
        if (found == drone_records.end()) return;
        auto records = std::move(found->second);
        drone_records.erase(found);
        auto& logs = platform_contacts[e.side];
        std::vector<const PlatformContactRecord*> news;
        for (auto& [target_id, record] : records) {
            game_platform_knowledge::assess(record, contact_designators, entities, sim_time);
            if (sim_time - record.last_evidence_sec <= CONTACT_DROP_SEC) {
                game_sensor_evidence::FreshObservations noted;
                noted.radar = record.radar_observations; noted.passive_sonar = record.sonar_observations;
                noted.active_sonar = record.active_sonar_observations; noted.visual = record.visual_observations;
                noted.esm = record.esm_observations;
                if (record.best_sonar_classification.classification_level > 0) { // Kept apart from the newest sample.
                    auto& best = logs[e.id][target_id].best_sonar_classification;
                    if (record.best_sonar_classification.classification_level > best.classification_level) best = record.best_sonar_classification;
                }
                game_sensor_evidence::record_target(logs, target_id, noted);
            }
            const SideContact* held = contact_for(e.side, target_id);
            if (!held || (record.platform_identified && !held->platform_identified)) news.push_back(&record);
        }
        std::sort(news.begin(), news.end(), [](const auto* a, const auto* b) { return a->last_evidence_sec > b->last_evidence_sec; });
        const auto minutes = [&](double since) { return std::to_string(std::lround((sim_time - since) / 60.0)); };
        for (size_t i = 0; i < news.size() && i < game_unmanned::MAX_REPORT_LINES; ++i)
            tell_damage(e, "RECORD", describe_record(*news[i]) + ", " + minutes(news[i]->created_sec) + " to " + minutes(news[i]->last_evidence_sec) + " min ago");
        if (news.size() > game_unmanned::MAX_REPORT_LINES)
            tell_damage(e, "RECORD", "and " + std::to_string(news.size() - game_unmanned::MAX_REPORT_LINES) + " older contacts");
    }

    // Only what the vehicle's own sensors made out: what it was, and where from there.
    std::string describe_record(const PlatformContactRecord& record) const {
        const Entity* truth = record.platform_identified ? find_by_id(record.target_id) : nullptr;
        std::string text = truth ? truth->name : record.contact_type == "surface" ? "a ship" : record.contact_type == "subsurface" ? "a submarine"
            : record.contact_type == "air" ? "an aircraft" : record.contact_type == "torpedo" ? "a torpedo" : "an unknown contact";
        double newest = -1.0, bearing = 0.0, range = -1.0, x = 0.0, y = 0.0;
        const auto take = [&](double time, double bearing_deg, double range_nm, double from_x, double from_y) {
            if (time < newest || (time == newest && range_nm < 0.0)) return;
            newest = time; bearing = bearing_deg; range = range_nm; x = from_x; y = from_y;
        };
        for (const auto& o : record.esm_observations) {
            take(o.measurement_time_sec >= 0.0 ? o.measurement_time_sec : o.time_sec, o.degrees, -1.0, o.x, o.y);
            if (!truth && o.emitter[0] && text.find(o.emitter.data()) == std::string::npos) text += std::string(" with ") + o.emitter.data();
        }
        const auto sonar = [&](const auto& list) { for (const auto& o : list) if (o.kind != SonarObservationKind::Presence)
            take(o.time_sec, o.measured_bearing_deg, o.kind == SonarObservationKind::BearingRange || o.kind == SonarObservationKind::ActiveEcho ? o.measured_range_nm : -1.0, o.observer_x_nm, o.observer_y_nm); };
        sonar(record.sonar_observations); sonar(record.active_sonar_observations);
        for (const auto& o : record.radar_observations) take(o.time_sec, o.measured_bearing_deg, o.measured_range_nm, o.observer_x_nm, o.observer_y_nm);
        for (const auto& o : record.visual_observations) take(o.time_sec, o.measured_bearing_deg, o.measured_range_nm, o.observer_x_nm, o.observer_y_nm);
        if (newest < 0.0) return text + ", no bearing";
        const double lon_nm = 60.0 * std::cos(map_center_lat * game_esm::rad);
        const auto angle = [](double value, char plus, char minus, int width) {
            const int tenths = static_cast<int>(std::lround(std::abs(value) * 600.0));
            char out[32]; std::snprintf(out, sizeof(out), "%0*d-%04.1f%c", width, tenths / 600, tenths % 600 / 10.0, value < 0.0 ? minus : plus);
            return std::string(out);
        };
        char where[96];
        if (range >= 0.0) std::snprintf(where, sizeof(where), ", last bearing %03.0f at %.1f nm from ", std::fmod(std::round(bearing), 360.0), range);
        else std::snprintf(where, sizeof(where), ", last bearing %03.0f from ", std::fmod(std::round(bearing), 360.0));
        return text + where + angle(map_center_lat + y / 60.0, 'N', 'S', 2) + " " +
            angle(std::remainder(map_center_lon + (std::abs(lon_nm) > 1e-6 ? x / lon_nm : 0.0), 360.0), 'E', 'W', 3);
    }

    void mind_unmanned(Entity& e) {
        auto& u = e.unmanned;
        if (!u.fitted) return;
        if (sim_time >= u.next_check_sec) {
            u.next_check_sec = sim_time + game_unmanned::CHECK_SEC;
            const auto checked = check_link(e);
            const bool link = checked.via != game_unmanned::Link::None;
            if (link && u.link && checked.via != u.via)
                tell_damage(e, "HELM", std::string("now controlled ") + game_unmanned::link_name(checked.via));
            u.via = checked.via; u.jammed = checked.jammed;
            if (link) if (const Entity* controller = find_by_id(u.controller_id)) { u.home_x = controller->x_nm; u.home_y = controller->y_nm; }
            if (u.link && !link) {
                if (u.direct && !e.is_submarine) e.route.clear(); // Losing touch is normal under water.
                u.direct = false; u.direct_at_sec = -1.0; u.waiting.reset();
                tell_damage(e, "HELM", std::string(u.jammed ? "control link jammed" : "control link lost") +
                    (!e.route.empty() ? ", goes on along its route" : e.is_submarine ? ", comes up to report in an hour" : ", returning"));
                u.check_in_sec = sim_time + game_unmanned::CHECK_IN_SEC;
            } else if (!u.link && link) tell_damage(e, "HELM", std::string("control link restored, ") + game_unmanned::link_name(checked.via));
            if (link && checked.via != game_unmanned::Link::Acoustic) u.coming_up = false;
            // It reports in when its route ends, or in time after its last contact.
            if (!link && e.is_submarine && !u.coming_up && e.route.empty() && (u.on_route || sim_time >= u.check_in_sec)) {
                u.coming_up = true;
                log_event("HELM: [%s] %s comes up to report", side_str(e.side), e.name); // Its side cannot know yet.
            }
            u.on_route = !e.route.empty();
            u.link = link;
            if (link && checked.via != game_unmanned::Link::Acoustic) hand_over_records(e);
            u.lost = !link && navigation_jammed(e);
        }
        if (u.coming_up) come_up(e);
        if (!u.link) {
            if (u.lost) { // It cannot tell where it is.
                if (sim_time < u.next_wander_sec) return;
                u.next_wander_sec = sim_time + game_unmanned::WANDER_SEC;
                steer_vehicle(e, 30.0 * (damage_die(e, 12) - 1));
                return;
            }
            if (e.route.empty() && !e.is_submarine)
                steer_vehicle(e, std::fmod(std::atan2(u.home_x - e.x_nm, u.home_y - e.y_nm) / game_esm::rad + 360.0, 360.0));
            return;
        }
        if (u.direct_at_sec < 0.0 || sim_time < u.direct_at_sec) return;
        u.direct = true; u.direct_at_sec = -1.0;
        tell_damage(e, "HELM", "under direct control");
        if (const auto order = std::exchange(u.waiting, std::nullopt)) apply_order_state(e.side, *order);
    }

    // Who controls each vehicle: the unit the scenario names, else the nearest ship.
    void assign_controllers() {
        std::map<uint32_t, int> minded;
        for (const bool named : {true, false})
            for (auto& e : entities) {
                auto& u = e.unmanned;
                if (!u.fitted || (u.controller_id != 0) != named) continue;
                if (u.shore) {
                    if (named) throw std::runtime_error(std::string(e.name) + ": is flown from ashore and takes no controller_id");
                    u.direct = true; u.home_x = e.x_nm; u.home_y = e.y_nm;
                    continue;
                }
                const Entity* best = nullptr;
                for (const auto& other : entities) {
                    if (other.side != e.side || !other.handles_as_ship() || (named && other.id != u.controller_id)) continue;
                    if (!named && minded[other.id] >= game_unmanned::MAX_VEHICLES) continue;
                    if (!best || distance(e, other) < distance(e, *best)) best = &other;
                }
                if (!best) throw std::runtime_error(std::string(e.name) + ": an unmanned vehicle needs a ship of its side to control it");
                if (++minded[best->id] > game_unmanned::MAX_VEHICLES)
                    throw std::runtime_error(std::string(best->name) + ": can control at most four unmanned vehicles");
                u.controller_id = best->id;
                u.direct = minded[best->id] == 1; // The operator starts with the first.
                u.home_x = best->x_nm; u.home_y = best->y_nm;
            }
        for (auto& e : entities) if (e.unmanned.fitted) {
            e.unmanned.via = check_link(e).via;
            if (e.unmanned.via == game_unmanned::Link::None) log_event("WARNING: %s starts without a control link", e.name);
        }
    }

    // GR-041. Sides without a player keep their own ships off the shore.
    std::set<Side> unattended;

    std::optional<double> shore_between(double x1, double y1, double x2, double y2) const {
        const double lon_nm = 60.0 * std::cos(map_center_lat * game_esm::rad);
        if (!coastline || std::abs(lon_nm) <= 1e-6) return std::nullopt;
        return coastline->shore_between(map_center_lat + y1 / 60.0, map_center_lon + x1 / lon_nm,
            map_center_lat + y2 / 60.0, map_center_lon + x2 / lon_nm);
    }

    // Distance to land on a course, at most reach.
    double sea_room_nm(double x, double y, double course_deg, double reach_nm) const {
        const double angle = course_deg * game_esm::rad;
        return reach_nm * shore_between(x, y, x + std::sin(angle) * reach_nm, y + std::cos(angle) * reach_nm).value_or(1.0);
    }

    // GR-046: the sea here. A scenario that names a depth means it for the whole sea.
    std::optional<DepthBand> water_at(double x_nm, double y_nm) const {
        if (sonar_conditions.water_depth_m > 0.0) return DepthBand{sonar_conditions.water_depth_m, sonar_conditions.water_depth_m};
        const double lon_nm = 60.0 * std::cos(map_center_lat * game_esm::rad);
        if (!sea_depths || std::abs(lon_nm) <= 1e-6) return std::nullopt;
        return sea_depths->at(map_center_lat + y_nm / 60.0, map_center_lon + x_nm / lon_nm);
    }
    // Zero where it is unknown, which counts as deep but gives no long sonar paths.
    double water_depth_m(double x_nm, double y_nm) const {
        const auto water = water_at(x_nm, y_nm);
        return water ? water->middle_m() : 0.0;
    }

    // The sonar rules know one depth. Between two places that is the shallower of the
    // two, and for the long paths the shallowest on the way.
    void set_water_between(game_sonar::Conditions& sonar, double x1, double y1, double x2, double y2) const {
        if (sonar_conditions.water_depth_m > 0.0 || !sea_depths) return;
        const double here = water_depth_m(x1, y1), there = water_depth_m(x2, y2);
        sonar.water_depth_m = here > 0.0 && there > 0.0 ? std::min(here, there) : std::max(here, there);
        sonar.path_depth_m = here > 0.0 && there > 0.0 ? sonar.water_depth_m : 0.0;
        if (sonar.path_depth_m < game_sea_floor::LONG_PATH_MIN_M) return;
        const double range = std::hypot(x2 - x1, y2 - y1);
        const int steps = std::min(game_sea_floor::MAX_SAMPLES, static_cast<int>(range / game_sea_floor::SAMPLE_NM));
        for (int i = 1; i < steps && sonar.path_depth_m >= game_sea_floor::LONG_PATH_MIN_M; ++i)
            sonar.path_depth_m = std::min(sonar.path_depth_m, water_depth_m(x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps));
    }

    // Boats that the scenario placed below the real sea floor start above it.
    void use_sea_depths(std::shared_ptr<const SeaDepths> map) {
        sea_depths = std::move(map);
        for (auto& e : entities) {
            if (!e.is_submarine) continue;
            mind_sea_floor(e, false);
            const double deepest = -e.vertical_limits.min_elevation_m;
            if (e.vertical.depth_m <= deepest) continue;
            log_event("WARNING: %s starts at %.0f m instead of %.0f m, the sea is no deeper there", e.name, deepest, e.vertical.depth_m);
            e.vertical.depth_m = deepest;
            e.vertical.domain = game_vertical_motion::domain_at_depth(deepest);
            e.vertical.ordered_elevation_m = -deepest;
        }
    }

    // Keeps a submarine off the bottom, here and a little way ahead.
    void mind_sea_floor(Entity& e, bool under_way = true) {
        if (!e.is_submarine || !e.vertical_limits.controllable || sonar_conditions.water_depth_m > 0.0 || !sea_depths) return;
        double deepest = e.hull_depth_m;
        const double way = e.course_made_good_deg() * game_esm::rad;
        for (const double nm : {0.0, 0.5, 1.0}) {
            if (nm > 0.0 && e.speed_kts < 0.5) break;
            if (const auto water = water_at(e.x_nm + std::sin(way) * nm, e.y_nm + std::cos(way) * nm))
                deepest = std::min(deepest, game_vertical_motion::deepest_above_bottom(std::max(0.1, water->from_m), e.small_boat));
        }
        e.vertical_limits.min_elevation_m = -deepest;
        if (!under_way) return;
        const bool too_deep = e.vertical.depth_m > deepest + 0.5;
        if (too_deep && !e.vertical.ordered_elevation_m) e.vertical.ordered_elevation_m = -e.vertical.depth_m;
        if (too_deep && !e.shoal_reported)
            tell_damage(e, "HELM", deepest > 0.0 ? "shoal water, comes up to " + std::to_string(static_cast<int>(deepest)) + " m" : "too shallow to stay submerged, surfacing");
        e.shoal_reported = too_deep;
    }

    // How far a vessel can go this way: to the shore, or for a submerged boat to
    // water it cannot stay submerged in.
    double room_nm(const Entity& e, double course_deg, double reach_nm) const {
        double room = sea_room_nm(e.x_nm, e.y_nm, course_deg, reach_nm);
        if (!e.submerged() || sonar_conditions.water_depth_m > 0.0 || !sea_depths) return room;
        const double way = course_deg * game_esm::rad;
        for (double nm = 0.5; nm < room; nm += 0.5) {
            const auto water = water_at(e.x_nm + std::sin(way) * nm, e.y_nm + std::cos(way) * nm);
            if (water && game_vertical_motion::deepest_above_bottom(std::max(0.1, water->from_m), e.small_boat) <= 0.0) return nm;
        }
        return room;
    }

    // Any order to move, by whoever gives it, starts the engines.
    void get_underway(Entity& e) {
        if (e.readiness == game_underway::Readiness::Ready) return;
        if (e.underway_at_sec < 0.0) {
            if (e.ordered_speed_kts.value_or(0.0) == 0.0) return;
            const double wait = game_underway::time_sec(e.acoustic_propulsion_type, e.readiness, e.hull().size,
                [&](int sides) { return damage_die(e, sides); });
            e.underway_at_sec = sim_time + wait;
            tell_damage(e, "HELM", "getting underway, engines ready in about " + std::to_string(std::max(1, static_cast<int>(std::lround(wait / 60.0)))) + " min");
        }
        if (sim_time < e.underway_at_sec) return;
        e.readiness = game_underway::Readiness::Ready;
        e.underway_at_sec = -1.0;
        tell_damage(e, "HELM", "engines ready");
    }

    void keep_lookout(Entity& e) {
        namespace ground = game_grounding;
        if ((!coastline && !sea_depths) || !e.handles_as_ship()) return;
        if (e.aground_until_sec >= 0.0) {
            if (sim_time < e.aground_until_sec) return;
            e.aground_until_sec = -1.0;
            tell_damage(e, "HELM", "afloat again");
        }
        if (sim_time < e.next_lookout_sec) return;
        e.next_lookout_sec = sim_time + ground::LOOKOUT_SEC;
        const bool alone = unattended.contains(e.side) || e.vehicle_waits() || !e.following.empty() || e.computer_commanded; // Nobody at the helm to do it.
        const bool steers_clear = alone && !e.ramming_id && !e.damage.bridge_out && e.ordered_speed_kts.value_or(e.speed_kts) > 0.0;
        if (!steers_clear) {
            e.lookout_course_deg = -1.0; e.lookout_side = 0; e.lookout_limit_kts = 0.0; e.lookout_backing = false;
            if (alone || e.speed_kts < 1.0) return;
            const double reach = std::max(e.speed_kts * ground::WARNING_SEC / 3600.0, e.submerged() ? 2.0 : 0.0); // It rises from 1 nm.
            const double room = room_nm(e, e.course_made_good_deg(), reach);
            const bool near = room < reach;
            if (near && !e.land_reported)
                tell_damage(e, "HELM", (e.submerged() ? "land or shoal water ahead, " : "land ahead, ") + std::to_string(std::max(1, static_cast<int>(std::lround(room / e.speed_kts * 60.0)))) + " min");
            e.land_reported = near;
            return;
        }
        const double wanted = e.ordered_heading_deg.value_or(e.heading_deg);
        double reach = ground::lookout_nm(e.speed_kts);
        if (!e.route.empty()) // Land beyond the next point does not matter yet.
            reach = std::min(reach, std::max(1.0, std::hypot(e.route.front().x_nm - e.x_nm, e.route.front().y_nm - e.y_nm)));
        const double course = ground::clear_course(e.heading_deg, wanted, reach, e.lookout_side,
            [&](double way, double nm) { return room_nm(e, way, nm); });
        e.lookout_course_deg = e.lookout_side || course != wanted ? course : -1.0;
        const double ahead = room_nm(e, e.heading_deg, 3.0);
        const double astern = sea_room_nm(e.x_nm, e.y_nm, e.heading_deg + 180.0, 0.5);
        const bool must_turn = std::abs(game_ship_handling::turn_between(e.heading_deg, course)) > 10.0;
        e.lookout_backing = !e.is_submarine && must_turn && astern > 0.2 && ahead < (e.lookout_backing ? ground::BACKED_OFF_NM : ground::BACK_OFF_NM);
        e.lookout_limit_kts = ahead < 3.0 ? ground::safe_speed_kts(ahead) : 0.0;
    }

    // The last step took it from the water onto the shore.
    void meet_shore(Entity& e, double from_x, double from_y) {
        if (!coastline || !e.handles_as_ship() || (e.x_nm == from_x && e.y_nm == from_y) || !shore_between(from_x, from_y, e.x_nm, e.y_nm)) return;
        if (!ashore(e)) return; // One that started on land gets off it.
        e.x_nm = from_x; e.y_nm = from_y;
        const double speed = e.speed_kts;
        e.speed_kts = 0.0;
        e.aground_until_sec = sim_time + game_grounding::aground_sec(damage_die(e, 6), damage_die(e, 6));
        e.route.clear(); e.following.clear(); e.ramming_id = 0; e.lookout_course_deg = -1.0; e.lookout_backing = e.land_reported = false;
        if (!unattended.contains(e.side)) e.ordered_speed_kts = 0.0; // Not straight back onto the shore.
        tell_damage(e, "DAMAGE", "ran aground, about " + std::to_string(static_cast<int>((e.aground_until_sec - sim_time) / 60.0)) + " min to float free");
        apply_hull_damage(e, game_grounding::damage(damage_die(e, 6), speed), "Grounding", {game_critical_hits::Cause::Collision});
    }

    // Whether a ship or submarine is on land, as far as the coastline can tell.
    bool ashore(const Entity& e) const {
        if (!coastline || e.is_missile || e.land_base || e.vertical.domain == OperatingDomain::Air) return false;
        const double lon_nm = 60.0 * std::cos(map_center_lat * game_esm::rad);
        return std::abs(lon_nm) > 1e-6 && coastline->is_land(map_center_lat + e.y_nm / 60.0, map_center_lon + e.x_nm / lon_nm);
    }

    // Network receipt only stages a copy. State is changed at the next valid tick.
    static constexpr size_t MAX_PENDING_ORDERS = 512;
    size_t pending_order_count() const { return pending_orders.size() + planned_actions.size(); }
    // Ask for a repeatable game before loading its scenario. The seed is known only to the
    // server: whoever knows it could tell which handles belong together.
    void use_seed(uint64_t seed) { chosen_seed = seed; }
    uint64_t seed() const { return game_seed; }

    bool queue_command(Side side, const CommandPacket& cmd, uint64_t order_id = 0) {
        if (pending_orders.size() >= MAX_PENDING_ORDERS) return false;
        pending_orders.push_back({side, cmd, order_id});
        return true;
    }

    // Carries out what has been ordered, except for weapons and chaff: those wait for the next
    // step. A player's order is taken as soon as it arrives, so it makes no difference whether
    // time is standing still (GR-065).
    void take_orders() {
        std::deque<PendingOrder> orders;
        orders.swap(pending_orders);
        for (auto& order : orders) {
            listen(order);
            Entity* ship = apply_order_state(order.side, order.command);
            const bool waits = ship && (order.command.fire_missile || order.command.fire_gun || order.command.deploy_chaff);
            if (waits) answer.reset();
            else conclude(order);
            if (waits) {
                order.command.controlled_id = ship->id;
                planned_actions.push_back(order);
            }
        }
    }
    // GR-066: what players order goes through these three and is written down.
    bool give_order(Side side, const CommandPacket& cmd) {
        const Entity* unit = own_unit(side, cmd.torpedo_id ? cmd.torpedo_id : cmd.controlled_id);
        const bool for_all = cmd.doctrine_scope == DoctrineScope::Side || cmd.doctrine_scope == DoctrineScope::Mission;
        order_log::Before before;
        std::string weapon;
        if (unit) {
            before = {unit->ordered_heading_deg.value_or(unit->heading_deg), unit->ordered_speed_kts.value_or(unit->astern ? -unit->speed_kts : unit->speed_kts), unit->contact_type == "air"};
            uint8_t next = 3; // As WeaponState.weapon_id.
            for (const auto& item : unit->weapon_inventory) {
                const uint8_t slot = item.catalogue_id == unit->weapon_catalogue_id ? 0 : item.catalogue_id == unit->alt_weapon_catalogue_id ? 1
                    : item.catalogue_id == unit->gun_catalogue_id ? 2 : next++;
                if (slot == cmd.weapon_slot) { weapon = item.name; break; }
            }
        }
        const uint64_t id = player_orders.add(side, sim_time, for_all ? "" : unit ? unit->name : "?",
            order_log::describe(cmd, before, contact_name(side, cmd.target_contact_handle), weapon));
        const bool room = pending_order_count() < MAX_PENDING_ORDERS;
        if (!room || (!unit && !for_all && cmd.controlled_id) || !queue_command(side, cmd, id)) {
            player_orders.finish(side, id, order_log::Status::Refused, room ? "There is no such unit any more" : "Too many orders at once");
            return room;
        }
        take_orders();
        return true;
    }
    bool give_route(Side side, const RoutePacket& route) {
        const Entity* unit = own_unit(side, route.controlled_id);
        const std::string what = route.count == 0 ? "End the route" : (route.append ? "Add " : "Route of ") + std::to_string(route.count) + (route.count == 1 ? " point" : " points");
        return written(side, unit ? unit->name : "?", what, [&] { return order_route(side, route); });
    }
    bool give_strategy(Side side, const StrategyPacket& order) {
        const Entity* unit = order.order == MissionOrder::Assign ? own_unit(side, order.unit) : nullptr;
        const Mission* mission = order.mission && order.mission != NEW_MISSION ? find_mission(side, order.mission) : nullptr;
        const std::string named = mission ? std::string("mission ") + mission->name : order.mission == NEW_MISSION ? "a new mission" : "the side";
        const std::string what = order.order == MissionOrder::Assign ? (order.mission ? "Join " + named : std::string("Leave the mission"))
            : order.order == MissionOrder::Delete ? "End " + named : "Orders for " + named;
        return written(side, unit ? unit->name : "", what, [&] { return order_strategy(side, order); });
    }
    order_log::Log player_orders;

private:
    static constexpr double EVADING_SEC = 8.0; // The computer thinks every five seconds.
    struct PendingOrder { Side side; CommandPacket command; uint64_t id = 0; }; // Zero: not a player's.
    std::optional<order_log::Answer> answer; // While a player's order is carried out.

    const Entity* own_unit(Side side, uint32_t id) {
        for (const auto& e : entities) if (e.id == id && e.alive && e.side == side) return &e;
        const Stowed* plane = find_aboard(id); // On deck or in the hangar.
        return plane && plane->unit.side == side ? &plane->unit : nullptr;
    }
    // As the side itself calls it.
    std::string contact_name(Side side, uint64_t handle) {
        const SideContact* contact = handle ? contact_for_handle(side, handle) : nullptr;
        if (!contact) return {};
        const Entity* target = contact->platform_identified ? find_by_id(contact->target_id) : nullptr;
        return target ? target->name : contact_designators.format(contact->contact_type, contact->track_number);
    }
    void listen(const PendingOrder& order) { if (order.id) answer = order_log::Answer{order.side}; }
    void conclude(const PendingOrder& order) {
        if (!order.id || !answer) return;
        player_orders.finish(order.side, order.id, answer->refused ? order_log::Status::Refused : order_log::Status::Done, answer->text);
        answer.reset();
    }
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

    void order_torpedo_speed(Side side, const CommandPacket& cmd) {
        Entity* torpedo = find_by_id(cmd.torpedo_id);
        if (!torpedo || !torpedo->alive || torpedo->side != side || torpedo->munition.kind != Munition::Torpedo) return;
        const Entity* launcher = find_by_id(torpedo->missile_launcher_id);
        if (cmd.set_path) { // GR-047.
            auto& launch = torpedo->missile_launch;
            const auto shape = game_weapon_path::measure(cmd.path, torpedo->x_nm, torpedo->y_nm, launch.aim_x_nm, launch.aim_y_nm);
            const std::string why = !torpedo->munition.wire_guided || !launcher || !launcher->alive ? "is no longer on its wire"
                : game_weapon_path::problem(cmd.path, shape, game_weapon_path::WIRE_POINTS, torpedo->fuel_remaining_nm, 0.0);
            if (why.empty()) {
                std::vector<std::pair<double, double>> points;
                for (size_t i = 0; i < cmd.path.count; ++i) points.emplace_back(cmd.path.x_nm[i], cmd.path.y_nm[i]);
                take_path(launch, cmd.path, std::move(points));
            }
            side_weapon_event(side, std::string("TORPEDO: ") + torpedo->name + " " + (why.empty() ? "takes its new path" : why));
            return;
        }
        if (torpedo->munition.fast.kts <= 0.0 || cmd.torpedo_speed == TorpedoSpeed::Automatic ||
            torpedo_setting(torpedo->munition, cmd.torpedo_speed).kts <= 0.0) return;
        if (!torpedo->munition.wire_guided || !launcher || !launcher->alive)
            side_weapon_event(side, std::string("TORPEDO: ") + torpedo->name + " is no longer on its wire");
        else if (set_torpedo_speed(*torpedo, cmd.torpedo_speed))
            side_weapon_event(side, std::string("TORPEDO: ") + torpedo->name + " ordered to " +
                std::to_string(static_cast<int>(torpedo->speed_kts)) + " kt");
    }

    // GR-029: change only the named settings, for a unit or its whole side.
    void apply_doctrine_order(Side side, const CommandPacket& cmd) {
        const bool one_unit = cmd.doctrine_scope == DoctrineScope::Unit, of_mission = cmd.doctrine_scope == DoctrineScope::Mission;
        Entity* unit = one_unit ? find_by_id(cmd.controlled_id) : nullptr;
        if (one_unit && (!unit || !unit->alive || unit->is_missile || unit->side != side)) return;
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i)
            if ((cmd.doctrine_set & (1u << i)) && !game_doctrine::valid(static_cast<DoctrineField>(i), cmd.doctrine.value[i])) return;
        Mission* mission = of_mission ? find_mission(side, static_cast<uint8_t>(std::min(cmd.controlled_id, 255u))) : nullptr;
        if (of_mission && cmd.controlled_id && !mission) return;
        Strategy* orders = of_mission ? &orders_for(side, mission ? mission->id : 0) : nullptr;
        Doctrine& settings = orders ? orders->rules : unit ? unit->doctrine : side_doctrine[side];
        uint32_t* own = orders ? &orders->rules_set : unit ? &unit->doctrine_own : nullptr;
        const std::string whom = mission ? std::string("mission ") + mission->name : orders ? "units without a mission" : unit ? unit->name : "all units";
        const auto tell = [&](DoctrineField field, const std::string& value) {
            const std::string line = "DOCTRINE: " + whom + ": " +
                game_doctrine::info(field).label + ": " + value;
            side_weapon_event(side, line);
            log_event("[%s] %s", side_str(side), line.c_str());
        };
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
            const auto field = static_cast<DoctrineField>(i);
            const uint32_t bit = doctrine_bit(field);
            if (cmd.doctrine_set & bit) {
                settings.value[i] = cmd.doctrine.value[i];
                if (own) *own |= bit;
                tell(field, game_doctrine::text(field, settings.value[i]));
            } else if (own && (cmd.doctrine_reset & bit) && (*own & bit)) {
                *own &= ~bit;
                const bool by_mission = unit && (orders_for(side, unit->mission).rules_set & bit);
                tell(field, by_mission ? "as its mission" : "as its side");
            }
        }
        if (orders) game_doctrine::tidy_rules(*orders);
        // A unit told so itself may have been switched by hand since.
        if (unit && (cmd.doctrine_set & doctrine_bit(DoctrineField::Radar))) set_radar_emcon(*unit, static_cast<EmconMode>(unit->doctrine[DoctrineField::Radar]), true);
        if (unit && (cmd.doctrine_set & doctrine_bit(DoctrineField::Sonar))) set_sonar_emcon(*unit, static_cast<EmconMode>(unit->doctrine[DoctrineField::Sonar]), true);
        follow_orders(side);
    }

    Entity* apply_order_state(Side side, const CommandPacket& cmd) {
        if (side != Side::Blue && side != Side::Red && side != Side::Neutral) return nullptr;
        if (cmd.type != PacketType::CommandOrder || cmd.protocol_version != NETWORK_PROTOCOL_VERSION ||
            !std::isfinite(cmd.target_heading_deg) ||
            !std::isfinite(cmd.target_speed_kts) || cmd.target_heading_deg < 0 ||
            cmd.target_heading_deg >= 360 || cmd.target_speed_kts < -1000 || static_cast<unsigned>(cmd.helm) > 4 ||
            static_cast<unsigned>(cmd.emcon_order) > 3 ||
            static_cast<unsigned>(cmd.sensor_family) > static_cast<unsigned>(SensorFamily::ESM) ||
            cmd.set_sensor_emcon > 1 || static_cast<unsigned>(cmd.sensor_emcon) > 2 ||
            (cmd.set_sensor_emcon && (cmd.sensor_family == SensorFamily::None || cmd.sensor_family == SensorFamily::ESM || cmd.sensor_id == 0)) ||
            cmd.fire_missile > 1 || cmd.weapon_slot >= MAX_TRACK_WEAPONS ||
            cmd.deploy_chaff > 1 || cmd.fire_gun > 1 || cmd.set_contact_affiliation > 1 ||
            static_cast<unsigned>(cmd.contact_affiliation) > 3 ||
            static_cast<unsigned>(cmd.doctrine_scope) > 3 ||
            cmd.set_elevation > 1 || cmd.new_course > 1 || cmd.emergency_blow > 1 || cmd.crash_dive > 1 || cmd.ram > 1 ||
            cmd.set_follow > 1 || cmd.follow_count > MAX_FOLLOWED || (cmd.set_follow && !std::isfinite(cmd.follow_nm)) || static_cast<unsigned>(cmd.computer_order) > 2 || static_cast<unsigned>(cmd.fire_hold) > 2 ||
            static_cast<unsigned>(cmd.torpedo_speed) > 3 || cmd.set_path > 1 || !game_weapon_path::valid(cmd.path) || static_cast<unsigned>(cmd.link_jammer_order) > 2 || static_cast<unsigned>(cmd.press_on_order) > 2 ||
            static_cast<unsigned>(cmd.air_order) > 5 || cmd.accept_risk > 1 ||
            static_cast<unsigned>(cmd.mast_order) > 2 || static_cast<unsigned>(cmd.snorkel_order) > 2 ||
            (cmd.set_elevation && !std::isfinite(cmd.target_elevation_m))) return nullptr;
        if (cmd.doctrine_scope != DoctrineScope::None) { apply_doctrine_order(side, cmd); return nullptr; }
        if (cmd.torpedo_id) { order_torpedo_speed(side, cmd); return nullptr; }
        if (cmd.air_order != AirOrder::None) { order_aircraft(side, cmd); return nullptr; }
        Entity* ship = cmd.controlled_id ? find_by_id(cmd.controlled_id) : find_ship(side);
        if (!ship || !ship->alive || ship->is_missile || ship->side != side) return nullptr;
        if (cmd.call_up) { if (ship->unmanned.fitted) call_up(*ship); return nullptr; }
        if (ship->unmanned.fitted && !ship->unmanned.link && !cmd.set_contact_affiliation) {
            if (!unattended.contains(side)) tell_damage(*ship, "HELM", "no control link, order not received");
            return nullptr;
        }

        // Manual affiliation is an operator/side assessment only. It changes
        // neither Entity.side nor classification/PID/FCS quality.
        if (cmd.set_contact_affiliation) {
            SideContact* observed = contact_for_handle(side, cmd.target_contact_handle);
            Entity* observed_target = observed ? find_by_id(observed->target_id) : nullptr;
            if (observed && observed_target && observed_target->alive &&
                observed_target->side != side) {
                observed->affiliation = cmd.contact_affiliation;
                observed->affiliation_manually_assigned =
                    cmd.contact_affiliation != ContactAffiliation::Unknown;
                // The player's judgement also replaces the memory of an attack.
                observed->automatic.attacked_us = false;
                attackers[side].erase(observed_target->id);
            }
            return nullptr;
        }

        if (cmd.set_sensor_emcon && cmd.sensor_family != SensorFamily::None) {
            bool found = false;
            if (cmd.sensor_family == SensorFamily::Radar) {
                for (auto& sensor : ship->radars) if (sensor.sensor_id == cmd.sensor_id) {
                    // Re-selecting the effective mode never restarts an intermittent
                    // cycle; a new override continues the platform's cycle (GR-008).
                    const EmconMode previous = sensor.mode_overridden ? sensor.operating_mode : ship->emcon_mode;
                    if (!sensor.mode_overridden) sensor.emcon_elapsed_sec = ship->emcon_elapsed_sec;
                    // Back at what the whole unit does, it follows the unit again.
                    sensor.mode_overridden = cmd.sensor_emcon != ship->emcon_mode || cmd.sensor_emcon == EmconMode::Intermittent;
                    sensor.operating_mode = cmd.sensor_emcon;
                    if (previous == cmd.sensor_emcon) { found = true; break; }
                    sensor.emcon_elapsed_sec = 0.0;
                    sensor.active_emitting = cmd.sensor_emcon == EmconMode::Active || (cmd.sensor_emcon == EmconMode::Intermittent && sensor.emcon_duration_sec == sensor.emcon_period_sec);
                    found = true; break;
                }
            } else if (cmd.sensor_family == SensorFamily::Sonar) {
                for (auto& sensor : ship->sonars) if (sensor.sensor_id == cmd.sensor_id) {
                    sensor.mode_overridden = cmd.sensor_emcon != ship->sonar_followed;
                    if (sensor.operating_mode == cmd.sensor_emcon) { found = true; break; }
                    sensor.operating_mode = cmd.sensor_emcon; sensor.emcon_elapsed_sec = 0.0;
                    sensor.active_emitting = sensor.active_capable && cmd.sensor_emcon == EmconMode::Active; found = true; break;
                }
            }
            if (!found) return nullptr;
            log_event("EMCON: [%s] %s sensor #%u set to %s", side_str(side), ship->name, cmd.sensor_id, emcon_mode_name(cmd.sensor_emcon));
        }

        if (cmd.emcon_order != EmconModeOrder::Preserve) {
            const auto mode = static_cast<EmconMode>(static_cast<uint8_t>(cmd.emcon_order) - 1);
            // The unit's own from now on, until it is told to follow its mission again.
            for (const auto field : {DoctrineField::Radar, DoctrineField::Sonar}) {
                ship->doctrine[field] = static_cast<uint8_t>(mode);
                ship->doctrine_own |= doctrine_bit(field);
            }
            set_radar_emcon(*ship, mode, true);
            set_sonar_emcon(*ship, mode, true);
            ship->radar_followed = ship->sonar_followed = mode;
            if (ship->radar_damaged && mode != EmconMode::Passive)
                log_event("SYSTEMS: [%s] %s search radar inoperable due to battle damage!", side_str(side), ship->name);
            log_event("EMCON: [%s] %s ship EMCON set to %s; sensor overrides cleared",
                      side_str(side), ship->name, emcon_mode_name(mode));
        }

        if (cmd.press_on_order != SwitchOrder::Preserve && ship->handles_as_ship()) {
            const bool on = cmd.press_on_order == SwitchOrder::On;
            if (ship->press_on != on) tell_damage(*ship, "HELM", on ? "presses on whatever the sea" : "slows down for the sea again");
            ship->press_on = on;
        }
        if (cmd.link_jammer_order != SwitchOrder::Preserve && ship->link_jammer.fitted) {
            const bool on = cmd.link_jammer_order == SwitchOrder::On;
            if (ship->link_jammer.on != on) tell_damage(*ship, "EMCON", on ? "jams control links" : "stopped jamming control links");
            ship->link_jammer.on = on;
        }

        if (cmd.evading_missile && cmd.by_computer && ship->vertical.domain == OperatingDomain::Air)
            ship->evading_missile_until_sec = sim_time + EVADING_SEC;
        if (cmd.fire_hold != SwitchOrder::Preserve) { if (cmd.by_computer) ship->fire_held = cmd.fire_hold == SwitchOrder::On; return nullptr; }
        if (cmd.computer_order != SwitchOrder::Preserve) { set_computer_command(*ship, cmd.computer_order == SwitchOrder::On); return nullptr; }
        if (ship->computer_commanded && !cmd.by_computer && (cmd.set_follow || cmd.new_course || cmd.set_elevation || cmd.ram || cmd.emergency_blow || cmd.crash_dive ||
                std::abs(cmd.target_speed_kts - ship->ordered_speed_kts.value_or(ship->speed_kts)) > 1.0)) set_computer_command(*ship, false);
        const bool homeward = ship->flight.returning_to != 0 || ship->flight.refuel_from != 0;
        if (homeward && cmd.by_computer && cmd.evading_missile && steers_clear(*ship)) { // GR-048 comes first; the return goes on after it.
            ship->ordered_heading_deg = cmd.target_heading_deg;
            order_flight_speed(*ship, cmd.target_speed_kts, false);
            return nullptr;
        }
        if (homeward && cmd.by_computer && !cmd.fire_missile && !cmd.fire_gun && !cmd.deploy_chaff) return nullptr; // GR-049: going home for fuel.
        if (cmd.set_follow) { order_follow(*ship, cmd); return nullptr; }
        if (ship->land_base) return ship;

        if (ship->unmanned.fitted && !ship->unmanned.direct && ship->is_submarine) { // Masts need no operator.
            CommandPacket masts{};
            masts.mast_order = cmd.mast_order; masts.snorkel_order = cmd.snorkel_order;
            apply_vertical_order(*ship, masts);
        }
        if (ship->unmanned.fitted && !steer_unmanned(*ship, cmd)) return ship;
        if (cmd.set_elevation) ship->unmanned.coming_up = false;

        // On a route the course changes by itself; an older one must not bring it back.
        CommandPacket steering = cmd;
        if ((!ship->route.empty() || ship->ramming_id || !ship->following.empty() || homeward) && !cmd.new_course)
            steering.target_heading_deg = static_cast<float>(ship->ordered_heading_deg.value_or(ship->heading_deg));
        const CommandPacket& orders = steering;
        if (ship->damage.bridge_out &&
            (static_cast<float>(ship->ordered_heading_deg.value_or(ship->heading_deg)) != orders.target_heading_deg ||
             static_cast<float>(ship->ordered_speed_kts.value_or(ship->speed_kts)) != cmd.target_speed_kts ||
             (cmd.helm != HelmMode::Preserve && cmd.helm != ship->helm) || cmd.set_elevation || cmd.emergency_blow || cmd.crash_dive)) {
            log_event("HELM REJECTED: [%s] %s bridge is out of action", side_str(side), ship->name);
            return ship;
        }
        if (homeward && !cmd.new_course) return ship;
        if (cmd.new_course) stop_returning(*ship);
        if (cmd.new_course) { ship->route.clear(); ship->ramming_id = 0; ship->following.clear(); }
        if (cmd.helm == HelmMode::CrashStop) { ship->ramming_id = 0; ship->following.clear(); }
        if (ship->handles_as_ship()) {
            apply_helm_order(*ship, orders);
        } else if (ship->flight.fitted()) {
            ship->ordered_heading_deg = orders.target_heading_deg;
            order_flight_speed(*ship, cmd.target_speed_kts, !cmd.by_computer);
        } else {
            if (!ship->damage.rudder_jammed) ship->heading_deg = orders.target_heading_deg;
            else if (ship->heading_deg != orders.target_heading_deg)
                log_event("HELM REJECTED: [%s] %s rudder is jammed", side_str(side), ship->name);
            ship->speed_kts = std::fmin(std::fmax(0.0, cmd.target_speed_kts), ship->max_speed_kts);
        }
        apply_vertical_order(*ship, cmd);
        if (cmd.ram) order_ram(*ship, cmd.target_contact_handle);

        return ship;
    }

    // GR-018: an order outside the platform's limits is held at the limit.
    void apply_vertical_order(Entity& unit, const CommandPacket& cmd) {
        auto& vertical = unit.vertical;
        if (cmd.emergency_blow && unit.is_submarine && unit.vertical_limits.controllable && !unit.blowing) {
            if (vertical.depth_m <= game_vertical_motion::PERISCOPE_LIMIT_M)
                log_event("HELM REJECTED: [%s] %s is already near the surface", side_str(unit.side), unit.name);
            else {
                unit.blowing = true;
                vertical.ordered_elevation_m = 0.0;
                tell_damage(unit, "HELM", "emergency blow, coming up");
            }
        }
        if (cmd.set_elevation) unit.crash_diving = false; // A new depth replaces it.
        if (cmd.crash_dive && unit.is_submarine) {
            const double floor_m = std::min(-unit.vertical_limits.min_elevation_m, unit.depth_limit_m());
            if (!unit.can_crash_dive || vertical.domain != OperatingDomain::Surface)
                log_event("HELM REJECTED: [%s] %s cannot crash dive%s", side_str(unit.side), unit.name,
                    unit.can_crash_dive ? " unless surfaced" : "");
            else if (floor_m < game_vertical_motion::CRASH_DIVE_DEPTH_M)
                log_event("HELM REJECTED: [%s] %s cannot crash dive: the water is too shallow or the hull is damaged",
                    side_str(unit.side), unit.name);
            else {
                unit.crash_diving = true;
                vertical.ordered_elevation_m = -std::min(floor_m, game_vertical_motion::DEFAULT_SUBMERGED_DEPTH_M);
                tell_damage(unit, "HELM", "crash dive");
            }
        }
        if (cmd.set_elevation && unit.blowing) {
            log_event("HELM REJECTED: [%s] %s is blowing its tanks and must surface first", side_str(unit.side), unit.name);
        } else if (cmd.set_elevation && unit.vertical_limits.controllable) {
            const double deepest = unit.is_submarine ? unit.depth_limit_m() : std::numeric_limits<double>::infinity();
            if (-cmd.target_elevation_m > deepest)
                log_event("HELM: [%s] %s is too badly damaged to dive below %.0f m", side_str(unit.side), unit.name, deepest);
            const double ordered = std::clamp(static_cast<double>(cmd.target_elevation_m),
                std::max(unit.vertical_limits.min_elevation_m, -deepest), unit.vertical_limits.max_elevation_m);
            // Its altitude was never specified, so there is nothing to climb from.
            if (vertical.domain == OperatingDomain::Air && !vertical.altitude_m)
                vertical.altitude_m = ordered;
            if (vertical.ordered_elevation_m != ordered) {
                vertical.ordered_elevation_m = ordered;
                log_event("HELM: [%s] %s ordered to %s %.0f m", side_str(unit.side), unit.name,
                    vertical.domain == OperatingDomain::Air ? "altitude" : "depth", std::abs(ordered));
            }
        }
        if (vertical.em_mast_deployed && unit.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS) {
            vertical.em_mast_deployed = false;
            log_event("HELM: [%s] %s mast lowered above %.0f kt", side_str(unit.side), unit.name,
                game_vertical_motion::MAX_MAST_SPEED_KTS);
        }
        if (cmd.snorkel_order != MastOrder::Preserve && unit.battery.fitted()) {
            const bool up = cmd.snorkel_order == MastOrder::Raise;
            if (up && vertical.domain != OperatingDomain::Periscope)
                log_event("HELM: [%s] %s cannot snorkel away from periscope depth", side_str(unit.side), unit.name);
            else if (up && unit.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS)
                log_event("HELM: [%s] %s must slow to %.0f kt to snorkel", side_str(unit.side), unit.name,
                    game_vertical_motion::MAX_MAST_SPEED_KTS);
            else if (vertical.snorkel_deployed != up) {
                vertical.snorkel_deployed = up;
                log_event("HELM: [%s] %s %s", side_str(unit.side), unit.name,
                    up ? "is snorkeling, diesels running" : "stopped snorkeling");
            }
        }
        if (cmd.mast_order == MastOrder::Preserve) return;
        const bool raise = cmd.mast_order == MastOrder::Raise;
        if (raise && vertical.domain != OperatingDomain::Periscope) {
            log_event("HELM: [%s] %s cannot raise a mast away from periscope depth",
                side_str(unit.side), unit.name);
        } else if (raise && unit.speed_kts > game_vertical_motion::MAX_MAST_SPEED_KTS) {
            log_event("HELM: [%s] %s must slow to %.0f kt to raise a mast",
                side_str(unit.side), unit.name, game_vertical_motion::MAX_MAST_SPEED_KTS);
        } else if (vertical.em_mast_deployed != raise) {
            vertical.em_mast_deployed = raise;
            log_event("HELM: [%s] %s mast %s", side_str(unit.side), unit.name, raise ? "raised" : "lowered");
        }
    }

    // Manual actions use the already-persisted contact picture, before this
    // tick's detection pass. The issuing platform is revalidated here.
    void apply_planned_actions(Side side, const CommandPacket& cmd) {
        Entity* ship = find_by_id(cmd.controlled_id);
        if (!ship || !ship->alive || ship->is_missile || ship->side != side) return;

        if (cmd.deploy_chaff) {
            if (!try_deploy_chaff(*ship, false, false) && ship->chaff_count <= 0) {
                log_event("COUNTERMEASURES: [%s] %s out of chaff!",
                          side_str(side), ship->name);
            }
        }

        auto weapon_for_slot = [&](uint8_t slot) -> WeaponInventoryItem* {
            uint8_t next_id = 3;
            for (auto& item : ship->weapon_inventory) {
                const bool primary = item.catalogue_id == ship->weapon_catalogue_id;
                const bool alternate = item.catalogue_id == ship->alt_weapon_catalogue_id;
                const bool gun = item.catalogue_id == ship->gun_catalogue_id;
                const uint8_t id = primary ? 0 : alternate ? 1 : gun ? 2 : next_id++;
                if (id == slot) return &item;
            }
            return nullptr;
        };

        if (cmd.fire_gun || cmd.fire_missile) {
            WeaponInventoryItem* selected = cmd.fire_missile
                ? weapon_for_slot(cmd.weapon_slot)
                : [&]() -> WeaponInventoryItem* {
                    // The gun button uses the first gun that can engage this
                    // target; otherwise the first gun, so the refusal is explained.
                    if (const Entity* aimed = resolve_contact_target(side, cmd.target_contact_handle, false)) {
                        const double range = contact_range_nm(side, *ship, *aimed);
                        for (const bool loaded : {true, false})
                            for (auto& item : ship->weapon_inventory)
                                if ((!loaded || item.cooldown_sec <= 0.0) && gun_can_fire_at(*ship, item, *aimed, range) &&
                                    !gun_held_back(*ship, item, *aimed, range)) return &item;
                    }
                    auto it = std::find_if(ship->weapon_inventory.begin(), ship->weapon_inventory.end(),
                        [](const WeaponInventoryItem& item) {
                            return item.category == WeaponInventoryCategory::Gun;
                        });
                    return it == ship->weapon_inventory.end() ? nullptr : &*it;
                }();
            // Only a surface-to-air missile may be ordered against a missile in flight.
            Entity* target = resolve_contact_target(side, cmd.target_contact_handle,
                selected && selected->surface_to_air);
            if (!target) {
                log_event("WEAPON RELEASE REJECTED: [%s] unavailable contact", side_str(side));
            } else if (!selected) {
                log_event("WEAPON RELEASE REJECTED: [%s] no inventory item selected", side_str(side));
            } else if (selected->category == WeaponInventoryCategory::Gun) {
                if (selected->cooldown_sec > 0.0) {
                    log_event("GUNFIRE REJECTED: [%s] %s reloading (%.0fs left)",
                              side_str(side), selected->name.c_str(), std::ceil(selected->cooldown_sec));
                } else if (selected->quantity < selected->rounds_per_salvo ||
                           selected->rounds_per_salvo <= 0) {
                    log_event("GUNFIRE REJECTED: [%s] %s out of ammunition",
                              side_str(side), selected->name.c_str());
                } else {
                    const double d = contact_range_nm(side, *ship, *target);
                    if (side_fcs_quality(side, *target) < FireControlQuality::Positional)
                        log_contact_solution_rejection("GUNFIRE REJECTED", side, target->id);
                    else if (d > selected->max_range_nm)
                        log_event("GUNFIRE REJECTED: [%s] %s out of range (%.1f > %.1f nm)",
                                  side_str(side), selected->name.c_str(), d, selected->max_range_nm);
                    else if (d + 0.01 < selected->min_range_nm)
                        log_event("GUNFIRE REJECTED: [%s] %s is inside minimum range",
                                  side_str(side), selected->name.c_str());
                    else if (!game_weapon_employment::lists(selected->target_domains,
                                                            target_domain(*target)))
                        log_event("GUNFIRE REJECTED: [%s] %s is not rated for %s targets",
                                  side_str(side), selected->name.c_str(), target_domain(*target));
                    else if (const auto aim = aim_gun(*ship, *selected, *target, d); !aim.possible())
                        log_event("GUNFIRE REJECTED: [%s] %s %s", side_str(side), selected->name.c_str(), aim.refusal.c_str());
                    else if (const auto refusal = arc_refusal(*ship, *selected, target->id); !refusal.empty())
                        log_event("GUNFIRE REJECTED: [%s] %s %s", side_str(side), selected->name.c_str(), refusal.c_str());
                    else if (const Entity* friendly = target->vertical.domain == OperatingDomain::Air ? nullptr : in_line_of_fire(*ship, *selected, *target))
                        log_event("GUNFIRE REJECTED: [%s] %s cannot fire past %s", side_str(side), selected->name.c_str(), friendly->name);
                    else {
                        fire_gun_salvo(*ship, *target, *selected, d, false);
                        // The gun button fires everything that is loaded and can reach.
                        if (!cmd.fire_missile)
                            for (auto& gun : ship->weapon_inventory)
                                if (target->alive && gun.category == WeaponInventoryCategory::Gun && gun.cooldown_sec <= 0.0 &&
                                    gun_can_fire_at(*ship, gun, *target, d) && !gun_held_back(*ship, gun, *target, d))
                                    fire_gun_salvo(*ship, *target, gun, d, false);
                    }
                }
            } else if (selected->supported_by_current_employment_model &&
                       gr017_munition(*selected, *target)) {
                launch_single_missile(*ship, *target, *selected, false, cmd.torpedo_speed, cmd.path);
            } else if (selected->category == WeaponInventoryCategory::Missile &&
                       selected->supported_by_current_employment_model) {
                const FireControlQuality quality = side_fcs_quality(side, *target);
                const bool bearing_only = quality == FireControlQuality::BearingOnly &&
                    selected->bearing_only_launch;
                if (quality < FireControlQuality::Positional && !bearing_only) {
                    log_contact_solution_rejection("WEAPON RELEASE REJECTED", side, target->id);
                } else if (selected->quantity <= 0) {
                    log_event("LAUNCH REJECTED: [%s] %s out of ammunition",
                              side_str(side), selected->name.c_str());
                } else if (!bearing_only && contact_range_nm(side, *ship, *target) >
                           (target->vertical.domain == OperatingDomain::Air ? selected->max_range_nm : selected->surface_reach_nm())) {
                    log_event("LAUNCH REJECTED: [%s] %s out of range",
                              side_str(side), selected->name.c_str());
                } else {
                    launch_single_missile(*ship, *target, *selected, false, TorpedoSpeed::Automatic, cmd.path);
                }
            } else {
                log_event("WEAPON RELEASE REJECTED: [%s] selected inventory item has no employment model",
                          side_str(side));
            }
        }
    }

    // GR-015: advance one seeker-guided missile's state and set its heading.
    // Uses the launch solution and this missile's own seeker returns only.
    void steer_seeker_missile(Entity& missile, double dt_sec) {
        namespace guidance = game_missile_guidance;
        auto& launch = missile.missile_launch;
        auto& seeker = missile.missile_seeker;
        const auto drop_lock = [&](const char* why) {
            if (missile.popped) { // Diving, it has no second chance (7.4.8).
                log_event("MISSILE SPLASH: #%u %s missed after its pop-up (%s)", missile.id, missile.name, why);
                missile.alive = false;
                return;
            }
            log_event("SEEKER LOST LOCK: #%u %s %s; searching", missile.id, missile.name, why);
            missile.missile_guidance = MissileGuidance::Search;
            missile.target_id = 0;
            missile.missile_missed_scans = 0;
        };
        if (missile.missile_guidance == MissileGuidance::Midcourse && missile.missile_seeker_emitting) {
            missile.missile_guidance = MissileGuidance::Search;
            if (missile.missile_terminal_speed_kts > 0.0) {
                missile.speed_kts = missile.missile_terminal_speed_kts;
                missile.vertical.ordered_elevation_m = missile.missile_terminal_altitude_m;
            }
            log_event("SEEKER ACTIVE: #%u %s searching after %.1f nm",
                      missile.id, missile.name, missile.missile_distance_travelled_nm);
        }
        if (missile.missile_guidance == MissileGuidance::Terminal) {
            const Entity* target = find_by_id(missile.target_id);
            if (!target || !target->alive) drop_lock("target gone");
            if (!missile.alive) return;
        }

        // Inertial flight over its path to the aim point, or along the launch bearing.
        const double most_turn = game_missile_flight::turn_rate(missile.speed_kts) * dt_sec;
        const auto leg = missile.missile_guidance == MissileGuidance::Terminal ? std::nullopt
            : guidance::follow_path(launch, missile.x_nm, missile.y_nm, waypoint_reach_nm(missile, dt_sec));
        if (leg) missile.heading_deg = game_flight::turn_towards(missile.heading_deg, *leg, most_turn);
        else if (missile.missile_guidance != MissileGuidance::Terminal &&
            !launch.bearing_only && !launch.aim_reached) {
            const double dx = launch.aim_x_nm - missile.x_nm, dy = launch.aim_y_nm - missile.y_nm;
            const double course = std::fmod(std::atan2(dx, dy) / game_esm::rad + 360.0, 360.0);
            // After its last waypoint it may still be turning when it passes the aim point.
            if (std::hypot(dx, dy) <= missile.speed_kts * dt_sec / 3600.0 ||
                (std::hypot(dx, dy) < 1.0 && std::abs(std::remainder(course - missile.heading_deg, 360.0)) > 90.0)) launch.aim_reached = true;
            else missile.heading_deg = game_flight::turn_towards(missile.heading_deg, course, most_turn);
        }

        game_sensor_availability::schedule_scan(seeker, missile.missile_seeker_emitting, sim_time);
        if (!seeker.scan_due) return;
        const auto look = [&](const Entity& ship) {
            return guidance::seeker_look(missile, ship,
                evaluate_detection_environment(missile, ship), sim_time);
        };
        if (missile.missile_guidance == MissileGuidance::Terminal) {
            if (const auto hit = look(*find_by_id(missile.target_id))) {
                missile.heading_deg = hit->measured_bearing_deg;
                missile.missile_missed_scans = 0;
            } else if (++missile.missile_missed_scans >= guidance::MAX_MISSED_TRACK_SCANS) {
                drop_lock("after repeated missed scans");
            }
            return;
        }

        // The seeker cannot tell friend, foe or neutral. It takes the return
        // that best matches the launch solution: nearest the aim point, or the
        // first ship along the bearing.
        const Entity* chosen = nullptr;
        double best = std::numeric_limits<double>::infinity(), heading = missile.heading_deg;
        for (const auto& ship : entities) {
            if (!ship.alive || ship.is_missile || ship.land_base || ship.id == missile.missile_launcher_id) continue;
            if (std::find(missile.passed_ids.begin(), missile.passed_ids.end(), ship.id) != missile.passed_ids.end()) continue; // GR-059.
            const auto hit = look(ship);
            if (!hit) continue;
            const double angle = hit->measured_bearing_deg * game_esm::rad;
            const auto offset = guidance::gate_offset(launch,
                missile.x_nm + hit->measured_range_nm * std::sin(angle),
                missile.y_nm + hit->measured_range_nm * std::cos(angle), sim_time);
            if (!offset) continue;
            const double score = launch.bearing_only ? hit->measured_range_nm : *offset;
            if (score < best) { chosen = &ship; best = score; heading = hit->measured_bearing_deg; }
        }
        if (!chosen) return;
        missile.missile_guidance = MissileGuidance::Terminal;
        missile.target_id = chosen->id;
        missile.missile_missed_scans = 0;
        missile.heading_deg = heading;
        log_event("SEEKER LOCK: #%u %s acquired #%u %s at %.1f nm", missile.id, missile.name,
                  chosen->id, chosen->name, distance(missile, *chosen));
    }

    // Harpoon V 7.4.1: a launcher can only steer against what is within its radar horizon.
    bool within_radio_horizon(const Entity& launcher, const Entity& target) const {
        const auto path = evaluate_detection_environment(launcher, target);
        return target.land_base || (path.electromagnetic_path && distance(launcher, target) <= path.horizon_nm);
    }

    // GR-015: the launcher steers it by its side's track of the target, never by the true
    // position. Without launcher or track it flies on to the last place it was sent to.
    bool steer_by_command(Entity& missile, double dt_sec) {
        namespace guidance = game_missile_guidance;
        auto& launch = missile.missile_launch;
        const Entity* target = find_by_id(missile.target_id);
        if (target && target->alive && missile.munition.infrared && dt_sec > 0.0 && distance(missile, *target) <= guidance::INFRARED_RANGE_NM) {
            const double bearing = heading_to(missile, target->x_nm, target->y_nm);
            if (std::abs(std::remainder(bearing - missile.heading_deg, 360.0)) <= guidance::INFRARED_HALF_ANGLE_DEG) {
                missile.heading_deg = bearing;
                return true;
            }
        }
        const Entity* launcher = find_by_id(missile.missile_launcher_id);
        const SideContact* track = contact_for(missile.side, missile.target_id);
        const bool steered = launcher && launcher->alive && track && !launcher->damage.power_out && target && within_radio_horizon(*launcher, *target) &&
            (track->contact_type == "land" || sim_time - track->last_position_sec <= guidance::COMMAND_TRACK_SEC);
        if (steered) {
            std::tie(launch.aim_x_nm, launch.aim_y_nm) = guidance::predicted_aim_point(missile.x_nm, missile.y_nm,
                track->estimated_x_nm, track->estimated_y_nm, track->motion_known, track->estimated_heading_deg,
                track->estimated_speed_kts, missile.speed_kts);
            launch.aim_reached = false;
        } else if (!missile.missile_missed_scans++ && dt_sec > 0.0) {
            log_event("GUIDANCE LOST: #%u %s flies on without its launcher", missile.id, missile.name);
            side_weapon_event(missile.side, std::string("GUIDANCE LOST: ") + missile.name);
        }
        if (launch.aim_reached) return false;
        const double left = std::hypot(launch.aim_x_nm - missile.x_nm, launch.aim_y_nm - missile.y_nm);
        if (dt_sec > 0.0 && left <= missile.speed_kts * dt_sec / 3600.0) launch.aim_reached = true;
        if (left > 1e-6) missile.heading_deg = heading_to(missile, launch.aim_x_nm, launch.aim_y_nm);
        return steered;
    }

    void enter(TickPhase phase) {
        last_tick_phases.push_back(phase);
        if (on_phase) on_phase(phase);
    }

public:
    void tick(double dt_sec) {
        if (!std::isfinite(dt_sec) || dt_sec <= 0.0) return;
        last_tick_phases.clear();
        enter(TickPhase::Clock);
        sim_time += dt_sec;

        // Orders in the order they came. What has to fire does so further down.
        enter(TickPhase::Orders);
        take_orders();
        const std::vector<PendingOrder> planned = std::exchange(planned_actions, {});

        enter(TickPhase::PlatformMovement);
        for (auto& e : entities) if (e.host.catapults || e.host.arresting_gear) mind_flight_deck(e);
        run_air_operations();
        // Intermittent EMCON transmissions occur during the final seconds
        // of each cycle, only while the commanded mode remains intermittent.
        for (auto& ship : entities) {
            if (!ship.alive || ship.is_missile) continue;
            update_damage(ship, dt_sec);
            if (!ship.alive) continue;
            for (auto& sonar : ship.sonars) {
                if (!sonar.active_capable || ship.damage.power_out ||
                    sonar.operating_mode == EmconMode::Passive) {
                    sonar.active_emitting = false;
                    continue;
                }
                if (sonar.operating_mode == EmconMode::Active) {
                    sonar.active_emitting = true;
                    continue;
                }
                if (sonar.emcon_period_sec <= 0.0 ||
                    sonar.emcon_duration_sec <= 0.0) {
                    sonar.active_emitting = false;
                    continue;
                }
                sonar.emcon_elapsed_sec += dt_sec;
                const double sonar_phase = std::fmod(
                    sonar.emcon_elapsed_sec, sonar.emcon_period_sec);
                sonar.active_emitting = sonar_phase >=
                    std::max(0.0, sonar.emcon_period_sec - sonar.emcon_duration_sec);
            }
            if (ship.radar_damaged) {
                ship.radar_active = false;
                for (auto& radar : ship.radars) radar.active_emitting = false;
                continue;
            }
            if (ship.emcon_mode == EmconMode::Intermittent &&
                ship.emcon_period_sec > 0.0 && ship.emcon_duration_sec > 0.0) {
                ship.emcon_elapsed_sec += dt_sec;
                const double phase = std::fmod(ship.emcon_elapsed_sec, ship.emcon_period_sec);
                ship.radar_active = phase >=
                    std::max(0.0, ship.emcon_period_sec - ship.emcon_duration_sec);
            } else {
                ship.radar_active = ship.emcon_mode == EmconMode::Active;
            }
            for (auto& radar : ship.radars) {
                if (!radar.mode_overridden) {
                    radar.active_emitting = ship.radar_active;
                } else if (radar.operating_mode == EmconMode::Passive) {
                    radar.active_emitting = false;
                } else if (radar.operating_mode == EmconMode::Active) {
                    radar.active_emitting = true;
                } else if (radar.emcon_period_sec > 0.0 && radar.emcon_duration_sec > 0.0) {
                    radar.emcon_elapsed_sec += dt_sec;
                    const double phase = std::fmod(radar.emcon_elapsed_sec, radar.emcon_period_sec);
                    radar.active_emitting = phase >=
                        std::max(0.0, radar.emcon_period_sec - radar.emcon_duration_sec);
                } else {
                    radar.active_emitting = false;
                }
            }
        }

        constexpr double DEG2RAD = 3.14159265358979323846 / 180.0;
        constexpr double RAD2DEG = 180.0 / 3.14159265358979323846;

        for (auto& e : entities) {
            if (!e.alive || e.is_missile) continue;
            if (e.chaff_timer_sec > 0.0) {
                e.chaff_timer_sec = std::max(0.0, e.chaff_timer_sec - dt_sec);
                if (e.chaff_timer_sec == 0.0) {
                    log_event("COUNTERMEASURES: [%s] %s chaff bloom dissipated",
                              side_str(e.side), e.name);
                }
            }
            for (auto& item : e.weapon_inventory) {
                item.cooldown_sec = std::max(0.0, item.cooldown_sec - dt_sec);
                if (item.catalogue_id == e.gun_catalogue_id) e.gun_cooldown_sec = item.cooldown_sec; // Display: the longest-ranged gun.
            }
            e.sam_cooldown_sec = std::max(0.0, e.sam_cooldown_sec - dt_sec);
            if (e.salvo_cooldown_sec > 0.0) {
                e.salvo_cooldown_sec = std::max(0.0, e.salvo_cooldown_sec - dt_sec);
            }
        }

        // Move all existing platforms before taking observations at sim_time.
        for (auto& e : entities) {
            if (!e.alive || e.is_missile) continue;
            // Transitional boundary: ordinary platform movement executes in SI
            // while the existing flat-map state and packet fields remain legacy.
            mind_unmanned(e);
            follow_route(e, dt_sec);
            follow_ram(e);
            follow_others(e);
            hold_joined(e, dt_sec);
            get_underway(e);
            keep_lookout(e);
            if (e.handles_as_ship()) { handle_ship(e, dt_sec); pound(e, dt_sec); }
            else if (e.flight.fitted()) handle_aircraft(e, dt_sec);
            if (!e.alive) continue;
            const double from_x = e.x_nm, from_y = e.y_nm;
            const double made_good = e.speed_kts * (e.steers_evasively() ? game_ship_handling::EVASIVE_ADVANCE : 1.0);
            const auto next = units::advance_planar(
                {units::nm_to_m(e.x_nm), units::nm_to_m(e.y_nm)},
                units::degrees_to_rad(e.course_made_good_deg()),
                units::knots_to_mps(made_good), dt_sec);
            e.x_nm = units::m_to_nm(next.x_m);
            e.y_nm = units::m_to_nm(next.y_m);
            meet_shore(e, from_x, from_y);
            mind_sea_floor(e);
            if (e.flight.fitted() && e.vertical_limits.controllable && e.vertical.domain == OperatingDomain::Air) fly_over_ground(e, dt_sec);
            else game_vertical_motion::advance(e.vertical, e.vertical_limits,
                units::knots_to_mps(e.blowing ? game_vertical_motion::blow_speed_kts(e.speed_kts) : e.speed_kts), dt_sec,
                e.blowing || e.crash_diving);
            if (e.crash_diving && e.vertical.depth_m >= game_vertical_motion::CRASH_DIVE_DEPTH_M) e.crash_diving = false;
            run_battery(e, dt_sec);
            if (e.blowing) {
                e.make_launch_noise(6, sim_time); // Loud.
                if (e.vertical.domain == OperatingDomain::Surface) e.blowing = false;
            }
            e.vertical.mast_exposed_sec = e.vertical.em_mast_deployed || e.vertical.snorkel_deployed
                ? e.vertical.mast_exposed_sec + dt_sec : 0.0;
            e.acoustic_cavitating = e.vertical.domain != OperatingDomain::Air && (e.labouring || (!e.waterjet &&
                game_acoustic_layer::cavitates(game_sensor_detection::acoustic_noise_rank(e.passive_acoustic_noise_class),
                    e.speed_kts, e.vertical.depth_m)));
        }

        recover_aircraft();
        check_collisions();

        enter(TickPhase::PlannedActions);
        for (const auto& order : planned) {
            listen(order);
            apply_planned_actions(order.side, order.command);
            conclude(order);
        }

        // GR-014: complete sensor observations, platform knowledge, and side
        // knowledge before any reaction or combat processing.
        enter(TickPhase::DetectionAndContacts);
        evaluate_sensors();

        enter(TickPhase::ReactionActions);
        const auto initial_count = entities.size();
        for (size_t i = 0; i < initial_count; ++i) {
            auto& e = entities[i];
            if (e.alive && !e.is_missile) {
                answer_attack(e);
                evaluate_defense_doctrine(e);
                evaluate_offense_doctrine(e);
            }
        }

        summarize_gunfire(); // GR-073.

        enter(TickPhase::WeaponResolution);
        for (size_t i = 0; i < initial_count; ++i) defend_close_in(entities[i]);
        std::vector<Entity> released;
        for (auto& e : entities) {
            if (!e.alive || !e.is_missile) continue;

            if (e.munition.kind != Munition::AntiShip) { // GR-017
                if (e.munition.kind == Munition::Sam) update_sam(e, dt_sec);
                else if (e.munition.kind == Munition::Torpedo) update_torpedo(e, dt_sec);
                else if (auto payload = update_asw_flight(e, dt_sec)) released.push_back(std::move(*payload));
                continue;
            }

            if (e.missile_guidance != MissileGuidance::Direct) steer_seeker_missile(e, dt_sec);
            else steer_by_command(e, dt_sec);
            if (!e.alive) continue;
            Entity* tgt = e.missile_guidance == MissileGuidance::Direct ||
                e.missile_guidance == MissileGuidance::Terminal ? find_by_id(e.target_id) : nullptr;
            mind_popup(e, tgt);
            if (tgt && tgt->alive) {
                double dx = tgt->x_nm - e.x_nm;
                double dy = tgt->y_nm - e.y_nm;
                double dist = std::hypot(dx, dy);

                // A fast missile must not step across the impact radius.
                if (dist < std::max(0.25, e.speed_kts * dt_sec / 3600.0) && !missile_hits(e, *tgt)) {
                    fly_past(e, *tgt);
                    if (!e.alive) continue;
                    tgt = nullptr;
                } else if (dist < std::max(0.25, e.speed_kts * dt_sec / 3600.0)) {
                    // Own missile telemetry can confirm impact, but does not
                    // reveal the enemy's true name or internal damage state.
                    const SideContact* target_contact = contact_for(e.side, tgt->id);
                    const std::string designation = target_contact
                        ? contact_designators.format(target_contact->contact_type,
                                                     target_contact->track_number)
                        : "CONTACT-UNKNOWN";
                    char impact_report[384]{};
                    std::snprintf(impact_report, sizeof(impact_report),
                                  "[T+%06.1fs] WEAPON IMPACT: [%s] Missile struck %s (damage unconfirmed)",
                                  sim_time, side_str(e.side), designation.c_str());
                    queue_side_event(e.side, impact_report);
                    e.alive = false;
                    apply_hull_damage(*tgt, e.missile_damage_dp, e.name, impact_source(e, *tgt));
                    continue;
                }
            }

            double dist_nm = e.speed_kts * (dt_sec / 3600.0);
            e.x_nm += std::sin(e.heading_deg * DEG2RAD) * dist_nm;
            e.y_nm += std::cos(e.heading_deg * DEG2RAD) * dist_nm;
            game_vertical_motion::advance_missile(e.vertical, units::knots_to_mps(e.speed_kts), dt_sec,
                tgt && e.speed_kts > 0.0
                    ? std::hypot(tgt->x_nm - e.x_nm, tgt->y_nm - e.y_nm) / e.speed_kts * 3600.0 : -1.0);

            if (e.is_missile) {
                e.missile_distance_travelled_nm += dist_nm;
                const Entity* seeker_target = find_by_id(e.target_id);
                if (e.missile_guidance != MissileGuidance::Direct) {
                    e.update_missile_seeker_emission(game_missile_guidance::activation_distance(
                        e.missile_launch, e.x_nm, e.y_nm, e.missile_distance_travelled_nm,
                        e.missile_enable_distance_nm));
                } else if (seeker_target && seeker_target->alive) {
                    const double target_range_nm = std::hypot(
                        seeker_target->x_nm - e.x_nm, seeker_target->y_nm - e.y_nm);
                    e.update_missile_seeker_emission(target_range_nm);
                } else {
                    e.update_missile_seeker_emission(
                        std::numeric_limits<double>::infinity());
                }
                e.fuel_remaining_nm -= dist_nm;
                if (e.fuel_remaining_nm <= 0.0) {
                    log_event("MISSILE SPLASH: #%u %s ran out of fuel", e.id, e.name);
                    e.alive = false;
                }
            }
        }

        for (auto& torpedo : released) entities.push_back(std::move(torpedo));

        // Publication remains in the server loop after tick returns. Timers
        // are aged once in the platform phase; newly initiated effects are
        // not aged before their own application. Individual activity timing
        // and mechanics remain with their existing roadmap issues.
    }

    // GR-022: whether an array can be in the water now. Streaming and recovery
    // times are not modelled.
    bool sonar_array_ready(const Entity& platform, const SonarSensorRuntime& sonar) const {
        if (!sonar_streamed(sonar.array_type)) return true;
        if (sonar.array_type == SonarArrayType::Dipping) {
            if (platform.vertical.domain != OperatingDomain::Air || platform.speed_kts > 1.0 ||
                platform.vertical.altitude_m.value_or(1.0e9) > game_vertical_motion::VERY_LOW_ALTITUDE_M) return false;
        } else {
            if (sonar.array_type == SonarArrayType::VariableDepth &&
                platform.speed_kts > game_sonar::STREAMED_MAX_KTS) return false;
            if (!platform.is_submarine && sea_state > 5) return false;
        }
        const double water = water_depth_m(platform.x_nm, platform.y_nm);
        return water <= 0.0 || water > game_acoustic_layer::array_depth_m(thermal_layer, true, platform.is_submarine, platform.vertical.depth_m);
    }

    void print_debug_telemetry() const {
        std::printf("\n--- ENGINE TELEMETRY [T+%.1fs] ---\n", sim_time);
         for (const auto& e : entities) {
            if (!e.alive) continue;
            std::printf("  #%u [%-4s] %-26s Pos:(%6.2f,%6.2f) HDG:%03.0f SPD:%5.1f DP:%d/%d Radar:%s Def:%s WRA:%s\n",
                        e.id, side_str(e.side), e.name, e.x_nm, e.y_nm,
                        e.heading_deg, e.speed_kts, e.dp, e.max_dp,
                        e.has_current_radar_emission() ? "ON " : "OFF",
                        posture_str(e.doctrine.self_defense()),
                        game_doctrine::text(DoctrineField::WeaponsSurface, e.doctrine[DoctrineField::WeaponsSurface]).c_str());
        }
        std::fflush(stdout);
    }

    SnapshotPacket build_snapshot(Side viewer_side) const {
        return build_snapshot_impl(viewer_side, false);
    }

    SnapshotPacket build_debug_truth_snapshot() const {
        return build_snapshot_impl(Side::Neutral, true);
    }

private:
    SnapshotPacket build_snapshot_impl(Side viewer_side, bool debug_truth) const {
        SnapshotPacket snap{};
        if (debug_truth) snap.type = PacketType::DebugTruthSnapshot;
        snap.sim_time_sec = sim_time;
        snap.map_center_lat = map_center_lat;
        if (wind_from_deg && wind_kts > 0.0) { snap.wind_from_deg = static_cast<float>(*wind_from_deg); snap.wind_kts = static_cast<float>(wind_kts); }
        snap.scenario_depth_m = static_cast<float>(sonar_conditions.water_depth_m);
        snap.map_center_lon = map_center_lon;
        if (const auto rules = side_doctrine.find(viewer_side); !debug_truth && rules != side_doctrine.end())
            snap.side_doctrine = rules->second;
        if (const auto orders = side_strategy.find(viewer_side); !debug_truth && orders != side_strategy.end())
            snap.side_strategy = orders->second;
        if (const auto list = missions.find(viewer_side); !debug_truth && list != missions.end()) snap.missions = list->second;
        if (!debug_truth) describe_aboard(viewer_side, snap);

        const std::string& client_event =
            viewer_side == Side::Blue ? blue_client_event_line :
            viewer_side == Side::Red ? red_client_event_line : neutral_client_event_line;
        if (!debug_truth && !client_event.empty()) {
            std::snprintf(snap.recent_event, sizeof(snap.recent_event), "%s", client_event.c_str());
        }

        for (bool own_pass : {true, false})
        for (const auto& e : entities) {
            if (!e.alive || (debug_truth || e.side == viewer_side) != own_pass) continue;

            bool friendly = debug_truth || e.side == viewer_side;
            bool detected = friendly;
            bool classified = friendly;
            bool bearing_only = false;
            double bearing_deg = 0.0;
            double bearing_origin_x = 0.0;
            double bearing_origin_y = 0.0;
            double bearing2_deg = 0.0;
            double bearing2_origin_x = 0.0;
            double bearing2_origin_y = 0.0;
            uint8_t esm_bearing_count = 0;
            double esm_lob_max_range = 0.0;

            const SideContact* persisted_contact = nullptr;
            if (!friendly) {
                persisted_contact = contact_for(viewer_side, e.id);
                detected = persisted_contact != nullptr;
                if (persisted_contact) {
                    classified = persisted_contact->classified;
                    bearing_only = !is_positional(persisted_contact->kind);
                    bearing_deg = persisted_contact->bearing_deg;
                    bearing_origin_x = persisted_contact->bearing_origin_x_nm;
                    bearing_origin_y = persisted_contact->bearing_origin_y_nm;
                    bearing2_deg = persisted_contact->bearing2_deg;
                    bearing2_origin_x = persisted_contact->bearing2_origin_x_nm;
                    bearing2_origin_y = persisted_contact->bearing2_origin_y_nm;
                    esm_bearing_count = persisted_contact->esm_bearing_count;
                    esm_lob_max_range = persisted_contact->esm_lob_max_range_nm;
                    // Another sensor's bearing is published without ESM
                    // provenance; retained ESM geometry stays server-side.
                    if (is_non_esm_bearing(persisted_contact->kind)) {
                        bearing_deg = persisted_contact->lob_bearing_deg;
                        bearing_origin_x = persisted_contact->lob_origin_x_nm;
                        bearing_origin_y = persisted_contact->lob_origin_y_nm;
                        bearing2_deg = bearing2_origin_x = bearing2_origin_y = 0.0;
                        esm_bearing_count = 0;
                        esm_lob_max_range = 0.0;
                    }
                }
            }

            if (detected) {
                ++snap.total_visible_tracks;
                if (snap.track_count >= MAX_SNAPSHOT_TRACKS) continue;
                if (snap.track_count >= snap.tracks.size()) snap.tracks.emplace_back();
                TrackState& t = snap.tracks[snap.track_count++];
                t.id = friendly ? static_cast<uint64_t>(e.id) : persisted_contact->public_handle;
                // Hostile-side affiliation and platform type are not known
                // merely because a sensor has detected an object.
                t.side = friendly ? e.side : Side::Neutral;
                t.affiliation = friendly ? ContactAffiliation::Friendly :
                    (persisted_contact ? persisted_contact->affiliation : ContactAffiliation::Unknown);
                t.is_missile = friendly ? (e.is_missile ? 1 : 0) : 0;
                // Platform-domain flags are sent only for own units; they must
                // never reveal an unidentified foreign contact's true class.
                t.is_submarine = friendly && e.is_submarine ? 1 : 0;
                t.is_aircraft = friendly && e.contact_type == "air" ? 1 : 0;
                // Foreign domains come from this side's sensor-assessed classification. A unit identified
                // by name and class, also by its radar alone, is known to be what that class is (GR-005).
                const std::string known_domain = friendly || (persisted_contact && persisted_contact->platform_identified) ? e.contact_type :
                    (persisted_contact && persisted_contact->classified
                        ? persisted_contact->contact_type : std::string{});
                if (friendly && sim_time <= e.guided_on_until_sec) {
                    t.missile_warning = 1;
                    t.missile_warning_deg = static_cast<float>(e.guided_on_deg);
                }
                if (friendly && sim_time <= e.wake_until_sec) {
                    t.wake_warning = 1;
                    t.wake_bearing_deg = static_cast<float>(e.wake_bearing_deg);
                    t.wake_track_deg = static_cast<float>(e.wake_track_deg);
                }
                t.known_torpedo = !friendly && known_domain == "torpedo" ? 1 : 0;
                if (known_domain == "air") t.platform_domain = PlatformDomain::Air;
                else if (known_domain == "subsurface" || known_domain == "submarine" || known_domain == "torpedo")
                    t.platform_domain = PlatformDomain::Subsurface;
                else if (game_auto_classification::is_missile(known_domain)) t.platform_domain = PlatformDomain::Air;
                else if (known_domain == "surface") t.platform_domain = PlatformDomain::Surface;
                else if (known_domain == "land") t.platform_domain = PlatformDomain::Land;
                else t.platform_domain = PlatformDomain::Unknown;
                std::snprintf(t.symbol, sizeof(t.symbol), "%s", known_symbol(e, friendly, persisted_contact, known_domain).c_str());
                t.radar_active = friendly ? (e.has_current_radar_emission() ? 1 : 0)
                                          : (persisted_contact && persisted_contact->observed_radar_active ? 1 : 0);
                t.radar_damaged = friendly && e.radar_damaged ? 1 : 0;
                if (friendly) {
                    const auto percent = [](double value) { return static_cast<uint8_t>(std::clamp(std::ceil(value), 0.0, 100.0)); };
                    t.fire_pct = percent(e.damage.fire_pct); t.flood_pct = percent(e.damage.flood_pct);
                    t.steering = e.damage.rudder_jammed ? 1 : e.damage.rudder_disabled ? 2 : 0;
                    t.power_out = e.damage.power_out ? 1 : 0; t.bridge_out = e.damage.bridge_out ? 1 : 0;
                    t.abandoned = e.damage.abandoned() ? 1 : 0;
                    t.sensors_lost = static_cast<uint8_t>(std::clamp(e.damage.sensors_lost, 0, 255));
                }
                t.radar_emcon = EmconMode::Passive; // No commanded mode for foreign contacts.
                t.classified = classified ? 1 : 0;
                t.platform_identified = friendly || (persisted_contact && persisted_contact->platform_identified) ? 1 : 0;
                if (t.platform_identified) {
                    std::snprintf(t.nationality, sizeof(t.nationality), "%s", e.nationality);
                    std::snprintf(t.class_name, sizeof(t.class_name), "%s", e.class_name);
                    t.catalog_id = static_cast<uint32_t>(e.platform_source_id);
                }
                t.motion_known = friendly ? 1 :
                    (persisted_contact && persisted_contact->motion_known ? 1 : 0);
                t.solution = friendly ? ContactSolution::Exact :
                    (persisted_contact && bearing_only ? ContactSolution::BearingOnly :
                     persisted_contact && (persisted_contact->kind == ContactKind::PassiveFix || persisted_contact->kind == ContactKind::SonarFix || persisted_contact->kind == ContactKind::VisualSighting) ? ContactSolution::PassiveFix :
                     persisted_contact && persisted_contact->kind == ContactKind::ActiveSonarEcho ? ContactSolution::ActiveSonarEcho :
                     ContactSolution::RadarTrack);
                t.fcs_quality = persisted_contact ? persisted_contact->fcs_quality : FireControlQuality::None;
                t.solution_age_sec = persisted_contact
                    ? static_cast<float>(std::max(0.0, sim_time - persisted_contact->last_update_sec))
                    : 0.0f;
                t.bearing_deg = static_cast<float>(bearing_deg);
                t.bearing_origin_x_nm = static_cast<float>(bearing_origin_x);
                t.bearing_origin_y_nm = static_cast<float>(bearing_origin_y);
                t.esm_bearing_count = esm_bearing_count;
                t.esm_live_bearing_count = persisted_contact && esm_bearing_count
                    ? persisted_contact->esm_live_bearing_count : 0;
                if (persisted_contact && esm_bearing_count >= 1) {
                    t.esm_observer1_id = persisted_contact->esm_sensor1_id;
                    t.esm_receiver1_id = persisted_contact->esm_receiver1_id;
                }
                if (persisted_contact && esm_bearing_count >= 2) {
                    t.esm_observer2_id = persisted_contact->esm_sensor2_id;
                    t.esm_receiver2_id = persisted_contact->esm_receiver2_id;
                }
                if (persisted_contact && esm_bearing_count >= 1)
                    t.esm_bearing_error_deg = static_cast<float>(persisted_contact->esm_bearing_error_deg);
                if (persisted_contact && esm_bearing_count >= 2)
                    t.esm_bearing2_error_deg = static_cast<float>(persisted_contact->esm_bearing2_error_deg);
                if (persisted_contact && esm_bearing_count >= 1)
                    std::snprintf(t.emitter, sizeof(t.emitter), "%s", persisted_contact->emitter.data());
                t.esm_lob_max_range_nm = static_cast<float>(esm_lob_max_range);
                t.esm_bearing2_deg = static_cast<float>(bearing2_deg);
                t.esm_bearing2_origin_x_nm = static_cast<float>(bearing2_origin_x);
                t.esm_bearing2_origin_y_nm = static_cast<float>(bearing2_origin_y);
                if (bearing_only) {
                    // A LOB has a plot anchor only. Never reconstruct a fix from history.
                    t.x_nm = static_cast<float>(persisted_contact->estimated_x_nm);
                    t.y_nm = static_cast<float>(persisted_contact->estimated_y_nm);
                    t.uncertainty_major_nm = t.uncertainty_minor_nm = 0;
                } else if (!friendly && persisted_contact) {
                    t.x_nm = static_cast<float>(persisted_contact->estimated_x_nm);
                    t.y_nm = static_cast<float>(persisted_contact->estimated_y_nm);
                    t.uncertainty_major_nm = static_cast<float>(persisted_contact->uncertainty_major_nm);
                    t.uncertainty_minor_nm = static_cast<float>(persisted_contact->uncertainty_minor_nm);
                } else {
                    t.x_nm = static_cast<float>(e.x_nm);
                    t.y_nm = static_cast<float>(e.y_nm);
                }
                t.heading_deg = static_cast<float>(friendly ? e.heading_deg :
                    (persisted_contact && persisted_contact->motion_known
                        ? persisted_contact->estimated_heading_deg : 0.0));
                t.speed_kts = static_cast<float>(friendly ? e.speed_kts :
                    (persisted_contact && persisted_contact->motion_known
                        ? persisted_contact->estimated_speed_kts : 0.0));
                if (friendly && !e.is_missile) {
                    t.ordered_heading_deg = static_cast<float>(e.ordered_heading_deg.value_or(e.heading_deg));
                    t.ordered_speed_kts = static_cast<float>(e.ordered_speed_kts.value_or(e.astern ? -e.speed_kts : e.speed_kts));
                    t.speed_limit_kts = static_cast<float>(speed_limit_kts(e));
                    t.max_speed_kts = static_cast<float>(e.base_max_speed_kts);
                    t.sea_limited = e.handles_as_ship() && t.speed_limit_kts < static_cast<float>(e.max_speed_kts) &&
                        sea_limit_kts(e) <= t.speed_limit_kts ? 1 : 0;
                    if (const auto water = e.vertical.domain == OperatingDomain::Air ? std::nullopt : water_at(e.x_nm, e.y_nm)) {
                        t.water_from_m = static_cast<float>(water->from_m); t.water_to_m = static_cast<float>(water->to_m);
                    }
                    t.sea_limit_kts = e.handles_as_ship() ? static_cast<float>(sea_limit_kts(e)) : 0.0f;
                    t.press_on = e.press_on ? 1 : 0;
                    t.astern = e.astern ? 1 : 0;
                    t.helm = e.helm;
                    t.routes_finished = e.routes_finished;
                    describe_flight(e, t);
                    t.computer_commanded = e.computer_commanded ? 1 : 0;
                    t.follow_nm = static_cast<float>(e.follow_nm);
                    for (const uint32_t followed : e.following) {
                        const Entity* unit = find_by_id(followed);
                        const SideContact* contact = unit && unit->side != e.side ? contact_for(e.side, followed) : nullptr;
                        if (t.follow_count < MAX_FOLLOWED && (contact || (unit && unit->side == e.side)))
                            t.follow[t.follow_count++] = !contact || debug_truth ? followed : contact->public_handle;
                    }
                    if (const SideContact* prey = e.ramming_id ? contact_for(e.side, e.ramming_id) : nullptr)
                        t.ram_target = debug_truth ? e.ramming_id : prey->public_handle;
                    t.aground_min = static_cast<float>(e.aground_until_sec >= 0.0 ? std::max(1.0, (e.aground_until_sec - sim_time) / 60.0) : 0.0);
                    t.unmanned_control = static_cast<uint8_t>(e.unmanned.control());
                    t.control_link = static_cast<uint8_t>(e.unmanned.via);
                    t.link_jammed = e.unmanned.jammed ? 1 : 0;
                    t.can_call_up = !e.unmanned.fitted || !can_call_up(e) ? 0 : e.unmanned.coming_up ? 2 : 1;
                    t.navigation_lost = e.unmanned.lost ? 1 : 0;
                    t.link_jammer = !e.link_jammer.fitted ? 0 : e.link_jammer.on ? 2 : 1;
                    t.take_over_min = static_cast<float>(e.unmanned.direct_at_sec >= 0.0 ? std::max(1.0, (e.unmanned.direct_at_sec - sim_time) / 60.0) : 0.0);
                    if (e.unmanned.waiting) { // Show the order that is waiting, not the one it replaces.
                        t.ordered_heading_deg = e.unmanned.waiting->target_heading_deg;
                        t.ordered_speed_kts = e.unmanned.waiting->target_speed_kts;
                        if (e.unmanned.waiting->set_elevation) t.ordered_elevation_m = e.unmanned.waiting->target_elevation_m;
                    }
                    t.engine_readiness = static_cast<uint8_t>(e.readiness);
                    t.underway_min = static_cast<float>(e.underway_at_sec >= 0.0 ? std::max(1.0, (e.underway_at_sec - sim_time) / 60.0) : 0.0);
                    t.joined = !e.joined_id ? 0 : e.joined_as_striker ? 2 : 1;
                    t.route_loop = e.route_loop && !e.route.empty() ? 1 : 0;
                    t.route_passed = e.route_passed;
                    if (!e.route.empty() && e.route_hold_until_sec >= 0.0)
                        t.route_hold_min = static_cast<float>(std::max(0.01, (e.route_hold_until_sec - sim_time) / 60.0));
                    for (const auto& point : e.route) {
                        if (t.route_count == MAX_ROUTE_POINTS) break;
                        t.route_x_nm[t.route_count] = static_cast<float>(point.x_nm);
                        t.route_y_nm[t.route_count] = static_cast<float>(point.y_nm);
                        t.route_orders[t.route_count++] = point.orders;
                    }
                }
                t.missile_estimated_impact_sec = -1.0f;
                if (friendly && !e.is_missile && e.vertical.domain != OperatingDomain::Air) {
                    t.cavitating = e.acoustic_cavitating ? 1 : 0;
                    t.thermal_layer_m = static_cast<float>(game_acoustic_layer::layer_depth_m(thermal_layer));
                }
                if (friendly && !e.is_missile &&
                    (e.vertical_limits.controllable || e.vertical.altitude_m)) {
                    const double elevation = game_vertical_motion::elevation_m(e.vertical);
                    t.elevation_known = 1;
                    t.elevation_controllable = e.vertical_limits.controllable ? 1 : 0;
                    t.em_mast_deployed = e.vertical.em_mast_deployed ? 1 : 0;
                    t.can_crash_dive = e.can_crash_dive ? 1 : 0;
                    if (e.battery.fitted()) {
                        namespace power = game_submarine_battery;
                        const bool diesels = e.diesels_running() && !e.damage.power_out;
                        const double rate = power::rate_per_hour(e.battery, e.speed_kts, e.base_max_speed_kts, diesels);
                        t.battery_pct = static_cast<int8_t>(std::lround(e.battery.level() * 100.0));
                        t.battery_rate_pct_per_hour = static_cast<float>(100.0 * rate / e.battery.capacity);
                        t.battery_hours = static_cast<float>(power::hours_left(e.battery, rate));
                        if (e.battery.aip_capacity > 0.0)
                            t.aip_pct = static_cast<int8_t>(std::lround(100.0 * e.battery.aip_left / e.battery.aip_capacity));
                        t.snorkel_deployed = e.vertical.snorkel_deployed ? 1 : 0;
                        t.diesels_running = diesels ? 1 : 0;
                    }
                    t.elevation_m = static_cast<float>(elevation);
                    t.ordered_elevation_m = static_cast<float>(
                        e.vertical.ordered_elevation_m.value_or(elevation));
                    t.vertical_rate_mps = static_cast<float>(e.vertical.vertical_rate_mps);
                    t.min_elevation_m = static_cast<float>(e.vertical_limits.min_elevation_m);
                    t.max_elevation_m = static_cast<float>(e.vertical_limits.max_elevation_m);
                }
                if (!friendly && persisted_contact && persisted_contact->height_time_sec >= 0.0 &&
                    sim_time - persisted_contact->height_time_sec <= CONTACT_HEIGHT_VALID_SEC) {
                    t.elevation_known = 1;
                    t.elevation_m = static_cast<float>(persisted_contact->height_m);
                }
                if (friendly && e.is_missile && e.vertical.domain == OperatingDomain::Air && e.vertical.altitude_m) {
                    t.elevation_known = 1; // For its map label.
                    t.elevation_m = static_cast<float>(*e.vertical.altitude_m);
                    t.vertical_rate_mps = static_cast<float>(e.vertical.vertical_rate_mps);
                }
                if (friendly && e.is_missile && e.speed_kts > 0.0) {
                    // Before lock, estimate to the launch aim point. A bearing-only
                    // launch has no range, so it has no estimate either.
                    const auto& launch = e.missile_launch;
                    const bool inertial = e.missile_guidance == MissileGuidance::Midcourse ||
                        e.missile_guidance == MissileGuidance::Search;
                    if (inertial && !launch.bearing_only && !launch.aim_reached) {
                        t.missile_estimated_impact_sec = static_cast<float>(
                            game_missile_guidance::remaining_nm(launch, e.x_nm, e.y_nm) / e.speed_kts * 3600.0);
                        if (!launch.path.empty()) { // GR-047: shown like the route of a ship.
                            for (const auto& [x, y] : launch.path) {
                                t.route_x_nm[t.route_count] = static_cast<float>(x);
                                t.route_y_nm[t.route_count++] = static_cast<float>(y);
                            }
                            t.route_x_nm[t.route_count] = static_cast<float>(launch.aim_x_nm);
                            t.route_y_nm[t.route_count++] = static_cast<float>(launch.aim_y_nm);
                        }
                    } else if (const Entity* target = inertial ? nullptr : find_by_id(e.target_id);
                               target && target->alive) {
                        // A seeker sees its target. A SAM goes where the side's track is.
                        const SideContact* track = e.munition.kind == Munition::Sam ? contact_for(e.side, target->id) : nullptr;
                        const bool tracked = track && is_positional(track->kind);
                        t.missile_estimated_impact_sec = static_cast<float>(game_missile_guidance::intercept_seconds(
                            (tracked ? track->estimated_x_nm : target->x_nm) - e.x_nm,
                            (tracked ? track->estimated_y_nm : target->y_nm) - e.y_nm,
                            tracked ? track->estimated_heading_deg : target->course_made_good_deg(),
                            tracked ? (track->motion_known ? track->estimated_speed_kts : 0.0) : target->speed_kts, e.speed_kts));
                    }
                }
                if (friendly && e.munition.kind == Munition::Torpedo && e.munition.fast.kts > 0.0) {
                    t.torpedo_speed = torpedo_speed_of(e);
                    t.torpedo_has_medium = e.munition.medium.kts > 0.0 ? 1 : 0;
                    t.on_wire = e.munition.wire_guided ? 1 : 0;
                }
                if (friendly && e.is_missile && e.fired_at_id) {
                    const SideContact* aimed = contact_for(e.side, e.fired_at_id);
                    t.weapon_target_id = debug_truth ? e.fired_at_id : aimed ? aimed->public_handle : 0;
                }
                if (!friendly && persisted_contact) describe_threat(viewer_side, *persisted_contact, t);
                t.dp = static_cast<int16_t>(friendly ? e.dp : 0);
                t.max_dp = static_cast<int16_t>(friendly ? e.max_dp : 0);
                t.chaff_count = static_cast<uint8_t>(friendly ? e.chaff_count : 0);
                t.chaff_active = (friendly && e.chaff_timer_sec > 0.0) ? 1 : 0;
                t.gun_cooldown_sec = static_cast<uint8_t>(friendly ? std::ceil(e.gun_cooldown_sec) : 0);
                t.gun_range_nm = static_cast<float>(friendly ? gun_reach_nm(e) : 0.0);
                t.missile_ammo = static_cast<uint32_t>(friendly ? std::max(e.ammo, 0) : 0);
                t.alt_missile_ammo = static_cast<uint32_t>(friendly ? std::max(e.alt_ammo, 0) : 0);
                t.gun_ammo = static_cast<uint32_t>(friendly ? std::max(e.gun_ammo, 0) : 0);
                t.salvo_cooldown_sec = static_cast<uint8_t>(friendly ? std::ceil(e.salvo_cooldown_sec) : 0);
                t.weapon_range_nm = static_cast<float>(friendly ? anti_ship_reach_nm(e) : 0.0);
                t.nominal_gun_range_nm = static_cast<float>(debug_truth ? e.gun_range_nm : 0.0);
                t.nominal_weapon_range_nm = static_cast<float>(debug_truth ? std::max(e.weapon_range_nm, e.alt_weapon_range_nm) : 0.0);
                if (friendly) {
                    auto add_sensor_state = [&](int id, SensorFamily family, EmconMode mode, bool emitting, bool controllable,
                                                const char* name, const RingRange& ring, bool range_requires_emission) {
                        if (id <= 0 || t.sensor_count >= MAX_TRACK_SENSORS) return;
                        SensorState& state = t.sensors[t.sensor_count++]; state.sensor_id = static_cast<uint32_t>(id);
                        state.family = family; state.mode = mode; state.emitting = emitting ? 1 : 0; state.controllable = controllable ? 1 : 0;
                        std::snprintf(state.name, sizeof(state.name), "%s", name ? name : "Sensor");
                        const auto positive = [](double nm) { return static_cast<float>(std::isfinite(nm) && nm > 0.0 ? nm : 0.0); };
                        state.range_nm = positive(ring.current_nm);
                        state.range_basis = ring.basis;
                        state.nominal_range_nm = debug_truth ? positive(ring.nominal_nm) : 0.0f;
                        state.range_requires_emission = range_requires_emission ? 1 : 0;
                    };
                    for (const auto& radar : e.radars) {
                        add_sensor_state(radar.sensor_id, SensorFamily::Radar,
                            radar.mode_overridden ? radar.operating_mode : e.emcon_mode,
                            radar.mode_overridden ? radar.active_emitting : e.radar_active,
                            !e.radar_damaged, radar.name, radar_ring(e, radar), true);
                    }
                    for (const auto& sonar : e.sonars) {
                        const bool use_active_range = sonar.active_capable && sonar.active_emitting;
                        const bool use_passive_range = !use_active_range && sonar.passive_capable;
                        add_sensor_state(sonar.sensor_id, SensorFamily::Sonar,
                            sonar.operating_mode, sonar.active_emitting, sonar.active_capable,
                            sonar.name, sonar_ring(e, sonar, !use_passive_range), !use_passive_range);
                    }
                    for (const auto& receiver : e.esm_receivers) add_sensor_state(receiver.sensor_id, SensorFamily::ESM,
                        EmconMode::Passive, false, false, receiver.name, RingRange{}, false);
                    for (size_t sig = 0; sig < 5; ++sig) {
                        double best = 0.0;
                        for (const auto& radar : e.radars)
                            if (radar.surface_search)
                                best = std::max(best, radar_ring_nm(e, radar, sig, false));
                        t.surface_radar_range_nm[sig] = static_cast<float>(best);
                    }
                    t.active_sonar_range_nm = static_cast<float>(e.active_sonar_range_nm);
                    t.esm_range_nm = static_cast<float>(e.esm_range_nm);
                    t.radar_emcon = e.emcon_mode;
                }
                if (friendly) {
                    std::snprintf(t.weapon_name, sizeof(t.weapon_name), "%s", e.weapon_name);
                    std::snprintf(t.alt_weapon_name, sizeof(t.alt_weapon_name), "%s", e.alt_weapon_name);
                    auto add_weapon = [&](uint8_t id, uint8_t type, const char* name, int ammo,
                                          int max_ammo, double range, double speed, int damage,
                                          double cooldown) {
                        if (!name || name[0] == '\0' || t.weapon_count >= MAX_TRACK_WEAPONS) return;
                        WeaponState& w = t.weapons[t.weapon_count++];
                        w.weapon_id = id;
                        w.weapon_type = type;
                        w.ammo = static_cast<uint32_t>(std::max(ammo, 0));
                        w.ready = (ammo > 0 && cooldown <= 0.0) ? 1 : 0;
                        w.max_ammo = static_cast<uint32_t>(std::max(max_ammo, 0));
                        w.cooldown_sec = static_cast<uint8_t>(std::clamp(static_cast<int>(std::ceil(cooldown)), 0, 255));
                        w.range_nm = static_cast<float>(range);
                        w.speed_kts = static_cast<float>(speed);
                        w.damage_dp = static_cast<int16_t>(damage);
                        std::snprintf(w.name, sizeof(w.name), "%s", name);
                    };
                    // Publish the canonical catalogue-backed inventory. The
                    // legacy launch slots retain IDs 0/1/2 for the currently
                    // implemented anti-ship missile, alternate missile and gun.
                    // Weapons without usable performance data stay visible but
                    // are explicitly unavailable.
                    uint8_t next_inventory_id = 3;
                    for (const auto& item : e.weapon_inventory) {
                        if (t.weapon_count >= MAX_TRACK_WEAPONS || next_inventory_id == 255) break;
                        WeaponState w{};
                        const bool primary = item.catalogue_id == e.weapon_catalogue_id;
                        const bool alternate = item.catalogue_id == e.alt_weapon_catalogue_id;
                        const bool gun = item.catalogue_id == e.gun_catalogue_id;
                        const bool supported = item.supported_by_current_employment_model &&
                                               item.quantity > 0;
                        w.weapon_id = primary ? 0 : alternate ? 1 : gun ? 2 : next_inventory_id++;
                        w.weapon_type = item.category == WeaponInventoryCategory::Gun ? 2 :
                                        item.category == WeaponInventoryCategory::Torpedo ? 4 :
                                        supported ? 1 : 3;
                        w.ammo = static_cast<uint32_t>(std::max(item.quantity, 0));
                        w.max_ammo = static_cast<uint32_t>(std::max(item.max_quantity, 0));
                        w.ready = supported ? 1 : 0;
                        w.bearing_only_launch = supported && item.bearing_only_launch ? 1 : 0;
                        w.path_points = supported ? item.path_points : 0;
                        if (item.payload.straight) { // GR-072: one launch empties one mount.
                            for (const auto& mount : item.arcs) {
                                w.spread = static_cast<uint8_t>(std::max<int>(w.spread, mount.tubes));
                                w.spreads_ready += !mount.wrecked && mount.rounds > 0 && mount.ready_sec <= sim_time ? 1 : 0;
                            }
                            w.ready = supported && w.spreads_ready > 0 ? 1 : 0;
                        }
                        w.range_nm = static_cast<float>(item.max_range_nm);
                        w.surface_range_nm = static_cast<float>(item.surface_reach_nm());
                        const auto reach = weapon_reach(e, item);
                        w.reach_nm = static_cast<float>(reach.nm);
                        w.air_run_nm = item.surface_to_air ? static_cast<float>(air_run_nm(e, item)) : 0.0f;
                        w.limit = reach.limit;
                        w.popup = static_cast<uint8_t>(game_missile_flight::pop_up(item.catalogue_attributes));
                        w.arc = item.arc_now(item.category == WeaponInventoryCategory::Gun ? std::max(1, item.rounds_per_salvo) : 1);
                        w.speed_kts = static_cast<float>(item.speed_kts);
                        w.fast_speed_kts = static_cast<float>(item.payload.fast.kts);
                        w.fast_range_nm = static_cast<float>(item.payload.fast.range_nm);
                        w.medium_speed_kts = static_cast<float>(item.payload.medium.kts);
                        w.medium_range_nm = static_cast<float>(item.payload.medium.range_nm);
                        w.damage_dp = static_cast<int16_t>(std::clamp(
                            static_cast<int>(std::lround(item.damage_dp)), -32768, 32767));
                        std::snprintf(w.name, sizeof(w.name), "%s", item.name.c_str());
                        t.weapons[t.weapon_count++] = w;
                    }
                    // Countermeasures remain defensive stores, not weapon
                    // categories, but are published so the loadout is visible.
                    for (const auto& store : e.countermeasure_inventory) {
                        if (t.weapon_count >= MAX_TRACK_WEAPONS || next_inventory_id == 255) break;
                        WeaponState w{};
                        w.weapon_id = next_inventory_id++;
                        w.weapon_type = 5; // Defensive store / countermeasure.
                        w.ammo = static_cast<uint32_t>(std::max(store.quantity, 0));
                        w.max_ammo = static_cast<uint32_t>(std::max(store.max_quantity, 0));
                        w.ready = 0;
                        std::snprintf(w.name, sizeof(w.name), "%s", store.name.c_str());
                        t.weapons[t.weapon_count++] = w;
                    }
                }
                t.doctrine = friendly ? e.doctrine : Doctrine{};
                t.doctrine_own = friendly ? e.doctrine_own : 0;
                t.mission = friendly && !debug_truth ? e.mission : 0;
                const std::string display_name = friendly || t.platform_identified
                    ? std::string(e.name)
                    : contact_designators.format(
                        persisted_contact ? persisted_contact->contact_type : std::string("unknown"),
                        persisted_contact ? persisted_contact->track_number : 0);
                std::snprintf(t.label, sizeof(t.label), "%s", display_name.c_str());
            }
        }
        return snap;
    }

private:
    // Retain issued handles after contact expiry so a stale client reference
    // can never be reassigned to a different contact during this simulation.
    std::set<uint64_t> issued_contact_handles;

    // GR-023: how far each system reaches now, against a typical target. These
    // use only the unit's own state and the published weather. Land is left
    // out: a ring that shrank near a terrain screen would reveal it.
    struct RingRange { double current_nm = 0.0; double nominal_nm = 0.0; RangeBasis basis = RangeBasis::None; };
    static constexpr double RING_AIRCRAFT_ALTITUDE_M = 3000.0;
    static constexpr double RING_CONTACT_KTS = 8.0;

    GameDetectionEnvironment ring_environment(const Entity& observer, const Entity& target) const {
        auto result = evaluate_detection_environment(observer, target);
        result.radar_terrain = result.esm_terrain = 1.0;
        result.land_clutter = result.radar_size_step = 0;
        result.relative_bearing_deg = 0.0;
        return result;
    }

    double radar_ring_nm(const Entity& e, const RadarSensorRuntime& radar, size_t signature, bool aircraft) const {
        Entity target{};
        target.side = e.side; target.x_nm = e.x_nm; target.y_nm = e.y_nm;
        if (aircraft) {
            target.vertical.domain = OperatingDomain::Air;
            target.vertical.altitude_m = RING_AIRCRAFT_ALTITUDE_M;
        }
        const auto environment = ring_environment(e, target);
        if (!environment.electromagnetic_path) return 0.0; // Submerged.
        return game_sensor_detection::radar_reach(radar, signature, aircraft, environment)
            .ground_nm(environment.height_difference_m);
    }

    RingRange radar_ring(const Entity& e, const RadarSensorRuntime& radar) const {
        constexpr size_t medium = static_cast<size_t>(RadarSignature::Medium);
        if (radar.surface_search && radar.surface_detection_nm[medium] > 0.0)
            return {radar_ring_nm(e, radar, medium, false), radar.surface_detection_nm[medium], RangeBasis::Ship};
        if (radar.air_search && radar.air_detection_nm[medium] > 0.0)
            return {radar_ring_nm(e, radar, medium, true), radar.air_detection_nm[medium], RangeBasis::Aircraft};
        // Directors: the weapon checks use this range unchanged.
        return {e.vertical.electromagnetic_exposed() ? radar.nominal_range_nm : 0.0, radar.nominal_range_nm, RangeBasis::None};
    }

    // The range for a 50% chance, as the rulebook lists it.
    RingRange sonar_ring(const Entity& e, const SonarSensorRuntime& sonar, bool active) const {
        if (e.damage.power_out) return {};
        RingRange ring;
        ring.basis = sonar.submarine_search ? RangeBasis::Submarine : RangeBasis::Ship;
        ring.nominal_nm = active ? sonar.active_range_nm : sonar.acoustic_intercept ? 0.0 : sonar.passive_range_nm;
        if (ring.nominal_nm <= 0.0 || !sonar_array_ready(e, sonar)) return ring;
        Entity target{};
        target.side = e.side; target.x_nm = e.x_nm; target.y_nm = e.y_nm;
        target.heading_deg = 45.0; // Neither end-on nor broadside.
        target.speed_kts = RING_CONTACT_KTS;
        target.active_acoustic_target_strength_class = ActiveAcousticTargetStrengthClass::Medium;
        target.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Noisy;
        if (ring.basis == RangeBasis::Submarine) {
            target.is_submarine = true;
            target.passive_acoustic_noise_class = PassiveAcousticNoiseClass::Quiet;
            target.vertical.domain = OperatingDomain::Submerged;
            target.vertical.depth_m = game_acoustic_layer::array_depth_m(thermal_layer,
                sonar_streamed(sonar.array_type), e.is_submarine, e.vertical.depth_m); // Same side of the layer.
        }
        const auto environment = ring_environment(e, target);
        namespace detection = game_sensor_detection;
        const double own_speed = detection::sonar_searcher_speed(e, sonar);
        ring.current_nm = !active
            ? detection::passive_look(e, target, sonar, 0.0, sim_time, environment, {}).half_range_nm
            : game_sonar::blind(own_speed) ? 0.0
            : detection::active_half_range_nm(e, target, sonar.active_range_nm, sonar.band,
                sonar_streamed(sonar.array_type), own_speed, environment);
        return ring;
    }

    // How far a weapon can be used now, by the same rules as a launch, and what
    // holds it back. Zero reach when it cannot be fired at all.
    struct WeaponReach { double nm = 0.0; WeaponLimit limit = WeaponLimit::None; };
    WeaponReach weapon_reach(const Entity& ship, const WeaponInventoryItem& weapon) const {
        if (ship.weapons_out() || weapon.mounts_left <= 0) return {0.0, WeaponLimit::Damaged};
        const bool gun = weapon.category == WeaponInventoryCategory::Gun;
        const bool torpedo = weapon.category == WeaponInventoryCategory::Torpedo;
        if (weapon.quantity < (gun ? std::max(1, weapon.rounds_per_salvo) : 1) ||
            (!gun && !weapon.supported_by_current_employment_model)) return {};
        const bool under_water = ship.vertical.domain == OperatingDomain::Periscope ||
            ship.vertical.domain == OperatingDomain::Submerged;
        if (torpedo) {
            if (ship.vertical.domain == OperatingDomain::Air &&
                ship.vertical.altitude_m.value_or(0.0) > game_weapon_employment::TORPEDO_DROP_ALTITUDE_M)
                return {0.0, WeaponLimit::TooHigh};
        } else if (gun || weapon.surface_to_air || weapon.role == "asw") {
            if (under_water) return {0.0, WeaponLimit::Submerged};
        } else if (ship.vertical.depth_m > game_vertical_motion::MAX_MISSILE_LAUNCH_DEPTH_M) {
            return {0.0, WeaponLimit::TooDeep};
        }
        WeaponReach reach{weapon.surface_to_air ? air_run_nm(ship, weapon) : weapon.max_range_nm};
        const auto cap = [&](double nm, WeaponLimit limit) { if (nm < reach.nm) reach = {nm, limit}; };
        if (weapon.surface_to_air && !has_working_height_radar(ship))
            cap(game_radar_altitude::SAM_WITHOUT_HEIGHT_RADAR_NM, WeaponLimit::HeightRadar);
        if (weapon.director_required)
            cap(std::max(game_fire_control::director_reach_nm(ship, weapon.director_roles),
                gun && (ship.optical_director || weapon.local_control) ? gun_sight_nm(ship) : 0.0), WeaponLimit::FireControlRadar);
        return reach;
    }

    double gun_reach_nm(const Entity& ship) const {
        if (ship.weapon_inventory.empty()) return ship.gun_range_nm; // Units built without a catalogue.
        double reach = 0.0;
        for (const auto& weapon : ship.weapon_inventory)
            if (weapon.category == WeaponInventoryCategory::Gun &&
                game_weapon_employment::lists(weapon.target_domains, "surface"))
                reach = std::max(reach, weapon_reach(ship, weapon).nm);
        return reach;
    }

    double anti_ship_reach_nm(const Entity& ship) const {
        if (ship.weapon_inventory.empty()) return ship.weapon_range_nm;
        double reach = 0.0;
        for (const auto& weapon : ship.weapon_inventory)
            if (weapon.category == WeaponInventoryCategory::Missile &&
                (weapon.catalogue_id == ship.weapon_catalogue_id || weapon.catalogue_id == ship.alt_weapon_catalogue_id))
                reach = std::max(reach, weapon_reach(ship, weapon).nm);
        return reach;
    }

public:
    // Pure SONAR geometry result/helper is public so deterministic geometry
    // regression tests can validate it without reaching through simulation state.
    using SonarBearingFix = game_side_knowledge::SonarBearingFix;
    static SonarBearingFix select_sonar_bearing_fix(
        const std::vector<SonarObservation>& source, double now_sec) {
        return game_side_knowledge::select_sonar_bearing_fix(source, now_sec);
    }

private:
    // GR-014 2.1: phase-local environmental inputs, independent of sensor rolls.
public:
    GameDetectionEnvironment evaluate_detection_environment(
            const Entity& observer, const Entity& target) const {
        const auto horizon = GameSensorEnvironment::evaluate_horizon(
            observer.vertical, observer.game_horizon_category,
            target.vertical, target.game_horizon_category,
            game_horizon_catalog, game_surface_horizon_scale_nm);
        // Sight needs no antenna mast: a raised periscope is enough.
        auto observer_eye = observer.vertical, target_shape = target.vertical;
        observer_eye.em_mast_deployed = observer_eye.domain == OperatingDomain::Periscope;
        target_shape.em_mast_deployed = target_shape.domain == OperatingDomain::Periscope;
        auto sight = GameSensorEnvironment::evaluate_horizon(
            observer_eye, observer.game_horizon_category,
            target_shape, target.game_horizon_category,
            game_horizon_catalog, game_surface_horizon_scale_nm);
        const auto terrain = game_sensor_environment.terrain_factors(
            observer.x_nm, observer.y_nm, target.x_nm, target.y_nm, horizon.near_surface_pair);
        GameDetectionEnvironment result{observer.vertical.domain, target.vertical.domain, horizon.applicable,
            terrain.radar, terrain.esm,
            horizon.limit_nm, game_radar_visibility_scale,
            game_radar_visibility_limit_nm,
            sight.applicable && terrain.radar > 0.0, sight.limit_nm};
        result.sea_state = sea_state;
        result.thermal_layer = thermal_layer;
        result.sonar = sonar_conditions;
        set_water_between(result.sonar, observer.x_nm, observer.y_nm, target.x_nm, target.y_nm);
        if (const auto memory = sonar_memory.find({observer.id, target.id}); memory != sonar_memory.end()) {
            const auto turn = [&](double time) {
                return game_sensor_detection::sonar_turn(target.id, observer.id, time);
            };
            const auto& held = memory->second;
            result.sonar.alerted = held.last_sec >= 0.0 && turn(held.first_sec) < turn(sim_time) &&
                sim_time - held.last_sec <= game_sonar::ALERTED_FOR_SEC;
            result.sonar.contact_held = held.passive_last_sec >= 0.0 &&
                turn(held.passive_first_sec) < turn(sim_time) &&
                sim_time - held.passive_last_sec <= game_radar_altitude::TACTICAL_TURN_SEC;
        }
        if (target.vertical.domain == OperatingDomain::Air && target.vertical.altitude_m) {
            result.target_altitude_m = *target.vertical.altitude_m;
            result.target_very_low =
                *target.vertical.altitude_m <= game_vertical_motion::VERY_LOW_ALTITUDE_M;
            result.height_difference_m = *target.vertical.altitude_m -
                (observer.vertical.domain == OperatingDomain::Air
                    ? observer.vertical.altitude_m.value_or(*target.vertical.altitude_m) : 0.0);
        } else if (observer.vertical.domain == OperatingDomain::Air) {
            result.height_difference_m = observer.vertical.altitude_m.value_or(0.0);
        }
        // GR-020: clutter, ducting, formations and the radar's arc.
        result.rain_clutter = game_radar_altitude::rain_clutter(game_sensor_environment.rain);
        result.target_low = target.vertical.domain == OperatingDomain::Air && target.vertical.altitude_m &&
            *target.vertical.altitude_m <= game_radar_altitude::LOW_ALTITUDE_M;
        result.land_clutter = game_sensor_environment.land_clutter(observer.x_nm, observer.y_nm,
            target.x_nm, target.y_nm, std::max(distance(observer, target), horizon.limit_nm));
        result.relative_bearing_deg = std::remainder(
            std::atan2(target.x_nm - observer.x_nm, target.y_nm - observer.y_nm) / game_esm::rad -
                observer.heading_deg, 360.0);
        namespace duct = game_radar_altitude;
        const auto very_low = [](const Entity& unit) {
            return unit.vertical.domain == OperatingDomain::Air && unit.vertical.altitude_m &&
                *unit.vertical.altitude_m <= game_vertical_motion::VERY_LOW_ALTITUDE_M;
        };
        const auto antenna_m = [&](const Entity& unit) {
            if (unit.vertical.domain == OperatingDomain::Air) return duct::VERY_LOW_DUCT_M;
            if (unit.vertical.domain != OperatingDomain::Surface) return 1.0;
            return unit.displacement_t > 0.0 && !unit.is_submarine ? duct::duct_antenna_m(unit.size_letter())
                                                                  : game_horizon_catalog.height_m(unit.game_horizon_category);
        };
        if (game_sensor_environment.duct != duct::RadarDuct::None && horizon.applicable &&
            (observer.vertical.domain != OperatingDomain::Air || very_low(observer)) &&
            (target.vertical.domain != OperatingDomain::Air || result.target_very_low)) {
            const auto reach = [&](double observer_m) {
                return duct::ducted_line_of_sight_nm(game_sensor_environment.duct, observer_m, antenna_m(target)); };
            const bool deep = game_sensor_environment.duct == duct::RadarDuct::Surface;
            // Sea-skimming aircraft are inside any duct that Small ships can use. The Jumpstart's example gives them the range of a Small ship.
            const double height = very_low(observer) ? duct::SMALL_DUCT_M : antenna_m(observer);
            if (deep || height <= game_sensor_environment.duct_max_antenna_m) result.ducted_horizon_nm = reach(height);
            // The rules let a Medium ship's targeting complex use an evaporative duct as a Small ship.
            if (!deep && observer.vertical.domain == OperatingDomain::Surface && observer.size_letter() == 'B' &&
                duct::SMALL_DUCT_M <= game_sensor_environment.duct_max_antenna_m)
                result.targeting_horizon_nm = reach(duct::SMALL_DUCT_M);
        }
        if (target.vertical.domain == OperatingDomain::Air && !target.is_missile) {
            const auto company = std::count_if(entities.begin(), entities.end(), [&](const Entity& other) {
                return other.alive && !other.is_missile && other.side == target.side &&
                    other.vertical.domain == OperatingDomain::Air && distance(other, target) <= 1.0;
            });
            result.radar_size_step = company >= 9 ? 2 : company >= 3 ? 1 : 0;
            result.visual_group = 1 + result.radar_size_step;
        }
        if (result.visual_path && !observer.visual_sensors.empty())
            evaluate_sighting(observer, target, result);
        return result;
    }

    // 5.2.9.5: wind, ice and cloud keep a duct from forming. Unlisted wind follows the sea.
    void mind_duct_weather() {
        using Duct = game_radar_altitude::RadarDuct;
        auto& duct = game_sensor_environment.duct;
        if (duct == Duct::None) return;
        const double wind = wind_from_deg ? wind_kts : duct == Duct::Evaporative ? game_air_operations::usual_wind_kts(sea_state) : 0.0;
        double cloud = 0.0;
        for (const auto& layer : sighting.clouds) cloud = std::max(cloud, layer.cover);
        const char* why = duct == Duct::Evaporative
            ? (wind > 30.0 ? "wind over 30 kt" : sonar_conditions.ice != game_sonar::Ice::None ? "sea ice" : cloud > 0.5 ? "heavy cloud" : nullptr)
            : (wind > 5.0 ? "wind over 5 kt" : cloud > 0.25 ? "cloud" : nullptr);
        if (!why) return;
        log_event("ENVIRONMENT: no radar duct can form: %s", why);
        duct = Duct::None;
    }

private:

    // GR-021: light, weather, motion, background, clouds and cueing.
    void evaluate_sighting(const Entity& observer, const Entity& target, GameDetectionEnvironment& result) const {
        namespace sight = game_visual;
        const bool from_air = observer.vertical.domain == OperatingDomain::Air;
        const bool to_air = target.vertical.domain == OperatingDomain::Air;
        const bool at_periscope_depth = target.vertical.domain == OperatingDomain::Periscope;
        result.target_firing = target.visual_flash_until_sec >= sim_time;
        result.night = sighting.is_night(sim_time, map_center_lat, map_center_lon);
        double visibility = sighting.visibility(result.night, game_sensor_environment.rain, sim_time);
        const double height_o = observer.vertical.altitude_m.value_or(0.0);
        const double height_t = target.vertical.altitude_m.value_or(0.0);
        if (!sighting.clouds.empty() && (from_air || to_air)) {
            const double chance = sighting.gap_chance(height_o, height_t, units::nm_to_m(distance(observer, target)));
            // A gap serves both ways, so the throw belongs to the pair.
            const auto pair = std::minmax(observer.id, target.id);
            if (game_radar_detection_roll(pair.first, pair.second, 0x34000000,
                    std::floor(sim_time / game_radar_altitude::TACTICAL_TURN_SEC)) >= chance) {
                result.visual_path = false;
                return;
            }
        }
        double steps = 0.0;
        if (!to_air && !at_periscope_depth && target.speed_kts <= 5.0) steps -= 1.0;
        if (!to_air && !from_air && !at_periscope_depth && result.night && target.speed_kts >= 20.0) steps += 1.0;
        if (from_air && !to_air && height_o <= game_radar_altitude::LOW_ALTITUDE_M) steps -= 2.0; // Haze.
        if (from_air && at_periscope_depth) {
            result.submarine_hull = target.speed_kts >= 8.0;
            if (!result.submarine_hull && !result.night && visibility >= 70.0) {
                result.submarine_hull = true;
                steps -= 2.0;
            }
        }
        visibility = sight::shift_visibility(visibility, steps);
        if (result.night && target.visual_flash_until_sec >= sim_time)
            visibility = sight::shift_visibility(visibility, target.visual_flash_steps, 70.0);
        result.visibility_percent = visibility;

        const auto* known = contact_for(observer.side, target.id);
        if (known && sim_time - known->last_evidence_sec <= 60.0) result.sight_bonus += 0.20; // Cued.
        if (from_air && observer.maritime_patrol) result.sight_bonus += 0.20;
        if (!to_air && !at_periscope_depth) {
            const bool small = target.visual_size() >= 4;
            if (target.speed_kts <= 10.0 && std::any_of(game_sensor_environment.terrain_screens.begin(),
                    game_sensor_environment.terrain_screens.end(), [&](const GameTerrainScreen& land) {
                        return land.land_clutter > 0 && std::hypot(
                            target.x_nm - std::clamp(target.x_nm, land.min_x_nm, land.max_x_nm),
                            target.y_nm - std::clamp(target.y_nm, land.min_y_nm, land.max_y_nm)) <= 3.0;
                    }))
                result.sight_bonus -= (small ? 0.20 : 0.10) + (result.night ? 0.10 : 0.0);
            const double aspect = std::abs(std::sin((std::atan2(observer.x_nm - target.x_nm,
                observer.y_nm - target.y_nm) / game_esm::rad - target.heading_deg) * game_esm::rad));
            if (target.visual_size() == 5 && aspect < 0.342) result.sight_bonus -= 0.10; // Within 20 degrees of the bow or stern.
        }
        if (const auto side = platform_contacts.find(observer.side); side != platform_contacts.end())
            if (const auto log = side->second.find(observer.id); log != side->second.end())
                if (const auto record = log->second.find(target.id); record != log->second.end())
                    for (const auto& seen : record->second.visual_observations)
                        result.visually_held |= sim_time - seen.time_sec <= 25.0;
    }

    // Phase-local metadata identifies a successful physical radar without
    // choosing a primary solution until side contact processing. References
    // are valid because entities/equipment are not mutated between these phases.
    using TargetEvidenceReport = game_side_knowledge::TargetEvidenceReport<Entity>;
    using DetectionEvidencePhase = std::map<Side, std::vector<TargetEvidenceReport>>;
    using SideKnowledgePhase = std::map<Side, game_side_knowledge::SideReports<Entity>>;
    static constexpr double CONTACT_DROP_SEC = game_track_management::contact_retention_sec;

    // 5.4.6.5: of two passive contacts within 5 degrees, the one with the
    // better direct-path chance hides the other; equal chances favour the
    // closer. Equally noisy contacts and torpedoes do not hide each other.
    void find_masked_sonar_contacts(game_sensor_availability::Phase& availability) const {
        struct Heard { const Entity* unit; double bearing, range, chance; };
        for (const auto& sensor : entities) {
            if (!sensor.alive || sensor.is_missile) continue;
            for (const auto& sonar : sensor.sonars) {
                if (!sonar.scan_due || !sonar.passive_capable) continue;
                std::vector<Heard> contacts;
                for (const auto& other : entities) {
                    if (!other.alive || other.is_missile || other.id == sensor.id ||
                        other.vertical.domain == OperatingDomain::Air) continue;
                    const double range = distance(sensor, other);
                    const double chance = game_sensor_detection::passive_look(sensor, other, sonar, range,
                        sim_time, evaluate_detection_environment(sensor, other), availability.sonar_emissions).direct;
                    if (chance > 0.0)
                        contacts.push_back({&other, game_sensor_detection::true_bearing_deg(sensor, other), range, chance});
                }
                for (const auto& quiet : contacts)
                    for (const auto& strong : contacts)
                        if (quiet.unit->id != strong.unit->id && quiet.unit->passive_acoustic_noise_class !=
                                strong.unit->passive_acoustic_noise_class &&
                            std::abs(std::remainder(quiet.bearing - strong.bearing, 360.0)) <= 5.0 &&
                            (strong.chance > quiet.chance ||
                             (strong.chance == quiet.chance && strong.range < quiet.range))) {
                            availability.masked_sonar.insert({sensor.id, sonar.sensor_id, quiet.unit->id});
                            break;
                        }
            }
        }
    }

    void remember_sonar_contact(uint32_t observer_id, uint32_t target_id,
                                const game_sensor_detection::PairDetections& detected) {
        const bool passive = std::any_of(detected.passive_sonar.begin(), detected.passive_sonar.end(),
            [](const SonarObservation& heard) { return heard.kind != SonarObservationKind::AcousticIntercept; });
        if (!passive && detected.active_sonar.empty()) return;
        auto& memory = sonar_memory[{observer_id, target_id}];
        const auto extend = [&](double& first, double& last, double hold) {
            if (last < 0.0 || sim_time - last > hold) first = sim_time;
            last = sim_time;
        };
        extend(memory.first_sec, memory.last_sec, game_sonar::ALERTED_FOR_SEC);
        if (passive) extend(memory.passive_first_sec, memory.passive_last_sec, game_radar_altitude::TACTICAL_TURN_SEC);
    }

    // Block 2: finish all detection and platform evidence recording before
    // reading or modifying any side tracks.
    DetectionEvidencePhase collect_detection_evidence() {
        // GR-014 2.1 -> 2.2: platform environment first, independent
        // equipment cadence and emission snapshot second, then detections.
        std::vector<GamePlatformEnvironment> platform_environment;
        platform_environment.reserve(entities.size());
        for (const auto& platform : entities)
            platform_environment.push_back(evaluate_platform_environment(platform.vertical));
        for (auto& platform : entities)
            for (auto& sonar : platform.sonars) sonar.array_ready = sonar_array_ready(platform, sonar);
        auto availability = game_sensor_availability::prepare(
            entities, platform_environment, sim_time);
        active_sonar_emissions = availability.sonar_emissions; // Intercept receivers still read it.
        find_masked_sonar_contacts(availability);
        DetectionEvidencePhase reports;
        for (Side viewer_side : {Side::Blue, Side::Red, Side::Neutral}) {
            auto& side_reports = reports[viewer_side];
            if (auto side_logs = platform_contacts.find(viewer_side);
                side_logs != platform_contacts.end())
                game_sensor_evidence::expire(side_logs->second, sim_time, CONTACT_DROP_SEC);
            // Missile entities remain eligible TARGETS here. Only the sensor
            // platform loop below excludes missiles: a missile has no platform
            // search radar, but its body is measured by ordinary air-search
            // radars using its VerySmall signature and the standard probability
            // / environment / evidence path.
            for (const auto& target : entities) {
                if (!target.alive || target.side == viewer_side) continue;
                TargetEvidenceReport report{&target, {}, {}};
                std::vector<game_sensor_evidence::MissedEsmScan> missed_esm;
                for (auto& sensor : entities) {
                    if (!sensor.alive || sensor.is_missile || sensor.side != viewer_side) continue;
                    const bool only_recorded = sensor.unmanned.fitted && (!sensor.unmanned.link || !may_report(sensor, target.id)); // Nobody receives it.
                    const double d = distance(sensor, target);
                    const auto environment = evaluate_detection_environment(sensor, target);
                    auto pair_availability = game_sensor_availability::evaluate_pair(
                        environment, target.is_submarine || target.munition.kind == Munition::Torpedo);
                    pair_availability.audible_aircraft = environment.target_low && !target.is_missile;
                    const auto detected = game_sensor_detection::evaluate_pair(
                        sensor, target, d, sim_time, environment, pair_availability, availability);
                    if (target.land_base && only_recorded) continue;
                    if (only_recorded) {
                        remember_sonar_contact(sensor.id, target.id, detected);
                        game_sensor_evidence::FreshObservations noted;
                        noted.append(detected);
                        if (noted.has_fresh_evidence()) game_sensor_evidence::record_target(drone_records, target.id, noted);
                        continue;
                    }
                    if (sensor.unmanned.via == game_unmanned::Link::Acoustic && sim_time >= sensor.unmanned.reported_until_sec && detected.any()) {
                        sensor.unmanned.reported_id = target.id;
                        sensor.unmanned.reported_until_sec = sim_time + game_unmanned::REPORT_SEC;
                    }
                    for (const auto& hit : detected.radar)
                        report.radar_sources.push_back({&sensor, &sensor.radars[hit.radar_index],
                            d, hit.observation.detection_probability});
                    remember_sonar_contact(sensor.id, target.id, detected);
                    if (target.land_base) { report.fresh.esm.insert(report.fresh.esm.end(), detected.esm.begin(), detected.esm.end()); continue; }
                    report.fresh.append(detected);
                    for (const int receiver_id : detected.esm_missed_receivers)
                        missed_esm.push_back({sensor.id, receiver_id});
                }

                auto& platform_logs = platform_contacts[viewer_side];
                game_sensor_evidence::record_target(platform_logs, target.id, report.fresh);
                game_sensor_evidence::invalidate_missed_esm(
                    platform_logs, target.id, report.fresh.esm, entities, sim_time, missed_esm);
                side_reports.push_back(std::move(report));
            }
        }
        return reports;
    }

    // Block 3B: prepare side-owned reports and fused measurements globally.
    SideKnowledgePhase prepare_side_knowledge(const DetectionEvidencePhase& reports) const {
        SideKnowledgePhase result;
        for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            const auto& contacts = side == Side::Blue ? blue_contacts :
                side == Side::Red ? red_contacts : neutral_contacts;
            const auto logs = platform_contacts.find(side);
            const PlatformEvidenceLogs empty;
            result.emplace(side, game_side_knowledge::prepare(
                reports.at(side), logs == platform_contacts.end() ? empty : logs->second,
                contacts, entities, sim_time, CONTACT_DROP_SEC));
        }
        return result;
    }

    // Block 3C: delegate each side to the isolated track manager.
    void process_side_contacts(const SideKnowledgePhase& reports) {
        for (Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            auto& contacts = side == Side::Blue ? blue_contacts :
                side == Side::Red ? red_contacts : neutral_contacts;
            auto& number = side == Side::Blue ? next_blue_contact_number :
                side == Side::Red ? next_red_contact_number : next_neutral_contact_number;
            game_track_management::process(side, side_str(side), contacts, reports.at(side),
                entities, sim_time, CONTACT_DROP_SEC, number, contact_designators,
                [this](Side viewer, const char* client, const char* server) {
                    log_side_sensor_event(viewer, client, server);
                },
                [this]() { return allocate_public_handle(); });
        }
    }

    // Diagnostic evidence counters, not inputs to detection or tracking.
    struct ContactTraceCount {
        size_t radar = 0, esm = 0, sonar = 0, active_sonar = 0;
        size_t esm_eligible = 0, esm_fused = 0;
        size_t radar_esm_candidates = 0, radar_esm_matched = 0;
    };
    std::map<Side, std::map<uint32_t, ContactTraceCount>> contact_trace_counts;
    double next_contact_trace_sec = 15.0;

    void trace_contact_reports(const SideKnowledgePhase& shared) {
        if (!trace_contact_pipeline) return;
        for (const auto& [side, reports] : shared) {
            for (const auto& p : reports.targets) {
                auto& count = contact_trace_counts[side][p.input->target->id];
                const auto& fresh = p.input->fresh;
                count.radar += fresh.radar.size();
                count.esm += fresh.esm.size();
                count.sonar += fresh.passive_sonar.size();
                count.active_sonar += fresh.active_sonar.size();
                count.esm_eligible = p.esm.eligible_observation_count;
                count.esm_fused = p.esm.count;
                count.radar_esm_candidates += p.radar_esm.candidates;
                count.radar_esm_matched += p.radar_esm.matched;
            }
        }
        if (sim_time < next_contact_trace_sec) return;
        next_contact_trace_sec = sim_time + 15.0;
        size_t emitted = 0;
        for (const auto& [side, targets] : contact_trace_counts) {
            const auto logs = platform_contacts.find(side);
            for (const auto& [target, count] : targets) {
                if (emitted >= 96) break; // Keep diagnostic volume bounded.
                size_t records = 0;
                if (logs != platform_contacts.end())
                    for (const auto& [observer, custody] : logs->second) {
                        (void)observer;
                        records += custody.count(target);
                    }
                const auto* track = contact_for(side, target);
                const double radar_track_age = track &&
                    track->kind == ContactKind::ActiveRadar &&
                    track->radar_track_started_sec >= 0.0
                    ? std::max(0.0, sim_time - track->radar_track_started_sec) : -1.0;
                const size_t radar_track_sources = track
                    ? track->radar_sensor_tracks.size() : 0;
                log_event("CONTACT TRACE [%s] target #%u fresh15s radar=%zu esm=%zu sonar=%zu active=%zu custody=%zu fusion ESM=%zu/%zu radar_esm=%zu/%zu track=%d quality=%d radar_age=%.1fs radar_sources=%zu",
                    side_str(side), target, count.radar, count.esm,
                    count.sonar, count.active_sonar, records,
                    count.esm_fused, count.esm_eligible,
                    count.radar_esm_matched, count.radar_esm_candidates,
                    track ? static_cast<int>(track->kind) : 0,
                    track ? static_cast<int>(track->fcs_quality) : 0,
                    radar_track_age, radar_track_sources);
                ++emitted;
            }
        }
        contact_trace_counts.clear();
    }

    // GR-005: the MIL-STD-2525 symbol of a unit, no more exact than its viewer has a right to know.
    std::string known_symbol(const Entity& e, bool friendly, const SideContact* contact, const std::string& domain) const {
        namespace symbol = game_map_symbol;
        using Sound = game_auto_classification::Memory::Sound;
        if (friendly && e.is_missile) {
            if (e.munition.kind == Munition::Torpedo) return symbol::TORPEDO;
            const Entity* launcher = find_by_id(e.missile_launcher_id);
            return symbol::missile(!launcher ? 0 : launcher->vertical.domain == OperatingDomain::Air ? 1 : launcher->is_submarine ? 3 : 2,
                e.munition.kind == Munition::Sam ? 1 : e.munition.kind == Munition::AswCarrier ? 3 : 2);
        }
        if (domain == "torpedo") return symbol::TORPEDO;
        if (game_auto_classification::is_missile(domain)) return game_auto_classification::is_vampire(domain) ? symbol::missile(0, 2) : symbol::MISSILE;
        if (friendly || (contact && contact->platform_identified)) return e.map_symbol;
        if (!contact) return {};
        const auto& known = contact->automatic;
        if (domain == "subsurface" || domain == "submarine")
            return known.sound == Sound::Nuclear ? symbol::NUCLEAR_SUBMARINE : known.sound == Sound::Diesel ? symbol::DIESEL_SUBMARINE
                : known.sound == Sound::Submarine ? symbol::SUBMARINE : symbol::POSSIBLE_CONTACT;
        if (domain == "air" && known.fixed_wing) return symbol::FIXED_WING;
        if (domain == "surface" && (known.attacked_us || known.firing_seen_sec >= 0.0)) return symbol::COMBATANT;
        return {};
    }

    // Attach Block 3B knowledge and announce each new classification once to
    // the owning side. Withdrawal to UNKNOWN is not announced.
    void apply_side_knowledge(Side side, const game_side_knowledge::Assessments& knowledge,
                              std::map<uint32_t, SideContact>& contacts) {
        std::map<uint32_t, std::string> previous;
        std::set<uint32_t> identified;
        for (const auto& [id, contact] : contacts)
            if (contact.platform_identified) identified.insert(id);
        for (const auto& [id, contact] : contacts)
            previous.emplace(id, contact.classified ? contact.contact_type : "unknown");
        game_side_knowledge::apply(knowledge, contacts);
        std::vector<game_auto_classification::OwnUnit> own, own_missiles;
        for (const auto& e : entities)
            if (e.alive && e.side == side && (!e.is_missile || e.munition.kind == Munition::AntiShip))
                (e.is_missile ? own_missiles : own).push_back({e.x_nm, e.y_nm, std::sin(e.course_made_good_deg() * game_esm::rad) * e.speed_kts / 3600.0,
                    std::cos(e.course_made_good_deg() * game_esm::rad) * e.speed_kts / 3600.0, e.shelled_sec});
        for (auto& [id, contact] : contacts)
            if (contact.platform_identified && !contact.automatic.known_unarmed) {
                const Entity* ship = find_by_id(id);
                contact.automatic.known_unarmed = ship && ship->weapon_inventory.empty();
            }
        const auto acts = game_auto_classification::assess(contacts, platform_contacts[side], own, own_missiles, sim_time);
        for (const auto& [id, contact] : contacts) {
            if (!contact.classified || contact.contact_type == previous.at(id)) continue;
            // The ESM acquisition event already reports an unidentified emitter.
            if (contact.contact_type == "emitter") continue;
            const std::string client_msg = std::string("CLASSIFIED [") + side_str(side) + "]: " +
                contact_designators.format(contact.contact_type, contact.track_number) +
                (game_auto_classification::is_missile(contact.contact_type) ? " (" + contact.automatic.reason + ")" : "");
            const Entity* truth = find_by_id(id);
            const std::string server_msg = client_msg + " [ENTITY #" + std::to_string(id) +
                " TRUE: " + (truth ? truth->name : "UNKNOWN") + "]";
            log_side_sensor_event(side, client_msg.c_str(), server_msg.c_str());
        }
        for (const auto& act : acts) {
            const auto& contact = contacts.at(act.target_id);
            const std::string message = std::string("AFFILIATION [") + side_str(side) + "]: " +
                contact_designators.format(contact.contact_type, contact.track_number) + " assessed HOSTILE (" + act.reason + ")";
            log_side_sensor_event(side, message.c_str(), (message + " [ENTITY #" + std::to_string(act.target_id) + "]").c_str());
        }
        // GR-029: whoever recognizes a ship also knows whose it is. An attack counts
        // for more than that: hostility is between this side and that ship.
        auto& remembered = attackers[side];
        const auto views = relations.find(side);
        for (auto& [id, contact] : contacts) {
            const Entity* target = find_by_id(id);
            if (!contact.platform_identified || !target) continue;
            if (contact.affiliation_manually_assigned) { // The player knows better.
                contact.automatic.identity_assessed = true;
                if (contact.affiliation != ContactAffiliation::Hostile) remembered.erase(id);
                continue;
            }
            if (contact.automatic.attacked_us && !contact.automatic.known_unarmed) remembered.insert(id);
            if (contact.automatic.identity_assessed) continue;
            contact.automatic.identity_assessed = true;
            ContactAffiliation label = contact.affiliation;
            if (views != relations.end())
                if (const auto view = views->second.find(target->side); view != views->second.end()) label = view->second;
            const bool attacker = remembered.count(id) != 0;
            if (attacker) label = ContactAffiliation::Hostile;
            if (contact.affiliation == label) continue;
            contact.affiliation = label;
            const std::string message = std::string("AFFILIATION [") + side_str(side) + "]: " +
                contact_designators.format(contact.contact_type, contact.track_number) + " assessed " +
                (label == ContactAffiliation::Hostile ? "HOSTILE" : label == ContactAffiliation::Neutral ? "NEUTRAL" : "FRIENDLY") +
                (attacker ? " (attacked us before)" : " (identified)");
            log_side_sensor_event(side, message.c_str(), (message + " [ENTITY #" + std::to_string(id) + "]").c_str());
        }
        for (const auto& [id, contact] : contacts) {
            const Entity* target = find_by_id(id);
            if (!contact.platform_identified || identified.count(id) || !target) continue;
            const std::string message = std::string("IDENTIFIED [") + side_str(side) + "]: " +
                contact_designators.format(contact.contact_type, contact.track_number) +
                " is " + target->name + (target->class_name[0] && std::strcmp(target->class_name, target->name) != 0 ? std::string(" (") + target->class_name + ")" : std::string{});
            log_side_sensor_event(side, message.c_str(),
                (message + " [ENTITY #" + std::to_string(id) + "]").c_str());
        }
    }

    // Complete each phase globally before starting the next.
    void evaluate_sensors() {
        last_contact_phases.clear();
        last_contact_phases.push_back(ContactProcessingPhase::DetectionAndEvidence);
        const auto reports = collect_detection_evidence();
        last_contact_phases.push_back(ContactProcessingPhase::IndividualPlatformKnowledge);
        game_platform_knowledge::process(platform_contacts, contact_designators, entities, sim_time);
        last_contact_phases.push_back(ContactProcessingPhase::SideKnowledgeAndFusion);
        const auto shared = prepare_side_knowledge(reports);
        last_contact_phases.push_back(ContactProcessingPhase::TrackManagement);
        process_side_contacts(shared);
        // Attach already assessed side knowledge to existing/new contacts.
        // Preserve legacy event ordering and manual affiliation.
        apply_side_knowledge(Side::Blue, shared.at(Side::Blue).knowledge, blue_contacts);
        apply_side_knowledge(Side::Red, shared.at(Side::Red).knowledge, red_contacts);
        apply_side_knowledge(Side::Neutral, shared.at(Side::Neutral).knowledge, neutral_contacts);
        chart_bases();
        trace_contact_reports(shared);
    }

    static const char* posture_str(DoctrinePosture p) {
        if (p == DoctrinePosture::Hold)      return "HOLD";
        if (p == DoctrinePosture::Defensive) return "DEFENSIVE";
        return "FREE";
    }
    static const char* side_str(Side s) {
        if (s == Side::Blue) return "BLUE";
        if (s == Side::Red)  return "RED";
        return "NEUT";
    }
    static RadarSignature radar_signature_from_string(const std::string& value) {
        if (value == "large") return RadarSignature::Large;
        if (value == "medium") return RadarSignature::Medium;
        if (value == "small") return RadarSignature::Small;
        if (value == "very_small") return RadarSignature::VerySmall;
        if (value == "stealthy") return RadarSignature::Stealthy;
        throw std::runtime_error("invalid Harpoon radar signature category: " + value);
    }

    // Which own unit a weapon contact threatens, and when it arrives. Uses only
    // the side's track and its own units.
    void describe_threat(Side side, const SideContact& contact, TrackState& t) const {
        namespace classify = game_auto_classification;
        const bool missile = classify::is_missile(contact.contact_type);
        if (!missile && contact.contact_type != "torpedo") return;
        const bool vampire = classify::is_vampire(contact.contact_type);
        const bool plotted = is_positional(contact.kind);
        const auto& memory = contact.automatic;
        const bool closing = !missile || vampire || (memory.closing_since_sec >= 0.0 &&
            sim_time - memory.closing_since_sec >= classify::CLOSING_HOLD_SEC);
        double nearest_miss = std::numeric_limits<double>::infinity();
        double nearest_nm = std::numeric_limits<double>::infinity();
        uint32_t in_range_of = 0;
        for (const auto& unit : entities) {
            if (!unit.alive || unit.is_missile || unit.side != side) continue;
            if (!plotted) {
                // A seeker on a steady bearing is coming at whoever hears it.
                if (vampire && unit.id == memory.seeker_observer) {
                    t.inbound = InboundThreat::Inbound;
                    t.weapon_target_id = unit.id;
                }
                continue;
            }
            const double x = contact.estimated_x_nm - unit.x_nm, y = contact.estimated_y_nm - unit.y_nm;
            const double range = std::hypot(x, y);
            if (missile && range < nearest_nm && std::any_of(unit.weapon_inventory.begin(), unit.weapon_inventory.end(),
                    [&](const WeaponInventoryItem& w) { return w.surface_to_air && w.quantity > 0 && range <= air_launch_limit_nm(unit, w, contact); })) {
                nearest_nm = range;
                in_range_of = unit.id;
            }
            if (!closing || !contact.motion_known) continue;
            const classify::OwnUnit own{unit.x_nm, unit.y_nm, std::sin(unit.course_made_good_deg() * game_esm::rad) * unit.speed_kts / 3600.0,
                std::cos(unit.course_made_good_deg() * game_esm::rad) * unit.speed_kts / 3600.0};
            if (!classify::on_collision_course(contact, own)) continue;
            const double vx = contact.velocity_x - own.vx_nm_sec, vy = contact.velocity_y - own.vy_nm_sec;
            const double seconds = -(x * vx + y * vy) / (vx * vx + vy * vy);
            const double miss = std::hypot(x + vx * seconds, y + vy * seconds);
            if (miss >= nearest_miss) continue;
            nearest_miss = miss;
            t.inbound = InboundThreat::Inbound;
            t.weapon_target_id = unit.id;
            t.missile_estimated_impact_sec = static_cast<float>(seconds);
        }
        // A course from passive fixes is too rough to call off the warning.
        if (vampire && plotted && (!contact.motion_known || contact.passive_bias_nm > 0.0) && t.inbound == InboundThreat::None) t.inbound = InboundThreat::Inbound;
        if (t.inbound == InboundThreat::None && in_range_of) {
            t.inbound = InboundThreat::InWeaponRange;
            t.weapon_target_id = in_range_of;
        }
    }

    SideContact* contact_for_handle(Side viewer_side, uint64_t public_handle) {
        if (public_handle == 0) return nullptr;
        auto& contacts = viewer_side == Side::Blue ? blue_contacts :
            viewer_side == Side::Red ? red_contacts : neutral_contacts;
        for (auto& [entity_id, contact] : contacts) {
            (void)entity_id;
            if (contact.public_handle == public_handle) return &contact;
        }
        return nullptr;
    }

    Entity* resolve_contact_target(Side viewer_side, uint64_t public_handle, bool allow_missiles = false) {
        SideContact* contact = contact_for_handle(viewer_side, public_handle);
        if (!contact) return nullptr;
        Entity* target = find_by_id(contact->target_id);
        if (!target || !target->alive || (target->is_missile && !allow_missiles) || target->side == viewer_side)
            return nullptr;
        return target;
    }

    uint64_t allocate_public_handle() {
        // 64-bit random handles are independent of entity IDs and contact
        // sequence numbers. The high word must be nonzero, so no 32-bit
        // authoritative Entity.id can ever alias a public handle.
        for (;;) {
            const uint64_t handle = game_random();
            if ((handle >> 32) == 0 || issued_contact_handles.count(handle))
                continue;
            issued_contact_handles.insert(handle);
            return handle;
        }
    }

    const SideContact* contact_for(Side viewer_side, uint32_t target_id) const {
        const auto& contacts = viewer_side == Side::Blue ? blue_contacts :
            viewer_side == Side::Red ? red_contacts : neutral_contacts;
        const auto it = contacts.find(target_id);
        return it == contacts.end() ? nullptr : &it->second;
    }

    // Diagnostic output uses only observing-side contact knowledge. Never
    // include authoritative target position or hidden platform identity.
    void log_contact_solution_rejection(const char* action, Side viewer_side,
                                        uint32_t target_id) {
        const SideContact* contact = contact_for(viewer_side, target_id);
        if (!contact) {
            log_event("%s: [%s] No positional track on target #%u | Solution=NONE FCS=NONE ESM_LOBs=0 SolutionAge=UNKNOWN",
                      action, side_str(viewer_side), target_id);
            return;
        }
        const char* solution = contact->kind == ContactKind::ActiveRadar ? "RADAR" :
                               (contact->kind == ContactKind::PassiveFix || contact->kind == ContactKind::SonarFix) ? "PASSIVE_FIX" :
                               contact->kind == ContactKind::EsmLob ? "ESM_LOB" : "NONE";
        const char* quality = contact->fcs_quality == FireControlQuality::FireControl ? "FIRE_CONTROL" :
                              contact->fcs_quality == FireControlQuality::Positional ? "POSITIONAL" :
                              contact->fcs_quality == FireControlQuality::BearingOnly ? "BEARING_ONLY" : "NONE";
        log_event("%s: [%s] No positional track on target #%u | Solution=%s FCS=%s ESM_LOBs=%u SolutionAge=%.1fs EvidenceAge=%.1fs TrackAge=%.1fs",
                  action, side_str(viewer_side), target_id, solution, quality,
                  static_cast<unsigned>(contact->esm_live_bearing_count),
                  std::max(0.0, sim_time - contact->last_update_sec),
                  std::max(0.0, sim_time - contact->last_evidence_sec),
                  std::max(0.0, sim_time - contact->created_sec));
    }

    FireControlQuality side_fcs_quality(Side viewer_side, const Entity& target) const {
        const SideContact* contact = contact_for(viewer_side, target.id);
        return contact ? contact->fcs_quality : FireControlQuality::None;
    }

    double contact_range_nm(Side viewer_side, const Entity& observer, const Entity& target) const {
        const SideContact* contact = contact_for(viewer_side, target.id);
        if (!contact) return std::numeric_limits<double>::infinity();
        return std::hypot(contact->estimated_x_nm - observer.x_nm,
                          contact->estimated_y_nm - observer.y_nm);
    }

    static double distance(const Entity& a, const Entity& b) {
        return std::hypot(a.x_nm - b.x_nm, a.y_nm - b.y_nm);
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
};
