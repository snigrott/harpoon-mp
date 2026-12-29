# GR-088 — Heavy seas, friends in the way and land near the target

**Date:** 2026-12-29
**Status:** Implemented; live acceptance pending
**Source:** Harpoon V 7.3, 7.4.4 and 7.6. Which launchers turn is estimated.

## Heavy seas

| On deck | Cannot fire from sea state |
|---|---|
| Launchers that turn or are raised, and launchers of anti-submarine rockets | 7 |
| The same on small craft (size F and G) | 5 |
| Fixed and vertical launchers | 9 |

- Guns keep their own rule ([GR-069](GR-069-surface-gunnery.md)). It now also stops close defense guns ([GR-058](GR-058-point-defense.md)).
- Torpedo tubes, aircraft and land bases are not affected.
- **Which launchers turn** is worked out from their arc ([GR-036](GR-036-firing-arcs.md)): a vertical launcher (`ALL`) does not. One that has the bow or stern to itself (`F`, `A`, `F/A`) does. Of the others, those for ships are fixed boxes, those for aircraft and submarines turn.

## Friends beside a low target

No surface-to-air missile is fired at a target at 30 m or lower while a friendly ship within the missile's range lies within 5° of its bearing. The missile could take the ship instead. This holds also for automatic defense, so escorts should not stand in line with the ships they protect.

## Land near the target

- An active radar seeker of generation 1 to 3 cannot tell a ship from the land behind it. If it finds its target with land within 5 nm of that ship, inside its view of 45° to each side and its range, it goes for the land and is lost. The side is told.
- A seeker without a known generation counts as generation 3. Generation 4 is not affected.
- **A ship close to a coast is therefore safe from most older missiles.** One that comes from the land side has the land behind it and finds the ship.
- Automatic fire holds such missiles back. A player's order is carried out, with a warning. Both go by where the side believes the target to be. A shot along waypoints or down a bearing gives no warning.
- It needs the server's coastline. Without one there is no land.

## Where it is

| What | Where |
|---|---|
| Values | `config/weapons.json`; the player's changes in `player/weapons.json` |
| Reading them, and which launchers turn | `shared/weapon_settings.hpp` |
| `sea_stops`, `friendly_beside`, `land_draws` | `shared/sim/launch.cpp` |

## Limits

- The computer does not steer for a better angle, nor seek shelter near a coast.
- Islands smaller than the coastline shows do not count.
- Semi-active and infrared missiles are not drawn to land.

Test: `tests/test_weapon_limits.cpp`.
