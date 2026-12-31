# GR-112 — Victory, points and the time limit

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Project decision. The points are our own and provisional.

A game with a time limit or with objectives comes to an end, and says who has won. One with neither goes on as long as the players like.

## When it is over

- **The time is up.** The scenario sets a limit (`time.duration_min`), or the start window does, for any scenario (server: `--time-limit=MINUTES`).
- **A side has met all of its objectives that decide the game.** It wins at once. If one of them is to protect something, it wins only when the time is up.
- **A side has no ships, submarines or aircraft left.** Bases and merchants do not count.

Then time stands still and everybody sees the result: the winner, the points, the objectives and all losses of both sides. **Go On** lets the game continue; the result stays as it is. **Reports > Result** shows it again.

## Who wins

If the objectives have not decided, the points do: those of what the other side has lost, and those of the objectives that were met. Within a tenth of the higher score it is a draw. Twice the lower score is a clear win, anything else a narrow one.

| Unit | Points | Unit | Points |
|---|---|---|---|
| Aircraft carrier | 100 | Bomber, maritime patrol | 6 |
| Battleship | 60 | Tanker | 5 |
| Base | 50 | Fighter, attack aircraft, transport | 4 |
| Cruiser | 40 | Helicopter | 2 |
| Submarine | 30 | Drone | 1 |
| Destroyer | 25 | Frigate | 15 |
| Corvette, merchant, other ship | 10 | | |

## In a scenario

```json
"time": { "duration_min": 180 },
"sides": [ { "id": "BLUE", "objectives": [
  { "type": "destroy", "units": [4], "decides": true, "text": "Sink Bismarck" },
  { "type": "reach", "units": [1, 2], "count": 1, "points": 30,
    "place": { "latitude": 64.0, "longitude": -32.0, "radius_nm": 5 } } ] } ]
```

`destroy` names units of the other side or neutral ones, `protect` and `reach` own or neutral ones. `units` are their `unit_id`; `count` is how many it takes. A place that was reached stays reached. `"points"` on a unit replaces the number in the table. A player sees the objectives of his own side in the briefing.

Ours: tutorials 1 and 2 end when the enemy is sunk. In the Denmark Strait it is about Bismarck, within three hours; off Guadalcanal about Kirishima, Washington and South Dakota.

## Limitations

- The Scenario Editor has a field for the time limit, but none for objectives and points.
- The computer does not know the objectives: it plays by its doctrine and missions.
- Damaged units count as whole ones. Sinking neutral ships costs nothing; the result only lists them.

Code: `shared/game_victory.hpp`, `shared/sim/victory.cpp`. Tests: `tests/test_victory.cpp`.
