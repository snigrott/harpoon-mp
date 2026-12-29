# GR-085 — Ship jammers that can be seen and heard

**Date:** 2026-12-29  
**Status:** Implemented; live acceptance pending  
**Extends:** [GR-059](GR-059-countermeasures.md), which decides what a jammer does to a missile. That is unchanged.  
**Source:** the owner's request; house rule for when it transmits.

Ships such as Iowa already had a jammer, but nothing on the screen said so.

## When it works

A ship's jammer switches itself on while the radar seeker of an anti-ship missile is locked on to the ship. It cannot work without power, on an abandoned
ship, with missile defense on Hold, or once the CIC is lost.

## What the player sees

- The sensor list has a row for it: **READY**, **JAMMING** or **OFF**. A ship without a jammer has no such row.
- The unit panel says JAMMING A MISSILE SEEKER.
- The log says when it starts, once a minute at most, and names what was at work when a missile missed: jammer, decoys or both.

## Who hears it

While it works it is on the air, and ESM hears it like a search radar, as "Deception jammer". A ship that was silent gives away its bearing that way.

## Which ships

| Ships | Jammer |
|---|---|
| Iowa (1984), Belknap, Arleigh Burke | AN/SLQ-32(V)3 |
| Nimitz | Yes, not named |
| Oliver Hazard Perry | None: the (V)2 set only listens |
| Slava, Kirov | Rum Tub |
| Kiev, Sovremenny, Udaloy, Krivak I, Nanuchka III | Yes, not named |
| Type 052D, Type 054A | Yes, not named |
| Submarines, merchants, ships of the Second World War | None |

Public sources do not agree on the Soviet sets. Wikipedia's page on the Slava class calls Rum Tub a jammer and Side Globe an intercept receiver; a fan
source has it the other way round. The name is only shown; it changes nothing.

## Limitations

- A jammer protects only its own ship. It does not hide the ship from search radars and does nothing for its neighbours (rulebook 12.1 to 12.3, E1 on the
  [punch list](../docs/PUNCHLIST_4.5.md)).
- It cannot be switched by hand, and no missile homes on it from afar (W18).

Code: `run_jammers` in `shared/sim/close_defence.cpp`, `shared/sensors/radar.hpp`. Tests: `tests/test_close_defence.cpp`.
