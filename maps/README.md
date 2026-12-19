# Map data

## Natural Earth coastline

The client uses Natural Earth 1:50m land polygons in
`regional/ne_50m_land.geojson`.

## EMODnet vector bathymetry

Bathymetry is loaded and drawn as vector GeoJSON contour lines. The runtime
does not use raster tiles, elevation grids, image overlays, pixel sampling, or
raster-derived contours.

Download the native contour features directly from the EMODnet Bathymetry
Web Feature Service (WFS):

```sh
python3 maps/tools/build_norwegian_bathymetry.py
```

The script requests the `emodnet:contours` vector feature type for the
Norwegian Sea extent (0°E–10°E, 58°N–65°N), pages through the WFS results, and
writes:

`maps/regional/emodnet_2024_norwegian_sea_contours.geojson`

The source contour levels are 50, 100, 200, 500, 1,000, 2,000 and 5,000 metres.
The downloader normalizes the source depth attribute to a positive
`depth_m` property. No GDAL tools or raster downloads are required.

Source: EMODnet Bathymetry Consortium, Bathymetric Contours (2024).
WFS: https://ows.emodnet-bathymetry.eu/wfs
Service documentation: https://emodnet.ec.europa.eu/en/emodnet-web-service-documentation
License: CC BY 4.0; retain attribution to EMODnet Bathymetry Consortium and
the contributing data originators.

**Not for navigation or safety at sea.** This is a tactical visualization aid
only and must not feed route planning, collision avoidance, sensors, or weapons.
