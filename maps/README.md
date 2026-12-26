# Map data

## Natural Earth coastline

The client and the server both use Natural Earth 1:10m land polygons, version 5.1.1,
in `regional/ne_10m_land.geojson`. 1:10m means 1:10 million: expect errors of a few
hundred metres. The file already includes Natural Earth's minor islands.

To rebuild it, unpack
[ne_10m_land.zip](https://naciscdn.org/naturalearth/10m/physical/ne_10m_land.zip) and run
`tools/map_import/generate_land.py`. License: public domain.

Ships run aground on it ([GR-041](../rules/GR-041-grounding.md)). The server warns when a ship starts on land.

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


## World land elevation

`elevation/` holds land heights for the whole world as numbered bands (0, 100, 150, 200,
300, 600, 1,200, 1,500, 1,800, 2,700, 3,600 and 5,000 m), with level ground and shaded
relief marked, one pixel to the arc-minute, in tiles of 30 degrees. `world.png` is a coarser copy for the zoomed-out map. The client colors the
bands with the active palette, and only on land inside the coastline. Land at or below
sea level has the plain land color. It is for display only.

Source: NOAA National Centers for Environmental Information, ETOPO 2022 60 arc-second
surface elevation, DOI 10.25921/fd45-gt74, heights above the EGM2008 geoid. Public domain
in the United States. Not for navigation. To rebuild it, download
[the worldwide file](https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/60s/60s_surface_elev_gtif/ETOPO_2022_v1_60s_N90W180_surface.tif)
(466 MB) and run `tools/map_import/generate_elevation_tiles.py`.
