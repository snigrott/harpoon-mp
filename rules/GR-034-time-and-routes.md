# GR-034 — Speed of time and routes

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending

## Speed of time

Harpoon V (2.3) plays 30-minute turns while nothing happens and 3-minute turns once there is contact. The game runs in real time instead, and the players speed up the clock: 1, 5, 15 or 30 times.

| Speed | One real second is | One hour of game time takes |
|---|---|---|
| 1x | 1 second | 1 hour |
| 5x | 5 seconds | 12 minutes |
| 15x | 15 seconds | 4 minutes |
| 30x | 30 seconds | 2 minutes |

The manual of Harpoon Classic 97 names 1, 5 and 30 seconds, 1 minute and 30 minutes for each real second. 15x is ours. 30x is the limit, because the game works out every quarter second: 30 minutes a second would be 7,200 steps, far more than a computer can do in a large scenario.

- **Every side with a player must agree.** Time runs at the slowest speed asked for. Observers have no say while Blue or Red is played.
- **Time falls back to real time** for the side that sees one of these: a new contact, a weapon inbound for an own unit, damage to or loss of an own unit, or the end of a route. The player is told why and may speed up again.
- **Nothing is skipped.** Faster time means more simulation steps of the usual size (0.25 seconds at most), so detection, movement and weapons work as before.
- **A slow computer slows time down.** The server spends at most about 0.15 seconds on steps before it answers its players again. What it has not done by then is left out of the clock, not hurried through.

The other player sees that time slowed down, but not why. That alone hints that something happened. The rulebook's change of turns does the same.

The code is in [game_clock.hpp](../shared/game_clock.hpp).

## Routes

A unit can be given up to 16 points to steer for, one after another (2.4). It turns for the next point once it is within its turning radius, so it cuts the corner a little. A point it cannot reach without circling counts as passed. After the last point it holds its course and reports, unless the route repeats.

A new course ends the route, and so does an order to follow others; a route ends following ([GR-045](GR-045-follow-and-computer-command.md)). Changing speed, depth, sensors or firing does not. Only the unit's own side sees the route.

### Orders at a point

Each point can hold orders. The unit carries them out when it gets there, and reports it. Whatever is not ordered stays as it is.

| Order | Effect |
|---|---|
| Speed | As ordered from the panel: held to what the unit can do. With 0 and no hold, it stops until told otherwise |
| Depth or altitude | Held to the unit's limits ([GR-018](GR-018-altitude-and-depth.md)) |
| Radar | All radars; ends their individual modes ([GR-008](GR-008-radar-emcon-control.md)) |
| Sonar | All sonars that can transmit |
| Follow, for radar or sonar | Back to what its mission or side says |
| Rules of engagement | Any of them ([GR-029](GR-029-doctrine.md)): WRA (Hold, Tight, Free), rounds, ranges, defense, withdrawal |
| Hold | Circles the point for up to 24 hours. With a speed of 0 it lies still, then takes up its former speed |

- An order given by hand counts until a later point says otherwise.
- **Radar, sonar and rules of engagement at a point override the unit's mission and side** ([GR-044](GR-044-missions-and-inheritance.md)). They become the unit's own settings: later changes to the mission or side do not undo them, and they stay after the route ends. Order *Follow* at a later point to return the unit to its mission.
- A point sets who automatic weapons may fire at. It does not fire at a named target.
- With the bridge out of action, speed and depth orders are not carried out; the others are.
- The orders belong to the unit, so an unmanned vehicle needs no operator for them, and follows them without a link ([GR-043](GR-043-unmanned-vehicles.md)).
- A ship that evades a torpedo comes back to its route with all its orders, and starts an interrupted hold again.

**A repeated route** starts again after its last point, orders included, until it is changed. It must reach at least 2 nm from its first point.

### Changing a route under way

A change is made to the route as the player last saw it. If the unit has passed a point since then, the server leaves that point out, so that the unit does not turn back. A hold goes on unless its own point is changed.

### Where this comes from

| Game | What it does | Taken over |
|---|---|---|
| Harpoon Classic, Commander's Edition | Legs are clicked in a course dialog; speed, depth and sensor orders belong to points of the path | Orders belong to a point |
| Dangerous Waters | Click after click, ended with a right click; waypoint properties by double click; loops | Right click and double click, repeated routes |
| Command: Modern Operations | F3, click after click, ended with a double click, F3 or Esc; points are dragged and deleted on the map; F3 on a point plots again from there; speed, altitude and sensors for each point, carried out on arrival | Drawing and editing on the map |

Sources: [Harpoon walkthrough](https://discmaster.textfiles.com/view/22568/GAMBLERCD29B.BIN/README.TXT), [orders along a path](https://harpgamer.com/harpforum/topic/2912-just-getting-started-some-questions/), [Dangerous Waters manual](https://www.scribd.com/document/265367810/SCS-Dangerous-Waters-Manual-PC) and [quick reference](https://subguru.com/DW_missions/DW_Quick_reference.pdf), [CMO FAQ](https://command.matrixgames.com/?page_id=2920) and [manual addendum](https://command.matrixgames.com/?page_id=2697). They were read as search extracts, not played.

The code is in [game_route.hpp](../shared/game_route.hpp) and `follow_route` in [sim/movement.cpp](../shared/sim/movement.cpp).

## Limitations

- Points hold no orders to fire at a target, and no mast, snorkel or jammer orders, no times to arrive, and no conditions such as "until 60 nm from the enemy".
- An underwater vehicle reports in when its route ends ([GR-043](GR-043-unmanned-vehicles.md)). On a repeated route it does so only when called.
- Each unit has its own route; units keep formation by station, not by route ([GR-089](GR-089-formations.md)).
- Routes do not avoid land.
