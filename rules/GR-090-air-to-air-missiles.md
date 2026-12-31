# GR-090 — Air-to-air missiles

**Date:** 2026-12-29
**Status:** Implemented; live acceptance pending
**Source:** Harpoon V 7.4.2, 8.1.1 (page 8-8), 9.3 and 9.5 with the errata of July 28, 2026. Ratings of missiles and equipment are ESTIMATED.

Until now every air-to-air missile hit 70 times in 100, or 80 if the target did not evade.

## The chance to hit

A missile has a rating. This is added up, and each point is worth 10 in 100. A sum of 0 gives 30 in 100. The least is 1, the most 85.

| | Points |
|---|---|
| Rating of the missile | 1.5 to 4 |
| Radar of the fighter, generation 1 to 6, if it was on at the launch | 0, 0, 1, 2, 2.5, 3; against missiles 1 to 1.5 less |
| Speed of the target | 2 up to 250 kt, 1 up to 500 kt, 0 up to 750 kt, -1 up to 1,525 kt, then one less for each step |
| Radar size of the target | Very small -1, stealthy -2. For a heat seeker a stealthy target is only a very small one |
| Target at 30 m or lower | 0, -2 or -4, by what the missile can do against sea-skimmers |
| Aircraft that evades | Less its maneuver rating: 4.5 for an F-15, 0.5 for a P-3 |
| Jammers, flares and chaff | See below |
| Missile that weaves | -1 |

**An aircraft that does not evade** counts as not maneuvering at all, and its countermeasures do half. Whether it evades is decided as before ([GR-048](GR-048-evading-and-withdrawing.md)): its crew has to know of the missile, so a heat seeker that nobody has seen is far more dangerous.

| Evading / not evading, in 100 | F-15C | MiG-29 | A-6E | Tu-22M3 | P-3C |
|---|---|---|---|---|---|
| AIM-9M from an F-15C | 30 / 80 | 35 / 82 | 70 / 85 | 75 / 85 | 85 / 85 |
| AIM-7M from an F-15C | 8 / 62 | 25 / 73 | 60 / 82 | 65 / 75 | 85 / 85 |
| AIM-54A from an F-14A | 1 / 38 | 6 / 50 | 35 / 60 | 45 / 55 | 70 / 75 |
| R-73 from an Su-27 | 25 / 75 | 30 / 78 | 65 / 85 | 70 / 80 | 85 / 85 |

| The modern fighters | F/A-18E | J-11B | J-15 | Su-35S | F-15C | Su-27 |
|---|---|---|---|---|---|---|
| AIM-120C from an F/A-18E | 20 / 78 | 35 / 85 | 40 / 85 | 30 / 85 | 35 / 85 | 50 / 85 |
| AIM-9X from an F/A-18E | 45 / 85 | 50 / 85 | 55 / 85 | 45 / 85 | 50 / 85 | 55 / 85 |
| PL-12 from a J-11B | 8 / 68 | 20 / 78 | 25 / 78 | 15 / 78 | 20 / 78 | 40 / 85 |
| PL-8B from a J-11B | 30 / 80 | 35 / 85 | 40 / 85 | 30 / 85 | 35 / 85 | 40 / 85 |
| R-77-1 from an Su-35S | 15 / 73 | 30 / 82 | 35 / 82 | 25 / 82 | 30 / 82 | 45 / 85 |

## Countermeasures

`missile_countermeasures` in the record of an aircraft gives generations for `radar_jammer`, `infrared_jammer` and `decoys` (flares and chaff). Radar jammers work against radar homing, infrared jammers against heat seekers, decoys against both. A newer seeker is harder to deceive. The game uses a formula fitted to the published tables, within half a point for one kind and one point for two together.

They are not used up. Generation 1 stands for equipment before 1970, 2 for the seventies, 3 for the eighties; Soviet dispensers of the eighties are 2, like those of the MiG-23ML in the rulebook's example. An aircraft without a source for its equipment has none; [SOURCES.md](../SOURCES.md) lists them.

