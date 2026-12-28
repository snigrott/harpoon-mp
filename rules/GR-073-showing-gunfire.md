# GR-073 — Showing gunfire

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** Project decision; not a Harpoon V rule. Log messages that name the ships, and marks on the map, follow Command: Modern Operations.

## Decision

A player sees that guns are firing, on the map and in the log. **Detection and hit chances are unchanged.**

**On the map**, for a second and a half of real time at any game speed:

- a flash at the ship that fires and a dashed line to where it aims
- white rings for shells in the water, a red burst for a hit
- larger marks for heavier guns (from 75 mm and from 200 mm)

*Map → Contact Display → Show Gunfire* switches this off.

**In the log:**

- one line when a ship opens fire, then one a minute with its salvos and hits
- one line when an own ship comes under fire. Each hit on it is reported as before
- after three minutes without a salvo, the next one counts as opening fire again

## What a side gets to see

| Fire | Shown |
|---|---|
| Of its own ships | Yes |
| At its own ships, by a ship it has a position for | Yes, from the position it knows |
| At its own ships, by anybody else | Only where the shells fall: "under fire from an unseen ship" |
| Between others | Only if it has seen both by eye within the last 30 seconds |

Positions are those the side knows, never the true ones of an enemy. Ships go by their contact names.

## Limits

- Guns that defend against missiles are not shown; the log reports them as before.
- Hits on the enemy count as observed at any range and in any weather.
- The turn e-mails have the log lines, not the marks.
- A mark that is lost on the network is not sent again.

Network protocol 68, a new packet. Code: `shared/map_effect.hpp`, `shared/sim_fire_reports.inc`, `drawEffects` in `client/v2/TacticalPlotWidget.cpp`. Tests: `tests/test_fire_reports.cpp`, `tests/test_map_mouse.cpp`.
