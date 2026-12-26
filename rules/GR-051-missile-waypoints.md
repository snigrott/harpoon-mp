# GR-051 — Missile waypoints and pop-up attacks

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 7.4.8; *Command: Modern Operations* for planning on the map

A missile can be sent around an island or a screen of ships, or made to come from another side.

## Waypoints

`waypoints` in the weapon record gives the number, three for the Harpoon IC and the YJ-83. They are set
in the Engage window, on the map.

- Each course change is at most 90 degrees, and points are at least 0.5 nm apart.
- The whole way counts against the range of the missile.
- A flight with waypoints needs a position to aim at. A bearing alone will not do.
- The missile turns over time, by the same rule as aircraft ([GR-049](GR-049-flight-and-fuel.md)), at up to 8 g and
  20° a second. It starts to turn a little early.
- Its seeker stays off until the last point is passed.
- An order the missile cannot fly is refused before it leaves the ship, with the reason.

## Pop-up

`popup` is `selectable` or `always`. The missile climbs to 300 m before its target and dives onto it over
the last mile. Up there it is no sea-skimmer, so close defence loses its penalty, and it can be seen
from farther away. A missile that misses after its pop-up gets no second chance.

Automatic fire uses no waypoints, and a pop-up only where the weapon always makes one.

## Limitations

- PROVISIONAL: turn rates, where the climb begins (5 nm), its height and the dive.
- The pop-up gives no bonus to hit or to damage.
- Torpedoes have no waypoints.

Code: `shared/game_missile_flight.hpp`, `shared/sim_air_operations.inc`. Tests: `tests/test_air_operations.cpp`.
