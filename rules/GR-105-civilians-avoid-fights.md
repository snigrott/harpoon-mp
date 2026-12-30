# GR-105 — Civil flights keep out of a fight

**Date:** 2026-12-30  
**Status:** Implemented for airliners; live acceptance pending  
**Source:** House rule, decided by the owner on December 30, 2026. Harpoon V has no rule for it.

An airliner no longer flies on through a battle. It goes round, back to its airway and on to its airport.

## What a crew knows

Never the fight itself, only what it can see or is told:

- **It sees** a missile leave, a gun fire, or something hit, within 40 nm in clear weather and less in rain or haze. At night too: fire shows. A torpedo from below shows only when it hits.
- **It is told:** the first civil crew with a radio that sees it, a merchant within 15 nm included, tells the controllers. A minute later everybody civil who has a working radio knows.
- **If nobody civil sees it, nobody knows.**

A place counts for an hour after the last shot or hit there. Shots within 15 nm of each other are one fight.

## What it does

| Where the fight is | The flight |
|---|---|
| On its way | Goes round every such place, 60 nm off, the shortest way, and takes up its route behind them |
| Around it already | Gets out first, never closer to it |
| At its destination | Lands at the nearest other civil airport with 1,800 m of runway that is out of danger; if there is none within 400 nm, it turns away and leaves the map |
| At the airport it would leave from | Waits on the ground, and is not on the map, until it is quiet |
| Farther than 300 nm ahead | Goes on: it may be over by then |

## Off the airway it is still an airliner

[GR-099](GR-099-airways-and-civil-flights.md) spares who flies like an airliner, and one that turns away leaves its airway. So a contact that has flown like one counts as one for another hour, if it still
flies at such a speed and height, and not towards a ship or base of the side that judges (within 30° and 60 nm). An enemy can use this only by flying away.

## Players

- NEUTRAL is told which flights turn away, and why. BLUE and RED see only the turn: it can give a fight away.
- **An order from a player counts.** A flight that a NEUTRAL player gives a route or a course neither turns away nor leaves the map by itself. Before, one that got a new course vanished.

## Where it is

| What | Where |
|---|---|
| **The decision**, for any kind of unit | `shared/doctrine/civilians.hpp` |
| What crews see and hear, and the new route | `shared/sim/civil_flights.cpp` |
| How to come down to an airport | `shared/air_arrival.hpp`, shared with **Add Air Traffic** |
| Distances and times | `config/civilians.json` (own values in `player/civilians.json`) |
| Tests | `tests/test_civilians.cpp` |

## Limitations

- **Aircraft with a `flight_plan` only.** Merchants report what they see, but sail on. The decision is written for them too.
- Warships do not warn civil traffic, and a warning tells BLUE and RED nothing.
- A missile that passes on its way to somebody else is no reason to turn away.
- Fuel is not counted.
- The distances and times are our own estimates.
