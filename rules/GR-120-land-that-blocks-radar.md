# GR-120 — Land that blocks radar

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V sections 4.5.1, 4.5.3 and 5.2.8 for the idea: what has land in between is not seen. The way it is worked out, and the numbers, are our own and PROVISIONAL.

A ship in a fjord or behind an island, and an aircraft low behind a hill, are hidden.

- **What is hidden:** from radar, radar warning receivers, eyes and infrared, for every unit and every missile seeker. What the land hides one way, it hides the other way too.
- **Radio and guidance:** a ship cannot steer a missile, call a ship by VHF, or hold the direct link to a drone through a hill. Satellite links still work.
- **Height counts.** From high enough an aircraft sees over the hills, except for what is close behind them.
- **Tracks stay.** What goes behind land is not forgotten at once. It ages like any other contact.

## How it is worked out

A straight line runs from the height of one unit to that of the other, over an Earth as curved as it is for the horizon ([GR-001](GR-001-surface-horizon.md)). If the ground reaches above the line anywhere, nothing gets through.

- **Ground:** the heights of [GR-053](GR-053-low-flight.md), one for each square minute of arc, in the middle of their band. The lowest band, up to 50 m, counts as 10 m: most of it is flat shore.
- **Land or sea:** the coastline decides, in cells of half a minute, so that fjords and sounds stay open.
- **Close by:** the first 0.3 nm at a ship and the first mile at a unit over land do not count. The maps are no better than that.
- **Bases** put their radars and lookouts on the highest ground within 3 nm.
- Without the maps of heights nothing is hidden, as before.

The code is in [game_land_sight.hpp](../shared/game_land_sight.hpp), and `Simulation::land_between` asks it. The tests are in `tests/test_land_sight.cpp`.

## Limitations

- Heights are means of a square mile, so a narrow ridge or a single peak hides less than it does in nature. Islets that the 1:10 million coastline leaves out hide nothing.
- Radio waves do not bend round the edge of a hill.
- Ground clutter behind a target near the shore (5.2.9.3) still comes only from the screens of a scenario ([GR-004](GR-004-sensor-environment.md)). Those screens still work, besides the real land.
- Range rings do not show the gaps ([GR-023](GR-023-range-rings.md)).
- The computer does not hide behind land on purpose.
- Sonar has a rule of its own: any land stops it ([GR-022](GR-022-sonar-detection.md#land)).
