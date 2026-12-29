# GR-059 — Jammers and decoys

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Issue:** #6  
**Sources:** *Harpoon V* 8.4.1; *Harpoon V Jumpstart*, 1 March 2026 edition. See [SOURCES.md](../SOURCES.md)

When a radar-guided anti-ship missile reaches the ship it has locked, one throw decides whether it hits. It replaces the
old rule, by which every missile hit unless a chaff cloud removed it with a flat chance of 25%.

## The chance to hit

Without jammer or decoys it depends on the generation of the missile's seeker: 65, 75, 80 or 85% for generations 1 to 4.
Jammer and decoys lower it:

- **Decoys** work while a chaff cloud hangs near the ship. A cloud lasts 25 seconds and uses one salvo from the store.
- **A jammer** works by itself unless missile defense is on Hold or the ship has lost its power or CIC. It takes off 70% of what decoys take off. With both, the two effects are multiplied.
- **A newer ship generation** deceives better, **a newer seeker** resists better, and **small ships** hide better than large ones.
- **A seeker newer than the jammer homes on it.** The chance is then the same as without jammer and decoys.

Examples, for a small ship and a second-generation seeker: 75% with nothing, 39% with third-generation decoys and 26% with a jammer as well.

The rulebook gives the chances as a table, which is not reproduced here. The formula in `game_countermeasures.hpp`
was fitted to it. It is within 3 points for decoys, and gives the results of the Jumpstart's examples.

## A missile that misses

It is not destroyed. It loses its lock, flies on and searches again. It may lock another ship, friend or neutral, but
never the one it missed. Without a target it falls into the sea when its fuel is used up. A missile that has popped up
dives into the sea at once. The ship is told that a missile missed. The firing side is not told.

Guns fire first ([GR-058](GR-058-point-defense.md)); the throw is made for those that get through.

## Data

`electronic_countermeasures` in the ship record holds the generation and whether there is a jammer. It is published for
Biddle, the long-hull Perry and both Nanuchkas. For the others it is estimated (PROVISIONAL): third generation for American
ships and Type 054A, fourth for Type 052D, second for Soviet ships.
Wikipedia names the jammers, or an electronic warfare suite, of most of them; those of Kirov and Type 052D are assumed. A ship with chaff but no entry counts as second generation.

Seekers use `seeker_generation`. P-500 and P-700 have none, so `eccm_generation` holds an estimate, second and third. It
is a separate field because the first one also decides what a seeker can detect, and that is unchanged.

## Limits

- Missiles guided by command, laser or infrared are not deceived and always hit, as before: SS-N-14 against ships, Kh-23M and APKWS.
- Flares have no effect yet, and there are no decoys that are towed or fly.
- A working jammer cannot be switched off alone. Since [GR-085](GR-085-ship-jammers.md) the player sees it, and ESM hears it.
- Being locked by a missile is enough for the jammer to work; the ship need not have seen it.

Code: `shared/game_countermeasures.hpp`, `shared/sim/close_defence.cpp`. Tests: `tests/test_close_defence.cpp`.
