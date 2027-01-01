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

Cruisers and destroyers, with the damage points at which a ship has lost 25%, 50% and 75%:

| Record | Standard displacement (t) | Damage points | 25% / 50% / 75% | Ships in the battles below, or known names |
|---|---|---|---|---|
| Atlanta [1942] | 6,826 | 307 | 77 / 154 / 231 | Atlanta, Juneau, San Diego |
| Helena [1942] | 10,160 | 400 | 100 / 200 / 300 | Helena |
| New Orleans [1942] | 10,110 | 399 | 100 / 200 / 300 | San Francisco |
| Portland [1942] | 9,957 | 395 | 99 / 198 / 297 | Portland |
| Fletcher [1942] | 2,083 | 138 | 35 / 69 / 104 | Fletcher, O'Bannon |
| Gleaves [1942] | 1,656 | 118 | 30 / 59 / 89 | Gwin, Monssen, Grayson |
| Benson [1942] | 1,646 | 119 | 30 / 60 / 90 | Laffey, Barton; Aaron Ward (a Gleaves with the same guns) |
| Sims [1942] | 1,595 | 116 | 29 / 58 / 87 | Walke, Anderson, Hughes, Morris, Mustin, Russell |
| Benham [1942] | 1,683 | 121 | 31 / 61 / 91 | Benham, Sterett |
| Gridley [1942] | 1,616 | 117 | 30 / 59 / 88 | Maury |
| Mahan [1942] | 1,524 | 113 | 29 / 57 / 85 | Cushing, Preston |
| Porter [1942] | 1,880 | 130 | 33 / 65 / 98 | Clark |
| Nagara [1942] | 5,659 | 230 | 58 / 115 / 173 | Nagara |
| Sendai [1942] | 5,278 | 220 | 55 / 110 / 165 | Sendai |
| Fubuki [1942] | 2,083 | 118 | 30 / 59 / 89 | Hatsuyuki, Shirayuki, Ayanami, Shikinami, Uranami |
| Akatsuki [1942] | 2,083 | 118 | 30 / 59 / 89 | Akatsuki, Ikazuchi, Inazuma |
| Hatsuharu [1942] | 1,530 | 113 | 29 / 57 / 85 | Yugure |
| Shiratsuyu [1942] | 1,712 | 122 | 31 / 61 / 92 | Shiratsuyu, Shigure, Harusame, Murasame, Samidare, Yudachi |
| Asashio [1942] | 2,408 | 153 | 39 / 77 / 115 | Asagumo |
| Kagero [1942] | 2,032 | 137 | 35 / 69 / 103 | Kagero, Oyashio, Amatsukaze, Yukikaze |
| Akizuki [1942] | 2,743 | 167 | 42 / 84 / 126 | Teruzuki |
| Norfolk [1941] | 10,084 | 398 | 100 / 199 / 299 | Norfolk, Dorsetshire |
| Suffolk [1941] | 9,906 | 334 | 84 / 167 / 251 | Suffolk |
| Sheffield [1941] | 9,246 | 376 | 94 / 188 / 282 | Sheffield |
| Tribal [1941] | 1,884 | 130 | 33 / 65 / 98 | Cossack, Maori, Mashona, Sikh, Tartar, Zulu |
| N class [1941] | 1,801 | 126 | 32 / 63 / 95 | Piorun |

They follow the same rules and formulas as later ships:

- **Facts** (displacement, armor, speed, guns, ammunition) are from Wikipedia and NavWeaps, linked in each record.
- **Damage points** come from standard displacement ([GR-032](GR-032-estimates.md)), except those of the Iowa, Fletcher and Gleaves, which are published. Ships laid down before 1925 have 15% less, and so do the Fubuki, Akatsuki and Takao for their aluminum superstructure ([GR-026](GR-026-damage.md)).
- **Guns** are rated from shell weight, muzzle velocity, rate of fire and range ([GR-069](GR-069-surface-gunnery.md)). A turret with a different number of barrels is a weapon of its own.
- **Armor:** the main belt, and the armored decks added together. Where the source gives a span, its middle is used. Destroyers have none.

## Radar

A gun radar aims the guns only if its bearing was good enough for that.

