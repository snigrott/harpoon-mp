# GR-066 — Orders given

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** Project decision for play in turns (#15); not a Harpoon V rule

## Decision

The server writes down every order a player gives: number, game time, unit, what was ordered, status, and the unit's answer. **Reports > Orders Given** shows the list. It matters most in turns ([GR-065](GR-065-turns-and-deadlines.md)), where results come long after the order.

| Status | Meaning |
|---|---|
| Waiting | A weapon or decoy that goes with the next step of time |
| Carried out | The unit has accepted it. A turn or a dive may still take a while |
| Refused | With the reason, such as *bridge is out of action* or *out of range* |

- Each side sees only its own list. An order to a unit of another side is refused in the same words as one to a unit that does not exist.
- What the computer orders is not listed.
- The client gets the last 200 orders when it joins, then only what has changed. The game file ([GR-063](GR-063-saved-games.md)) keeps all of them, and brings the list back after `--resume`.
- Some refusals were only in the server's log before, such as a course for a ship without a bridge. The player now sees them here.

## Limits

- The list does not say which player of a side gave an order: players have no names.
- A weapon that was fired counts as carried out. Whether it hit is in the messages.
- The browser client does not show the list.

Code: `shared/order_log.hpp`, `give_order` in `shared/sim_core.hpp`. Tests: `tests/test_order_log.cpp`.
