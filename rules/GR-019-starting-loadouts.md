# GR-019 — Starting loadouts

**Date:** 2026-12-25  
**Status:** Implemented

## Decision

Every unit starts the game with its default loadout: the weapons,
countermeasures and quantities in its database record. All players with the
same platform therefore start equal.

- No player order adds, removes or exchanges stores. Quantities change only by
  use in play.
- A scenario unit may state `"loadout": "default"` or leave it out. Any other
  loadout, or a unit that lists its own `weapons`, `magazines`, `stores`,
  `ammo` or `countermeasures`, stops the scenario from loading with a message
  that names the unit. Such fields used to be ignored without a warning.

## Exception: unmanned vehicles

Harpoon V 2.5.2 lets the payload of an unmanned vehicle be chosen before launch.
Its record can list `loadouts`, and the scenario names one of them
([GR-043](GR-043-unmanned-vehicles.md)). It cannot change during the game.

## Exception: Iowa class

The Iowa record lists two loadouts besides the default. `land_attack` has the 16 Harpoon and TLAM-C in all 32
Tomahawk cells; the test scenario `norwegian_sea_large.json` uses it for New Jersey. `guns` is the same ship without her 16 Harpoon and
32 Tomahawk. It is for gunnery, and no scenario of the game uses it. Neither is taken from a real load. As with
unmanned vehicles, the record says what can be chosen and the scenario only names it.

## Later work

Choosing other loadouts belongs to the scenario loader and editor, a separate
work item. It would extend the `loadout` field and still apply before the
game starts.

## Code and tests

`Simulation::require_default_loadout` in
[sim/setup.cpp](../shared/sim/setup.cpp).
[test_core.cpp](../tests/test_core.cpp) compares the starting stores of every
ship record with the catalogue and checks each refused field.
