# GR-124 — Bearings on radios, jammed radios, and orders that wait

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 5.3 and 12.5 for what can be heard and jammed; the rest is a house rule. All numbers are PROVISIONAL.

**Extends** communications ([GR-082](GR-082-communications.md)).

## Who talks can be heard

- **Every report is on the air** for about 25 seconds. A ship, submarine or aircraft with ESM within reach can take a bearing on it, as on a radar, with the same chance. The contact's report names the emitter **Radio**.
- It says nothing about who that is, and it is no radar: no anti-radiation missile follows it, and the computer draws no conclusion from it.
- **Voice, slow and near-real-time links** give a bearing. **Real-time links** such as Link 16 do not.
- **Radio on Passive** gives nobody away. So a ship with her radar off is really silent only when her radio is too.
- Simple warning receivers of aircraft do not hear radios. The first report of a game is not heard.

## Jammed radios

The EA-6B, EA-18G and Tu-16P can jam radio (**Jam radio and control links** on the unit's page), and so can every unit that already jams the links of drones ([GR-043](GR-043-unmanned-vehicles.md)).

- A ship or aircraft hears nothing when the jammer is much nearer to it than its nearest friend: up to three times the friend's distance for these aircraft. The jammer must be above its horizon.
- It still sends, and others hear it. Lamps work.
- **The unit's page** says *Radio jammed: hears nothing*, and the map marks it with a red dot.
- Bases and submerged submarines are not jammed. Under the computer a crew jams radio whenever it jams radars.

## Orders that wait

A scenario can say that orders do not reach a unit that is cut off: `"environment": { "hold_orders": true }`, or *Orders wait for units that hear no radio* in the Scenario Editor. **It is off unless the scenario sets it.**

- Cut off is a submerged submarine without mast or wire antenna, a unit without power, and one whose radio is jammed, if it reads no lamp of somebody who hears.
- A player's order or route then waits. The unit's page counts what waits, and all of it is carried out in order as soon as the unit hears again.
- The only unit of a side always gets its orders: her captain is the player.
- The computer's own orders do not wait. Each of its captains decides aboard.

## Limitations

- Only what is within the reach of ESM is heard. Shortwave from beyond the horizon and stations ashore are not modelled.
- Nobody can read the reports.
- Changed rules of engagement for a whole side reach every unit at once.
- Neutral ships are not heard.

Values: `heard_by_others` in `config/communications.json`; `radio_jammer_reach_ratio` in aircraft records.

Code: `shared/sim/comms.cpp`. Tests: `tests/test_comms.cpp`.
