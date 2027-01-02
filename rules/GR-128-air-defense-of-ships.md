# GR-128 — Air defense of ships, and guided missiles that miss

**Date:** 2027-01-01  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V sections 6.1, 8.1.1 (page 8-8) and 8.4.1, with the errata of July 28, 2026. Ratings: see [below](#ratings).

Until now every missile of a ship hit 70 times in 100, less against fast and low targets, and left as soon as a target was on the plot.

## The chance to hit

Missiles of ships and bases follow the same table as those of aircraft ([GR-090](GR-090-air-to-air-missiles.md)): a rating, points added and taken off, 10 in 100 for each point, 30 in 100 at zero, never more than 85 or less than 1. Speed, radar size, height, weaving, evading and countermeasures of the target count as there. In place of the fighter's radar:

| | Points |
|---|---|
| Combat system of the ship, generation 1 to 6 | -1, -1, 0, 0.5, 1, 1 |
| It fires by itself (Aegis, and the Type 052D by estimate) | 0.5 more |
| Hit up to 30, 60, 90, 135 nm from the ship, and beyond | 0, -0.5, -1, -1.5, -2 |
| Target flies past: its bearing turns by up to 20, up to 45, more than 45 degrees | 0, -2, -4 |

**Flying past** is measured when the missile is fired: by how much the bearing would turn in three minutes, but never more than the angle between the target's course and the line to the ship. A missile aimed at a neighbor close by is therefore nearly as easy as one aimed at the ship herself, and a hard target in its last miles.

**A ship does not waste missiles:** she does not fire by herself at a missile with less than 5 in 100, by what her side knows of it. A player can order it all the same.

## Reaction time

The first missile at an aircraft or missile leaves only when the combat system is ready. The clock starts when the side first has the target on its plot, by any sensor.

| Generation | 1 | 2 | 3 | 4 | 5 and 6 | Automatic |
|---|---|---|---|---|---|---|
| Normally | 4 min | 3 min | 90 s | 60 s | 30 s | At once |

Bad luck adds up to two minutes, good luck takes off up to one. Each ship has her own luck with each target. An old ship that finds a sea-skimmer on her horizon will therefore often have only her guns. An order to fire earlier is refused, with the seconds that are missing.

Not for aircraft, for guns, or for a missile aimed from the shoulder (SA-N-8). That one also gets no points from a combat system.

## Ratings

| Missile | Rating | From |
|---|---|---|
| ESSM | 3.5 | America's Navy |
| SM-2MR Blk IIIA | 3.0 | America's Navy |
| SM-1MR Blk VIB, Sea Sparrow RIM-7M | 2.5 | America's Navy |
| SM-2ER Blk II | 2.0 | America's Navy |
| Osa-M, Osa-MA, Osa-MA-2 | 1.0, 1.5, 2.0 | Russia's Navy errata, August 10, 2026 |
| HHQ-9B | 3.5 | ESTIMATED |
| HHQ-16, HHQ-10, Kinzhal | 3.0 | ESTIMATED |
| S-300F (SA-N-6), Uragan (SA-N-7) | 2.5 | ESTIMATED |
| I-HAWK | 2.0 | ESTIMATED |
| Shtorm-M (SA-N-3) | 1.5 | ESTIMATED |
| S-125 (SA-3), Strela-3 (SA-N-8) | 1.0 | ESTIMATED |

The record of each missile says what an estimate rests on. From America's Navy too: the SM-1MR Blk VIB, SM-2MR Blk IIIA and RIM-7M can hit sea-skimmers in full; until now they could in part. Both Nanuchkas have a combat system of generation 4 (Harpoon V Jumpstart).

Some chances against one missile coming straight in, in 100:

| | Harpoon | P-120 | P-500 | P-270 |
|---|---|---|---|---|
| SM-2MR, Arleigh Burke | 55 | 75 | 45 | 55 |
| SM-1MR, Perry | 40 | 60 | 30 | 40 |
| SM-2ER, Biddle | 20 | 60 | 30 | 20 |
| Kinzhal, Udaloy | 40 | 60 | 30 | 40 |
| Osa-MA, Nanuchka | 10 | 50 | 20 | 10 |
| S-300F, Kirov | 15 | 55 | 25 | 15 |

## Missiles steered to a ship, or following a laser or heat

They always hit unless shot down. Now the generation of their guidance decides, as for radar seekers without jammer or decoys ([GR-059](GR-059-countermeasures.md)): 65, 75, 80, 85 in 100.

| Missile | Generation | Against it |
|---|---|---|
| Kh-23M, steered by radio | 1 | Nothing |
| SS-N-14, heat seeker at the end | 2 | Flares, which go up with every chaff salvo |
| APKWS, laser | 4 | Nothing |

Jammers do nothing to any of them. One that misses falls into the sea: it cannot search for another ship. Against bases the error of the missile decides, as before ([GR-117](GR-117-strikes-on-bases.md)).

## Where it is

| What | Where |
|---|---|
| Points | `from_ships` in `config/air_combat.json` |
| Reaction time | `reaction` in `config/fire_control.json` |
| Ratings | `surface_to_air_rating`, `guidance_generation` and `man_aimed` in the record of the missile; `automatic` in `combat_system` of the ship |
| Code | `shared/game_air_combat.hpp`, `air_missile_chance` in `shared/sim/air_combat.cpp`, `reaction_left_sec` in `shared/sim/launch.cpp`, `missile_hits` in `shared/sim/close_defence.cpp` |

Test: `tests/test_air_defence.cpp`.

## Limits

- The rulebook limits how often a ship can fire at a target. Here the real flight times, launchers and guidance channels do.
- Bases count as generation 4; they have no combat system in their records.
- No bonus for a ship that has heard the radar of the missile before she sees it, no penalty for steep dives, and none for helicopters behind trees.
- Against ships these missiles keep `hit_probability`. So does a missile without a rating, which also needs no reaction time.
- Smoke against lasers is not built.
