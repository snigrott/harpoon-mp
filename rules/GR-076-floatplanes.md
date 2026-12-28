# GR-076 — Floatplanes, and the aircraft of the Denmark Strait

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Extends:** GR-050, GR-071

## Decision

Cruisers and battleships of the Second World War launched floatplanes by catapult and lifted them back aboard by crane. **An aeroplane record without `runway_m` is such an aircraft.** The rules of [GR-050](GR-050-air-operations.md) then treat it like a helicopter: it uses any ship of its side with room, one every three minutes, within the same limits of sea state. Its times to get ready are those of an aeroplane of its size: 45 minutes from *parked* without weapons.

| Aircraft | Aboard, or where from | In play |
|---|---|---|
| Walrus I | Norfolk 2, Suffolk 2 | Scouts by eye |
| Ar 196 | Bismarck 4, Prinz Eugen 3 | Scouts by eye |
| Sunderland I | A base with a runway of 1,500 m, which stands for sheltered water | Scouts by eye |
| Hudson I | A base with a runway of 1,000 m | Scouts by eye |

Speeds, ranges and weights are from Wikipedia; each record says what is an estimate.

## Limits

- None has weapons: there are no records for bombs, depth charges or machine guns of the time. Ships' guns do not fire at aircraft of this period ([GR-071](GR-071-eras-and-wwii-ships.md)).
- None has radar. Wikipedia has the Sunderland fitted from October 1941; nothing was found for this Hudson.
- The ship does not have to slow down or turn to pick up her aircraft.
- The Walrus of HMS Prince of Wales is left out: no number for her was looked up.
- Computer players do not launch aircraft (GR-050).

Data only, no code. Tests: `floatplanes` in `tests/test_air_operations.cpp`.
