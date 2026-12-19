# Map data

## Natural Earth coastline

The client uses Natural Earth 1:50m land polygons in
`regional/ne_50m_land.geojson`.

## Natural Earth vector bathymetry

The client loads the pre-clipped vector bathymetry dataset directly from:

`regional/ne_10m_norwegian_sea_bathymetry.geojson`

This is Natural Earth 1:10m bathymetry, distributed as nested vector polygons
for depth bands. The regional file contains the boundaries of the 200 m,
1,000 m, 2,000 m, and 3,000 m depth polygons clipped to the Norwegian Sea
display area (10°W–20°E, 55°N–72°N). Those boundaries are stored as GeoJSON
MultiLineString features with a normalized `depth_m` attribute and drawn by
the existing vector bathymetry renderer.

The dataset is included in the repository. There is no runtime download, WFS
request, certificate dependency, GDAL requirement, raster, elevation grid,
image overlay, pixel sampling, or raster-to-vector conversion step.

Source: Natural Earth, 1:10m Physical Vectors — Bathymetry, version 4.1.0.
The source bathymetry polygons were created from SRTM Plus and manually
generalized for cartographic legibility.
Source repository:
https://github.com/nvkelso/natural-earth-vector/tree/master/10m_physical/ne_10m_bathymetry_all
GeoJSON source:
https://github.com/nvkelso/natural-earth-vector/tree/master/geojson

License: Public domain.

**Not for navigation or safety at sea.** This is a tactical visualization aid
only and must not feed route planning, collision avoidance, sensors, or weapons.
