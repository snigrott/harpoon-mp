# GR-058 — Guns against missiles

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Issue:** #9  
**Sources:** *Harpoon V* 8.1.3–8.1.5 and its anti-air gun tables; *Harpoon V Jumpstart*, 1 March 2026 edition; *Expanded Critical Hit Tables*. See [SOURCES.md](../SOURCES.md)

A ship's guns fire by themselves at missiles that have locked on it and are within 4 nm. Before, only the strongest gun
fired, it used no ammunition, and it fired at every missile. Now a big enough salvo gets through.

## Who fires, and how often

| | Shots in 30 seconds |
|---|---|
| A mount that aims itself (Phalanx, Type 730) | Two, at one missile or at two |
| A director, with the guns it aims | One |

- **Each mount and each director counts separately.** They must be working, cover the missile's direction and have ammunition.
- **Guns that share one director fire together**, and their strengths are added. With more directors than kinds of gun, each kind gets a director of its own.
- A director needs its radar on. While it guides a surface-to-air missile it cannot aim guns.
- The missile that has been shot at least comes first, then the one that arrives first. Directors fire before the mounts that aim themselves.

## The chance to hit

The strength in the weapon record is changed as follows, and the rulebook's table turns the result into 6% to 90%.
At zero or less there is no shot, and no ammunition is spent.

| | |
|---|---|
| Speed up to 250 / 500 / 750 / 1,525 / 2,300 / 3,075 kt, or more | +2 / +1 / 0 / −1 / −2 / −4 / −6 |
| Size on radar: large, medium or small, very small, stealthy | +1 / 0 / −1 / −2 |
| Weaves at the end / known not to / not known | −1 / +2 / 0 |
| Has popped up (instead of the line above) | −4 |
| At 30 m or lower, and no gun in the group can follow sea skimmers | −3 |

The bonus that light guns used to get is gone: it is not in the rules.

## Ammunition

Guns up to 65 mm fire one burst at each missile. Larger ones fire for 10 seconds. The rounds come from the mount that fires and
are gone for gunfire too. A Phalanx starts with five bursts. When it is empty the ship is told.

## Fragments

A missile destroyed within 4 nm of its target, by guns or by a surface-to-air missile, can still shower it with fragments:

| Destroyed by | Up to 750 kt | Up to 1,525 kt | Faster |
|---|---|---|---|
| Gun, 30 mm or less | 10% | 50% | 90% |
| Gun, 65 mm or less | 0 | 40% | 70% |
| Larger gun | 0 | 10% | 20% |
| Surface-to-air missile | 0 | 10% | 30% |

Fragments cost no damage points. They cause half the critical hits of the missile's airframe, mostly on sensors and weapons, and never set off a magazine.

## Provisional values and limits

- PROVISIONAL: 10 seconds of fire for larger guns, and 3 seconds for a self-aiming mount to turn to its second target.
- `terminal_maneuver` in the weapon record is `weaving` for Harpoon and `none` for P-120, both from the Jumpstart. For P-270 and YJ-18A it is estimated from public descriptions.
- Guns are not reloaded from below, so an empty Phalanx stays empty.
- Only missiles are fired at, not aircraft. Guns do not help another ship.
- Armor does not stop fragments yet (#20). Results on the flight deck count as weapon hits.
- As before, guns react to a missile whether or not the ship has seen it.

Code: `shared/game_point_defense.hpp`, `shared/sim_close_defence.inc`. Tests: `tests/test_close_defence.cpp`.
