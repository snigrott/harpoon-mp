# GR-080 — Breaking-up noises

**Date:** 2026-12-28
**Status:** Implemented; live acceptance pending
**Source:** Project decision; not a Harpoon V rule. The loudness and the time are estimates.

A ship or submarine that goes down is **Loud for three minutes**, wherever it sank and whoever sank it. Then it is silent for good. Aircraft, missiles and land bases make no such noise.

Whether anybody hears it is decided by the ordinary sonar rules ([GR-022](GR-022-sonar-detection.md)): range, layer, own speed, blind arcs, louder ships on the same bearing, and the throw for the three-minute turn. There is no special chance.

| The side that hears it | Learns |
|---|---|
| has a contact plotted on that bearing | That contact is sunk: a message, and the cross of [GR-079](GR-079-sunk-ships.md) |
| has no such contact, or only a bearing to it | `USS Spruance hears a hull breaking up, bearing 045`. No cross and no new contact |

- "On that bearing" allows for the error of the sonar and of the plotted position, and never uses the true position.
- Each ship reports the noise once, so two bearings from different ships cross where the hull went down.
- While it lasts, the noise can hide quieter contacts within 5° of it, like any loud ship.

## Where it is

| Question | Answered in |
|---|---|
| How loud, and for how long | `shared/game_sinking.hpp` |
| Who hears it | `Simulation::listen_for_sinking`, `shared/sensors/sonar.cpp` |
| What the side then knows | `Simulation::learn_of_sinking`, `shared/sim/contacts.cpp` |

## Limits

- Active sonar gets no echo from a wreck.
- A deep implosion is no louder than a ship that floods.

The packets are unchanged. Test: `breaking_up` in `tests/test_weapon_guidance.cpp`.
