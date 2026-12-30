# GR-095 — Shipping lanes and military ranges

**Date:** 2026-12-29  
**Status:** Implemented; live acceptance pending  
**Source:** House rule. Builds on [GR-091](GR-091-shipping-traffic.md), real shipping traffic.

A scenario needs a reason for every ship. Large merchants keep more or less to the lanes. Fishing boats may be anywhere, but
stay out of the lanes, or they get run over. Civilians normally stay out of military ranges. So whoever does otherwise is worth a look.

## On the map

**Map > Shipping Lanes** and **Map > Military Ranges and Exercise Areas**, in the game and by right-click in the Scenario Editor.
Both are on at first. The bar at the bottom of the map names the area under the pointer.

| Drawn as | Meaning |
| --- | --- |
| Violet band with a dashed line | Main lane; the widest are the busiest. Official recommended routes look the same |
| Thin dashed line | Minor lane |
| Dotted line | Lane that this project estimated |
| Violet boxes | Traffic separation: lanes and, darker, the zone between them |
| Magenta, hatched | **Range**: firing, danger, restricted or defence area. No civilians, usually |
| Magenta, dotted edge | **Exercise area**: the navy or air force practises there, but ships pass through |

They are for orientation and for making scenarios. The game itself does not ask them: a ship may sail anywhere, no range fires at
anybody. Civilian ships that nobody commands follow the lanes, and a ship may hide in one ([GR-097](GR-097-hiding-among-merchants.md)). The world shown is that of today, whatever the date of the scenario.

## In the Scenario Editor

- **Add Shipping…** (Ctrl+Shift+U) puts neutral ships into the part of the map on the screen.
  - *Merchants* start on a lane, busy lanes more often than others, a mile or two to the right of its middle, so ships going the other
    way pass. Each gets a class and a speed that fit, a route along the lanes for up to 500 nm, and a voyage between two ports on its way.
  - *Fishing boats* trawl up and down a small box, at least 8 nm from any lane, 2 nm from land and in less than 600 m of water.
  - Nobody starts in a range. Lanes that cross one are sailed all the same, as in reality: ranges are closed only while in use.
  - Undo takes them all away again.
- **Sail the Shipping Lane**, in the right-click menu of a ship or submarine within 100 nm of a lane, gives it a route along the lane,
  either way, for up to 1,500 nm or 16 points. For a convoy, give it to the guide; the escorts keep their stations ([GR-089](GR-089-formations.md)).
- The checks note a neutral ship that starts in a range.

A pirate hunt, for example: open the Gulf of Aden, add shipping, then put the pirate's mother ship among the fishing boats.

## Where it comes from

`maps/regional/sea_use.json`, made by `tools/map_import/generate_sea_use.py`, read by `shared/sea_use.hpp`. Placing ships is
`shared/scenario_shipping.hpp`. Sources, licences and addresses are in the tool.

- **Lanes of the world:** P. Benden after a map of the CIA (CC BY 4.0). Where a lane crossed land, the tool leads it around, or cuts it
  at a canal. Off the coast it is accurate to some 10 or 20 nm.
- **Official routes and traffic separation:** Norway (Kystverket) and the United States (NOAA).
- **Our own estimates**, dotted: from the Norwegian routes to the North Sea, the Skagerrak and Murmansk; the Persian Gulf; the Black Sea.
- **Ranges:** Norway (Forsvarsbygg), 16 countries of Europe (EMODnet) and the United States (NOAA, 33 CFR 334).
- **Exercise areas:** the FAA's Warning Areas that reach down to the sea, and the squares into which France divides its waters.
- **Areas closed by a warning:** the lists of navigational warnings that NGA had in force on 29 December 2026 (HYDROLANT, HYDROPAC, HYDROARC, NAVAREA IV and XII):
  gunnery, missiles, rockets and other hazardous operations. They add 41 areas off India, Pakistan, Bangladesh, Saudi Arabia, Morocco, Greece, Venezuela, Russia, California
  and in the open Pacific. Those larger than a small sea count as exercise areas. They are a **snapshot**: most last days or weeks, and the name gives the number of the warning.
- **Ports:** Natural Earth.

**Missing:** military areas of everybody else. Those of the United Kingdom are not free to use; for China, Japan and most of Russia no open source was
found, and NGA had no warning in force there. An empty sea there does not mean there is no range. Lanes are missing in the Danish straits and wherever only local traffic sails.
**Not for navigation.**
