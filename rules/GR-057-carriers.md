# GR-057 — Carriers

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 4.6.1 to 4.6.4; ships and aircraft from Wikipedia (listed in [SOURCES](../SOURCES.md))

Two carriers are in the catalogue: USS Nimitz with Tomcats, Intruders and Sea Kings, and the Soviet Kiev with
Forgers and Helix helicopters. `tests/scenarios/two_carriers.json` sets them against each other.

## Who can use which deck

| Way | Needs | Rate |
|---|---|---|
| Catapult | A catapult, and an aircraft made for it | One every 2 minutes from each catapult |
| Arresting gear | The same for landing | One a minute |
| Fly-off | A flight deck, and an aeroplane that takes off vertically | One every 30 seconds |
| Helicopter spot | A helicopter, or a landing by such an aeroplane | One every 3 minutes for each spot |

- With a **dual** deck like that of Nimitz, aircraft leave from the bow while others land. Meanwhile only the two bow catapults work.
- On a **straight** or **angled** deck they take turns. Whoever wants to land goes first.
- Nobody lands or uses a catapult during a fly-off.
- Kiev has neither catapults nor arresting gear, so only Forgers and helicopters can use her.

## Wind over the deck

Catapults and arresting gear need 30 kt of wind along the deck. That is the ship's own speed plus the head wind.

The scenario sets the wind with `wind_from_deg` and `wind_kts`. With a direction only, it has the usual strength for
the sea state. Without a direction it is calm, and the ship has to make the 30 kt herself.

**The ship sees to it by herself**, as in *Command: Modern Operations*. When an aeroplane is about to leave by catapult or
comes in to land, she keeps her course if that gives enough wind, if necessary at a higher speed. Otherwise she turns into
the wind. Afterwards she goes back to the course and speed that were ordered. An order given meanwhile is kept for then.

She does not do this towards land within 5 miles, while she evades or rams, or when she cannot steer.
If she cannot make 30 kt even into the wind, aeroplanes stay aboard, and those in the air go to another base.

**Air Operations** (F6) shows the wind over the deck and who waits for it. Unit Status shows the ordered course while she is off it.

## Data

- Ships: `characteristics.flight_deck` with `type` (`straight`, `angled`, `dual`), `catapults`, `bow_catapults`, `arresting_gear` and `helicopter_spots`.
- Aircraft: `carrier_gear`. The F-14A, A-6E and F/A-18E have it. The J-15 does not: it leaves over a ski-jump, which the game does not have yet, so for now it flies from bases.
- Many figures of the new ships, aircraft, missiles and radars are estimates ([GR-032](GR-032-estimates.md)); each record says which.
  No public range was found for the Top Sail and Head Lights radars or the radar of the Intruder.

## Limitations

- Computer players launch aircraft as in [GR-086](GR-086-computer-air-strikes.md). Their carriers do turn into the wind for a landing.
- Not modelled: moving parked aircraft out of the way (14 to 19 minutes for every 12), the limit of one armed squadron aboard,
  lifts, a sideways wind, and helicopters or Forgers leaving into the wind.
- The Forger has no radar and nothing that warns it of one. Its missile reaches 5 miles.
- Kiev has only the eight Sandbox missiles in her launchers, not the eight reloads, and no nuclear rockets.
- PROVISIONAL: the usual wind of each sea state, when the ship turns for a landing (10 miles, or 4 minutes before it), and the
  5 miles of sea room.

Code: `shared/game_air_operations.hpp`, `shared/sim/flight.cpp` (`mind_flight_deck`). Tests: `tests/test_air_operations.cpp`.
