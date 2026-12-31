# GR-107 — Gunners, and aircraft that are damaged

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Geometry and ballistics, as in [GR-096](GR-096-guns-and-dogfight-missiles.md). Harpoon V has no turrets on aircraft as we fly them, and takes a damaged aircraft out of play (14.1).

## Gunners

Turrets, tail guns and guns by hand fire by themselves. Each has its own gunner, its own arc that turns with the aircraft, and its own rounds.

**At whom:** the nearest hostile aircraft in the arc and in reach that the gunner sees. An unknown one only with *Weapons, air* on **Free**. On **Hold** he still defends his aircraft, but only against one that attacks it: a hostile with its nose within 30° of him. The decision is in `shared/doctrine/gunner.hpp`.

**How well:** the same calculation as for a fighter's gun, with a wider scatter:

| Aimed | Fires from | Scatter | Which |
|---|---|---|---|
| By hand | 300 m | 40 thousandths | Walrus, Ar 196, side hatches of the Sunderland |
| In a turret with power | 500 m | 25 thousandths | Sunderland, Hudson |
| By radar | 1,500 m | 8 thousandths | Tu-22M3 |

He needs 1.5 seconds to take aim, fires for two and pauses for two. A turning aircraft is a bad place to aim from: the scatter grows with its g. A gun aimed by radar needs nobody to see the target, so it works at night and in cloud.

| Aircraft | Guns | Arc |
|---|---|---|
| Sunderland I | Tail turret, 4 × .303; nose turret, 1 × .303; 1 × .303 on each side | 90° to each side of the tail; 95° of the nose; 60° of straight abeam |
| Hudson I | Turret on the back, 2 × .303 | All round |
| Walrus I | 1 × .303 in front, 1 × .303 behind | 90° and 80° |
| Ar 196 | MG 81Z, 7.92 mm, behind | 70° |
| Tu-22M3 | 1 GSh-23 in the tail | 30° |

What is an estimate is marked in each record; the arcs all are.

## Damage

Shells take damage points. Until they are used up the aircraft flies on, but not as before. At half its damage points it is

- 18% slower, and
- turns with 30% less than it could: both in the turn it can hold and in the hardest.

Both grow evenly, to 35% and 60% shortly before the end.

**From 30% on it goes home** by itself, to the nearest base or ship that can take it, attacks nobody any more and leaves a fight. A new course from the player overrides that, as with fuel, until it is hit again. After landing it is repaired before it is made ready: 12 hours for all of its damage, less for less.

The unit's page shows the damage points that are left. The other side sees nothing of it but the lower speed.

**A missile that hits still destroys an aircraft,** as before and as in the rulebook.

## Effect

20 fights each, the attacker starting 0.6 to 1 nm behind, his weapons free:

| Attacker and target | Shot down, before | Shot down, now | Attacker lost | Attacker damaged, goes home |
|---|---|---|---|---|
| Ar 196 and Sunderland | 19 | 10 | 2 | 8 |
| Ar 196 and Hudson | 20 | 3 | 7 | 12 |
| Hudson and Ar 196 | 4 | 8 | 4 | 11 |
| Ar 196 and Walrus | 0 | 0 | 6 | 14 |

## Values

`config/dogfight.json` (`player/dogfight.json`), under `gunners` and `damaged`. All PROVISIONAL.

## Limitations

- Arcs are level: the turret on the back of the Hudson also reaches what is below it.
- Gunners do not fire at ships or at missiles.
- An attacker does not choose his approach to stay out of an arc.
- The guns that later marks of the Sunderland and Hudson carried are left out.

Code: `shared/game_air_gun.hpp`, `shared/doctrine/gunner.hpp`, `shared/sim/air_combat.cpp`, `shared/sim/flight.cpp`. Tests: `tests/test_dogfight.cpp`.
