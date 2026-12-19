# Map data

## Natural Earth coastline
The client uses Natural Earth 1:50m land polygons in `regional/ne_50m_land.geojson`.

## GEBCO 2026 vector bathymetry
Runtime bathymetry is simplified vector isobaths, not a raster. Download the
GEBCO 2026 regional elevation GeoTIFF for 0°E–10°E and 58°N–65°N from
https://download.gebco.net/, then run `apt install gdal-bin` on Debian and:

```sh
python3 maps/tools/build_norwegian_bathymetry.py \
  --elevation /path/to/GEBCO_2026_elevation.tif
```

The converter extracts -10, -50, -200, -500, -1000 and -3000 metre contours,
simplifies geometry, and writes
`maps/regional/gebco_2026_norwegian_sea_isobaths.geojson` with positive
`depth_m` properties. The client loads only this GeoJSON; no raster, TID grid,
image colorization, or cursor depth sampling is used.

Source: GEBCO Bathymetric Compilation Group 2026, *The GEBCO_2026 Grid*,
DOI: 10.5285/4f68d5c7-45eb-f999-e063-7086abc036fa. Public domain.

**Not for navigation or safety at sea.** This is a tactical visualization aid
only and must not feed route planning, collision avoidance, sensors, or weapons.
