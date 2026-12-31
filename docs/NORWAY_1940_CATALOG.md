# Norwegian Campaign 1940 — surface catalogue and scenario

This is an original campaign-composite scenario, not a recreation of one historical engagement. A nominal date and original game deployment combine participants from different periods of April–June, including vessels which were not simultaneously operational. The two supply auxiliaries are fictional. The goal is a playable surface action and better historical equipment fidelity than the initial later-fit proxies.

## Source and calculation method

Follow [SOURCES.md](../SOURCES.md), [DATABASE_FORMULAS.md](DATABASE_FORMULAS.md), [class profile policy](../database/ships/CLASS_PROFILE_POLICY.md) and `tools/harpoon_estimates.py`. No proprietary scenario or annex ratings are reproduced. All new records use Harpoon-MP IDs, not guessed CMO identifiers. The script's `expected()` supplies every new fact-backed rating. The ship damage equation uses metric standard displacement; the game generation function gives early-war combat system generation 1. Gunnery standard 4, representative armor and arcs, and torpedo protection (10% of DP for older capital ships, 19% for Scharnhorst, rounded to nearest 5) are provisional conventions consistent with existing profiles. Gun rounds per minute use sourced rates or a representative midpoint, and range uses the mount's assumed elevation where available. Gun damages are game abstractions, not physical damage estimates. Surface fire only as in current catalogue.

## New ship profiles

