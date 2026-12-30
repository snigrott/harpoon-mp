# GR-093 — How aircraft turn, and what it costs

**Date:** 2026-12-29  
**Status:** Implemented; live acceptance pending  
**Source:** Physics of flight, with the data of each aircraft. Replaces Harpoon V 4.4 (180° in 30 seconds) and the throttle factors of 4.7 for aircraft that have the data.

This is the first step to dogfights. Propeller aircraft and helicopters follow in [GR-100](GR-100-propellers-and-rotors.md). Each jet turns, slows down and burns fuel by its own wing, thrust, weight and g limit.

## In play

| Turn | When | What it does |
|---|---|---|
| Ordinary | Every ordered course, route and return | At most 4 g, and never more than the engines can keep up at that speed and height, so it costs no speed |
| Hard | Throwing off a missile ([GR-048](GR-048-evading-and-withdrawing.md)), and in a dogfight ([GR-094](GR-094-pilots-at-close-range.md)) | As hard as wing and airframe allow, on full power. It bleeds speed until the wing gives only half the g limit; from there on, only as hard as the engines can keep up |

- **Slow:** the wing sets the limit. **Fast:** the g limit of the airframe does. In between lies the speed at which it turns fastest.
- **High up** the air is thin: less lift, less thrust and wider turns.
- **Full tanks** make it heavy, and it turns worse. It gets lighter as it burns fuel.
- **Under 2,000 m between hills** the limit of [GR-053](GR-053-low-flight.md) still holds.

## Best turn rates

Degrees a second with half the fuel and the usual load, and the speed for it. *Hardest* bleeds speed; *sustained* is on afterburner, or full power without one.

| Aircraft | Hardest, sea level | Sustained, sea level | Hardest, 15,000 ft | Sustained, 15,000 ft |
|---|---|---|---|---|
| F-14A | 23 at 303 kt | 16 at 283 kt | 18 at 398 kt | 11 at 353 kt |
| F-15C | 24 at 405 kt | 16 at 290 kt | 17 at 590 kt | 11 at 365 kt |
| F/A-18E | 25 at 330 kt | 15 at 310 kt | 18 at 450 kt | 10 at 390 kt |
| MiG-29 | 24 at 405 kt | 17 at 300 kt | 17 at 590 kt | 11 at 375 kt |
| Su-27 | 24 at 405 kt | 15 at 305 kt | 17 at 590 kt | 10 at 380 kt |
| J-11B | 24 at 405 kt | 16 at 305 kt | 17 at 590 kt | 10 at 385 kt |
| J-15 | 23 at 375 kt | 14 at 300 kt | 16 at 535 kt | 9 at 375 kt |
| Su-35S | 24 at 405 kt | 14 at 325 kt | 17 at 590 kt | 9 at 405 kt |
| MiG-31 | 16 at 335 kt | 11 at 380 kt | 12 at 465 kt | 7 at 475 kt |
| A-6E | 22 at 318 kt | 11 at 253 kt | 16 at 428 kt | 7 at 318 kt |
| Tu-22M3 | 10 at 240 kt | 10 at 240 kt | 8 at 300 kt | 8 at 330 kt |

**Check.** For the F-14A at 10,000 ft and 53,873 lb, sustained figures of 3.9, 4.9 and 5.2 g are published at Mach 0.5, 0.6 and 0.7. The test holds the model to within 0.6 g of them.

## Fuel

Up to cruise speed as in [GR-049](GR-049-flight-and-fuel.md), from the published range. At full military power and on afterburner an aircraft burns what its engines do: thrust × specific fuel consumption, less in thin air, a little more at speed. In a hard turn the throttle is fully open, whatever the speed.

Minutes from full internal tanks at 15,000 ft, flat out; before, by the rulebook's factors, in brackets:

| Aircraft | Military power | Afterburner |
|---|---|---|
| F-14A | 67 (44) | 9 (8) |
| F-15C | 42 (37) | 9 (7) |
| F/A-18E | 53 (42) | 12 (9) |
| MiG-29 | 31 (26) | 7 (5) |
| Su-27 | 57 (62) | 12 (12) |
| Su-35S | 57 (64) | 14 (12) |
| MiG-31 | 82 (43) | 17 (7) |

## Data

In `game_attributes.flight.performance` of the aircraft record: wing area, g limit, weight of the usual load, thrust and fuel use of one engine, and `estimated`, the list of those for which no published figure was found. `ordinary_turn_g` is for aircraft that are usually flown gently, such as airliners and tankers at 1.3 g. Wingspan, empty weight, fuel weight and the number of engines come from `characteristics`.

**Missing data is flagged, not made up.** [AIRCRAFT_DATA_GAPS.md](../docs/AIRCRAFT_DATA_GAPS.md) lists every estimate, and every aircraft without the data: none at present. Those without turn by their maneuver rating as before, and the game log names them when a scenario loads.

What all aircraft share (drag, how thrust falls with height, the 4 g of an ordinary turn) is in `config/flight.json`; `player/flight.json` changes it.

## Limitations

- Drag, wing efficiency and thrust with height are the same for all jets. They are fitted to the F-14A and F-14D figures, the only ones found (posted in a flight simulation forum). PROVISIONAL.
- The swing wings of the F-14 and Tu-22M count as spread. Movable nozzles, as on the Su-35S, give nothing yet: they matter at speeds below a dogfight's best.
- The weight of the load stays the same when weapons are fired. Drop tanks add their fuel's weight but no drag.
- Turns are level. Trading height for speed is not modelled.
- Speeding up in a straight line is as in GR-049.
- Whether an air-to-air missile hits still goes by the maneuver rating ([GR-090](GR-090-air-to-air-missiles.md)).

Code: `shared/game_flight_performance.hpp`, `shared/game_flight.hpp`, `shared/sim/flight.cpp`. Tests: `tests/test_air_operations.cpp`, `tools/aircraft_data_gaps.py --check`.