## Launching

- A heat seeker cannot be fired at a target inside or behind solid cloud, or from inside one.

## Missiles with a radar of their own

The AIM-120C, PL-12 and R-77-1 need the launching fighter's radar only to follow the target, and only until they are 10 nm from it. A fighter can therefore guide several at once: as many as `engagement_channels` in the record of its radar.

**When the target notices:**

| Missile | The first sign |
|---|---|
| AIM-7M, R-27R, R-33, AIM-54A: the fighter's radar lights up the target | The launch |
| AIM-120C, PL-12, R-77-1: the target is only followed, which looks like any search | The missile's own radar, 10 nm out |
| Heat seekers | None, unless its side has the missile on the plot within 15 nm |

It is the same for missiles of ships. Until December 29, 2026 any missile that needed the fighter's radar gave itself away at the launch, so that a target 57 nm away turned aside at once and never fired back.

## A missile coming at an aircraft

An aircraft defends itself against any missile it has recognized as coming at it, whether another aircraft fired it or a ship:

1. **It shoots back if it can.** The crew takes the missile with the best chance to hit, by what it knows of the target, and only one with at least 10 in 100 (`worth_firing_at_missile_percent`). An AIM-9M has about 50 in 100 against another Sidewinder.
   **A missile made against aircraft can only be shot at up to Mach 2.5** (1,525 kt, `fastest_missile_to_shoot_at_kts`): the Sidewinder, R-60 and R-73 are slower, the Sparrow, Phoenix, R-27, R-33 and most missiles from ships are faster. Missiles on their way to ships have no such limit, because they fly straight for minutes.
2. **It evades**, in the same moment, as in [GR-048](GR-048-evading-and-withdrawing.md). While it evades it cannot fire.

Both follow its rules of engagement: *Self-defense* and *Evade when attacked*. A player can fire with any chance, but not above the limit of speed.

## Where physics and our engine come first

| In the rulebook | Here |
|---|---|
| A missile at another height is less likely to hit | It really climbs or dives, and runs out of range if it has to |
| Slow and fast launches change the range | The same, worked out from the real speeds ([GR-054](GR-054-missile-reach.md)) |
| The radar always helps | Only if it is on |
| Aircraft cannot shoot at any missile made against aircraft (9.3): small, very fast and only seconds in the air | That holds for those faster than Mach 2.5. Slower ones can be shot at (the owner's decision) |
| Radar size counts for every missile | Not its stealthy shape for a heat seeker |
| The worked example gives a second-generation radar one point | The table gives none; the table is used |

## Where it is

| What | Where |
|---|---|
| Values | `config/air_combat.json`; the player's changes in `player/air_combat.json` |
| Reading them, and the formula | `shared/game_air_combat.hpp` |
| Ratings of missiles | `air_to_air_rating` and `guidance_generation` in their records |
| What a missile and its target bring with them | `air_missile_chance` in `shared/sim/missiles.cpp` |

## Limits

- Missiles fired by ships keep their own chances ([GR-017](GR-017-sam-torpedo-asw-employment.md)). They follow the same table in the rulebook.
- The weight of weapons does not lower the maneuver rating yet (A6 on the [handoff page](../HANDOFF.md)).
- All heat seekers in the catalogue can be fired from any side. Older ones, which need the tail of the target, are not in it.
- Rain and snow do not disturb heat seekers.
- How far to the side a heat seeker can be fired is in [GR-096](GR-096-guns-and-dogfight-missiles.md).
- The figures of the modern radars, missiles and jammers are thin guesses from public claims; each record says how it was made. The PL-12's own radar and the Type 1493 are the weakest.
- A target that flies into a cloud after the launch is not lost.
- Dogfights and guns are in [GR-094](GR-094-pilots-at-close-range.md) and [GR-096](GR-096-guns-and-dogfight-missiles.md). No missile is better or worse in one than its rating says (A9).

Test: `tests/test_air_combat.cpp`.
