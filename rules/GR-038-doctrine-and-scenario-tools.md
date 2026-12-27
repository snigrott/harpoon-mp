# GR-038 — Doctrine and scenario tools

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** House rule. What other games offer, and what was left out, is in the [review](../docs/SCENARIO_TOOLS_REVIEW.md).

## Decision

- **Doctrine** is what units are trying to do, and where. A side has one, and each of its
  missions ([GR-044](GR-044-missions-and-inheritance.md)) has its own.
- **Rules of engagement** ([GR-029](GR-029-doctrine.md)) are when and how its units may
  fire. The side has them, and each mission and unit may have exceptions.

Both are in one window. Doctrine never permits firing: a side told to attack shipping
with its weapons on Hold finds the ships and leaves them alone. The computer reads both.
A player's ships wait for the player; for them doctrine is an order and an area on the map.

In code and in older documents "doctrine" (`game_doctrine.hpp`, `Doctrine`) still means
the rules of engagement. The new part is `shared/game_strategy.hpp`.

## Doctrines are data

**The game never asks which doctrine a side has, only what its settings say.** No doctrine
may be named in code. A new kind of behaviour is a new setting, open to every doctrine.

Those that come with the game are in `config/doctrines.json`. Players make their own with
**Doctrine/ROE > Define Doctrines**; these go to `config/doctrines_user.json`, which git
ignores. A player's doctrine cannot take the key of a supplied one, because that would
change what existing scenarios mean. If the player's file cannot be read, the game says so and goes
on without it.

| Setting | Values (default first) | Meaning |
|---|---|---|
| `shape` | `anywhere`, `circle`, `route`, `line` | Where ships patrol: around their start, in a circle, from end to end of a route, or on shares of a line across an approach |
| `arc_deg` | 50 | How far a line reaches to each side |
| `travel_first` | false | Go straight there, looking for nobody; aircraft scout ahead |
| `supply_ships` | false | Unarmed ships take part. Otherwise they keep their course |
| `targets` | `any`, `ships`, `submarines`, `aircraft` | Whom it looks for and goes after. With `aircraft` ships only wait on their stations |
| `look_first` | `warships`, `merchants`, `nearest`, `nobody` | Which unknown contacts to look at first |
| `inspect_nm` | 5 | How close to go for that |
| `look_on_hold` | true | Look even when the rules let the side attack nobody. Applies to ships, submarines and aircraft ([GR-045](GR-045-follow-and-computer-command.md)) |
| `enemy` | `attack`, `shadow`, `ignore` | What to do about known enemies |
| `keep_nm` | 0 | Distance kept from them. 0: as the weapons suggest, or 15 nm when shadowing |
| `patrol_kts`, `submarine_kts` | 0 | Speed on patrol. 0: as in the scenario. A submarine never goes so fast that it cavitates |
| `radius_nm`, `pursuit_nm` | 15, 10 | What new orders start with |
| `rules_of_engagement` | none | Rules that come with the doctrine, EMCON and withdrawal included ([GR-044](GR-044-missions-and-inheritance.md)) |

The first version had `radar` (`as_set`, `active`, `silent`) and `withdraw_pct` here. Files that
still do are read as the rules `radar` and `withdraw_below`.

Supplied: No special orders, Defend an area, Blockade a port, Attack shipping, Reach an
area, Observe an area, Anti-submarine patrol, Anti-surface patrol, Sea control patrol, Air
defense patrol, Choke point control, Submarine ambush.

- `radius_nm` (2 to 200) is the size of the area, or the width to each side of a route.
- `pursuit_nm` (0 to 200) is how far beyond it contacts are still followed.
  A ship that has chased further turns back.
- Without an area, contacts more than 200 nm away are left to others, unless the unit's own
  missiles reach further. A scenario can therefore have several fights at once.
- Saving the ship ([GR-029](GR-029-doctrine.md), Evade) comes before doctrine.
- Weapons in range of a permitted target fire wherever it is, also when the doctrine is
  to shadow or ignore enemies. Use weapons on Hold to prevent it.
- Only ships of a side regarded as hostile are enemies. A neutral merchant is looked at
  and left alone.

## In scenarios

```json
"sides": [{ "id": "RED",
  "briefing": "Shown to a RED player only.",
  "doctrine": { "strategy": "raid", "point": { "x_nm": -12, "y_nm": 10 }, "to": { "x_nm": 46, "y_nm": -32 },
                "radius_nm": 15, "pursuit_nm": 10 },
  "rules_of_engagement": { "weapons_surface": "tight" } }],
"units": [{ "ship_id": 1769, "route": [{ "x_nm": 16, "y_nm": 10 }] }]
```

`strategy` is the key of a supplied doctrine. Any other is written out in full, so that the
scenario can be sent to somebody who does not have it:

```json
"doctrine": { "strategy": "ice_picket", "point": { "x_nm": 5, "y_nm": 5 },
  "definition": { "key": "ice_picket", "name": "Ice picket", "shape": "circle", "enemy": "shadow", "keep_nm": 12 } }
```

Orders on the network carry the whole definition too.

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
- Escorts do not stay with a convoy.
- There is no winner: no victory conditions, points or time limit.
- The browser client can neither choose scenarios nor set doctrine.
