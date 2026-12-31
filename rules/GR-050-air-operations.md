# GR-050 — Air operations

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 4.6; the Air Operations window of *Command: Modern Operations*

Aircraft can be on deck or on the ground. They are made ready, launched, land again, and are
refuelled and armed for the next flight.

## Where an aircraft starts

- An aircraft that a scenario puts in the air starts in the air. With `based_on` it has a home as well.
- An aircraft with `based_on` and neither height nor speed starts aboard: `parked`, `armed` or `ready`.
- Aircraft in a ship's record are not added by themselves; the scenario names each one.

Aircraft aboard are not on the map. Nobody can detect or hit them, but they are lost with their ship or base.

## Making ready

| Work, minutes | Very small | Small | Medium | Large |
|---|---|---|---|---|
| Refuel after a flight | 10 | 20 | 30 | 90 |
| Arm: air-to-air | 20 | 30 | 40 | 40 |
| Arm: bombs and rockets | 20 | 30 | 40 | 180 |
| Arm: guided weapons | 30 | 50 | 60 | 240 |
| Arm: torpedoes and depth charges | 20 | 20 | 40 | 60 |
| Alert, then 5 more | 20 | 40 | 40 | 120 |

Fuelling and arming go on side by side, the alert comes after. Helicopters need half the alert time.
A ready aircraft can leave at once: Ready 5. It is held for an hour and then stands down; its weapons stay on. An aircraft that comes
back with all its weapons needs no arming.

**Ready 5 watch.** Every land base keeps one aircraft at Ready 5 by itself. The next is made ready in time to take
over, or as soon as the one on watch leaves. `ready_aircraft` of a base or ship in the scenario sets another
number; 0 is none, and ships have none unless it is given. There are gaps where the relief takes longer than
the hour: at a base with a single aircraft, and at one with only large ones, which need 125 minutes.

## Leaving and landing

- Aeroplanes need a runway as long as their record says, one a minute. Helicopters need a spot; each spot
  takes one every three minutes.
- Carriers have catapults and arresting gear instead of a runway ([GR-057](GR-057-carriers.md)).
- After take-off an aircraft climbs and circles near by until it gets orders.
- **Sea state.** Ships up to B size are safe up to sea state 4, A size 5, smaller ships 3; medium and large
  aircraft one more. Stabilizers at 8 kt or more and gear that hauls helicopters down add to that where
  the ship's record has them. Each step above is a 20% risk that the aircraft is lost, on leaving and on
  landing. Launching at such a risk takes an extra tick.
- **No flying** from a ship without power, abandoned or with massive damage, or from a base that has lost half
  its damage points ([GR-052](GR-052-land-bases.md)).

## Limitations

- Computer players launch aircraft to strike ships, to intercept aircraft ([GR-086](GR-086-computer-air-strikes.md)) and to attack bases ([GR-125](GR-125-computer-attacks-bases.md)).
- Ships and bases never run out of stores or fuel for aircraft.
- Every aircraft carries the weapons of its record; other loads cannot be chosen before a flight.
- No ship record has figures for stabilizers or haul-down gear yet, so none gets the bonus.
- PROVISIONAL: one aircraft a minute on a runway.
- Not modelled: seaplanes, lifts, and helicopters larger than the deck.

Code: `shared/game_air_operations.hpp`, `shared/sim/flight.cpp`,
`client/v2/AirOperationsWindow.hpp`. Tests: `tests/test_air_operations.cpp`.
