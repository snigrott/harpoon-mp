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

**Form a Screen** proposes a place for every ship by its type. Nothing is ordered until Execute, and each can still be moved.

| Ring | Who | Where |
|---|---|---|
| Main body | Carriers, battleships, landing ships, auxiliaries, merchants | All around, astern first |
| Air defense | Cruisers and destroyers | All around |
| Anti-submarine | Frigates, corvettes and smaller warships; without any, every other destroyer | Ahead, up to 75° to each side |
| Picket | Own submarines | Farthest ahead |

Each stands in the middle of its ring. "Ahead" is where the screen **faces**: the guide's bow unless another direction is chosen. The rings grow until ships
are a mile apart. Aircraft, unmanned vehicles, and ships that make less than 5 kt are left out. The type alone decides, not the weapons aboard.

Move the formation by ordering the guide.

## Speed

- The guide goes no faster than the slowest ship or submarine that keeps **station** on it, whatever damage, sea or battery leave that one.
  It also waits: up to a fifth slower while an escort is more than a quarter of a mile out of its place, all of it from one mile.
- The order itself is kept. When the slow escort leaves the formation or recovers, the guide goes at the ordered speed again.
- Nobody waits for a ship that makes less than 5 kt, for aircraft, or for unmanned vehicles.
- A guide does not hold back while it evades, runs from an attack, rams, or steers for flying.
- An escort that follows at a mere distance, without a station, does not count (GR-045).

To go faster, let the slow escort **Leave Formation**.

## When the guide is lost

When it is sunk or abandoned, another ship takes over: surface ships before submarines, then the one with the most damage points. It takes the
ordered course and speed and the route, or the station if the lost guide kept one itself. If the lost guide was running from an attack, the new one
keeps its own course and speed. Everybody else keeps the same place on the sea, counted from the new guide. Escorts that are evading at that moment
come back to the new guide. Ships without a bridge, and those below 5 kt, cannot take over; if nobody can, the escorts hold their course.

## In scenarios

```json
{ "ship_id": 664, "name": "Petrov", "follow": { "units": [4], "distance_nm": 6, "bearing_deg": 315 } }
```

`bearing_true: true` counts it from north.

## Limitations

- Places are points, not sectors: an escort does not patrol to and fro in its place.
- The speeds, distances and the choice of the new guide are provisional.
- Nobody chooses the new guide in advance. Give the others another one in the Formation Editor afterwards.
- Escorts keep clear of land by themselves, but not of each other when places are too close.
- In the scenario editor, units already in a formation stay where they are when the guide is moved, until **Apply** is chosen again.

Code: `shared/game_follow.hpp`, `shared/sim/movement.cpp` (`keep_formations`, `replace_guide`, `follow_others`), `client/v2/FormationEditor.cpp`, `client/v2/Formation.hpp`.
Tests: `tests/test_computer.cpp`, `tests/test_group_orders.cpp`.
