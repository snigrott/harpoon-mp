# The map

What it shows, and how to change its look.

[All pages of the player's handbook](README.md)

## Units and contacts

Each unit on the map shows its name. Select it or point at it for course, speed and fix details; **Map > Contact Display > Show Full Details on Every Label** shows them all. Aircraft and missiles also show their height in feet and submarines their depth in metres, with an arrow while they climb or dive. For contacts that needs a radar that measures height. A contact that nobody sees or hears any longer dims, with `(lost 45 s)` after its name, and later leaves the map: missiles after 20 seconds, aircraft after 90, ships after 30 minutes, submarines after an hour ([GR-078](../../rules/GR-078-lost-contacts.md)). A cross marks a ship that has been sunk: your own always, an enemy only if one of your units saw it go down ([GR-079](../../rules/GR-079-sunk-ships.md)) or heard it break up ([GR-080](../../rules/GR-080-breaking-up-noises.md)). `(not shared)` marks a contact that some of your units have had no report of; they cannot fire at it until the one that sees it reports. How often it does is the doctrine setting **Radio**; the colored dot in Unit Status shows a unit's own link, a red dot on the map one that is cut off, and **Map > Links** draws lines to drones and guided weapons ([GR-082](../../rules/GR-082-communications.md)).

Range rings belong to the unit under command: one radar, one active sonar, the gun and the weapon limit. **Map > Range Rings** adds every fitted radar and sonar, or the rings of all own units.

**Map > Contact Symbols** has two forms of the same military standard symbols: **MIL-STD-2525 Filled** (the default) and **MIL-STD-2525 Line**, unfilled like the original Harpoon. **Classic Silhouettes** are small dark ships and aircraft, and belong to Harpoon Classic. A contact starts as a question mark and its symbol becomes more exact as you learn more: a ship, then for example a cruiser (CG). Each ship and aircraft has its own in the database, under `map_symbol`. See [GR-005](../../rules/GR-005-contact-presentation.md).

## Themes and colors

**Game > UI Theme** changes the look of the whole client while you play: CMO Style (the default), Night, or Harpoon Classic. The map uses the theme's colors unless you pick others under **Map > Map Colors**, which has the map of every theme and also offers two charts in the manner of military paper charts, and Dark Blue. **CADRG Modern Chart** has colorful heights with height lines, green level ground and depth lines over faint steps of blue. **CADRG Classic Chart** has the muted colors of the older sheets, with a one-color sea. With filled symbols the CMO Style theme takes its land from the modern chart; choose **CMO Style, Dark Land** under **Map Colors** for plain theme land. A theme is more than its map: it also sets panels, letters, unit colors and, for Harpoon Classic, the windows.

**Harpoon Classic** looks like the Windows editions of the nineties, with their windows: a command bar, the Strategic map with an arrow pad, the Group map with zoom boxes, the Unit map, which follows what you select, and the Report. **Display…** there opens Contact Report and **Full…** Unit Status. Both maps take the same clicks. It starts with its own cyan chart; **Map Terrain > Topographic** shows the relief of the land. Each kind of theme remembers its own panels, symbols and map colors. It changes only what you see ([review](../CLASSIC_EDITION_REVIEW.md)).

## Layers

**Map > Map Terrain > Bathymetric** is for the sea: labelled depth lines in every theme, more of them as you zoom in, and flat land in the brown of nautical charts. Depths are in metres.

**Map > Place Names and Borders** shows towns, names of seas, borders, rivers, lakes and built-up areas in every theme. It is on at first. They are for orientation only: a lake is still land to a ship. Borders follow who holds the ground; disputed ones are dotted.

**Map > Shipping Lanes** and **Map > Military Ranges and Exercise Areas** show where merchants usually sail and where they usually do not. Lanes are violet, ranges are hatched magenta, and exercise areas, which ships do pass through, only have a dotted edge. Both are on at first. The bar at the bottom of the map names the area under the pointer. A merchant far from any lane, or a "fishing boat" in the middle of one, deserves a closer look ([GR-095](../../rules/GR-095-sea-lanes-and-ranges.md)).

**Map > Airways and Airports** shows the airways of the world as on a chart of 2013, airports with their runways and, closer in, waypoints. It is off at first. The bar at the bottom of the map names what is under the pointer. In the Scenario Editor, **Add Air Traffic…** (Ctrl+Shift+A) puts airliners on them ([GR-099](../../rules/GR-099-airways-and-civil-flights.md)).

**Map > Latitude and Longitude Grid** draws the lines in every theme: Automatic, which gets finer as you zoom in, or a fixed step from 30 degrees to 5 minutes. Small marks divide the space between the lines, as on a chart. A fixed grid gets coarser while its lines would be too close together to read.

## Distances

Ranges, bearings and travel times are those on the globe, along the shortest way (a great circle). Range rings are true circles everywhere on the map.

A flat map of a round Earth cannot be right in every way. Ours keeps shapes and angles, also near the poles, so:

- Lines of longitude run together toward the pole. Away from the middle of the map, north is along these lines and not straight up. Courses and bearings are drawn to match.
- Far from the middle, everything is drawn a little larger. The scale bar is for the middle of the window.
- A long route is a slight curve, because that is the shortest way.
- You can zoom out and move the map to a quarter of the way round the globe, 5,400 nm, from the middle of the scenario.
