#pragma once

#include "game_auto_classification.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <vector>

// GR-029: rules of engagement. One table describes every setting for scenario
// files, orders and displays. Decisions use only what the side knows, so a
// player and a computer opponent can share them.
namespace game_doctrine {

struct FieldInfo {
    const char* key;   // Scenario name.
    const char* label;
    const char* group;
    uint8_t min, max, step;
    std::vector<const char*> choices; // Empty for numbers.
    const char* suffix = "";
};

inline const std::array<FieldInfo, DOCTRINE_FIELDS>& fields() {
    static const std::vector<const char*> control{"Hold", "Tight", "Free"}, off_on{"Off", "On"};
    static const std::array<FieldInfo, DOCTRINE_FIELDS> table{{
        {"weapons_air", "Against aircraft", "Weapon control", 0, 2, 1, control},
        {"weapons_surface", "Against ships", "Weapon control", 0, 2, 1, control},
        {"weapons_subsurface", "Against submarines", "Weapon control", 0, 2, 1, control},
        {"self_defense", "Missile defense", "Self-defense", 0, 2, 1, {"Hold", "Defensive", "Free"}},
        {"auto_chaff", "Automatic chaff", "Self-defense", 0, 1, 1, off_on},
        {"auto_point_defense", "Automatic point defense", "Self-defense", 0, 1, 1, off_on},
        {"radar_when_attacked", "Radar on when attacked", "Self-defense", 0, 1, 1, off_on},
        {"return_fire", "Return fire", "Self-defense", 0, 1, 1, off_on},
        {"evade", "Evade when attacked", "Self-defense", 0, 1, 1, off_on},
        {"chaff_reserve", "Chaff kept back", "Self-defense", 0, 5, 1, {}},
        {"auto_guns", "Automatic guns", "Weapon use", 0, 1, 1, off_on},
        {"uncertain_targets", "Uncertain positions", "Weapon use", 0, 2, 1, {"Precise only", "Moderate", "Any"}},
        {"missile_reserve", "Weapons kept back", "Weapon use", 0, 3, 1, {}},
        {"rounds_missile", "Rounds per missile", "Weapon use", 1, 4, 1, {}},
        {"rounds_air", "Rounds per aircraft", "Weapon use", 1, 4, 1, {}},
        {"rounds_surface", "Rounds per ship", "Weapon use", 1, 4, 1, {}},
        {"rounds_subsurface", "Rounds per submarine", "Weapon use", 1, 4, 1, {}},
        {"range_air", "Range against aircraft", "Weapon use", 25, 100, 5, {}, "%"},
        {"range_surface", "Range against ships", "Weapon use", 25, 100, 5, {}, "%"},
        {"range_subsurface", "Range against submarines", "Weapon use", 25, 100, 5, {}, "%"},
    }};
    return table;
}

inline const FieldInfo& info(DoctrineField field) { return fields()[static_cast<size_t>(field)]; }
inline bool valid(DoctrineField field, int value) {
    const auto& f = info(field);
    return value >= f.min && value <= f.max && (value - f.min) % f.step == 0;
}
inline std::string text(DoctrineField field, uint8_t value) {
    const auto& f = info(field);
    if (value < f.choices.size()) return f.choices[value];
    return std::to_string(value) + f.suffix;
}

// Settings a unit has not changed follow its side.
inline void inherit(Doctrine& unit, uint32_t own_fields, const Doctrine& side) {
    for (size_t i = 0; i < DOCTRINE_FIELDS; ++i)
        if (!(own_fields & (1u << i))) unit.value[i] = side.value[i];
}

// The value as a scenario file writes it.
template<class Json>
Json written(DoctrineField field, uint8_t value) {
    const auto& f = info(field);
    if (f.choices.empty()) return Json(static_cast<int>(value));
    if (f.max == 1) return Json(value != 0);
    std::string word = f.choices[std::min<size_t>(value, f.choices.size() - 1)];
    for (char& c : word) c = c == ' ' ? '_' : static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return Json(word);
}

// Common rules of engagement, so that nobody has to go through every setting.
// Each sets when weapons may be used; numbers and ranges stay as they are.
struct Preset { const char* label; const char* summary; uint8_t control, return_fire, self_defense; };
inline const std::array<Preset, 4>& presets() {
    static const std::array<Preset, 4> list{{
        {"Do not fire", "No automatic fire at ships, aircraft or submarines, not even in return. Missiles are still shot down.", 0, 0, 1},
        {"Self-defense only", "Nobody is attacked. Once attacked, everybody fires back at known enemies.", 0, 1, 1},
        {"Known enemies", "Fire at contacts known to be hostile.", 1, 1, 1},
        {"Anyone not cleared", "Fire at everything not known to be friendly or neutral. Civilians nobody has identified are at risk.", 2, 1, 2},
    }};
    return list;
}
inline constexpr std::array<DoctrineField, 5> PRESET_FIELDS{DoctrineField::WeaponsAir, DoctrineField::WeaponsSurface,
    DoctrineField::WeaponsSubsurface, DoctrineField::ReturnFire, DoctrineField::SelfDefense};
inline void apply(Doctrine& d, const Preset& preset) {
    d.set_weapon_control(static_cast<WeaponControlStatus>(preset.control));
    d[DoctrineField::ReturnFire] = preset.return_fire;
    d[DoctrineField::SelfDefense] = preset.self_defense;
}
// Which preset these settings match, or -1.
inline int preset_of(const Doctrine& d) {
    for (size_t i = 0; i < presets().size(); ++i) {
        Doctrine same = d;
        apply(same, presets()[i]);
        if (std::equal(std::begin(same.value), std::end(same.value), std::begin(d.value))) return static_cast<int>(i);
    }
    return -1;
}

// Reads a scenario's "rules_of_engagement" object. Returns which settings it gave.
template<class Json>
uint32_t read(const Json& object, Doctrine& doctrine) {
    if (!object.is_object()) throw std::runtime_error("rules of engagement must be an object");
    uint32_t given = 0;
    for (const auto& [key, value] : object.items()) {
        const auto found = std::find_if(fields().begin(), fields().end(), [&](const FieldInfo& f) { return key == f.key; });
        if (found == fields().end()) throw std::runtime_error("unknown rules of engagement setting '" + key + "'");
        const auto field = static_cast<DoctrineField>(found - fields().begin());
        int number = -1;
        if (value.is_number_integer()) number = value.template get<int>();
        else if (value.is_boolean() && found->max == 1) number = value.template get<bool>() ? 1 : 0;
        else if (value.is_string()) {
            const std::string wanted = value.template get<std::string>();
            for (size_t i = 0; i < found->choices.size(); ++i) {
                std::string choice = found->choices[i];
                for (char& c : choice) c = c == ' ' ? '_' : static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
                if (choice == wanted) number = static_cast<int>(i);
            }
        }
        if (!valid(field, number)) throw std::runtime_error("invalid value for rules of engagement setting '" + key + "'");
        doctrine[field] = static_cast<uint8_t>(number);
        given |= doctrine_bit(field);
    }
    return given;
}

enum class TargetKind : uint8_t { Unknown, Air, Surface, Subsurface };

// What kind of target a side believes a contact to be. Missiles in flight
// belong to self-defense, and torpedoes have no counter.
template<class Contact>
TargetKind target_kind(const Contact& c) {
    if (c.contact_type == "air") return TargetKind::Air;
    if (c.contact_type == "surface") return TargetKind::Surface;
    if (c.contact_type == "subsurface" || c.contact_type == "submarine") return TargetKind::Subsurface;
    // A slow plotted contact of no known kind is taken for a ship.
    if ((c.contact_type == "unknown" || c.contact_type == "emitter") && c.motion_known) return TargetKind::Surface;
    return TargetKind::Unknown;
}
inline const char* domain_name(TargetKind kind) {
    return kind == TargetKind::Air ? "air" : kind == TargetKind::Surface ? "surface" :
        kind == TargetKind::Subsurface ? "subsurface" : "unknown";
}
inline DoctrineField control_for(TargetKind kind) {
    return kind == TargetKind::Air ? DoctrineField::WeaponsAir : kind == TargetKind::Surface
        ? DoctrineField::WeaponsSurface : DoctrineField::WeaponsSubsurface;
}
inline int rounds(const Doctrine& d, TargetKind kind) {
    return d[kind == TargetKind::Air ? DoctrineField::RoundsAir : kind == TargetKind::Surface
        ? DoctrineField::RoundsSurface : DoctrineField::RoundsSubsurface];
}
inline double range_fraction(const Doctrine& d, TargetKind kind) {
    return d[kind == TargetKind::Air ? DoctrineField::RangeAir : kind == TargetKind::Surface
        ? DoctrineField::RangeSurface : DoctrineField::RangeSubsurface] / 100.0;
}

struct Permission { bool allowed = false; TargetKind kind = TargetKind::Unknown; const char* reason = ""; };

// May automatic weapons engage this contact? Orders from the player never ask.
// With return_fire, Hold becomes Tight: only contacts known to be hostile.
template<class Contact>
Permission may_engage(const Doctrine& d, const Contact& contact, bool return_fire = false) {
    const TargetKind kind = target_kind(contact);
    if (kind == TargetKind::Unknown) return {false, kind, "not known what it is"};
    if (contact.affiliation == ContactAffiliation::Friendly) return {false, kind, "marked friendly"};
    if (contact.affiliation == ContactAffiliation::Neutral) return {false, kind, "marked neutral"};
    auto control = static_cast<WeaponControlStatus>(d[control_for(kind)]);
    if (control == WeaponControlStatus::Hold && return_fire) control = WeaponControlStatus::Tight;
    if (control == WeaponControlStatus::Hold) return {false, kind, "weapons hold"};
    if (control == WeaponControlStatus::Tight && contact.affiliation != ContactAffiliation::Hostile)
        return {false, kind, "weapons tight: not known to be hostile"};
    return {true, kind, ""};
}

// Is the position good enough for the weapon? tolerance_nm is the weapon's own.
template<class Contact>
bool position_good_enough(const Doctrine& d, const Contact& contact, double tolerance_nm) {
    const auto choice = d[DoctrineField::UncertainTargets];
    return choice == 2 || contact.uncertainty_major_nm <= tolerance_nm * (choice == 1 ? 3.0 : 1.0);
}

// Position error a weapon can absorb. Provisional game values.
inline constexpr double GUN_TOLERANCE_NM = 0.25, SAM_TOLERANCE_NM = 1.0, TORPEDO_TOLERANCE_NM = 1.0,
    HOMING_MISSILE_TOLERANCE_NM = 3.0;

inline constexpr double ATTACK_WARNING_NM = 30.0; // A VAMPIRE this close counts as an attack.
inline constexpr double ATTACK_OVER_SEC = 300.0;
inline constexpr double TORPEDO_WARNING_NM = 8.0;
inline constexpr double BYSTANDER_NM = 5.0;       // Homing weapons may take another ship this near the target.
inline constexpr double RUNNING_KTS = 30.0;       // A target may run while the weapon is on its way.

// How far from the target another ship must be for a homing weapon to leave it alone.
inline double bystander_distance_nm(double target_uncertainty_nm, double bystander_speed_kts, double flight_hours) {
    return std::max(BYSTANDER_NM, 3.0 * target_uncertainty_nm) + (bystander_speed_kts + RUNNING_KTS) * flight_hours;
}

} // namespace game_doctrine
