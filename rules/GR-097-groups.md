# GR-097 — Groups

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, after the groups of Harpoon Classic. Formations are [GR-089](GR-089-formations.md), missions [GR-044](GR-044-missions-and-inheritance.md).

A group is a list of own units that players order together. The server keeps it, so it is there after a new connection, in a saved
game, and for every player of the side. The other side is told nothing of it.

## For the player

- Select units (Shift and drag, or Shift-click) and choose **Join Group** (F7). They get the lowest free number.
- A click on one of them takes command of all. The unit list marks them **G1**, and right-click > **Group** lists every group.
- **Leave Group** takes out the unit under command. **Split Group** (F8) ends the group for everybody. Esc only lets go: the group stays.
- A unit is in one group at most. One unit alone is none.
- Joining is staff work: it reaches units without a link, takes effect at once also while time stands still, and changes no other order.
- Aircraft stay in their group while on deck and are ordered with it again when they fly. Bases cannot join.

An order for a group is still one ordinary order for each unit, sent by the client. Its limits are those of single orders.

## Along a shipping lane

Right-click a ship > **Course and Speed > Sail the Shipping Lane** gives it a route along the nearest lane within 100 nm, either way, as the Scenario Editor
does ([GR-095](GR-095-sea-lanes-and-ranges.md)). The others of its group sail beside it. In narrow waters use a formation instead and order the guide.

## In a scenario

`"group": 1` on two or more units of a side.

## Limitations

- Groups have numbers, not names. The Scenario Editor keeps `group` but has no field for it.
- The computer does not use groups. One attack by several ships is still ordered ship by ship.

Code: `shared/sim/orders.cpp` (`order_group`), `client/v2/GroupOrders.hpp`, `client/v2/LaneMenu.hpp`. Tests: `tests/test_computer.cpp`, `tests/test_group_orders.cpp`.
