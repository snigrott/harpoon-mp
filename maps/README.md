# Geographic land layers

The client loads these local Natural Earth GeoJSON layers and selects between them by display zoom. No network access occurs during simulation or rendering.

## Global layer

- File: `global/ne_110m_land.geojson`
- Source: Natural Earth, 1:110m physical vectors, Land (version 4.0.0).
- Source repository: https://github.com/nvkelso/natural-earth-vector
- Pinned source revision: `ca96624a56bd078437bca8184e78163e5039ad19`.
- Purpose: generalized global land fill at lower zoom levels.

## Regional detail layer

- File: `regional/ne_50m_land.geojson`
- Source: Natural Earth, 1:50m physical vectors, Land (version 4.0.0).
- Source repository: https://github.com/nvkelso/natural-earth-vector
- Pinned source revision: `ca96624a56bd078437bca8184e78163e5039ad19`.
- Purpose: more detailed regional land fill at closer zoom levels.
- Selection: automatically used at 4.0 pixels per nautical mile and above; the 1:110m layer remains active below that threshold.

## Common data notes

- License: public domain; Natural Earth data may be used freely.
- Coordinates: GeoJSON longitude, latitude (WGS 84 / CRS84).
- Geometry: land polygons, including islands and interior water rings.
- These are generalized reference-map datasets, not navigational chart data. They must not be used for route planning, collision avoidance, or weapons-quality geographic calculations.
