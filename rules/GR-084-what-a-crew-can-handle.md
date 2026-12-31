# GR-084 — What a crew and its computers can handle

**Date:** 2026-12-29
**Status:** Implemented; live acceptance pending
**Source:** Harpoon V 6.2.2 (gun directors), 6.3.3 (cross-fixes), 6.3.9 and 6.3.10 (data links), 6.4 (submarine fire control). The times are project decisions.

## Crossing bearings

Two units that each have only a bearing on a target can cross them. The map always shows where they cross, with its ellipse ([GR-083](GR-083-settling-positions.md)). **Weapons can be aimed by it only over a fast data link:**

- Both have a near-real-time or real-time link of the same family ([GR-082](GR-082-communications.md)), and one of them has reported within 15 seconds. The other only has to listen.
- With **Radio** on Intermittent that is once in each interval. A position that was good enough stays so for a minute.
- An aircraft with a fast link has it with its own ship, whatever the ship uses with the fleet (Hawklink). So has a drone with the unit that controls it.
- Without such a link, by voice or lamp or in radio silence, the contact counts as a bearing. A bearing-only launch is still possible.

Two frigates that share only the slow Link 14, for instance, see where their towed arrays cross on a submarine, but a helicopter cannot drop a torpedo on that. It takes a position of its own.

This holds for ESM and for sonar. Radar, sightings and echoes measure a position by themselves.

## Gun directors

- A director aims at one target. Several guns can share it against that target; a gun of another kind that wants a different one waits, or fires with its own sights if it has any ([GR-069](GR-069-surface-gunnery.md)). A director is free again 30 seconds after the last salvo it aimed.
- A sensor hit can take the optical director too. The guns are then left with their own sights.

## Sonar contacts and torpedoes

| Combat system generation | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Sonar contacts it can follow | 1 | 2 | 4 | 8 | 32 | 64 |
| Wire-guided torpedoes at once | 0 | 1 | 2 | 2 | 4 | 4 |

- The nearest contacts count. One that is followed gives way only to one at least a fifth nearer, or after 3 minutes without hearing it. The side is told when a unit hears more than it can follow.
- Torpedoes and other units' active sonar are always heard.
- One more torpedo on a wire is refused until another has finished. Fired by bearing only, it needs no wire.
- Improved Los Angeles: 2 torpedoes, as all American boats but the Seawolf class.

## Told where to listen

- A fast data link counts as an alerted sonar operator for as long as it reports the contact ([GR-022](GR-022-sonar-detection.md)).
- Any other report does so once, for 3 minutes.

## Where it is

| What | Where |
|---|---|
| Numbers by generation | `config/fire_control.json` |
| Times for bearings and cueing | `config/communications.json` |
| A ship's own number of torpedoes | `combat_system.wire_torpedoes` in its record |
| Who is linked with whom | `Simulation::bearings_linked` in `shared/sim/comms.cpp` |

## Limits

- The player cannot choose which sonar contacts are followed.
- How many optical directors a ship has is not in the records, so each kind of gun is taken to have its own.
- A director that aims at aircraft or missiles is counted separately ([GR-058](GR-058-point-defense.md)).
- Data links do not help radar operators.
- A helicopter finds that position with its magnetic detector ([GR-108](GR-108-magnetic-detectors.md)). Sonobuoys are still to come (`docs/PUNCHLIST_4.5.md`).

Test: `tests/test_fire_control.cpp`.
