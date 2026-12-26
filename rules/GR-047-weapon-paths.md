# GR-047 — Paths and seeker orders for weapons

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Extends:** [GR-015](GR-015-missile-guidance.md), [GR-017](GR-017-sam-torpedo-asw-employment.md), [GR-036](GR-036-firing-arcs.md). Harpoon V 7.4.8.

A weapon can be given waypoints on its way to the target, drawn on the map like the route of a ship ([GR-034](GR-034-time-and-routes.md)). It is an option. **Without it, choosing a target and firing works as before:** the weapon goes straight there.

A path can keep a missile clear of ships that would see or shoot at it, hide where it came from, or bring it in where the target has no gun that bears or has lost one ([GR-036](GR-036-firing-arcs.md)).

## Which weapons

| Weapon | Waypoints |
|---|---|
| Missile with `waypoints` in its record and a modelled seeker | That number, each a turn of up to 90 degrees |
| Torpedo on a wire | Up to 4 for each order, any turn. A new path can be given while the wire holds |
| Everything else | None |

The records decide. Three waypoints for the Harpoon IC and the YJ-83 are unchanged.

## At launch

- The path ends at the target: where the side's own track says it will be when the weapon arrives. As before, a missile keeps that position. A bearing alone is not enough.
- **The whole way counts against the range.**
- The weapon must be able to leave towards its first waypoint. A missile can use waypoints it has left over to turn there from its launcher, 90 degrees each.
- A refused path spends no ammunition, and the reason is given.

## When it starts to search

The player's order overrides the weapon's own habit, for that shot only. The database is not changed.

| Order | The seeker starts |
|---|---|
| Automatic, no path | As in GR-015 and GR-017 |
| Automatic, on a path | The same, but not before the last leg. Otherwise it would see the target across a bend and cut the corner |
| At a waypoint | When it gets there |
| Before the target | With that much of the way left |

Once it searches, it leaves the path for the first target it accepts. Early finds a target that has moved, but warns the enemy sooner and may take another ship. Weapons that radiate from launch by their record still do on automatic.

## Who sees it

Only the weapon's own side sees its path, until the seeker takes over.

## Limitations

- Missiles do not get a new path in flight, and salvos are not timed to arrive together.
- Paths do not avoid land. A torpedo that meets it is lost.
- A missile with its own speed and height for the attack changes to them when its seeker starts, also when that is early.
- Automatic fire and the computer do not plot paths.
- The browser client cannot plot paths.

Code: [game_weapon_path.hpp](../shared/game_weapon_path.hpp), `plan_path` in [sim_core.hpp](../shared/sim_core.hpp), [game_missile_guidance.hpp](../shared/game_missile_guidance.hpp).
Tests: `tests/test_scenario_tools.cpp`, `tests/test_map_mouse.cpp`.
