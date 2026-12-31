# GR-087 — Torpedo wires and searches

**Date:** 2026-12-29
**Status:** Implemented; live acceptance pending
**Source:** Harpoon V 7.5.2 to 7.5.6; checked against 10.2.4 to 10.2.7. How often a throw is made and the depth of a search are project decisions.

Extends [GR-017](GR-017-sam-torpedo-asw-employment.md) and [GR-064](GR-064-torpedo-attacks.md). It is about torpedoes that home. Unguided ones are in [GR-072](GR-072-unguided-torpedoes.md).

## The wire

- One wire in five breaks at launch.
- After that it is in danger when the launching unit goes faster than 10 kt, turns more than 45° from its course at the launch, or changes to another depth level:

| Speed | Alone | With a turn or another depth |
|---|---|---|
| Up to 10 kt | 0% | 15% |
| Up to 15 kt | 25% | 60% |
| Up to 20 kt | 50% | 80% |
| More | 100% | 100% |

- One throw decides for each three minutes. It breaks at the moment the unit does what the throw does not allow, so slowing down in time helps only against the next throw.
- A torpedo dropped by a helicopter keeps its wire only while the helicopter goes at most 50 kt.
- **After a miss** (10.2.7): the wire trails on while the torpedo homes, in danger as before. If the torpedo then misses, the wire breaks in 40% of cases. Otherwise the boat steers it again: at the contact by itself, or where the player orders it.
- The side is told. The torpedo goes on by itself to where it was last sent, and takes no more orders.
- The computer's submarines stay below 10 kt while they wait for their torpedoes, unless they have to run.

## What the seeker finds

It pings and listens, and the farther of the two counts.

- **Pings** reach the seeker range of the record. A coated submarine takes a quarter off. Water shallower than 200 m halves it, or takes a quarter off for generation 4.
- **Listening** reaches half of that for a quiet target (60% for generation 1), twice as far for a noisy one, half as far for a very quiet one and a quarter for an extremely quiet one. The noise is the same as for sonar ([GR-022](GR-022-sonar-detection.md)), so speed and cavitation count.
- Another layer halves both, as before.

A noisy ship is therefore found as before in any water. A quiet, coated submarine in shallow water is found at three eighths to half of the range. Wakes are not affected.

## Torpedoes of one kind

- A torpedo that searches takes another of its kind for the target if that one searches or homes ahead of it, within twice the range at which it hears a quiet target, on a course less than 15° different. For those dropped into the water the course does not matter.
- Both are lost if both were searching. One that has already found its target goes on.
- **So the next one waits.** A launch is refused, with the reason, until the one before is far enough away, or the next goes 15° to one side. For a rocket that carries a torpedo, the place where it comes down counts. Only the side's own torpedoes are considered.

| Guidance generation | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| Distance between two, with the usual seeker range | 0.3 nm | 0.5 nm | 1 nm | 2 nm |

## Dropped into the water

Torpedoes from aircraft and rockets search in circles of half a mile. When there is a layer, they make one circle below it and the next above it. Until now they always searched below.

## Choosing the depth

**Search depth** in the Engage window, or **Search Above the Layer** and **Search Below the Layer** in the menu of a torpedo on its wire. An ordered torpedo stays on that side, also one that was dropped. Automatic works as before: below the layer against submarines, at 20 m against ships. Where there is no layer the choice makes no difference, and a torpedo on its wire says so.

## Where it is

| What | Where |
|---|---|
| Values | `config/torpedoes.json`; the player's changes in `player/torpedoes.json` |
| Reading them, and the formulas | `shared/torpedo_settings.hpp` |
| Wires, seekers and interference | `shared/sim/torpedoes.cpp` |

## Limits

- The search depth of a torpedo carried by a rocket cannot be chosen.
- While it homes, the torpedo takes no orders.
- Ice is not in the game.
- The placement roll of the rulebook is not made, so coating and shallow water shorten the seeker's range. For another attack after a miss they also count as in GR-064.
- A wire cannot be cut on purpose, and does not keep its tube from being loaded again.

Test: `tests/test_torpedo_wires.cpp`.
