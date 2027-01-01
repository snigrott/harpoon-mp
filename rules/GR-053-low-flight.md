# GR-053 — Low flight, high ground and hovering

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 3.3, 4.3, 4.5.2 and 4.5.3; keeping clear of the ground by itself as in *Command: Modern
Operations*; heights from NOAA ETOPO 2022 ([SOURCES.md](../SOURCES.md))

Aircraft know how high the land is. They climb over it by themselves; nobody has to steer them round a
mountain. Flying very low is possible, and dangerous.

## High ground

- An ordered height counts from sea level. Where the ground here or ahead needs more, the aircraft climbs
  in time, stays 120 m above it, and comes down to its ordered height afterwards. The crew says so once.
- It looks up to five minutes ahead, on its course and on the course it is turning to.
- Ground higher than the aircraft can fly is reported. If it flies on, it crashes there.
- Within 10 nm of the base it lands at or has just left, or 3 nm of such a ship, this rule does not apply.
- Aircraft that a scenario places inside a mountain start above it.

## Very low

| | Over the sea | Between the hills |
|---|---|---|
| When | 30 m or lower | Ordered to 100 m or lower over land; the height then counts from the ground |
| Needs | — | Visibility of 50%, or 10% with night vision. Else it stays above the hills |
| Speed | Below that of sound | Below that of sound |
| Turning | As usual | Aeroplanes: maneuver rating 0.5 at most |
| May fire | Torpedoes, guns, weapons with `rail_launched` | The same |

Aeroplanes risk a crash. Helicopters do not. For each three minutes:

| Speed, kt | up to 150 | 250 | 350 | 450 | 550 | more |
|---|---|---|---|---|---|---|
| Risk | 0 | 1% | 2% | 3% | 5% | 8% |

Above 150 kt add 1% for every three minutes already flown so low, up to 5%; 2% after turning more than 30°;
2% when shot at. The game throws every 30 seconds with a sixth of the risk, so that it comes to the same.
Unit Status shows the risk and the height of the ground.

## Hovering

- Helicopters hover up to 2,000 m. Higher up they keep at least 40% of cruise speed.
- At 5 kt or less and 30 m or lower, a helicopter can also be shot at like a surface target, with guns and
  missiles that are made for ships. The firing side must know that it stands still. Torpedoes cannot be used.
- Ships can run into it as into a small craft ([GR-035](GR-035-submarine-limits-and-collisions.md)). The helicopter is lost.

## Data

`maps/height/world_land_heights.bin` has the mean height of every square minute of arc, in 22 bands; the upper edge of
a band counts. The coastline decides whether an aircraft is over land. Without the file everything is sea.

`rail_launched` in a weapon record means that it leaves along a rail or out of a tube. AIM-9M, AA-8, AA-11 and APKWS have it.

## Limitations

- Heights are means: single peaks and masts are higher. The margin of 120 m is there for that.
- Missiles do not follow the ground. Hills do hide what is behind them: [GR-120](GR-120-land-that-blocks-radar.md).
- PROVISIONAL: the margins, how far ahead the crew looks, 5 kt for hovering and 40% of cruise speed.
- No aircraft in the catalogue has terrain-following radar, which would take the risk away.

Code: `shared/game_low_flight.hpp`, `shared/game_land_height.hpp`, `shared/sim/flight.cpp`.
Tests: `tests/test_air_operations.cpp`.
