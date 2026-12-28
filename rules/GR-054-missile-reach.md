# GR-054 — How far missiles reach against aircraft

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Sources:** *Harpoon V* 4.10.2 and 9.5.2, and its range check for surface-to-air missiles

The listed range is for a target that flies across. This record applies to every missile fired at an aircraft or at
another missile. Before, all of them could be fired from the listed range and no farther, whichever way the target flew.

## How far it flies

Missiles from ships and bases fly their listed range. For missiles from aircraft:

| Launch | Range |
|---|---|
| At 2,000 m or lower | × 0.5 |
| Slower than 330 kt | × 0.5 |
| Faster than 860 kt and above 7,500 m | × 1.5 |

The factors are multiplied. The missile's run is really that long, so it falls into the sea after it. The weapon's range
ring shows it.

## From how far it may be fired

| Target | Fired by an aircraft | Fired by a ship or base |
|---|---|---|
| Comes within 45° (aircraft) or 20° (ship) of the firing unit | Up to × 1.5; × 2 from 2,001 kt | The same |
| Flies away, within 45° | × 0.5 | × 1 |
| Anything else, or its motion is not known | × 1 | × 1 |

- The speed is that of both together for an aircraft, and that of the target alone for a ship. Up to 500 kt nothing is added.
- The extra distance is there because the target comes closer while the missile flies. The missile is therefore fired
  only from where it meets the target before its run ends, on the target's present course and speed. The factors are the
  most that is allowed.
- A target that turns away in time escapes: the missile runs out.
- Course and speed are what the firing side has measured, never the truth.
- Fire-control radar, height-finding radar and firing arcs limit the shot as before.

Automatic fire takes the doctrine's percentage of this distance. The Engage window shows it for the selected target.

## Fired at a ship

A ship lights up the target for a semi-active missile until it hits, and it must see the target to do so. Such missiles
therefore reach ships from no farther than 25 nm, although they reach aircraft from much farther (December 28, 2026). A missile
with its own radar keeps its full range.

- A record gives this as `surface_range_nm`. Without it, `max_range_nm` counts for every target.
- The weapon list shows both: `90.0 / 25.0 nm`. The Engage window uses the one for the selected target.
- The factors above do not apply to it.
- Until then the SM-2MR had 25 nm against aircraft too, and the SM-2ER 40 nm against ships.

## Limitations

- The rulebook also halves the range of missiles on a direct path at ships and land targets when launched low. No weapon
  record says which path it flies, and the only such weapon here, APKWS, is listed with its range from a helicopter. It is unchanged.
- The steps at 330 kt, 860 kt, 2,000 m and 7,500 m are the rulebook's and are not smoothed.
- Dogfights are not modelled.

Code: `shared/game_missile_reach.hpp`. Tests: `tests/test_air_operations.cpp`.
