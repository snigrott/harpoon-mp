# GR-074 — Torpedo wakes

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** House rule. Harpoon V 10.2 says only that modern torpedoes leave no wake; no table for older ones was found. The distance follows a sighting in 1942, see [SOURCES.md](../SOURCES.md).

## Decision

Lookouts on a surface ship can see the track of an old torpedo that is coming. The ship is **warned**: a message and a red line on the map in that direction. **No contact is made.** Nobody can follow the torpedo, plot it or fire at it, and detection by sensors is unchanged.

The warning tells the bearing and which way the torpedo runs, each up to 5° off. It gives no range.

## Which torpedoes

`wake` in the weapon record: `visible`, `faint` or `none`. **Without it a torpedo leaves none, so all homing and modern torpedoes are as before.** The Type 93 burned oxygen and is `faint`. The other seven unguided ones ([GR-072](GR-072-unguided-torpedoes.md)) are `visible`.

## How far (PROVISIONAL)

2,000 yards at most, multiplied by:

| | Factor |
|---|---|
| Visibility below 60%, by day or night | visibility ÷ 60 |
| Sea state 3 / 4 / 5 / 6 or more | 0.75 / 0.5 / 0.25 / 0 |
| Faint wake | 0.25 |

Lookouts notice it somewhere between that distance and half of it, by one throw for each ship and spread. At 45 kt, 2,000 yards take 80 seconds. A Type 93 on a dark night is seen seconds before it arrives, or not at all.

## What ships do

A ship with *Evade when attacked* on ([GR-048](GR-048-evading-and-withdrawing.md)) combs the tracks: it turns parallel to them at full speed, towards or away, whichever is nearer. It then shows its narrow end, which is hard to hit. It goes back to its course 45 seconds after the last sighting. This is the same for both sides and for the ships of a player, who is not overruled when steering by hand.

## Limits

- Each ship sees for itself and does not warn others.
- Aircraft and submarines see no wakes. Drones have no lookouts.
- Ships recognise a spread fired by their own side and get no warning of it.

Network protocol 69. Code: `shared/game_torpedo_wake.hpp`, `shared/sim_torpedo_wake.inc`. Tests: `tests/test_torpedo_wake.cpp`.
