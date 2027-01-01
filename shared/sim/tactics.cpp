// Tactics. Carries out what a ship decides to do by itself.
// Part of class Simulation (sim_core.hpp). The decisions are in shared/doctrine/captain.cpp (GR-081):
// nothing here may choose a target, a weapon or a moment.
#include "sim_core.hpp"
#include "doctrine/captain.hpp"
#include "doctrine/hailing.hpp"

namespace {
using doctrine::Known;
}

// A ship of the game as its captain sees it.
class Simulation::ShipForCaptain final : public doctrine::OwnShip {
public:
    ShipForCaptain(Simulation& sim, Entity& ship) : sim_(sim), ship_(ship) {}
    Entity& self() override { return ship_; }
    double now() const override { return sim_.sim_time; }
    const std::map<uint32_t, SideContact>& contacts() const override { // What has reached this ship (GR-082).
        if (!picture_) picture_ = sim_.picture_of(ship_);
        return *picture_;
    }
    std::vector<Known> known() const override {
        std::vector<Known> all;
        const auto& picture = contacts();
        for (size_t i = 0; i < sim_.entities.size(); ++i)
            if (const Entity& e = sim_.entities[i]; e.side != ship_.side)
                if (const auto found = picture.find(e.id); found != picture.end() && !found->second.ended) all.push_back({i, e.id, &found->second});
        return all;
    }
    double range_nm(const Known& target) const override { return sim_.contact_range_nm(ship_.side, ship_, unit(target)); }
    FireControlQuality quality(const Known& target) const override {
        return contact_aging::gone(*target.contact, sim_.sim_time) ? FireControlQuality::None : target.contact->fcs_quality;
    }
    bool hears(uint32_t id) const override { return sim_.platform_bearing(ship_, id).has_value(); }
    // Only for units under the computer. A player who sets weapons free means it.
    bool taken_for_airliner(const Known& target) const override {
        if (!ship_.computer_commanded && !sim_.unattended.contains(ship_.side)) return false;
        const SideContact& c = *target.contact;
        if (c.automatic.like_airliner) return true;
        // GR-102: what it says of itself counts until the shooting starts.
        const bool height_known = c.height_time_sec >= 0.0 && sim_.sim_time - c.height_time_sec <= CONTACT_HEIGHT_VALID_SEC;
        return doctrine::sounds_true(c, height_known) && !sim_.knows_of_fight(ship_, unit(target).side);
    }
    bool any_friend(const std::function<bool(const Entity&)>& is) const override {
        return std::any_of(sim_.entities.begin(), sim_.entities.end(), [&](const Entity& e) { return e.side == ship_.side && is(e); });
    }
    int on_the_way(const Known& target) const override { return sim_.weapons_in_flight(ship_.side, target.id); }
    int own_spreads(const Known& target) const override {
        return static_cast<int>(std::count_if(sim_.entities.begin(), sim_.entities.end(), [&](const Entity& e) {
            return e.alive && e.is_missile && e.missile_launcher_id == ship_.id && e.munition.straight && e.munition.intended_target_id == target.id; }));
    }
    bool gun_can_fire(WeaponInventoryItem& gun, const Known& target, double range_nm) override {
        return mechanically_possible(gun, target) && sim_.gun_can_fire_at(ship_, gun, unit(target), range_nm) && !sim_.gun_held_back(ship_, gun, unit(target), range_nm);
    }
    double air_limit_nm(const WeaponInventoryItem& weapon, const Known& target) const override { return air_launch_limit_nm(ship_, weapon, *target.contact); }
    bool gets_there(const WeaponInventoryItem& weapon, const Known& target, bool at_air) const override {
        return at_air ? Simulation::gets_there(ship_, *target.contact, weapon.speed_kts, air_run_nm(ship_, weapon) + 0.01)
                      : Simulation::gets_there(ship_, *target.contact, weapon);
    }
    std::optional<Munition> munition(const WeaponInventoryItem& weapon, const Known& target) const override { return gr017_munition(weapon, unit(target)); }
    bool sam_ready(const WeaponInventoryItem& weapon, const Known& target) const override {
        return sim_.gr017_refusal(ship_, unit(target), weapon, Munition::Sam, false).empty();
    }
    std::optional<double> chance_against_missile(const WeaponInventoryItem& weapon, const Known& missile) const override {
        if (!weapon.payload.air_rating) return std::nullopt;
        const SideContact& contact = *missile.contact;
        game_air_combat::Target at;
        at.missile = true;
        const bool flies = ship_.vertical.domain == OperatingDomain::Air;
        at.size = static_cast<int>(flies ? RadarSignature::VerySmall : RadarSignature::Small); // Nobody knows yet; those against ships are often larger.
        at.speed_kts = contact.motion_known ? contact.estimated_speed_kts : UNKNOWN_MISSILE_KTS;
        at.low = contact.height_time_sec >= 0.0 ? contact.height_m < game_weapon_employment::SAM_LOW_TARGET_M : !flies; // Unmeasured, one that comes at ships skims the sea.
        game_air_combat::Shot shot{*weapon.payload.air_rating, weapon.payload.guidance_generation, weapon.payload.infrared,
            Simulation::fighter_radar_generation(ship_), weapon.sea_skimmer_capable ? 0 : weapon.sea_skimmer_partial ? 1 : 2};
        if (!flies) { // GR-127.
            shot.from_surface = true;
            shot.combat_generation = weapon.payload.man_aimed ? 0 : ship_.combat_generation;
            shot.automatic = !weapon.payload.man_aimed && ship_.automatic_combat;
            shot.range_nm = range_nm(missile);
            if (contact.motion_known) shot.bearing_shift_deg = Simulation::bearing_shift_deg(ship_, geo::estimated(contact), contact.estimated_heading_deg, contact.estimated_speed_kts);
        }
        return sim_.air_combat.chance(shot, at);
    }
    double least_chance_against_missile() const override { return ship_.vertical.domain == OperatingDomain::Air ? sim_.air_combat.worth_firing : sim_.air_combat.ship_worth_firing; }
    void fire_gun(WeaponInventoryItem& gun, const Known& target, double range_nm) override { sim_.fire_gun_salvo(ship_, unit(target), gun, range_nm, true); }
    bool launch(WeaponInventoryItem& weapon, const Known& target, Munition kind) override { return sim_.launch_gr017_weapon(ship_, unit(target), weapon, kind, true); }
    bool launch_missile(WeaponInventoryItem& weapon, const Known& target) override { return mechanically_possible(weapon, target) && sim_.launch_single_missile(ship_, unit(target), weapon, true); }
    bool chaff() override { return sim_.try_deploy_chaff(ship_, true, true); }
    void because(doctrine::Stage stage, const char* why, const Known& about) override {
        auto& last = sim_.decisions[ship_.id];
        if (last.first == why && last.second == about.id) return;
        last = {why, about.id};
        sim_.log_event("DECISION: [%s] %s %s: %s %s", side_str(ship_.side), ship_.name, doctrine::name(stage),
            sim_.contact_designators.format(about.contact->contact_type, about.contact->track_number).c_str(), why);
    }
private:
    static constexpr double UNKNOWN_MISSILE_KTS = 2000.0;
    // The game has no result for a weapon that meets something it cannot hit at all: a gun aimed at a missile
    // (close defense does that) or a ship-to-ship missile at a helicopter taken for a ship. It is not fired then.
    bool mechanically_possible(const WeaponInventoryItem& weapon, const Known& target) const {
        const Entity& e = unit(target);
        return !e.is_missile && !e.land_base && game_weapon_employment::lists(weapon.target_domains, domain_name(e.vertical.domain));
    }
    Entity& unit(const Known& target) const { return sim_.entities[target.unit]; }
    mutable std::optional<std::map<uint32_t, SideContact>> picture_;
    Simulation& sim_;
    Entity& ship_;
};

