# GR-065 — Turns and deadlines

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 2.3 (turns of 30 minutes, and of 3 once there is contact)

## Decision

A game can be played in turns, also by players who are not there at the same time. Time stands still while everybody plans. Then it runs for a while with the orders given, and stops again. Live play stays the default.

| Server option | Meaning |
|---|---|
| `--turns=MINUTES` | Game time that runs between two pauses, 3 to 1440 |
| `--deadline=MINUTES` | Real time to plan in. 5 without this option, 0 for no limit, at most 30 days |
| `--missed-deadline=…` | What happens to a side that is not ready in time |
| `--time-rate=1\|2\|5\|10\|30` | For a live game: a fixed speed that no player can change and that goes on with nobody there |

The start window offers the turns too.

## A missed deadline

| | |
|---|---|
| `standing-orders` (default) | The game goes on. The side's units keep to their last orders, routes, missions and rules of engagement |
| `wait` | The game waits until the side is ready |
| `computer` | The computer commands the side until the next pause or until its player connects |

## How it runs

- The game starts with a pause. The time to plan starts when the first player joins.
- A side is ready when one of its players says so, and may take it back until time runs. When all are ready, it runs at once.
- Neutral players are asked only if nobody plays Blue or Red.
- A side that has had a player stays theirs while they are away: the computer does not take it, apart from the policy above. With `--computer=off`, the first turn also waits for sides that nobody has joined.
- Time runs at 30x, or slower if a player who is present asks for it.
- **The pause comes sooner** when a side sees one of the things that end faster time in a live game ([GR-034](GR-034-time-and-routes.md)), but not before three minutes have run. That side is told why; the others only see that it came sooner.
- Orders may be given at any time. They take effect as they arrive, so their effect on course, speed or sensors shows during the pause. Weapons and decoys go when time runs. All of them are in the list of orders ([GR-066](GR-066-orders-given.md)).

## One engine

The simulation does not know about turns. The server only decides how far the clock may go, so the same orders at the same game times give the same battle, live or in turns. `tests/test_decision_windows.cpp` checks this.

## Messages

Each side has its own numbered messages, kept by the server. The client reports what its player has seen, only while its window is in front. Who comes back gets the last 1000 messages again in the log, but alerts only for new ones. Repeated sensor reports, thousands an hour in a large scenario, are not among them ([GR-070](GR-070-player-log.md)). Messages go only to the side they are for.

The game file ([GR-063](GR-063-saved-games.md)) keeps the turn, who is ready, and what each side has read. After `--resume` the time to plan starts afresh.

## Limits

- Sides have no passwords. Whoever can reach the server can join any side and say it is ready.
- What was read counts for the side, not for each of its players.
- Summaries by e-mail are in [GR-068](GR-068-turn-summaries-by-email.md).
- Everybody can see which side is not ready yet, as with a chess clock.
