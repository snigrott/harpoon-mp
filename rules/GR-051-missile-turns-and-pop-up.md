# GR-051 — How missiles turn, and pop-up attacks

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 7.4.8

Waypoints for missiles are in [GR-047](GR-047-weapon-paths.md). This page is about how a missile flies them, and how
it can end its flight.

## Turning

- An anti-ship missile turns over time, by the same rule as aircraft ([GR-049](GR-049-flight-and-fuel.md)), at up to 8 g and
  20° a second.
- It flies over each waypoint and then turns, so it swings a little wide.
- A waypoint too close to turn onto counts as passed. The missile does not circle it.
- Once its seeker has locked on, it goes straight for the target as before.

## Pop-up

`popup` in the weapon record is `selectable` or `always`. **Pop-up attack** in the Engage window orders it, with or
without waypoints.

The missile climbs to 300 m before its target and dives onto it over the last mile. Up there it is no sea-skimmer,
so close defence loses its penalty, and it can be seen from farther away. A missile that misses after its pop-up gets no
second chance.

Automatic fire uses a pop-up only where the weapon always makes one.

## Limitations

- PROVISIONAL: turn rates, where the climb begins (5 nm), its height and the dive.
- The pop-up gives no bonus to hit or to damage.
- Torpedoes and anti-air missiles still turn at once.

Code: `shared/game_missile_flight.hpp`, `shared/sim_air_operations.inc`, `steer_seeker_missile` in
`shared/sim_core.hpp`. Tests: `tests/test_air_operations.cpp`.