| Radar | In the game | Why |
|---|---|---|
| Mark 3, 4 and 8 (US) | Aim the guns, also in the dark | Bearing to 2–4 mils |
| Search radar only, or none (Mahan, Benham, Gridley, Porter, New Orleans, Portland) | Guns are aimed by eye | No gun radar in the sources used |
| Fixed aerial (Norfolk, 1941) | Left out | No range found; it saw only ahead |
| Type 284 (UK, 1941) | Finds ships; guns are aimed by eye | No lobe switching before the 284M |
| FuMO 23 / 27 Seetakt (Germany) | Finds ships; guns are aimed by eye | "Not enough to directly lay the guns" |
| None (Japan, France, Italy at these dates) | Guns are aimed by eye | |

## Scenarios

- `denmark_strait_1941`: Hood, Prince of Wales, Norfolk and Suffolk against Bismarck and Prinz Eugen, by day. The range and bearing of the Germans from Hood at the start are historical.
    - **Norfolk and Suffolk** start 15 miles east and north of Bismarck, the distance and directions that Tovey's despatch gives for the night. They have a mission to shadow from 15 miles, and the computer sails them until the player takes over.
    - **A Sunderland of 201 Squadron and a Hudson of 269 Squadron** were there; their positions are approximate. The floatplanes aboard are in [GR-076](GR-076-floatplanes.md).
    - **The six destroyers of the screen are left out:** Antelope and Anthony had left to refuel, and Electra, Echo, Icarus and Achates were searching to the north and did not fight.
- `guadalcanal_1942`: the night of 14 to 15 November 1942. Washington, South Dakota and four destroyers against Kirishima, Atago, Takao, two light cruisers and nine destroyers. Kagero and Oyashio, which came late, are left out.
- `guadalcanal_first_night_1942`: the night of 13 November 1942. Five American cruisers and eight destroyers against Hiei, Kirishima, Nagara and eleven destroyers, at short range.

In both night battles the place and hour are historical and the positions approximate.

**What the lower damage points changed** (GR-026): first 15% off ships laid down before 1925, then off the Fubuki, Akatsuki and
Takao for aluminum. The computer commanded both sides for an hour, starts moved by up to half a mile, the same starts each time.
Share of its damage points that each side lost:

| Battle | Games | Before | Old ships | Aluminum as well |
|---|---|---|---|---|
| Denmark Strait | 40 | Britain 22%, Germany 53%; Hood sunk in 10% | 23%, 53%; Hood in 25% | – |
| Guadalcanal, 13 November | 30 | US 90%, Japan 55% | 89%, 56% | 90%, 60% |
| Guadalcanal, 14–15 November | 30 | US 27%, Japan 89% | 18%, 91% | 19%, 95% |

Measured on January 1, 2027. The tables here before, and in pull requests #277 and #286, were wrong: nobody had joined those games,
so the computer did not take command and the ships only defended themselves.

## Provisional values and limits

- PROVISIONAL: gunnery standard 4 for all; torpedo protection at 19% of the damage points for ships designed in the 1930s and 10% for older ones, after the Iowa and the Nimitz; firing arcs, from the layout of each ship; noise.
- Unguided torpedoes are in [GR-072](GR-072-unguided-torpedoes.md).
- Not modelled: fire at aircraft by the rulebook for guns of this period (light guns use the general hit chance, and need a gun radar that transmits), searchlights, starshells. The ship records name the weapons that are left out.
- Light guns and air-search radar are so far only in the Iowa 1943 record: 40 mm and 20 mm guns, and SK. The other ships of the period still lack them.
- The Iowa has two records: `Iowa [1943]` (999000170) as built, and `BB 61 Iowa [1990 configuration]` (1169) after the refit of the 1980s, with missiles, Phalanx, fewer 5-inch guns and new radars.
- The Scharnhorst's four single 15 cm guns count as two twin turrets.
- **For the doctrine work:** no captain steers clear of a damaged ship ahead in the column, so ships of one side often collide ([GR-035](GR-035-submarine-limits-and-collisions.md)). How captains fight is in [GR-075](GR-075-captains-in-surface-battles.md).

Code: `shared/game_era.hpp`. Tests: `tests/test_database_catalog.cpp`, `tests/test_database_editor.cpp`, `tests/test_gunnery.cpp`.
