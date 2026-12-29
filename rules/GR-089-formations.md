# GR-089 — Stations and the Formation Editor

**Date:** 2026-12-29  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, after the Formation Editor of Harpoon Classic. Extends [GR-045](GR-045-follow-and-computer-command.md).

## Station

A unit that follows others can now be given a **place** instead of a mere distance: so many miles on a bearing
from the guide.

- **Relative:** counted clockwise from the guide's bow. The place turns with the guide.
- **True:** counted from north. The place stays on that side however the guide steers, for example toward a threat.
- The unit steers for its place at up to its own top speed and then takes the guide's course and speed. A submarine
  closes at no more than 5 kt faster than the guide, as when following.
- An aeroplane too fast for the guide circles its place with a radius of 1 nm, or as tight as it can turn.
- With several guides the place is counted from the middle of them and their average course.
- Everything else is as in GR-045: distances from 0.5 to 50 nm, what ends it, and that it gives no permission to fire.
  Without a station, following works exactly as before.
- After evading an attack or looking at a contact, the computer sends a unit back to its station.

## Formation Editor

**Orders > Formation Editor** (F4). The unit under command is the guide; units selected with a box, or else those within 40 nm, can
be placed. Drag one on the grid, or select it in the list and click the grid. **Execute** sends the orders. The names of the rings (main body, air
defense, anti-submarine, picket) are a guide for the player only: nothing in the game depends on them.

Move the formation by ordering the guide. The guide does not wait: give it a few knots less than the slowest escort can make.

## In scenarios

```json
{ "ship_id": 664, "name": "Petrov", "follow": { "units": [4], "distance_nm": 6, "bearing_deg": 315 } }
```

`bearing_true: true` counts it from north.

## Limitations

- Places are points, not sectors: an escort does not patrol to and fro in its place.
- The guide does not slow down for escorts that fall behind.
- When the guide is sunk, its escorts hold their course. No other ship takes over.
- Escorts keep clear of land by themselves, but not of each other when places are too close.
- The scenario editor does not show stations yet; the file takes them.

Code: `shared/game_follow.hpp`, `shared/sim/movement.cpp` (`follow_others`), `client/v2/FormationEditor.cpp`, `client/v2/Formation.hpp`.
Tests: `tests/test_computer.cpp`, `tests/test_group_orders.cpp`.
