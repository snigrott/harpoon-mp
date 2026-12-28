# Sources and credits

Harpoon MP is an independent project. It is not published or endorsed by the
Admiralty Trilogy Group. *Harpoon* is a registered trademark of Larry Bond and
Chris Carlson. *The Admiralty Trilogy* is a registered trademark of Larry Bond,
Chris Carlson, Ed Kettler and Michael Harris. Their documents remain their
copyright; free to download does not mean public domain.

## Admiralty Trilogy Group documents

| Document | Where | Terms | What we use |
|---|---|---|---|
| *Harpoon V Jumpstart*, 1 March 2026 | [Wargame Vault, free](https://www.wargamevault.com/product/320161/Harpoon-V-Jumpstart) | Repeated material must cite it | Data for four ships, the SH-60B and their equipment |
| *Harpoon V Jumpstart*, 1 June 2021 | Superseded edition of the above | Same | One radar the new edition omits: SPS-49(V)5 |
| *Admiralty Trilogy 2012 Standard Damage Point Summary*, 17 February 2015, by Larry Bond and Andy Doty | [Publisher, free PDF (June 2014 edition)](https://www.admiraltytrilogy.com/cic/GameSupport/DP_Summary_25_Jun_14.pdf) | None stated | Damage formula, modifiers and eleven ship entries, below |
| *Harpoon V Expanded Critical Hit Tables*, 1 March 2026 | [Publisher, free PDF](https://www.admiraltytrilogy.com/cic/Harpoon/H5_Expanded_Critical_Hit_Tables_20260301.pdf) | Reproduction must credit the Admiralty Trilogy Group | Critical hit tables and effects in [GR-027](rules/GR-027-critical-hits.md) |
| *Harpoon V* errata: [June 2021 printing](https://www.admiraltytrilogy.com/cic/Harpoon/H5_June2021printingErrata_frozen20231001.pdf), [December 2025 printing](https://www.admiraltytrilogy.com/cic/Harpoon/Hpn%20V%201%20Dec%202025%20Printing%20Errata%2028%20Jul%2026.pdf), 28 July 2026 | Publisher, free PDFs | None stated | Corrections in [GR-025](rules/GR-025-publisher-corrections.md) |
| [Russia's Navy errata](https://www.admiraltytrilogy.com/cic/Harpoon/H5_Russias_Navy_Errata_20260810.pdf), 10 August 2026 | Publisher, free PDF | None stated | AK-130 anti-air strength; Osa ratings |
| *Harpoon*, fifth edition, printing corrected to 26 October 2021, by Larry Bond and Chris Carlson | [Sold by the publisher](https://www.admiraltytrilogy.com/harpoon.php) | No reproduction without written permission | Basis of the rules in `rules/`. Buy it for the original text and tables |
| *America's Navy*, 2020 | [Sold by the publisher](https://www.admiraltytrilogy.com/harpoon.php) | No reproduction without written permission | Used to fit and check the formulas in [GR-032](rules/GR-032-estimates.md). Its figures are not repeated here |

The publisher's [support page](https://www.admiraltytrilogy.com/gamesupport.php)
lists corrections for each printing.

Only material the project uses is repeated here. Do not commit the PDFs, page
images or whole tables. A new record that takes figures from one of these
documents names it in `source` and `source_url` of its `harpoon_v` block.

## From the Jumpstart

*Harpoon V Jumpstart*, © Admiralty Trilogy Group, Larry Bond and Chris Carlson.
The figures are in the `harpoon_v` blocks and `published` radar ranges;
[HARPOON_V_DATA_SHEETS.md](docs/HARPOON_V_DATA_SHEETS.md) lists the records.
`scenarios/guardian.json` is adapted from its example scenario.

## From the Damage Point Summary

The Summary predates Harpoon V, but its formula gives exactly the damage points
in the 2026 Jumpstart. The game uses them ([GR-026](rules/GR-026-damage.md)).

**Damage points = 0.85 × displacement^0.667 × (1 + sum of modifiers)**

Displacement is standard for ships and submerged for submarines. If it is not
known, multiply full load by 0.85, light ship by 1.13 or gross tons by 0.75.
Modifiers add up to no less than −75%:

| Applies to | Modifier |
|---|---|
| Merchant ships | −50% (supertankers −75%) |
| Submarines | −50% |
| Aluminum superstructure | −15% |
| Soviet surface ships, 1956–1989 | −10% |

Ship entries used, with damage points at 25, 50, 75, 90 and 100%:

| Ship | Listed as | Size | Tonnes | Modifier | Damage points |
|---|---|---|---|---|---|
| Iowa | Iowa | A | 46177 | 0% | 275 / 549 / 824 / 988 / 1098 |
| Project 1144 Orlan | Pr. 1144 Admiral Ushakov (ex-Kirov) | A | 24300 | -10% | 161 / 322 / 483 / 580 / 644 |
| Project 1164 Atlant | Pr. 1164 Atlant | B | 9500 | -10% | 86 / 172 / 258 / 310 / 344 |
| Improved Los Angeles | Improved Los Angeles (7177 t) | B | 7177 | -50% | 40 / 80 / 119 / 143 / 159 |
| Project 671RTMK | Pr. 671RTM Shchuka [Victor III] | B | not given | -50% | 36 / 73 / 109 / 131 / 145 |
| Project 1135 Burevestnik | Pr. 1135 Burevestnik [Krivak I] | C | 3075 | -10% | 41 / 81 / 122 / 146 / 162 |
| Project 1155 Fregat | Pr. 1155.1, 1155, 1155R Udaloy | B | 6700 | -25% | 57 / 114 / 170 / 204 / 227 |
| Project 956 Sarych | Pr. 956 Sarych [Sovremennyy] | B | 6500 | -25% | 56 / 112 / 167 / 201 / 223 |
| Type 054A | Type 054A [Jiangkai II] | C | 3400 | 0% | 48 / 97 / 145 / 174 / 193 |
| Type 052D | Type 052D [Luyang III] | B | 6500 | 0% | 74 / 149 / 223 / 267 / 297 |
| Oliver Hazard Perry | O.H. Perry (short hull) | C | 2770 | -15% | 36 / 72 / 107 / 129 / 143 |
| Nimitz | Nimitz | A | 81600 | 0% | 401 / 803 / 1204 / 1445 / 1605 |
| Project 1143 Krechet | Pr. 1143 Kiev | A | 36000 | -10% | 209 / 419 / 628 / 753 / 837 |

## Other sources

- **Command: Modern Operations DB3000** figures come from public database
  viewers. Each record names its CMO record and link where known. Some of those
  sites have since closed.
- **Wikipedia, NavWeaps, manufacturers and navies** are named in the notes of the
  records that use them.
- **Russian and Chinese ships and equipment ([GR-032](rules/GR-032-estimates.md)):**
  facts from the Wikipedia article linked in each record, under
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). Fregat ranges:
  [Key.Aero forum](https://www.key.aero/forum/modern-military-aviation/naval-aviation/72995-fregat-family-of-naval-radars),
  quoting export brochures. H/PJ-45 gun:
  [AFCEA Signal](https://www.afcea.org/signal-media/international/china-destroyer-consolidates-innovations-other-ship-advances).
- **Maps ([maps/README.md](maps/README.md)):** coastline from [Natural Earth 1:10m](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-land/) (public domain); land heights ([GR-053](rules/GR-053-low-flight.md)) and sea depths ([GR-046](rules/GR-046-sea-depths.md)) from [NOAA ETOPO 2022](https://doi.org/10.25921/fd45-gt74). Chart colors: [GR-006](rules/GR-006-map-palette.md).
- **Armor and flight decks ([GR-061](rules/GR-061-armor-and-flight-decks.md)):** *Harpoon V* 14.1.4–14.1.7 and the Expanded Critical Hit Tables. Armor of [Iowa](https://en.wikipedia.org/wiki/Iowa-class_battleship) and [Kirov](https://en.wikipedia.org/wiki/Kirov-class_battlecruiser): Wikipedia. Penetration of weapons is this project's own estimate.
- **Point defense and countermeasures ([GR-058](rules/GR-058-point-defense.md), [GR-059](rules/GR-059-countermeasures.md)):** *Harpoon V* 8.1.3–8.1.5 and 8.4.1. The table of missile hit chances is not reproduced; the game uses a formula fitted to it. Jammers of ships without a data sheet are estimated from the Wikipedia articles on [AN/SLQ-32](https://en.wikipedia.org/wiki/AN/SLQ-32_electronic_warfare_suite) and the ship classes (CC BY-SA 4.0).
- **Torpedo attacks ([GR-064](rules/GR-064-torpedo-attacks.md)):** *Harpoon V* 7.5, 10.2.5–10.2.7 and 12.6. The table of hit chances with decoys is not reproduced; the game uses a formula fitted to it. Ships with a Nixie: [Belknap class](https://canadianpower.shoutwiki.com/wiki/Belknap-class_Guided_Missile_Cruiser), [USS Nimitz](https://military-history.fandom.com/wiki/USS_Nimitz) (both wikis).
- **Mk 48 and Mk 46 torpedo figures ([GR-040](rules/GR-040-two-speed-torpedoes.md)):** two rows of Harpoon V Annex F, supplied by the project owner on 2026-12-26. Only these figures are used; the annex is not in the repository.
- **Iowa ammunition ([GR-032](rules/GR-032-estimates.md)):** NavWeaps, [16"/50 Mark 7](http://www.navweaps.com/Weapons/WNUS_16-50_mk7.php) (1,220 rounds in all) and [5"/38 Mark 12](http://www.navweaps.com/Weapons/WNUS_5-38_mk12.php) (450 rounds for each gun).
- **Surface gunnery ([GR-069](rules/GR-069-surface-gunnery.md)):** *Harpoon V* 6.2.2, 6.2.3, 7.3, 8.3, 11.4 and 14.1.6. Shell weights, muzzle velocities, rates of fire and ranges of the Iowa's guns: NavWeaps, [16"/50 Mark 7](http://www.navweaps.com/Weapons/WNUS_16-50_mk7.php) and [5"/38 Mark 12](http://www.navweaps.com/Weapons/WNUS_5-38_mk12.php). The gun formulas are fitted to the gun annex of *America's Navy*, whose table is not reproduced here.
- **Second World War ([GR-071](rules/GR-071-eras-and-wwii-ships.md)):** ships from Wikipedia (CC BY-SA 4.0): [Bismarck](https://en.wikipedia.org/wiki/Bismarck-class_battleship), [Conte di Cavour](https://en.wikipedia.org/wiki/Conte_di_Cavour-class_battleship), [Dunkerque](https://en.wikipedia.org/wiki/Dunkerque-class_battleship), [Admiral](https://en.wikipedia.org/wiki/HMS_Hood), [Iowa](https://en.wikipedia.org/wiki/Iowa-class_battleship), [King George V](https://en.wikipedia.org/wiki/King_George_V-class_battleship_%281939%29), [Kongo](https://en.wikipedia.org/wiki/Kong%C5%8D-class_battlecruiser), [Littorio](https://en.wikipedia.org/wiki/Littorio-class_battleship), [Nagato](https://en.wikipedia.org/wiki/Nagato-class_battleship), [North Carolina](https://en.wikipedia.org/wiki/North_Carolina-class_battleship), [Prinz Eugen](https://en.wikipedia.org/wiki/German_cruiser_Prinz_Eugen), [Richelieu](https://en.wikipedia.org/wiki/Richelieu-class_battleship), [Scharnhorst](https://en.wikipedia.org/wiki/Scharnhorst-class_battleship), [South Dakota](https://en.wikipedia.org/wiki/South_Dakota-class_battleship_%281939%29), [Takao](https://en.wikipedia.org/wiki/Takao-class_cruiser), [Yamato](https://en.wikipedia.org/wiki/Yamato-class_battleship). Guns and ammunition from NavWeaps: [16-inch/45 Mk 6](http://www.navweaps.com/Weapons/WNUS_16-45_mk6.php), [14-inch/45 Mk VII](http://www.navweaps.com/Weapons/WNBR_14-45_mk7.php), [15-inch/42 Mk I](http://www.navweaps.com/Weapons/WNBR_15-42_mk1.php), [5.25-inch/50 Mk I](http://www.navweaps.com/Weapons/WNBR_525-50_mk1.php), [4-inch/45 Mk XVI](http://www.navweaps.com/Weapons/WNBR_4-45_mk16.php), [330 mm/50 M1931](http://www.navweaps.com/Weapons/WNFR_13-50_m1931.php), [380 mm/45 M1935](http://www.navweaps.com/Weapons/WNFR_15-45_m1935.php), [130 mm/45 M1932](http://www.navweaps.com/Weapons/WNFR_51-45_m1932.php), [152 mm/55 M1930](http://www.navweaps.com/Weapons/WNFR_6-55_m1930.php), [100 mm/45 M1930](http://www.navweaps.com/Weapons/WNFR_39-45_m1930.php), [28 cm/54.5 SK C/34](http://www.navweaps.com/Weapons/WNGER_11-545_skc34.php), [38 cm/52 SK C/34](http://www.navweaps.com/Weapons/WNGER_15-52_skc34.php), [15 cm/55 SK C/28](http://www.navweaps.com/Weapons/WNGER_59-55_skc28.php), [20.3 cm/60 SK C/34](http://www.navweaps.com/Weapons/WNGER_8-60_skc34.php), [10.5 cm/65 SK C/33](http://www.navweaps.com/Weapons/WNGER_41-65_skc33.php), [320 mm/44 M1934](http://www.navweaps.com/Weapons/WNIT_126-44_m1934.php), [381 mm/50 M1934](http://www.navweaps.com/Weapons/WNIT_15-50_m1934.php), [152 mm/55 M1936](http://www.navweaps.com/Weapons/WNIT_6-55_m1936.php), [120 mm/50 M1933](http://www.navweaps.com/Weapons/WNIT_47-50_m1926.php), [90 mm/50 M1939](http://www.navweaps.com/Weapons/WNIT_35-50_m1939.php), [46 cm/45 Type 94](http://www.navweaps.com/Weapons/WNJAP_18-45_t94.php), [41 cm/45 3rd Year Type](http://www.navweaps.com/Weapons/WNJAP_161-45_3ns.php), [36 cm/45 41st Year Type](http://www.navweaps.com/Weapons/WNJAP_14-45_t41.php), [20 cm/50 3rd Year Type No. 2](http://www.navweaps.com/Weapons/WNJAP_8-50_3ns.php), [15.5 cm/60 3rd Year Type](http://www.navweaps.com/Weapons/WNJAP_61-60_3ns.php), [15 cm/50 41st Year Type](http://www.navweaps.com/Weapons/WNJAP_6-50_t41.php), [14 cm/50 3rd Year Type](http://www.navweaps.com/Weapons/WNJAP_55-50_3ns.php), [12.7 cm/40 Type 89](http://www.navweaps.com/Weapons/WNJAP_5-40_t89.php). Radars: NavWeaps on [American](http://www.navweaps.com/Weapons/WNUS_Radar_WWII.php) and [British](http://www.navweaps.com/Weapons/WNBR_Radar.php) sets, Wikipedia on [Seetakt](https://en.wikipedia.org/wiki/Seetakt), [British naval radar](https://en.wikipedia.org/wiki/List_of_World_War_II_British_naval_radar) and [USS Washington](https://en.wikipedia.org/wiki/USS_Washington_%28BB-56%29). Battles: Wikipedia on the [Denmark Strait](https://en.wikipedia.org/wiki/Battle_of_the_Denmark_Strait) and [Guadalcanal](https://en.wikipedia.org/wiki/Naval_Battle_of_Guadalcanal).
- **Cruisers and destroyers of the Second World War (GR-071):** ships from Wikipedia (CC BY-SA 4.0): [Akizuki](https://en.wikipedia.org/wiki/Akizuki-class_destroyer_%281942%29), [Asashio](https://en.wikipedia.org/wiki/Asashio-class_destroyer), [Atlanta](https://en.wikipedia.org/wiki/Atlanta-class_cruiser), [Benham](https://en.wikipedia.org/wiki/Benham-class_destroyer), [Benson](https://en.wikipedia.org/wiki/Benson-class_destroyer), [Fletcher](https://en.wikipedia.org/wiki/Fletcher-class_destroyer), [Fubuki](https://en.wikipedia.org/wiki/Fubuki-class_destroyer), [Gleaves](https://en.wikipedia.org/wiki/Gleaves-class_destroyer), [Gridley](https://en.wikipedia.org/wiki/Gridley-class_destroyer), [Town](https://en.wikipedia.org/wiki/HMS_Sheffield_%28C24%29), [Hatsuharu](https://en.wikipedia.org/wiki/Hatsuharu-class_destroyer), [N](https://en.wikipedia.org/wiki/J-,_K-_and_N-class_destroyer), [Akatsuki](https://en.wikipedia.org/wiki/Japanese_destroyer_Akatsuki_%281932%29), [Kagero](https://en.wikipedia.org/wiki/Kager%C5%8D-class_destroyer), [Mahan](https://en.wikipedia.org/wiki/Mahan-class_destroyer), [Nagara](https://en.wikipedia.org/wiki/Nagara-class_cruiser), [New Orleans](https://en.wikipedia.org/wiki/New_Orleans-class_cruiser), [Porter](https://en.wikipedia.org/wiki/Porter-class_destroyer), [Portland](https://en.wikipedia.org/wiki/Portland-class_cruiser), [Sendai](https://en.wikipedia.org/wiki/Sendai-class_cruiser), [Shiratsuyu](https://en.wikipedia.org/wiki/Shiratsuyu-class_destroyer), [Sims](https://en.wikipedia.org/wiki/Sims-class_destroyer), [Tribal](https://en.wikipedia.org/wiki/Tribal-class_destroyer_%281936%29), [St. Louis](https://en.wikipedia.org/wiki/USS_Helena_%28CL-50%29), and [Brooklyn](https://en.wikipedia.org/wiki/Brooklyn-class_cruiser) for the belt of the Helena. Who fought on which night: [Naval Battle of Guadalcanal](https://en.wikipedia.org/wiki/Naval_Battle_of_Guadalcanal). Guns from NavWeaps: [4.7-inch/45 Mk XII](http://www.navweaps.com/Weapons/WNBR_47-45_mk9.php), [6-inch/50 Mk XXIII](http://www.navweaps.com/Weapons/WNBR_6-50_mk23.php), [10 cm/65 Type 98](http://www.navweaps.com/Weapons/WNJAP_39-65_t98.php), [12.7 cm/50 3rd Year Type](http://www.navweaps.com/Weapons/WNJAP_5-50_3ns.php), [5-inch/25 Mk 10](http://www.navweaps.com/Weapons/WNUS_5-25_mk10.php), [5-inch/38 Mk 12](http://www.navweaps.com/Weapons/WNUS_5-38_mk12.php), [6-inch/47 Mk 16](http://www.navweaps.com/Weapons/WNUS_6-47_mk16.php), [8-inch/55 Mk 9](http://www.navweaps.com/Weapons/WNUS_8-55_mk9.php).
- **Unguided torpedoes ([GR-072](rules/GR-072-unguided-torpedoes.md)):** *Harpoon V* 7.5.2, 8.5.1 and 10.2.1–10.2.3. The tables of hit chances and danger zones are not reproduced; the game uses formulas fitted to them. Charges, speeds and ranges: NavWeaps on [American](http://www.navweaps.com/Weapons/WTUS_WWII.php), [Japanese](http://www.navweaps.com/Weapons/WTJAP_WWII.php), [older Japanese](http://www.navweaps.com/Weapons/WTJAP_PreWWII.php), [British](http://www.navweaps.com/Weapons/WTBR_WWII.php), [older British](http://www.navweaps.com/Weapons/WTBR_PreWWII.php), [German](http://www.navweaps.com/Weapons/WTGER_WWII.php) torpedoes. Which ship carried which: Wikipedia (CC BY-SA 4.0), the articles named above.
- **Torpedo wakes ([GR-074](rules/GR-074-torpedo-wakes.md)):** a house rule. USS Selfridge sighted a torpedo at about 2,000 yards at night: US Navy, [Destroyer Report: Torpedo and Mine Damage and Loss in Action](https://www.history.navy.mil/research/library/online-reading-room/title-list-alphabetically/w/war-damage-reports/destroyer-report-torpedo-mine-damage.html). The nearly invisible wake of the Type 93: [Wikipedia](https://en.wikipedia.org/wiki/Type_93_torpedo) (CC BY-SA 4.0).
- **Torpedo formulas ([GR-032](rules/GR-032-estimates.md)):** fitted to Annex F of *America's Navy*, whose table is not reproduced here. In-service years from [NavWeaps](https://navweaps.com/Weapons/WTRussian_post-WWII.php), [weaponsystems.net](https://weaponsystems.net/system/458-USET-80) and Wikipedia ([Yu-7](https://en.wikipedia.org/wiki/Yu-7_torpedo)).
- **MQ-8B Fire Scout ([GR-043](rules/GR-043-unmanned-vehicles.md)):** [U.S. Navy fact file](https://www.navy.mil/Resources/Fact-Files/Display-FactFiles/Article/2160446/mq-8b-fire-scout/) and [Wikipedia](https://en.wikipedia.org/wiki/Northrop_Grumman_MQ-8_Fire_Scout) (CC BY-SA 4.0).
- **Orca (GR-043):** Wikipedia on [Orca](https://en.wikipedia.org/wiki/Orca_(AUV)) and [Echo Voyager](https://en.wikipedia.org/wiki/Echo_Voyager) (CC BY-SA 4.0); weight from [GlobalSecurity](https://www.globalsecurity.org/military/systems/ship/xluuv-specs-2.htm), depth from [H I Sutton](https://www.hisutton.com/USN_XLUUV.html), masts from [Boeing](https://www.boeing.com/resources/boeingdotcom/features/innovation-quarterly/2023/10/IQ_2023_XLUUV_space_to_sea.pdf).
- **Sea Hunter, RDR-1700B radar and APKWS rocket (GR-043):** Wikipedia on [Sea Hunter](https://en.wikipedia.org/wiki/Sea_Hunter), [MQ-8](https://en.wikipedia.org/wiki/Northrop_Grumman_MQ-8_Fire_Scout) and [APKWS](https://en.wikipedia.org/wiki/Advanced_Precision_Kill_Weapon_System) (CC BY-SA 4.0).
- **MQ-4C Triton (GR-043):** [NAVAIR](https://www.navair.navy.mil/product/MQ-4C) and [Wikipedia](https://en.wikipedia.org/wiki/Northrop_Grumman_MQ-4C_Triton) (CC BY-SA 4.0).
- **Carriers ([GR-057](rules/GR-057-carriers.md)):** Wikipedia (CC BY-SA 4.0) on [Nimitz class](https://en.wikipedia.org/wiki/Nimitz-class_aircraft_carrier), [USS Nimitz](https://en.wikipedia.org/wiki/USS_Nimitz), [Kiev class](https://en.wikipedia.org/wiki/Kiev-class_aircraft_carrier), [Kiev](https://en.wikipedia.org/wiki/Soviet_aircraft_carrier_Kiev), [A-6 Intruder](https://en.wikipedia.org/wiki/Grumman_A-6_Intruder), [Yak-38](https://en.wikipedia.org/wiki/Yakovlev_Yak-38), [Kh-23](https://en.wikipedia.org/wiki/Kh-23_Grom), [RIM-7 Sea Sparrow](https://en.wikipedia.org/wiki/RIM-7_Sea_Sparrow) and [M-11 Shtorm](https://en.wikipedia.org/wiki/M-11_Shtorm), with the [Russian article](https://ru.wikipedia.org/wiki/Шторм_(зенитный_ракетный_комплекс)); [Military Periscope](https://www.militaryperiscope.com/weapons/sensorselectronics/naval-radars/top-steer/overview) for how Top Sail compares with Top Steer.
- **Aircraft ([GR-049](rules/GR-049-flight-and-fuel.md)):** speeds, sensors and weapons from the [CMO database viewer](https://cmano-db.com/) and Wikipedia on [F-15](https://en.wikipedia.org/wiki/McDonnell_Douglas_F-15_Eagle), [F-14](https://en.wikipedia.org/wiki/Grumman_F-14_Tomcat), [P-3](https://en.wikipedia.org/wiki/Lockheed_P-3_Orion), [SH-3](https://en.wikipedia.org/wiki/Sikorsky_SH-3_Sea_King), [MiG-29](https://en.wikipedia.org/wiki/Mikoyan_MiG-29), [MiG-31](https://en.wikipedia.org/wiki/Mikoyan_MiG-31), [Su-27](https://en.wikipedia.org/wiki/Sukhoi_Su-27), [Il-38](https://en.wikipedia.org/wiki/Ilyushin_Il-38) (CC BY-SA 4.0). Each record links its own pages.
- **Air bases ([GR-052](rules/GR-052-land-bases.md)):** positions and runways from the Wikipedia article linked in each record (CC BY-SA 4.0). Which bases belong to which side follows the *Harpoon Classic 97* [manual](https://shared.steamstatic.com/store_item_assets/steam/apps/3086120/manuals/OPMANUAL.PDF) and the *Harpoon Designer Series II* [manual](https://archive.org/details/harpoon-classic). No figures were copied from them.
- **Diesel submarines ([GR-037](rules/GR-037-diesel-submarines.md)):** facts from the
  Wikipedia articles on the Kilo, Type 205 and Type 209 classes and the Type 53
  torpedo, under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
- Values marked `estimated`, `calculated` or PROVISIONAL are this project's own.
- [*Multi-Agent Simulation of Human Behavior in Naval Air Defense*](https://hdl.handle.net/10945/36571), Sharif H. Calfee and Neil C. Rowe, Naval Postgraduate School, 2004: the idea of scoring course, speed and height in [GR-028](rules/GR-028-automatic-classification.md). No figures were copied.
- [*Command: Modern Operations* manual](https://ftp.matrixgames.com/pub/CommandModernOperations/CMO%20manual%20EBOOK.pdf): how contact status and side postures work, for comparison in GR-028, and the model for [GR-029](rules/GR-029-doctrine.md).
- **Map symbols ([GR-005](rules/GR-005-contact-presentation.md)):** MIL-STD-2525D, outlines from [milsymbol](https://github.com/spatialillusions/milsymbol) 3.0.7, MIT license, Copyright (c) 2017 Måns Beckman. Written by `tools/map_symbols/generate.js`. The license text is in `client/v2/ContactSymbolRenderer.hpp`.