void Simulation::evaluate_defense_doctrine(Entity& ship) {
    ShipForCaptain captain(*this, ship);
    doctrine::defend(captain);
}

void Simulation::evaluate_offense_doctrine(Entity& ship) {
    ShipForCaptain captain(*this, ship);
    doctrine::engage(captain);
}

bool Simulation::may_return_fire(Entity& ship) {
    ShipForCaptain captain(*this, ship);
    return doctrine::may_return_fire(captain);
}

// GR-029: tells the player of an attack, and gives the radar order it triggers.
void Simulation::answer_attack(Entity& ship) {
    ShipForCaptain captain(*this, ship);
    const doctrine::Attack attack = doctrine::under_attack(captain);
    if (attack.by_missile_or_shell || attack.by_torpedo) {
        const bool begins = ship.return_fire_sec < 0.0 || sim_time - ship.return_fire_sec > game_doctrine::ATTACK_OVER_SEC;
        ship.return_fire_sec = sim_time;
        if (begins && ship.doctrine[DoctrineField::ReturnFire])
            side_weapon_event(ship.side, std::string("DOCTRINE: ") + ship.name + " is under attack; returning fire at hostile contacts");
    }
    // The exception ends with the attack; then the unit's EMCON applies again.
    if (!attack.by_missile_or_shell && ship.radar_alarm && sim_time - ship.attacked_sec > game_doctrine::ATTACK_OVER_SEC) {
        // Radars somebody has set one by one keep that, from during the attack or before it.
        radar_sensor::order_emcon(ship, static_cast<EmconMode>(ship.doctrine[DoctrineField::Radar]), false);
        for (auto& radar : ship.radars) if (!radar.mode_overridden && radar.own_mode_before_alarm) {
            radar.operating_mode = *radar.own_mode_before_alarm;
            radar.active_emitting = radar.operating_mode == EmconMode::Active && !ship.radar_damaged;
            radar.mode_overridden = true;
        }
        side_weapon_event(ship.side, std::string("EMCON: ") + ship.name + ": attack over, radars as ordered");
    }
    if (!attack.by_missile_or_shell) return;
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
