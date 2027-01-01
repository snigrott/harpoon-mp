# GR-021 — Visual detection

**Decision date:** December 25, 2026
**Status:** Implemented; live acceptance pending
**Extends:** GR-004, GR-016
**Basis:** Harpoon V sections 2.1 and 5.8

## Range

- **Size class** A to G follows displacement ([GR-024](GR-024-ship-size-classes.md)). Submarines count one class smaller. Without a displacement the radar size stands in, as it does for aircraft.
- **Clear-weather range** depends on both sizes for ships, and on the target for aircraft. A class A ship sees another at 40,000 yards (19.7 nm). Aircraft are seen at 4,000 or 8,000 yards.
- **Visibility** (2–100%) multiplies that range. The published tables are rounded products of the two, so the game calculates continuously. Masts have their own, flatter table.
- Visibility comes from the scenario, or from light, moon and rain by the Sighting Conditions table.
- **Clock:** with a `start_time_utc`, night falls when the sun is 6° below the horizon at the map centre, and the moon's phase sets night visibility. Whether the moon has risen is not considered.

## Changes to visibility

Each step is one row of the visibility table.

| Condition | Steps |
|---|---:|
| Ship at 5 knots or less | −1 |
| Aircraft at 500 m or lower looking at the surface | −2 |
| Ship at 20 knots or more, seen from a ship at night | +1 |
| Missile launch, or gun of 75 mm or more, at night | +3, to 70% at most |
| Smaller gun at night | +2, to 70% at most |

A flash helps for 30 seconds (provisional). Formations of three to eight aircraft are seen at twice the range, nine or more at three times.

## Chance

- One throw per platform and target decides each three minutes. The chance falls from 100% to 10% between about two-thirds of the range and the full range. A closing target is therefore seen when it reaches the distance the throw allows.
- A sighted target stays in sight until it leaves the range or conditions worsen.
- **Bonus of 20 points:** the side has held the target on any sensor within a minute, or the observer is an aircraft with the role `maritime_patrol`.
- **Penalties:** ships at 10 knots or less within 3 nm of a terrain screen with `land_clutter`: 10 points, or 20 for classes E to G, and 10 more at night. Small craft seen within 20° of bow or stern: 10 points.
- **Periscopes and masts:** 75% in a flat calm down to 5% at sea state 6, more with a wake at 5 knots or above. Add 20 points once a mast has been up for three minutes. None at sea state 7 or more. A submarine at periscope depth is assumed to have its periscope up.
- **Submarine hulls from the air:** at periscope depth a hull at 8 knots or more is seen like a surface craft. A slower one is two steps harder and needs daylight and 70% visibility.
- **Clouds** block sight from inside them. Through a layer, a gap opens for three minutes at a time, less often at shallow angles.

## Identification

The optional Visual Classification Table is used, as revised in 2026 (GR-025): once every three minutes, a throw modified by distance and visibility gives the ship's class. Only a ship whose hull is above the horizon can be identified. At night a class needs a low-light optic. Partial results (size or type) are not shown. Aircraft are named inside the distance where sighting is certain.

### From the air

An aircraft with a crew or a camera always identifies a surface ship in two cases. The table above still gives it a chance farther out.

- **In visual range:** inside the distance where sighting is certain, about two-thirds of the sighting range. By day, or at night with a low-light optic.
- **Alongside:** within 1 nm, even at night, unless the weather hides the ship altogether. Sighting is then certain too. The distance is an estimate.

| Conditions | Merchant or cruiser (class B) | Missile boat (class E) |
|---|---:|---:|
| Clear day, above 500 m | 16 nm | 10 nm |
| Clear day, 500 m or lower | 12.8 nm | 8 nm |
| 60% visibility, 500 m or lower | 6.4 nm | 4 nm |

Identifying a ship also shows whose it is, so a merchant becomes neutral and an enemy hostile ([GR-029](GR-029-doctrine.md)).

In normal play the rulebook identifies every ship as soon as it is seen (5.8.8). The game keeps the harder optional table for ships looking at ships.

## Not modelled

Squalls, stack smoke, fires, starshells, contrails, carrier deck lights, land targets and visual signals. Infrared sensors have rules of their own ([GR-109](GR-109-infrared-sensors.md)), and so have the cameras of ships ([GR-121](GR-121-scanners-and-cameras-of-ships.md)). No wake detector is catalogued.

Code, in `shared/sensors/`: `visual.hpp`, `visual.cpp`, `visual_rules.hpp`.
