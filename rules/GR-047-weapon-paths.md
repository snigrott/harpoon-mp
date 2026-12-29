# GR-047 — Paths and seeker orders for weapons

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Extends:** [GR-015](GR-015-missile-guidance.md), [GR-017](GR-017-sam-torpedo-asw-employment.md), [GR-036](GR-036-firing-arcs.md). Harpoon V 7.4.8.

A weapon can be given waypoints on its way to the target, drawn on the map like the route of a ship ([GR-034](GR-034-time-and-routes.md)). It is an option. **Without it, choosing a target and firing works as before:** the weapon goes straight there.

A path can keep a missile clear of ships that would see or shoot at it, hide where it came from, or bring it in where the target has no gun that bears or has lost one ([GR-036](GR-036-firing-arcs.md)).

## Which weapons

| Weapon | Waypoints |
|---|---|
| Missile with `waypoints` in its record and either a modelled seeker or a land target | That number, each a turn of up to 90 degrees |
| Torpedo on a wire | Up to 4 for each order, any turn. A new path can be given while the wire holds |
| Everything else | None |

The records decide:

| Missile | Waypoints | Basis |
|---|---|---|
| Harpoon IC, YJ-83 | 3 | Published, see their records |
| Kalibr 3M-14 | 15 | Published, see its record |
| Kalibr 3M-54, 3M-54E, 3M-54E1 | 15 | PROVISIONAL, from the 3M-14 of the same family |
| Tomahawk TASM and TLAM-C | 15 | A planned route with several points is published; the number is PROVISIONAL |
| YJ-18A | 15 | PROVISIONAL, from the 3M-54 family that it resembles |
| P-120, P-270, P-500, P-700 | None | No public source found that they can be given any (searched 2026-12-29) |

Fifteen is the most that a path can hold. With the target that fills the 16 points a route on the map has room for. A missile with a land target has no seeker, so there is nothing to choose about its search.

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

Code: [game_weapon_path.hpp](../shared/game_weapon_path.hpp), `plan_path` in [sim/launch.cpp](../shared/sim/launch.cpp), [game_missile_guidance.hpp](../shared/game_missile_guidance.hpp).
Tests: `tests/test_scenario_tools.cpp`, `tests/test_map_mouse.cpp`.
