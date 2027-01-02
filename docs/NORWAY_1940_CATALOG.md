# Norwegian Campaign 1940 — surface catalogue and scenario

This is an original campaign-composite scenario, not a recreation of one historical engagement. A nominal date and original game deployment combine participants from different periods of April–June, including vessels which were not simultaneously operational. The two supply auxiliaries are fictional. The goal is a playable surface action and better historical equipment fidelity than the initial later-fit proxies.

## Source and calculation method

Follow [SOURCES.md](../SOURCES.md), [DATABASE_FORMULAS.md](DATABASE_FORMULAS.md), [class profile policy](../database/ships/CLASS_PROFILE_POLICY.md) and `tools/harpoon_estimates.py`. No proprietary scenario or annex ratings are reproduced. All new records use Harpoon-MP IDs, not guessed CMO identifiers. The script's `expected()` supplies every new fact-backed rating. The ship damage equation uses metric standard displacement; the game generation function gives early-war combat system generation 1. Gunnery standard 4, representative armor and arcs, and torpedo protection (10% of DP for older capital ships, 19% for Scharnhorst, rounded to nearest 5) are provisional conventions consistent with existing profiles. Gun rounds per minute use sourced rates or a representative midpoint, and range uses the mount's assumed elevation where available. Gun damages are game abstractions, not physical damage estimates. Surface fire only as in current catalogue.

## New ship profiles

