# GR-034 — Speed of time and routes

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`

## Speed of time

Harpoon V (2.3) plays 30-minute turns while nothing happens and 3-minute turns once there is contact. The game runs in real time instead, and the players speed up the clock: 1, 2, 5, 10 or 30 times.

- **Every side with a player must agree.** Time runs at the slowest speed asked for. Observers have no say while Blue or Red is played.
- **Time falls back to real time** for the side that sees one of these: a new contact, a weapon inbound for an own unit, damage to or loss of an own unit, or the end of a route. The player is told why and may speed up again.
- **Nothing is skipped.** Faster time means more simulation steps of the usual size (0.25 seconds at most), so detection, movement and weapons work as before.

The other player sees that time slowed down, but not why. That alone hints that something happened. The rulebook's change of turns does the same.

The code is in [game_clock.hpp](../shared/game_clock.hpp).

## Routes

A unit can be given up to eight points to steer for, one after another (2.4). It turns for the next point once it is within its turning radius, so it cuts the corner a little. A point it cannot reach without circling counts as passed. After the last point it holds its course and reports.

A new course ends the route. Changing speed, depth, sensors or firing does not. Only the unit's own side sees the route.

## Limitations

- Routes hold no speeds, depths or times, and no other conditions such as "until 60 nm from the enemy".
- Routes do not avoid land.
- The browser client can change the speed of time but cannot set routes.