| ID | Profile | Standard t | Calculated DP | Source |
|---|---|---:|---:|---|
| 999000500 | Renown [1940] | 31242 | 846 | [specifications](https://en.wikipedia.org/wiki/HMS_Renown_(1916)) |
| 999000501 | Suffolk [1940] | 9906 | 393 | [specifications](https://en.wikipedia.org/wiki/HMS_Suffolk_(55)) |
| 999000502 | Southampton / Sheffield [1940] | 9246 | 376 | [specifications](https://en.wikipedia.org/wiki/HMS_Sheffield_(C24)) |
| 999000503 | Tribal [1940] | 1884 | 130 | [specifications](https://en.wikipedia.org/wiki/Tribal-class_destroyer_(1936)) |
| 999000504 | Scharnhorst / Gneisenau [1940] | 32615 | 871 | [specifications](https://www.navypedia.org/ships/germany/ger_bb_scharnhorst.htm) |
| 999000505 | Admiral Hipper [1940] | 14050 | 496 | [specifications](https://navypedia.org/ships/germany/ger_cr_hipper.htm) |
| 999000506 | Warspite [1940] | 31818 | 856 | [specifications](https://en.wikipedia.org/wiki/HMS_Warspite_(03)) |
| 999000507 | G / H class [1940] | 1365 | 105 | [specifications](https://en.wikipedia.org/wiki/G_and_H-class_destroyer) |
| 999000508 | Type 1934 [1940] | 2259 | 147 | [specifications](https://en.wikipedia.org/wiki/Type_1934_destroyers) |
| 999000509 | Type 1934A [1940] | 2256 | 147 | [specifications](https://naval-encyclopedia.com/ww2/germany/1934a-type-destroyers.php) |
| 999000510 | Type 1936 [1940] | 2450 | 155 | [specifications](https://en.wikipedia.org/wiki/Type_1936_destroyers) |
| 999000518 | Königsberg [1940] | 6000 | 281 | [specifications](https://www.navypedia.org/ships/germany/ger_cr_konigsberg.htm) |

Renown standard displacement: [Naval Historical Society of Australia](https://navyhistory.au/hms-renown-battle-cruiser-1916-1948/2/). Early German radar fit: [NavWeaps](https://navweaps.com/Weapons/WNGER_Radar.php); early Seetakt-range basis: [Seetakt](https://en.wikipedia.org/wiki/Seetakt). Each record notes what is sourced, estimated or unavailable.

## New equipment

| ID | Profile | Source |
|---|---|---|
| 999000511 | 4.5-inch/45 Mk I and III (twin) | [data](https://www.navweaps.com/Weapons/WNBR_45-45_mk1.php) |
| 999000512 | 4.7-inch/45 Mk IX (single) | [data](https://www.navweaps.com/Weapons/WNBR_47-45_mk9.php) |
| 999000513 | 12.7 cm/45 SK C/34 (single) | [data](https://www.navweaps.com/Weapons/WNGER_5-45_skc34.php) |
| 999000514 | 6-inch/45 BL Mk XII (single) | [data](https://www.navweaps.com/Weapons/WNBR_6-45_mk12.php) |
| 999000515 | 15 cm/60 SK C/25 (triple) | [data](https://www.navweaps.com/Weapons/WNGER_59-60_skc25.php) |
| 999000516 | 8.8 cm/76 SK C/32 (twin) | [data](https://www.navweaps.com/Weapons/WNGER_88mm-76_skc32.php) |
| 999000517 | 15 cm/55 SK C/28 (single) | [data](https://www.navweaps.com/Weapons/WNGER_59-55_skc28.php) |
| 999000520 | FuMO 22 [Seetakt, 1939] | [data](https://navweaps.com/Weapons/WNGER_Radar.php) |

## Scenario units

| Side | Unit | Catalog profile ID |
|---|---|---:|
| BLUE | HMS Renown | 999000500 |
| BLUE | HMS Suffolk | 999000501 |
| BLUE | HMS Sheffield | 999000502 |
| BLUE | HMS Southampton | 999000502 |
| BLUE | HMS Cossack | 999000503 |
| BLUE | HMS Bedouin | 999000503 |
| BLUE | HMS Punjabi | 999000503 |
| BLUE | HMS Zulu | 999000503 |
| BLUE | Naval Supply Auxiliary A | 999000276 |
| BLUE | Naval Supply Auxiliary B | 999000276 |
| BLUE | HMS Warspite | 999000506 |
| BLUE | HMS Havock | 999000507 |
| BLUE | HMS Hero | 999000507 |
| BLUE | HMS Hotspur | 999000507 |
| RED | Scharnhorst | 999000504 |
| RED | Gneisenau | 999000504 |
| RED | Admiral Hipper | 999000505 |
| RED | Z2 Georg Thiele | 999000508 |
| RED | Z5 Paul Jacobi | 999000509 |
| RED | Z6 Theodor Riedel | 999000509 |
| RED | Z17 Diether von Roeder | 999000510 |
| RED | Z20 Karl Galster | 999000510 |
| RED | Köln | 999000518 |
| RED | Königsberg | 999000518 |

Historical roster context: [Naval-History.net, Norwegian Campaign](https://www.naval-history.net/xDKWW2-4004-13APR01.htm). The scenario combines different phases of the campaign, not historical positions, timing, readiness, or an exact engagement.

## Validation

- 20 new catalogue records and the scenario passed the repository's JSON schemas.
- Repository formula checker ran against the new public-fact rows: 43 values checked, zero different.
- Registry ID uniqueness, ship loadout and mount references, scenario unit IDs, objective references and new-unit speed settings checked.
- The full C++ build, in-game start, whole-catalogue check and gameplay balance are **not** tested locally (no full checked-out repository/build environment here). CI must run on PR #264. No engine code changed.

## Remaining catalogue and scenario work

- Repulse (different secondary guns), Valiant (different rebuilt fit), Rodney/Resolution, Arethusa and other cruisers; Lützow and other German cruisers. Research their exact period fit including documented weapon/mount variations before creating records.
- Carriers Glorious, Furious and Ark Royal, period air groups/loads, and Norwegian air and coastal assets. Eidsvold/Norge armor and hull figures are available but the [NavWeaps 21 cm Pattern C page](https://navweaps.com/Weapons/WNNOR_83-44_EOC.php) explicitly lacks ballistic facts; do not fabricate required gun formula inputs. Find another credible source. No Norwegian combat units asserted in this tranche.
- German and British submarines, period ASDIC and sonar, mines and depth charges (unrated in these records pending support/source data), aircraft-directed gunfire, and full campaign logistics. Some individual scout aircraft are represented by existing catalogue records; there are no carrier air groups. British air-warning radar and small-caliber AA are omitted. Supply auxiliaries remain generic profiles with radar off; turn-on would be anachronistic. Some exact weapons magazine, armor and fit values remain illustrative estimates; the records explicitly flag this.
- The new surface data is useful for a playable campaign-inspired encounter but does not constitute every combatant/ship class or actual April–June 1940 order of battle. Rebalance through playtesting.
