#pragma once
#include "decision.hpp"
#include "../entity.hpp"
#include "../game_doctrine.hpp"
#include "../game_track_management.hpp"
#include "../game_weapon_employment.hpp"
#include <functional>
#include <map>
#include <optional>
#include <vector>

// GR-081: what a ship does by itself, whoever commands it: answers an attack, defends
// itself and fires as its rules of engagement allow. The decisions are here. The game
// carries them out through OwnShip (shared/sim/tactics.cpp) and decides nothing.
namespace doctrine {

// A contact of the ship's side, and which unit it is to the game.
struct Known {
    size_t unit = 0;
    uint32_t id = 0;
    const SideContact* contact = nullptr;
};

class OwnShip {
public:
    virtual ~OwnShip() = default;
    // The ship, and what its side knows.
    virtual Entity& self() = 0;
    virtual double now() const = 0;
    virtual const std::map<uint32_t, SideContact>& contacts() const = 0;
    virtual std::vector<Known> known() const = 0; // Without those it knows to be destroyed.
    virtual double range_nm(const Known& target) const = 0;
    virtual FireControlQuality quality(const Known& target) const = 0;
    virtual bool hears(uint32_t id) const = 0; // It has a bearing of its own to it.
    virtual bool taken_for_airliner(const Known& target) const = 0; // GR-097.
    virtual bool any_friend(const std::function<bool(const Entity&)>& is) const = 0; // Of the side's units, itself included.
    // What its weapons can do.
    virtual int on_the_way(const Known& target) const = 0;
    virtual int own_spreads(const Known& target) const = 0;
    virtual bool gun_can_fire(WeaponInventoryItem& gun, const Known& target, double range_nm) = 0;
    virtual double air_limit_nm(const WeaponInventoryItem& weapon, const Known& target) const = 0;
    virtual bool gets_there(const WeaponInventoryItem& weapon, const Known& target, bool at_air) const = 0;
    virtual std::optional<Munition> munition(const WeaponInventoryItem& weapon, const Known& target) const = 0;
    virtual bool sam_ready(const WeaponInventoryItem& weapon, const Known& target) const = 0;
    // GR-090: what an air-to-air missile can expect against a missile, by what the crew knows of it. Nothing for other weapons.
    virtual std::optional<double> chance_against_missile(const WeaponInventoryItem& weapon, const Known& missile) const = 0;
    virtual double least_chance_against_missile() const = 0;
    // What it can do.
    virtual void fire_gun(WeaponInventoryItem& gun, const Known& target, double range_nm) = 0;
    virtual bool launch(WeaponInventoryItem& weapon, const Known& target, Munition kind) = 0;
    virtual bool launch_missile(WeaponInventoryItem& weapon, const Known& target) = 0;
    virtual bool chaff() = 0;
    // Why it does what it does.
    virtual void because(Stage stage, const char* why, const Known& about) = 0;
};

struct Attack { bool by_missile_or_shell = false, by_torpedo = false; };
Attack under_attack(OwnShip& ship);
bool may_return_fire(OwnShip& ship);
void defend(OwnShip& ship);  // Against missiles: SAMs and chaff.
void engage(OwnShip& ship);  // Ships, aircraft and submarines.

} // namespace doctrine
