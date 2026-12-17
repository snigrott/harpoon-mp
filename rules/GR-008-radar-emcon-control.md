# GR-008 — Commanded radar mode and current emission

**Date:** 2026-12-17  
**Status:** Implemented; live client acceptance pending  
**Issue:** [#7](https://github.com/snigrott/harpoon-mp/issues/7)

## Decision

Radar mode is an operator setting; emission is an authoritative, time-dependent
game state. Continuous, Silent and Intermittent are selectable modes. Ordinary
navigation, doctrine and other commands preserve the selected mode. A mode
change is applied in the Orders phase, and the existing intermittent schedule
is evaluated in Platform Movement before Detection and Contacts.

| Mode | Game emission state |
|---|---|
| Continuous | Emitting unless the radar is damaged |
| Silent | Not emitting |
| Intermittent | Existing scenario-defined off/on cycle unless damaged |

Entering Intermittent starts a new cycle; reselecting it does not restart the
cycle. The existing scenario timing is retained across mode changes. A ship
without explicit interval settings uses the existing 60-second period and
30-second on-window defaults. These are game settings, not equipment parameters.

Damage prevents emission irrespective of the requested mode. The friendly
snapshot reports requested mode, emission and damage independently. Foreign
contacts report only the existing observed emission evidence; they do not
receive the underlying mode or damage state.

## Client and compatibility

Own Ship, the Sensors menu and the friendly inspector show the mode separately
from emission. The context menu only changes the currently controlled ship.
Snapshot updates block UI signals, so simulation transitions are not retransmitted
as operator orders. Protocol v5 replaces the command Boolean with an explicit
mode order (including Preserve) and adds the friendly damage indicator.
Server and clients must be rebuilt together.

## Acceptance

- Repeated intermittent windows change emission, not the selected mode.
- Heading/speed and other unrelated orders preserve mode.
- Continuous and Silent override the intermittent scheduler; switching back
  starts a fresh cycle.
- A damaged radar does not resume emissions.
- Confirm mode and emission labels agree with the server events, and switching
  controlled ships displays the correct mode. Verify with two live Qt clients.

No detection envelopes, combat values, sensor performance calibration or
geographic rules change. The existing phase order is unchanged.
