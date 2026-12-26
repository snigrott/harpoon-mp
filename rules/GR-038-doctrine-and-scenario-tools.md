# GR-038 — Doctrine and scenario tools

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** House rule. What other games offer, and what was left out, is in the [review](../docs/SCENARIO_TOOLS_REVIEW.md).

## Decision

- **Doctrine** is what a side is trying to do, and where. There is one for each side.
- **Rules of engagement** ([GR-029](GR-029-doctrine.md)) are when and how its units may
  fire. The side has them, and each unit may have exceptions.

Both are in one window. Doctrine never permits firing: a side told to attack shipping
with its weapons on Hold finds the ships and leaves them alone. The computer reads both.
A player's ships wait for the player; for them doctrine is an order and an area on the map.

In code and in older documents "doctrine" (`game_doctrine.hpp`, `Doctrine`) still means
the rules of engagement. The new part is `shared/game_strategy.hpp`.

## Doctrines

| Doctrine | Scenario name | Points | What the computer does |
|---|---|---|---|
| No special orders | `none` | | As in [GR-030](GR-030-computer-opponent.md): stays around the starting position and goes after any contact |
| Defend an area | `defend` | Center | Patrols the area and meets what comes near it |
| Blockade a port | `blockade` | Port, middle of the line | Ships share a line 50° to each side and look closely at everything near it, even on Hold |
| Attack shipping | `raid` | From, to | Sweeps the route and looks at merchant ships first |
| Reach an area | `transit` | Destination | All ships go there, supply ships too, looking for nobody; aircraft scout ahead. Then they hold it |

- `radius_nm` (2 to 200, default 15) is the size of the area, or the width to each side of a route.
- `pursuit_nm` (0 to 200, default 10) is how far beyond it contacts are still followed.
  A ship that has chased further turns back.
- Saving the ship ([GR-029](GR-029-doctrine.md), Evade) comes before doctrine.
- Weapons in range of a permitted target fire wherever it is.
- "Attack shipping" attacks ships of a side regarded as hostile. A neutral merchant is
  looked at and left alone.

## In scenarios

```json
"sides": [{ "id": "RED",
  "briefing": "Shown to a RED player only.",
  "doctrine": { "strategy": "raid", "point": { "x_nm": -12, "y_nm": 10 }, "to": { "x_nm": 46, "y_nm": -32 },
                "radius_nm": 15, "pursuit_nm": 10 },
  "rules_of_engagement": { "weapons_surface": "tight" } }],
"units": [{ "ship_id": 1769, "route": [{ "x_nm": 16, "y_nm": 10 }] }]
```

Rules of engagement under `doctrine`, their place until now, are still read. The computer
keeps to a unit's `route`, and takes it up again after a fight, unless its side has a doctrine.

## Choosing and making scenarios

- Only a client on the server's own computer can change the scenario. The server loads
  nothing outside `scenarios/` and `scenarios/user/`. If a file cannot be loaded, the
  game in progress goes on.
- The list shows how many ships each side has, not which.
- The editor checks a scenario by loading it as the game does. It keeps everything in the
  file that it does not know.
- Scenarios that come with the game are never overwritten. A player's own are in
  `scenarios/user/`, which git ignores.

## Limitations

- Distances and angles are provisional game values.
- Land is not avoided, so place lines and areas at sea.
- One doctrine for each side: no groups or separate missions, and escorts do not stay with a convoy.
- There is no winner: no victory conditions, points or time limit.
- The browser client can neither choose scenarios nor set doctrine.
