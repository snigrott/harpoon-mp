# Map data

Which version we have, its terms and how to fetch it again: [SOURCES.md](../SOURCES.md#data-files-and-how-to-update-them). This page describes the files.

## Natural Earth coastline

The client and the server both use Natural Earth 1:10m land polygons, version 5.1.1,
in `regional/ne_10m_land.geojson`. 1:10m means 1:10 million: expect errors of a few
hundred metres. The file already includes Natural Earth's minor islands.

To rebuild it, unpack
[ne_10m_land.zip](https://naciscdn.org/naturalearth/10m/physical/ne_10m_land.zip) and run
`tools/map_import/generate_land.py`. License: public domain.

Ships run aground on it ([GR-041](../rules/GR-041-grounding.md)). The server warns when a ship starts on land.

## Names, borders and rivers

`regional/reference.json` has 7,342 towns, the names of seas, land borders, rivers, lakes and built-up areas, all from
Natural Earth 1:10m, version 5.1.2, simplified to a few hundred metres. Only the client uses it, for orientation.
Borders are Natural Earth's, which shows who holds the ground, not who claims it.

To rebuild it, download the six files named in `tools/map_import/generate_reference.py` and run that. License: public domain.

## Shipping lanes and military areas

`regional/sea_use.json` has the shipping lanes of the world, official traffic lanes of Norway and the United States, about 1,000 ports, and
military ranges and exercise areas of the United States, Norway and 16 countries of the European Union
([GR-095](../rules/GR-095-sea-lanes-and-ranges.md)). The client draws it and the Scenario Editor places ships by it.

To rebuild it, download the files named in `tools/map_import/generate_sea_use.py` and run that; it takes about four minutes.
Sources and licenses are in that file, in the data itself and in [SOURCES.md](../SOURCES.md). **Not for navigation.**

## Airways and airports

`regional/airways.json` has the airways and waypoints of the world of October 2013, `regional/air_use.json` airports, runways and the
cities that airlines connect ([GR-099](../rules/GR-099-airways-and-civil-flights.md)). Client and server both use them.
To rebuild them, see `tools/map_import/generate_airways.py` and `generate_air_use.py`.

**Licenses differ:** `airways.json` is under the [GNU GPL 2 or later](licenses/GPL-2.0.txt), `air_use.json` under the
[Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/). Do not join them into one file. **Not for navigation.**

## World sea depths

`depth/world_depth_bands.bin` holds the depth of the sea for the whole world, one value to the
arc-minute (1 nm), in 42 bands from 0 to 11,000 m. The server and the client both use it
([GR-046](../rules/GR-046-sea-depths.md)). It is a small format of our own, described in
`tools/map_import/generate_sea_depths.py` and read by `shared/game_sea_depth.hpp`.

Where the data is too coarse and calls a fjord or strait land, the depth is that of the
nearest sea within 10 cells. The coastline above decides what is sea.

Source: the same NOAA ETOPO 2022 file as for the land heights below. To rebuild it, run
`tools/map_import/generate_sea_depths.py` on that file. **Not for navigation.**

## World land heights for aircraft

`height/world_land_heights.bin` tells the server how high the land is, so that aircraft stay clear of it
([GR-053](../rules/GR-053-low-flight.md)). It has the layout of the sea depths. It is made from the same
NOAA ETOPO 2022 file by `tools/map_import/generate_land_heights.py` and read by `shared/game_land_height.hpp`.
**Not for navigation.**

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
