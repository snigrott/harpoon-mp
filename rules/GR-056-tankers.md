# GR-056 — Tankers

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 4.8; KC-135R figures from Wikipedia ([Stratotanker](https://en.wikipedia.org/wiki/Boeing_KC-135_Stratotanker), [aerial refueling](https://en.wikipedia.org/wiki/Aerial_refueling))

An aircraft can fill up from a tanker of its side in the air. Order it with **Refuel From** on its menu, or
**Orders > Refuel from Nearest Tanker or Ship**.

## Gear

A tanker has one kind fitted for a flight, a boom or a drogue. The aircraft must be made for it: the F-15C for the
boom, the F-14A for the drogue. The scenario chooses with `refuelling_gear`; a boom is the default.

## Alongside

The aircraft flies to the tanker, takes its height, course and speed, and connects. The tanker flies on as ordered; it may circle.

| | Connect | Boom | Drogue |
|---|---|---|---|
| Large aircraft | 6 min | 18 min | 24 min |
| Smaller ones | 3 min | 3 min | 6 min |

- The fuel flows evenly and fills it up, drop tanks included if it still has them. Then it stays within a mile of the tanker.
- One at a time. Others wait a mile away.
- A new course, route or unit to follow breaks it off. So does evading a missile, but then it comes back. It keeps the fuel it has taken.
- On the way there and while it takes fuel it does not turn back at Bingo. It does not check whether it can reach the tanker.

## How much

The rulebook has a table of factors for each pair of aircraft. The game works by weight instead: the fuel of an aircraft
divided by its cruise range is what it burns for a mile. A mile for the KC-135R weighs 9.5 kg, one for the F-15C 5.4 kg.
So each mile of the tanker's fuel is 1.8 miles for an Eagle.

The tanker keeps what it needs to fly home with its reserve, and then gives no more. Unit Status shows how many tonnes it has to give.

## Data

`takes_fuel`, `gives_fuel` and `characteristics.fuel_kg` in the aircraft record. The KC-135R is the only tanker. The default
scenario has one with a boom at Keflavik and one with a drogue at Lossiemouth. They do not stand Ready 5 watch
([GR-050](GR-050-air-operations.md)).

## Limitations

- No Soviet aircraft in the catalogue can refuel in the air, so RED has no tanker.
- Computer players use tankers for strikes that are out of reach otherwise ([GR-126](GR-126-escorts-patrols-tankers.md)).
- Not modelled: tankers with several hoses, fuel stores under fighters, and changing the gear at a base during the game.
- PROVISIONAL: how close it must be (0.5 nm, 150 m in height, 20 kt).

Code: `shared/game_flight.hpp`, `shared/sim/flight.cpp`. Tests: `tests/test_air_operations.cpp`.
