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


## Norwegian Sea ONC land elevation bands

The ONC land tint layer is generated from NOAA ETOPO 2022 (15 arc-second
surface elevation GeoTIFFs). It is a presentation-only elevation model; it
does not affect movement, sensors, weapons, or scenario state.

The regional test extent is 10°W–20°E, 55°N–72°N. The generator downsamples
the source to 30 arc-seconds, classifies positive land elevations using the
existing Harpoon/CADRG-style thresholds (0, 100, 200, 300, 600, 1,200, 1,800,
2,700, 3,600 and 5,000 m), then emits simplified GeoJSON polygons with the
`elevation_min_m` property. The renderer applies the selected map palette at
runtime; geometry contains no baked-in colors.

To prepare the six NOAA 15-second tiles covering this extent, download these
files from
https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/15s/15s_surface_elev_gtif/:

- ETOPO_2022_v1_15s_N45W015_surface.tif
- ETOPO_2022_v1_15s_N45E000_surface.tif
- ETOPO_2022_v1_15s_N45E015_surface.tif
- ETOPO_2022_v1_15s_N60W015_surface.tif
- ETOPO_2022_v1_15s_N60E000_surface.tif
- ETOPO_2022_v1_15s_N60E015_surface.tif

Build a VRT mosaic and run the generator (GDAL and its Python bindings are
used only for source preparation; the game runtime reads GeoJSON):

```sh
gdalbuildvrt /tmp/etopo-norwegian-sea.vrt /path/to/ETOPO_2022_v1_15s_N45W015_surface.tif /path/to/ETOPO_2022_v1_15s_N45E000_surface.tif /path/to/ETOPO_2022_v1_15s_N45E015_surface.tif /path/to/ETOPO_2022_v1_15s_N60W015_surface.tif /path/to/ETOPO_2022_v1_15s_N60E000_surface.tif /path/to/ETOPO_2022_v1_15s_N60E015_surface.tif
python3 tools/map_import/generate_elevation_bands.py --input /tmp/etopo-norwegian-sea.vrt
```

Python dependencies: `numpy`, `rasterio`, and `shapely`. Output:
`maps/regional/etopo2022_norwegian_sea_onc_elevation_bands.geojson`.

Source: NOAA National Centers for Environmental Information, ETOPO 2022,
15 arc-second global relief model, DOI 10.25921/fd45-gt74. The model uses the
EGM2008 geoid vertical reference. This visualization dataset is not for
navigation.
