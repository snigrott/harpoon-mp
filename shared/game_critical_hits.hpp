#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "game_damage.hpp"

// GR-027: Harpoon V critical hits, fire and flooding (14.1.2-14.5) with the
// publisher's Expanded Critical Hit Tables, 1 March 2026 (c) Admiralty Trilogy Group.
namespace game_critical_hits {

enum class Hit { None, Weapon, Sensor, Cic, Engineering, Flooding, Fire, Bridge, Rudder, Cargo,
                 HullPenetration, Battery, Control,
                 FlightDeck, Hangar, AviationStores, AirPlot, Communications };
enum class Column { Pre1955Combatant, Combatant, GuidedVsCombatant, Underwater, Merchant, SubmarineMajor, Airburst, Aviation };
enum class Cause { None, Gun, Missile, Torpedo, Rocket, Burning, Collision };

// What did the damage. The default causes no critical hits.
struct Source {
    Cause cause = Cause::None;
    double weapon_dp = 0.0;  // Published damage of one hit.
    double caliber_mm = 0.0;
    bool wake_homing = false;
    bool keel_broken = false;
    // GR-061.
    double penetration_cm = 1000.0; // Fire and collisions meet no armor.
    bool on_deck = false;           // Struck the deck, not the side.
    bool penetrates = true;
    int deck_pct = 0;               // Chance that shells wreck a flight deck as well.
    bool contact_fuze = false;      // Torpedoes. Others explode below the keel.
    double from_bow_deg = 90.0;
    bool stern_hit = false;
    int hull_penetration_pct = -1;  // Of a submarine, where the weapon has its own (mines, GR-113), and
    int rise_pct = 50;              // the chance that she still comes up to abandon ship.
    double flooding = 1.0;          // Share of the flooding that a torpedo always causes.
};

// Marked with an asterisk in the tables: only a hit that gets through armor does this.
inline bool needs_penetration(Hit hit) {
    return hit == Hit::Engineering || hit == Hit::Flooding || hit == Hit::FlightDeck || hit == Hit::Hangar || hit == Hit::AviationStores;
}

// Number of critical hits. The published table is this straight line up to a
// ratio of 1.0; each further 0.2 adds one.
inline int count(double damage, double remaining, int d6) {
    const double ratio = remaining > 0.0 ? std::min(damage / remaining, 3.0) : 3.0;
    const int tenths = static_cast<int>(std::floor(std::min(ratio, 1.0) * 10.0 + 1e-9));
    const int above = ratio > 1.0 ? static_cast<int>(std::floor((ratio - 1.0) / 0.2 + 1e-9)) : 0;
    return std::max(0, tenths + d6 - 5) + above;
}

// 7.4.2: what a warhead does that bursts above a radar, by its weight.
inline int airburst_hits(double warhead_kg, int d6) {
    return warhead_kg <= 10.0 ? 1 : warhead_kg <= 20.0 ? (d6 + 1) / 2 : warhead_kg <= 50.0 ? d6 : warhead_kg <= 100.0 ? d6 + 2 : d6 + 3;
}

// Extra critical hits from a missile's airframe, by its damage.
inline int missile_extra(double weapon_dp, int d6) {
    return weapon_dp < 10.0 ? 0 : weapon_dp < 25.0 ? (d6 + 2) / 3 : weapon_dp < 45.0 ? (d6 + 1) / 2 : d6;
}

inline Hit roll(Column column, int d100) {
    struct Row { int to; Hit hit; };
    static const std::vector<Row> tables[] = {
        {{30, Hit::Weapon}, {45, Hit::Sensor}, {50, Hit::Cic}, {60, Hit::Engineering}, {75, Hit::Flooding},
         {90, Hit::Fire}, {95, Hit::Bridge}, {100, Hit::Rudder}},
        {{20, Hit::Weapon}, {35, Hit::Sensor}, {45, Hit::Cic}, {60, Hit::Engineering}, {75, Hit::Flooding},
         {90, Hit::Fire}, {95, Hit::Bridge}, {100, Hit::Rudder}},
        {{10, Hit::Weapon}, {25, Hit::Sensor}, {40, Hit::Cic}, {65, Hit::Engineering}, {80, Hit::Flooding},
         {95, Hit::Fire}, {100, Hit::Bridge}},
        {{15, Hit::Weapon}, {25, Hit::Sensor}, {30, Hit::Cic}, {50, Hit::Engineering}, {80, Hit::Flooding},
         {90, Hit::Fire}, {95, Hit::Bridge}, {100, Hit::Rudder}},
        {{10, Hit::Weapon}, {15, Hit::Sensor}, {25, Hit::Engineering}, {30, Hit::Cic}, {60, Hit::Cargo},
         {75, Hit::Flooding}, {90, Hit::Fire}, {95, Hit::Bridge}, {100, Hit::Rudder}},
        // Every catalogued submarine is nuclear, so 41-45 is engineering.
        {{15, Hit::Weapon}, {20, Hit::Sensor}, {35, Hit::HullPenetration}, {40, Hit::Battery}, {55, Hit::Engineering},
         {70, Hit::Flooding}, {85, Hit::Fire}, {90, Hit::Sensor}, {95, Hit::Control}, {100, Hit::Rudder}},
        // Fragments. On ships without a flight deck those results count as weapons.
        {{20, Hit::Weapon}, {55, Hit::Sensor}, {60, Hit::Engineering}, {95, Hit::FlightDeck}, {100, Hit::Bridge}},
        {{5, Hit::Weapon}, {25, Hit::FlightDeck}, {40, Hit::Hangar}, {45, Hit::AviationStores}, {50, Hit::Sensor}, {55, Hit::Cic},
         {65, Hit::Engineering}, {75, Hit::Flooding}, {90, Hit::Fire}, {95, Hit::Bridge}, {100, Hit::Rudder}},
    };
    for (const auto& row : tables[static_cast<int>(column)]) if (d100 <= row.to) return row.hit;
    return Hit::None;
}

// Guns of 65 mm and less cannot cause every critical hit.
inline bool light_gun(double caliber_mm) { return caliber_mm > 0.0 && caliber_mm <= 65.0; }
inline bool gun_can_cause(double caliber_mm, Hit hit) {
    if (!light_gun(caliber_mm)) return true;
    switch (hit) {
        case Hit::Bridge: case Hit::Weapon: return true;
        case Hit::Sensor: case Hit::Cargo: return caliber_mm >= 12.7;
        case Hit::Fire: return caliber_mm >= 30.0;
        case Hit::Flooding: case Hit::Cic: return caliber_mm >= 57.0;
        default: return false;
    }
}

// Pressure hull penetration, percent. size_class: 0 Large, 1 Medium, 2 Small, 3 or more Very Small.
inline int torpedo_penetration_pct(double caliber_mm, bool double_hull, int size_class) {
    const bool large_double = double_hull && size_class <= 0;
    return caliber_mm >= 533.0 ? (large_double ? 60 : 80) : (large_double ? 50 : 70);
}
inline int rocket_penetration_pct(bool double_hull, int size_class) {
    constexpr int single_hull[]{15, 30, 60, 90}, twin_hull[]{5, 15, 45, 75};
    const int size = std::clamp(size_class, 0, 3);
    return double_hull ? twin_hull[size] : single_hull[size];
}

enum class Severity { None, Minor, Major, Severe, Overwhelmed };
inline Severity severity(double percent, char size_letter, int in_service_year) {
    if (percent <= 0.0) return Severity::None;
    const int age = in_service_year >= 1960 ? 2 : in_service_year >= 1942 ? 1 : in_service_year >= 1925 ? 0
        : in_service_year >= 1908 ? -1 : -2;
    const int row = size_letter <= 'B' ? 0 : size_letter <= 'D' ? 1 : 2;
    constexpr int limits[3][3]{{10, 15, 17}, {8, 12, 14}, {6, 10, 12}};
    for (int level = 0; level < 3; ++level)
        if (percent <= limits[row][level] + age) return static_cast<Severity>(level + 1);
    return Severity::Overwhelmed;
}
inline const char* severity_name(Severity level) {
    constexpr const char* names[]{"none", "minor", "major", "severe", "overwhelming"};
    return names[static_cast<int>(level)];
}

// How many D6 of percentage points to add (or take away) after a D10 roll.
inline int control_dice(Severity level, int d10) {
    constexpr int table[10][4]{{-2, -2, -2, -1}, {-2, -2, -1, -1}, {-2, -1, -1, -1}, {-1, -1, -1, 0}, {-1, -1, 0, 0},
                               {-1, 0, 0, 1}, {0, 0, 1, 1}, {0, 1, 1, 1}, {1, 1, 1, 2}, {1, 1, 2, 2}};
    if (level == Severity::None) return 0;
    return table[std::clamp(d10, 1, 10) - 1][static_cast<int>(level) - 1];
}

inline constexpr double FIRST_LOSS_SEC = 540.0;   // Third Tactical Turn after the hit.
inline constexpr double CONTROL_SEC = 1800.0;     // Each Intermediate Turn after that.
inline constexpr double SHALLOW_M = 50.0, INTERMEDIATE_1_M = 100.0;

struct Burn { double points = 0.0; double start_points = 0.0; double until_sec = 0.0; };

// Lasting damage carried by one ship.
struct State {
    double fire_pct = 0.0, flood_pct = 0.0;
    std::vector<Burn> burns;
    double next_control_sec = -1.0;
    int engineering = 0;
    double power_out_until_sec = -1.0;
    bool power_out = false;
    double bridge_out_until_sec = -1.0;
    bool bridge_out = false;
    bool bridge_degraded = false;
    double next_repair_sec = -1.0;
    double next_breakdown_sec = 0.0;
    double fragment_credit = 0.0;
    bool cic_destroyed = false;
    bool radio_disabled = false;
    uint32_t damage_helper_id = 0;
    double assistance_since_sec = -1.0;
    game_damage::HelmDelay bridge_helm;
    bool rudder_jammed = false, rudder_disabled = false;
    int bows_damaged = 0;        // GR-035: each costs a quarter of the speed.
    bool jammed_by_helm = false; // Easier to free than battle damage.
    int unjam_attempts = 0;
    double next_unjam_sec = -1.0;
    bool radars_lost = false;
    bool magazines_flooded = false;
    double sinking_at_sec = -1.0;                 // Abandoned with a ruptured pressure hull.
    int sensors_fitted = -1, sensors_lost = 0;
    double gun_dp = 0.0, gun_caliber_mm = 0.0, gun_until_sec = -1.0;
    double gun_penetration_cm = 0.0;
    bool gun_penetrated = false;
    int gun_deck_pct = 0;
    double air_plot_out_until_sec = -1.0; // GR-061: no flying until then.
    bool fuel_fire = false;               // Harder to put out.
    bool fuel_purged = false;             // Put out, but no aircraft can be fuelled or armed.
    bool abandoned() const { return sinking_at_sec >= 0.0; }
};

} // namespace game_critical_hits
