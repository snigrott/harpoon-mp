# Sources, credits and licenses

This page says where everything in the game comes from, under which terms, and how to fetch it again. A new source goes here first.

## Licenses

The code, rules, scenarios and everything else made for this project are under the
[PolyForm Noncommercial License 1.0.0](LICENSE.md): free to play, change and share, but not for profit.
**It does not cover what belongs to others.** Their terms go with it:

| What | Terms |
|---|---|
| `maps/regional/airways.json` | [GNU General Public License 2 or later](maps/licenses/GPL-2.0.txt). A separate data file that the game reads and can do without |
| `maps/regional/air_use.json` | [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/) |
| Parts of `maps/regional/sea_use.json`, ships in two scenarios | Need a credit: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) and [NLOD](https://data.norge.no/nlod/en/2.0), see below |
| Pictures in `database/images/` | Those from Wikimedia: public domain, CC0, CC BY or CC BY-SA. The others (`.webp`) were collected from public sources by the project owner; their authors and licenses are not recorded, and this project can give nobody a license for them. [CREDITS.csv](database/images/CREDITS.csv) says which is which. A picture is taken out if its owner asks |
| What was taken from Wikipedia | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) |
| Material of the Admiralty Trilogy Group, and figures from *Command: Modern Operations* | Their owners' rights, see below. This project can give nobody a license for them |
| Outlines of the map symbols (milsymbol) and the libraries | Their own licenses, see below |

## Data files, and how to update them

Run the tool with the freshly downloaded files; it says which ones it needs and prints what it made.

