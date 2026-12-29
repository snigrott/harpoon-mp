# GR-045 — Following others, and handing a unit to the computer

**Date:** 2026-12-26  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, requested in playtesting.

## Follow

Any ship, submarine or aircraft can follow up to four others. In its right-click menu open
**Follow** and tick them, nearest first. On a contact, the same is under
**... Follows This Contact**.

- **Distance:** 0.5 to 50 nm, 2 nm at first. With several, it is measured from the middle of them.
- **Station:** the unit stays on the side where it is. It takes over their course and
  speed, and makes up what it is out of place at up to its own top speed. A submarine closes
  at no more than 5 kt faster than they go, to stay quiet.
- **Contacts** are followed where the side believes them to be. A bearing alone is not enough.
- **It ends** with a new course, a route, a crash stop, or when the last of them is sunk or
  its position lost. The unit then holds its course. Ships that evade an attack go back to
  following, unless they had to withdraw.
- Following gives no permission to fire. The unit's rules of engagement stay as they are.
- A ship that follows keeps clear of land by itself. Two units cannot follow each other.

## Handing a unit to the computer

**Computer Commands This Unit**, in the same menu, lets the computer opponent
([GR-030](GR-030-computer-opponent.md)) command one unit while the player commands the rest.
It works for every kind of unit on every side, neutrals included.

- It follows the unit's mission or its side's doctrine, and its rules of engagement. It knows no more than the player.
- Steering the unit takes it back: a new course, speed, height, route or somebody to follow.
  Sensors and weapons can be ordered without that.

## Investigating

The computer sends any armed ship, submarine or aircraft to look at contacts nobody has identified.
What decides is the doctrine ([GR-038](GR-038-doctrine-and-scenario-tools.md)) together with the rules of engagement:

| Setting | Effect |
|---|---|
| `look_first` | Whom to look at first, or nobody |
| `inspect_nm` | How close ships and submarines go. Aircraft go to 2 nm |
| `look_on_hold` | Whether they look while weapons are on Hold |

- `look_on_hold` used to bind only ships. **Now it binds everybody, and it is on unless a doctrine
  says otherwise,** because looking is not firing. It is off in *Reach an area* and *Attack shipping*.
- A contact heard but not well located is approached along the bearing on which the unit hears it, or
  last heard it up to 15 minutes ago. Before, ships steered for the estimated position, which can be miles off.
- A computer's unit that follows others leaves them for this, or for an enemy it is to go after, and then goes back.

## In scenarios

```json
{ "ship_id": 7542, "name": "Smitty Seahawk", "computer": true }
{ "ship_id": 664, "name": "Petrov", "follow": { "units": [4], "distance_nm": 3 } }
```

`follow` names units of the same side, and does not go together with a `route`.

## Limitations

- Times and distances are provisional.
- A single ship does not chase a bearing from the start. It goes once there has been a position.
- Following keeps a distance only. For a place such as "ahead of the convoy" see [GR-089](GR-089-formations.md).
- The computer does not decide by itself to follow somebody. A scenario or a player does.
- Unarmed ships do not investigate.

Code: `shared/game_follow.hpp`, `shared/sim/movement.cpp` (`follow_others`), `shared/doctrine/`.
Tests: `tests/test_computer.cpp`.