| ID | Profile | Standard t | Calculated DP | Source |
|---|---|---:|---:|---|
| 999000500 | Renown [1940] | 31242 | 719 | [specifications](https://en.wikipedia.org/wiki/HMS_Renown_(1916)) |
| 999000501 | Suffolk [1940] | 9906 | 334 | [specifications](https://en.wikipedia.org/wiki/HMS_Suffolk_(55)) |
| 999000502 | Southampton / Sheffield [1940] | 9246 | 376 | [specifications](https://en.wikipedia.org/wiki/HMS_Sheffield_(C24)) |
| 999000503 | Tribal [1940] | 1884 | 130 | [specifications](https://en.wikipedia.org/wiki/Tribal-class_destroyer_(1936)) |
| 999000504 | Scharnhorst / Gneisenau [1940] | 32615 | 871 | [specifications](https://www.navypedia.org/ships/germany/ger_bb_scharnhorst.htm) |
| 999000505 | Admiral Hipper [1940] | 14050 | 496 | [specifications](https://navypedia.org/ships/germany/ger_cr_hipper.htm) |
| 999000506 | Warspite [1940] | 31818 | 728 | [specifications](https://en.wikipedia.org/wiki/HMS_Warspite_(03)) |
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

- Other German and Allied cruiser/destroyer variants; further research for period fit, including Lützow AA chronology and Repulse secondary fit.
- Norwegian air and coastal assets; follow-up aviation work below. Eidsvold/Norge armor and hull figures are available but the [NavWeaps 21 cm Pattern C page](https://navweaps.com/Weapons/WNNOR_83-44_EOC.php) explicitly lacks ballistic facts; do not fabricate required gun formula inputs. Find another credible source. No Norwegian combat units asserted in this tranche.
- German and British submarines, period ASDIC and sonar, mines and depth charges (unrated in these records pending support/source data), aircraft-directed gunfire, and full campaign logistics. Some individual scout aircraft are represented by existing catalogue records; there are no carrier air groups. British air-warning radar and small-caliber AA are omitted. Supply auxiliaries remain generic profiles with radar off; turn-on would be anachronistic. Some exact weapons magazine, armor and fit values remain illustrative estimates; the records explicitly flag this.
- The new surface data is useful for a playable campaign-inspired encounter but does not constitute every combatant/ship class or actual April–June 1940 order of battle. Rebalance through playtesting.

## Second surface expansion

Seven new ship profiles and eight mount variants from public ship specifications and NavWeaps. Values use the same formula checker, not published game ratings. Valiant standard tonnage is estimated from full load; Resolution dimensions and deep load are as-built proxies; Lützow early AA fit is provisional. Four new units join the scenario (Repulse, Galatea, Aurora and Lützow), bringing it to 28 units. Valiant, Rodney and Resolution remain selectable from the database rather than automatically reinforcing BLUE. No claim of balance testing.

| ID | Profile | Standard t | DP | Source |
|---|---|---:|---:|---|
| 999000529 | Repulse [1940] | 32200 | 734 | [specification](https://en.wikipedia.org/wiki/HMS_Repulse_(1916)) |
| 999000530 | Valiant [1940] | 31036 | 716 | [specification](https://www.historyofwar.org/articles/weapons_HMS_Valiant.html) |
| 999000531 | Rodney [1940] | 33730 | 757 | [specification](https://navypedia.org/ships/uk/brit_bb1_nelson.htm) |
| 999000532 | Resolution [1940] | 29150 | 687 | [specification](https://en.wikipedia.org/wiki/HMS_Resolution_(09)) |
| 999000533 | Arethusa / Galatea [1940] | 5220 | 257 | [specification](https://www.navypedia.org/ships/uk/brit_cr_arethusa.htm) |
| 999000534 | Aurora / Penelope [1940] | 5270 | 258 | [specification](https://www.navypedia.org/ships/uk/brit_cr_arethusa.htm) |
| 999000535 | Lützow (ex-Deutschland) [1940] | 10600 | 411 | [specification](https://www.navypedia.org/ships/germany/ger_cr_deutschland.htm) |

| ID | Mount | Source |
|---|---|---|
| 999000521 | 4-inch/45 BL Mk IX (triple) | [technical data](https://www.navweaps.com/Weapons/WNBR_4-45_mk9.php) |
| 999000522 | 4-inch/45 QF Mk V (single) | [technical data](https://www.navweaps.com/Weapons/WNBR_4-45_mk5.php) |
| 999000523 | 16-inch/45 BL Mk I (triple) | [technical data](https://www.navweaps.com/Weapons/WNBR_16-45_mk1.php) |
| 999000524 | 6-inch/50 BL Mk XXII (twin) | [technical data](https://www.navweaps.com/Weapons/WNBR_6-50_mk22.php) |
| 999000525 | 4.7-inch/40 QF Mk VIII (single) | [technical data](https://www.navweaps.com/Weapons/WNBR_47-40_mk8.php) |
| 999000526 | 6-inch/50 BL Mk XXIII (twin) | [technical data](https://www.navweaps.com/Weapons/WNBR_6-50_mk23.php) |
| 999000527 | 28 cm/52 SK C/28 (triple) | [technical data](https://www.navweaps.com/Weapons/WNGER_11-52_skc28.php) |
| 999000528 | 8.8 cm/78 SK C/31 (twin) | [technical data](https://www.navweaps.com/Weapons/WNGER_88mm-78_skc31.php) |

## Naval aviation expansion

Three carrier hulls and five aircraft profiles, including early Walrus, plus the Mark XII aerial torpedo, are source-backed. The historical April groups of Ark Royal and Glorious and May group of Furious are recorded as catalogue capacity and aircraft entries. The scenario starts with Ark Royal and Glorious and ten representative aircraft (40 total units) rather than all aircraft of their historical groups. No land-based German aircraft added in this tranche.

| Carrier | Historical air group | Deck |
|---|---|---|
| Ark Royal | 5 Roc, 18 Skua, 21 Swordfish, 1 Walrus | 2 catapults, straight deck |
| Glorious | 18 Sea Gladiator, 11 Skua | 2 catapults, straight deck |
| Furious | 24 Swordfish | Straight deck, no confirmed catapult; not in scenario |

Carrier data: [Ark Royal](https://www.navypedia.org/ships/uk/brit_cv1_ark_royal.htm), [Glorious](https://www.navypedia.org/ships/uk/brit_cv1_courageous.htm), [Furious](https://navypedia.org/ships/uk/brit_bb1_furious.htm). Aircraft raw inputs: tools/data/norway_1940_aircraft_facts.json. Aircraft data are converted to game units and flight physics uses GR-100, with estimates explicitly flagged. GR-049 has no aircraft DP or maneuver-rating equation. Published ranges may be representative loaded or economical ranges rather than combat radii.

Game restrictions: ordinary deck-run launch not supported by GR-057; no invented catapult on Furious. Aircraft torpedo release uses the generic simulation, not a dedicated historical envelope; Skua uses documented 250 lb GP alternative, no dive-bombing logic or SAP bomb model added. Ship light AA remains unmodeled. The scenario is a counterfactual composite; play balance and flight operations need live validation.

## Land aviation and locations

The composite now has 56 units: 30 ships, 24 aircraft (10 carrier-based, 14 land-based) and two land bases. Surface deployment, objectives and routes were shifted 2.4° east as a fictional game-design adjustment; this is not a historical disposition. The map centre is 67.5° N, 11.5° E. Carriers have their own group, separate from the battle squadron. Aircraft and bases use the same existing scenario/air operations model.

| ID | Aircraft | Speed kt | Range nm | Source basis |
|---|---|---:|---:|---|
| 999000545 | Gladiator II [1940] | 220 | 386 | [Published specifications](https://erenow.org/ww/narrow-margin-battle-britain-rise-air-power-1930-1940/21.php) |
| 999000546 | Hurricane I [1940] | 276 | 382 | [Published specifications](https://www.canada.ca/en/air-force/services/aircraft/hawker-hurricane.html?wbdisable=true) |
| 999000547 | Bf 109 E-3 [1940] | 302 | 432 | [Published specifications](https://www.luftfahrtmuseum-hannover.de/index.php/en/museum/modell-of-the-month/model-of-the-month-april-2018-messerschmitt-bf-109) |
| 999000548 | Bf 110 C [1940] | 292 | 591 | [Published specifications](https://aeropedia.com.au/content/messerschmitt-bf-110/) |
| 999000549 | Ju 88 A-1 [1940] | 249 | 1350 | [Published specifications](https://erenow.org/ww/narrow-margin-battle-britain-rise-air-power-1930-1940/21.php) |
| 999000550 | He 111 H-3 [1940] | 222 | 1338 | [Published specifications](https://erenow.org/ww/narrow-margin-battle-britain-rise-air-power-1930-1940/21.php) |
| 999000551 | Ju 87 R-2 [1940] | 221 | 829 | [Published specifications](https://airpages.ru/eng/lw/ju87r.shtml) |

Historical basing: [RAF campaign narrative](https://www.raf.mod.uk/what-we-do/our-history/air-historical-branch/second-world-war-campaign-narratives/campaign-in-norway-april-june-1940/), [RAF Medical Services history](https://www.generalstaff.org/WW2/Hist_UK/RoyalAirForceMedicalServicesVol3.pdf), and [Luftwaffe May order of battle](https://www.generalstaff.org/NAF/Pt_I_1939-1940/940geal.pdf). Bardufoss fields Gladiator II and Hurricane I (two each); Værnes fields two each of Bf 109 E-3, Bf 110 C, Ju 88 A-1, He 111 H-3 and Ju 87 R-2. Not all were based at Værnes concurrently: Ju 88 A-1 and the exact fighter variants are representative forward detachments, not a claim about the actual May 30 roster. Range is reference range, not combat radius; short-range fighters may need to remain local or take limited sorties. No Norwegian national fighter formation, floatplane bases or further airfields are deployed yet.

| ID | Facility | Runway(s), m | Scenario |
|---|---|---|---|
| 999000552 | Bardufoss [1940] | 650 (provisional) | BLUE |
| 999000553 | Værnes [1940] | 1100 (provisional) | RED |
| 999000554 | Sola [1940] | 850, 920 (original 1937 lengths) | Selectable, not deployed |

Site reference locations, not surveyed 1940 runway endpoints; no modern radar or air defenses. DP, capacity, most flight-related ratings and unknown technical parameters explicitly estimated. The SC 50 load is a reduced game substitute for heavier bombs; no dive bombing, separate mixed forward gun batteries or dedicated torpedo-air-release behavior introduced. Swordfish's existing torpedo required explicit single-mount arc/tube data in the aircraft schema and weapon references; the torpedo wake test now counts the additional visible-wake record. No game engine code changed.

## Follow-up five-area catalogue pass

Added Norwegian Gladiator, Fokker C.V-D, DT-2 (catalogue only), He 115N; German He 115 B, Do 18, Fw 200 and Ar 196; RAF Hudson I, Sunderland I and Blenheim IV. All are date-specific game profiles, with uncertain physical and performance quantities marked provisional in the records and `tools/data/norway_1940_aircraft_facts.json`. Bodø, Fornebu, Kjevik and Skattøra are historical facility records; no later expansions. Seaplane facilities use a water-runway proxy. Scenario adds Bodø and Skattøra with two representative Norwegian He 115s; not an exact historical deployment. The remaining catalogue records are selectable without changing the starting roster.

Four early-war submarine profiles (Type VIIB, IXA, British S II and T I), early Mark VIII** torpedo, British Mark XVII contact mine, and SC 250, SC 500 and GP 500 lb bomb profiles use the existing engine schema and formula checker. The existing German EMC mine is reused; its entry was developed separately. Period depth-charge research is retained here, not misclassified as a free bomb or torpedo: [British Mk VII](https://www.navweaps.com/Weapons/WAMBR_ASW.php) was an early-war ship depth charge; [German Wasserbomben](https://navweaps.com/Weapons/WAMGER_ASW.php) were the corresponding family. [RAF armament history](https://www.raf.mod.uk/what-we-do/our-history/air-historical-branch/second-world-war-thematic-studies/armament-vol-i-bombs-and-bombing-equipment/) dates the airborne Mk VIII to November 1940, outside this campaign. Depth charges lack an appropriate playable weapon type and must await the ASW engine work. Submarine tube groups are aggregate, no deck guns or unverified sonar fits, and early aircraft armament is incomplete where evidence is missing. No shared engine code modified.


## N0 — geographically dispersed 96-hour scenario

The playable scenario now contains 76 units (44 BLUE, 32 RED), 49 distinct deployed profiles and 20 named missions. Neutral game date May 30 remains a nominal clock. April, May and June deployments are **combined for an original alternate-history game**, not a reconstruction of a real-world attack, a simultaneous order of battle or a simulated calendar of campaign events. Earlier losses and later operations coexist; game waypoints, exact coordinates, patrols and score rules are fictional. The player can choose independent local missions rather than starting one fleet battle.

| Theater | Game roles and broad historical basis |
|---|---|
| Northern Norwegian Sea / Vestfjord | Northern British covering forces, Warspite and escorts, German destroyers; northern air defense and Norwegian seaplanes. |
| Central Norwegian Sea | Separate cruiser patrols and two escorted supply formations; Værnes aviation. The April central campaign and maritime transport informed the design. |
| North Sea / Home Fleet waters | Reserve warships, carrier group, British maritime reconnaissance and submarine patrols. Rodney and Furious are game reserves, not claimed to be physically there on May 30. |
| Southern Norway / Skagerrak | German cruiser and heavy-unit patrols, southern air detachments at Sola, Fornebu and Kjevik; independent maritime reconnaissance. |

Sources for the **broad campaign context**, not exact game unit coordinates: [RAF Norway campaign narrative](https://www.raf.mod.uk/what-we-do/our-history/air-historical-branch/second-world-war-campaign-narratives/campaign-in-norway-april-june-1940/), [British Naval Staff campaign history, April phases](https://asp.bibliotekservice.no/kunde/nlm/pdf177.pdf), [May/June phases](https://asp.bibliotekservice.no/kunde/nlm/pdf179.pdf), [House of Lords, War Operations in Norway, May 1940](https://hansard.parliament.uk/lords/1940-05-02/debates/66334148-6229-41d9-9324-7de24ea5d8be/TheWarOperationsInnorway).

RED uses the shipped bold play style; BLUE uses normal with pressing engagement/15% withdrawal overrides in two surface cover missions. Supply units retain hold/passive rules; submarine radar remains passive. Two supply routes have independent objectives, plus carrier preservation. Furious is an independent non-flying reserve: no deck-launch capability is asserted until free-deck-run support exists. Maritime patrol aircraft start airborne as representative detachments, and endurance/recovery behavior over multiple days needs runtime playtesting. No new engine features are claimed; no true elapsed campaign phases, dynamic reinforcements, historical daily weather or land-force objectives exist in this file. Facility and base ownership, aircraft variants and counts are representative, not a precise historical roster.

Image coverage: see [Norway 1940 image audit](NORWAY_1940_IMAGE_AUDIT.md). Images show a platform/class/site or representative variant; do not use them to infer its 1940 fitting. Unknown photographer or uncertain exact identity is documented, not invented.

## N1 — Norwegian naval catalogue research started

Research candidates: Eidsvold/Norge coastal-defense class, Draug class and Sleipner class (Sleipner vs Æger configuration differences), Olav Tryggvason, and period Norwegian minesweepers and submarines. The 1943 [USNI survey](https://www.usni.org/magazines/proceedings/1943/june/norwegian-navy-action), [Naval Balance 1940, Norway tables](https://www.sas.cglnm.com.ar/public/PAC/166/NavalBalance1940.pdf#page=131), and [Norwegian order of battle overview](https://www.thesecondworldwar.org/western-front-1939-1940/the-norwegian-campaign/norwegian-order-of-battle) give a starting reference set. Sources disagree on displacement basis and some fit differences; cross-check original ship particulars and weapon-specific records before formula conversion. In particular, 1940-specific armament, magazine allowance, mounts/arcs, sensors and damage-point inputs must be reconciled; do not silently substitute another nation's gun/torpedo or turn unknowns into asserted measured data. No new catalogue IDs or partial records allocated in N0. Next: source and calculate complete N1 ship and linked equipment entries, obtain credited images, validate cross-references, then proceed N2 (sensors) and N3 (logistics). ASW/aviation engine tickets remain separate from database changes.


### N1 first data batch — January 1, 2027

Added five schema-valid source-backed hull profiles and three linked gun profiles. The game makes its own estimated ratings from GR-032/069, using the inputs recorded in `tools/data/public_facts.json`; the 100 mm range is a fictional game-balance assumption because the historical source explicitly reports it as unknown. No new engine feature or historical weapon identity is asserted. The Norwegian gun director is a generic visual game proxy. Historic torpedo, mine, depth-charge, light-AA and sensor fits that cannot be rated yet are recorded under unrated mounts, not substituted from another country.

| ID | Platform | Source and caveat |
|---|---|---|
| 999000582 | Draug class | [Navypedia](https://www.navypedia.org/ships/norway/no_dd_draug.htm); hull-specific machinery/speed vary, full displacement DP proxy. |
| 999000583 | Sleipner class three-gun/Æger fit | [Class table](https://myownonpmirror.com/ships/norway/no_dd_sleipner.html); sources disagree on lead ship, so use representative Æger configuration. |
| 999000584 | Odin two-gun fit | [Navypedia](https://www.navypedia.org/ships/norway/no_dd_odin.htm); original two-gun fit only. |
| 999000585 | Frøya | [Ship particulars](https://en.wikipedia.org/wiki/HNoMS_Fr%C3%B8ya), [USNI survey](https://www.usni.org/magazines/proceedings/1943/june/norwegian-navy-action), [refit note](https://uboat.net/allies/merchants/ships/311.html); displacement bases treated as proxies. |
| 999000586 | Otra class | [Naval Encyclopedia](https://naval-encyclopedia.com/ww2/royal-norwegian-navy.php); surface role only, no simulated sweeping/minelaying. |

Three additional gun-only escort units are deployed in independent/previously dispersed sectors of the counterfactual 96-hour scenario: Draug, Æger and Frøya (79 total, 47 BLUE / 32 RED, 52 distinct deployed profiles). Odin and Otra remain catalogue-only. All five platform photos are credited, including the representative class photo for Odin. This is a first batch, **not yet complete N1**. Remaining source/fit work: Eidsvold/Norge and Tordenskjold, Olav Tryggvason, Trygg and historic A/B-class submarines; verified Norwegian torpedo and mine types and actual magazine allowances. N2/N3 follow N1. Where the available historical evidence does not identify the exact gun, projectile or torpedo, do not assert measured performance.
