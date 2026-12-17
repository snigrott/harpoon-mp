# GR-006 — Configurable geographic map palette

Decision: 2026-12-17. Status: palette loader, open-water background and live reload implemented; geographic rendering pending.

## Basis
- The [US Navy GCCS-M public description](https://www.secnav.navy.mil/rda/Pages/Programs/GCCSM.aspx) describes geographic and environmental overlays but gives no normative RGB table.
- [Army military map color training](https://rdl.train.army.mil/catalog-ws/view/100.ATSC/2EDCB9CF-4F63-4DF8-BB47-FBC499B281E6-1335955960302/report.pdf) identifies blue hydrography and brown relief.
- [IHO S-52 6.1.1, Table 1](https://legacy.iho.int/iho_pubs/standard/S-52/S-52%20Edition%206.1.1%20-%20June%202015.pdf) distinguishes brown land and blue depth zones, with dark deep water in night mode.
- [IHO S-102 2.2.0, section 9.3](https://iho-ohi.github.io/S-102-Product-Specification/documents/2.2.0/document.pdf) relates nautical depth-zone display to adjustable contour thresholds.

These references inform the original game's dark cartographic palette; exact GCCS values were not verified. The sRGB colors and broad height/depth intervals are game visualization choices, not a certified military or ECDIS palette, navigational safety limits, or a claim of MIL-STD-2525 compliance. Keep tactical affiliation colors independent of geography.

## User configuration

Edit [config/map_palette.json](../config/map_palette.json) on each client; loaded at client startup or use View > Reload Map Palette. Client first looks in the process working directory's config folder, then the build-time source folder if not found. Malformed or missing files retain the last good values (built-ins at startup). Reload errors display a warning. No server restart, network changes, or game behavior changes. Use opaque #RRGGBB strings; palettes should retain adequate contrast for existing plot labels and tracks.

| Feature | Default |
|---|---|
| Water | #0B2233 |
| Land | #514735 |
| Coastline | #A69A82 |
| Elevation contour | #B18A60 |
| Depth contour | #6489A3 |
| No data | #454B50 |

| Land elevation lower bound (m) | Color | Water depth lower bound (m) | Color |
|---:|---|---:|---|
| 0 | #514735 | 0 | #527E9C |
| 100 | #665339 | 10 | #416B88 |
| 300 | #806348 | 50 | #305570 |
| 600 | #947C61 | 200 | #23425A |
| 1000 | #AB967E | 1000 | #183247 |
| 2000 | #C5B9A6 | 3000 | #102739 |
| 4000 | #DFDAD0 | 6000 | #0B2233 |

Intervals are lower-inclusive and upper-exclusive; final band has no upper bound. Elevation and depth are distinct positive metre measurements for this palette; actual dataset import must preserve its horizontal CRS, vertical datum, sign convention, resolution, no-data flags, and attribution. Negative land elevation below the reference datum requires explicit handling at import, not automatic classification as ocean. With no geometry/depth data today, the open-ocean scenario uses the flat water color; land, contours and bands are loaded/validated but not yet rendered.

## Follow-up / acceptance
- Geographic coastline polylines and independently valid land polygons, aligned under pan/zoom.
- Source-attributed elevation and bathymetry layers with datum normalization, labelled units, legend, contours, and a no-data treatment. Display toggles and scale-aware detail; do not infer elevation from coastline.
- Verify palette reload, fallback and visibility over future land and depth colors; labels must remain legible. Verify exact applicable specifications and any required product-specific contour/color tables before claiming compliance.
- Regression: [test_map_palette.cpp](../tests/test_map_palette.cpp) tests defaults, editable values, transactional rejection and band boundaries. Full Qt/live test pending.
