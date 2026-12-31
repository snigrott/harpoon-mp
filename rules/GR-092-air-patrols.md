# GR-092 — Air patrols by turns

**Date:** 2026-12-29  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, after the formation air patrols of Harpoon Classic. Uses [GR-050](GR-050-air-operations.md) and [GR-089](GR-089-formations.md).

Several aircraft take turns at one place around a ship or base: so many miles on a bearing from its bow, or from north.

## Order

**Air Operations** (F6): select aircraft, aboard or in the air, and choose **Patrol…**. Set the ship or base, the place, and how many are kept up at a time (1 to 4).
Aircraft with the same place belong to one patrol, whatever deck they come from. The last number given applies to all of them.

## Turns

- The next aircraft leaves in time to be there 5 minutes before the one on patrol has to turn back for fuel. Making ready counts, so work may begin long before.
- With several up, the one that must leave first is relieved by the one that can come first, and so on.
- When its relief is there, an aircraft goes home, is refuelled and takes its turn again. It also goes home when it has no missiles or torpedoes left.
- A relief flies at the height of the one it relieves. Set the height of one, and the others follow.
- An aircraft at Ready 5 is used first. When its hour is nearly up and it will be needed before it could be ready again, it leaves early.
- On patrol, helicopters too fly circles around their place unless the ship is faster: hovering takes more fuel.
- With too few aircraft there are gaps. Two SH-60B cover a place 15 nm from their ship without one, four F-15C a place 40 nm from their base.

The patrol gives no permission to fire: that stays with the rules of engagement.

## What changes or ends it

- A new place in the Formation Editor for one that is there moves the whole patrol.
- A course, a route or someone else to follow, given by the player, ends the turns of that aircraft. So do **Stand Down**, **End Patrol** and handing it to the computer. The others go on.
- **Return and Land** and refuelling in the air do not end it. An aircraft that evades a missile goes back to its place.
- When the ship is lost, the patrol goes on at the same place on the sea around the new guide, if an escort took over (GR-089). Otherwise it ends and the aircraft go home.
- An order for a place too far out is refused: the way there and back with the reserve may take no more than 80% of the range.

## Limitations

- The place is a point, not a sector to search.
- Scenario files cannot set patrols up. The computer orders its own ([GR-126](GR-126-escorts-patrols-tankers.md)).
- PROVISIONAL: the margin of 5 minutes, the 80%, and 3 nm as being there.

Code: `shared/sim/flight.cpp` (`run_air_patrol`), `shared/sim/orders.cpp` (`order_patrol`), `client/v2/AirOperationsWindow.hpp`. Tests: `tests/test_air_operations.cpp`.
