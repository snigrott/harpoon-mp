# GR-055 — Helicopters refuelling from ships

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 4.9

A Western helicopter can take fuel from any ship of its side, also from one it cannot land on.

- Order it with **Refuel From** on the helicopter's menu, or **Orders > Refuel from Nearest Ship**.
- It flies to the ship at cruise speed, comes down to 40 m, and keeps the ship's course and speed. A hose fills it
  evenly; it is full after 15 minutes. Then it climbs to 300 m and stays within a mile of the ship.
- One helicopter at a time. Others wait beside the ship.
- A new course, route or unit to follow breaks it off. So does evading a missile, but then it comes back. It keeps the
  fuel it has taken.
- On its way there and while it takes fuel it does not turn back at Bingo.
- The ship must have power and a crew: no unmanned vessel, and none that is abandoned or has massive damage.

`refuel_from_ships` in an aircraft record allows it: SH-60B, SH-2F and SH-3H. A US Navy photo shows it with an
[SH-60B](https://www.dvidshub.net/image/9209945/sailors-and-aircrew-attached-light-helicopter-anti-submarine-squadron-47-conduct-hot-flight-refueling-sh-60b);
for the other two it rests on the rulebook, which gives it to all Western helicopters. Soviet helicopters do not have it.

## Limitations

- Crews do not tire, though the rulebook says that this cannot go on for ever. Ships do not run out of fuel for it.
- The sea state makes no difference; the rulebook gives none.
- Computer players use it when a ship is clearly nearer than home ([GR-126](GR-126-escorts-patrols-tankers.md)).
- PROVISIONAL: the height, the distances, one at a time.
- For tanker aircraft see [GR-056](GR-056-tankers.md).

Code: `shared/game_flight.hpp`, `shared/sim/flight.cpp`. Tests: `tests/test_air_operations.cpp`.
