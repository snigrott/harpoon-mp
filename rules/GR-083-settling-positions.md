# GR-083 — How a position settles

**Date:** 2026-12-28
**Status:** Implemented; live acceptance pending
**Source:** The idea is Harpoon V 6.3 to 6.3.2: a good solution takes turns of tracking, more of them far away, with passive sensors and with an old combat system. The game keeps its own tracking physics ([GR-014](GR-014-general-sensor-contact-workflow.md)) instead of the tables. All values are project decisions.

## What the player sees

The area around a contact is an **ellipse**: where the target probably is.

| Sensor | Shape |
|---|---|
| Radar, active sonar | Short along the line of sight, wide across it |
| Two crossed bearings | Long along the bearings, thin across |
| Several sensors | What they have in common |

It **shrinks while the target is tracked** and **grows when the fix is lost**. The contact's details say how much longer it takes: `Still settling: track it for another 3 min`.

## How it settles

Two parts add up to the ellipse:

1. What the track filter knows, from the errors of the sensors and the target's motion. It now keeps a true ellipse; before, it was a circle.
2. What has not settled yet. It starts as a share of the distance and melts away in the time below. After a minute without news it comes back at the same pace.

| | First plots off by | Time to settle, generation 4 | Times, by generation 1 to 6 |
|---|---|---|---|
| Radar | 3% of the distance | None up to 25 nm, then 4.8 s for each mile: 4.4 min at 80 nm | 1.3, 1.3, 1.1, 1, 0.7, 0.7 |
| Crossed ESM bearings | 8% | 12 s for each mile: 16 min at 80 nm | 1.6, 1.6, 1.3, 1, 0.8, 0.6 |

- The older combat system counts when two ships cross their bearings. Weapons can only be aimed by it over a fast data link ([GR-084](GR-084-what-a-crew-can-handle.md)).
- Missiles in flight do not settle: nobody has the time.
- Sonar and sightings keep the errors they had.

## What it does

Weapons are held back while the position is not good enough: **Uncertain positions** in the rules of engagement ([GR-029](GR-029-doctrine.md)). On *Precise only* and *Moderate* a ship therefore waits longer for a distant target. A missile fired early looks for its target in the larger area, and may find somebody else there ([GR-015](GR-015-missile-guidance.md)).

## Where it is

| What | Where |
|---|---|
| Values | `config/fire_control.json`; the player's changes in `player/fire_control.json` |
| Generation of a ship's combat system | `combat_system` in its record; 4 without one |
| Matrices and ellipses | `shared/game_uncertainty.hpp` |
| The filter, and settling | `shared/game_track_management.hpp` |

`basis` in a record says where the generation comes from: *America's Navy* for the American ships and the rulebook's example for Sovremenny (`published`), else `estimated`.

Test: `tests/test_uncertainty.cpp`.
