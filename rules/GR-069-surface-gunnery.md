# GR-069 — Surface gunnery

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 6.2.2, 6.2.3, 7.3, 8.3.1–8.3.3, 11.4 and 14.1.6; see [SOURCES.md](../SOURCES.md)

## Firing

- Every mount that bears fires one salvo. Each kind of gun has its own reloading time and picks its own target, so main and secondary batteries fire together.
- Guns under 57 mm are kept for aircraft and missiles while a larger gun can fire at the ship.
- **The gun button** fires every gun that is loaded and can reach. A gun chosen from the weapon list fires alone.
- The rulebook throws once for three minutes of fire. Here every salvo is thrown for and does its share of that damage, which gives the same average.

## Aiming

The first of these that works is used:

| Aim | Needs | Hit chance |
|---|---|---|
| Radar | A gun director that transmits and covers the target | – |
| Optical or electro-optical | Such a director, and the target in sight | Optical: worse in poor visibility |
| Local control | The gun's own sights, and the target in sight | 3 steps worse, and as optical |
| Dead reckoning | The target seen by these guns in the last three minutes | 4 steps worse |

Aiming by eye does not warn the target. How far a ship can see depends on size, light and weather ([GR-021](GR-021-visual-detection.md)). Two battleships see each other at about 20 nm in clear weather and 12 nm at 60% visibility.

## Hitting

The base chance depends on the range band and the gunnery standard of the ship. Each step then adds or takes 5% at short and medium range, 3% beyond. The limit is 90%.

Steps count: barrels firing; target speed, size, aspect and evasive steering; own evasive steering; sea state for the size of ship; visibility; a burning target at night; land behind the target; not being fired on; and point-blank range, which also doubles the damage.

- **Several ships on one target:** when aiming by eye at long or extreme range, each other ship firing shells of a similar size costs a step.
- **Friends in the way:** guns do not fire past a friendly ship within 5° of the line of fire that is at their short or medium range.
- **Misses** may strike any other ship within 5° and 10% of the range, friend, enemy or neutral, as if one band farther away.
- **Bases** use the same chances, as a target of the largest size that stands still.

## Shells

Guns with an armor-piercing shell load whichever is expected to do more once the class of the target is known. For an unknown ship, guns of 150 mm and more load armor-piercing. What does not get through armor does half its damage ([GR-061](GR-061-armor-and-flight-decks.md)).

## Data

| Field | Meaning |
|---|---|
| Ship `gunnery_standard` | 4 for a first-generation combat system, 5 for the second and third, 6 for later ones |
| Weapon `barrels`, `rounds_per_salvo` | Of one mount |
| Weapon `fire_control.local_control` | It has sights of its own |
| Weapon `armor_piercing` | Type, damage and penetration in each band |
| Sensor `optical_director` | `optical` or `electro_optical` |

Guns of any period are rated from public facts:

`python3 tools/harpoon_estimates.py gun --caliber-mm 406 --he-kg 862 --max-yd 41604 --rounds-per-minute 2 --ap-kg 1225 --ap-mps 762`

| Rating | Formula |
|---|---|
| Range bands | 20, 50, 80 and 100% of the range from 150 mm up; 30, 60, 80 and 100% below |
| Damage, high explosive | 2.6 × kg^0.40 × rounds per minute^0.26 |
| Damage, armor-piercing | 4.55 × kg^0.31 × rounds per minute^0.09 |
| Side penetration, cm | 3.78 × (√kg × m/s ÷ calibre in m^0.75 ÷ 10,000)^1.84; 0.55 of it for semi-armor-piercing, 0.33 for common |

Of the published guns used for the fit, armor-piercing damage is within 11%, high-explosive damage mostly within 16% (one 3-inch gun 44% high), and penetration within 12% except the 6-inch/47, 26% high.

The Iowa's 16-inch guns now reach 20.5 nm instead of 12, and her 5-inch guns 9 nm instead of 5.

## Provisional values and limits

- PROVISIONAL: the gunnery standards, from the year of each ship's equipment, and which guns have local control.
- Optical directors are not lost when the radars are.
- One director can serve every gun of its kind; the number of targets it can follow is not checked.
- Ammunition is not divided between kinds of shell.
- Not modelled: the sun behind a target, firing at muzzle flashes, sharp turns of ships without stabilised guns, starshells and searchlights, spotting by aircraft or observers, and naval gunfire support ranges.
- Fire at aircraft by order keeps its older hit chance.
- **For the doctrine work:** computer captains do not close to gun range on purpose, do not avoid firing near neutrals, and may give away a silent ship by firing by eye.

Code: `shared/game_gunnery.hpp`, `shared/sim_gunnery.inc`. Tests: `tests/test_gunnery.cpp`.
