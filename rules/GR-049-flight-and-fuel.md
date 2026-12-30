# GR-049 — Flight and fuel

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 4.2 to 4.4 and 4.7; *Command: Modern Operations* for throttle settings and Bingo

An aircraft turns and changes speed over time, cannot fly slower than it can stay up, and burns
fuel. It goes home by itself before the fuel runs out.

## Speed

The player orders a speed; the throttle follows from it. **Loiter**, **Cruise**, **Full Military**
and **Afterburner** in Unit Status order the speeds that belong to them at the present height.

| Rule | Value |
|---|---|
| Height bands | Low to 2,000 m, medium to 7,500 m, high to 15,500 m, very high above |
| Slowest, aeroplanes | From the record, or 20% of full military power. Helicopters can hover, up to 2,000 m |
| Under 30 m | Below the speed of sound |
| With drop tanks | At most 650 kt low, 640 kt medium, 570 kt above |
| Turning | By physics, with the data in the record: [GR-093](GR-093-turning-and-energy.md), [GR-100](GR-100-propellers-and-rotors.md). Without it: a level turn at 1 + 0.6 × maneuver rating g, never faster than 6° a second |
| Speeding up and slowing down | Jets 6 kt a second, propeller aircraft 2, helicopters 3 |

## Fuel

Fuel is counted in miles at cruise speed.

| Speed | Burned |
|---|---|
| Loiter, three quarters of cruise speed or less | 0.8 × cruise |
| Cruise | 1 |
| Full military power, and hovering, without that data | 3 × for jets, 1.5 × for propellers and helicopters, for each mile |
| Afterburner | 10 × for each mile |
| Jets in the low band | Twice as much |
| Hovering | As at full power |

Jets with the data burn what their engines do at full military power and on afterburner ([GR-093](GR-093-turning-and-energy.md)); the factors for those two are for the others.

Between two settings the use is in between. Drop tanks are used first and dropped when empty.

- **Joker** is told once: 10% of a full load above Bingo.
- **Bingo** is the way home at cruise speed and 10% in reserve. The aircraft then turns back by
  itself, to its own ship or base while the fuel lasts for that, else to the nearest that can take it
  ([GR-050](GR-050-air-operations.md)). If that is lost or full, it diverts.
- **A new course, route or unit to follow calls the return off.** If fuel was already at
  Bingo, the aircraft is not turned back again. The computer's orders do not call a return off.
- **A missile comes first.** An aircraft on its way home still evades ([GR-048](GR-048-evading-and-withdrawing.md)), then goes on home.
- **Without fuel** the aircraft is lost.
- Aircraft with nowhere to land are warned at 20% and carry on.

An aeroplane that follows something slower than itself circles it ([GR-045](GR-045-follow-and-computer-command.md)).

## Data

`game_attributes.flight` in the aircraft record. Without it an aircraft moves as before: at once, and
without fuel. Cruise ranges are calculated from published ranges; each record says what is an estimate.

## Limitations

- The way home is taken over sea and land alike. The wind and the climb are not counted.
- Weapons carried do not slow an aircraft or cost it range: the records have no weights for them.
- PROVISIONAL: loiter speed, turn rates, acceleration, the reserve and the Joker margin.
- For dogfights see [GR-094](GR-094-pilots-at-close-range.md). For refuelling in the air see [GR-055](GR-055-refuelling-from-ships.md) and [GR-056](GR-056-tankers.md). For high ground and low flight see [GR-053](GR-053-low-flight.md).

Code: `shared/game_flight.hpp`, `shared/sim/flight.cpp`. Tests: `tests/test_air_operations.cpp`.
