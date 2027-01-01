# GR-086 — The computer launches aircraft

**Date:** 2026-12-29  
**Status:** Implemented; live acceptance pending  
**Extends:** [GR-030](GR-030-computer-opponent.md), [GR-050](GR-050-air-operations.md). First half of C1 on the [handoff page](../HANDOFF.md).  
**Source:** the owner's request; house rule.

Until now a side played by the computer used only the aircraft that were in the air already. Its bases never answered an attack, and no Soviet aircraft in the
catalogue carried a missile for use against ships beyond 5 nm.

## When it launches

Every 30 seconds the computer looks at each of its bases and carriers. **It uses only what that base or ship has seen or been told of**
([GR-082](GR-082-communications.md)), and only contacts known to be hostile.

| | Strike | Intercept |
|---|---|---|
| Target | The nearest surface ship | The nearest aircraft |
| Aircraft | Armed, with a missile that reaches at least 15 nm | Armed, with an air-to-air missile |
| Distance | 40% of its range, and half the reach of its missile | The same 40%, at most 200 nm |
| For one target | At most 4 | At most 2 |
| Rules of engagement of the base | Surface weapons not on Hold | Air weapons not on Hold |

Since December 31, 2026 fighters also meet unknown aircraft ([GR-126](GR-126-escorts-patrols-tankers.md)). Aircraft that can leave within 45 minutes are used, the readiest first. None is launched into a sea that could cost it.

## What they do

They fly towards the target as it is reported, to 70% of the missile's reach, or less if the rules say so. The usual automatic fire then decides whether to shoot
([GR-029](GR-029-doctrine.md)): a strike is held back when a neutral ship is too near. They go home when their missiles are gone, when they find nobody, or when nothing
has been heard of the target for 10 minutes. Being short of fuel or under attack comes first, as for every aircraft.

**A player launches their own aircraft.** That is also true where the player has handed ships to the computer.

## Default scenario

Four Tu-22M3 Backfire C with two AS-4 Kitchen each stand at Severomorsk-1, two of them ready. When RED is played by the computer they come for Iowa once New Jersey
has reported her. The regiments of the Northern Fleet flew from Olenya and Lakhta; Severomorsk-1 stands in for them.

## Limitations

- PROVISIONAL: all numbers above, and most ratings of the Backfire, its missile and its radar. The records say which.
- Escorts, patrols and tankers are in [GR-126](GR-126-escorts-patrols-tankers.md), strikes on bases in [GR-125](GR-125-computer-attacks-bases.md).
- Aircraft of one raid fly each by itself and do not fire together.
- The Forgers of Kiev stay aboard: their AS-7 reaches 5 nm.

Code: `shared/doctrine/air.cpp`. Tests: `tests/test_computer.cpp`.
