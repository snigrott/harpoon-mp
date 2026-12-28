# GR-052 — Land bases

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V chapter 4 for flying from them; positions from Wikipedia. Which bases to use follows the
base lists of the Harpoon computer games ([SOURCES.md](../SOURCES.md)).

An air base is a unit that does not move. It has a radar, runways, helicopter spots and room for
aircraft ([GR-050](GR-050-air-operations.md)).

- **Everybody knows where bases are.** They are on every side's map from the start, by name. Sensors add
  nothing to that, except that the radar of a base is heard like any other. Detection itself has not changed.
- **Weapons need `land` among their target domains.** At present these are ships' guns, the Iowa's batteries included, the Tomahawk TLAM-C
  and the SS-N-21a, which no unit carries. A missile also needs a speed and a damage figure, and no seeker.
  Missiles with a seeker for ships are refused.
- **Only by order.** Automatic fire and the computer leave bases alone.
- **Damage.** A base has damage points and no critical hits. Each hit may destroy the radar; the chance is twice the
  share of the base that the hit destroys. At half its points flying stops. At none the base and the aircraft on
  it are lost.

The default scenario has six bases on each side, and Iowa within gun range of Andoya. Records are in `database/facilities/`.

## Limitations

- The map is flat, so distances to the bases on the Kola peninsula are up to about 25% too long.
- A gun reaches as far on land as at sea. Shelling a base uses the hit chances of [GR-069](GR-069-surface-gunnery.md).
- PROVISIONAL: 300 damage points, 40 aircraft and 4 helicopter spots for every base, and the effects of damage.
- A land-attack missile flies straight to the base and always arrives. Terrain on the way and defenses of the base are not modelled.
- Bases are not repaired and have no air defences.
- One symbol stands for the whole base: runways and radar cannot be aimed at separately.

Code: `shared/sim/setup.cpp` (`chart_bases`), `shared/sim/damage.cpp` (`damage_base`). Tests: `tests/test_air_operations.cpp`.