| File | What, and from whom | Version we have | Terms | Made by |
|---|---|---|---|---|
| `maps/regional/ne_10m_land.geojson` | Coastline, [Natural Earth](https://naciscdn.org/naturalearth/10m/physical/ne_10m_land.zip) | 5.1.1 | Public domain | `tools/map_import/generate_land.py` |
| `maps/regional/reference.json` | Towns, borders, rivers, lakes, names of seas, [Natural Earth](https://github.com/nvkelso/natural-earth-vector/tree/v5.1.2/geojson) | 5.1.2 | Public domain | `tools/map_import/generate_reference.py` |
| `maps/depth/world_depth_bands.bin` | Sea depths, [NOAA ETOPO](https://doi.org/10.25921/fd45-gt74) | 2022, 60 arc-seconds | Public domain in the US | `tools/map_import/generate_sea_depths.py` |
| `maps/height/world_land_heights.bin` | Land heights, the same file | The same | The same | `tools/map_import/generate_land_heights.py` |
| `maps/elevation/` | Land heights for display, the same file | The same | The same | `tools/map_import/generate_elevation_tiles.py` |
| `maps/regional/sea_use.json` | Lanes: [P. Benden](https://doi.org/10.5281/zenodo.6361763), [Kystverket](https://www.kystverket.no/), [NOAA](https://catalog.data.gov/dataset/shipping-fairways-lanes-and-zones-for-us-waters). Areas: [Forsvarsbygg](https://kartkatalog.geonorge.no/metadata/b7f89a26-75af-4ab8-9c78-8b232cfb4e5c), [EMODnet](https://emodnet.ec.europa.eu/en/human-activities), [NOAA](https://www.fisheries.noaa.gov/inport/item/48876), FAA, [NGA](https://msi.nga.mil/). Ports: Natural Earth | Fetched December 29, 2026. **Warnings of the NGA go out of date within weeks** | CC BY 4.0, NLOD, public domain | `tools/map_import/generate_sea_use.py` |
| `maps/regional/airways.json` | Airways and waypoints, [FlightGear](https://gitlab.com/flightgear/fgdata/-/raw/next/Navaids/awy.dat.gz), by Robin A. Peel | Data cycle 2013.10. No newer free one was found | GPL 2 or later | `tools/map_import/generate_airways.py` |
| `maps/regional/air_use.json` | Airports, [OurAirports](https://github.com/davidmegginson/ourairports-data). Airline routes, [OpenFlights](https://github.com/jpatokal/openflights/tree/master/data) | Fetched December 30, 2026. OurAirports changes daily; the routes stopped in about 2014 | Public domain; ODbL 1.0 | `tools/map_import/generate_air_use.py` |
| Ships in `tests/scenarios/norwegian_sea_large.json` and `scenarios/norwegian_sea_shipping.json` | AIS, [Norwegian Coastal Administration](https://kystdatahuset.kystverket.no) | December 28, 2026, noon UTC | NLOD | `tools/ais/shipping_traffic.py` ([GR-091](rules/GR-091-shipping-traffic.md)) |
| `assets/sounds/` | Battle sounds, made here | | Ours | `tools/make_sounds.py` |
| `client/v2/ContactSymbolRenderer.hpp`, in part | Symbols, [milsymbol](https://github.com/spatialillusions/milsymbol) | 3.0.7 | MIT | `tools/map_symbols/generate.js` |
| `tools/data/public_facts.json` | Facts behind the estimates; each has its page beside it | | See each | By hand; `tools/harpoon_estimates.py check` compares |
| `database/images/` | Pictures for the Contact Report ([GR-077](rules/GR-077-battle-sounds-and-contact-pictures.md)), [Wikimedia Commons](https://commons.wikimedia.org/) and Wikipedia (changed: most are reduced in size), and pictures the project owner collected from public sources | Fetched December 30, 2026 | One for each picture, in `CREDITS.csv` | By hand. A picture goes in only if it may be passed on, and with its line in `CREDITS.csv`. Name its author, license and page where known |
| `database/` | Ships, aircraft, weapons, sensors, bases | The pages are in the list at the end | See each | By hand or in the Database Editor |

## Libraries

| Library | Terms |
|---|---|
| [Qt 6](https://download.qt.io/archive/qt/) | LGPL 3; used unchanged, as separate files |
| [ENet](https://github.com/lsalzman/enet), [JSON for Modern C++](https://github.com/nlohmann/json) 3.11.3 | MIT |
| [miniaudio](https://github.com/mackron/miniaudio) | Public domain or MIT-0 |
| [libwebp](https://github.com/webmproject/libwebp) | BSD |

Their versions are in `CMakeLists.txt`. The license texts come with the Windows installer ([list](packaging/windows/THIRD-PARTY.txt)).

## Harpoon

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
| *Admiralty Trilogy 2012 Standard Damage Point Summary*, 17 February 2015, by Larry Bond and Andy Doty | [Publisher, free PDF (June 2014 edition)](https://www.admiraltytrilogy.com/cic/GameSupport/DP_Summary_25_Jun_14.pdf) | None stated | Damage formula, modifiers and the ship entries below; ten more, in `tools/data/public_facts.json`, test the formula |
| *Harpoon V Expanded Critical Hit Tables*, 1 March 2026 | [Publisher, free PDF](https://www.admiraltytrilogy.com/cic/Harpoon/H5_Expanded_Critical_Hit_Tables_20260301.pdf) | Reproduction must credit the Admiralty Trilogy Group | Critical hit tables and effects in [GR-027](rules/GR-027-critical-hits.md) |
| *Harpoon V* errata: [June 2021 printing](https://www.admiraltytrilogy.com/cic/Harpoon/H5_June2021printingErrata_frozen20231001.pdf), [December 2025 printing](https://www.admiraltytrilogy.com/cic/Harpoon/Hpn%20V%201%20Dec%202025%20Printing%20Errata%2028%20Jul%2026.pdf), 28 July 2026 | Publisher, free PDFs | None stated | Corrections in [GR-025](rules/GR-025-publisher-corrections.md) |
| [Russia's Navy errata](https://www.admiraltytrilogy.com/cic/Harpoon/H5_Russias_Navy_Errata_20260810.pdf), 10 August 2026 | Publisher, free PDF | None stated | AK-130 anti-air strength; Osa ratings |
| *Harpoon*, fifth edition, printing corrected to 26 October 2021, by Larry Bond and Chris Carlson | [Sold by the publisher](https://www.admiraltytrilogy.com/harpoon.php) | No reproduction without written permission | Basis of the rules in `rules/`. Buy it for the original text and tables |
| *America's Navy*, 2020 | [Sold by the publisher](https://www.admiraltytrilogy.com/harpoon.php) | No reproduction without written permission | Used to fit and check the formulas in [GR-032](rules/GR-032-estimates.md), and as the yardstick for our own ([comparison](docs/ANNEX_COMPARISON.md)). Its tables are not repeated here |
| *America's Navy* errata, 18 December 2026 | [Publisher](https://www.admiraltytrilogy.com/gamesupport.php) | None stated | Read for the Arleigh Burke; none of the corrections changes a figure in use |

The publisher's [support page](https://www.admiraltytrilogy.com/gamesupport.php)
lists corrections for each printing.

Only material the project uses is repeated here. Do not commit the PDFs, page
images, whole tables or text taken from them: they belong in `reference/`, which
Git ignores. A new record that takes figures from one of these
documents names it in `source` and `source_url` of its `harpoon_v` block.

## From the Jumpstart

*Harpoon V Jumpstart*, © Admiralty Trilogy Group, Larry Bond and Chris Carlson.
The figures are in the `harpoon_v` blocks and `published` radar ranges;
[HARPOON_V_DATA_SHEETS.md](docs/HARPOON_V_DATA_SHEETS.md) lists the records.
`tests/scenarios/guardian.json` is adapted from its example scenario.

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
| Others: type, material, age | See [Database formulas](docs/DATABASE_FORMULAS.md#ships) |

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
  **[Command: Index](https://command-index.com)** is the one to use now: aircraft,
  ships, weapons, sensors and facilities of more than 90 countries. It runs only in a
  browser with JavaScript, shows one version of most ships, and gives neither CMO
  record numbers nor the database version, so name the entry and the date in the
  record. Never guess a record number from it.
- **Wikipedia, NavWeaps, manufacturers and navies** are named in the notes of the
  records that use them.
- **Russian and Chinese ships and equipment ([GR-032](rules/GR-032-estimates.md)):**
  facts from the Wikipedia article linked in each record, under
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). Fregat ranges:
  [Key.Aero forum](https://www.key.aero/forum/modern-military-aviation/naval-aviation/72995-fregat-family-of-naval-radars),
  quoting export brochures. H/PJ-45 gun:
  [AFCEA Signal](https://www.afcea.org/signal-media/international/china-destroyer-consolidates-innovations-other-ship-advances).
- **Radar years and ranges ([Database formulas](docs/DATABASE_FORMULAS.md)):** each is linked in `tools/data/public_facts.json`. Mainly Wikipedia (CC BY-SA 4.0), the US Navy fact files, [navypedia](https://www.navypedia.org/ships/russia/ru_cv_kiev.htm), [Military Periscope](https://www.militaryperiscope.com/weapons/electronics/naval-radars/owl-screech/overview/), [radartutorial.eu](https://www.radartutorial.eu/19.kartei/07.naval/karte046.en.html), the [Secret Projects list of Soviet radars](https://www.secretprojects.co.uk/threads/soviet-russian-radar-system-designations-list.42443/) and, for the N019, [MiG Alley](https://toad-design.com/migalley/?p=128). Ranges of the SPS-39/42, used only as a check: [America's Navy errata](https://admiraltytrilogy.com/cic/Harpoon/H5_Americas_Navy_Errata_3Jun24.pdf).
- **Standard missile and ESSM ([GR-032](rules/GR-032-estimates.md)):** ranges and speeds from [CSIS on the SM-2](https://missilethreat.csis.org/defsys/sm-2/) and [the ESSM](https://missilethreat.csis.org/?p=2580); warhead, [designation-systems.net](https://designation-systems.net/dusrm/m-66.html); Mach 3.5 and ceiling, [Wikipedia](https://en.wikipedia.org/wiki/RIM-66_Standard) (CC BY-SA 4.0).
- **Maps ([maps/README.md](maps/README.md)):** coastline from [Natural Earth 1:10m](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-land/) (public domain); merchant ships in one scenario from the [Norwegian Coastal Administration](https://kystdatahuset.kystverket.no) (NLOD, [GR-091](rules/GR-091-shipping-traffic.md)); names, borders, rivers and lakes from [Natural Earth 5.1.2](https://github.com/nvkelso/natural-earth-vector) (public domain); land heights ([GR-053](rules/GR-053-low-flight.md)) and sea depths ([GR-046](rules/GR-046-sea-depths.md)) from [NOAA ETOPO 2022](https://doi.org/10.25921/fd45-gt74). Chart colors: [GR-006](rules/GR-006-map-palette.md).
- **Airways ([GR-099](rules/GR-099-airways-and-civil-flights.md)):** `awy.dat` from [FlightGear](https://gitlab.com/flightgear/fgdata), data cycle 2013.10, Copyright (c) 2013 Robin A. Peel, [GNU General Public License 2 or later](maps/licenses/GPL-2.0.txt). Changed: other format, positions rounded. `maps/regional/airways.json` is under the same license.
- **Airports and airline routes ([GR-099](rules/GR-099-airways-and-civil-flights.md)):** [OurAirports](https://ourairports.com/data/), public domain; [OpenFlights](https://openflights.org/data), about 2014, [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/), changed. `maps/regional/air_use.json` is under the same license. Airliners: [Boeing 737-800](https://aerocorner.com/aircraft/b738), [777-300ER](https://aerocorner.com/aircraft/boeing-777-300er/), [ATR 72-600](https://www.atr-aircraft.com/wp-content/uploads/2020/07/Factsheets_-_ATR_72-600.pdf); estimates are named in the records.
- **Shipping lanes and military areas ([GR-095](rules/GR-095-sea-lanes-and-ranges.md)):** Benden, P. (2022), [Global Shipping Lanes](https://doi.org/10.5281/zenodo.6361763), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), from its [repository](https://github.com/newzealandpaul/Shipping-Lanes), changed: led around land, simplified. Routes and traffic separation off Norway: [Kystverket](https://www.kystverket.no/), [NLOD 2.0](https://data.norge.no/nlod/en/2.0). Norwegian ranges: [Forsvarsbygg](https://kartkatalog.geonorge.no/metadata/b7f89a26-75af-4ab8-9c78-8b232cfb4e5c), NLOD. Military areas in Europe: [EMODnet Human Activities](https://emodnet.ec.europa.eu/en/human-activities), CC BY 4.0, joined and simplified. United States: [NOAA danger zones](https://www.fisheries.noaa.gov/inport/item/48876), [NOAA shipping lanes](https://catalog.data.gov/dataset/shipping-fairways-lanes-and-zones-for-us-waters) and the FAA's Special Use Airspace, public domain. Areas closed by a warning: [NGA Maritime Safety Information](https://msi.nga.mil/), lists in force on 29 December 2026, public domain. Ports: Natural Earth 5.1.2, public domain.
- **Armor and flight decks ([GR-061](rules/GR-061-armor-and-flight-decks.md)):** *Harpoon V* 14.1.4–14.1.7 and the Expanded Critical Hit Tables. Armor of [Iowa](https://en.wikipedia.org/wiki/Iowa-class_battleship) and [Kirov](https://en.wikipedia.org/wiki/Kirov-class_battlecruiser): Wikipedia. Penetration of weapons is this project's own estimate.
- **Point defense and countermeasures ([GR-058](rules/GR-058-point-defense.md), [GR-059](rules/GR-059-countermeasures.md)):** *Harpoon V* 8.1.3–8.1.5 and 8.4.1. The table of missile hit chances is not reproduced; the game uses a formula fitted to it. Jammers of ships without a data sheet are estimated from the Wikipedia articles on [AN/SLQ-32](https://en.wikipedia.org/wiki/AN/SLQ-32_electronic_warfare_suite) and the ship classes (CC BY-SA 4.0).
- **Torpedo attacks ([GR-064](rules/GR-064-torpedo-attacks.md)):** *Harpoon V* 7.5, 10.2.5–10.2.7 and 12.6. The table of hit chances with decoys is not reproduced; the game uses a formula fitted to it. Ships with a Nixie: [Belknap class](https://canadianpower.shoutwiki.com/wiki/Belknap-class_Guided_Missile_Cruiser), [USS Nimitz](https://military-history.fandom.com/wiki/USS_Nimitz) (both wikis).
- **Mk 48 and Mk 46 torpedo figures ([GR-040](rules/GR-040-two-speed-torpedoes.md)):** two rows of Harpoon V Annex F, supplied by the project owner on 2026-12-26. Only these figures are used; the annex is not in the repository.
- **Iowa ammunition ([GR-032](rules/GR-032-estimates.md)):** NavWeaps, [16"/50 Mark 7](http://www.navweaps.com/Weapons/WNUS_16-50_mk7.php) (1,220 rounds in all) and [5"/38 Mark 12](http://www.navweaps.com/Weapons/WNUS_5-38_mk12.php) (450 rounds for each gun).
- **Iowa in 1943:** light guns and radars, [Navypedia](https://www.navypedia.org/ships/usa/us_bb_iowa.htm); [40 mm](http://www.navweaps.com/Weapons/WNUS_4cm-56_mk12.php) and [20 mm](http://www.navweaps.com/Weapons/WNUS_2cm-70_mk234.php) guns, NavWeaps; [SK radar](https://en.wikipedia.org/wiki/SK_radar), Wikipedia (CC BY-SA 4.0).
- **Iowa's missiles and helicopter:** 32 Tomahawk and 16 Harpoon, [FAS](https://man.fas.org/dod-101/sys/ship/bb-61.htm). Tomahawk ranges, warhead and speed: [Directory of U.S. Military Rockets and Missiles](https://designation-systems.net/dusrm/m-109.html); height: [Wikipedia](https://en.wikipedia.org/wiki/Tomahawk_missile) (CC BY-SA 4.0). An SH-2F aboard in August 1986: [Last Stand on Zombie Island](https://laststandonzombieisland.com/tag/hsl-36/). How the 32 divide into versions is this project's guess.
- **Surface gunnery ([GR-069](rules/GR-069-surface-gunnery.md)):** *Harpoon V* 6.2.2, 6.2.3, 7.3, 8.3, 11.4 and 14.1.6. Shell weights, muzzle velocities, rates of fire and ranges of the Iowa's guns: NavWeaps, [16"/50 Mark 7](http://www.navweaps.com/Weapons/WNUS_16-50_mk7.php) and [5"/38 Mark 12](http://www.navweaps.com/Weapons/WNUS_5-38_mk12.php). The gun formulas are fitted to the gun annex of *America's Navy*, whose table is not reproduced here.
- **Second World War ([GR-071](rules/GR-071-eras-and-wwii-ships.md)):** ships from Wikipedia (CC BY-SA 4.0): [Bismarck](https://en.wikipedia.org/wiki/Bismarck-class_battleship), [Conte di Cavour](https://en.wikipedia.org/wiki/Conte_di_Cavour-class_battleship), [Dunkerque](https://en.wikipedia.org/wiki/Dunkerque-class_battleship), [Admiral](https://en.wikipedia.org/wiki/HMS_Hood), [Iowa](https://en.wikipedia.org/wiki/Iowa-class_battleship), [King George V](https://en.wikipedia.org/wiki/King_George_V-class_battleship_%281939%29), [Kongo](https://en.wikipedia.org/wiki/Kong%C5%8D-class_battlecruiser), [Littorio](https://en.wikipedia.org/wiki/Littorio-class_battleship), [Nagato](https://en.wikipedia.org/wiki/Nagato-class_battleship), [North Carolina](https://en.wikipedia.org/wiki/North_Carolina-class_battleship), [Prinz Eugen](https://en.wikipedia.org/wiki/German_cruiser_Prinz_Eugen), [Richelieu](https://en.wikipedia.org/wiki/Richelieu-class_battleship), [Scharnhorst](https://en.wikipedia.org/wiki/Scharnhorst-class_battleship), [South Dakota](https://en.wikipedia.org/wiki/South_Dakota-class_battleship_%281939%29), [Takao](https://en.wikipedia.org/wiki/Takao-class_cruiser), [Yamato](https://en.wikipedia.org/wiki/Yamato-class_battleship). Guns and ammunition from NavWeaps: [16-inch/45 Mk 6](http://www.navweaps.com/Weapons/WNUS_16-45_mk6.php), [14-inch/45 Mk VII](http://www.navweaps.com/Weapons/WNBR_14-45_mk7.php), [15-inch/42 Mk I](http://www.navweaps.com/Weapons/WNBR_15-42_mk1.php), [5.25-inch/50 Mk I](http://www.navweaps.com/Weapons/WNBR_525-50_mk1.php), [4-inch/45 Mk XVI](http://www.navweaps.com/Weapons/WNBR_4-45_mk16.php), [330 mm/50 M1931](http://www.navweaps.com/Weapons/WNFR_13-50_m1931.php), [380 mm/45 M1935](http://www.navweaps.com/Weapons/WNFR_15-45_m1935.php), [130 mm/45 M1932](http://www.navweaps.com/Weapons/WNFR_51-45_m1932.php), [152 mm/55 M1930](http://www.navweaps.com/Weapons/WNFR_6-55_m1930.php), [100 mm/45 M1930](http://www.navweaps.com/Weapons/WNFR_39-45_m1930.php), [28 cm/54.5 SK C/34](http://www.navweaps.com/Weapons/WNGER_11-545_skc34.php), [38 cm/52 SK C/34](http://www.navweaps.com/Weapons/WNGER_15-52_skc34.php), [15 cm/55 SK C/28](http://www.navweaps.com/Weapons/WNGER_59-55_skc28.php), [20.3 cm/60 SK C/34](http://www.navweaps.com/Weapons/WNGER_8-60_skc34.php), [10.5 cm/65 SK C/33](http://www.navweaps.com/Weapons/WNGER_41-65_skc33.php), [320 mm/44 M1934](http://www.navweaps.com/Weapons/WNIT_126-44_m1934.php), [381 mm/50 M1934](http://www.navweaps.com/Weapons/WNIT_15-50_m1934.php), [152 mm/55 M1936](http://www.navweaps.com/Weapons/WNIT_6-55_m1936.php), [120 mm/50 M1933](http://www.navweaps.com/Weapons/WNIT_47-50_m1926.php), [90 mm/50 M1939](http://www.navweaps.com/Weapons/WNIT_35-50_m1939.php), [46 cm/45 Type 94](http://www.navweaps.com/Weapons/WNJAP_18-45_t94.php), [41 cm/45 3rd Year Type](http://www.navweaps.com/Weapons/WNJAP_161-45_3ns.php), [36 cm/45 41st Year Type](http://www.navweaps.com/Weapons/WNJAP_14-45_t41.php), [20 cm/50 3rd Year Type No. 2](http://www.navweaps.com/Weapons/WNJAP_8-50_3ns.php), [15.5 cm/60 3rd Year Type](http://www.navweaps.com/Weapons/WNJAP_61-60_3ns.php), [15 cm/50 41st Year Type](http://www.navweaps.com/Weapons/WNJAP_6-50_t41.php), [14 cm/50 3rd Year Type](http://www.navweaps.com/Weapons/WNJAP_55-50_3ns.php), [12.7 cm/40 Type 89](http://www.navweaps.com/Weapons/WNJAP_5-40_t89.php). Radars: NavWeaps on [American](http://www.navweaps.com/Weapons/WNUS_Radar_WWII.php) and [British](http://www.navweaps.com/Weapons/WNBR_Radar.php) sets, Wikipedia on [Seetakt](https://en.wikipedia.org/wiki/Seetakt), [British naval radar](https://en.wikipedia.org/wiki/List_of_World_War_II_British_naval_radar) and [USS Washington](https://en.wikipedia.org/wiki/USS_Washington_%28BB-56%29). Norfolk and Suffolk: [County class](https://en.wikipedia.org/wiki/County-class_cruiser), [Norfolk](https://en.wikipedia.org/wiki/HMS_Norfolk_(78)), [Suffolk](https://en.wikipedia.org/wiki/HMS_Suffolk_(55)), [uboat.net on the Kent class](https://www.uboat.net/allies/warships/class.html?ID=60), [8-inch/50 Mk VIII](http://www.navweaps.com/Weapons/WNBR_8-50_mk8.php) and [Mark VII torpedo](http://www.navweaps.com/Weapons/WTBR_PreWWII.php). Aircraft: [Walrus](https://en.wikipedia.org/wiki/Supermarine_Walrus), [Ar 196](https://en.wikipedia.org/wiki/Arado_Ar_196), [Sunderland](https://en.wikipedia.org/wiki/Short_Sunderland), [Hudson](https://en.wikipedia.org/wiki/Lockheed_Hudson). Who was at the Denmark Strait: [Tovey's despatch](https://thegazette.co.uk/London/issue/38098/supplement/4850/data.pdf), its [report on air operations](https://thegazette.co.uk/London/issue/38098/supplement/4866/data.pdf) and [NavWeaps](https://navweaps.com/index_oob/OOB_WWII_Atlantic/OOB_WWII_Rheinubung.php). Battles: Wikipedia on the [Denmark Strait](https://en.wikipedia.org/wiki/Battle_of_the_Denmark_Strait) and [Guadalcanal](https://en.wikipedia.org/wiki/Naval_Battle_of_Guadalcanal).
- **Cruisers and destroyers of the Second World War (GR-071):** ships from Wikipedia (CC BY-SA 4.0): [Akizuki](https://en.wikipedia.org/wiki/Akizuki-class_destroyer_%281942%29), [Asashio](https://en.wikipedia.org/wiki/Asashio-class_destroyer), [Atlanta](https://en.wikipedia.org/wiki/Atlanta-class_cruiser), [Benham](https://en.wikipedia.org/wiki/Benham-class_destroyer), [Benson](https://en.wikipedia.org/wiki/Benson-class_destroyer), [Fletcher](https://en.wikipedia.org/wiki/Fletcher-class_destroyer), [Fubuki](https://en.wikipedia.org/wiki/Fubuki-class_destroyer), [Gleaves](https://en.wikipedia.org/wiki/Gleaves-class_destroyer), [Gridley](https://en.wikipedia.org/wiki/Gridley-class_destroyer), [Town](https://en.wikipedia.org/wiki/HMS_Sheffield_%28C24%29), [Hatsuharu](https://en.wikipedia.org/wiki/Hatsuharu-class_destroyer), [N](https://en.wikipedia.org/wiki/J-,_K-_and_N-class_destroyer), [Akatsuki](https://en.wikipedia.org/wiki/Japanese_destroyer_Akatsuki_%281932%29), [Kagero](https://en.wikipedia.org/wiki/Kager%C5%8D-class_destroyer), [Mahan](https://en.wikipedia.org/wiki/Mahan-class_destroyer), [Nagara](https://en.wikipedia.org/wiki/Nagara-class_cruiser), [New Orleans](https://en.wikipedia.org/wiki/New_Orleans-class_cruiser), [Porter](https://en.wikipedia.org/wiki/Porter-class_destroyer), [Portland](https://en.wikipedia.org/wiki/Portland-class_cruiser), [Sendai](https://en.wikipedia.org/wiki/Sendai-class_cruiser), [Shiratsuyu](https://en.wikipedia.org/wiki/Shiratsuyu-class_destroyer), [Sims](https://en.wikipedia.org/wiki/Sims-class_destroyer), [Tribal](https://en.wikipedia.org/wiki/Tribal-class_destroyer_%281936%29), [St. Louis](https://en.wikipedia.org/wiki/USS_Helena_%28CL-50%29), and [Brooklyn](https://en.wikipedia.org/wiki/Brooklyn-class_cruiser) for the belt of the Helena. Who fought on which night: [Naval Battle of Guadalcanal](https://en.wikipedia.org/wiki/Naval_Battle_of_Guadalcanal). Guns from NavWeaps: [4.7-inch/45 Mk XII](http://www.navweaps.com/Weapons/WNBR_47-45_mk9.php), [6-inch/50 Mk XXIII](http://www.navweaps.com/Weapons/WNBR_6-50_mk23.php), [10 cm/65 Type 98](http://www.navweaps.com/Weapons/WNJAP_39-65_t98.php), [12.7 cm/50 3rd Year Type](http://www.navweaps.com/Weapons/WNJAP_5-50_3ns.php), [5-inch/25 Mk 10](http://www.navweaps.com/Weapons/WNUS_5-25_mk10.php), [5-inch/38 Mk 12](http://www.navweaps.com/Weapons/WNUS_5-38_mk12.php), [6-inch/47 Mk 16](http://www.navweaps.com/Weapons/WNUS_6-47_mk16.php), [8-inch/55 Mk 9](http://www.navweaps.com/Weapons/WNUS_8-55_mk9.php).
- **Unguided torpedoes ([GR-072](rules/GR-072-unguided-torpedoes.md)):** *Harpoon V* 7.5.2, 8.5.1 and 10.2.1–10.2.3. The tables of hit chances and danger zones are not reproduced; the game uses formulas fitted to them. Charges, speeds and ranges: NavWeaps on [American](http://www.navweaps.com/Weapons/WTUS_WWII.php), [Japanese](http://www.navweaps.com/Weapons/WTJAP_WWII.php), [older Japanese](http://www.navweaps.com/Weapons/WTJAP_PreWWII.php), [British](http://www.navweaps.com/Weapons/WTBR_WWII.php), [older British](http://www.navweaps.com/Weapons/WTBR_PreWWII.php), [German](http://www.navweaps.com/Weapons/WTGER_WWII.php) torpedoes. Which ship carried which: Wikipedia (CC BY-SA 4.0), the articles named above.
- **Torpedo wakes ([GR-074](rules/GR-074-torpedo-wakes.md)):** a house rule. USS Selfridge sighted a torpedo at about 2,000 yards at night: US Navy, [Destroyer Report: Torpedo and Mine Damage and Loss in Action](https://www.history.navy.mil/research/library/online-reading-room/title-list-alphabetically/w/war-damage-reports/destroyer-report-torpedo-mine-damage.html). The nearly invisible wake of the Type 93: [Wikipedia](https://en.wikipedia.org/wiki/Type_93_torpedo) (CC BY-SA 4.0).
- **Torpedo formulas ([GR-032](rules/GR-032-estimates.md)):** fitted to Annex F of *America's Navy*, whose table is not reproduced here. In-service years from [NavWeaps](https://navweaps.com/Weapons/WTRussian_post-WWII.php), [weaponsystems.net](https://weaponsystems.net/system/458-USET-80) and Wikipedia ([Yu-7](https://en.wikipedia.org/wiki/Yu-7_torpedo)).
- **MQ-8B Fire Scout ([GR-043](rules/GR-043-unmanned-vehicles.md)):** [U.S. Navy fact file](https://www.navy.mil/Resources/Fact-Files/Display-FactFiles/Article/2160446/mq-8b-fire-scout/) and [Wikipedia](https://en.wikipedia.org/wiki/Northrop_Grumman_MQ-8_Fire_Scout) (CC BY-SA 4.0).
- **Orca (GR-043):** Wikipedia on [Orca](https://en.wikipedia.org/wiki/Orca_(AUV)) and [Echo Voyager](https://en.wikipedia.org/wiki/Echo_Voyager) (CC BY-SA 4.0); weight from [GlobalSecurity](https://www.globalsecurity.org/military/systems/ship/xluuv-specs-2.htm), depth from [H I Sutton](https://www.hisutton.com/USN_XLUUV.html), masts and forward sonar from [Boeing](https://www.boeing.com/resources/boeingdotcom/features/innovation-quarterly/2023/10/IQ_2023_XLUUV_space_to_sea.pdf); flank array from CMO's Echo Voyager in [Command: Index](https://command-index.com); size with payload from [The National Interest](https://nationalinterest.org/blog/buzz/us-navys-orca-drone-traveled-1000-miles-last-month-ps-081826).
- **Sea Hunter, RDR-1700B radar and APKWS rocket (GR-043):** Wikipedia on [Sea Hunter](https://en.wikipedia.org/wiki/Sea_Hunter), [MQ-8](https://en.wikipedia.org/wiki/Northrop_Grumman_MQ-8_Fire_Scout) and [APKWS](https://en.wikipedia.org/wiki/Advanced_Precision_Kill_Weapon_System) (CC BY-SA 4.0).
- **MQ-4C Triton (GR-043):** [NAVAIR](https://www.navair.navy.mil/product/MQ-4C) and [Wikipedia](https://en.wikipedia.org/wiki/Northrop_Grumman_MQ-4C_Triton) (CC BY-SA 4.0).
- **Carriers ([GR-057](rules/GR-057-carriers.md)):** Wikipedia (CC BY-SA 4.0) on [Nimitz class](https://en.wikipedia.org/wiki/Nimitz-class_aircraft_carrier), [USS Nimitz](https://en.wikipedia.org/wiki/USS_Nimitz), [Kiev class](https://en.wikipedia.org/wiki/Kiev-class_aircraft_carrier), [Kiev](https://en.wikipedia.org/wiki/Soviet_aircraft_carrier_Kiev), [A-6 Intruder](https://en.wikipedia.org/wiki/Grumman_A-6_Intruder), [Yak-38](https://en.wikipedia.org/wiki/Yakovlev_Yak-38), [Kh-23](https://en.wikipedia.org/wiki/Kh-23_Grom), [RIM-7 Sea Sparrow](https://en.wikipedia.org/wiki/RIM-7_Sea_Sparrow) and [M-11 Shtorm](https://en.wikipedia.org/wiki/M-11_Shtorm), with the [Russian article](https://ru.wikipedia.org/wiki/Шторм_(зенитный_ракетный_комплекс)); [Military Periscope](https://www.militaryperiscope.com/weapons/sensorselectronics/naval-radars/top-steer/overview) for how Top Sail compares with Top Steer.
- **Aircraft ([GR-049](rules/GR-049-flight-and-fuel.md)):** speeds, sensors and weapons from the [CMO database viewer](https://cmano-db.com/) and Wikipedia on [F-15](https://en.wikipedia.org/wiki/McDonnell_Douglas_F-15_Eagle), [F-14](https://en.wikipedia.org/wiki/Grumman_F-14_Tomcat), [P-3](https://en.wikipedia.org/wiki/Lockheed_P-3_Orion), [SH-3](https://en.wikipedia.org/wiki/Sikorsky_SH-3_Sea_King), [MiG-29](https://en.wikipedia.org/wiki/Mikoyan_MiG-29), [MiG-31](https://en.wikipedia.org/wiki/Mikoyan_MiG-31), [Su-27](https://en.wikipedia.org/wiki/Sukhoi_Su-27), [Il-38](https://en.wikipedia.org/wiki/Ilyushin_Il-38) (CC BY-SA 4.0). Each record links its own pages.
- **Air-to-air missiles ([GR-090](rules/GR-090-air-to-air-missiles.md)):** *Harpoon V* 7.4.2, 8.1.1, 9.3 and 9.5 and the errata of July 28, 2026. Ratings are estimated: the AIM-9L (3.0) and the MiG-23ML's decoys are examples in the rulebook, the RIM-7M (2.5) is from Annex D of *America's Navy*. Which American aircraft carried chaff and flare dispensers: [designation-systems.net](https://designation-systems.net/usmilav/jetds/an-ala2aln.html), [FAS on the AN/ALE-39](https://man.fas.org/dod-101/sys/ac/equip/an-ale-39.htm) and [N9ZIA's list](https://www.qsl.net/n/n9zia/ew-programs.html) (AN/ALE-45). Su-27 and MiG-29: [N9ZIA, USSR EW](https://www.qsl.net/n9zia/USSR-EW). Jammers as listed in the CMO records. **No source found** for equipment of the Tu-22M3, Yak-38, Il-38, Ka-25 and KC-135R, so they have none; the Tu-22M3 surely had some.
- **Modern fighters and their missiles (GR-049, GR-090):** Wikipedia (CC BY-SA 4.0) on the [J-11](https://en.wikipedia.org/wiki/Shenyang_J-11), [J-15](https://en.wikipedia.org/wiki/Shenyang_J-15), [Super Hornet](https://en.wikipedia.org/wiki/Boeing_F/A-18E/F_Super_Hornet), [Su-35](https://en.wikipedia.org/wiki/Sukhoi_Su-35), [PL-8](https://en.wikipedia.org/wiki/PL-8_(missile)), [PL-12](https://en.wikipedia.org/wiki/PL-12), [R-77](https://en.wikipedia.org/wiki/R-77), [AIM-120](https://en.wikipedia.org/wiki/AIM-120_AMRAAM), [AIM-9](https://en.wikipedia.org/wiki/AIM-9_Sidewinder), [AN/APG-79](https://en.wikipedia.org/wiki/AN/APG-79) and [Irbis-E](https://en.wikipedia.org/wiki/Irbis-E); [Aerospaceweb](https://aerospaceweb.org/aircraft/fighter/f18ef), [Aerocorner](https://aerocorner.com/aircraft/sukhoi-su-35/) and [MiGFlug](https://migflug.com/afterburner/aircraft/su-35-flanker-e/) for speeds, fuel and ranges; [U.S. Air Force](https://www.af.mil/About-Us/Fact-Sheets/Display/Article/104557/aim-9-sidewinder/) and [Air & Space Forces Magazine](https://www.airandspaceforces.com/weapons/aim-9) on the AIM-9X. **No good source found** for the range of the Type 1493 radar (only forums and secondary writers), the warhead of the PL-12, the warning receivers, or the runway of Lingshui.
- **Fighter guns and seeker angles ([GR-096](rules/GR-096-guns-and-dogfight-missiles.md)):** Wikipedia (CC BY-SA 4.0) on the [GSh-30-1](https://en.wikipedia.org/wiki/Gryazev-Shipunov_GSh-30-1), [GSh-6-23](https://en.wikipedia.org/wiki/Gryazev-Shipunov_GSh-6-23), [23 × 115 mm](https://en.wikipedia.org/wiki/23%C3%97115mm) and M61; [FAS](https://man.fas.org/dod-101/sys/ac/equip/m61.htm) for the F-15's 940 rounds. The weight of the 30 mm shell from the page of its sister gun, the [GSh-30-2](https://en.wikipedia.org/wiki/Gryazev-Shipunov_GSh-30-2). Seeker angles from forums only: [R-73 and R-60M](https://www.secretprojects.co.uk/posts/900424/), [AIM-9X](https://forum.warthunder.com/t/wip-modern-ir-fox2-missile-history-performance-discussion/31897/101). **No source found** for the AIM-9M, the PL-8B, the shell of the M61, and the rounds of the F-14A and F/A-18E: estimates.
- **Turning and fuel use ([GR-093](rules/GR-093-turning-and-energy.md)):** Wikipedia (CC BY-SA 4.0) for wing area, thrust, g limits and weights, on the page of each aircraft and on the [TF30](https://en.wikipedia.org/wiki/Pratt_%26_Whitney_TF30), and for the [fuel consumption](https://en.wikipedia.org/wiki/Thrust-specific_fuel_consumption) of the AL-31F, AL-41F-1S, RD-33, D-30F6 and F414; [flugzeuginfo.net](https://www.flugzeuginfo.net/acdata_php/acdata_tu22m_en.php) for the thrust of the NK-25 and a [copy of its Wikipedia page](https://www.doc.surf/wiki/kuznetsov-nk-25) for its fuel use. Sustained turns of the F-14A and F-14D, to check the model: a [forum post](https://forum.dcs.world/topic/117823-f-14-low-speed-prowess-vs-other-aircraft/page/15) with figures at 10,000 ft. Wikipedia gives the J-11 a wing of 52.84 m²; that does not fit the Su-27 it was built from, so the Su-27's 62 m² is used. What is estimated or missing: [AIRCRAFT_DATA_GAPS.md](docs/AIRCRAFT_DATA_GAPS.md).
- **Air bases ([GR-052](rules/GR-052-land-bases.md)):** positions and runways from the Wikipedia article linked in each record (CC BY-SA 4.0). Which bases belong to which side follows the *Harpoon Classic 97* [manual](https://shared.steamstatic.com/store_item_assets/steam/apps/3086120/manuals/OPMANUAL.PDF) and the *Harpoon Designer Series II* [manual](https://archive.org/details/harpoon-classic). No figures were copied from them.
- **Diesel submarines ([GR-037](rules/GR-037-diesel-submarines.md)):** facts from the
  Wikipedia articles on the Kilo, Type 205 and Type 209 classes and the Type 53
  torpedo, under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
- Values marked `estimated`, `calculated` or PROVISIONAL are this project's own.
- [*Multi-Agent Simulation of Human Behavior in Naval Air Defense*](https://hdl.handle.net/10945/36571), Sharif H. Calfee and Neil C. Rowe, Naval Postgraduate School, 2004: the idea of scoring course, speed and height in [GR-028](rules/GR-028-automatic-classification.md). No figures were copied.
- [*Command: Modern Operations* manual](https://ftp.matrixgames.com/pub/CommandModernOperations/CMO%20manual%20EBOOK.pdf): how contact status and side postures work, for comparison in GR-028, and the model for [GR-029](rules/GR-029-doctrine.md).
- **Map symbols ([GR-005](rules/GR-005-contact-presentation.md)):** MIL-STD-2525D, outlines from [milsymbol](https://github.com/spatialillusions/milsymbol) 3.0.7, MIT license, Copyright (c) 2017 Måns Beckman. Written by `tools/map_symbols/generate.js`. The license text is in `client/v2/ContactSymbolRenderer.hpp`.

<!-- tools/sources.py: start -->

## Every page used, and by what

Written by `tools/sources.py --write`; do not edit by hand. 654 pages. To update something, open the page, compare it with the records named beside it, and note the change in them. Records are in `database/`, GR numbers in `rules/`.

<details><summary>en.wikipedia.org (194)</summary>

| Page | Used by |
|---|---|
| <https://en.wikipedia.org/wiki/9K33_Osa> | tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/AGM-88_HARM> | GR-115, weapons/999000284_agm_88_harm |
| <https://en.wikipedia.org/wiki/AIM-120_AMRAAM> | weapons/999000259_aim_120c_amraam |
| <https://en.wikipedia.org/wiki/AIM-9_Sidewinder> | weapons/999000260_aim_9x_sidewinder |
| <https://en.wikipedia.org/wiki/AK-176> | weapons/999000085_h_pj_26 |
| <https://en.wikipedia.org/wiki/AN/APG-79> | sensors/an_apg_79, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/AN/SPG-62> | sensors/an_spg_62 |
| <https://en.wikipedia.org/wiki/AN/SPS-48> | tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/AN/SPS-49> | tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/AN/SPS-55> | tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/AN/SPY-1> | sensors/an_spy_1d |
| <https://en.wikipedia.org/wiki/Aerial_refueling> | GR-056, aircraft/999000117_kc135r_stratotanker |
| <https://en.wikipedia.org/wiki/Akizuki-class_destroyer_(1942)> | ships/akizuki_1942 |
| <https://en.wikipedia.org/wiki/Andøya_Air_Station> | facilities/andoya |
| <https://en.wikipedia.org/wiki/Arado_Ar_196> | aircraft/999000231_ar_196, aircraft/999000562_ar196_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://en.wikipedia.org/wiki/Arleigh_Burke-class_destroyer> | sensors/an_sqs_53c, ships/arleigh_burke_flight_i |
| <https://en.wikipedia.org/wiki/Asashio-class_destroyer> | ships/asashio_1942 |
| <https://en.wikipedia.org/wiki/Atlanta-class_cruiser> | ships/atlanta_1942 |
| <https://en.wikipedia.org/wiki/Avenger-class_mine_countermeasures_ship> | ships/999000306_avenger_mcm |
| <https://en.wikipedia.org/wiki/Bardufoss_Air_Station> | facilities/bardufoss_1940 |
| <https://en.wikipedia.org/wiki/Benham-class_destroyer> | ships/benham_1942 |
| <https://en.wikipedia.org/wiki/Benson-class_destroyer> | ships/benson_1942 |
| <https://en.wikipedia.org/wiki/Bergen_Airport,_Flesland> | facilities/bergen_flesland |
| <https://en.wikipedia.org/wiki/Bismarck-class_battleship> | ships/bismarck_1941, ships/tirpitz_1942 |
| <https://en.wikipedia.org/wiki/Blackburn_Roc> | aircraft/999000539_roc_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://en.wikipedia.org/wiki/Blackburn_Skua> | aircraft/999000538_skua_ii_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://en.wikipedia.org/wiki/Bodø_Main_Air_Station> | facilities/bodo |
| <https://en.wikipedia.org/wiki/Boeing_EA-18G_Growler> | aircraft/999000454_ea_18g_growler |
| <https://en.wikipedia.org/wiki/Boeing_F/A-18E/F_Super_Hornet> | aircraft/999000272_fa_18e_super_hornet, sensors/an_alr_67_v3 |
| <https://en.wikipedia.org/wiki/Boeing_KC-135_Stratotanker> | GR-056, aircraft/999000117_kc135r_stratotanker |
| <https://en.wikipedia.org/wiki/Bristol_Pegasus> | aircraft/999000230_walrus, aircraft/999000232_sunderland_1941, aircraft/999000541_walrus_1940, aircraft/999000564_sunderland_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://en.wikipedia.org/wiki/Buk_missile_system> | weapons/999000075_9m38m1_uragan |
| <https://en.wikipedia.org/wiki/Buyan-class_corvette> | sensors/pozitiv_m, ships/buyan_m_project_21631 |
| <https://en.wikipedia.org/wiki/CBU-100_Cluster_Bomb> | weapons/999000296_mk_20_rockeye |
| <https://en.wikipedia.org/wiki/Conte_di_Cavour-class_battleship> | ships/conte_di_cavour_1940 |
| <https://en.wikipedia.org/wiki/Douglas_DT> | aircraft/999000557_douglas_dt2_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://en.wikipedia.org/wiki/Dunkerque-class_battleship> | ships/dunkerque_1939 |
| <https://en.wikipedia.org/wiki/FAB-250> | weapons/999000290_fab_250_m62 |
| <https://en.wikipedia.org/wiki/FAB-500> | weapons/999000291_fab_500_m62 |
| <https://en.wikipedia.org/wiki/Fletcher-class_destroyer> | ships/fletcher_1942 |
| <https://en.wikipedia.org/wiki/Fubuki-class_destroyer> | ships/fubuki_1942 |
| <https://en.wikipedia.org/wiki/GBU-12_Paveway_II> | weapons/999000292_gbu_12 |
| <https://en.wikipedia.org/wiki/G_and_H-class_destroyer> | docs/NORWAY_1940_CATALOG.md, ships/g_h_class_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/General_Electric_T58> | aircraft/7_sh_3h_sea_king, aircraft/999000022_sh2f_seasprite_usn |
| <https://en.wikipedia.org/wiki/General_Electric_T700> | aircraft/7542_sh60b_seahawk |
| <https://en.wikipedia.org/wiki/German_cruiser_Prinz_Eugen> | ships/prinz_eugen_1941 |
| <https://en.wikipedia.org/wiki/Gleaves-class_destroyer> | ships/gleaves_1942 |
| <https://en.wikipedia.org/wiki/Gridley-class_destroyer> | ships/gridley_1942 |
| <https://en.wikipedia.org/wiki/Grumman_A-6_Intruder> | aircraft/999000125_a_6e_intruder, sensors/an_alr_67, sensors/an_apq_156 |
| <https://en.wikipedia.org/wiki/Grumman_F-14_Tomcat> | aircraft/10_f_14a_tomcat |
| <https://en.wikipedia.org/wiki/H/PJ-45_130mm_naval_gun> | weapons/999000086_h_pj_45 |
| <https://en.wikipedia.org/wiki/HMS_Furious_(47)> | ships/furious_1940 |
| <https://en.wikipedia.org/wiki/HMS_Glorious> | ships/glorious_1940 |
| <https://en.wikipedia.org/wiki/HMS_Hood> | ships/hood_1941 |
| <https://en.wikipedia.org/wiki/HMS_Norfolk_(78)> | ships/norfolk_1941 |
| <https://en.wikipedia.org/wiki/HMS_Renown_(1916)> | docs/NORWAY_1940_CATALOG.md, ships/renown_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/HMS_Repulse_(1916)> | docs/NORWAY_1940_CATALOG.md, ships/repulse_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/HMS_Resolution_(09)> | docs/NORWAY_1940_CATALOG.md, ships/resolution_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/HMS_Sealion_%2872S%29> | ships/s_class_group2_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/HMS_Sheffield_(C24)> | docs/NORWAY_1940_CATALOG.md, ships/sheffield_1941, ships/southampton_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/HMS_Suffolk_(55)> | docs/NORWAY_1940_CATALOG.md, ships/suffolk_1940, ships/suffolk_1941, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/HMS_Valiant_(1914)> | ships/valiant_1940 |
| <https://en.wikipedia.org/wiki/HMS_Warspite_(03)> | docs/NORWAY_1940_CATALOG.md, ships/warspite_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/HNoMS_Fr%C3%B8ya> | docs/NORWAY_1940_CATALOG.md, ships/norway_froya_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/HQ-10> | tools/data/public_facts.json, weapons/999000080_hhq_10 |
| <https://en.wikipedia.org/wiki/HQ-16> | weapons/999000078_hhq_16 |
| <https://en.wikipedia.org/wiki/HQ-9> | tools/data/public_facts.json, weapons/999000079_hhq_9b |
| <https://en.wikipedia.org/wiki/Hatsuharu-class_destroyer> | ships/hatsuharu_1942 |
| <https://en.wikipedia.org/wiki/Heinkel_He_115> | aircraft/999000558_he115n_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://en.wikipedia.org/wiki/Ilyushin_Il-38> | aircraft/5_may |
| <https://en.wikipedia.org/wiki/Iowa-class_battleship> | GR-036, ships/iowa_class_1943, ships/iowa_class_1984 |
| <https://en.wikipedia.org/wiki/Irbis-E> | sensors/irbis_e_n035, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/J-,_K-_and_N-class_destroyer> | ships/n_class_1941 |
| <https://en.wikipedia.org/wiki/Japanese_destroyer_Akatsuki_(1932)> | ships/akatsuki_1942 |
| <https://en.wikipedia.org/wiki/Joint_Direct_Attack_Munition> | weapons/999000293_gbu_31_jdam |
| <https://en.wikipedia.org/wiki/KAB-500L> | weapons/999000294_kab_500l |
| <https://en.wikipedia.org/wiki/Kager%C5%8D-class_destroyer> | ships/kagero_1942 |
| <https://en.wikipedia.org/wiki/Kalibr_(missile_family)> | weapons/999000250_kalibr_3m54, weapons/999000252_club_3m54e, weapons/999000253_club_3m54e1 |
| <https://en.wikipedia.org/wiki/Kh-23_Grom> | weapons/999000127_kh_23m_grom |
| <https://en.wikipedia.org/wiki/Kh-31> | GR-115, weapons/999000285_kh_31p |
| <https://en.wikipedia.org/wiki/Kiev-class_aircraft_carrier> | sensors/top_sail_mr_600, ships/kiev_project_1143, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Kildinstroy> | facilities/kildinstroy |
| <https://en.wikipedia.org/wiki/Kilo-class_submarine> | GR-037, sensors/mgk_400_rubikon, ships/kilo_project_636_3, ships/kilo_project_877, ships/kilo_project_877ekm_club |
| <https://en.wikipedia.org/wiki/King_George_V-class_battleship_(1939)> | ships/king_george_v_1941 |
| <https://en.wikipedia.org/wiki/Kirov-class_battlecruiser> | GR-036, ships/kirov_project_1144_orlan |
| <https://en.wikipedia.org/wiki/Klimov_TV3-117> | aircraft/999000021_ka27pl_helix_a |
| <https://en.wikipedia.org/wiki/Kong%C5%8D-class_battlecruiser> | ships/kongo_1942 |
| <https://en.wikipedia.org/wiki/Kresta_II-class_cruiser> | tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Krivak-class_frigate> | GR-036 |
| <https://en.wikipedia.org/wiki/Lingshui_Air_Base> | facilities/lingshui |
| <https://en.wikipedia.org/wiki/List_of_NATO_reporting_names_for_equipment> | sensors/front_dome_mr_90 |
| <https://en.wikipedia.org/wiki/List_of_World_War_II_British_naval_radar> | sensors/type_284_radar |
| <https://en.wikipedia.org/wiki/Littorio-class_battleship> | ships/littorio_1940 |
| <https://en.wikipedia.org/wiki/Lockheed_Hudson> | aircraft/999000233_hudson_1941, aircraft/999000563_hudson_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://en.wikipedia.org/wiki/Lockheed_P-3_Orion> | aircraft/149_p_3c_orion |
| <https://en.wikipedia.org/wiki/Los_Angeles-class_submarine> | GR-035 |
| <https://en.wikipedia.org/wiki/M-11_Shtorm> | sensors/head_lights_4r60, tools/data/public_facts.json, weapons/999000121_v611m_shtorm_m |
| <https://en.wikipedia.org/wiki/MG_81_machine_gun> | aircraft/999000231_ar_196, aircraft/999000562_ar196_1940 |
| <https://en.wikipedia.org/wiki/MIM-23_Hawk> | weapons/999000286_mim_23b_i_hawk |
| <https://en.wikipedia.org/wiki/Mahan-class_destroyer> | ships/mahan_1942 |
| <https://en.wikipedia.org/wiki/Mark_60_CAPTOR> | weapons/999000310_mk_60_captor |
| <https://en.wikipedia.org/wiki/Mark_82_bomb> | weapons/999000288_mk_82, weapons/999000295_mk_82_snakeye |
| <https://en.wikipedia.org/wiki/Mark_84_bomb> | weapons/999000289_mk_84 |
| <https://en.wikipedia.org/wiki/McDonnell_Douglas_F-15_Eagle> | aircraft/4674_f_15c_eagle |
| <https://en.wikipedia.org/wiki/Mech_radar> | sensors/slot_back_n001, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Mikoyan_MiG-29> | aircraft/842_fulcrum_a |
| <https://en.wikipedia.org/wiki/Mikoyan_MiG-31> | aircraft/15_foxhound |
| <https://en.wikipedia.org/wiki/Military_call_sign> | GR-098 |
| <https://en.wikipedia.org/wiki/Nagara-class_cruiser> | ships/nagara_1942 |
| <https://en.wikipedia.org/wiki/Nagato-class_battleship> | ships/nagato_1941 |
| <https://en.wikipedia.org/wiki/Nanuchka-class_corvette> | tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Natya-class_minesweeper> | ships/999000307_natya_project_266m |
| <https://en.wikipedia.org/wiki/Naval_Air_Station_Keflavik> | facilities/keflavik |
| <https://en.wikipedia.org/wiki/Naval_task_force> | GR-098 |
| <https://en.wikipedia.org/wiki/New_Orleans-class_cruiser> | ships/new_orleans_1942 |
| <https://en.wikipedia.org/wiki/Nimitz-class_aircraft_carrier> | ships/nimitz_class_nimitz_1987 |
| <https://en.wikipedia.org/wiki/North_Carolina-class_battleship> | ships/north_carolina_1942 |
| <https://en.wikipedia.org/wiki/Northrop_Grumman_EA-6B_Prowler> | aircraft/999000453_ea_6b_prowler |
| <https://en.wikipedia.org/wiki/Northrop_Grumman_MQ-4C_Triton> | aircraft/999000098_mq4c_triton, sensors/an_zpy_3 |
| <https://en.wikipedia.org/wiki/Northrop_Grumman_MQ-8_Fire_Scout> | aircraft/999000096_mq8b_fire_scout, sensors/brite_star_ii |
| <https://en.wikipedia.org/wiki/Northrop_Grumman_RQ-4_Global_Hawk> | aircraft/999000098_mq4c_triton |
| <https://en.wikipedia.org/wiki/P-270_Moskit> | weapons/999000076_p_270_moskit |
| <https://en.wikipedia.org/wiki/PL-12> | weapons/999000261_pl_12 |
| <https://en.wikipedia.org/wiki/PL-8_(missile)> | weapons/999000262_pl_8b |
| <https://en.wikipedia.org/wiki/Porter-class_destroyer> | ships/porter_1942 |
| <https://en.wikipedia.org/wiki/Portland-class_cruiser> | ships/portland_1942 |
| <https://en.wikipedia.org/wiki/R-77> | weapons/999000263_r_77_1_adder |
| <https://en.wikipedia.org/wiki/RAF_Kinloss> | facilities/kinloss |
| <https://en.wikipedia.org/wiki/RAF_Lossiemouth> | facilities/lossiemouth |
| <https://en.wikipedia.org/wiki/RBK-500> | weapons/999000297_rbk_500 |
| <https://en.wikipedia.org/wiki/RBU-1000> | weapons/999000077_rgb_10_salvo |
| <https://en.wikipedia.org/wiki/RIM-7_Sea_Sparrow> | sensors/mk95_nssm, weapons/999000120_rim_7m_sea_sparrow |
| <https://en.wikipedia.org/wiki/RK-55> | weapons/1115_ss_n_21a_sampson_s_10_granat_nuclear |
| <https://en.wikipedia.org/wiki/RUM-139_VL-ASROC> | weapons/999000243_rum_139_vla |
| <https://en.wikipedia.org/wiki/Richelieu-class_battleship> | ships/richelieu_1940 |
| <https://en.wikipedia.org/wiki/S-125_Neva/Pechora> | weapons/999000287_sa_3b_goa |
| <https://en.wikipedia.org/wiki/S-5_rocket> | weapons/999000450_s_5 |
| <https://en.wikipedia.org/wiki/S-8_(rocket)> | weapons/999000299_s_8 |
| <https://en.wikipedia.org/wiki/SC50_bomb> | weapons/999000451_sc_50 |
| <https://en.wikipedia.org/wiki/SK_radar> | sensors/sk_radar_wwii |
| <https://en.wikipedia.org/wiki/Scharnhorst-class_battleship> | ships/scharnhorst_1943 |
| <https://en.wikipedia.org/wiki/Seetakt> | docs/NORWAY_1940_CATALOG.md, sensors/fumo_22_seetakt, sensors/fumo_23_seetakt, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Sendai-class_cruiser> | ships/sendai_1942 |
| <https://en.wikipedia.org/wiki/Severomorsk-1> | facilities/severomorsk_1 |
| <https://en.wikipedia.org/wiki/Shenyang_J-11> | aircraft/999000270_j_11b, sensors/j_11b_warning_receiver, sensors/type_1493, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Shenyang_J-15> | aircraft/999000271_j_15 |
| <https://en.wikipedia.org/wiki/Shiratsuyu-class_destroyer> | ships/shiratsuyu_1942 |
| <https://en.wikipedia.org/wiki/Shonguy> | facilities/shonguy |
| <https://en.wikipedia.org/wiki/Short_Sunderland> | aircraft/999000232_sunderland_1941, aircraft/999000564_sunderland_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://en.wikipedia.org/wiki/Sikorsky_SH-3_Sea_King> | aircraft/7_sh_3h_sea_king |
| <https://en.wikipedia.org/wiki/Sikorsky_SH-60_Seahawk> | aircraft/7542_sh60b_seahawk |
| <https://en.wikipedia.org/wiki/Sims-class_destroyer> | ships/sims_1942 |
| <https://en.wikipedia.org/wiki/Slava-class_cruiser> | GR-036 |
| <https://en.wikipedia.org/wiki/South_Dakota-class_battleship_(1939)> | ships/south_dakota_1942 |
| <https://en.wikipedia.org/wiki/Soviet_frigate_Doblestnyy> | sensors/mr_310_angara, ships/krivak_i_project_1135 |
| <https://en.wikipedia.org/wiki/Sovremenny-class_destroyer> | GR-036, ships/sovremenny_project_956 |
| <https://en.wikipedia.org/wiki/Stavanger_Airport> | facilities/sola_1940 |
| <https://en.wikipedia.org/wiki/Stornoway_Airport> | facilities/stornoway |
| <https://en.wikipedia.org/wiki/Sukhoi_Su-27> | aircraft/2156_flanker_b |
| <https://en.wikipedia.org/wiki/Sukhoi_Su-35> | aircraft/999000273_su_35s, sensors/l_150_pastel |
| <https://en.wikipedia.org/wiki/Supermarine_Walrus> | aircraft/999000230_walrus, aircraft/999000541_walrus_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://en.wikipedia.org/wiki/Takao-class_cruiser> | ships/takao_1942 |
| <https://en.wikipedia.org/wiki/Thrust-specific_fuel_consumption> | aircraft/999000098_mq4c_triton, aircraft/999000117_kc135r_stratotanker, aircraft/999000281_generic_airliner, aircraft/999000282_generic_wide_body_airliner |
| <https://en.wikipedia.org/wiki/Tomahawk_missile> | weapons/999000234_rgm_109b_tasm, weapons/999000235_rgm_109c_tlam_c |
| <https://en.wikipedia.org/wiki/Tor_missile_system> | sensors/cross_sword_3r95, weapons/999000074_9m330_kinzhal |
| <https://en.wikipedia.org/wiki/Tribal-class_destroyer_(1936)> | docs/NORWAY_1940_CATALOG.md, ships/tribal_1940, ships/tribal_1941, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Trondheim_Airport> | facilities/vaernes_1940 |
| <https://en.wikipedia.org/wiki/Tupolev_Tu-16> | aircraft/999000455_badger_j |
| <https://en.wikipedia.org/wiki/Tupolev_Tu-22M> | aircraft/999000248_backfire_c, sensors/down_beat_pna |
| <https://en.wikipedia.org/wiki/Type_052D_destroyer> | GR-036, sensors/nrj_6a, sensors/sjd_9, sensors/sjg_311, ships/type_052d_luyang_iii |
| <https://en.wikipedia.org/wiki/Type_054A_frigate> | GR-036, sensors/h_sjg_206, sensors/hz_100, sensors/rm_1290, ships/type_054a_jiangkai_ii, weapons/999000084_yu_8, weapons/999000088_type_726_chaff |
| <https://en.wikipedia.org/wiki/Type_1934_destroyers> | docs/NORWAY_1940_CATALOG.md, ships/type_1934_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Type_1936_destroyers> | docs/NORWAY_1940_CATALOG.md, ships/type_1936_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Type_205_submarine> | GR-037 |
| <https://en.wikipedia.org/wiki/Type_209_submarine> | GR-037 |
| <https://en.wikipedia.org/wiki/Type_344_radar> | sensors/type_344 |
| <https://en.wikipedia.org/wiki/Type_346_radar> | sensors/type_346a |
| <https://en.wikipedia.org/wiki/Type_364_radar> | sensors/type_364, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Type_366_radar> | sensors/band_stand_mineral, sensors/band_stand_mineral_passive |
| <https://en.wikipedia.org/wiki/Type_382_radar> | sensors/type_382 |
| <https://en.wikipedia.org/wiki/Type_53_torpedo> | weapons/999000094_53_65k |
| <https://en.wikipedia.org/wiki/Type_730_CIWS> | weapons/999000087_type_730 |
| <https://en.wikipedia.org/wiki/Type_IXA_submarine> | ships/type_ixa_1940, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/USS_Helena_(CL-50)> | ships/helena_1942 |
| <https://en.wikipedia.org/wiki/Udaloy-class_destroyer> | sensors/top_plate_fregat_ma, ships/udaloy_project_1155 |
| <https://en.wikipedia.org/wiki/Vágar_Airport> | facilities/vagar |
| <https://en.wikipedia.org/wiki/YJ-18> | weapons/999000082_yj_18a, weapons/999000250_kalibr_3m54, weapons/999000252_club_3m54e, weapons/999000253_club_3m54e1 |
| <https://en.wikipedia.org/wiki/YJ-83> | weapons/999000081_yj_83 |
| <https://en.wikipedia.org/wiki/Yakovlev_Yak-38> | aircraft/999000126_yak_38m_forger_a |
| <https://en.wikipedia.org/wiki/Yamato-class_battleship> | ships/yamato_1942 |
| <https://en.wikipedia.org/wiki/Yu-7_torpedo> | weapons/999000083_yu_7 |
| <https://en.wikipedia.org/wiki/Zaslon> | sensors/flash_dance, tools/data/public_facts.json |
| <https://en.wikipedia.org/wiki/Zuni_(rocket)> | weapons/999000298_zuni |
| <https://en.wikipedia.org/wiki/Ørland_Main_Air_Station> | facilities/orland |

</details>

<details><summary>navweaps.com (78)</summary>

| Page | Used by |
|---|---|
| <http://www.navweaps.com/Weapons/WNBR_14-45_mk7.php> | tools/data/public_facts.json, weapons/999000131_14in_45_mk7_quad, weapons/999000132_14in_45_mk7_twin |
| <http://www.navweaps.com/Weapons/WNBR_15-42_mk1.php> | tools/data/public_facts.json, weapons/999000133_15in_42_mk1 |
| <http://www.navweaps.com/Weapons/WNBR_4-45_mk16.php> | tools/data/public_facts.json, weapons/999000135_4in_45_mk16 |
| <http://www.navweaps.com/Weapons/WNBR_47-45_mk9.php> | tools/data/public_facts.json, weapons/999000190_4_7in_45_mk12 |
| <http://www.navweaps.com/Weapons/WNBR_525-50_mk1.php> | tools/data/public_facts.json, weapons/999000134_5_25in_50_mk1 |
| <http://www.navweaps.com/Weapons/WNBR_6-50_mk23.php> | tools/data/public_facts.json, weapons/999000189_6in_50_mk23 |
| <http://www.navweaps.com/Weapons/WNBR_8-50_mk8.php> | tools/data/public_facts.json, weapons/999000226_8in_50_mk8 |
| <http://www.navweaps.com/Weapons/WNBR_Radar.php> | sensors/type_284_radar |
| <http://www.navweaps.com/Weapons/WNFR_13-50_m1931.php> | tools/data/public_facts.json, weapons/999000136_330mm_50_m1931 |
| <http://www.navweaps.com/Weapons/WNFR_15-45_m1935.php> | tools/data/public_facts.json, weapons/999000137_380mm_45_m1935 |
| <http://www.navweaps.com/Weapons/WNFR_39-45_m1930.php> | tools/data/public_facts.json, weapons/999000141_100mm_45_m1930 |
| <http://www.navweaps.com/Weapons/WNFR_51-45_m1932.php> | tools/data/public_facts.json, weapons/999000138_130mm_45_m1932_quad, weapons/999000139_130mm_45_m1932_twin |
| <http://www.navweaps.com/Weapons/WNFR_6-55_m1930.php> | tools/data/public_facts.json, weapons/999000140_152mm_55_m1930 |
| <http://www.navweaps.com/Weapons/WNGER_11-545_skc34.php> | tools/data/public_facts.json, weapons/999000142_28cm_54_5_skc34 |
| <http://www.navweaps.com/Weapons/WNGER_15-52_skc34.php> | tools/data/public_facts.json, weapons/999000143_38cm_52_skc34 |
| <http://www.navweaps.com/Weapons/WNGER_41-65_skc33.php> | tools/data/public_facts.json, weapons/999000146_10_5cm_65_skc33 |
| <http://www.navweaps.com/Weapons/WNGER_59-55_skc28.php> | tools/data/public_facts.json, weapons/999000144_15cm_55_skc28 |
| <http://www.navweaps.com/Weapons/WNGER_8-60_skc34.php> | tools/data/public_facts.json, weapons/999000145_20_3cm_60_skc34 |
| <http://www.navweaps.com/Weapons/WNIT_126-44_m1934.php> | tools/data/public_facts.json, weapons/999000147_320mm_44_m1934_triple, weapons/999000148_320mm_44_m1934_twin |
| <http://www.navweaps.com/Weapons/WNIT_15-50_m1934.php> | tools/data/public_facts.json, weapons/999000149_381mm_50_m1934 |
| <http://www.navweaps.com/Weapons/WNIT_35-50_m1939.php> | tools/data/public_facts.json, weapons/999000152_90mm_50_m1939 |
| <http://www.navweaps.com/Weapons/WNIT_47-50_m1926.php> | tools/data/public_facts.json, weapons/999000151_120mm_50_m1933 |
| <http://www.navweaps.com/Weapons/WNIT_6-55_m1936.php> | tools/data/public_facts.json, weapons/999000150_152mm_55_m1936 |
| <http://www.navweaps.com/Weapons/WNJAP_14-45_t41.php> | tools/data/public_facts.json, weapons/999000155_36cm_45_41st_year |
| <http://www.navweaps.com/Weapons/WNJAP_161-45_3ns.php> | tools/data/public_facts.json, weapons/999000154_41cm_45_3rd_year |
| <http://www.navweaps.com/Weapons/WNJAP_18-45_t94.php> | tools/data/public_facts.json, weapons/999000153_46cm_45_type_94 |
| <http://www.navweaps.com/Weapons/WNJAP_39-65_t98.php> | tools/data/public_facts.json, weapons/999000193_10cm_65_type_98 |
| <http://www.navweaps.com/Weapons/WNJAP_5-40_t89.php> | tools/data/public_facts.json, weapons/999000160_12_7cm_40_type_89 |
| <http://www.navweaps.com/Weapons/WNJAP_5-50_3ns.php> | tools/data/public_facts.json, weapons/999000191_12_7cm_50_3rd_year_twin, weapons/999000192_12_7cm_50_3rd_year_single |
| <http://www.navweaps.com/Weapons/WNJAP_55-50_3ns.php> | tools/data/public_facts.json, weapons/999000159_14cm_50_3rd_year |
| <http://www.navweaps.com/Weapons/WNJAP_6-50_t41.php> | tools/data/public_facts.json, weapons/999000158_15cm_50_41st_year |
| <http://www.navweaps.com/Weapons/WNJAP_61-60_3ns.php> | tools/data/public_facts.json, weapons/999000157_15_5cm_60_3rd_year |
| <http://www.navweaps.com/Weapons/WNJAP_8-50_3ns.php> | tools/data/public_facts.json, weapons/999000156_20cm_50_3rd_year_no2 |
| <http://www.navweaps.com/Weapons/WNUS_16-45_mk6.php> | tools/data/public_facts.json, weapons/999000130_16in_45_mk6 |
| <http://www.navweaps.com/Weapons/WNUS_16-50_mk7.php> | tools/data/public_facts.json |
| <http://www.navweaps.com/Weapons/WNUS_2cm-70_mk234.php> | tools/data/public_facts.json, weapons/999000237_20mm_70_oerlikon |
| <http://www.navweaps.com/Weapons/WNUS_4cm-56_mk12.php> | tools/data/public_facts.json, weapons/999000236_40mm_56_bofors_quad |
| <http://www.navweaps.com/Weapons/WNUS_5-25_mk10.php> | tools/data/public_facts.json, weapons/999000186_5in_25_mk10 |
| <http://www.navweaps.com/Weapons/WNUS_5-38_mk12.php> | tools/data/public_facts.json, weapons/999000185_5in_38_mk12_single |
| <http://www.navweaps.com/Weapons/WNUS_5-54_mk45.php> | tools/data/public_facts.json, weapons/999000242_5in_54_mk45 |
| <http://www.navweaps.com/Weapons/WNUS_6-47_mk16.php> | tools/data/public_facts.json, weapons/999000187_6in_47_mk16 |
| <http://www.navweaps.com/Weapons/WNUS_8-55_mk9.php> | tools/data/public_facts.json, weapons/999000188_8in_55_mk9 |
| <http://www.navweaps.com/Weapons/WNUS_Radar_WWII.php> | sensors/mk3_fire_control_radar, sensors/mk4_fire_control_radar, sensors/mk8_fire_control_radar, sensors/sg_radar_wwii |
| <http://www.navweaps.com/Weapons/WTBR_PreWWII.php> | tools/data/public_facts.json, weapons/999000224_mark_iv_torpedo, weapons/999000227_mark_vii |
| <http://www.navweaps.com/Weapons/WTBR_WWII.php> | weapons/999000222_mark_ix_torpedo, weapons/999000223_mark_ix2_torpedo |
| <http://www.navweaps.com/Weapons/WTGER_WWII.php> | weapons/999000225_g7a_torpedo |
| <http://www.navweaps.com/Weapons/WTJAP_PreWWII.php> | weapons/999000220_type_90_torpedo, weapons/999000221_8th_year_type_torpedo |
| <http://www.navweaps.com/Weapons/WTJAP_WWII.php> | weapons/999000219_type_93_torpedo |
| <http://www.navweaps.com/Weapons/WTUS_WWII.php> | weapons/999000218_mk15_torpedo |
| <https://navweaps.com/Weapons/WAMGER_ASW.php> | docs/NORWAY_1940_CATALOG.md |
| <https://navweaps.com/Weapons/WAMRussian_Mines.php> | weapons/999000302_amd_2_500, weapons/999000303_m_08_mine |
| <https://navweaps.com/Weapons/WNGER_Radar.php> | docs/NORWAY_1940_CATALOG.md, sensors/fumo_22_seetakt |
| <https://navweaps.com/Weapons/WNNOR_83-44_EOC.php> | docs/NORWAY_1940_CATALOG.md |
| <https://navweaps.com/Weapons/WTUS_PostWWII.php> | weapons/999000311_mk_67_slmm |
| <https://www.navweaps.com/Weapons/WAMBR_ASW.php> | docs/NORWAY_1940_CATALOG.md |
| <https://www.navweaps.com/Weapons/WAMBR_Mines.php> | weapons/999000573_mk_xvii_mine |
| <https://www.navweaps.com/Weapons/WAMGER_Mines.php> | weapons/999000305_emc_mine |
| <https://www.navweaps.com/Weapons/WAMUS_Mines.php> | weapons/999000300_mk_52_mod_5, weapons/999000301_mk_6_mine |
| <https://www.navweaps.com/Weapons/WNBR_16-45_mk1.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000523_16in_45_mk1_triple |
| <https://www.navweaps.com/Weapons/WNBR_3-40_mk1.php> | tools/data/public_facts.json, weapons/999000579_76mm_40_armstrong_n_single |
| <https://www.navweaps.com/Weapons/WNBR_4-45_mk5.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000522_4in_45_mk5_single |
| <https://www.navweaps.com/Weapons/WNBR_4-45_mk9.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000521_4in_45_mk9_triple |
| <https://www.navweaps.com/Weapons/WNBR_45-45_mk1.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000511_4_5in_45_mk1_3 |
| <https://www.navweaps.com/Weapons/WNBR_47-40_mk8.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000525_4_7in_40_mk8_single |
| <https://www.navweaps.com/Weapons/WNBR_47-45_mk9.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000512_4_7in_45_mk9_single |
| <https://www.navweaps.com/Weapons/WNBR_6-45_mk12.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000514_6in_45_mk12_single |
| <https://www.navweaps.com/Weapons/WNBR_6-50_mk22.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000524_6in_50_mk22_twin |
| <https://www.navweaps.com/Weapons/WNBR_6-50_mk23.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000526_6in_50_mk23_twin |
| <https://www.navweaps.com/Weapons/WNGER_11-52_skc28.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000527_28cm_52_skc28_triple |
| <https://www.navweaps.com/Weapons/WNGER_5-45_skc34.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000513_12_7cm_45_skc34 |
| <https://www.navweaps.com/Weapons/WNGER_59-55_skc28.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000517_15cm_55_skc28_single |
| <https://www.navweaps.com/Weapons/WNGER_59-60_skc25.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000515_15cm_60_skc25 |
| <https://www.navweaps.com/Weapons/WNGER_88mm-76_skc32.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000516_8_8cm_76_skc32 |
| <https://www.navweaps.com/Weapons/WNGER_88mm-78_skc31.php> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000528_8_8cm_78_skc31_twin |
| <https://www.navweaps.com/Weapons/WNNOR_39-40_Bofors.php> | tools/data/public_facts.json, weapons/999000580_100mm_40_bofors_single |
| <https://www.navweaps.com/Weapons/WNUS_4cm-56_mk12.php> | tools/data/public_facts.json, weapons/999000581_40mm_56_bofors_single |
| <https://www.navweaps.com/Weapons/WTBR_WWII.php> | tools/data/public_facts.json, weapons/999000536_mark_xii_air_torpedo, weapons/999000574_mark_viii_early |
| <https://www.navweaps.com/Weapons/WTRussian_post-WWII.php> | weapons/999000038_vtt_1_strizh |

</details>

<details><summary>cmo-db.com (74)</summary>

| Page | Used by |
|---|---|
| <https://cmo-db.com/en/cmo/aircraft/1808> | aircraft/1808_ka25bsh_hormone_a |
| <https://cmo-db.com/en/cmo/aircraft/7542> | aircraft/7542_sh60b_seahawk |
| <https://cmo-db.com/en/cmo/sensor/1067> | sensors/kirov_1067 |
| <https://cmo-db.com/en/cmo/sensor/1108> | sensors/kirov_1108 |
| <https://cmo-db.com/en/cmo/sensor/1146> | sensors/an_brd_7 |
| <https://cmo-db.com/en/cmo/sensor/1161> | sensors/kirov_1161 |
| <https://cmo-db.com/en/cmo/sensor/1286> | sensors/kirov_1286 |
| <https://cmo-db.com/en/cmo/sensor/1362> | sensors/bull_nose_mgk_335 |
| <https://cmo-db.com/en/cmo/sensor/1363> | sensors/mg_332_titan_2t |
| <https://cmo-db.com/en/cmo/sensor/1380> | sensors/an_sqs_56 |
| <https://cmo-db.com/en/cmo/sensor/1473> | sensors/kirov_1473 |
| <https://cmo-db.com/en/cmo/sensor/1478> | sensors/kirov_1478 |
| <https://cmo-db.com/en/cmo/sensor/1502> | sensors/park_lamp |
| <https://cmo-db.com/en/cmo/sensor/1530> | sensors/an_tb_29a |
| <https://cmo-db.com/en/cmo/sensor/1532> | sensors/an_tb_34 |
| <https://cmo-db.com/en/cmo/sensor/1550> | sensors/kirov_1550 |
| <https://cmo-db.com/en/cmo/sensor/1581> | sensors/palm_frond_mr_212 |
| <https://cmo-db.com/en/cmo/sensor/1658> | sensors/an_wlr_10 |
| <https://cmo-db.com/en/cmo/sensor/1663> | sensors/an_bqs_15 |
| <https://cmo-db.com/en/cmo/sensor/1949> | sensors/bell_shroud |
| <https://cmo-db.com/en/cmo/sensor/1951> | sensors/bell_squat |
| <https://cmo-db.com/en/cmo/sensor/2394> | sensors/brick_pulp_mrp_21_zaliv_p |
| <https://cmo-db.com/en/cmo/sensor/2401> | sensors/an_bqq_10_arci |
| <https://cmo-db.com/en/cmo/sensor/271> | sensors/an_wlr_9a |
| <https://cmo-db.com/en/cmo/sensor/29> | sensors/mg_541_skat_1 |
| <https://cmo-db.com/en/cmo/sensor/301> | sensors/kirov_301 |
| <https://cmo-db.com/en/cmo/sensor/3301> | sensors/front_door_c_argon_1164 |
| <https://cmo-db.com/en/cmo/sensor/3304> | sensors/furuno_radar |
| <https://cmo-db.com/en/cmo/sensor/3331> | sensors/kirov_3331 |
| <https://cmo-db.com/en/cmo/sensor/3410> | sensors/kirov_3410 |
| <https://cmo-db.com/en/cmo/sensor/3423> | sensors/kirov_3423 |
| <https://cmo-db.com/en/cmo/sensor/3432> | sensors/snoop_tray_2_mrk_50_kaskad |
| <https://cmo-db.com/en/cmo/sensor/3591> | sensors/kirov_3591 |
| <https://cmo-db.com/en/cmo/sensor/3663> | sensors/kirov_3663 |
| <https://cmo-db.com/en/cmo/sensor/3673> | sensors/kirov_3673 |
| <https://cmo-db.com/en/cmo/sensor/3789> | sensors/head_net_c_mr_310u |
| <https://cmo-db.com/en/cmo/sensor/3857> | sensors/an_bld_1 |
| <https://cmo-db.com/en/cmo/sensor/3870> | sensors/an_wlr_8v6 |
| <https://cmo-db.com/en/cmo/sensor/4402> | sensors/generic_acoustic_intercept |
| <https://cmo-db.com/en/cmo/sensor/4538> | sensors/kirov_4538 |
| <https://cmo-db.com/en/cmo/sensor/4541> | sensors/mg_519_arfa_m |
| <https://cmo-db.com/en/cmo/sensor/4544> | sensors/mg_325_vega |
| <https://cmo-db.com/en/cmo/sensor/4572> | sensors/an_tb_16d |
| <https://cmo-db.com/en/cmo/sensor/4578> | sensors/an_sqr_19_tactas |
| <https://cmo-db.com/en/cmo/sensor/458> | sensors/mgk_500_skat_1 |
| <https://cmo-db.com/en/cmo/sensor/5009> | sensors/mpz_301_baza |
| <https://cmo-db.com/en/cmo/sensor/5843> | sensors/generic_submarine_periscope_optical |
| <https://cmo-db.com/en/cmo/sensor/5851> | sensors/generic_submarine_periscope_lltv |
| <https://cmo-db.com/en/cmo/sensor/5888> | sensors/type_18_periscope_optical |
| <https://cmo-db.com/en/cmo/sensor/6624> | sensors/tee_plinth |
| <https://cmo-db.com/en/cmo/sensor/6669> | sensors/tilt_pot |
| <https://cmo-db.com/en/cmo/sensor/970> | sensors/an_blq_10v2 |
| <https://cmo-db.com/en/cmo/sensor/991> | sensors/an_bps_15a |
| <https://cmo-db.com/en/cmo/ship/1169> | ships/iowa_class_1984 |
| <https://cmo-db.com/en/cmo/ship/153> | ships/kirov_project_1144_orlan |
| <https://cmo-db.com/en/cmo/ship/1769> | ships/oliver_hazard_perry_ffg7 |
| <https://cmo-db.com/en/cmo/ship/593> | sensors/top_dome_3r41_volna_internal, ships/slava_project_1164_atlant |
| <https://cmo-db.com/en/cmo/ship/664> | ships/krivak_i_project_1135 |
| <https://cmo-db.com/en/cmo/submarine/130> | ships/victor_iii_project_671rtmk, ships/victor_iii_project_671rtmk_granat, weapons/999000024_uset_80k_torpedo |
| <https://cmo-db.com/en/cmo/submarine/240> | ships/victor_iii_project_671rtmk_granat |
| <https://cmo-db.com/en/cmo/submarine/301> | weapons/999000025_mk48_mod_7_adcap_cbass |
| <https://cmo-db.com/en/cmo/submarine/685> | ships/improved_los_angeles_class |
| <https://cmo-db.com/en/cmo/weapon/109> | weapons/109_ss_n_19_shipwreck_p_700_granit |
| <https://cmo-db.com/en/cmo/weapon/1115> | weapons/1115_ss_n_21a_sampson_s_10_granat_nuclear |
| <https://cmo-db.com/en/cmo/weapon/1136> | weapons/1136_85ru_metel_ss_n_14_silex_dual_role, weapons/1468_at_3_umgt_1_orlan |
| <https://cmo-db.com/en/cmo/weapon/114> | weapons/114_mg_74 |
| <https://cmo-db.com/en/cmo/weapon/128> | weapons/128_adc_mk2_mod_1_torpedo_decoy |
| <https://cmo-db.com/en/cmo/weapon/1414> | weapons/1414_ak_130_twin_he_burst_2_rnds |
| <https://cmo-db.com/en/cmo/weapon/1674> | weapons/1674_sa_n_6a_grumble_5r55rm |
| <https://cmo-db.com/en/cmo/weapon/1680> | weapons/1680_65_76_kit_wh |
| <https://cmo-db.com/en/cmo/weapon/2459> | weapons/2459_adc_mk4_mod_0_sonar_jammer |
| <https://cmo-db.com/en/cmo/weapon/411> | weapons/410_at_2um_torpedo_payload, weapons/411_ss_n_14_silex_84r_at_2um |
| <https://cmo-db.com/en/cmo/weapon/611> | weapons/611_set_65m_enot_2_nato_et_80a_76 |
| <https://cmo-db.com/en/cmo/weapon/page/37> | weapons/3624_sa_n_8_gremlin_9m36, weapons/3698_sa_n_4b_gecko_9m33m3 |

</details>

<details><summary>commons.wikimedia.org (52)</summary>

| Page | Used by |
|---|---|
| <https://commons.wikimedia.org/wiki/File:15_Blackburn_Skua,_Bristol_Perseus_(15650612347).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Blackburn_Roc.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Blenheim_-_RIAT_2015_(19998104414).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Bod%C3%B8_lufthavn.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Bundesarchiv_Bild_101I-343-0694-21,_Belgien-Frankreich,_Flugzeug_Heinkel_He_111.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Bundesarchiv_Bild_101I-363-2258-11,_Flugzeug_Junkers_Ju_88_(cropped).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Bundesarchiv_Bild_101I-377-2801-013,_Flugzeug_Messerschmitt_Me_110.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Bundesarchiv_Bild_101I-662-6659-37,_Flugzeug_Messerschmitt_Me_109.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Bundesarchiv_Bild_146-1978-043-02,_Focke-Wulf_Fw_200_C_Condor.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Bundesarchiv_DVM_10_Bild-23-63-24,_Schwerer_Kreuzer_%22Admiral_Hipper%22.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Bundesarchiv_DVM_10_Bild-23-63-25,_Zerst%C3%B6rer_%22Richard_Beitzen%22.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Bundesarchiv_DVM_10_Bild-23-63-35,_Leichter_Kreuzer_der_%22K-Klasse%22.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:C-141B_Starlifter_at_Bardufoss.JPEG> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Dornier_Do_18_ExCC.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Douglas_DT-2_taking_off_from_USS_Langley_(CV-1)_on_2_April_1925_(NH_93180).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:ENZV_Aerial_2011.JPG> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Fokker_C.V-E_van_de_schweizerischen_Fliegertruppe_2161_027164.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Fornebu_aerial_photo.jpeg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:German_cruiser_Deutschland_in_1935.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Gloster_Gladiator_7985K.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Ark_Royal_h79167.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Bermuda_aircraft_(cropped).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Furious-15.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Galatea_AWM_302395.jpeg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Glorious_FL22991.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Hasty.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Renown_in_1920_(9916489503607636).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Rodney_after_refitting_at_Liverpool.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Shark.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Triton.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Valiant_(1914).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HMS_Warspite,_Indian_Ocean_1942.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HNoMS_Draug_in_the_UK,_1940.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HNoMS_Fr%C3%B8ya.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HNoMS_Otra_(1939).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:HNoMS_Sleipner_(1937).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Hawker_Hurricane_I_%27R4118_UP-W%27_(G-HUPW)_(41455530471).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Heinkel_He_115_Finland_Air_Force.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Junkers_Ju_87Ds_in_flight_Oct_1943.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:KRS_Approach_RWY04.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Paul_Jakobi.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Photograph_of_the_HMS_Aurora_-_DPLA_-_3f99bee6ea3de0f696b79ef86e62631d.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Renown-7.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Shoreham_Airshow_2013_(9700275620).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Short_Sunderland_Mk_V_ExCC.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Skatt%C3%B8ra_1940-05-28.png> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:The_Royal_Navy_during_the_Second_World_War_A11792_(cropped).jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:U37_Lorient_1940.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:U_52.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Vaernes2016.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Warnem%C3%BCnde_Handelsschiff_(01)_2006-09-21.JPG> | docs/NORWAY_1940_IMAGE_AUDIT.md |
| <https://commons.wikimedia.org/wiki/File:Z21_Wilhelm_Heidkamp_-_NH_83980.jpg> | docs/NORWAY_1940_IMAGE_AUDIT.md |

</details>

<details><summary>cmano-db.com (46)</summary>

| Page | Used by |
|---|---|
| <https://cmano-db.com/aircraft/10/> | aircraft/10_f_14a_tomcat |
| <https://cmano-db.com/aircraft/149/> | aircraft/149_p_3c_orion |
| <https://cmano-db.com/aircraft/15/> | aircraft/15_foxhound |
| <https://cmano-db.com/aircraft/2156/> | aircraft/2156_flanker_b |
| <https://cmano-db.com/aircraft/4674/> | aircraft/4674_f_15c_eagle |
| <https://cmano-db.com/aircraft/5/> | aircraft/5_may |
| <https://cmano-db.com/aircraft/7/> | aircraft/7_sh_3h_sea_king |
| <https://cmano-db.com/aircraft/842/> | aircraft/842_fulcrum_a |
| <https://cmano-db.com/sensor/1493/> | sensors/an_aps_115 |
| <https://cmano-db.com/sensor/1522/> | sensors/an_alr_66av3 |
| <https://cmano-db.com/sensor/1606/> | sensors/an_sps_67v1 |
| <https://cmano-db.com/sensor/2003/> | sensors/an_awg_9 |
| <https://cmano-db.com/sensor/2397/> | sensors/vgs_3_ros_v |
| <https://cmano-db.com/sensor/264/> | sensors/tall_king_c |
| <https://cmano-db.com/sensor/2750/> | sensors/spo_10 |
| <https://cmano-db.com/sensor/2874/> | sensors/an_alr_45 |
| <https://cmano-db.com/sensor/2914/> | sensors/slot_back_n019 |
| <https://cmano-db.com/sensor/2937/> | sensors/an_aqs_13b |
| <https://cmano-db.com/sensor/2943/> | sensors/spo_15 |
| <https://cmano-db.com/sensor/3161/> | sensors/an_tps_43 |
| <https://cmano-db.com/sensor/4854/> | sensors/an_alr_54 |
| <https://cmano-db.com/sensor/622/> | sensors/slot_back_n001 |
| <https://cmano-db.com/sensor/839/> | sensors/an_alr_56c |
| <https://cmano-db.com/sensor/867/> | sensors/wet_eye |
| <https://cmano-db.com/sensor/877/> | sensors/flash_dance |
| <https://cmano-db.com/sensor/927/> | sensors/an_apg_63 |
| <https://cmano-db.com/ship/1769/> | weapons/999000031_rim_66e6_sm_1mr_blk_vib |
| <https://cmano-db.com/ship/399/> | weapons/999000028_ak_100_frag |
| <https://cmano-db.com/ship/593/> | weapons/999000026_ak_630m_burst, weapons/999000029_tsp_47_chaff, weapons/999000030_tst_47_flare |
| <https://cmano-db.com/ship/664/> | weapons/999000027_ak_176_he_burst |
| <https://cmano-db.com/weapon/1357/> | weapons/1357_at_2m_torpedo |
| <https://cmano-db.com/weapon/1384/> | weapons/1384_aim_9m_sidewinder |
| <https://cmano-db.com/weapon/1400/> | weapons/1400_aim_7m_sparrow |
| <https://cmano-db.com/weapon/1747/> | weapons/1747_aa_9_amos |
| <https://cmano-db.com/weapon/1840/> | weapons/1840_agm_84d_harpoon_ic |
| <https://cmano-db.com/weapon/1896/> | weapons/1896_aa_11_archer |
| <https://cmano-db.com/weapon/1897/> | weapons/1897_aa_8_aphid |
| <https://cmano-db.com/weapon/1901/> | weapons/1901_aa_10a_alamo |
| <https://cmano-db.com/weapon/444/> | weapons/444_aim_54a_phoenix |
| <https://www.cmano-db.com/sensor/1575/> | sensors/an_slq_32v3_ecm |
| <https://www.cmano-db.com/sensor/1633/> | sensors/mk13_gfcs |
| <https://www.cmano-db.com/sensor/3473/> | sensors/an_sps_59_ln66lp |
| <https://www.cmano-db.com/sensor/3874/> | sensors/an_slq_32v3_esm |
| <https://www.cmano-db.com/sensor/5307/> | sensors/an_spg_53e_mk68_radar |
| <https://www.cmano-db.com/sensor/5308/> | sensors/an_spg_53e_mk68_visual |
| <https://www.cmano-db.com/ship/701/> | sensors/mk25_gfcs |

</details>

<details><summary>navypedia.org (14)</summary>

| Page | Used by |
|---|---|
| <https://navypedia.org/ships/germany/ger_cr_hipper.htm> | docs/NORWAY_1940_CATALOG.md, ships/admiral_hipper_1940, tools/data/public_facts.json |
| <https://navypedia.org/ships/russia/ru_es_grad_sviyazhsk.htm> | ships/buyan_m_project_21631 |
| <https://navypedia.org/ships/uk/brit_bb1_furious.htm> | docs/NORWAY_1940_CATALOG.md, ships/furious_1940, tools/data/public_facts.json |
| <https://navypedia.org/ships/uk/brit_bb1_nelson.htm> | docs/NORWAY_1940_CATALOG.md, ships/rodney_1940, tools/data/public_facts.json |
| <https://www.navypedia.org/ships/germany/ger_bb_scharnhorst.htm> | docs/NORWAY_1940_CATALOG.md, ships/scharnhorst_1940, tools/data/public_facts.json |
| <https://www.navypedia.org/ships/germany/ger_cr_deutschland.htm> | docs/NORWAY_1940_CATALOG.md, ships/lutzow_1940, tools/data/public_facts.json |
| <https://www.navypedia.org/ships/germany/ger_cr_konigsberg.htm> | docs/NORWAY_1940_CATALOG.md, ships/konigsberg_1940, tools/data/public_facts.json |
| <https://www.navypedia.org/ships/norway/no_dd_draug.htm> | docs/NORWAY_1940_CATALOG.md, ships/norway_draug_1940, tools/data/public_facts.json |
| <https://www.navypedia.org/ships/norway/no_dd_odin.htm> | docs/NORWAY_1940_CATALOG.md, ships/norway_odin_1940, tools/data/public_facts.json |
| <https://www.navypedia.org/ships/russia/ru_cv_kiev.htm> | tools/data/public_facts.json |
| <https://www.navypedia.org/ships/uk/brit_cr_arethusa.htm> | docs/NORWAY_1940_CATALOG.md, ships/arethusa_1940, ships/aurora_1940, tools/data/public_facts.json |
| <https://www.navypedia.org/ships/uk/brit_cv1_ark_royal.htm> | docs/NORWAY_1940_CATALOG.md, ships/ark_royal_1940, tools/data/public_facts.json |
| <https://www.navypedia.org/ships/uk/brit_cv1_courageous.htm> | docs/NORWAY_1940_CATALOG.md, ships/glorious_1940, tools/data/public_facts.json |
| <https://www.navypedia.org/ships/usa/us_bb_iowa.htm> | ships/iowa_class_1943 |

</details>

<details><summary>aerocorner.com (6)</summary>

| Page | Used by |
|---|---|
| <https://aerocorner.com/aircraft/b738> | aircraft/999000281_generic_airliner |
| <https://aerocorner.com/aircraft/boeing-777-300er/> | aircraft/999000282_generic_wide_body_airliner |
| <https://aerocorner.com/aircraft/f-18-super-hornet/> | aircraft/999000272_fa_18e_super_hornet |
| <https://aerocorner.com/aircraft/sikorsky-mh-53e-sea-dragon/> | aircraft/999000308_mh_53e_sea_dragon |
| <https://aerocorner.com/aircraft/sukhoi-su-35/> | aircraft/999000273_su_35s |
| <https://aerocorner.com/aircraft/yakovlev-yak-38/> | aircraft/999000126_yak_38m_forger_a |

</details>

<details><summary>github.com (6)</summary>

| Page | Used by |
|---|---|
| <https://github.com/OpenCPN/OpenCPN/blob/master/data/s57data/chartsymbols.xml> | GR-006 |
| <https://github.com/davidmegginson/ourairports-data> | tools/map_import/generate_air_use.py |
| <https://github.com/jpatokal/openflights/tree/master/data> | tools/map_import/generate_air_use.py |
| <https://github.com/newzealandpaul/Shipping-Lanes/tree/main/data> | tools/map_import/generate_sea_use.py |
| <https://github.com/nvkelso/natural-earth-vector/tree/v5.1.2/geojson> | tools/map_import/generate_reference.py |
| <https://github.com/spatialillusions/milsymbol> | GR-005 |

</details>

<details><summary>uboat.net (5)</summary>

| Page | Used by |
|---|---|
| <https://uboat.net/allies/merchants/ships/311.html> | docs/NORWAY_1940_CATALOG.md |
| <https://uboat.net/allies/warships/class.html?ID=97&navy=HMS> | ships/furious_1940 |
| <https://www.uboat.net/allies/warships/class.html?ID=55&navy=HMS> | ships/resolution_1940 |
| <https://www.uboat.net/allies/warships/class.html?ID=98&navy=HMS> | ships/glorious_1940 |
| <https://www.uboat.net/types/viib.htm> | ships/type_viib_1940, tools/data/public_facts.json |

</details>

<details><summary>warbirdsresourcegroup.org (4)</summary>

| Page | Used by |
|---|---|
| <https://www.warbirdsresourcegroup.org/AARG/swordfish.html> | aircraft/999000537_swordfish_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.warbirdsresourcegroup.org/LRG/luftwaffe_dornier_do18.html> | aircraft/999000560_do18d1_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.warbirdsresourcegroup.org/LRG/luftwaffe_messerschmitt_bf110_specifications_bf110c-4.html> | aircraft/999000548_bf110c_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.warbirdsresourcegroup.org/LRG/luftwaffe_ordnance_sc500.html> | tools/data/public_facts.json, weapons/999000571_sc500 |

</details>

<details><summary>Other sites (175)</summary>

| Page | Used by |
|---|---|
| <https://www.33squadronassociation.co.uk/documents/GlosterGladiator.pdf> | aircraft/999000545_gladiator_ii_1940, aircraft/999000555_norwegian_gladiator_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://admiraltytrilogy.com/simplot.php> | GR-005 |
| <https://www.admiraltytrilogy.com/cic/GameSupport/DP_Summary_25_Jun_14.pdf> | ships/improved_los_angeles_class, ships/iowa_class_1984, ships/kiev_project_1143, ships/kilo_project_877, ships/kirov_project_1144_orlan, ships/krivak_i_project_1135, ships/nimitz_class_nimitz_1987, ships/oliver_hazard_perry_ffg7, ships/slava_project_1164_atlant, ships/sovremenny_project_956, ships/type_052d_luyang_iii, ships/type_054a_jiangkai_ii, ships/udaloy_project_1155, ships/victor_iii_project_671rtmk, ships/victor_iii_project_671rtmk_granat, tools/data/public_facts.json |
| <https://aeropedia.com.au/content/messerschmitt-bf-110/> | aircraft/999000548_bf110c_1940, docs/NORWAY_1940_CATALOG.md, tools/data/norway_1940_aircraft_facts.json |
| <https://aerospaceweb.org/aircraft/fighter/f18ef> | aircraft/999000272_fa_18e_super_hornet |
| <https://www.aerospaceweb.org/aircraft/bomber/tu22m/> | aircraft/999000248_backfire_c |
| <https://www.af.mil/News/Article-Display/Article/104516/rq-4-global-hawk/> | aircraft/999000098_mq4c_triton |
| <https://airpages.ru/eng/lw/ju87r.shtml> | aircraft/999000551_ju87r2_1940, docs/NORWAY_1940_CATALOG.md, tools/data/norway_1940_aircraft_facts.json |
| <https://airpages.ru/eng/uk/glad.shtml> | aircraft/999000540_sea_gladiator_1940, aircraft/999000545_gladiator_ii_1940, aircraft/999000555_norwegian_gladiator_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://airwing.midway.org/acft/SH2.html> | aircraft/999000022_sh2f_seasprite_usn |
| <http://www.andrewerickson.com/wp-content/uploads/2017/09/China-Maritime-Study-3_Chinese-Mine-Warfare_Erickson-Goldstein-Murray_200906.pdf> | weapons/999000304_c_1_1000 |
| <https://armsnet.duckdns.org/equipment/77a2ddca-0d32-4778-f194-08de6e3c1543> | ships/sovremenny_project_956 |
| <https://www.armyrecognition.com/military-products/navy/weapons-systems/missiles/3m14-biryuza-ss-n-30a> | weapons/999000082_yj_18a, weapons/999000250_kalibr_3m54, weapons/999000251_kalibr_3m14, weapons/999000252_club_3m54e, weapons/999000253_club_3m54e1, weapons/999000254_club_3m14e |
| <https://asisbiz.com/il2/He-115/He-115.html> | aircraft/999000559_he115b1_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://asp.bibliotekservice.no/kunde/nlm/pdf177.pdf> | docs/NORWAY_1940_CATALOG.md |
| <https://asp.bibliotekservice.no/kunde/nlm/pdf179.pdf> | docs/NORWAY_1940_CATALOG.md |
| <https://www.atr-aircraft.com/wp-content/uploads/2020/07/Factsheets_-_ATR_72-600.pdf> | aircraft/999000283_generic_regional_airliner |
| <https://ausairpower.net/APA-Backfire.html> | aircraft/999000248_backfire_c |
| <https://www.avinor.no/globalassets/_konsern/miljo-lokal/miljorapporter/kristiansand-lufthavn-bm-3-2009.pdf> | facilities/kjevik_1940 |
| <https://www.baesystems.com/heritage/page/gloster-gladiator> | aircraft/999000540_sea_gladiator_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.baesystems.com/heritage/page/hawker-hurricane> | aircraft/999000546_hurricane_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.boeing.com/resources/boeingdotcom/features/innovation-quarterly/2023/10/IQ_2023_XLUUV_space_to_sea.pdf> | sensors/orca_forward_looking_sonar |
| <https://bombercommandmuseum.ca/bristol-blenheim-mk-iv/> | aircraft/999000565_blenheim_iv_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.britishaircraft.co.uk/aircraft/blackburn/roc/302/> | aircraft/999000539_roc_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.britishaircraft.co.uk/aircraft/bristol/blenheim/38/> | aircraft/999000565_blenheim_iv_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.britishaircraft.co.uk/aircraft/fairey/swordfish/68/> | aircraft/999000537_swordfish_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.canada.ca/en/air-force/services/aircraft/hawker-hurricane.html?wbdisable=true> | aircraft/999000546_hurricane_i_1940, docs/NORWAY_1940_CATALOG.md, tools/data/norway_1940_aircraft_facts.json |
| <https://www.cia.gov/readingroom/node/2062242> | GR-098 |
| <https://coast.noaa.gov/arcgis/rest/services/Hosted/DangerZonesRestrictedAreas/FeatureServer/0> | tools/map_import/generate_sea_use.py |
| <https://command-index.com> | docs/DATABASE_FORMULAS.md, sensors/an_apq_156, sensors/down_beat_pna, sensors/generic_sonar_flank_array, sensors/orca_forward_looking_sonar, sensors/rpb_2k_initsiativa, sensors/rpb_2km_initsiativa, sensors/top_sail_mr_600, ships/orca_xluuv |
| <https://command.matrixgames.com/?page_id=2697> | GR-034 |
| <https://command.matrixgames.com/?page_id=2920> | GR-034 |
| <https://command.matrixgames.com/?page_id=6041> | GR-001 |
| <https://www.corporatehistories.org.uk/pdf/MTS-2023.pdf> | ships/furious_1940 |
| <https://data.norge.no/nlod/en> | GR-091 |
| <https://www.defensemedianetwork.com/stories/chinas-eagle-strike-eight-anti-ship-cruise-missiles-the-yj-83-c803-and-the-family-tree/> | GR-036, weapons/999000081_yj_83 |
| <https://deriv.nls.uk/dcn23/1939/7130/193971305.23.pdf> | ships/furious_1940 |
| <https://designation-systems.net/dusrm/m-109.html> | weapons/999000234_rgm_109b_tasm, weapons/999000235_rgm_109c_tlam_c |
| <https://dic.academic.ru/dic.nsf/ruwiki/58271> | aircraft/5_may |
| <https://digital-commons.usnwc.edu/cgi/viewcontent.cgi?article=1429&context=nwc-review> | weapons/999000304_c_1_1000 |
| <https://dingeraviation.net/skuaroc/blackburn_roc.htm> | aircraft/999000539_roc_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://dingeraviation.net/skuaroc/blackburn_skua.htm> | aircraft/999000538_skua_ii_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://discmaster.textfiles.com/file/22568/GAMBLERCD29B.BIN/DATA.Z/WSCENEDT.HLP/WSCENEDT.pdf> | docs/SCENARIO_TOOLS_REVIEW.md |
| <https://discmaster.textfiles.com/view/22568/GAMBLERCD29B.BIN/README.TXT> | GR-034 |
| <https://doi.org/10.25921/fd45-gt74> | GR-046 |
| <https://www.dvidshub.net/image/9209945/sailors-and-aircrew-attached-light-helicopter-anti-submarine-squadron-47-conduct-hot-flight-refueling-sh-60b> | GR-055 |
| <https://encdirect.noaa.gov/theme_layers/data/shipping_lanes/shippinglanes.zip> | tools/map_import/generate_sea_use.py |
| <https://engineering.purdue.edu/~propulsi/propulsion/jets/tprops/t56.html> | aircraft/149_p_3c_orion |
| <https://erenow.org/ww/narrow-margin-battle-britain-rise-air-power-1930-1940/21.php> | aircraft/999000545_gladiator_ii_1940, aircraft/999000549_ju88a1_1940, aircraft/999000550_he111h3_1940, aircraft/999000555_norwegian_gladiator_1940, aircraft/999000561_fw200c1_1940, docs/NORWAY_1940_CATALOG.md, tools/data/norway_1940_aircraft_facts.json |
| <https://erfgoed.utrecht.nl/fileadmin/uploads/documenten/zz-erfgoed/publicaties/rapporten-archeologie/BrA28_Een_Duits_vliegtuiggraf_lowres_1_.pdf> | aircraft/999000549_ju88a1_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.esd.whs.mil/Portals/54/Documents/FOID/Reading%20Room/Joint_Staff/17-FR-1608_CJCSM_3150.29E.pdf> | GR-111 |
| <https://esp.fsvts.gov.ru/catalog/1113.en.html> | weapons/999000250_kalibr_3m54, weapons/999000251_kalibr_3m14, weapons/999000252_club_3m54e, weapons/999000253_club_3m54e1, weapons/999000254_club_3m14e |
| <https://everyspec.com/MIL-SPECS/MIL-SPECS-MIL-O/MIL-O-89102_13076/> | GR-006 |
| <https://everyspec.com/MIL-SPECS/MIL-SPECS-MIL-T/MIL-T-89101_26055/> | GR-006 |
| <https://www.forgottenairfields.com/airfield-fornebu-371.html> | facilities/fornebu_1940 |
| <https://www.forgottenairfields.com/airfield-skatteora-1148.html> | facilities/skattora_1940 |
| <https://forum.dcs.world/topic/38611-russian-radio-callsigns> | GR-098 |
| <https://ftp.matrixgames.com/pub/CommandModernOperations/CMO%20manual%20EBOOK.pdf> | GR-005, GR-028, GR-029, docs/SCENARIO_TOOLS_REVIEW.md |
| <https://www.generalstaff.org/NAF/Pt_I_1939-1940/940geal.pdf> | aircraft/999000547_bf109e_1940, aircraft/999000548_bf110c_1940, aircraft/999000550_he111h3_1940, aircraft/999000551_ju87r2_1940, docs/NORWAY_1940_CATALOG.md, facilities/sola_1940, facilities/vaernes_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.generalstaff.org/WW2/Hist_UK/RoyalAirForceMedicalServicesVol3.pdf> | docs/NORWAY_1940_CATALOG.md |
| <https://german-navy.de/kriegsmarine/ships/lightcruiser/konigsberg/tech.html> | ships/konigsberg_1940 |
| <https://gitlab.com/flightgear/fgdata/-/raw/next/Navaids/awy.dat.gz> | tools/map_import/generate_airways.py |
| <https://www.globalmilitary.net/aircraft/fa-18ef-super-hornet> | aircraft/999000272_fa_18e_super_hornet |
| <https://www.globalsecurity.org/military/systems/ship/systems/an-sps-49-variants.htm> | ships/oliver_hazard_perry_ffg7 |
| <https://www.globalsecurity.org/military/systems/ship/xluuv-specs-2.htm> | sensors/orca_forward_looking_sonar, ships/orca_xluuv |
| <https://www.globalsecurity.org/wmd/library/news/china/2025/06/china-250610-globaltimes03.htm> | GR-098 |
| <https://www.govinfo.gov/content/pkg/GOVPUB-D201-PURL-LPS106117/pdf/GOVPUB-D201-PURL-LPS106117.pdf> | aircraft/999000021_ka27pl_helix_a |
| <https://hansard.parliament.uk/lords/1940-05-02/debates/66334148-6229-41d9-9324-7de24ea5d8be/TheWarOperationsInnorway> | docs/NORWAY_1940_CATALOG.md |
| <https://harpgamer.com/harpforum/topic/2912-just-getting-started-some-questions/> | GR-034 |
| <https://hdl.handle.net/10945/36571> | GR-028 |
| <https://www.history.navy.mil/research/histories/naval-aviation-history/naval-aircraft/current-aircraft-inventory/ch-53d-sea-stallion.html> | aircraft/999000308_mh_53e_sea_dragon |
| <https://www.historyofwar.org/articles/weapons_HMS_Valiant.html> | docs/NORWAY_1940_CATALOG.md, ships/valiant_1940, tools/data/public_facts.json |
| <https://www.historyofwar.org/articles/weapons_short_sunderland_I.html> | aircraft/999000232_sunderland_1941, aircraft/999000564_sunderland_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://ibccdigitalarchive.lincoln.ac.uk/aircraft> | aircraft/999000537_swordfish_i_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.ibiblio.org/hyperwar/NHC/NewPDFs/USSR/USSR%20Battle%20Damage%20to%20Surface%20Ships%20WWII.pdf> | ships/repulse_1940 |
| <https://iho-ohi.github.io/S-102-Product-Specification/documents/2.2.0/document.pdf> | GR-006 |
| <https://informationtechniciantraining.tpub.com/14226/css/Radiotelephone-Call-Signs-50.htm> | GR-111 |
| <https://irp.fas.org/doddir/usaf/33-217.htm> | GR-111 |
| <https://www.jaermuseet.no/flyhistorisk/wp-content/uploads/sites/4/2015/09/Heinkel_He_115.pdf> | aircraft/999000558_he115n_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.janes.com/osint-insights/defence-news/planaf-j-15-fighters-seen-operating-from-lingshui-airbase-in-south-china-sea> | facilities/lingshui |
| <https://www.jcs.mil/Portals/36/Documents/Doctrine/Other_Pubs/ms_2525c.pdf> | GR-005 |
| <https://www.jcs.mil/Portals/36/Documents/Doctrine/Other_Pubs/ms_2525d.pdf> | GR-005 |
| <https://www.jcs.mil/portals/36/documents/doctrine/other_pubs/ms_2525d.pdf> | GR-005 |
| <https://kartaslov.ru/карта-знаний/Корабельная+ударная+группа> | GR-098 |
| <https://kartkatalog.geonorge.no/metadata/b7f89a26-75af-4ab8-9c78-8b232cfb4e5c> | tools/map_import/generate_sea_use.py |
| <https://www.kchf.ru/eng/ship/minewarfare/kovrovets.htm> | ships/999000307_natya_project_266m |
| <https://www.kchf.ru/eng/ship/minewarfare/zhukov.htm> | ships/999000307_natya_project_266m |
| <https://kystdatahuset.kystverket.no/ws/api/ais/> | tools/ais/shipping_traffic.py |
| <https://kystdatahuset.kystverket.no/ws/swagger/index.html> | GR-091 |
| <https://legacy.iho.int/iho_pubs/standard/S-52/S-52%20Edition%206.1.1%20-%20June%202015.pdf> | GR-006 |
| <https://www.luftfahrtmuseum-hannover.de/index.php/en/museum/modell-of-the-month/model-of-the-month-april-2018-messerschmitt-bf-109> | aircraft/999000547_bf109e_1940, docs/NORWAY_1940_CATALOG.md, tools/data/norway_1940_aircraft_facts.json |
| <https://www.luftfartsmuseum.no/militaere-fly/fokker-cvd> | aircraft/999000556_fokker_cvd_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.luftfartsmuseum.no/militaere-fly/gloster-gladiator> | aircraft/999000555_norwegian_gladiator_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://man.fas.org/dod-101/sys/ac/p-3.htm> | tools/data/public_facts.json |
| <https://man.fas.org/dod-101/sys/ship/bb-61.htm> | ships/iowa_class_1984 |
| <https://man.fas.org/dod-101/sys/ship/weaps/mk-67.htm> | weapons/999000311_mk_67_slmm |
| <https://maps.lib.utexas.edu/maps/onc/> | GR-006 |
| <http://www.matrixgames.com/forums/tm.asp?key=&m=1935806&mpage=1#1935806> | GR-028 |
| <https://www.matrixgames.com/amazon/PDF/CMO/CMO_manual_EBOOK.pdf> | GR-005 |
| <https://migflug.com/afterburner/aircraft/su-35-flanker-e/> | aircraft/999000273_su_35s |
| <https://www.militaryperiscope.com/weapons/electronics/naval-radars/owl-screech/overview/> | tools/data/public_facts.json |
| <https://miniaud.io/> | GR-077 |
| <https://missilethreat.csis.org/?p=2580> | tools/data/public_facts.json, weapons/999000245_rim_162_essm |
| <https://missilethreat.csis.org/defsys/sm-2/> | tools/data/public_facts.json |
| <https://missilethreat.csis.org/missile/ss-n-21/> | weapons/1115_ss_n_21a_sampson_s_10_granat_nuclear |
| <https://msi.nga.mil> | tools/map_import/generate_sea_use.py |
| <https://msi.nga.mil/api/publications/download?key=16693975%2FSFH00000%2FBowditch_Vol_1_LoRes.pdf&type=view> | GR-007 |
| <https://myownonpmirror.com/arms/russia/ru_mines.html> | weapons/999000312_pmr_2 |
| <https://myownonpmirror.com/ships/norway/no_dd_sleipner.html> | docs/NORWAY_1940_CATALOG.md, ships/norway_sleipner_1940, tools/data/public_facts.json |
| <https://naciscdn.org/naturalearth/10m/physical/ne_10m_land.zip> | maps/README.md |
| <https://nationalinterest.org/blog/buzz/us-navys-orca-drone-traveled-1000-miles-last-month-ps-081826> | ships/orca_xluuv |
| <https://www.nature.com/articles/143592c0> | ships/ark_royal_1940 |
| <https://www.navair.navy.mil/product/MQ-4C> | aircraft/999000098_mq4c_triton |
| <https://naval-encyclopedia.com/ww2/germany/1934a-type-destroyers.php> | docs/NORWAY_1940_CATALOG.md, ships/type_1934a_1940, tools/data/public_facts.json |
| <https://naval-encyclopedia.com/ww2/royal-norwegian-navy.php> | docs/NORWAY_1940_CATALOG.md, ships/norway_otra_1940, tools/data/public_facts.json |
| <https://www.naval-history.net/xDKWW2-4004-13APR01.htm> | docs/NORWAY_1940_CATALOG.md |
| <https://www.naval-technology.com/newsletters/chinas-type-052d-destroyer-backbone-of-the-plan> | sensors/ir_17 |
| <https://www.navalgazing.net/Fire-Control-Part-2> | tools/data/public_facts.json |
| <https://www.navy.mil/Resources/Fact-Files/Display-FactFiles/Article/2160446/mq-8b-fire-scout/> | aircraft/999000096_mq8b_fire_scout |
| <https://www.navy.mil/Resources/Fact-Files/Display-FactFiles/Article/2167975/ansps-67v-radar-set/> | tools/data/public_facts.json |
| <https://navyhistory.au/hms-renown-battle-cruiser-1916-1948/2/> | docs/NORWAY_1940_CATALOG.md, ships/renown_1940 |
| <https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/60s/60s_surface_elev_gtif/ETOPO_2022_v1_60s_N90W180_surface.tif> | maps/README.md |
| <https://nsip-documents.planninginspectorate.gov.uk/published-documents/TR010029-000214-TR010029_M25_j28_6.3_Environmental_Statement_Appendix_10.5_UXO_risk_map.pdf> | tools/data/public_facts.json, weapons/999000570_sc250 |
| <https://nuke.fas.org/guide/russia/bomber/as-4.htm> | aircraft/999000248_backfire_c, weapons/999000247_kh_22m |
| <https://opendatacommons.org/licenses/odbl/1-0/> | maps/README.md, tools/map_import/generate_air_use.py |
| <https://ows.emodnet-humanactivities.eu/wfs?SERVICE=WFS&VERSION=1.1.0&request=GetFeature> | tools/map_import/generate_sea_use.py |
| <https://pdf.sub.uni-hamburg.de/kitodo/PPN1699277745_19391020AB.pdf> | ships/resolution_1940 |
| <https://www.postgis.net/docs/ST_DistanceSphere.html> | GR-007 |
| <https://qantas.com/au/en/qantas-experience/onboard/seat-maps/boeing-737-800.html> | aircraft/999000281_generic_airliner |
| <https://quicksearch.dla.mil/qsDocDetails.aspx?ident_number=110830> | GR-006 |
| <https://quicksearch.dla.mil/qsDocDetails.aspx?ident_number=114823> | GR-006 |
| <https://quicksearch.dla.mil/qsDocDetails.aspx?ident_number=72144> | GR-006 |
| <https://www.radartutorial.eu/19.kartei/07.naval/karte046.en.html> | tools/data/public_facts.json |
| <https://www.raf.mod.uk/what-we-do/our-history/air-historical-branch/second-world-war-campaign-narratives/campaign-in-norway-april-june-1940/> | aircraft/999000545_gladiator_ii_1940, aircraft/999000546_hurricane_i_1940, aircraft/999000549_ju88a1_1940, aircraft/999000550_he111h3_1940, aircraft/999000555_norwegian_gladiator_1940, docs/NORWAY_1940_CATALOG.md, facilities/bardufoss_1940, facilities/sola_1940, facilities/vaernes_1940, tools/data/norway_1940_aircraft_facts.json |
| <https://www.raf.mod.uk/what-we-do/our-history/air-historical-branch/second-world-war-thematic-studies/armament-vol-i-bombs-and-bombing-equipment/> | docs/NORWAY_1940_CATALOG.md, tools/data/public_facts.json, weapons/999000572_gp500 |
| <https://rdl.train.army.mil/catalog-ws/view/100.ATSC/2EDCB9CF-4F63-4DF8-BB47-FBC499B281E6-1335955960302/report.pdf> | GR-006 |
| <https://rnsubs.co.uk/index.php?PageID=boats%2Fsubs%2Ft-class%2Ftriton.html> | ships/t_class_group1_1940, tools/data/public_facts.json |
| <https://www.rulespal.com/harpoon-v/rulebook> | GR-001 |
| <https://www.sas.cglnm.com.ar/public/PAC/166/NavalBalance1940.pdf> | ships/glorious_1940 |
| <https://www.sas.cglnm.com.ar/public/PAC/166/NavalBalance1940.pdf#page=131> | docs/NORWAY_1940_CATALOG.md |
| <https://savage.nps.edu/Savage/AircraftHelicopters/SH60SeahawkUnitedStates/SikorskySH60bMissionBrief.pdf> | aircraft/7542_sh60b_seahawk |
| <https://www.scribd.com/document/265367810/SCS-Dangerous-Waters-Manual-PC> | GR-034 |
| <https://www.scribd.com/document/650964668/w0003695> | weapons/999000310_mk_60_captor |
| <https://www.secnav.navy.mil/rda/Pages/Programs/GCCSM.aspx> | GR-005, GR-006 |
| <https://www.secretprojects.co.uk/threads/hudson-mk-v-defensive-armaments.45331> | aircraft/999000233_hudson_1941, aircraft/999000563_hudson_i_1940 |
| <https://www.secretprojects.co.uk/threads/soviet-russian-radar-system-designations-list.42443/> | tools/data/public_facts.json |
| <https://services.kystverket.no/wfs.ashx?service=WFS&version=1.1.0&request=GetFeature> | tools/map_import/generate_sea_use.py |
| <https://services6.arcgis.com/ssFJjBXIUyZDrSYZ/arcgis/rest/services/Special_Use_Airspace> | tools/map_import/generate_sea_use.py |
| <https://shared.fastly.steamstatic.com/store_item_assets/steam/apps/3086120/manuals/OPMANUAL.PDF> | GR-005 |
| <https://skybrary.aero/aircraft/b738> | aircraft/999000281_generic_airliner |
| <https://skyvector.com/airport/RCKH/Kaohsiung-International-Airport> | facilities/999000309_kaohsiung |
| <https://www.solahistorielag.no/k-ullestad-olsen-sola-flyplass-sin-far/> | facilities/sola_1940 |
| <https://store.usgs.gov/assets/MOD/StoreFiles/NGA/1501ANE1403_geo.pdf> | GR-006 |
| <https://store.usgs.gov/assets/MOD/StoreFiles/NGA/1501ANE1901_geo.pdf> | GR-006 |
| <https://subguru.com/DW_missions/DW_Quick_reference.pdf> | GR-034 |
| <https://www.subsim.com/radioroom/showthread.php?p=2434946> | docs/SCENARIO_TOOLS_REVIEW.md |
| <https://www.surflant.usff.navy.mil/Organization/Operational-Forces/Mine-Countermeasure-Ships/Mine-Countermeasures-Ships-MCM-Info-Page/> | ships/999000306_avenger_mcm |
| <https://www.surfpac.navy.mil/Warships/By-Class/Mine-Countermeasures-Ships-MCM/> | ships/999000306_avenger_mcm |
| <https://www.thesecondworldwar.org/western-front-1939-1940/the-norwegian-campaign/norwegian-order-of-battle> | docs/NORWAY_1940_CATALOG.md |
| <https://www.thinkdefence.co.uk/docs/harpoon-anti-ship-missile/> | GR-036, weapons/1912_rgm_84d_harpoon_ic |
| <https://toad-design.com/migalley/?p=128> | sensors/slot_back_n019, tools/data/public_facts.json |
| <https://tpub.com/fcv2/18.htm> | tools/data/public_facts.json |
| <https://www.twz.com/30057/u-s-warships-have-this-seldom-discussed-but-very-powerful-optical-targeting-system> | sensors/mk_46_optical_sight |
| <https://www.twz.com/41309/navy-offers-glimpse-of-its-submarine-launched-mine-capabilities-in-the-mediterranean> | weapons/999000311_mk_67_slmm |
| <https://www.usna.edu/NAOE/_files/documents/Courses/EN400/EN400_Course_Notes%2C_Summer_2020.pdf> | aircraft/999000022_sh2f_seasprite_usn |
| <https://www.usna.edu/NavalAviation/Helicopters/MH53E_SeaDragon.php> | aircraft/999000308_mh_53e_sea_dragon |
| <https://www.usni.org/magazines/proceedings/1943/june/norwegian-navy-action> | docs/NORWAY_1940_CATALOG.md |
| <https://www.usni.org/magazines/proceedings/1991/june/combat-fleets> | ships/udaloy_project_1155 |
| <https://www.wargamevault.com/product/320161/Harpoon-V-Jumpstart> | aircraft/7542_sh60b_seahawk, ships/belknap_class_biddle_1989, ships/nanuchka_iii_project_1234_1_osa_m, ships/nanuchka_iii_project_1234_1_osa_ma, ships/oliver_hazard_perry_long_hull_1989, weapons/1410_76mm_62_he_pd_burst_4_rnds, weapons/1760_9m33m_osa_m_sa_n_4b_gecko, weapons/1912_rgm_84d_harpoon_ic, weapons/2210_mk46_neartip_mod_5, weapons/999000020_phalanx_blk0_internal, weapons/999000026_ak_630m_burst, weapons/999000027_ak_176_he_burst, weapons/999000031_rim_66e6_sm_1mr_blk_vib, weapons/999000050_rim_67_sm_2er_blk_ii, weapons/999000051_rur_5a_asroc_mk46, weapons/999000052_127mm_54_mk42_burst, weapons/999000053_p_120_malakhit, weapons/999000054_9m33m2_osa_ma |
| <https://weaponsandwarfare.com/?p=20731> | aircraft/999000232_sunderland_1941, aircraft/999000564_sunderland_i_1940 |
| <https://weaponsandwarfare.com/?p=24987> | weapons/999000452_gp_250_lb |
| <https://weaponsystems.net/system/1288-Kamov%2BKa-27PL> | aircraft/999000021_ka27pl_helix_a |
| <https://www.wehrmacht-history.com/kriegsmarine/light-cruisers/koenigsberg-light-cruiser.html> | ships/konigsberg_1940 |
| <https://ww2.dk/Airfields%20-%20Norway.pdf> | facilities/bardufoss_1940, facilities/vaernes_1940 |
| <https://www.ww2.dk/Airfields%20-%20Norway.pdf> | facilities/bodo_1940, facilities/fornebu_1940, facilities/kjevik_1940, facilities/skattora_1940 |

</details>

<details><summary>Records without a web page (56)</summary>

Their source is a number in the CMO database, a document in the tables above, or an estimate explained in the record.

| Record | Source |
|---|---|
| sensors/an_alq_142 | its notes |
| sensors/an_alr_66_ve | its notes |
| sensors/an_aps_124 | its notes |
| sensors/an_slq_32v2 | CMO 3012 |
| sensors/an_spg_55b | its notes |
| sensors/an_spq_9_mk86_iowa | its notes |
| sensors/an_sps_40e | its notes |
| sensors/an_sps_48e | its notes |
| sensors/an_sps_49v2 | its notes |
| sensors/an_sps_49v4 | CMO 1410 |
| sensors/an_sps_55 | CMO 1488 |
| sensors/an_sqs_26 | its notes |
| sensors/don_2 | CMO 1185 |
| sensors/don_kay_volga_internal | its notes |
| sensors/dubrava | its notes |
| sensors/eye_bowl_sprut_internal | its notes |
| sensors/generic_merchant_x_band_navigation_radar | its notes |
| sensors/kite_screech_b_radar_internal | its notes |
| sensors/kite_screech_b_tv_internal | its notes |
| sensors/ln_66hp | its notes |
| sensors/mk92_mod2_cas | CMO 1615 |
| sensors/mk92_mod6_cas_internal | its notes |
| sensors/mk92_stir | CMO 1622 |
| sensors/monolit_t | its notes |
| sensors/monolit_t_passive | its notes |
| sensors/mr_105_turel | CMO 1265 |
| sensors/oka_2_internal | its notes |
| sensors/owl_screech_mr114_internal | its notes |
| sensors/pechora_1 | its notes |
| sensors/rdr_1700b | its notes |
| sensors/rum_tub_mp_404 | CMO 1111 |
| sensors/sps49v5_ntu_internal | its notes |
| sensors/titanit_esm | its notes |
| sensors/top_pair_mr_800_flag | CMO 1552 |
| sensors/wwii_optical_gun_directors | its notes |
| ships/generic_bulk_carrier | its notes |
| ships/generic_coastal_cargo_ship | its notes |
| ships/generic_ferry | its notes |
| ships/generic_fishing_trawler | its notes |
| ships/generic_large_container_ship | its notes |
| ships/generic_large_oil_tanker | its notes |
| ships/generic_offshore_supply_ship | its notes |
| ships/generic_product_tanker | its notes |
| ships/sea_hunter_usv | its notes |
| weapons/1350_76mm_60_twin_frag_burst_2_rnds | CMO 1350 |
| weapons/140_p_500_bazalt | CMO 140 |
| weapons/1490_20mm_85_mk15_phalanx_blk_1_burst_300_rnds | CMO 1490 |
| weapons/1820_rim_66m_2_sm_2mr_blk_iiia | CMO 1820 |
| weapons/2310_rgb_60_asw_rocket_salvo_12_rnds | CMO 2310 |
| weapons/2501_mk214_sea_gnat_chaff_seduction | CMO 2501 |
| weapons/2504_mk245_giant_flare | CMO 2504 |
| weapons/2540_tsp_60u_chaff | CMO 2540 |
| weapons/2542_tst_60u_flare | CMO 2542 |
| weapons/999000003_16in50_mk7 | its notes |
| weapons/999000004_5in38_mk12 | its notes |
| weapons/999000103_apkws | its notes |

</details>

<!-- tools/sources.py: end -->
