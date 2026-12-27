# GR-071 — Eras, and ships of the Second World War

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Extends:** GR-032, GR-061, GR-069

## Year and era

Ship and aircraft records have two fields to find them by:

- `year`: the year whose equipment the record shows. When the class entered service stays in `year_commissioned` and `in_service_year`.
- `era`: `WWI` (to 1918), `Interwar` (to 1938), `WWII` (to 1945), `Cold War` (to 1991) or `Modern`. Without it, the year decides. A record with neither, such as the generic merchants, is shown with every era.

The database editor and the scenario editor's **Add Unit** window can show one era. Neither field changes how a ship fights.

The Slava, Krivak I and Victor III come from CMO records of 1992, but have the equipment of the last Soviet years. They are listed under 1991 and the Cold War.

## The ships

| Country | Records |
|---|---|
| United States | North Carolina 1942, South Dakota 1942, Iowa 1943 |
| United Kingdom | King George V 1941, Hood 1941 |
| Germany | Bismarck 1941, Tirpitz 1942, Scharnhorst 1943, Prinz Eugen 1941 |
| Japan | Yamato 1942, Nagato 1941, Kongo 1942, Takao 1942 |
| France | Richelieu 1940, Dunkerque 1939 |
| Italy | Littorio 1940, Conte di Cavour 1940 |

They follow the same rules and formulas as later ships:

- **Facts** (displacement, armor, speed, guns, ammunition) are from Wikipedia and NavWeaps, linked in each record.
- **Damage points** come from standard displacement ([GR-032](GR-032-estimates.md)), except the Iowa's, which are published.
- **Guns** are rated from shell weight, muzzle velocity, rate of fire and range ([GR-069](GR-069-surface-gunnery.md)). A turret with a different number of barrels is a weapon of its own.
- **Armor:** the main belt, and the armored decks added together. Where the source gives a span, its middle is used.

## Radar

A gun radar aims the guns only if its bearing was good enough for that.

| Radar | In the game | Why |
|---|---|---|
| Mark 3, 4 and 8 (US) | Aim the guns, also in the dark | Bearing to 2–4 mils |
| Type 284 (UK, 1941) | Finds ships; guns are aimed by eye | No lobe switching before the 284M |
| FuMO 23 / 27 Seetakt (Germany) | Finds ships; guns are aimed by eye | "Not enough to directly lay the guns" |
| None (Japan, France, Italy at these dates) | Guns are aimed by eye | |

## Scenarios

- `denmark_strait_1941`: Hood and Prince of Wales against Bismarck and Prinz Eugen, by day. The range and bearing at the start are historical.
- `guadalcanal_1942`: Washington and South Dakota against Kirishima, Atago and Takao, by night. The place, hour and moon are historical; the positions are approximate. Destroyers and light cruisers are left out.

## Provisional values and limits

- PROVISIONAL: gunnery standard 4 for all; torpedo protection at 19% of the damage points for ships designed in the 1930s and 10% for older ones, after the Iowa and the Nimitz; firing arcs, from the layout of each ship; noise.
- Not modelled: unguided torpedoes, fire at aircraft by guns of this period, searchlights, starshells, aircraft on catapults. The ship records name the weapons that are left out.
- Air-search radars are left out until there are aircraft of the period.
- The Scharnhorst's four single 15 cm guns count as two twin turrets.
- **For the doctrine work:** computer captains keep their distance and turn often, so that a battle between two of them may end undecided.

Code: `shared/game_era.hpp`. Tests: `tests/test_database_catalog.cpp`, `tests/test_database_editor.cpp`, `tests/test_gunnery.cpp`.
