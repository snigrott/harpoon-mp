# GR-072 — Unguided torpedoes

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 7.5.2, 8.5.1 and 10.2.1–10.2.3; see [SOURCES.md](../SOURCES.md)

## Decision

A torpedo without a seeker runs straight. It is fired in a spread, by ships and submarines alike.

- **Launch.** One order fires one mount: all its tubes, up to six torpedoes. The spread goes to the point where it meets the target if that keeps its course and speed. In the launch window the quantity counts mounts, and only loaded ones. The spread can turn up to 45° from the direction of the tubes. The speed setting works as in [GR-040](GR-040-two-speed-torpedoes.md): automatic takes the fastest that gets there.
- **On its way** it cannot be steered. A target that changes course or speed in time is missed.
- **Attack.** The spread attacks a ship at the moment it draws level with it, if the ship is inside the danger zone. **That can be any ship, also a friendly or neutral one.** The first ship is attacked by the whole spread. If some hit, the others go on one by one; if all miss, the next ship meets the whole spread.
- **Danger zone.** The optional rule is used: 250 yards to each side at first, wider with the run and the number of torpedoes (about 1,250 yards for four after 4.5 nm).
- **Hits** depend on the length of the run, the number of torpedoes, the size of the ship and the angle. A ship seen from ahead or astern is hard to hit, so turning towards or away from torpedoes helps. A ship that lies still is easier to hit.
- **Never hit:** submarines below periscope depth, hovercraft and hydrofoils above the water.

| Four torpedoes at a medium ship, from the side | 1 nm | 2 nm | 4 nm |
|---|---|---|---|
| At least one hits | 59% | 33% | 17% |

The published tables are not reproduced. The game uses two curves fitted to them. The one for hits is 2 points of a hundred off on average and up to 23 at a quarter of a mile, where it favors several hits.

## Without an order

Automatic fire follows the side's rules of engagement, and also needs:

- a target whose course is known, within 4 nm of run (PROVISIONAL)
- nobody else in the lane: no friendly ship and, unless on Free, nobody who is not known to be hostile

## Data

| Torpedo | Settings (nm at kt) | Damage points | Carried by |
|---|---|---|---|
| Mk 15 Mod 0 | 7.4 at 26.5, 4.9 at 33.5, 3.0 at 45 | 73 | American destroyers, Atlanta |
| Type 93 | 21.6 at 37, 17.3 at 41, 10.8 at 49 | 95 | Takao, Akatsuki, Shiratsuyu, Asashio, Kagero, Akizuki |
| Type 90 | 8.1 at 35, 5.4 at 42, 3.8 at 46 | 87 | Fubuki, Hatsuharu |
| 8th Year Type No. 2 | 10.8 at 27, 8.1 at 32, 5.4 at 38 | 85 | Nagara, Sendai |
| Mark IX | 6.7 at 30, 5.2 at 36 | 84 | Sheffield, Tribal |
| Mark IX** | 7.4 at 35, 5.4 at 41 | 83 | N class |
| Mark VII (one setting) | 2.8 at 35 | 84 | Norfolk |
| Mark IV | 6.7 at 25, 4.9 at 29, 3.9 at 35 | 75 | Hood |
| G7a | 7.6 at 30, 4.3 at 40 | 79 | Prinz Eugen, Tirpitz |

- **Damage** is the formula for contact torpedoes ([GR-032](GR-032-estimates.md)) on the published charge. They always flood the ship (14.1.2).
- **In a ship record** `tubes` is the number of tubes in each mount, and `quantity` counts the reloads. A weapon whose `terminal_seeker` is `none` runs straight; `gyro_angle_deg` is its largest turn.
- **Reloads:** 3 minutes for each tube, the rulebook's figure for submarines (10.1). PROVISIONAL for ships. The Akatsuki's three reloads are left out, and none were found for the Akizuki and Tirpitz.

## Limits

- Lookouts can see the tracks late ([GR-074](GR-074-torpedo-wakes.md)). Only a sonar gives a contact, and the WWII records have none.
- Torpedoes are harmless for the first 0.2 nm (PROVISIONAL).
- Faulty torpedoes (American in 1942, early Type 93) are not modelled beyond the rulebook's cap of 85%.
- A player cannot choose a smaller spread or a course other than the meeting point, except down a bearing.
- Computer captains go in to torpedo range only if they are told to fight ([GR-075](GR-075-captains-in-surface-battles.md)).

Network protocol 67: the client learns the tubes in a mount and how many mounts are loaded.

Code: `shared/game_straight_torpedo.hpp`, `run_spread` in `shared/sim/torpedoes.cpp`. Tests: `tests/test_straight_torpedoes.cpp`.
