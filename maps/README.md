# Geographic and bathymetric map layers

The tactical client uses local map data only. No network requests are made during play.

## Land

- File: `regional/ne_50m_land.geojson`
- Source: Natural Earth, 1:50m physical vectors, Land (version 4.0.0).
- Source repository: https://github.com/nvkelso/natural-earth-vector
- Pinned source revision: `ca96624a56bd078437bca8184e78163e5039ad19`.
- License: public domain.
- Coordinates: WGS 84 / CRS84, GeoJSON longitude/latitude.
- The former 1:110m global layer has been removed. The 1:50m layer is now used at every zoom level.

## Bathymetry

The renderer uses a regional subset of the **GEBCO_2026 Grid** and its matching Type Identifier (TID) grid.

- Coverage: 0°E–10°E, 58°N–65°N (Norwegian Sea / west coast of Norway).
- Source grid: GEBCO_2026, WGS 84, 15 arc-second source spacing.
- Runtime grid: 30 arc-second cells (1,200 columns × 840 rows), resampled with area averaging for elevation and nearest-neighbour for TID.
- Runtime files:
  - `regional/gebco_2026_norwegian_sea_elevation.asc`
  - `regional/gebco_2026_norwegian_sea_tid.asc`
- The source grid is public domain. Attribution: GEBCO Bathymetric Compilation Group 2026 (2026), *The GEBCO_2026 Grid*, DOI: 10.5285/4f68d5c7-45eb-f999-e063-7086abc036fa.

### Preparing the regional files

The GEBCO global files are several gigabytes, so they are not stored in this repository. Download only the regional subset:

1. Open https://download.gebco.net/.
2. Select **GEBCO 2026**.
3. Select the bounding box 0°E to 10°E and 58°N to 65°N.
4. Select both the elevation grid and the Type Identifier (TID) grid, in GeoTIFF format.
5. Run the converter from the repository root:

```sh
python3 maps/tools/build_norwegian_bathymetry.py \
  --elevation /path/to/GEBCO_2026_elevation.tif \
  --tid /path/to/GEBCO_2026_TID.tif
```

The converter requires the GDAL `gdal_translate` command. On Debian, install it with `apt install gdal-bin`.

The client loads these files automatically when present. Until the regional subset is generated, the coastline remains available and the status strip reports that bathymetry is unavailable.

## Display conventions and limitations

- Depth bands use the chart-style blue palette in `config/map_palette.json`.
- Depth contours are drawn as isobaths beneath the coastline.
- Hovering over the map reports depth in metres and the GEBCO TID source category.
- TID values distinguish direct measurements (for example multibeam) from predicted or unknown sources.
- This is a tactical visualization aid, **not an official nautical chart**. GEBCO explicitly prohibits use for navigation or safety at sea. It must not feed route planning, collision avoidance, sensor propagation, or weapons calculations.
