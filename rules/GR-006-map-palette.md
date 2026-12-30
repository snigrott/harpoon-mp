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

The client has three themes under **Game > UI Theme**: CMO Style, the default, Night, and
Harpoon Classic, which replaced the earlier Harpoon Style (2026-12-29). A theme sets the panels, lists, unit colors, range
rings and map together; see `client/v2/Theme.hpp`. `test_theme` checks that every theme is readable.

Harpoon Classic (2026-12-29) has the colors of the Windows editions, read from published screenshots: cyan sea at every
depth, grey land, dark units. Its chart is `classic` in `config/map_palette.json`. Since 2026-12-30 every theme can use every
chart: units, rings and tool labels are dark on a light sea and light on a dark one (`theme::inks`). Heights show only in the Topographic style. The depth under the pointer is still written on the map.

The grid of latitude and longitude (`client/v2/Graticule.hpp`) is the same in every theme: automatic, or 30 degrees to 5 minutes.

**Map > Map Colors** follows the theme, or is one of the following. Harpoon Classic remembers a choice of its own.

- **CMO Style** is the map of that theme with filled symbols: its own sea with the land of the modern CADRG chart.
- **CMO Style, Dark Land** replaces depth, land, coastline and elevation colors. Its values are in the optional `cmo` section of the palette file.

- **Night** is a low-contrast dark chart, so units, rings and labels are the brightest things on the map. It keeps the full depth sequence and also replaces the land, coastline and elevation colors. Its values are in the optional `night` section of the palette file; a file without that section still loads and uses the built-in values.
- **Harpoon Classic** is the cyan sea and grey land of that theme.
- **Dark Blue** (formerly listed as Default Map) retains the original dark blue depth palette.
- **CADRG Modern Chart** and **CADRG Classic Chart** follow the paper charts that CADRG was scanned from; see below.

## CADRG charts (2026-12-29)

The owner chose both from screenshots of four options. The values are in `cadrg_modern` and `cadrg_classic` of the palette file.

| | Modern | Classic |
|---|---|---|
| Land | TPC height tints at every zoom, level ground green as on an ONC | ONC below 10 pixels per nm, the browner older TPC above |
| Height lines | Yes | Yes, fainter |
| Sea | Six faint steps of blue | One grey-blue, as printed |
| Depth lines, m | 50, 200, 1,000 and then each 1,000 to 6,000 | 200, 2,000, 4,000 |

The colors are medians measured from scans at the [Perry-Castañeda Library](https://maps.lib.utexas.edu/maps/onc/) (ONC D-2, H-7, J-12, K-11; TPC D-2A, H-7D, K-11C), all US government charts. Scans differ in paper and fading, so these are typical values, not ink values. An ONC shows no depths; a TPC has thin lines at 100 and 1,000 fathoms. The faint steps of depth are ours. The bounds of the height tints follow [MIL-O-89102](https://everyspec.com/MIL-SPECS/MIL-SPECS-MIL-O/MIL-O-89102_13076/), 3.14.2 (0, 5,000 and 9,000 ft; level ground green at any height), and [MIL-T-89101](https://everyspec.com/MIL-SPECS/MIL-SPECS-MIL-T/MIL-T-89101_26055/), 3.14.2 (0, 500, 1,000, 2,000, 5,000 and 9,000 ft), rounded to the bands of the data. Level ground is judged on a one-mile grid, so its edges are approximate. Charts also show vegetation and ice, for which the game has no data. This is a display in the style of these charts, not a claim of compliance.

**Match UI Theme** in CMO Style uses the modern land over the theme's own sea when the contact symbols are MIL-STD-2525 Filled. It does not with MIL-STD-2525 Line, which needs a dark background, nor in the Night theme.

## Bathymetric style

Every scheme gets depth lines at 10, 50, 100, 200, 500 and 1,000 m and then each 1,000 m to 6,000. Zoomed out, the shallow ones are left out: under 50 m below 4 pixels per nm, under 200 m below 1.5, under 1,000 m below 0.6. Land is flat brown, #C9B97A, and #867B51 at night: the land color (LANDA) of the S-52 electronic chart in its bright day and black background tables, read from [OpenCPN](https://github.com/OpenCPN/OpenCPN/blob/master/data/s57data/chartsymbols.xml). The values are in `bathymetric_chart`.

## Names and borders

`client/v2/ReferenceMapLayer.cpp` draws [Natural Earth](../maps/README.md) places in every scheme, on by default. What appears at which zoom is Natural Earth's own choice. It is reference only and means nothing to the rules.

## User configuration

The default style is Tactical. Select **Map > Map Terrain > Tactical / Topographic / Bathymetric**. The style and colour scheme are client-local and are kept between sessions (since 2.5). Tactical uses muted flat geography; Topographic is intended for land elevation shading; Bathymetric shows depth lines, above. All preserve the same tactical symbols and affiliation colors. 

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

Intervals are lower-inclusive and upper-exclusive; final band has no upper bound. Land elevation uses signed metres relative to a declared vertical datum; depth is positive-down metres. A known land polygon with negative elevation uses its separate below-sea-level tint; unknown/no-data must not be turned into zero, and land/water cannot be inferred from sign alone. Import must preserve source CRS, vertical datum, sign convention, resolution, no-data flags and attribution. Future legends and labels default to metres with optional feet display. Land heights and sea depths are worldwide, from NOAA ETOPO 2022 (2026-12-26); see [maps/README.md](../maps/README.md) and [GR-046](GR-046-sea-depths.md).

## Follow-up / acceptance
- Geographic coastline polylines and independently valid land polygons, aligned under pan/zoom.
- Source-attributed elevation and bathymetry layers with datum normalization, labelled units, legend, contours, and a no-data treatment. Display toggles and scale-aware detail; do not infer elevation from coastline.
- Verify palette reload, fallback and visibility over future land and depth colors; labels must remain legible. Verify exact applicable specifications and any required product-specific contour/color tables before claiming compliance.
- Regression: [test_map_palette.cpp](../tests/test_map_palette.cpp) tests default thresholds, editable profiles, legacy v1 compatibility, transactional rejection, below-sea-level/no-data handling and band boundaries. Full Qt/live test pending.
