> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-006 — Configurable geographic map palette

Decision: 2026-12-17. Status: palette loader, selectable map styles, open-water background and live reload implemented; geographic rendering pending.

## Project standards hierarchy (adopted 2026-12-17)

Use these references consistently; conflicting guidance is resolved by the applicable product/domain, not by applying one standard to everything.

| Scope | Design reference |
|---|---|
| Game logic | Harpoon V (original game implementation) |
| Land map portrayal, contours and elevation tints | [MIL-J-89100 (JOG)](https://quicksearch.dla.mil/qsDocDetails.aspx?ident_number=72144), historical Appendix F |
| Numeric terrain elevation data | [MIL-PRF-89020 (DTED)](https://quicksearch.dla.mil/qsDocDetails.aspx?ident_number=110830) |
| Raster map compatibility | [MIL-PRF-89038 (CADRG)](https://quicksearch.dla.mil/qsDocDetails.aspx?ident_number=114823) |
| Geographic coordinates and vector coastline | WGS84 / GeoJSON (RFC 7946, longitude first) |
| Bathymetric data | IHO S-102 |
| Maritime cartography and depth shading | IHO S-52 |
| Tactical contact symbology | MIL-STD-2525, see GR-005 |
| Tactical interface | Original Harpoon MP interface informed by public GCCS-M concepts |

JOG is a historical/inactive specification, not a universal CADRG color requirement. Reference [NGA-reprinted JOG sheet NE 19-1](https://store.usgs.gov/assets/MOD/StoreFiles/NGA/1501ANE1901_geo.pdf) for nominal metric tint boundaries 0, 100, 200, 300, 600, 1200, 1800, 2700 m. Higher bands at 3600 and 5000 m are original global-coverage additions. [Other JOG sheets](https://store.usgs.gov/assets/MOD/StoreFiles/NGA/1501ANE1403_geo.pdf) use different intervals; the game deliberately uses one uniform baseline. Elevation RGB values are illustrative dark-display adaptations, not official NGA print color specifications. None of these references implies formal compliance/certification or current support for importing these formats.

## Basis
- The [US Navy GCCS-M public description](https://www.secnav.navy.mil/rda/Pages/Programs/GCCSM.aspx) describes geographic and environmental overlays but gives no normative RGB table.
- [Army military map color training](https://rdl.train.army.mil/catalog-ws/view/100.ATSC/2EDCB9CF-4F63-4DF8-BB47-FBC499B281E6-1335955960302/report.pdf) identifies blue hydrography and brown relief.
- [IHO S-52 6.1.1, Table 1](https://legacy.iho.int/iho_pubs/standard/S-52/S-52%20Edition%206.1.1%20-%20June%202015.pdf) distinguishes brown land and blue depth zones, with dark deep water in night mode.
- [IHO S-102 2.2.0, section 9.3](https://iho-ohi.github.io/S-102-Product-Specification/documents/2.2.0/document.pdf) relates nautical depth-zone display to adjustable contour thresholds.

These references inform the original game's dark cartographic palette; exact GCCS values were not verified. The sRGB colors and broad height/depth intervals are game visualization choices, not a certified military or ECDIS palette, navigational safety limits, or a claim of MIL-STD-2525 compliance. Keep tactical affiliation colors independent of geography.

## Themes and map color schemes

The client has three themes under **Map > Theme** (2.5, 2026-12-25): CMO Style, the
default, Harpoon Style, and Night. A theme sets the panels, lists, unit colors, range
rings and map together; see `client/v2/Theme.hpp`. Harpoon Style takes its ring colors
from the Harpoon Classic 97 manual (weapons red, active sensors yellow); its sea, land and
panel colors are an approximation. `test_theme` checks that every theme is readable.

**Map > Map Color Scheme** follows the theme, or is one of:

- **CMO Style** and **Harpoon Style** replace depth, land, coastline and elevation colors. Their values are in the optional `cmo` and `harpoon` sections of the palette file.

- **Night** is a low-contrast dark chart, so units, rings and labels are the brightest things on the map. It keeps the full depth sequence and also replaces the land, coastline and elevation colors. Its values are in the optional `night` section of the palette file; a file without that section still loads and uses the built-in values.
- **Dark Blue** (formerly listed as Default Map) retains the original dark blue depth palette.
- **CADRG Chart** (formerly ONC) uses paper-chart land, below, and a lighter coastal/shelf blue that transitions to progressively darker blue offshore. Its graticule is a restrained blue overprint, coordinate labels and scale lettering use a pale blue-gray ink with a dark contrast stroke. Tactical contact colours remain independent.

The historical ONC specification is MIL-O-89102 (now superseded by NGA product specifications). ONC cartography distinguishes black cultural/man-made features, green vegetation, brown relief and blue hydrography; aeronautical information uses purple, while military grid overprints use black or blue. The game uses a dark-screen adaptation: blue-gray for the geographic graticule and readable light blue-gray lettering rather than literal print RGB values. Purple is reserved for future aeronautical overlays, not used for ordinary grid or scale text. The scale bar is a game UI element, not an ONC-prescribed chart marginal item. This is an ONC-inspired display treatment, not a claim of exact ONC print reproduction or compliance.

The bathymetry palette retains the full sequence of depth tints (0, 10, 50, 200, 1,000, 2,000, 3,000 and 6,000 m). The checked-in Natural Earth Norwegian Sea source supplies actual vector boundaries at 200, 1,000, 2,000 and 3,000 m; the shallower bands are palette transitions and the 6,000 m tint is available for future deeper source data. The renderer retains every supplied source boundary, even though game units do not operate at the deepest depths, because the deep-ocean bands provide essential cartographic context. The current dataset remains regional, not global.

## CADRG land tints (2026-12-26)

Land uses the elevation tints of the paper charts that CADRG was scanned from. The series follows the zoom; on a normal screen the change comes at about the scale of the chart.

| Series | Pixels per nm | Tints (lower bound, ft) | Source of the bands |
|---|---|---|---|
| ONC, 1:1,000,000 | under 10 | 0, 5,000, 9,000; level ground is green at any height | [MIL-O-89102](https://everyspec.com/MIL-SPECS/MIL-SPECS-MIL-O/MIL-O-89102_13076/), 3.14.2 |
| TPC, 1:500,000 | 10 to 20 | 0, 500, 1,000, 2,000, 5,000, 9,000 | [MIL-T-89101](https://everyspec.com/MIL-SPECS/MIL-SPECS-MIL-T/MIL-T-89101_26055/), 3.14.2 (six-band system) |
| JOG, 1:250,000 | over 20 | 0, 330, 660, 985, 1,970, 3,940, 5,905, 8,860 | [Sheet NE 19-1](https://store.usgs.gov/assets/MOD/StoreFiles/NGA/1501ANE1901_geo.pdf) |

The colors were measured from the legends of that JOG sheet, [ONC G-10](https://commons.wikimedia.org/wiki/File:Operational_Navigation_Chart_G-10,_13th_edition.jpg) and [TPC G-10A](https://commons.wikimedia.org/wiki/File:Txu-pclmaps-oclc-22834566_g-10a.jpg), all US government charts. They are scans, not ink values. The two highest TPC tints are calculated from the specified ink screens, because that sheet has no ground so high. The data rounds the bounds to 100, 150, 200, 300, 600, 1,200, 1,500, 1,800 and 2,700 m. Level ground is judged on a one-mile grid, so its edges are approximate. Shaded relief is drawn in every scheme.

The JNC (1:2,000,000) and GNC (1:5,000,000) have no series of their own: no specification for them was found, so the ONC tints are used there.

**Match Theme** uses this land, over the theme's own sea, when the contact symbols are MIL-STD-2525. It does not with the older symbols or the Night theme. Choosing **CMO Style** or **Harpoon Style** gives their own land. The tints are in the optional `cadrg` section of the palette file.

## User configuration

The default style is Tactical. Select **Map > Map Style > Tactical / Topographic / Bathymetric**. The style and colour scheme are client-local and are kept between sessions (since 2.5). Tactical uses muted flat geography; Topographic is intended for land elevation shading; Bathymetric is intended for water depth shading. All preserve the same tactical symbols and affiliation colors. The open-water background responds to the selected style now; the last two styles explicitly report that geographic data is not loaded.

Edit [config/map_palette.json](../config/map_palette.json) on each client; loaded at client startup or use Map > Reload Map Palette. Client first looks in the process working directory's config folder, then the build-time source folder if not found. Malformed or missing files retain the last good values (built-ins at startup). Reload errors display a warning. No server restart, network changes, or game behavior changes. Use opaque #RRGGBB strings; palettes should retain adequate contrast for existing plot labels and tracks.

Schema version 2 keeps the top-level water and land values for Tactical, adds independent base water/land colors for Topographic and Bathymetric under `styles`, and an explicit `below_sea_level` land color. Coastline, contour and no-data colors are shared. Schema version 1 still loads without losing user-defined bands or base colors; all three styles use the v1 base colors until upgraded. Reload is transactional.

| Style | Water | Land |
|---|---|---|
| Tactical | #0B2233 | #514735 |
| Topographic | #132C3E | #405A3D |
| Bathymetric | #0B2233 | #514735 |

Shared: coastline #A69A82, elevation contour #B18A60, depth contour #6489A3, no data #454B50.

| Land elevation lower bound (m) | Color | Water depth lower bound (m) | Color |
|---:|---|---:|---|
| Below sea level | #344E43 | — | — |
| 0 | #405A3D | 0 | #527E9C |
| 100 | #596E45 | 10 | #416B88 |
| 200 | #747B4D | 50 | #305570 |
| 300 | #8B8857 | 200 | #23425A |
| 600 | #A28E65 | 1000 | #183247 |
| 1200 | #927957 | 3000 | #102739 |
| 1800 | #82644B | 6000 | #0B2233 |
| 2700 | #967A64 | — | — |
| 3600 | #AD9D91 | — | — |
| 5000 | #D7D7D7 | — | — |

Intervals are lower-inclusive and upper-exclusive; final band has no upper bound. Land elevation uses signed metres relative to a declared vertical datum; depth is positive-down metres. A known land polygon with negative elevation uses its separate below-sea-level tint; unknown/no-data must not be turned into zero, and land/water cannot be inferred from sign alone. Import must preserve source CRS, vertical datum, sign convention, resolution, no-data flags and attribution. Future legends and labels default to metres with optional feet display. The current bathymetry renderer draws all checked-in Norwegian Sea vector boundaries (200, 1,000, 2,000 and 3,000 m). Land heights are worldwide, from NOAA ETOPO 2022 (2026-12-26); see [maps/README.md](../maps/README.md). Bathymetry is still regional, and the renderer must not imply otherwise.

## Follow-up / acceptance
- Replace the regional Norwegian Sea bathymetry with global ONC-scale vector depth bands, retaining source attribution and every supplied cartographic depth interval.
- Geographic coastline polylines and independently valid land polygons, aligned under pan/zoom.
- Source-attributed elevation and bathymetry layers with datum normalization, labelled units, legend, contours, and a no-data treatment. Display toggles and scale-aware detail; do not infer elevation from coastline.
- Verify palette reload, fallback and visibility over future land and depth colors; labels must remain legible. Verify exact applicable specifications and any required product-specific contour/color tables before claiming compliance.
- Regression: [test_map_palette.cpp](../tests/test_map_palette.cpp) tests default thresholds, editable profiles, legacy v1 compatibility, transactional rejection, below-sea-level/no-data handling and band boundaries. Full Qt/live test pending.
